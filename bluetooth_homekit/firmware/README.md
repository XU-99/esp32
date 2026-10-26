# 屏幕与 RGB 演示固件

已在 Waveshare **ESP32-S3-LCD-1.47（USB-A 标准版）** 实机验证。使用 Arduino-ESP32 的内置 SPI、Wire、LEDC 和 RGB LED API，当前没有引入第三方显示库、BLE 或 HomeKit 库。

## 演示内容

- 开机从 Flash 读取并显示 172×320 RGB565 测试图：月亮山景、文字、边框与 RGB 色块。
- 图片本体为 110,080 字节（107.5 KiB），仅使用一行 344 字节的传输缓冲，不将全图复制到 RAM。
- GPIO38 上的 WS2812 RGB 灯每 2 秒在低亮度红、绿、蓝、青之间切换。
- 启动时在 B 版的 SDA48 / SCL47 上只读检测 QMI8658 的 WHO_AM_I 和修订寄存器。只有读到预期身份 `0x05` 才选 B 版背光 GPIO46；否则释放 I²C，并使用标准版背光 GPIO48。该检测不修改 IMU 配置。
- 屏幕 SPI mode 0、12 MHz、X 偏移 34、BGR、X 镜像及初始化参数对应微雪原厂参考。首帧完成后渐亮背光。

这是显示和外围硬件演示，尚未接收温湿度计数据。

## 构建与烧录

在 `bluetooth_homekit/` 下执行：

```bash
bash scripts/install_arduino.sh
bash scripts/build_demo.sh
bash scripts/flash_demo.sh
```

多个 Espressif 串口同时连接时，显式传入目标端口：

```bash
bash scripts/flash_demo.sh /dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_48:CA:43:A4:CA:88-if00
```

安装器固定 Arduino CLI **1.5.1**、Arduino-ESP32 **3.3.8**，将编译工具隔离在本项目的 `.tools/`，安装成功后自动删除下载缓存。编译选项是 ESP32S3 Dev Module、16 MB Flash、OPI PSRAM、Hardware CDC/JTAG、开机 USB CDC，以及 `app3M_fat9M_16MB` 分区。该分区包含两个 3 MiB 程序槽和约 9.9 MiB FATFS 空间；当前图片放在程序只读区，没有使用 FATFS。

输出位于忽略的 `firmware/build/`。烧录会替换设备现有固件；本次已先备份完整 16 MiB 原 Flash，现以 gzip 压缩为 1,021,628 字节，存放于 [`docs/flash-backups/`](../docs/flash-backups/README.md)，解压后逐字节核验一致。原始数据 SHA256：

```text
639b654abd76ca661e43698ec149e8dee6e3b1a23c21bde39dd9388eacea3723
```

板子运行不依赖电脑上的工具链和构建产物。无需再次编译时，可在 `bluetooth_homekit/` 下运行 `rm -rf .tools firmware/build` 清理；下次构建前重新执行安装脚本。原始 Flash 备份位于 `docs/`，不受此清理影响。

## 图片来源与修改

测试卡由 `scripts/generate_demo_image.py` 使用 Python 标准库绘制，可从任意工作目录运行，无需图像处理依赖。生成结果：

| 文件 | 用途 |
| --- | --- |
| `firmware/assets/demo.rgb565` | 大端 RGB565 原始图像，恰好 110,080 字节 |
| `firmware/src/generated/demo_image.h` | 构建时生成的 Flash 常量数组，忽略版本控制 |
| `docs/demo-preview.png` | 按 RGB565 量化后的相同画面预览 |

修改绘图代码后重新运行 `build_demo.sh`，再烧录。驱动保留原厂 RAMCTRL `0xE8` 的小端像素传输设置，逐行转换原始大端 RGB565；不要单独删掉字节交换，否则会错色。

![屏幕演示预览](../docs/demo-preview.png)

## 本次验证

2026-10-23（Asia/Shanghai）：编译使用 462,637 字节程序空间，静态变量 24,204 字节；Flash 写入 hash 校验通过，启动报告 16,777,216 字节 Flash 和 8,388,608 字节 PSRAM。日志中出现 `SCREEN_DEMO_READY` 和 RGB 颜色轮换记录，QMI8658 未检出。用户确认接口为 USB-A，实物画面和灯珠均正常。完整启动输出见 [screen-demo-serial.txt](../docs/screen-demo-serial.txt)。

Bluetooth / HomeKit 的后续范围见 [接入方案](../README.md#接入方案)。
