# ESP32

基于 ESP32 的固件、电脑端工具与硬件参考资料。

## 项目

| 目录 | 内容 |
| --- | --- |
| [`display_usage/`](display_usage/README.md) | 使用 Waveshare ESP32-C6-Zero 和 4.2 英寸黑白墨水屏显示 Codex / Cursor 用量，包含电脑桥接服务、固件、安装与烧录脚本、硬件资料。 |
| [`Test/`](Test/ARC_PROGRESS_IMPLEMENTATION.md) | 150° 环状渐变进度条的实现说明与示例。 |

## 使用

墨水屏项目的接线、桥接服务配置、ESP-IDF 安装、固件构建与烧录步骤见 [display_usage/README.md](display_usage/README.md)。

本机配置、登录会话、虚拟环境、工具链和构建产物由根目录及各子项目的 `.gitignore` 排除；电脑桥接配置从 `display_usage/bridge/config.example.toml` 创建。
