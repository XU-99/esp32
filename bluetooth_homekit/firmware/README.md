# 家庭设备 HomeKit 桥接固件

适用板：Waveshare ESP32-S3-LCD-1.47，USB-A 标准版。背光 GPIO48，SPI 时钟40、MOSI45、CS42、DC41、RST39，RGB GPIO38。ST7789 初始化、X 偏移34、BGR 和小端像素传输沿用已验证的屏幕演示。

## 模块边界

| 目录 / 文件 | 职责 |
| --- | --- |
| `src/config.h` | 固定目标传感器和扫描参数；没有 Wi-Fi 密码或配对码 |
| `src/protocol/` | 解码 BTHome 广播，提供共用的 miIO 局域网会话 |
| `src/sensor/receiver.*` | NimBLE 被动扫描，按目标 MAC 和服务过滤 |
| `src/sensor/state.*` | 合并部分广播帧，为每项测量记录时间，通过临界区传递快照 |
| `src/plug/` | 通过 miIO 读写插座的 MIoT 开关属性，串行处理查询与控制，向各界面提供确认后的状态 |
| `src/climate/` | 空调伴侣和电暖器的本地配置、轮询和写后回读 |
| `src/homekit/climate.*` | 空调和电暖器的独立 HomeKit 服务与室温来源 |
| `src/display/display.*` | 轻量 ASCII 字体、文本排版和 ST7789 分块传输 |
| `src/display/controller.*` | 独立刷新任务，避免首次配网阻塞屏幕时效更新 |
| `src/homekit/accessory.*` | HomeSpan 标准传感器及灯服务、本地配网、状态和配对凭据管理 |
| `src/network/` | 局域网状态页、JSON接口及流式无线升级；HTTP任务与HomeKit主循环分离 |
| `src/main.cpp` | 启动顺序、模块调度、RGB 状态灯及串口摘要 |

数据在蓝牙回调中解析、合并，回调不操作屏幕或 HomeKit。HomeKit 从主循环读取快照；屏幕任务也读取一致快照。Wi-Fi/BLE 共享无线资源：扫描周期100 ms、窗口50 ms、被动连续扫描，扫描结果不保留在列表中。

## 构建参数

```text
esp32:esp32:esp32s3
FlashSize=16M
PSRAM=opi
USBMode=hwcdc
CDCOnBoot=cdc
PartitionScheme=app3M_fat9M_16MB
```

无线升级写入备用的 3 MiB 程序槽，校验通过后切换并重启。屏幕使用 172 字节的分块像素缓冲，ASCII 字符和灯泡共用 480 字节字模，显示任务栈为 4 KiB。构建大小和实测结果见 [验证记录](../docs/validation.md)。

从项目目录运行：

```bash
bash scripts/install_arduino.sh
bash tests/run.sh
bash scripts/build.sh
bash scripts/flash.sh
python3 scripts/monitor.py --seconds 60
```

烧录脚本只接受 USB 序列号 `48:CA:43:A4:CA:88`；传入 `/dev/ttyACM*` 也会反查序列号。更新另一块板之前应主动修改目标约束，而不是绕过校验。

## 配置、状态与恢复

目标 MAC 及名称在 `src/config.h`。本版固定处理 `BTH_3328EF` / `A4:C1:38:33:28:EF` 的未加密 BTHome v2。协议不依赖蓝牙配对和 bindkey；未实现的加密格式会被明确拒绝。

Wi-Fi、HomeKit 配对及本机随机热点密码保存在 NVS。普通重新烧录应用不主动清除 NVS；不要把配对码或家庭 Wi-Fi 密码写进代码。改变 HomeKit 配对码后，如果显示 `USE YOUR CODE`，请使用自己保存的新码。

RGB：橙色表示尚未收到有效温湿度或数据过期；蓝色表示有有效读数、Wi-Fi尚未连接；绿色表示有效读数且Wi-Fi已连接。配网期间屏幕继续刷新，RGB在主循环恢复后更新。

串口每10秒输出 `SENSOR` 和 `SYSTEM` 摘要，包含计数、读数、时效、RSSI、内部可用内存、最大连续内存及配对状态。首次热点配置期间 HomeSpan 会等待用户操作，因此主循环摘要暂停，蓝牙与屏幕任务继续运行。

`monitor.py`使用Linux终端接口读取USB串口，不主动切换DTR/RTS，并关闭串口挂断时的控制线变化，避免监视工具开关串口触发芯片复位。

本次更新前的完整16 MiB备份保存在本地 `docs/flash-backups/before-homekit-20261116.bin.gz`，已校验解压长度和内容一致。原始镜像 SHA-256：`5d166b3fbf8c55f9d7a191606722e331121d7cbb316d4281c893a3cf68de34ee`。这类完整备份可能包含设备配置，默认不纳入版本控制。更早的原厂备份与历史显示演示资料仍保留。

## 局域网管理

状态页为 `http://设备IP:8080/`，升级页为 `/update`，只读JSON接口为 `/api/status`。HomeKit继续使用80端口。屏幕显示当前IP和网页端口。网页无外部脚本、字体或云服务依赖，每5秒刷新一次；后台测量及HomeKit推送不受此间隔限制。

按设备使用者的要求，升级入口不设密码。网页每次启动获取随机请求令牌，上传时携带该令牌，避免其他网站直接发起跨站升级；它不限制同一局域网内主动访问页面的人。页面不能通过配置热点执行升级。

上传文件必须是本项目构建的 `firmware/build/firmware.ino.bin`，不要使用 `merged.bin`。页面以二进制流上传，服务器先检查大小和类型，再以1 KiB缓冲写入备用槽；无数据等待超时5秒，总上传时限5分钟。服务端检查ESP32-S3镜像头、本项目位于首个数据段的标识、完整镜像及SHA-256，失败不会切换启动槽。项目标识用于防止误选，不是固件签名认证。更新过程保留NVS中的Wi-Fi及HomeKit配对。

HTTP服务独立任务栈8 KiB，最多3个连接。主循环通过原子状态接收升级进度和重启请求，HTTP任务不访问HomeKit控制器列表。配网状态回调会即时关闭升级门禁，避免配网页阻塞主循环时仍接受升级。

升级成功约30秒后重新打开状态页。格式正确但自身存在启动故障的新固件，不保证自动回滚；这种情况可能需要USB恢复。升级不能改变分区表，分区布局变更应通过USB进行。
