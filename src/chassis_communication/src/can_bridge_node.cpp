#include <fcntl.h>
#include <linux/can.h>
#include <linux/can/raw.h>
#include <net/if.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>

#include <rclcpp/rclcpp.hpp>

#include "chassis_communication/can_frame_codec.hpp"
#include "chassis_communication/msg/chassis_feedback.hpp"
#include "chassis_communication/msg/mcu_chassis_command.hpp"

namespace
{
using CommandMessage = chassis_communication::msg::McuChassisCommand;
using FeedbackMessage = chassis_communication::msg::ChassisFeedback;

constexpr std::int64_t kDefaultReceivePollPeriodMs = 5;
constexpr std::size_t kMaxFramesPerPoll = 64U;

chassis_communication::can::Frame fromSocketCan(const can_frame & raw) noexcept
{
  chassis_communication::can::Frame frame;
  frame.id = static_cast<std::uint32_t>(raw.can_id & CAN_EFF_MASK);
  frame.extended = (raw.can_id & CAN_EFF_FLAG) != 0U;
  frame.remote = (raw.can_id & CAN_RTR_FLAG) != 0U;
  frame.error = (raw.can_id & CAN_ERR_FLAG) != 0U;
  frame.dlc = static_cast<std::uint8_t>(raw.can_dlc);
  std::copy_n(raw.data, frame.data.size(), frame.data.begin());
  return frame;
}

can_frame toSocketCan(const chassis_communication::can::Frame & frame) noexcept
{
  can_frame raw{};
  canid_t id = static_cast<canid_t>(frame.id & chassis_communication::can::kMaxExtendedFrameId);
  if (frame.extended) {
    id |= CAN_EFF_FLAG;
  }
  if (frame.remote) {
    id |= CAN_RTR_FLAG;
  }
  if (frame.error) {
    id |= CAN_ERR_FLAG;
  }
  raw.can_id = id;
  raw.can_dlc = static_cast<__u8>(frame.dlc);
  std::copy(frame.data.begin(), frame.data.end(), raw.data);
  return raw;
}

class CanBridgeNode final : public rclcpp::Node
{
public:
  CanBridgeNode()
  : Node("can_bridge_node")
  {
    const std::string interface = declare_parameter<std::string>("can_interface", "can0");
    const std::int64_t receive_poll_period_ms =
      declare_parameter<std::int64_t>("receive_poll_period_ms", kDefaultReceivePollPeriodMs);
    if (receive_poll_period_ms <= 0) {
      throw std::invalid_argument("receive_poll_period_ms must be greater than zero");
    }

    rclcpp::QoS command_qos(rclcpp::KeepLast(1));
    command_qos.reliable().durability_volatile();
    rclcpp::QoS feedback_qos(rclcpp::KeepLast(1));
    feedback_qos.best_effort().durability_volatile();

    feedback_publisher_ = create_publisher<FeedbackMessage>("chassis/feedback", feedback_qos);
    command_subscription_ = create_subscription<CommandMessage>(
      "chassis/mcu_command", command_qos,
      [this](const CommandMessage & message) {sendCommand(message);});
    receive_timer_ = create_wall_timer(
      std::chrono::milliseconds(receive_poll_period_ms),
      [this]() {receiveFeedback();});

    openSocket(interface);
    RCLCPP_INFO(
      get_logger(),
      "Opened SocketCAN interface %s; %s -> %s, %s -> %s",
      interface.c_str(),
      command_subscription_->get_topic_name(), "SocketCAN 0x100 extended data frame",
      "SocketCAN 0x101 extended data frame", feedback_publisher_->get_topic_name());
  }

  ~CanBridgeNode() override
  {
    if (socket_fd_ >= 0) {
      ::close(socket_fd_);
      socket_fd_ = -1;
    }
  }

  CanBridgeNode(const CanBridgeNode &) = delete;
  CanBridgeNode & operator=(const CanBridgeNode &) = delete;

private:
  void openSocket(const std::string & interface)
  {
    const int fd = ::socket(PF_CAN, SOCK_RAW, CAN_RAW);
    if (fd < 0) {
      const int error = errno;
      throw std::runtime_error(std::string("socket(PF_CAN, CAN_RAW) failed: ") +
              std::strerror(error));
    }

    try {
      const unsigned int interface_index = ::if_nametoindex(interface.c_str());
      if (interface_index == 0U) {
        throw std::runtime_error("SocketCAN interface '" + interface + "' not found");
      }

      sockaddr_can address{};
      address.can_family = AF_CAN;
      address.can_ifindex = static_cast<int>(interface_index);
      if (::bind(
          fd, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0)
      {
        const int error = errno;
        throw std::runtime_error(
                "bind(" + interface + ") failed: " + std::strerror(error));
      }

      const int flags = ::fcntl(fd, F_GETFL, 0);
      if (flags < 0 || ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        const int error = errno;
        throw std::runtime_error(std::string("failed to make CAN socket non-blocking: ") +
                std::strerror(error));
      }
      const int descriptor_flags = ::fcntl(fd, F_GETFD, 0);
      if (descriptor_flags >= 0) {
        (void)::fcntl(fd, F_SETFD, descriptor_flags | FD_CLOEXEC);
      }
      socket_fd_ = fd;
    } catch (...) {
      ::close(fd);
      throw;
    }
  }

  void sendCommand(const CommandMessage & message)
  {
    const chassis_communication::protocol::Command command{
      message.mode, message.seq, message.a, message.b, message.c};
    const can_frame raw = toSocketCan(chassis_communication::can::encodeCommandFrame(command));

    ssize_t written = 0;
    do {
      written = ::write(socket_fd_, &raw, sizeof(raw));
    } while (written < 0 && errno == EINTR);

    if (written == static_cast<ssize_t>(sizeof(raw))) {
      return;
    }
    if (written < 0) {
      const int error = errno;
      RCLCPP_WARN_THROTTLE(
        get_logger(), *get_clock(), 1000,
        "SocketCAN command write failed: %s", std::strerror(error));
      return;
    }
    RCLCPP_WARN_THROTTLE(
      get_logger(), *get_clock(), 1000,
      "SocketCAN command write returned %zd bytes, expected %zu",
      written, sizeof(raw));
  }

  void receiveFeedback()
  {
    for (std::size_t count = 0U; count < kMaxFramesPerPoll; ++count) {
      can_frame raw{};
      const ssize_t received = ::read(socket_fd_, &raw, sizeof(raw));
      if (received < 0) {
        if (errno == EINTR) {
          continue;
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
          return;
        }
        const int error = errno;
        RCLCPP_WARN_THROTTLE(
          get_logger(), *get_clock(), 1000,
          "SocketCAN feedback read failed: %s", std::strerror(error));
        return;
      }
      if (received == 0) {
        RCLCPP_WARN_THROTTLE(
          get_logger(), *get_clock(), 1000,
          "SocketCAN feedback read returned zero bytes");
        return;
      }
      if (received != static_cast<ssize_t>(sizeof(raw))) {
        RCLCPP_WARN_THROTTLE(
          get_logger(), *get_clock(), 1000,
          "SocketCAN feedback read returned %zd bytes, expected %zu",
          received, sizeof(raw));
        continue;
      }

      chassis_communication::protocol::Feedback feedback;
      if (!chassis_communication::can::decodeFeedbackFrame(fromSocketCan(raw), feedback)) {
        continue;
      }

      FeedbackMessage message;
      message.header.stamp = get_clock()->now();
      message.x_mm = feedback.x_mm;
      message.y_mm = feedback.y_mm;
      message.yaw_centi_deg = feedback.yaw_centi_deg;
      feedback_publisher_->publish(message);
    }
  }

  rclcpp::Publisher<FeedbackMessage>::SharedPtr feedback_publisher_;
  rclcpp::Subscription<CommandMessage>::SharedPtr command_subscription_;
  rclcpp::TimerBase::SharedPtr receive_timer_;
  int socket_fd_{-1};
};
}  // namespace

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  int exit_code = 0;
  try {
    rclcpp::spin(std::make_shared<CanBridgeNode>());
  } catch (const std::exception & error) {
    RCLCPP_FATAL(
      rclcpp::get_logger("can_bridge_node"),
      "can_bridge_node stopped: %s", error.what());
    exit_code = 1;
  }
  rclcpp::shutdown();
  return exit_code;
}

