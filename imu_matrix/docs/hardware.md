# ESP32-S3-Matrix 硬件调查

调查日期：2026-10-26（Asia/Shanghai）。板型由用户说明，设计参数由微雪官方说明、原理图和芯片手册交叉核对。来源见 [资料索引](sources.md)。

## 实机核验范围

| 项目 | 本次结果 |
| --- | --- |
| 用户提供的型号 | Waveshare ESP32-S3-Matrix，板载 8×8 LED 点阵 |
| 主机 USB 识别 | `303a:1001`，Espressif `USB JTAG/serial debug unit`，12 Mbps |
| USB 序列号 | `D4:05:92:40:8E:64`；与旧 LCD 板记录中的 `48:CA:43:A4:CA:88` 不同 |
| USB 拓扑 | sysfs `3-1.2`；总线 / 地址以最新 USB 快照为准，重新插拔后可能变化 |
| 串口 | `/dev/ttyACM0`，主机存在该节点，内核使用 `cdc_acm` 驱动 |
| 稳定路径 | `/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_D4:05:92:40:8E:64-if00` |
| 串口访问 | 用户及当前进程已加入 `dialout`，串口可读写 |
| 芯片查询 | ROM 查询为 ESP32-S3 QFN56 v0.2，双核 240 MHz，40 MHz 晶振，MAC `d4:05:92:40:8e:64` |
| Flash | 实机检测 4 MB，Manufacturer `46` / Device `4016`；eFuse 配置为 Quad Flash / 3.3 V |
| PSRAM | ROM 报告封装内 2 MB；诊断固件识别 2,097,152 字节，其中 1 MiB 两组读写图案通过 |
| IMU | 实际地址 `0x6B`，WHO_AM_I `0x05`，REVISION_ID `0x7C`；六轴连续采样成功 |
| 点阵 | GPIO14 RMT 发送正常，0–63 索引全部扫描，当前发送错误为 0；用户已观察到倾斜光点 |
| 无线 | Wi-Fi / BLE 被动扫描成功，发现附近广播；未测试联网或配对 |
| 固件状态 | 原始 4 MiB Flash 读取两次一致并备份；经用户授权烧录诊断固件，写入 hash 校验通过；未修改 eFuse |

快照保存在 [usb-inventory.json](usb-inventory.json)，ROM 查询见 [chip-info.txt](chip-info.txt)，运行结果见 [diagnostics-serial.txt](diagnostics-serial.txt)。`303a:1001` 是多种 Espressif 设备共用的 USB 标识，不能单独据此确认微雪板型；USB 序列号也不能代替实机芯片查询。下文继续列出该型号的官方设计规格。

## 本次运行结果

现有固件串口报告 OPI PSRAM 初始化错误，随后提示 `Please press the BOOT button`，见 [existing-firmware-serial.txt](existing-firmware-serial.txt)。诊断固件按本板 Quad PSRAM 配置构建后，识别到完整 2 MB PSRAM，并通过其中 1 MiB 的两组读写检查，未再出现该 OPI 错误。

QMI8658C 的身份、配置回读和持续采样均成功，当前日志中的 I²C 错误为 0。[motion-test-serial.txt](motion-test-serial.txt) 记录了用户实际转动板子时加速度和角速度的变化；数据来自真实传感器，尚未进行零偏校准、姿态融合或精度验证。寄存器温度是芯片温度，不是环境温度。

点阵已经运行红 / 绿 / 蓝测试、64 索引扫描和倾斜光点，传输错误为 0。用户已观察到光点，并反馈控制 X/Y 互换、随后左右反向，最终默认控制映射修正为 **水平 = −传感器 Y、垂直 = 传感器 X**。此处调整显示控制映射，原始六轴定义不变。每颗灯的颜色和完整二维排列尚未逐一视觉标定。

按用户反馈，当前所有灯光输出默认限制在单颜色通道 **1/255**；可通过串口 `+` / `-` 调节，绝对上限 16/255，`0` 熄灯。原始 Flash 的压缩备份仅在本机保存，校验值和恢复步骤见 [flash-backups](flash-backups/README.md)。

完整 PSRAM 压力测试、IMU 轴向 / 零偏 / 精度校准、IMU 中断、无线联网 / 配对和逐灯光学检查尚未完成。早期诊断固件用 BOOT 切换模式，v6 起改为发送 Grip 角度指令。

## 主控、存储和无线

| 部分 | 设计规格与依据 |
| --- | --- |
| 主控 | 原理图 U66：ESP32-S3FH4R2；Xtensa LX7 双核，最高 240 MHz |
| 内部存储 | 512 KB SRAM、384 KB ROM；微雪另列 16 KB RTC SRAM |
| Flash | 芯片封装内 4 MB Quad SPI Flash；ESP32-S3 系列手册 Table 1-1 的 FH4R2 行 |
| PSRAM | 芯片封装内 2 MB Quad SPI PSRAM；同一型号表确认 |
| Wi-Fi | 2.4 GHz，802.11 b/g/n |
| 蓝牙 | Bluetooth LE；S3 不支持 Bluetooth Classic / BR/EDR |
| 开发方式 | 微雪提供 Arduino、ESP-IDF、MicroPython 资料和示例 |

微雪概览正文只列出 4 MB Flash，未列出 PSRAM；原理图芯片完整型号与乐鑫型号表补充确认 2 MB Quad PSRAM。实机 ROM 与当前固件识别结果均为 2 MB，已对其中 1 MiB 执行读写核验。

## 8×8 RGB 点阵

| 项目 | 设计参数 |
| --- | --- |
| 尺寸 / 数量 | 8 列 × 8 行，共 64 颗可独立寻址 RGB LED |
| 灯珠型号 | 原理图标注 `WS2812B-0807` |
| 控制引脚 | GPIO14，经板上电平转换连接 `LED_DIN`，串行级联驱动 |
| 灯珠供电 | 原理图 `VCC_5V`；与主控的 3.3 V 电源分开标示 |
| 扩展输出 | DOUT / TP1 为最后一级灯珠的数据输出，可继续级联；TP2 为 5V、TP3 为 GND |

可以显示像素图案、简单文字、动画和状态提示。坐标、朝向和颜色编码应集中在 `firmware/src/matrix/`，由应用层提交像素帧。

官方示例包本身存在颜色顺序和坐标配置差异：`Color/WS_Matrix.cpp`、`Game/WS_Matrix.cpp` 使用 `NEO_RGB`；`Font/WS_Flow.cpp`、`HTTP/WS_Flow.cpp` 使用 `NEO_GRB`。Font 配置为 TOP / RIGHT / COLUMNS / PROGRESSIVE，HTTP 配置为 TOP / LEFT / ROWS / PROGRESSIVE。因此本次不固定哪种映射或颜色顺序已经与实物一致，首次联调需逐点扫描并显示纯红、纯绿、纯蓝。

微雪明确提醒过高亮度会使板子快速升温并可能损坏，后续驱动从低亮度开始并提供亮度上限。3.3 V LDO 标称 800 mA 不能用来推算整个 5 V 点阵的可用功率；扩展灯珠还需按实际电源能力核算。

## QMI8658C 六轴 IMU

原理图 U67 为 **QMI8658C**，具有三轴加速度计和三轴陀螺仪。可以采集加速度、角速度，作为倾斜、转动、摇动等交互的输入。倾角滤波、动作识别和点阵联动需要软件实现；六轴器件没有磁力计，不能直接提供无漂移的绝对航向。

| 信号 / 参数 | GPIO / 数值 |
| --- | --- |
| I²C SDA | GPIO11 |
| I²C SCL | GPIO12 |
| INT1 | GPIO10 |
| INT2 | GPIO13 |
| 供电 | 3.3 V |
| CS | 接 3.3 V，选择 I²C 接口 |
| SDO / SA0 | 原理图接 GND |
| 首选 7-bit I²C 地址 | `0x6B`，依据较新手册的 SA0 低电平定义 |
| 备用探测地址 | `0x6A`；实机以应答和身份寄存器确认 |
| WHO_AM_I | 只读寄存器 `0x00`，预期值 `0x05` |

地址资料存在版本差异：微雪托管的旧文件 `QMI8658C.pdf` 把 SA0 低电平对应到 `0x6A`；较新的 rev0.9 文件（PDF 第 64 页）明确 SA0 低电平为 `0x6B`、高电平或不连接为 `0x6A`。QST 原厂 Rev A 也采用后者，WHO_AM_I 定义见归档 rev0.9 的 PDF 第 30 页。本次实机确认了 `0x6B`。

官方 Game 示例使用 SensorLib 的 `QMI8658_L_SLAVE_ADDRESS`，该库将其定义为 `0x6B`，与较新手册及接地线路一致。本项目驱动仍检查两个候选地址，并要求 WHO_AM_I 匹配；实机值为 `0x05`，修订寄存器为 `0x7C`。

## USB、按键、供电与扩展

| 功能 | 连接 |
| --- | --- |
| USB-C | 原生 USB；D− GPIO19、D+ GPIO20，用于串口 / JTAG 与下载 |
| BOOT | GPIO0，按下接地；复位时保持按下可进入下载模式 |
| RESET | CHIP_PU / EN，按下接地 |
| UART0 | TX GPIO43、RX GPIO44，引出到排针 |
| 供电 | USB 5 V；ME6217C33M5G LDO 产生 3.3 V，器件标称最大 800 mA |
| 扩展 | P1 为 20-pin 排针，包含电源与 17 个 GPIO / UART 信号 |

P1 按原理图编号的引出顺序如下，插接方向以板上丝印为准：

| 排针编号 | 信号 |
| --- | --- |
| 1 / 2 / 3 | 5V / GND / 3V3 |
| 4–10 | GPIO7、GPIO6、GPIO5、GPIO4、GPIO3、GPIO2、GPIO1 |
| 11 / 12 | RX（GPIO44）/ TX（GPIO43） |
| 13–20 | GPIO40、GPIO39、GPIO38、GPIO37、GPIO36、GPIO35、GPIO34、GPIO33 |

GPIO 使用 3.3 V 逻辑。GPIO0 / GPIO3 等绑带脚的外接状态需满足复位启动要求；GPIO10–14 已连接 IMU / 点阵，GPIO19 / 20 已连接 USB。GPIO43 / 44 用作串口时也需要避免外设占用冲突。

## 后续功能方向

当前已实现 IMU 采样、低亮度点阵和倾斜光点；电子水平仪、摇动骰子或重力沙粒可继续扩展。Wi-Fi / BLE 可用于后续远程控制或上报运动状态，本次仅验证了被动扫描。
