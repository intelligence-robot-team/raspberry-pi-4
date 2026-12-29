# MCU-native command data before CAN framing. This message contains no CAN ID,
# DLC, or frame flags. The remote UDP payload uses the same eight data bytes.
# A/B/C meanings depend on mode. The codec, interface, and CAN bridge never
# reinterpret or rewrite them in the current single-frame forwarding path.

# ROS-side timestamp and context; not an MCU protocol field. On
# /chassis/remote_command it is the receive time added by command_input_node.
std_msgs/Header header

uint8 mode
# seq is forwarded unchanged from the computer UDP datagram through
# /chassis/remote_command and /chassis/mcu_command to the CAN frame.
uint8 seq
int16 a
int16 b
int16 c
