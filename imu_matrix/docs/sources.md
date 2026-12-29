# 官方资料与证据索引

核对日期：2026-10-26（Asia/Shanghai）。设计规格与实机核验范围分别见 [hardware.md](hardware.md)。

## 已归档资料

文件保留官方下载原样；SHA256 见 [datasheets/SHA256SUMS](datasheets/SHA256SUMS)。

| 资料 | 本地文件 | 原始来源与本次核对 |
| --- | --- | --- |
| ESP32-S3-Matrix 原理图，1 页 | [ESP32-S3-Matrix-Sch.pdf](datasheets/ESP32-S3-Matrix-Sch.pdf) | [微雪原文件](https://files.waveshare.com/wiki/ESP32-S3-Matrix/ESP32-S3-Matrix-Sch.pdf)：ESP32-S3FH4R2、64 颗 WS2812B-0807、QMI8658C、GPIO、供电与排针 |
| QMI8658C rev0.9 手册 | [QMI8658C_datasheet_rev_0.9.pdf](datasheets/QMI8658C_datasheet_rev_0.9.pdf) | [微雪托管原文件](https://files.waveshare.com/wiki/common/QMI8658C_datasheet_rev_0.9.pdf)：PDF 第 30 页 WHO_AM_I `0x00` / `0x05`，第 64 页 SA0 低电平地址 `0x6B` |

校验命令：

```bash
cd imu_matrix/docs/datasheets
sha256sum -c SHA256SUMS
```

## 开发板与芯片

- [微雪当前官方说明](https://docs.waveshare.com/ESP32-S3-Matrix)：板型、功能、六轴传感器、USB-C、17 个 GPIO、开发方式及亮度提醒。
- [微雪官方资源页](https://docs.waveshare.com/ESP32-S3-Matrix/Resources-And-Documents)：原理图、官方示例与芯片手册入口。
- [微雪官方产品页](https://www.waveshare.com/esp32-s3-matrix.htm)：产品规格和外观；部分抓取环境返回 403，核心参数以可读取的官方说明、原理图和芯片手册交叉核对。
- [乐鑫 ESP32-S3 Series Datasheet](https://documentation.espressif.com/esp32_s3_datasheet_en.pdf)：Table 1-1 中 ESP32-S3FH4R2 为 4 MB Quad Flash / 2 MB Quad PSRAM；GPIO 与绑带脚、无线能力。
- [乐鑫蓝牙架构与芯片支持矩阵](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/bt-architecture/overview.html)：ESP32-S3 支持 Bluetooth LE，不支持 Bluetooth Classic。

## IMU 地址差异

- [QST 原厂 QMI8658C Rev A 手册](https://www.qstcorp.com/upload/pdf/202210/13-52-27%20QMI8658C%20Datasheet%20Rev%20A%20%281%29.pdf)：Table 3 的 SA0=0 对应 `0x6B`，与归档 rev0.9 一致；WHO_AM_I 见寄存器表。
- [微雪托管的旧版 QMI8658C.pdf](https://files.waveshare.com/wiki/common/QMI8658C.pdf)：SA0 地址对应关系与较新版本相反，仅用于说明差异，未用作首选地址依据。
- [SensorLib 原作者的 SensorQMI8658.hpp](https://github.com/lewisxhe/SensorLib/blob/master/src/SensorQMI8658.hpp)：`QMI8658_L_SLAVE_ADDRESS=0x6B`、`QMI8658_H_SLAVE_ADDRESS=0x6A`。官方 Game 示例引用前者；本项目尚未安装或依赖该库。

## 官方示例

[ESP32-S3-Matrix-Demo.zip](https://files.waveshare.com/wiki/ESP32-S3-Matrix/ESP32-S3-Matrix-Demo.zip) 仅用于只读核对，未把完整示例和第三方库复制进仓库。以下路径相对于示例包中的 Arduino 示例目录：

| 文件 | 核对内容 |
| --- | --- |
| `Color/WS_Matrix.cpp` | 点阵使用 GPIO14、64 颗灯珠、`NEO_RGB + NEO_KHZ800` |
| `Game/WS_Matrix.cpp` | 同样采用 `NEO_RGB + NEO_KHZ800` |
| `Font/WS_Flow.cpp` | TOP / RIGHT / COLUMNS / PROGRESSIVE，颜色参数为 `NEO_GRB` |
| `HTTP/WS_Flow.cpp` | TOP / LEFT / ROWS / PROGRESSIVE，颜色参数为 `NEO_GRB` |
| `Game/WS_QMI8658.cpp` | SDA11 / SCL12，使用 `QMI8658_L_SLAVE_ADDRESS` |

这些配置差异说明首次实机测试仍需确认颜色顺序和坐标朝向，不能把某一示例的显示配置直接当作已验证的实机结果。

## 本机证据

[usb-inventory.json](usb-inventory.json) 由本项目 [inspect_usb.py](../scripts/inspect_usb.py) 在主机环境生成，仅保留本板的 USB 和串口枚举记录。

| 证据 | 记录内容 |
| --- | --- |
| [chip-info.txt](chip-info.txt) | esptool 5.6.0 的 ROM 芯片、Flash、封装内 PSRAM 查询 |
| [existing-firmware-serial.txt](existing-firmware-serial.txt) | 诊断前固件的 OPI PSRAM 报错和 BOOT 提示 |
| [diagnostics-serial.txt](diagnostics-serial.txt) | v3 诊断固件启动、PSRAM 测试、IMU 身份、六轴采样、无线扫描、点阵帧数与默认方向 / 亮度 |
| [motion-test-serial.txt](motion-test-serial.txt) | 用户转动板子时的实际加速度与角速度 |
| [build-info.json](build-info.json) | v3 构建版本、体积、二进制 SHA256 与写入校验摘要 |
| [flash-diagnostics.txt](flash-diagnostics.txt) | v3 固件写入和四个区域 hash 校验的精简原始输出 |
| [brightness-check-serial.txt](brightness-check-serial.txt) | 运行中调光命令、1/255 下限、方向状态和持续采样 |
| [flash-backups](flash-backups/README.md) | 本机原始 Flash 备份的校验值与恢复步骤 |

日志不能代替每颗灯颜色、方向和发光质量的视觉检查。物理观察和已完成的软件 / 通信测试范围见 [hardware.md](hardware.md)。
