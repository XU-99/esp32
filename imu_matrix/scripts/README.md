# 工具脚本

`inspect_usb.py` 沿用 `bluetooth_homekit` 的 Linux 扫描工具，仅依赖 Python 3 标准库。它读取 sysfs 的 USB 描述符和串口信息，不打开串口、不复位板子、不读写 Flash。

从仓库根目录执行：

```bash
python3 imu_matrix/scripts/inspect_usb.py
python3 imu_matrix/scripts/inspect_usb.py --json
```

需要留存快照时：

```bash
python3 imu_matrix/scripts/inspect_usb.py --json > /tmp/imu-matrix-usb.json
```

沙箱可能可见 sysfs、不可见主机 `/dev`；实际串口节点和访问权限应以主机环境的扫描为准。命令会列出所有 USB 设备。仓库中的快照只保留本板的记录。

## 上位机接口

从 v5 开始，固件通过 USB-C 数据线自动发送三轴角度。v6 增加 Grip 角度指令。工控机打开 USB 串口后直接按行读取，不需要查询命令。串口设为 115200、8N1、无流控。Linux 优先使用这块板对应的 `/dev/serial/by-id/` 路径，脚本已设为默认值。其他主机按实际端口选择。每次只开一个读者，先用 Ctrl+C 退出原终端。

只需复制 `read_angles.py`，安装 Python 3.10+ 和 `pyserial`。在仓库根目录运行以下命令可分别读取一组、持续读取和统计约 10 秒内的新姿态频率。

```bash
python3 -m pip install pyserial
python3 imu_matrix/scripts/read_angles.py --once
python3 imu_matrix/scripts/read_angles.py --port /dev/ttyACM0
python3 imu_matrix/scripts/read_angles.py --rate
```

在 Python 上位机程序中，将脚本放到同一目录即可调用。循环保持串口打开，每次返回三个浮点数。校准完成前最多等 15 秒，运行中 1 秒未读到新数据会抛出 `TimeoutError`。

```python
from read_angles import read_angles

for roll, pitch, yaw in read_angles("/dev/ttyACM0"):
    print(roll, pitch, yaw)
```

其他语言读取三轴时只需筛选以 `RPY,` 开头的完整 ASCII 行，按逗号拆分。典型数据如下。

```text
RPY,61.790,-2.724,0.000,8907
```

从左到右依次为标识、Roll、Pitch、Yaw（单位为度）、板端采样时刻（上电后毫秒数，32 位无符号，约 49.7 天回绕）。每份有效采样最多发送一次，末尾为 LF。忽略其他诊断行。校准中、尚无可用姿态或采样中断时不发送新角度。接近竖直时 Roll 和 Yaw 可能保持上次读数。需要区分是否保持时，通过 `?` 读取详细状态。USB 发送缓冲区不足时跳过本帧，避免拖慢板端解算。

### 同时读取 Grip

v6 在同一串口增加独立的 `GRIP,角度指令,上电毫秒数` 行，时间基准与 `RPY` 相同。按下 BOOT 发送 60°，松开发送 0°。两个方向均消抖 30 ms，状态变化时立即上报，保持期间约每 50 ms 重发当前值。自检结束后即可接收，即使姿态仍在校准。这里的角度是按键给出的目标值，板子没有测量夹爪角度。

```text
GRIP,60,10420
GRIP,0,11238
```

运行 `python3 imu_matrix/scripts/read_angles.py --grip` 输出四列，或在 Python 中调用以下接口。

```python
from read_angles import read_with_grip

for roll, pitch, yaw, grip in read_with_grip("/dev/ttyACM0"):
    print(roll, pitch, yaw, grip)
```

四列接口按新姿态的频率返回最近的有效 Grip 指令。以板端时间计算，首个姿态超过 250 ms 仍未收到 Grip，或 Grip 比新姿态早了超过 250 ms，都会抛出 `TimeoutError`。只需要按键或需要在姿态校准时接收指令，可直接筛选 `GRIP,` 行。原来的 `read_angles()` 仍只返回三轴。

## 实时姿态

电脑端需要 Python 3 和 `pyserial`（版本见 `requirements-tools.txt`）。从仓库根目录执行，默认按这块板的 USB 序列号选择端口。第二条命令演示指定串口和显示时长。

```bash
python3 imu_matrix/scripts/attitude.py
python3 imu_matrix/scripts/attitude.py --port /dev/ttyACM0 --seconds 10
```

上电自检后在板端静止校准约 2 秒，无需放平。等到角落校准点消失再转动，校准时的缓慢匀速转动可能被当作零偏。姿态终端每隔约 20 ms 查询一次详细状态，持续读取并合并排队帧，按 Ctrl+C 退出。v6 的 `ATTITUDE state=ready` 行包含 `grip=0` 或 `grip=60`，终端在 Yaw 后显示 Grip。显示的校准时间由电脑当前时间和板端经过时间估算。

- 三轴单位均为度。Pitch 和 Yaw 来自 ZYX 欧拉角，Yaw 绕竖直轴。点阵的交换轴、翻转设置不影响角度读数。以白色梯形窄边为前方，Yaw 正向超限亮左列，负向超限亮右列，终端仍按角度符号显示 Y+ 或 Y−。
- Roll 的初始倾角先加 180° 再乘以 −1，传感器 −Z 朝上为零位。运动时跟踪绕机身 X 轴的扭转，转动主要绕竖直轴时会扣除 Yaw 在 X 轴上的投影。静止后逐步向最近一圈的重力参考角校正。快速复合转动时，Roll 可能与同一姿态的 ZYX 滚转角不同，三列数据不适合直接当作一组严格的欧拉角重建旋转矩阵。
- v5 的详细报文 `ATTITUDE` 保留单圈 `roll` 字段。终端、告警和 `RPY` 行均使用 `roll_total`、`pitch`、`yaw` 三个连续角。正向越过 180° 后显示 181°，反向越过 −180° 后显示 −181°。主动静止校准只将 Yaw 置零，切换图案或重开终端保留板端读数。重启或采样中断超过 250 ms 后无法恢复此前的圈数。
- 距离竖直位置（±90° 及其每隔 180° 的等效位置）不超过 5° 时，板端继续跟踪 Pitch，保留上次可信的 Roll 和 Yaw（`roll_state=held`）。竖直启动时两角待定（`pending`），首次离开该区域时建立 Yaw 零位并恢复跟踪（`tracking`）。在奇点附近同时绕多个轴转动可能出现补跳或丢失圈数。
- 用四元数积分三轴角速度。加速度模长接近 1 g 时，若加速度方向与陀螺仪预测明显不符，板端会减弱重力校正，减少平移画圈造成的误差。静止后恢复正常校正。持续直线加速仍会影响倾角。QMI8658C 没有磁力计，Yaw 只表示相对转角，会累积漂移，无法指示北方。

默认命令只读。脚本根据 `STATUS` 中的 `attitude_v=1` 识别板端姿态接口，通过 `?` 获取姿态。R/P/Y 后的 +/- 表示对应方向超限。超过 250 ms 没有新样本，板端会在采样恢复后重新校准。v4 支持详细查询，v3 通过 `i` 获取原始数据在电脑解算，两者均不提供 v5 的三轴多圈输出和 `RPY` 数据流。

### 配置与重新校准

先按 Ctrl+C 释放原终端的串口。按需选择一条命令。

```bash
# 使用项目配置，板端回读确认后继续监视
python3 imu_matrix/scripts/attitude.py --config
# 使用另一份同格式的配置
python3 imu_matrix/scripts/attitude.py --config /tmp/limits.json
# 重校陀螺仪并重设相对 Yaw 零位，静止等待校准完成
python3 imu_matrix/scripts/attitude.py --recalibrate
```

修改 [config/limits.json](../config/limits.json) 的三个正整数，单位为度，正负两个方向共用同一限值。v5 三轴均可设 1–65535，严格超过才告警。原来的 Pitch 90° 和 Yaw 180° 在 v5 中也会触发越界提示。上电默认值在构建时读取，`--config` 通过串口仅更新 RAM，断电或复位后恢复构建值。

离线测试命令为 `bash imu_matrix/tests/run.sh`，需要支持 C++20 的 g++、Python 3.10+ 和 pyserial，无需连接开发板。

## 固件与运行诊断

| 文件 | 用途 |
| --- | --- |
| `install_arduino.sh` | 安装固定版本、仅支持 S3 的隔离工具链，成功后删除下载缓存 |
| `board_config.sh` | 共用 4 MB Flash / Quad PSRAM / USB CDC 的 FQBN |
| `build_diagnostics.sh` | 编译诊断固件，输出到忽略的 `firmware/build/` |
| `flash_diagnostics.sh` | 校验完整原 Flash 备份和目标序列号后烧录 |
| `check_runtime.py` | 采集实际串口输出，可发送一个模式 / 方向 / 亮度命令 |
| `requirements-tools.txt` | esptool 与 pyserial 的电脑端依赖 |

构建和刷机方法见 [固件说明](../firmware/README.md)。`check_runtime.py` 默认读取 30 秒，DTR / RTS 同时保持有效的空闲状态，不发送复位序列；模式命令在检测到运行状态后发送。示例：

```bash
python3 imu_matrix/scripts/check_runtime.py --seconds 20
python3 imu_matrix/scripts/check_runtime.py --command 0 --seconds 1 --output /tmp/matrix-off.txt
python3 imu_matrix/scripts/check_runtime.py --command=- --seconds 1 --output /tmp/matrix-dim.txt
```

工具链、缓存、构建产物和原始 Flash 压缩备份均由 Git 忽略。备份含蓝牙密钥，留在本机。换机烧录前请参阅[备份说明](../docs/flash-backups/README.md)。
