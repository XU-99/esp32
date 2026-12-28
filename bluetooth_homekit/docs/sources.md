# 官方资料索引

下载与核对日期：2026-10-23（Asia/Shanghai）。仅采用微雪和乐鑫原始资料；文件保持下载原样，校验值见 [datasheets/SHA256SUMS](datasheets/SHA256SUMS)。

## 已归档 PDF

| 资料 | 本地文件 | 官方来源 | 核对内容 |
| --- | --- | --- | --- |
| 开发板原理图，1 页 | [ESP32-S3-LCD-1.47_schematic_diagram.pdf](datasheets/ESP32-S3-LCD-1.47_schematic_diagram.pdf) | [微雪原文件](https://files.waveshare.com/wiki/ESP32-S3-LCD-1.47/ESP32-S3-LCD-1.47_schematic_diagram.pdf) | LCD/SD/RGB/USB、供电、扩展排针和 Flash 器件 |
| LCD 模组规格，18 页，LBS147TC-IF15 Rev. A | [1.47inch_LCD_Datasheet.pdf](datasheets/1.47inch_LCD_Datasheet.pdf) | [微雪原文件](https://files.waveshare.com/wiki/ESP32-S3-LCD-1.47/1.47inch_LCD_Datasheet.pdf) | 第 4 页的 172×320、4 线 SPI、ST7789V3 及模组型号 |
| ESP32-S3 Series Datasheet v2.2，87 页 | [esp32-s3_datasheet_en.pdf](datasheets/esp32-s3_datasheet_en.pdf) | [乐鑫原文件](https://documentation.espressif.com/esp32_s3_datasheet_en.pdf) | 第 13 页 ESP32-S3R8 的 8 MB Octal PSRAM、第 3 章绑带脚及无线/接口能力 |

LCD 文件是模组级规格书，包含驱动芯片型号，并非 ST7789V3 控制器的完整命令手册。板级驱动初始化以对应的微雪示例代码交叉核对。

## 开发板与示例

- [微雪官方 Wiki](https://www.waveshare.com/wiki/ESP32-S3-LCD-1.47)：板型、功能、接口表及资源下载入口。页面部分资源说明有复制遗留文字，具体线路以本型号原理图和示例为准。
- [微雪产品页](https://www.waveshare.com/product/esp32-s3-lcd-1.47.htm)：产品外观与规格。
- [微雪官方示例包](https://files.waveshare.com/wiki/ESP32-S3-LCD-1.47/ESP32-S3-LCD-1.47-Demo.zip)：约 60 MiB；已下载到临时目录只读检查，不把完整示例和第三方库复制进仓库。
- [微雪结构图](https://files.waveshare.com/wiki/ESP32-S3-LCD-1.47/ESP32-S3-LCD-1.47_Structural_Drawings.zip)：后续制作外壳时参考，本次未下载。
- [ESP32-S3 技术参考手册（微雪资源入口）](https://files.waveshare.com/wiki/common/Esp32-s3_technical_reference_manual_en.pdf)：寄存器级开发参考，本次未下载。

官方示例核对的路径均相对于 `ESP32-S3-LCD-1.47-Demo/ESP-IDF/ESP32-S3-LCD-1.47-Test/`：

| 文件 | 本次确认 |
| --- | --- |
| `sdkconfig.defaults` | 16 MB Flash、Octal PSRAM、PSRAM 80 MHz |
| `main/LCD_Driver/ST7789.h` | LCD 六个 GPIO、SPI3、12 MHz、172×320、X 偏移 34 |
| `main/LCD_Driver/ST7789.c` | SPI mode 0、BGR、16-bit、镜像与背光 PWM |
| `main/LVGL_Driver/LVGL_Driver.c` | 绘图坐标实际使用 X/Y 偏移 |
| `main/SD_Card/SD_MMC.h`、`SD_MMC.c` | SD 六个 GPIO、默认 1-bit 总线 |
| `main/RGB/RGB.h` | RGB GPIO38 |
| `main/Wireless/Wireless.c` | Wi-Fi 与 BLE 扫描的参考实现 |

## Bluetooth / HomeKit 参考

- [ESP32-S3 官方介绍](https://www.espressif.com/en/products/socs/esp32-s3)：芯片的 Wi-Fi 与 Bluetooth LE 能力。
- [ESP-IDF Bluetooth 架构与芯片支持表](https://documentation.espressif.com/projects/esp-idf/en/latest/esp32c5/api-guides/bt-architecture/overview.html)：表中 ESP32-S3 的 Bluetooth Classic 为 N，Bluetooth LE 为 Y；该页面包含跨芯片支持矩阵。
- [乐鑫 ESP HomeKit SDK](https://github.com/espressif/esp-homekit-sdk)：支持的芯片列表包含 ESP32-S3；后续按具体服务及协议需求评估，当前未安装该 SDK。
