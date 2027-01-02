# 树莓派构建与单帧转发验收

目标只有一个：电脑发一个 8 字节 UDP 帧，树莓派收到后发出恰好一帧 CAN。
所有树莓派命令在 `mzy@mzy-pi` 的 Bash 中执行，源码位置是
`/home/mzy/ros2_ws/src/chassis_communication`。

标有 `sudo` 的步骤由你手动执行；仓库不修改系统配置、设备树或内核模块，也不记录密码。

## 1. 构建和三节点检查

确保以下文件已从本工作区同步到树莓派：
`/home/mzy/ros2_ws/src/chassis_communication/package.xml`。

```bash
source /opt/ros/humble/setup.bash
cd /home/mzy/ros2_ws
colcon build --symlink-install --packages-select chassis_communication
source /home/mzy/ros2_ws/install/setup.bash
ctest --test-dir /home/mzy/ros2_ws/build/chassis_communication --output-on-failure
```

预期看到 `100% tests passed, 0 tests failed out of 3`。再检查安装结果：

```bash
ros2 interface show chassis_communication/msg/McuChassisCommand
ros2 pkg executables chassis_communication
test -f /home/mzy/ros2_ws/install/chassis_communication/share/chassis_communication/launch/chassis.launch.py && echo LAUNCH_OK
```

预期能看到 `McuChassisCommand` 的 `header/mode/seq/a/b/c` 六个字段、三个可执行程序
（`command_input_node`、`chassis_interface_node`、`can_bridge_node`）和 `LAUNCH_OK`。

## 2. 无硬件 vcan 验收

### 2.1 创建 vcan0（需要你手动执行 sudo）

```bash
sudo modprobe vcan
sudo ip link add dev vcan0 type vcan
sudo ip link set dev vcan0 up
ip link show dev vcan0
```

如果 `ip link add` 报 `File exists`，说明 vcan0 已存在，只执行
`sudo ip link set dev vcan0 up` 后继续。预期最后的输出包含 `vcan0` 和 `UP`。

### 2.2 启动三节点

终端 A：

```bash
source /opt/ros/humble/setup.bash
source /home/mzy/ros2_ws/install/setup.bash
ros2 launch chassis_communication chassis.launch.py can_interface:=vcan0 udp_port:=5005
```

预期日志出现 UDP 监听 `0.0.0.0:5005`、接口节点从
`/chassis/remote_command` 原样转发到 `/chassis/mcu_command`，以及
`Opened SocketCAN interface vcan0`。这次启动没有输入超时逻辑，也没有定时命令发送。

### 2.3 发一个 UDP 包，检查一帧 CAN

终端 B 开始观察 vcan：

```bash
candump vcan0
```

在没有电脑数据时，终端 B 不应出现 `0x100` 命令帧。保持它运行，在终端 C 只发送
一个 UDP 数据报：

```bash
python3 - <<'PY'
import socket
import struct

sender = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
payload = struct.pack("<BBhhh", 4, 7, 250, -100, 1571)
sender.sendto(payload, ("127.0.0.1", 5005))
sender.close()
print("sent", len(payload), "bytes")
PY
```

预期终端 C 打印 `sent 8 bytes`；终端 B 出现**恰好一帧**：

- ID：`0x100`，29 位扩展数据帧；
- DLC：8；
- 数据：`04 07 FA 00 9C FF 23 06`（模式 4，`seq=7`，`A=250`，`B=-100`，`C=1571`）。

持续观察至少 1 秒，不应再出现第二帧，也不应出现自动生成的 STOP。树莓派在电脑停止
发送后不补发任何命令；接上真实 MCU 时，由其自身 300 ms 超时处理心搏。

这是本机回环测试。电脑与树莓派分开时，电脑端发相同的 8 字节数据报、目标改为树莓派
IP 和端口 5005。每次收到一个数据报，树莓派只转发一帧，原样保留电脑的 `seq`。

### 2.4 反馈方向（保留的原接口）

终端 D 先等待一条反馈：

```bash
source /opt/ros/humble/setup.bash
source /home/mzy/ros2_ws/install/setup.bash
ros2 topic echo --qos-reliability best_effort --once /chassis/feedback
```

终端 E 注入一条合法的 `0x101` 扩展帧：

```bash
python3 - <<'PY'
import socket
import struct

payload = bytes.fromhex("D204C9FD28230000")
frame = struct.pack("=IB3x8s", 0x80000101, 8, payload)
sender = socket.socket(socket.AF_CAN, socket.SOCK_RAW, socket.CAN_RAW)
sender.bind(("vcan0",))
sender.send(frame)
sender.close()
PY
```

预期终端 D 输出 `x_mm: 1234`、`y_mm: -567`、`yaw_centi_deg: 9000`。
`0x80000101` 是 `0x101 | CAN_EFF_FLAG`，字段为小端。反馈接收不影响命令单帧转发。

测试结束在终端 A、B 分别按 Ctrl+C 停止 launch 和 `candump`。`vcan0` 重启后会消失。

## 3. 真实 can0 的前提（SPI-CAN）

实际硬件必须由 Linux 内核的 SPI-CAN 驱动和设备树 overlay 先创建 `can0`。ROS 节点
只打开这个 SocketCAN 接口，不访问 `/dev/spidev*`，也不加载驱动。

`/boot/firmware/config.txt` 里的 `dtoverlay`、晶振频率、SPI 速率和中断引脚取决于实际
SPI-CAN HAT。现有资料没有 HAT 型号、控制器芯片和板级参数，因此本仓库不猜测可直接执行
的 overlay 行，也没有改动设备树。补齐 HAT 资料后，按厂商说明修改并重启。

重启后确认：

```bash
ip -details link show can0
lsmod | grep -E 'can|mcp|spi'
```

接口存在后，由你手动设置为经典 CAN、1 Mbit/s 并启用：

```bash
sudo ip link set can0 down
sudo ip link set can0 type can bitrate 1000000
sudo ip link set can0 up
ip -details -statistics link show can0
```

预期能看到 `can state ERROR-ACTIVE` 和 `bitrate 1000000`。总线两端各需终端电阻，
树莓派与 STM32 必须共地。只有一端或没有 ACK 时出现错误计数、ERROR-PASSIVE 或 bus-off
不代表节点代码正确，先检查物理层。

可选的内核 bus-off 自动恢复（由你决定是否启用）：

```bash
sudo ip link set can0 down
sudo ip link set can0 type can bitrate 1000000 restart-ms 100
sudo ip link set can0 up
```

硬件启动命令只需换接口名：

```bash
source /opt/ros/humble/setup.bash
source /home/mzy/ros2_ws/install/setup.bash
ros2 launch chassis_communication chassis.launch.py can_interface:=can0 udp_port:=5005
```

然后用 `candump can0` 和单帧 UDP 脚本检查真实收发；用
`ros2 topic echo --qos-reliability best_effort /chassis/feedback` 检查上报。
真实 SPI-CAN HAT/STM32 联调目前未完成。

## 4. 常见检查

- `ros2: command not found`：先执行两行 `source`。
- `SocketCAN interface 'can0' not found`：先用 `vcan0`，或确认 `can0` 已由内核/设备树
  创建并 `up`。
- UDP `bind(...:5005)` 失败：检查旧节点是否占用端口；可以改 `udp_port:=...`，电脑端须一致。
- `candump` 看不到帧：确认 vcan0 已 `up`、三节点仍运行；单帧测试不要用 11 位标准帧。
- 没有 `/chassis/feedback`：先运行 echo 再注入反馈，并指定 `--qos-reliability best_effort`。
