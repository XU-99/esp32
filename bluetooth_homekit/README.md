# Bluetooth HomeKit

基于微雪 **ESP32-S3-LCD-1.47** 的独立项目。目标是接收小米温湿度计 3，在板载 LCD 显示，并接入 Apple Home。当前已实现并烧录屏幕图片与 RGB 灯演示，用户已确认实物画面和灯珠正常；温湿度计 BLE 接收及 HomeKit 服务尚未实现。

## 目录

沿用 `display_usage` 的固件、脚本和资料分层；本项目不包含电脑端 `bridge`。

```text
bluetooth_homekit/
├── firmware/
│   ├── firmware.ino         # Arduino 工程入口
│   ├── assets/demo.rgb565   # 保存在 Flash 的全屏测试图
│   └── src/main.cpp         # ST7789 显示、RGB 灯、IMU 身份检测
├── scripts/
│   ├── inspect_usb.py       # Linux USB / 串口描述信息扫描，不打开串口
│   ├── generate_demo_image.py
│   ├── install_arduino.sh
│   ├── build_demo.sh
│   └── flash_demo.sh
└── docs/
    ├── demo-preview.png     # 与 RGB565 图片对应的预览
    ├── screen-demo-serial.txt
    ├── hardware.md          # 板型、规格、接口和引脚
    ├── sources.md           # 官方资料索引与下载来源
    ├── chip-info.txt        # esptool 只读查询的实机信息
    ├── usb-inventory.json   # 本次主机 USB 扫描快照
    ├── flash-backups/       # 原始 Flash 压缩备份与校验值
    └── datasheets/          # 官方原理图、LCD 和芯片 datasheet
```

## 硬件

用户已确认型号为 `ESP32-S3-LCD-1.47`。官方规格：ESP32-S3R8，双核 240 MHz，16 MB Flash，8 MB PSRAM，1.47 英寸 172×320 ST7789 SPI LCD，2.4 GHz Wi-Fi 和 Bluetooth LE 5。

完整的 LCD、TF 卡、RGB、USB、扩展排针引脚及核验范围见 [硬件调查](docs/hardware.md)，原厂资料见 [资料索引](docs/sources.md)。

## 屏幕与 RGB 演示

已经在序列号 `48:CA:43:A4:CA:88` 的实机上验证：开机显示 172×320 的月亮山景测试卡、文字、边框与红绿蓝色块，GPIO38 RGB 灯以低亮度每 2 秒换色。图片作为常量编入 Flash，无需 SD 卡或联网。预览见 [demo-preview.png](docs/demo-preview.png)，构建、烧录和更换图片的说明见 [固件目录](firmware/README.md)。

本次实机编译、Flash 写入校验和启动日志通过，用户确认画面和灯珠均正常。USB-A 接口确认是标准版，本型号不带 IMU；对 B 版 QMI8658 接线进行只读身份检测也未检出芯片。

## 重新扫描 USB

仅需 Linux 和 Python 3 标准库：

```bash
python3 bluetooth_homekit/scripts/inspect_usb.py
python3 bluetooth_homekit/scripts/inspect_usb.py --json
```

脚本从 sysfs 读取 USB 描述符并列出串口节点、稳定路径和当前访问权限；不会复位设备、打开串口或读写 Flash。容器或沙箱可能看得到 sysfs、却看不到主机 `/dev`，此时须在主机执行才能判断实际串口权限。

## 接入方案

使用环境为 HomePod，无 Home Assistant 或米家蓝牙网关。建议采用板内独立实现：

```text
小米温湿度计 3（PVVX）
       │ BLE 广播：温度、湿度、电量
       ▼
ESP32-S3：解码、缓存、LCD 显示
       │ Wi-Fi / HomeKit
       ▼
Apple Home + HomePod 家庭中枢
```

不需要电脑常驻或电脑端 `bridge` 服务。HomePod 通过家庭网络与 ESP32 上的 HomeKit 配件通信，不直接解码温湿度计的 PVVX 广播。

建议以 **Arduino-ESP32 + NimBLE-Arduino + HomeSpan** 为首版实现路线，LCD 沿用本板已核对的 ST7789 引脚。HomeSpan 官方支持 S3，支持通过 Wi-Fi 直接配对 Apple Home，且允许 BLE 同时用于其他设备通信；Wi-Fi/BLE 共存、库版本与屏幕驱动仍须通过实际构建和联调确认。

### 接收与显示

- 优先支持标准 BTHome v2（Service UUID `0xFCD2`），按目标 MAC 过滤，接收广播而不长期占用 GATT 连接。
- 根据实机现有设置决定是否兼容旧版 Custom/PVVX、ATC 格式；不要求用户先重新刷固件。PVVX 的变更记录说明从 6.0 起仅保留 BTHome v2，不能假定所有版本都能选择旧格式。
- 如果当前广播加密，在本地配置相应 bindkey，并完成解密、校验和计数器处理；无需把密钥提交到仓库或聊天。
- 缓存温度、湿度、电量、RSSI、最近更新时间，允许不同广播帧分别更新字段。PVVX 的 BTHome 实现会交替发送不同对象组合，不应要求每帧都有全部数据。
- LCD 显示读数、电量和数据新鲜度；长时间未收到广播时保留上次读数并明确标记过期，避免显示伪造的零值。

### Apple Home

发布标准 TemperatureSensor、HumiditySensor 和 BatteryService。Wi-Fi 与 HomeKit 配对信息通过本地配网保存到设备，不写入受版本管理的源码。手机通过配对码或二维码把 ESP32 加入家庭，由现有 HomePod 提供家庭中枢能力。

尚未验证实机配对、自动化、断线恢复或 BLE/Wi-Fi 同时工作时的稳定性。HomeSpan 是自行制作配件的实现，家庭 App 配对时可能显示未认证配件提示。

### 米家

当前不承诺米家可用。PVVX 作者明确说明自定义固件不受 MiHome 支持；文档中的 Xiaomi Gateway 3 特例针对旧款 `LYWSD03MMC`，不能直接推广到温湿度计 3。把广播改成 MIJIA 格式也不等于设备已完成米家认证、绑定或网关接入。

HomeKit 配件不会自动成为米家配件。Matter 可以作为后续互通方向研究，但“支持 Matter”本身不足以证明米家会接受自制温湿度传感器、桥接端点或开发证书。首版以 BLE 接收、LCD 和 Apple Home 为验收范围。

### 实机联调前需要确认

温湿度计尚未拿到电脑附近，本轮未验证真实广播。后续从刷机页面只读确认：背面型号（温湿度计 3 通常为 `MJWSD05MMC`）、PVVX 固件版本、MAC、广播类型及是否加密，再记录几帧广播与屏幕读数比对。暂不重刷、不改配置。

后续实现顺序：BLE 接收与解码 → 将真实读数接入现有屏幕 demo → HomeKit 配对与更新 → 断线及过期处理。目标芯片使用 `esp32s3`，不复用 `display_usage` 的 ESP32-C6 配置和墨水屏驱动。协议层、状态层和平台发布层分开，便于将来增加其他平台。

依据：[PVVX 项目说明](https://github.com/pvvx/ATC_MiThermometer)、[BTHome v2 格式](https://bthome.io/format/)、[HomeSpan](https://github.com/HomeSpan/HomeSpan)、[HomeSpan FAQ](https://github.com/HomeSpan/HomeSpan/blob/master/docs/FAQ.md)、[Apple 家庭中枢说明](https://support.apple.com/en-us/102557)。方案核对日期为 2026-10-23。
