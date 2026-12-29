# ESP32-S3-LCD-1.47 硬件调查

调查日期：2026-10-23（Asia/Shanghai）。型号由用户确认，接口通过微雪官方 Wiki、原理图、LCD datasheet 和官方 ESP-IDF 示例交叉核对。各来源及本地 PDF 见 [资料索引](sources.md)。

## 本次核验范围

| 项目 | 结果与证据 |
| --- | --- |
| 开发板型号 | 用户确认：Waveshare `ESP32-S3-LCD-1.47`，USB-A 插头标准版 |
| 主机 USB 识别 | `303a:1001`，Espressif `USB JTAG/serial debug unit` |
| USB 序列号 | `48:CA:43:A4:CA:88`；随后读到的芯片 MAC 也为 `48:ca:43:a4:ca:88` |
| 总线 / 地址 | 本次扫描为 Bus 003 / Device 016，sysfs `3-4`；重新插拔后可能变化 |
| 串口 | `/dev/ttyACM0`，`cdc_acm` 驱动 |
| 稳定路径 | `/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_48:CA:43:A4:CA:88-if00` |
| 串口访问 | 初次访问权限不足；随后 ACL 已出现 `user:nim3:rw-`，成功读取。最终快照记录当前可访问状态 |
| 实机芯片信息 | esptool v5.6.0：ESP32-S3 QFN56，修订版 v0.2，封装内 8 MB PSRAM（AP_3v3），40 MHz 晶振 |
| 实机 Flash | Manufacturer `ef`，Device `4018`，16 MB；只读查询显示 eFuse 选择 Quad Flash、3.3V |
| 自带固件日志 | 报告 `Flash size: 16 MB`，SD 初始化失败、未检测到 SD 卡，并进入 BLE 测试；没有读到固件版本号 |
| 后续屏幕演示 | 已备份完整 16 MiB 原 Flash，并按用户要求烧录显示/RGB demo；写入校验和启动通过，用户确认实物画面与灯珠正常。未写入 eFuse |
| 后续 IMU 检查 | 在 B 版规定的 SDA48 / SCL47、地址 0x6A/0x6B 只读查询 WHO_AM_I，未检出 QMI8658；与标准版无板载 IMU 的原理图一致 |

`303a:1001` 是多种 Espressif 芯片共用的原生 USB 标识，单凭它无法判定微雪板型。芯片查询完整输出保存在 [chip-info.txt](chip-info.txt)。8 MB PSRAM 来自芯片识别，不代表已做 RAM 读写压力测试；SD 日志仅代表原固件未成功识别卡，未进一步排查插卡或文件系统。

以下为原厂设计规格；上表单独列出已在实机查询确认的项目。

## 主要规格与功能

| 模块 | 原厂规格 |
| --- | --- |
| SoC | ESP32-S3R8，Xtensa LX7 双核，最高 240 MHz |
| 内部存储 | 512 KB SRAM、384 KB ROM |
| Flash | 板上 16 MB；原理图器件为 W25Q128JVSI |
| PSRAM | 芯片封装内 8 MB Octal SPI PSRAM；官方示例按 80 MHz 配置 |
| Wi-Fi | 2.4 GHz，802.11 b/g/n |
| 蓝牙 | Bluetooth 5 LE；ESP32-S3 不支持 Bluetooth Classic（BR/EDR） |
| LCD | 1.47 英寸 TFT，172×320，262K 色，4 线 SPI |
| LCD 控制器 | Wiki 称 ST7789；LCD 模组 datasheet 细分为 ST7789V3 |
| LCD 模组 | 官方配套 datasheet 型号为 LBS147TC-IF15，Rev. A |
| 其他板载功能 | TF/microSD 卡槽、WS2812B RGB LED、BOOT 和 RESET 按键 |
| USB | USB Type-A，原生全速 USB；本次枚举速率为 12 Mbps |
| 扩展 | 18-pin 排针，包含 GPIO1–13、UART0、5V、3V3、GND |
| 供电 | USB 5V，经 ME6217C33M5G LDO 转 3.3V；LDO 标称最大 800 mA，不代表排针可用余量 |

本型号没有板载触摸控制器，原理图也没有电池充电、IMU、RTC 或音频电路。不要套用 `ESP32-S3-LCD-1.47B` 或 `ESP32-S3-Touch-LCD-1.47` 的资料。

## LCD 接口

| 信号 | ESP32-S3 GPIO | 用途 |
| --- | ---: | --- |
| MOSI / DIN | 45 | 显示数据输出 |
| SCLK | 40 | SPI 时钟 |
| CS | 42 | 屏幕片选 |
| DC | 41 | 命令 / 数据选择 |
| RST | 39 | 屏幕复位 |
| BL | 48 | 背光，官方示例高电平开启并使用 LEDC 调光 |

官方示例 `main/LCD_Driver/ST7789.h`、`ST7789.c` 与原理图一致，初始参数为：

- 使用 `SPI3_HOST`，SPI mode 0，时钟 12 MHz，MISO 为 `-1`。
- 帧数据使用 16-bit RGB565，颜色顺序设置为 BGR；面板标称 262K 色与示例使用 16-bit 传输是两个不同参数。
- 可视区域为 172×320，`Offset_X=34`、`Offset_Y=0`，在 `LVGL_Driver.c` 的绘图坐标上加偏移。
- 默认 `mirror(true, false)`；后续旋转 UI 时须连同偏移、镜像一起确认。
- 使用自带 `Vernon_ST7789T` 驱动；迁移到其他 ST7789 驱动时，需要核对初始化序列、偏移和颜色顺序。

这些参数已用于本项目的屏幕 demo；用户确认本机实物画面和颜色正常。

## TF / microSD 接口

| SD 信号 | GPIO | SPI 模式别名 |
| --- | ---: | --- |
| CLK | 14 | SCLK |
| CMD | 15 | MOSI |
| D0 | 16 | MISO |
| D1 | 18 | — |
| D2 | 17 | — |
| D3 | 21 | CS |

原理图连接了完整 SD 总线。官方 ESP-IDF 示例 `main/SD_Card/SD_MMC.c` 实际设置 `slot_config.width = 1`，并预留 4-bit 配置，不能把原厂默认实现误认为 4-bit。LCD 与 SD 使用不同引脚。

## RGB、按键、USB 与扩展排针

| 功能 | 引脚 |
| --- | --- |
| WS2812B RGB 数据 | GPIO38 |
| BOOT | GPIO0，按下接地，也是启动绑带脚 |
| RESET | CHIP_PU / EN，按下接地 |
| 原生 USB D− / D+ | GPIO19 / GPIO20，板上已连接 USB |
| UART0 TX / RX | GPIO43 / GPIO44，对应排针 TXD / RXD |

18-pin 排针按原理图 U2 编号为：

| 排针编号 | 信号 |
| --- | --- |
| 1 / 2 / 3 | 5V / GND / 3V3 |
| 4–16 | GPIO1–GPIO13，依次递增 |
| 17 / 18 | RXD（GPIO44）/ TXD（GPIO43） |

实际插接方向应以板上丝印和原理图为准。GPIO 使用 3.3V 逻辑，排针的 5V 供电脚不代表 GPIO 可输入 5V。GPIO3 也是绑带脚，外设不应在复位时任意拉高或拉低它。GPIO45 已用于 LCD 且属于绑带脚，GPIO0/3/45/46 的启动要求见芯片 datasheet 第 3 章；Flash/PSRAM 引脚应保留给存储器。

## 软件与后续使用

官方提供 Arduino 与 ESP-IDF 示例，包含 LCD/LVGL、背光、RGB、TF 卡、Wi-Fi 和 BLE 扫描。官方包的 `sdkconfig.defaults` 明确启用 16 MB Flash、Octal PSRAM 及 80 MHz PSRAM 时钟；这是参考配置，不代表已经为本项目选定框架版本。

芯片具备 BLE 通信和 Wi-Fi 联网所需硬件，乐鑫 ESP HomeKit SDK 的支持列表包含 ESP32-S3。具体 BLE 角色、目标蓝牙设备、HomeKit 服务和传输方式需随功能方案确定；硬件支持 BLE 不等同于已经具备任意蓝牙设备到 HomeKit 的桥接能力。

2026-10-23 的演示固件实现了图片显示、RGB 灯珠和只读 IMU 身份探测。2026-11-16 的后续实现加入 BLE 温湿度接收和 HomeKit 服务，具体完成范围见 [验证记录](validation.md)。标准版无 IMU；[1.47B 官方资料](https://docs.waveshare.com/ESP32-S3-LCD-1.47B) 中的 QMI8658、GPIO46 背光与 USB-C 接口不适用于本次确认的标准版。

## USB 扫描说明

同次扫描还发现 USB Hub、Realtek 2.5G 网卡、HP 摄像头、Realtek 蓝牙适配器及 Type-C AV 适配器。主机上的 `0bda:b86a` 是电脑的 Realtek 蓝牙适配器，与 ESP32 的 BLE 无线接口是不同设备。完整描述符及时间戳保存在 [usb-inventory.json](usb-inventory.json)。
