# 原始 Flash 备份

`before-screen-demo-48ca43a4ca88.bin.gz` 是 2026-10-23 首次烧录屏幕演示前读取的完整 Flash，来自 USB 序列号 `48:CA:43:A4:CA:88` 的 Waveshare ESP32-S3-LCD-1.47。

- 原始大小：16,777,216 字节（16 MiB），包含分区表、原固件及数据分区。
- gzip 大小：1,021,628 字节（约 998 KiB）。Flash 中大量未使用空间可被压缩，无需保留 16 MiB 的展开副本。
- 压缩包解压后已与原始备份逐字节核验一致。

在此目录校验并解压：

```bash
sha256sum -c SHA256SUMS
gzip -dk before-screen-demo-48ca43a4ca88.bin.gz
sha256sum before-screen-demo-48ca43a4ca88.bin
```

解压后原始数据的 SHA256 应为：

```text
639b654abd76ca661e43698ec149e8dee6e3b1a23c21bde39dd9388eacea3723
```

压缩包保存在本机此目录，完整 Flash 转储及临时解压的 `.bin` 均由根目录 `.gitignore` 排除，不上传远端；仓库仅记录校验值和说明。新克隆的仓库不包含备份数据。本目录独立于 `.tools/`，清理编译工具或缓存不会删除原始固件备份。
