# 树莓派工作区交接文档（mzy-pi）

> **用途**：新对话先读这一份，30 秒恢复树莓派环境上下文。
> **最后更新**：2026-12-23（环境信息核对日期 2026-12-18；状态会变，动手前按“复核命令”确认）
> **写作时状态**：树莓派已装好 LXQt 桌面 + ROS 2 Humble，可直接 SSH / 接屏使用

---

## 0. 协作约定（重要）

- **不要擅自改设备配置**：`/boot/firmware/*`、`/etc/netplan/*`、`/etc/NetworkManager/*`、路由器、账户、软件源等，先说明改什么、为什么，等用户确认。
- 给步骤时命令**展开写全**（完整 IP、完整路径、完整参数），说清在哪敲、敲完应看到什么。
- 用户要的是**学习**，能自己敲的不要代跑；代跑之前先问。
- **不记录明文密码**：WiFi 密码、树莓派登录密码、路由器管理密码都不写进本文件。
- 树莓派上 `sudo` 需要密码（`mzy` 的登录密码）；AI 代跑前先征得同意。
- 受摄像头/文件夹/屏幕限制，SSH 登录方式见第 2 节。

---

## 1. 硬件与系统

| 项 | 值 | 复核命令 |
|---|---|---|
| 型号 | Raspberry Pi 4 Model B Rev 1.5，4 GB 内存 | `cat /sys/firmware/devicetree/base/model` |
| 存储 | 64 GB microSD（根分区已扩到 57 G） | `df -h /` |
| 屏幕 | 1024×600 HDMI 小屏（**无 EDID**，靠 cmdline 强制分辨率） | 见 4.1 |
| 系统 | Ubuntu 22.04.5 LTS (jammy) aarch64，无桌面起源的 Server 镜像 | `lsb_release -ds` |
| 内核 | 5.15.0-1061-raspi | `uname -r` |
| 主机名 | `mzy-pi` | `hostname` |
| 账号 | `mzy`（组：sudo, adm, dialout, plugdev；密码用户自己保管） | `id mzy` |
| SSH | OpenSSH 8.9p1，允许密码登录（`ssh_pwauth: true`） | `sshd -T \| grep passwordauth` |
| 桌面 | LXQt 0.17.0 + LightDM + xfwm4 | 见第 4 节 |
| ROS | ROS 2 Humble（`/opt/ros/humble`） | 见第 5 节 |

---

## 2. 怎么连

### 主用：WiFi 207 局域网 SSH

- 树莓派 WiFi（`wlan0`）连 SSID `207`，MAC `2c:cf:67:40:f4:f6`
- 固定地址：`192.168.5.89/24`，网关 `192.168.5.1`（已在中兴路由器做 DHCP 静态绑定）
- 有线口 `eth0`：MAC `2c:cf:67:40:f4:f5`（没插线时 `nmcli` 显示 unavailable 是正常的）

```bash
ssh mzy@192.168.5.89
```

> **2026-12-23 起网络由 NetworkManager 管理**：netplan 只剩一个 `renderer: NetworkManager` 桩，`systemd-networkd` 已停用，cloud-init 网络管理已禁用（见 3.1）。WiFi 配置在 `/etc/NetworkManager/system-connections/`（root 600），用 `nmcli connection show` 查看。

### WiFi 优先级（2026-12-23 配）

NetworkManager 按 `connection.autoconnect-priority` 从高到低自动选可用的 WiFi：

| 连接名 | SSID | 优先级 | 状态 |
|---|---|---|---|
| `win-hotspot` | `战斗机 8529`（Windows 移动热点） | 50 | 已配；密码见 Windows 设置，改完后要在树莓派同步 |
| `phone-hotspot` | 待定 | 待定（建议 60） | **尚未配**（等手机热点 SSID/密码） |
| `home-207` | `207` | 10 | 已配，最低（室内兜底） |

- 2026-12-23 用户定的方向：**网线 > 热点 > 207**（小车要移动，不能只依赖室内 207）。目前已配的热点只有 `win-hotspot`；手机热点加进来后建议优先级高于它（60，待确认）。
- `autoconnect-priority` 只在**同一设备**的候选连接间排序；eth0 与 wlan0 是两个设备，插上网线就会自动激活 `eth0-direct`（与 WiFi 可同时在线，`ipv4.never-default yes` 不抢 WiFi 的默认路由）。所以“网线优先”靠的是“插上就用 `192.168.50.1`”，不是优先级数字；若要做到“插网线时自动断开 WiFi”，得另加脚本，目前没做。
- 目前 WiFi 自动连网顺序：`win-hotspot`（50）→ `home-207`（10）；手机热点配好后会插在最前面（建议 60）。
- `autoconnect-priority` 只在自动选网时生效；**手动切到某个连接后会保持，不会自己切回更高优先级的**：
  - 切到电脑热点：`sudo nmcli connection up win-hotspot`（树莓派 IP 变 `192.168.137.x`，2026-12-23 实测 `.129`，网关 `192.168.137.1`）
  - 切回 207：`sudo nmcli connection up home-207`
  - 切换时 SSH 会断十几秒；切到热点后 `mzy-pi.local` 也能解析到新 IP。
- Windows 移动热点会因电脑睡眠/重启而关闭（Windows 设置里还有“无设备连接时自动关闭”）。2026-12-23 实测可用 WinRT `NetworkOperatorTetheringManager.StartTetheringAsync()` 从 PowerShell 打开；热点密码在 Windows 改过后要同步：`sudo nmcli connection modify win-hotspot wifi-sec.psk '<新密码>'`。
- 手机热点配好后类似：`sudo nmcli connection add type wifi ifname wlan0 con-name phone-hotspot ssid '<SSID>' wifi-sec.key-mgmt wpa-psk wifi-sec.psk '<密码>' connection.autoconnect yes connection.autoconnect-priority 25 ipv4.method auto ipv6.method ignore`。
- 树莓派自建 AP 热点 + “先开热点 N 分钟没人连再切 WiFi”的定时脚本 **尚未做**。

### 更省事：mDNS 主机名（换 WiFi 也能用，同一局域网即可）

已装 `avahi-daemon`（随 LXQt 依赖装上，active），Windows 端已实测能解析并登录：

```bash
ssh mzy@mzy-pi.local
```

> 注意：Windows 的 `Resolve-DnsName mzy-pi.local` 查不到是正常的（那是普通 DNS）；`ping mzy-pi.local` 和 `ssh` 走 mDNS，是通的。
>
> 2026-12-23：Avahi 启动时曾报 host name conflict 变成 `mzy-pi-2.local`；`sudo systemctl restart avahi-daemon` 后已恢复 `mzy-pi.local`（Windows ping 实测通）。

### 当前 WiFi 环境

- 路由器：中兴 ZXHN E2631，管理页 `http://192.168.5.1`（管理账号 `admin`，密码用户知道，不记录）
- 局域网：`192.168.5.0/24`，DHCP 池 `192.168.5.2–254`
- 用户 Windows 电脑：WiFi `207`，DHCP 地址（2026-12-23 实测 `192.168.5.152`，不是固定的）
- 静态绑定条目：Name `mzy-pi`，MAC `2c:cf:67:40:f4:f6` → IP `192.168.5.89`，网关 `192.168.5.1`（路由器内部 `DEV.V4DHCP.Server.Pool1.Bind1`）

### VS Code Remote-SSH（2026-12-29 修过 DNS）

- 报错 `LocalDownloadFailed (未能下载 VS Code 服务器(Failed to fetch))` 的原因：路由 DNS 对 `vscode.download.prss.microsoft.com` 拒绝解析，树莓派上 VS Code 的 `wget` 和 Windows 本地下载都失败（不是 SSH 或系统不兼容）。
- 修法：在树莓派 `/etc/hosts` 加了固定解析（也写进 `/etc/cloud/templates/hosts.debian.tmpl`，防 cloud-init 重启覆盖）：
  - `218.92.226.1 vscode.download.prss.microsoft.com`
  - `150.171.110.68 update.code.visualstudio.com`
- 已验证 `wget --spider` 从 302 跟到 200，`vscode_cli_linux_arm64_cli.tar.gz` 约 6.4 MB。以后若又报 Failed to fetch，先查 `getent hosts ...`；CDN IP 变了要用 DoH 重新解析后更新（路由器 DNS 不可靠）。

### 网线直连兜底（2026-12-23 已配，还没有网线、未实插验证）

- 树莓派端是 NetworkManager 连接 `eth0-direct`：`192.168.50.1/24`，`ipv4.never-default yes`，autoconnect yes，priority 100。**只有插上网线（carrier 出现）才会激活**；没插线时 `eth0` 没有 IP 是正常的（原来 netplan 的 ignore-carrier 静态地址在切 NM 时已去掉）。
- 另保留 `eth0-dhcp`（DHCP，autoconnect no）。以后网线插路由器想用有线拿 IP：`sudo nmcli connection up eth0-dhcp`（会切掉 eth0-direct；要恢复直连就 `sudo nmcli connection up eth0-direct`）。
- 电脑端：用网线直连时，给有线网卡 `以太网 3`（Realtek PCIe GbE Family Controller）临时设 `192.168.50.2/24`，**网关留空**。WiFi 照常上网，只有 192.168.50.0/24 走网线 → `ssh mzy@192.168.50.1`。
  - 工作区脚本：`tools\eth-direct-on.cmd`（开，弹 UAC 点是）、`tools\eth-direct-off.cmd`（用完恢复 DHCP）；也可管理员 PowerShell 跑 `tools\eth-direct.ps1 -Mode on|off`。
- 备份：`/home/mzy/net-backups/20261223-ethernet-fallback/`（加静态 eth0 前的 netplan/network-config）和 `/home/mzy/net-backups/20261223-nm-switch/`（换 NM 前的 netplan、network-config、cloud-init 配置；含明文 WiFi 密码，别外传）。

---

## 3. 启动与磁盘配置

### 3.1 SD 卡引导分区写入的 cloud-init 配置（2026-12-18）

- 引导分区在 Windows 显示为 `E:\`（卷标 `system-boot`，FAT32 512 MB）；原文件备份在工作区 `sd-backup-20261218/`
- `user-data`：主机名 `mzy-pi`、用户 `mzy`（SHA-512 密码哈希、组 sudo/adm/dialout/plugdev、`lock_passwd: false`）、`ssh_pwauth: true`、`chpasswd.expire: false`、`runcmd: systemctl enable --now ssh`
- `network-config`：2026-12-23 起已改成只有 `renderer: NetworkManager` 的桩（与 `/etc/netplan/50-cloud-init.yaml` 一致），并写了 `/etc/cloud/cloud.cfg.d/99-disable-network-config.cfg`（`network: {config: disabled}`）禁用 cloud-init 网络；`systemd-networkd` 也已 disable --now。**改 WiFi 现在用 nmcli**。原始网络配置在 `/home/mzy/net-backups/20261223-nm-switch/network-config.before`（含 `207` 凭据）。
- `meta-data`：保持镜像原样（`dsmode: local`）

### 3.2 显示相关（已改，备份都在）

| 文件 | 改动 | 备份 |
|---|---|---|
| `/boot/firmware/config.txt` | 末尾 `[all]` 段加 `dtoverlay=vc4-kms-v3d`（第 47 行） | `config.txt.bak-20261218` |
| `/boot/firmware/cmdline.txt` | **单行**末尾追加 ` video=HDMI-A-1:1024x600M@60`（屏幕无 EDID，原只识别 640×480） | `cmdline.txt.bak-20261218` |

> `cmdline.txt` 必须是**一行**（换行后内容会被固件忽略）；改之前用 `cat -A` 检查。

### 3.3 系统的 apt 源

- Ubuntu 系统源：仍是官方 `http://ports.ubuntu.com/ubuntu-ports jammy`（下载约 400–800 KB/s；实测清华 `mirrors.tuna.tsinghua.edu.cn/ubuntu-ports` 约 576 KB/s，差距不大，未换）
- ROS 2 源：`/etc/apt/sources.list.d/ros2.list`：
  `deb [arch=arm64 signed-by=/usr/share/keyrings/ros-archive-keyring.gpg] https://mirrors.tuna.tsinghua.edu.cn/ros2/ubuntu jammy main`
- ROS 公钥：`/usr/share/keyrings/ros-archive-keyring.gpg`

---

## 4. 桌面环境（LXQt）

### 4.1 显示状态复核

```bash
ls /sys/class/drm                          # 应有 card1-HDMI-A-1
cat /sys/class/drm/card1-HDMI-A-1/status   # connected
cat /sys/class/drm/card1-HDMI-A-1/modes    # 应包含 1024x600
cat /sys/class/graphics/fb0/name           # vc4drmfb
cat /sys/class/graphics/fb0/virtual_size   # 1024,600
systemctl is-active lightdm                # active
```

### 4.2 装了什么

- 桌面包（`apt-get install --no-install-recommends`）：`lxqt`、`lightdm`、`lightdm-gtk-greeter`、`xserver-xorg`、`xinit`
- 补装：`accountsservice`（让 LightDM 登录界面能列出 mzy）
- 窗口管理器：`xfwm4`（LXQt 会话里实际在跑的 WM）
- 默认 display-manager：`/etc/X11/default-display-manager` = `/usr/sbin/lightdm`；会话文件 `/usr/share/xsessions/lxqt.desktop`（`Exec=startlxqt`）
- 登录后运行的进程：`lxqt-session`、`xfwm4`、`pcmanfm-qt --desktop`、`lxqt-panel`、`lxqt-globalkeysd`、`lxqt-notificationd`、`lxqt-policykit-agent`、`lxqt-runner`、`lxqt-powermanagement`
- 桌面空载内存：整机 used 约 0.4 GB / 3.8 GB（不含 RViz 等大程序）
- 登录：LightDM 登录界面选 `mzy` 输密码；或 SSH 后命令行操作，不需要桌面

### 4.3 踩过的坑（别再犯）

- **不要**装 `lxqt` 不带 `--no-install-recommends`：会拉 793 个包（537 MB），包含 Firefox snap 等；firefox snap 在 `snap install` 阶段卡十几分钟，还会让 dpkg 中断。
- 如果 dpkg 被中断：`dpkg --remove --force-remove-reinstreq <包名>` → `dpkg --configure -a` → `apt-get -f install` 修复。
- Xorg 报 `Failed to load module "fbdev"` 是正常的（没装 xf86-video-fbdev，走的是 modesetting）。
- 遗留：snap 版 `firefox` 还装着没用到（可 `sudo snap remove firefox`）；`/usr/share/lxqt/windowmanagers.conf` 里一堆 WM 名称粘连显示是文件本身格式问题，不用管。

### 4.4 打开终端

左下角 LXQt 菜单 → 终端/QTerminal；或在 Windows 直接 SSH。

---

## 5. ROS 2 Humble

- 安装包：`ros-humble-desktop` + `ros-dev-tools`
- 环境：`source /opt/ros/humble/setup.bash` 已追加到 `/home/mzy/.bashrc`；**交互式 SSH/终端自动生效**，非交互命令需自己 source。另外 `ROS_DOMAIN_ID=42` 也在 `.bashrc` 里，电脑端要设同一个；`.bashrc` 末尾还有条件 source `~/ros2_ws/install/setup.bash`（有工作区 overlay 就会加载）
- 校验：

```bash
echo $ROS_DISTRO            # humble
ros2 pkg list | wc -l       # 337（2026-12-23 装完 Nav2/CAN 后）
rviz2 --help | head -3
ros2 run demo_nodes_cpp talker    # 冒烟测试会持续发 Hello World，Ctrl+C 停
```

- 已具备（2026-12-23 核过）：`rviz2`、`rqt`、`ros2` CLI、`colcon`（/usr/bin/colcon）、`rosdep`、`rosbag2`、`turtlesim`、`python3-opencv`（cv2 4.5.4）、`ros-humble-cv-bridge`、`ros-humble-image-transport`、`ros-humble-depthimage-to-laserscan`、`ros-humble-laser-geometry`、`ros-humble-joy`、`ros-humble-teleop-twist-joy`、`ros-humble-teleop-twist-keyboard`、`ros-humble-tf2-*`、`ros-humble-urdf`、`ros-humble-robot-state-publisher`、`python3-serial` 3.5
- 规划的两块用途：① 2D LiDAR SLAM（slam_toolbox）+ Nav2；② PC 发指令 → ROS 2 转发节点 → USB-CAN → 下位 MCU
- **2026-12-23 已装**（`apt-get --no-install-recommends`，rc=0）：`ros-humble-navigation2` + `ros-humble-nav2-bringup` 1.1.20、`ros-humble-slam-toolbox` 2.6.10、`ros-humble-robot-localization` 3.5.5、`ros-humble-imu-tools` 2.1.6、`ros-humble-twist-mux` 4.3.0、`ros-humble-xacro` 2.1.1、`ros-humble-can-msgs` 2.0.0、`ros-humble-ros2-socketcan` 1.4.0、`ros-humble-usb-cam` 0.8.1、`python3-can` 3.3.2、`can-utils` 2020.11。安装日志：`/home/mzy/setup-logs/ros-nav2-can-install-20261223.log`
- **还没装**：`ros-humble-vision-opencv`、`mediamtx`、激光雷达驱动（看型号）、`ros-humble-rmw-cyclonedds-cpp`（可选）等
- **工作区**：`/home/mzy/ros2_ws`（`src/` + 空 `colcon build` 生成的 build/install/log + README.md；目前 **0 个包**，还没写代码）。规划里边放 `robot_bringup`（launch/URDF/参数）、`can_bridge`（`/cmd_vel` ↔ CAN）
- 还没插任何 USB 外设（lsusb 只有 hub，无 `/dev/ttyUSB*`，无 `can0`）。内核已有 CAN 模块：`gs_usb`、`slcan`、`can`、`can_raw`、`vcan`。**USB-CAN 适配器型号、下位 MCU 的 CAN 协议/波特率、是否有轮速/IMU 反馈，待用户提供后再决定驱动和桥接节点**
- 安装 `/home/mzy/setup-logs` 有全部安装脚本和日志（phase1*.sh / phase2.sh 等），可删

---

## 6. 现在能干什么 / 边界

- 1024×600 小电脑：桌面、文件管理、终端、RViz2、rqt
- ROS 2 开发/主控：写节点、`colcon build`、launch、rosbag2；接 USB 摄像头、USB 串口舵机/机械臂（mzy 在 `dialout` 组）
- 网络服务：SSH、可装 RTSP 推流/Web/MQTT
- 局限：4 GB 内存 + SD 卡；别跑大型 Gazebo 仿真/大模型；SD 卡少大量写入、重要东西勤备份
- 因为板载 WiFi 同一时刻只能当 STA 或 AP，做“树莓派热点”时不能同时连 207；想并行需要 USB WiFi 网卡

---

## 7. 待办 / 下一步想法

| 项 | 状态 |
|---|---|
| 视觉相关 | 已装 `ros-humble-cv-bridge`、`ros-humble-usb-cam`（2026-12-23）；`ros-humble-vision-opencv` 未装（可选） |
| 换 NetworkManager 管理多 WiFi | 2026-12-23 已做：`home-207`(10) / `win-hotspot`(50)，热点>207；手机热点暂不配；树莓派 AP 热点未做 |
| 装 Nav2 + slam_toolbox + robot_localization + twist_mux + xacro 等 | **2026-12-23 已装**（ROS 包 273→337）；还没写 launch/参数/代码 |
| USB-CAN 桥（can-msgs / ros2-socketcan / python3-can / can-utils） | 工具库已装（2026-12-23）；桥接节点未写，等 USB-CAN 型号 + MCU CAN 协议 |
| 建 `~/ros2_ws`（bringup/URDF/CAN 桥节点） | 骨架已建（`~/ros2_ws`，0 个包）；`ROS_DOMAIN_ID=42` 已设 |
| 系统 apt 源换清华 `ubuntu-ports` | 未做，用户决定 |
| 清理 snap firefox | 未做 |
| 路由器绑定有线 MAC `2c:cf:67:40:f4:f5` | 未做（改插网线时再做） |
| 改掉弱密码（123） | 建议做 |

---

## 8. 新对话开场模板

```
我在搞树莓派 4B（Ubuntu 22.04.5，主机名 mzy-pi）。
【先读环境文档】D:\project\mzy-pi\PI_CONTEXT.md

【连接】Windows 和树莓派都在 WiFi 207 下时：ssh mzy@192.168.5.89（或 ssh mzy@mzy-pi.local）
树莓派 sudo 需要密码，先问我再代跑。
不要擅自改树莓派的 /boot/firmware、/etc/netplan、账户、软件源、路由器设置；先说明再等我确认。
命令展开写全，我要学着自己敲。

我的需求：<写这里>
```
