#include <memory>

#include <rclcpp/rclcpp.hpp>

#include "chassis_communication/msg/mcu_chassis_command.hpp"

namespace
{
using CommandMessage = chassis_communication::msg::McuChassisCommand;

class ChassisInterfaceNode final : public rclcpp::Node
{
public:
  ChassisInterfaceNode()
  : Node("chassis_interface_node")
  {
    rclcpp::QoS qos(rclcpp::KeepLast(1));
    qos.reliable().durability_volatile();

    publisher_ = create_publisher<CommandMessage>("chassis/mcu_command", qos);
    subscription_ = create_subscription<CommandMessage>(
      "chassis/remote_command", qos,
      [this](const CommandMessage & message) {
        publisher_->publish(message);
      });

    RCLCPP_INFO(
      get_logger(),
      "Forwarding /chassis/remote_command to /chassis/mcu_command without modification");
  }

  ChassisInterfaceNode(const ChassisInterfaceNode &) = delete;
  ChassisInterfaceNode & operator=(const ChassisInterfaceNode &) = delete;

private:
  rclcpp::Publisher<CommandMessage>::SharedPtr publisher_;
  rclcpp::Subscription<CommandMessage>::SharedPtr subscription_;
};
}  // namespace

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  int exit_code = 0;
  try {
    rclcpp::spin(std::make_shared<ChassisInterfaceNode>());
  } catch (const std::exception & error) {
    RCLCPP_FATAL(
      rclcpp::get_logger("chassis_interface_node"),
      "chassis_interface_node stopped: %s", error.what());
    exit_code = 1;
  }
  rclcpp::shutdown();
  return exit_code;
}
