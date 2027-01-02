# 当前最小底盘转发架构

当前目标只有一条下行链路：

> 电脑发一个 UDP 数据报，树莓派收到后发出恰好一帧 CAN。

```text
电脑
  │ UDP：8 字节 mode/seq/A/B/C
  ▼
command_input_node
  │ /chassis/remote_command：McuChassisCommand
  ▼
chassis_interface_node    （逐条原样转发，不改字段）
  │ /chassis/mcu_command：McuChassisCommand
  ▼
can_bridge_node
  │ SocketCAN：ID 0x100，29 位扩展数据帧，DLC=8
  ▼
内核 SPI-CAN 驱动 / 设备树
  ▼
STM32
```

## 节点

| 节点 | 输入 | 输出 | 职责 |
|---|---|---|---|
| `command_input_node` | 电脑 UDP 数据报 | `/chassis/remote_command` | 检查长度、解码 8 字节字段、补接收时间 |
| `chassis_interface_node` | `/chassis/remote_command` | `/chassis/mcu_command` | 收到一条就发布一条，不改任何字段 |
| `can_bridge_node` | `/chassis/mcu_command` | SocketCAN 帧 | 调用协议库编码，每条消息写一帧；同时读取并发布反馈 |

节点之间只通过 ROS 2 Topic 交互。前两个节点不操作 CAN，CAN 桥不解释控制模式。

## Topic

| Topic | 类型 | 方向 | QoS |
|---|---|---|---|
| `/chassis/remote_command` | `chassis_communication/msg/McuChassisCommand` | 输入节点 → 接口节点 | KeepLast(1), Reliable, Volatile |
| `/chassis/mcu_command` | `chassis_communication/msg/McuChassisCommand` | 接口节点 → CAN 桥 | KeepLast(1), Reliable, Volatile |
| `/chassis/feedback` | `chassis_communication/msg/ChassisFeedback` | CAN 桥 → 消费者 | KeepLast(1), BestEffort, Volatile |

`McuChassisCommand` 字段是 `std_msgs/Header header`、`uint8 mode`、`uint8 seq`、
`int16 a`、`int16 b`、`int16 c`。`header` 不是 UDP 或 CAN 协议字段；输入节点把接收时间写入
`header.stamp`，接口节点原样转发整条消息。

## 单帧转发规则

1. 电脑每个 UDP 数据报固定 8 字节，字段顺序为 `mode, seq, A, B, C`，多字节整数小端。
2. `command_input_node` 只接受长度恰好为 8 的数据报。一个合法数据报生成一条
   `McuChassisCommand` 并发布；不检查 `mode` 的语义。
3. `chassis_interface_node` 收到一条 `/chassis/remote_command`，就发布一条字段完全相同的
   `/chassis/mcu_command`。它没有定时器、缓存命令、超时逻辑、输出 `seq` 计数器、
   来源选择或仲裁。
4. `can_bridge_node` 每收到一条 `/chassis/mcu_command`，就编码并写一帧 CAN。它不改 `seq`，
   不重发，不自行生成 STOP，不按 `mode` 解释 `A/B/C`。
5. 没有收到电脑数据报时，接口节点和 CAN 桥都不会产生下行命令。电脑停止发送后，
   MCU 按自身固件的 300 ms 心跳规则处理；这是 MCU 的现有行为，不是树莓派节点生成的 STOP。

**`seq` 路径：** UDP 数据报的 `seq` → `McuChassisCommand.seq` → `/chassis/mcu_command`
的 `seq` → CAN 字节 1。全程不递增、不替换。若电脑重复发同一个 `seq`，树莓派也逐帧转发，
不在 ROS 层去重。

## UDP 输入

QoS 和 Topic 见上表；输入节点通过定时轮询非阻塞读取 UDP socket，这只是收包方式，不产生
无输入时的命令。参数：

| 参数 | 默认值 |
|---|---|
| `udp_listen_address` | `0.0.0.0` |
| `udp_port` | `5005` |
| `receive_poll_period_ms` | 5 |

端口 5005 是可修改的默认值，不是 MCU 协议内容。长度不是 8 的空数据报、短数据报、
长数据报直接丢弃，不产生默认命令。

## CAN 帧与反馈

- 下行：`0x100`，29 位扩展数据帧（SocketCAN 中加 `CAN_EFF_FLAG`），DLC=8，经典 CAN，
  非 CAN FD，非远程帧。数据字段由 `protocol::encodeCommand()` 按小端生成。
- 上行：只接受 `0x101`、29 位扩展数据帧、DLC=8、非远程帧、非错误帧。其他 ID、11 位帧和
  错误 DLC 丢弃，不发布反馈。
- 反馈消息 `ChassisFeedback` 字段：`header`、`int16 x_mm`、`int16 y_mm`、
  `int16 yaw_centi_deg`。保留世界系整数精度；`header.stamp` 为树莓派接收时间。
- 反馈第 6~7 字节即使非零也不导致拒帧，ROS 消息不携带保留位。协议本身没有速度、模式、
  错误码或命令 ACK。
- `can_interface` 默认 `can0`，节点启动时打开并绑定。启动时接口不存在会报错退出；运行时
  写失败只记录限频告警并放弃该帧，下一条电脑帧到来时会再次尝试。不自动重新打开接口，
  不配置比特率、bus-off 恢复、设备树或内核模块。

## 实现边界

- `protocol.hpp` / `protocol.cpp`：不依赖 ROS 的 8 字节命令编解码和反馈解码；固定 ID、
  DLC 常量。原样处理所有 `int16`，不按 `mode` 解释或限幅。
- `udp_command.hpp`：校验 UDP 数据报长度并复用命令解码。
- `can_frame_codec.hpp` / `can_frame_codec.cpp`：不依赖 SocketCAN 头文件的经典 CAN 帧规则；
  生成 `0x100` 扩展数据帧，筛选 `0x101` 扩展反馈帧。
- `can_bridge_node.cpp`：只在这里使用 Linux `PF_CAN`/`CAN_RAW`、`struct can_frame` 和
  `CAN_EFF_FLAG` 等标志。
- SPI-CAN 必须由硬件对应的 Linux 内核驱动和设备树 overlay 创建 `can0`；ROS 节点只打开
  SocketCAN 接口，不访问 SPI 设备，也没有 SPI ROS 节点。
- CAN 接口名参数是 `can_interface`，接收反馈轮询周期参数是 `receive_poll_period_ms`。
  `udp_command.hpp`、协议库和信封库都可脱离 ROS 在宿主上编译测试。

## Package 目录

```text
src/chassis_communication/
├── CMakeLists.txt
├── package.xml
├── msg/
│   ├── McuChassisCommand.msg
│   └── ChassisFeedback.msg
├── include/chassis_communication/
│   ├── protocol.hpp
│   ├── udp_command.hpp
│   └── can_frame_codec.hpp
├── src/
│   ├── protocol.cpp
│   ├── can_frame_codec.cpp
│   ├── command_input_node.cpp
│   ├── chassis_interface_node.cpp
│   └── can_bridge_node.cpp
├── config/
│   ├── command_input.yaml
│   └── can_bridge.yaml
├── launch/chassis.launch.py
└── test/
    ├── test_protocol.cpp
    ├── test_udp_command.cpp
    └── test_can_frame.cpp
```

launch 仅支持覆盖 `can_interface` 和 `udp_port` 两个启动参数，不加载接口节点配置。

## 当前明确未实现

输入超时 STOP、输出 `seq` 生成/心跳、定时重发、`seq` 去重、指令仲裁、单源选择、
`/cmd_vel` / Twist 接入、CAN 接口自动重连、设备树自动配置。

## 验证状态

宿主上 3 个 CTest 测试程序通过（协议 14 项、UDP 5 项、CAN 信封 12 项，Windows MSVC
C++17）。三个 ROS 节点尚未在树莓派或 Linux ROS 2 Humble 上编译或运行；vcan 和真实
SPI-CAN 硬件未验收。具体步骤见 [树莓派构建与单帧验收](raspberry-pi.md)。
