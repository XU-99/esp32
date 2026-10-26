# ESP32

基于 ESP32 的固件、电脑端工具与硬件参考资料。

## 项目

| 目录 | 内容 |
| --- | --- |
| [`display_usage/`](display_usage/README.md) | 使用 Waveshare ESP32-C6-Zero 和 4.2 英寸黑白墨水屏显示 Codex / Cursor 用量，包含电脑桥接服务、固件、安装与烧录脚本、硬件资料。 |
| [`bluetooth_homekit/`](bluetooth_homekit/README.md) | Waveshare ESP32-S3-LCD-1.47 屏幕图片与 RGB 灯 demo、Bluetooth / HomeKit 接入方案、USB 扫描工具与硬件资料。 |
| [`Test/`](Test/ARC_PROGRESS_IMPLEMENTATION.md) | 150° 环状渐变进度条的实现说明与示例。 |

## 使用

墨水屏项目的接线、桥接服务配置、ESP-IDF 安装、固件构建与烧录步骤见 [display_usage/README.md](display_usage/README.md)。

所有忽略规则统一维护在根目录的 [`.gitignore`](.gitignore)，排除本机配置、登录会话、虚拟环境、工具链和构建产物；电脑桥接配置从 `display_usage/bridge/config.example.toml` 创建。

各项目的 `.tools/` 存放安装脚本下载的本机编译工具链（ESP-IDF 或 Arduino CLI、ESP32 编译器等）及缓存，不提交到仓库。`bluetooth_homekit/.tools/backups/` 还保存了刷机前的原始 Flash 备份，清理缓存时应保留。
