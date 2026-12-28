# 温湿度计通信记录

2026-11-16（Asia/Shanghai）通过电脑蓝牙扫描与标准 GATT 读取确认：

| 字段 | 实测 |
| --- | --- |
| 名称 / MAC | `BTH_3328EF` / `A4:C1:38:33:28:EF` |
| 型号 `0x2A24` | `MJWSD05MMC` |
| 固件来源 `0x2A26` | `github.com/pvvx` |
| 硬件 `0x2A27` | `V2.3` |
| 软件版本 `0x2A28` | `V5.5` |
| 温度 `0x2A6E` | 24.06°C |
| 湿度 `0x2A6F` | 57.54% |
| 电量 `0x2A19` | 100% |
| 扫描 RSSI | 约 −42 dBm |

[TelinkMiFlasher 页面](https://pvvx.github.io/ATC_MiThermometer/TelinkMiFlasher.html)已用隐藏浏览器打开并尝试连接；该浏览器未提供 `navigator.bluetooth`，无法完成 Web Bluetooth 设备选择。因此实机读取通过 Linux BlueZ 完成，读取后已断开。没有刷写或修改温湿度计设置，也没有提取密钥。

## 两条通信路径

页面对自定义固件使用 GATT 服务 `0x1F10`、特征 `0x1F1F`，可读取配置、订阅通知并发送操作命令；设备版本来自标准 `0x180A` 服务。该页面同时提供固件更新等写操作，本次未执行。

ESP32 日常运行使用 BLE 广播：`0xFCD2` 服务的 BTHome v2 数据。这种方式不长期占用连接，也不依赖电脑或网页。当前服务数据首字节为 `0x40`：版本2，加密位0，因此不需要密钥。

## 实测广播示例

服务 UUID 不包含在下列字节中：

```text
40 00 54 01 64 02 70 09 03 68 16
```

| 字节 | 解释 |
| --- | --- |
| `40` | BTHome v2，未加密 |
| `00 54` | 包序号84 |
| `01 64` | 电量100% |
| `02 70 09` | 有符号小端 `0x0970 / 100` = 24.16°C |
| `03 68 16` | 无符号小端 `0x1668 / 100` = 57.36% |

另一帧：

```text
40 00 53 0c b8 0c 10 00 11 01
```

包含包序号83、电压3256 mV、二值状态，不包含温湿度。接收端只更新本帧出现的字段，不应将缺少的字段清零。广播与随后读取的 GATT 数值可能因采样时刻不同而略有变化。

## 重复检查

Linux 主机安装了 BlueZ 和 Python `dbus` 后运行：

```bash
python3 bluetooth_homekit/scripts/inspect_sensor.py --seconds 20
```

脚本只扫描目标地址并读取标准特征，不执行自定义配置、配对、激活、密钥提取或升级；退出时停止自己的扫描并断开自己建立的连接。设备不在附近或被别的客户端占用时，会明确报错。

协议依据：[BTHome v2 格式](https://bthome.io/format/)、[固件项目](https://github.com/pvvx/ATC_MiThermometer)、[网页源码](https://github.com/pvvx/ATC_MiThermometer/blob/master/TelinkMiFlasher.html)。
