#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>

#include <rclcpp/rclcpp.hpp>

#include "chassis_communication/msg/mcu_chassis_command.hpp"
#include "chassis_communication/protocol.hpp"
#include "chassis_communication/udp_command.hpp"

namespace
{
using CommandMessage = chassis_communication::msg::McuChassisCommand;

constexpr std::size_t kReceiveBufferSize = 64U;
constexpr std::size_t kMaxDatagramsPerPoll = 32U;
constexpr std::int64_t kDefaultUdpPort = 5005;
constexpr std::int64_t kDefaultPollPeriodMs = 5;

class CommandInputNode final : public rclcpp::Node
{
public:
  CommandInputNode()
  : Node("command_input_node")
  {
    const std::string listen_address =
      declare_parameter<std::string>("udp_listen_address", "0.0.0.0");
    const std::int64_t port = declare_parameter<std::int64_t>("udp_port", kDefaultUdpPort);
    const std::int64_t poll_period_ms =
      declare_parameter<std::int64_t>("receive_poll_period_ms", kDefaultPollPeriodMs);

    if (port < 1 || port > 65535) {
      throw std::invalid_argument("udp_port must be in the range 1..65535");
    }
    if (poll_period_ms <= 0) {
      throw std::invalid_argument("receive_poll_period_ms must be greater than zero");
    }

    sockaddr_in bind_address{};
    bind_address.sin_family = AF_INET;
    bind_address.sin_port = htons(static_cast<std::uint16_t>(port));
    if (::inet_pton(AF_INET, listen_address.c_str(), &bind_address.sin_addr) != 1) {
      throw std::invalid_argument("udp_listen_address must be a numeric IPv4 address");
    }

    const int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
      const int error = errno;
      throw std::runtime_error(std::string("socket() failed: ") + std::strerror(error));
    }

    try {
      if (::bind(
          fd, reinterpret_cast<const sockaddr *>(&bind_address), sizeof(bind_address)) != 0)
      {
        const int error = errno;
        throw std::runtime_error(
                "bind(" + listen_address + ":" + std::to_string(port) + ") failed: " +
                std::strerror(error));
      }

      const int flags = ::fcntl(fd, F_GETFL, 0);
      if (flags < 0 || ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        const int error = errno;
        throw std::runtime_error(std::string("failed to make UDP socket non-blocking: ") +
                std::strerror(error));
      }
      const int descriptor_flags = ::fcntl(fd, F_GETFD, 0);
      if (descriptor_flags >= 0) {
        (void)::fcntl(fd, F_SETFD, descriptor_flags | FD_CLOEXEC);
      }

      rclcpp::QoS qos(rclcpp::KeepLast(1));
      qos.reliable().durability_volatile();
      publisher_ = create_publisher<CommandMessage>("chassis/remote_command", qos);
      poll_timer_ = create_wall_timer(
        std::chrono::milliseconds(poll_period_ms),
        [this]() {pollDatagrams();});
      socket_fd_ = fd;
    } catch (...) {
      ::close(fd);
      throw;
    }

    RCLCPP_INFO(
      get_logger(),
      "Listening for 8-byte remote commands on UDP %s:%ld; publishing %s",
      listen_address.c_str(), static_cast<long>(port), publisher_->get_topic_name());
  }

  ~CommandInputNode() override
  {
    if (socket_fd_ >= 0) {
      ::close(socket_fd_);
      socket_fd_ = -1;
    }
  }

  CommandInputNode(const CommandInputNode &) = delete;
  CommandInputNode & operator=(const CommandInputNode &) = delete;

private:
  void pollDatagrams()
  {
    std::array<std::uint8_t, kReceiveBufferSize> buffer{};
    for (std::size_t count = 0U; count < kMaxDatagramsPerPoll; ++count) {
      sockaddr_in peer{};
      socklen_t peer_length = sizeof(peer);
      const ssize_t received = ::recvfrom(
        socket_fd_, buffer.data(), buffer.size(), 0,
        reinterpret_cast<sockaddr *>(&peer), &peer_length);

      if (received < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
          return;
        }
        if (errno == EINTR) {
          continue;
        }
        const int error = errno;
        RCLCPP_WARN_THROTTLE(
          get_logger(), *get_clock(), 1000,
          "UDP recvfrom() failed: %s", std::strerror(error));
        return;
      }

      chassis_communication::protocol::Command command;
      if (!chassis_communication::udp::decodeCommandDatagram(
          buffer.data(), static_cast<std::size_t>(received), command))
      {
        RCLCPP_WARN_THROTTLE(
          get_logger(), *get_clock(), 1000,
          "Dropping remote datagram: expected exactly 8 bytes, received %zd", received);
        continue;
      }

      CommandMessage message;
      message.header.stamp = get_clock()->now();
      message.mode = command.mode;
      message.seq = command.seq;
      message.a = command.a;
      message.b = command.b;
      message.c = command.c;
      publisher_->publish(message);
    }
  }

  rclcpp::Publisher<CommandMessage>::SharedPtr publisher_;
  rclcpp::TimerBase::SharedPtr poll_timer_;
  int socket_fd_{-1};
};
}  // namespace

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  int exit_code = 0;
  try {
    rclcpp::spin(std::make_shared<CommandInputNode>());
  } catch (const std::exception & error) {
    RCLCPP_FATAL(
      rclcpp::get_logger("command_input_node"),
      "command_input_node stopped: %s", error.what());
    exit_code = 1;
  }
  rclcpp::shutdown();
  return exit_code;
}
