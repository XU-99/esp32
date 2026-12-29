# 诊断前的完整 Flash 备份

设备：USB 序列号 / 芯片 MAC `D4:05:92:40:8E:64`，ESP32-S3，实机 Flash 为 4 MiB。备份日期：2026-10-26（Asia/Shanghai）。

在任何诊断固件写入前，通过 esptool 5.6.0 连续两次读取地址 `0x000000` 起的 `0x400000` 字节，两份内容逐字节一致。归档为 `before-diagnostics-D40592408E64.bin.gz`，解压后再次比对一致。原始内容 SHA256：

```text
9f6895d4bebd2f898b79e2022cdf56ade860cbeb9f2b2be46c0aafa9da5cbeb5
```

原始长度为 4,194,304 字节，压缩后为 812,832 字节。机器可读记录见 [backup-info.json](backup-info.json)，压缩文件校验值见 [SHA256SUMS](SHA256SUMS)。备份保存现有固件和 Flash 内的配置，不包含 eFuse；本次未修改 eFuse。

完整备份含设备蓝牙身份密钥，只在本机保存。新克隆的仓库仅含校验值和这份说明。烧录或恢复前，需将同一块板的原始压缩备份通过安全渠道放回本目录，保留原文件名。

在本目录执行以下命令校验备份。

```bash
sha256sum -c SHA256SUMS
```

需要恢复时，先校验，再从仓库根目录解压到临时目录：

```bash
gzip -dc imu_matrix/docs/flash-backups/before-diagnostics-D40592408E64.bin.gz > /tmp/imu-matrix-restore.bin
sha256sum /tmp/imu-matrix-restore.bin
```

确认原始 SHA256 和目标板序列号一致后，使用安装了 `scripts/requirements-tools.txt` 的 Python 环境执行（下面为本次环境）：

```bash
imu_matrix/.tools/inspect-venv/bin/python -m esptool \
  --chip esp32s3 \
  --port /dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_D4:05:92:40:8E:64-if00 \
  --after hard-reset write-flash 0 /tmp/imu-matrix-restore.bin
```

恢复会替换诊断固件与之后修改的 Flash 配置。本次未执行恢复，备份仍保存在此目录。
