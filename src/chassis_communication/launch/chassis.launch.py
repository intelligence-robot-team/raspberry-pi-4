from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration, PathJoinSubstitution
from launch_ros.actions import Node
from launch_ros.parameter_descriptions import ParameterValue
from launch_ros.substitutions import FindPackageShare


def generate_launch_description():
    share_dir = FindPackageShare("chassis_communication")
    command_config = PathJoinSubstitution([share_dir, "config", "command_input.yaml"])
    bridge_config = PathJoinSubstitution([share_dir, "config", "can_bridge.yaml"])

    can_interface = LaunchConfiguration("can_interface")
    udp_port = LaunchConfiguration("udp_port")

    return LaunchDescription([
        DeclareLaunchArgument(
            "can_interface",
            default_value="can0",
            description="SocketCAN interface already created by the kernel or vcan setup.",
        ),
        DeclareLaunchArgument(
            "udp_port",
            default_value="5005",
            description="UDP port shared with the computer remote sender.",
        ),
        Node(
            package="chassis_communication",
            executable="command_input_node",
            name="command_input_node",
            output="screen",
            parameters=[
                command_config,
                {"udp_port": ParameterValue(udp_port, value_type=int)},
            ],
        ),
        Node(
            package="chassis_communication",
            executable="chassis_interface_node",
            name="chassis_interface_node",
            output="screen",
        ),
        Node(
            package="chassis_communication",
            executable="can_bridge_node",
            name="can_bridge_node",
            output="screen",
            parameters=[
                bridge_config,
                {
                    "can_interface": ParameterValue(can_interface, value_type=str),
                },
            ],
        ),
    ])
