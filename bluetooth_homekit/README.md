# Bluetooth HomeKit

微雪 **ESP32-S3-LCD-1.47（USB-A 标准版）** 接收米家温湿度计的蓝牙广播，通过家庭 Wi-Fi 控制插座灯、两台空调伴侣和一台电暖器。板载屏幕以温湿度为主，灯泡图标显示插座的开关状态。配置后，开发板只需 USB 供电即可独立运行。

## 当前设备

| 项目 | 已确认内容 |
| --- | --- |
| ESP32 | ESP32-S3，16 MB Flash、8 MB PSRAM |
| 开发板序列号 / Wi-Fi MAC | `48:CA:43:A4:CA:88` |
| 当前局域网地址 | `192.168.0.120`，由路由器通过 DHCP 分配 |
| 温湿度计 | `MJWSD05MMC`，硬件 V2.3，自定义固件 V5.5 |
| 蓝牙名称 | `BTH_3328EF` |
| 蓝牙地址 | `A4:C1:38:33:28:EF` |
| 接收格式 | BTHome v2，服务 UUID `0xFCD2`，当前未加密 |
| 家庭配件 | 客厅灯、客厅空调、卧室空调、卧室电暖器、温湿度计，分别挂在同一座 HomeKit 桥下 |
| 灯 | 小米智能插座 4（`xiaomi.plug.04`），`192.168.0.123`，设备 ID `2277492036` |
| 客厅空调、卧室空调 | 米家空调伴侣 2（`lumi.acpartner.mcn02`），对应米家「空调插座」「空调插座2」 |
| 卧室电暖器 | 米家石墨烯踢脚线电暖器 2（`xiaomi.heater.ma7`） |

实际通信验证及字节格式见 [通信记录](docs/communication.md)，板型、引脚及原厂资料见 [硬件调查](docs/hardware.md)。

2026-11-16 完成开发板首次烧录、Wi-Fi 配网和 iPhone“家庭”配对。用户已确认家庭中能看到温湿度，设备端也确认已配对、读数持续更新。后续只需 USB 供电。实测资源和验收范围见 [验证记录](docs/validation.md)。

## 首次使用

1. 将固件烧录到上表对应的开发板；现有烧录脚本会核对 USB 序列号。
2. 开机自动接收温湿度计。没有 Wi-Fi 配置时，屏幕显示临时热点 `RoomClimate-CA88`、本机随机生成的热点密码，以及 HomeKit 配对码。
3. 用手机连接该临时热点，打开 `http://192.168.4.1`，填写家庭 **2.4 GHz Wi-Fi** 的名称和密码。ESP32 与手机、HomePod 需要处于允许局域网互访的同一家庭网络。
4. 配网后手机切回家庭 Wi-Fi，在“家庭 → 添加配件 → 更多选项”中选择 `Room Climate 3328EF`，使用屏幕显示的配对码。自制配件可能显示未认证提示。
5. 配网信息及配对关系保存在 ESP32。以后重新供电会自动联网、接收并更新读数。

热点每次开放五分钟，超时重启；没有保存 Wi-Fi 时，下一次启动会再次进入配网。热点密码和配对码不在源码中固定，也不需写入仓库。如果在配网页或串口菜单中另设了配对码，请保留自己输入的码；屏幕检测到变化后会显示 `USE YOUR CODE`，不会继续显示旧码。

需要重新配网时，按住 BOOT 约 3 秒进入菜单，按屏幕状态短按切换到 `3 WiFi setup`，再长按确认；不要选清空配对或恢复出厂，除非确实需要。使用串口也可发送 `A` 打开配网热点，发送 `W` 按提示配网。具体操作参见 [HomeSpan 用户指南](https://github.com/HomeSpan/HomeSpan/blob/2.1.8/docs/UserGuide.md)。

## 日常自动运行

首次加入“家庭”后，ESP32每次上电都会自行接收传感器广播、连接保存的Wi-Fi并启动HomeKit服务。USB只需供电，不需要电脑或网页保持打开。启动等待串口最多1.5秒，等待首个完整读数最多15秒，之后继续后台接收；没有串口连接或暂时收不到温湿度计都不会永久卡住启动。

温湿度计无需每天按蓝牙键。保持普通蓝牙广播开启，ESP32常驻扫描；设备重新进入接收范围后会自动恢复。使用配置网页后应主动断开网页与温湿度计的连接，避免配置连接占用无线通信。按钮的约80秒配置窗口和广播接收是不同机制；它不是每次接收读数必须执行的操作。

ESP32扫描周期100毫秒、扫描窗口50毫秒，收到变化后通过主循环更新HomeKit；没有额外的10秒上报等待，10秒仅是串口摘要间隔。HomeKit推送需要已配对且存在订阅连接，手机界面的显示刷新还受客户端影响。用户提供的配置截图显示广播间隔3000 ms、测量倍数4，即约每3秒广播、每12秒测量一次；这是截图配置，未通过GATT重新读回。无线接收不保证每帧到达。

## 查看状态与无线升级

手机或电脑连接同一局域网后，优先访问 [设备名称地址](http://RoomClimate-29A7271BB6F9.local:8080/)，也可使用 [当前IP地址](http://192.168.0.120:8080/)，可以查看温湿度、电量、读数时效、蓝牙与Wi-Fi信号、HomeKit配对及剩余内存。设备屏幕也显示当前IP和8080端口；拔掉电脑后用USB电源供电即可继续访问。

点击“无线升级”，选择本项目构建出的 `firmware.ino.bin`，上传成功后设备自动重启并保留网络与家庭配对。升级入口不需要密码。不要选合并镜像 `merged.bin`；升级期间保持供电，约30秒后查看状态页。实现和限制见 [固件说明](firmware/README.md#局域网管理)。

网关DHCP保留地址应绑定Wi-Fi MAC `48:CA:43:A4:CA:88`；HomeKit广播中的 `29:A7:27:1B:B6:F9` 是配件标识，不是用于DHCP绑定的网卡MAC。当前IP为路由器分配值，未成功绑定前仍可能变化。

## 数据与状态

- 按完整蓝牙地址过滤，只处理目标传感器的 BTHome 广播；不保持 GATT 连接，也不保存周围设备列表。
- 温湿度、电量、电压可能分散在不同广播帧中，分别更新缓存。
- 温度或湿度超过 120 秒未更新，该测量值标为过期；保留最后读数，并向 HomeKit 设置 `StatusFault` 和 `StatusActive`。恢复收到对应字段后自动恢复。
- 屏幕在没有读数时显示 `-`，不会用零冒充实时读数。配网过程中屏幕和蓝牙接收仍独立运行。
- HomeKit 要求温湿度数值特征始终存在；首次尚未收到数据时，初始化数值同时标为故障和未激活。忽略状态标记的客户端仍可能显示零。启动会先等待最多 15 秒获取真实初值。
- 电量服务只采用实际收到的电量，最后值保存到设备；标准电量服务没有过期标记，因此家庭中可能保留最后电量。屏幕可单独标记电量过期。低电量阈值为 20%。
- 当前设备无需 bindkey。如果后续改成加密广播，程序会拒绝解析并记录状态；当前版本未实现加密帧解密，不应直接开启加密而期待继续接收。

## 用小米智能插座 4 控灯

在仓库根目录运行以下命令。首次安装依赖后，用绑定插座的米家 App 扫描终端二维码。脚本读取插座的实际开关状态，局域网密钥保存在仅当前用户可读写的 `bluetooth_homekit/work/plug.token`。

```bash
python3 -m venv bluetooth_homekit/.tools/miio
bluetooth_homekit/.tools/miio/bin/pip install python-miio==0.5.12 mijiaAPI==5.0.0
bluetooth_homekit/.tools/miio/bin/python bluetooth_homekit/scripts/inspect_plug.py
```

再次检查时只运行最后一行。插座 IP 变化时传入 `--address 新地址`，需要重新扫码时传入 `--login`。

烧录固件后，通过 USB 将密钥写入开发板一次：

```bash
python3 bluetooth_homekit/scripts/provision_plug.py
```

密钥保存在板子的 NVS 中，重启和普通无线升级后继续有效。建议在路由器为插座保留上表地址。长期更换地址时，同时更新 `firmware/src/plug/plug.h` 中的目标 IP 并重新构建。

灯的固件默认名为「客厅灯」。可以在 iPhone「家庭」中单独设置灯的名称和房间。灯具自身的电源开关应保持打开。家庭和维护页可开关插座，插座实体键与米家造成的变化由开发板约每 3 秒读取一次。维护页按设备列出温湿度计和灯，并单列开发板状态及无线升级入口。

## 接入空调和电暖器

先按上节配置客厅灯。使用同一米家账号准备三台设备的本地配置，然后构建并通过维护页上传 `firmware/build/firmware.ino.bin`。

```bash
bluetooth_homekit/.tools/miio/bin/python bluetooth_homekit/scripts/prepare_climate.py
bash bluetooth_homekit/scripts/build.sh
```

首次运行会显示米家二维码。脚本把本地配置保存到仅当前用户可读写的 `work/climate-devices.json`，并用该开发板已保存的客厅灯密钥加密设备配置。开发板首次加载后写入 NVS，后续固件可以直接读取。更换设备或路由器分配的 IP 发生变化时，用 `--refresh` 重新读取并升级固件。

三台设备在「家庭」中分别命名、分配房间。卧室空调显示同房间蓝牙温湿度计的实测值，电暖器显示自身读数，客厅空调的当前室温留空。维护页上每台设备的「开机」或「关机」按钮点按即生效。调整温度、模式或档位后，点「应用设置」保存。两台空调支持选择除湿或纯送风，也可以查看实际功率。空调控制取决于米家伴侣匹配的红外码。开发板只在收到控制请求时更改设备设置。

## 目录

```text
bluetooth_homekit/
├── firmware/
│   ├── firmware.ino
│   ├── assets/                 # 历史显示演示图片，当前固件不编入
│   └── src/
│       ├── main.cpp            # 启动、调度和运行状态日志
│       ├── config.h            # 目标传感器、扫描参数、版本
│       ├── protocol/           # BTHome 解码和 miIO 局域网会话
│       ├── sensor/             # 蓝牙接收、线程安全快照、时效
│       ├── plug/               # 插座局域网通信、密钥与开关状态
│       ├── climate/            # 空调、电暖器的配置、读数和控制
│       ├── display/            # ST7789 绘制与独立刷新任务
│       ├── homekit/            # 配网、配对及标准服务
│       └── network/            # 局域网状态页面及无线升级
├── scripts/                    # 安装、构建、烧录、检测、串口读取
├── tests/                      # 协议和数据过期的本机测试
├── docs/                       # 硬件、通信及验证资料
└── work/                       # 忽略版本控制的本地检查产物
```

## 构建与检查

在仓库根目录执行：

```bash
bash bluetooth_homekit/scripts/install_arduino.sh
bash bluetooth_homekit/tests/run.sh
bash bluetooth_homekit/scripts/build.sh
bash bluetooth_homekit/scripts/flash.sh
python3 bluetooth_homekit/scripts/monitor.py --seconds 60
```

固定依赖：Arduino CLI 1.5.1、Arduino-ESP32 3.3.8、HomeSpan 2.1.8、NimBLE-Arduino 2.5.1。旧命令 `build_demo.sh`、`flash_demo.sh` 转发到新入口。工具链保存在忽略的 `.tools/`，产物位于 `firmware/build/`。固件选项和资源使用见 [固件说明](firmware/README.md)。

HomePod 或 Apple TV 可承担家庭中枢，以接收状态通知、支持自动化和远程访问。首次获取插座、空调伴侣和电暖器的密钥需要米家扫码，日常控制由 ESP32 通过局域网完成。
