# ESP32

基于 ESP32 的固件、电脑端工具与硬件参考资料。

## 项目

| 目录 | 内容 |
| --- | --- |
| [`display_usage/`](display_usage/README.md) | 使用 Waveshare ESP32-C6-Zero 和 4.2 英寸黑白墨水屏显示 Codex / Cursor 用量，包含电脑桥接服务、固件、安装与烧录脚本、硬件资料。 |
| [`bluetooth_homekit/`](bluetooth_homekit/README.md) | Waveshare ESP32-S3-LCD-1.47 屏幕图片与 RGB 灯 demo、Bluetooth / HomeKit 接入方案、USB 扫描工具与硬件资料。 |
| [`imu_matrix/`](imu_matrix/README.md) | Waveshare ESP32-S3-Matrix 的三轴姿态解算、8×8 点阵告警和 BOOT 按键 Grip 指令，包含 USB 串口读取、构建与烧录工具。 |
| [`Test/`](Test/ARC_PROGRESS_IMPLEMENTATION.md) | 150° 环状渐变进度条的实现说明与示例。 |

## 使用

墨水屏项目的接线、桥接服务配置、ESP-IDF 安装、固件构建与烧录步骤见 [display_usage/README.md](display_usage/README.md)。

所有忽略规则统一维护在根目录的 [`.gitignore`](.gitignore)，排除本机配置、登录会话、虚拟环境、工具链和构建产物；电脑桥接配置从 `display_usage/bridge/config.example.toml` 创建。

各项目的 `.tools/` 仅供本机编译，存放 ESP-IDF 或 Arduino CLI、ESP32 编译器等；板子运行不依赖它，删除后可通过安装脚本重建。Bluetooth HomeKit 的安装脚本会在安装成功后删除下载缓存。刷机前的原始 Flash 备份独立保存在 [`bluetooth_homekit/docs/flash-backups/`](bluetooth_homekit/docs/flash-backups/README.md)。
