# mzy-pi 机器人底盘通信

当前只实现一条最小链路：**电脑发一个 8 字节 UDP 帧，树莓派收到后向 CAN 转发一帧。**

```text
电脑 ──UDP 8 字节──► command_input_node ──/chassis/remote_command──┐
                                                                  ▼
                                                       chassis_interface_node
                                                                  │
                                                       /chassis/mcu_command
                                                                  ▼
                                   can_bridge_node ──► SocketCAN ──► STM32
```

反馈方向保留：`can_bridge_node` 读取 MCU 的 `0x101` 扩展帧，发布
`/chassis/feedback`（`ChassisFeedback`）。

代码已写入，但三个节点的 ROS 2 构建、vcan 收发和真实硬件联调**尚未执行**。

## 当前转发规则

- 电脑的 UDP 数据报固定 8 字节：`mode`（uint8）、`seq`（uint8）、`A/B/C`（各 int16 小端）。
- `command_input_node` 只接受恰好 8 字节的数据报，解码为 `McuChassisCommand`，并补上接收时间。
- `chassis_interface_node` 只做原样转发：
  - 收到一条 `/chassis/remote_command`，发布一条 `/chassis/mcu_command`；
  - 不改写 `mode/seq/A/B/C`；
  - 没有定时器、没有超时判断、没有输出编号、没有输入源选择或仲裁。
- `can_bridge_node` 收到一条命令就发一帧 CAN：ID `0x100`、29 位扩展数据帧、DLC=8。
  - 不改变 `seq`；
  - 不重发、不补发 STOP；
  - 不解释 `A/B/C`。
- 电脑停止发送后，树莓派不发送任何命令/STOP。MCU 自己的 300 ms 心跳超时仍由固件负责。
- CAN 反馈只接受 ID `0x101`、29 位扩展数据帧、DLC=8；非零保留字节不导致拒帧。

## 当前不做的内容

输入超时 STOP、输出 `seq` 生成/心跳、定时重发、指令仲裁、单源选择、
`/cmd_vel` / Twist 接入、CAN 接口自动重连、设备树/内核自动配置。

## UDP 格式

| 字节 | 字段 | 类型 |
|---:|---|---|
| 0 | `mode` | `uint8` |
| 1 | `seq` | `uint8` |
| 2~3 | `A` | `int16` 小端 |
| 4~5 | `B` | `int16` 小端 |
| 6~7 | `C` | `int16` 小端 |

UDP 不携带 ROS `Header`；树莓派接收时补时间戳。监听地址默认 `0.0.0.0`，端口参数默认
`5005`。端口不是 MCU 协议字段，可通过 `udp_port` 覆盖；电脑端必须一致。

## 主要文件

- [McuChassisCommand.msg](src/chassis_communication/msg/McuChassisCommand.msg)
- [ChassisFeedback.msg](src/chassis_communication/msg/ChassisFeedback.msg)
- [command_input_node.cpp](src/chassis_communication/src/command_input_node.cpp)
- [chassis_interface_node.cpp](src/chassis_communication/src/chassis_interface_node.cpp)
- [can_bridge_node.cpp](src/chassis_communication/src/can_bridge_node.cpp)
- [chassis.launch.py](src/chassis_communication/launch/chassis.launch.py)
- [architecture.md](docs/architecture.md)
- [树莓派构建与单帧验收](docs/raspberry-pi.md)

## 主机侧验证（不依赖 ROS 2）

已在 Windows + MSVC 19.44（C++17）执行通过：

```powershell
cmake -S D:\Project\raspberry-pi-4\src\chassis_communication -B D:\Project\raspberry-pi-4\build\host-protocol-chassis-communication -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON
cmake --build D:\Project\raspberry-pi-4\build\host-protocol-chassis-communication --config Release
ctest --test-dir D:\Project\raspberry-pi-4\build\host-protocol-chassis-communication -C Release --output-on-failure
```

预期 `100% tests passed, 0 tests failed out of 3`。测试程序分别检查 14 项协议向量、
5 项 UDP 数据报和 12 项 CAN 信封规则。当前宿主没有 ROS 2，因此不编译三个节点。

## 树莓派上构建和运行

完整命令、vcan 设置和预期输出见 [树莓派构建与单帧验收](docs/raspberry-pi.md)。速查：

```bash
source /opt/ros/humble/setup.bash
cd /home/mzy/ros2_ws
colcon build --symlink-install --packages-select chassis_communication
source /home/mzy/ros2_ws/install/setup.bash
ros2 launch chassis_communication chassis.launch.py can_interface:=vcan0 udp_port:=5005
```

这里只启动三个节点；`vcan0` 需要先由用户手动创建。**这些树莓派命令尚未执行验证。**

MCU 通信协议依据 `D:\Project\stm32c5\项目文档\树莓派上位机CAN协议.md`
（2026-12-29，29 位扩展帧版）。本次没有修改该协议、MCU 固件、设备树或系统配置。
