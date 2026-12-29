# IMU Matrix

基于微雪 **ESP32-S3-Matrix**，实机确认 4 MB Flash、2 MB PSRAM 和 QMI8658C 六轴传感器。v6 固件写入板载 Flash，通电后独立完成校准、姿态解算、点阵提示和 BOOT 按键检测。原固件备份仅保存在本机的 `docs/flash-backups/`。

## 上位机读取

通过 USB-C 数据线连接主机。使用 USB 串口（115200、8N1），每个新姿态自动发送一行 `RPY,Roll,Pitch,Yaw,采样毫秒数`。只需读取以 `RPY,` 开头的行，三个角的单位均为度。串口同一时间只打开一次，先退出其他监视器。

安装 Python 3.10+ 和 `pyserial` 后，在仓库根目录运行以下命令。省略 `--once` 可持续打印三列数值。也可以单独复制 [read_angles.py](scripts/read_angles.py) 到工控机，使用 `--port` 指定端口。

```bash
python3 imu_matrix/scripts/read_angles.py --once
python3 imu_matrix/scripts/read_angles.py --grip
python3 imu_matrix/scripts/read_angles.py --rate
```

加 `--grip` 可同时读取 Roll、Pitch、Yaw 和 Grip 四列。运行时按住 BOOT，Grip 指令为 60°，松开回到 0°。按下和松开各消抖 30 ms。板子通过同一 USB 串口独立发送 `GRIP,角度,毫秒数`，不直接驱动夹爪。程序接入方法见[上位机接口](scripts/README.md#上位机接口)。

## 点阵指示

上电自检后保持静止约 2 秒。中央白色梯形窄边朝前，前排 2 颗灯，底排 4 颗灯。角落的蓝点表示校准中，蓝点消失后即可转动。只有红点时表示采样失效。下表以窄边方向为上，整行或整列黄线均连续点亮 8 颗灯。

| 量 | 默认范围 | 超过正值 | 超过负值 |
| --- | --- | --- | --- |
| Roll | ±315° | 右侧两个向右的黄色三角形 | 左侧两个向左的黄色三角形 |
| Pitch | ±75° | 顶部一行 | 底部一行 |
| Yaw | ±80° | 左侧一列 | 右侧一列 |

等于限值时不提示。多轴可以同时触发。Roll 的两个黄色三角形各占三颗灯，与 Yaw 同侧时向内移一列。以上仅为提示，不会限制运动。

修改 [config/limits.json](config/limits.json) 的三个正整数限值后，运行 `python3 imu_matrix/scripts/attitude.py --config` 即可在本次供电期间使用。需要上电默认生效时，按[固件说明](firmware/README.md)重新构建并烧录。中央方向标记固定，无需配置。

## 终端查看姿态

接好 USB-C，关闭其他串口监视器。在仓库根目录运行以下命令，保持板子静止直到出现读数。

```bash
python3 imu_matrix/scripts/attitude.py
```

Roll 翻面放平为零位，保留 +180° 偏移和 −1 倍率。运动时主要跟踪绕板子自身 X 轴的扭转，静止后用重力方向修正。Roll、Pitch、Yaw 跨过 180° 后均可继续显示 181°、182°，反向转动时读数减小。终端、USB 数据和点阵告警使用同一组三轴角度。静止重校准只将 Yaw 置零，重开终端保留板端读数。按 Ctrl+C 退出。复合运动的限制和重校准见[工具说明](scripts/README.md#实时姿态)。

## 目录

沿用 `bluetooth_homekit` 的 `firmware / scripts / docs` 分层，固件内再按职责拆分：

```text
imu_matrix/
├── config/limits.json          # 三轴告警限值
├── firmware/
│   ├── README.md
│   ├── firmware.ino          # Arduino 工程入口
│   └── src/
│       ├── board/board_config.h  # 板级引脚、点阵尺寸、IMU 身份常量
│       ├── imu/                 # QMI8658C 采样、姿态融合和三轴角度展开
│       ├── matrix/              # RMT 点阵驱动、坐标与告警图案
│       └── app/                 # BOOT 按键、串口、诊断和模式切换
├── scripts/
│   ├── inspect_usb.py           # USB / 串口检查，不打开串口
│   ├── install_arduino.sh
│   ├── board_config.sh         # 编译 / 烧录共用的板卡配置
│   ├── build_diagnostics.sh
│   ├── flash_diagnostics.sh
│   ├── read_angles.py          # 上位机读取三轴角度、Grip 指令与 USB 测速
│   ├── attitude.py             # 实时 Roll、Pitch、Yaw、Grip
│   ├── onboard.py              # 读取板端姿态、校准及限值接口
│   ├── limits.py               # 配置校验和构建参数
│   └── check_runtime.py        # 串口日志与模式命令
├── tests/run.sh                # 板端算法、图案和串口协议回归测试
└── docs/
    ├── hardware.md              # 规格、引脚、能力与实机核验范围
    ├── sources.md               # 官方资料与证据索引
    ├── usb-inventory.json       # 本板 USB 和串口枚举记录
    ├── diagnostics-serial.txt   # v3 诊断固件启动与采样记录
    ├── motion-test-serial.txt   # 实际转动过程中的六轴数据
    ├── chip-info.txt            # ROM 芯片 / Flash 查询
    ├── flash-backups/           # 本机原固件备份、校验与恢复说明
    └── datasheets/
        ├── ESP32-S3-Matrix-Sch.pdf
        ├── QMI8658C_datasheet_rev_0.9.pdf
        └── SHA256SUMS
```

各固件模块包含独立实现及职责说明。构建环境固定为 Arduino CLI 1.5.1 / Arduino-ESP32 3.3.8，工具和构建产物由根目录 `.gitignore` 排除，版本库保留资料、备份校验值和恢复说明。原始 Flash 含蓝牙密钥，压缩备份仅保存在本机。

## 已确认的板型设计

| 部分 | 官方设计规格 |
| --- | --- |
| 主控 | ESP32-S3FH4R2，Xtensa LX7 双核，最高 240 MHz |
| 存储 | 4 MB Quad SPI Flash、2 MB Quad SPI PSRAM；内部 512 KB SRAM |
| 点阵 | 8×8，共 64 颗 WS2812B-0807 RGB LED；数据 GPIO14 |
| IMU | QMI8658C，三轴加速度计 + 三轴陀螺仪；I²C SDA11 / SCL12 |
| 无线 | 2.4 GHz Wi-Fi、Bluetooth LE |
| 其他 | USB-C、BOOT / RESET 按键、扩展排针、点阵 DOUT 扩展焊盘 |

以上来自官方原理图、微雪说明与芯片手册，完整证据见 [硬件调查](docs/hardware.md) 和 [资料索引](docs/sources.md)。当前已实现倾斜控制光点，后续可扩展像素图案、文字滚动、电子水平仪、摇动骰子或重力沙粒等应用。

## 本机连接

2026-10-26（Asia/Shanghai）主机扫描发现 Espressif `303a:1001`，USB 序列号 `D4:05:92:40:8E:64`，对应 `/dev/ttyACM0`。这是与先前 LCD 板不同的设备标识，但通用 USB 描述符本身不能证明具体板型。

用户 `nim3` 已加入 `dialout`，当前进程可读写串口。ROM 查询确认 ESP32-S3 v0.2、4 MB Flash、封装内 2 MB PSRAM；诊断固件识别 2 MB PSRAM，并对其中 1 MiB 执行两组读写测试通过。QMI8658C 实际地址为 `0x6B`，WHO_AM_I 为 `0x05`，六轴数据持续更新。Wi-Fi / BLE 被动扫描均成功；原固件中的 OPI PSRAM 报错在正确的 Quad 配置下消失。

重新检查 USB：

```bash
python3 imu_matrix/scripts/inspect_usb.py
python3 imu_matrix/scripts/inspect_usb.py --json
```

## 当前演示

默认进入姿态指示模式。BOOT 专用于 Grip。串口 `t`、`c`、`s`、`0` 分别切换倾斜光点、颜色、逐灯、熄灯，`g` 回到姿态指示。默认单颜色通道上限 **1/255**，黑色表示熄灭。倾斜光点模式沿用 **水平 = −传感器 Y、垂直 = 传感器 X**。

串口支持 `+` / `-` 调亮度、`0` 熄灯、`x` 交换控制轴、`u` / `v` 分别反转水平 / 垂直方向。运行时调整不写入 Flash，重启恢复上述默认值。所有 64 个索引已执行发送测试，用户已观察到光点；每颗灯的颜色和二维方向尚未逐一视觉标定。

构建、烧录、串口命令和实测范围见 [固件说明](firmware/README.md)。完整原固件及恢复步骤见 [备份说明](docs/flash-backups/README.md)。[诊断日志](docs/diagnostics-serial.txt) 记录的是旧版倾斜光点模式。
