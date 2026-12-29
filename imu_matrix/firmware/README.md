# 固件目录

本项目提供用于实机检查的 Arduino-ESP32 诊断固件：读取 QMI8658C、测试 PSRAM、低亮度驱动点阵，并进行 Wi-Fi / BLE 被动扫描。使用 core 自带的 Wire、RMT、Wi-Fi 和 BLE 库，没有额外第三方驱动依赖。

## 模块边界

| 目录 | 职责 |
| --- | --- |
| `src/board/` | 集中保存 ESP32-S3-Matrix 引脚和硬件常量 |
| `src/imu/` | QMI8658C 采样、静止校准、四元数融合和三轴角度展开 |
| `src/matrix/` | 点阵传输、亮度限制、告警判定、方向标记与边界图案 |
| `src/app/` | 消费 IMU 数据，生成图案和交互状态，安排采样与刷新 |

底层驱动读取板级配置，应用层通过模块接口使用采样数据和显示功能。IMU 驱动不直接控制灯珠，点阵驱动不读取传感器。

## 开发配置

工具链固定为 Arduino CLI 1.5.1、Arduino-ESP32 3.3.8，安装在本项目 `.tools/`。安装脚本只安装 ESP32-S3 所需的官方工具 / SDK 包，不安装其他芯片的编译器和库；下载包的官方 URL 与校验值不变。

本板目标芯片为 `esp32s3`，使用 **4 MB Flash、2 MB Quad SPI PSRAM**，Hardware CDC/JTAG，开机 USB CDC。通用 S3 板卡菜单中的 QSPI PSRAM 对应选项 `PSRAM=enabled`；分区为 `huge_app`（3 MiB 程序槽，无 OTA）。编译和烧录共用 `scripts/board_config.sh` 中的同一 FQBN。

## 构建与烧录

从仓库根目录执行：

```bash
bash imu_matrix/scripts/install_arduino.sh
bash imu_matrix/scripts/build_diagnostics.sh
bash imu_matrix/scripts/flash_diagnostics.sh
```

烧录会替换设备现有固件。脚本只允许当前已记录序列号 `D4:05:92:40:8E:64` 的板子，并在写入前验证原始 Flash 备份的 SHA256 和解压长度。原始 4 MiB Flash 已读取两次并核验一致。备份仅在本机保存，换机烧录前需按说明放回原文件，详见 [flash-backups](../docs/flash-backups/README.md)。

构建脚本先读取 [config/limits.json](../config/limits.json) 并校验，写入忽略的 `src/generated/limits.h`。使用脚本构建以确保默认限值与配置一致。产物位于 `firmware/build/`。原 [build-info.json](../docs/build-info.json) 和[硬件调查](../docs/hardware.md) 保留了 v3 的历史记录。

## 诊断内容与交互

- 启动打印芯片、Flash、PSRAM 容量；分配 1 MiB 外部 PSRAM，以两组地址相关图案执行读写核验。这不是整个 PSRAM 的压力测试。
- QMI8658C 在 SDA11 / SCL12 上依次探测 `0x6B`、`0x6A`，要求 WHO_AM_I 为 `0x05`，配置 ±4 g / ±512 dps、117.5 Hz、低通滤波，持续输出真实六轴数据和芯片温度。
- 点阵使用 GPIO14 的 RMT 800 kHz 传输。上电自检后进入姿态指示模式，角落校准点消失后开始判断超限。中央白色梯形的窄边 2 颗灯朝向逻辑第 0 行，底边 4 颗灯。按实物朝向，姿态图案统一旋转 180° 后送入驱动，对应状态字段 `guidance_offset_deg=180`。默认单颜色通道上限为 **1/255**，运行时最大可调至 16/255。
- Wi-Fi 与 BLE 仅扫描周边广播，输出发现数量，不连接网络、不配对、不打印其他设备名称 / MAC。扫描完成后关闭无线功能。
- USB 串口持续输出样本计数、I²C 错误、被丢弃的不一致采样、点阵发送帧数和发送错误。RMT 发送成功不等于已验证每颗灯的实际发光，灯色与二维映射仍需实物观察。

自检后，BOOT 专用于发送 Grip 指令，点阵模式通过下表中的串口命令切换。按下稳定 30 ms 后发送 60°，松开稳定 30 ms 后发送 0°。上电或复位时保持 BOOT 松开，以免进入下载模式。串口采用 115200 baud。v6 在 `STATUS` 中标记 `rpy_v=1 grip_v=1`，通过同一串口分别发送三轴角度和 Grip 指令，详见[上位机接口](../scripts/README.md#上位机接口)。

| 命令 | 功能 |
| --- | --- |
| `g` / `?` | 返回姿态指示 / 查询板端 `ATTITUDE` |
| `b` | 重新静止校准，保留 Roll 和 Pitch 圈数，重设 Yaw 零位 |
| `!L 315 75 80\n` | 按 Roll、Pitch、Yaw 顺序设置本次运行的限值，末尾为换行。成功返回 `LIMITS OK 315 75 80`，失败返回 `LIMITS ERROR`，不改原值 |
| `t` / `c` / `s` | 倾斜光点 / 红绿蓝 / 逐灯扫描 |
| `a` / `0` | 运行红绿蓝和逐灯测试后回到姿态指示 / 熄灯 |
| `o` | RGB / GRB 颜色顺序切换 |
| `r` / `z` | 旋转 90° / 切换逐行与蛇形映射 |
| `x` / `y` | 交换控制 X/Y / 同时反转控制两轴 |
| `u` / `v` | 单独反转控制水平 / 垂直方向 |
| `+` / `-` | 增加 / 降低单颜色通道上限，默认 1/255 |
| `i` / `h` | 当前状态 / 命令说明 |

当前点阵坐标默认采用逐行映射、旋转 0；颜色默认参考官方 Color / Game 示例使用 RGB。根据用户实物反馈，倾斜控制默认交换传感器 X/Y，并反转水平轴：水平 = −Y，垂直 = X。原始六轴读数没有改轴，显示映射和传感器数据分开。运行时设置不写入 Flash，重启恢复默认映射与 1/255 亮度。

用户已确认光点可见并反馈了方向；所有灯珠颜色及二维方向尚未逐一视觉标定。倾斜光点直接使用加速度，没有融合姿态或进行陀螺仪零偏校准。

## 采集运行日志

电脑端脚本依赖 `pyserial`；备份查询另外使用 `esptool`，版本见 `scripts/requirements-tools.txt`。安装到隔离环境的示例：

```bash
python3 -m venv imu_matrix/.tools/inspect-venv
imu_matrix/.tools/inspect-venv/bin/python -m pip install -r imu_matrix/scripts/requirements-tools.txt
imu_matrix/.tools/inspect-venv/bin/python imu_matrix/scripts/check_runtime.py --seconds 30
```

脚本保持 DTR/RTS 同时有效的空闲状态，不发送复位序列；可通过 `--command` 发送一个上表中的模式命令。发送前会等待运行状态，避免启动阶段丢失命令。例如 `--command s --seconds 10 --output /tmp/matrix-scan.txt`。运行期间关闭其他串口监视器，以免争用端口。

## 实机验证范围

1. 根据 USB 序列号选定目标串口，读取芯片型号、Flash 信息；写入固件前备份现有 Flash。
2. 在 SDA11 / SCL12 检查 QMI8658C 的两个候选地址 `0x6B`、`0x6A`，读取寄存器 `0x00`；预期身份为 `0x05`。地址资料差异见 [硬件调查](../docs/hardware.md)。
3. 在低亮度下逐颗点亮，再分别显示红 / 绿 / 蓝，确认像素方向、逐行映射与颜色顺序。
4. 读取静止和转动时的加速度 / 角速度，确认轴向、单位、零偏和采样稳定性。
5. 再实现倾斜光点、水平仪、骰子或沙粒等应用，并验证 IMU 采样与点阵刷新同时运行。

具体已经取得的结果以 [硬件调查](../docs/hardware.md) 中的实机记录为准，不把编译通过视为硬件测试通过。
