# Coding Balance E-Paper

用 Waveshare ESP32-C6-Zero 和 4.2 英寸黑白墨水屏显示 Codex / Cursor Coding Plan 余额。屏幕每次只访问局域网内的电脑桥接服务，ChatGPT 与 Cursor 凭据不会进入 ESP32。

## 方案结论

```text
Codex app-server ─────┐
                     ├─ 电脑 usage bridge ──HTTP/Bearer── ESP32-C6-Zero ──SPI── 4.2" EPD
Cursor 网页持久会话 ─┘
```

- Codex 个人版：电脑调用官方 `codex app-server` 的 `account/rateLimits/read`。本机已验证可返回 Plus 计划的真实用量窗口。
- Cursor Team：首次在专用 Chrome 窗口中人工完成登录/SSO/MFA，之后桥接服务复用持久会话，无需保存密码或 Admin API Key。网页读取不是 Cursor 官方 API，页面变化时可能需要更新解析规则。
- ESP32 直连服务方不可取：设备既无法复用电脑里的 Codex 登录，也不应保存 ChatGPT/Cursor 长期凭据。电脑桥接同时解决 ESP32 无法使用 VPN 的问题。
- 网络故障：桥接端保留 last-known-good 快照；屏幕请求失败时保留上次数据并标记离线/过期。

## 项目结构

```text
display_usage/
├── bridge/                  # 电脑侧 Python 服务与可选网页依赖
│   ├── usage_bridge.py
│   ├── config.example.toml
│   └── tests/
├── firmware/
│   ├── src/                 # ESP32 主程序、UI、HTTP 与 EPD 驱动
│   ├── CMakeLists.txt
│   └── sdkconfig.defaults
├── scripts/                 # 安装、检查、烧录和手动刷新入口
└── docs/                    # 硬件资料与 UI 示意图
```

## 接线

本项目只支持 Waveshare ESP32-C6-Zero。USB 口朝上时，使用开发板左侧 `3V3` 下方连续的 GPIO0–5，接线不交叉；同时避开 GPIO8（板载 RGB）、GPIO9/15（启动绑带）、GPIO12/13（原生 USB）和 TX/RX。转接板为单控制器，`CS2` 不接。

| 墨水屏转接板 | ESP32-C6-Zero | 板上位置 | 说明 |
|---|---:|---|---|
| `3V3` | `3V3(OUT)` | 左侧第 3 脚 | 只能接 3.3V |
| `GND` | `GND` | 左侧第 2 脚 | 共地 |
| `DIN` | `GPIO0` | 左侧第 4 脚 | 软件 SPI MOSI |
| `CLK` | `GPIO1` | 左侧第 5 脚 | 软件 SPI SCLK |
| `CS` | `GPIO2` | 左侧第 6 脚 | 低有效 |
| `DC` | `GPIO3` | 左侧第 7 脚 | 命令/数据选择 |
| `RES` | `GPIO4` | 左侧第 8 脚 | 低有效复位 |
| `BUSY` | `GPIO5` | 左侧第 9 脚 | 本屏高电平忙 |
| `CS2` | 不接 | — | 仅级联/双控制器屏使用 |

先断开 USB 再接线。FPC 已由转接板处理升压与高压引脚，不要把 FPC 直接接 ESP32，也不要给转接板 `3V3` 脚接 5V。

### USB 供电

开发板单独通过 USB 供电足够。使用质量正常的 USB 数据线时，开发板的 3.3V 输出通常可以同时供一块 4.2 英寸转接板；若刷屏或 Wi-Fi 发射时发生 brownout/reboot，再改用独立稳压 3.3V 电源，并保持两块板共地。不要同时从两个外部电源反向灌入 3.3V。

## 1. 配置电脑桥接

要求 Python 3.11+。Cursor 网页读取使用 Playwright，并直接驱动系统 Chrome。

```bash
cd display_usage
./scripts/install_bridge.sh
source .venv/bin/activate
cp bridge/config.example.toml bridge/config.toml
```

Cursor 固定使用网页会话，没有 Admin API 或手动数据分支。首次登录由普通系统 Chrome 完成，不注入浏览器自动化：

```bash
python bridge/usage_bridge.py --config bridge/config.toml --cursor-login
```

在打开的专用 Chrome 窗口中完成 Cursor 登录，并进入 Usage/Spending 页面；看到百分比后关闭这个专用 Chrome 窗口，再回到终端按 Enter。会话保存在 `bridge/state/cursor-native-profile/`，不会提交到版本库，但其中包含登录 Cookie，应按凭据保护。正常采集默认使用无头 Chrome，不会弹出窗口；仅登录或会话失效时需要显示浏览器。

验证 Codex 与 Cursor 都返回 `status: ok`：

```bash
python bridge/usage_bridge.py --config bridge/config.toml --once
```

安装用户级 systemd 后台服务：

```bash
./scripts/bridge_service.sh install
```

安装脚本会把当前 `codex` 可执行文件所在目录写入服务的 `PATH`，避免后台服务因找不到 Codex 而持续显示旧缓存。

脚本首次执行时生成 64 字符 Token，永久保存在权限为 `600` 的 `bridge/state/bridge.env`。服务异常会自动重启，终端关闭不会影响；电脑重启并登录后会自动启动。日常管理：

```bash
./scripts/bridge_service.sh status
./scripts/bridge_service.sh restart
./scripts/bridge_service.sh logs
./scripts/bridge_service.sh show-token
```

Token 不需要重复填写；只需把 `show-token` 的结果复制到 ESP32 的 `Bridge bearer token` 一次。

网页模式读取 Included Usage 的 `Cursor Models` 与 `Other Models`，采用使用率较高、剩余额度较低的池，并解析 `Resets in ... days`。若另一版页面提供 `Total ...% used`，则优先使用 Total。采集会先等待 `settle_seconds`，拒绝 `CURRENT PLAN —` 加载占位值，并要求百分比连续稳定 `stable_seconds` 后才接受。页面文案变化时，可以在 `cursor.usage_regex` 配置捕获 used 百分比的正则；登录过期则重新运行 `--cursor-login`。

`[weather]` 默认通过 Open-Meteo 获取上海当前温度、湿度和 WMO 天气代码。城市名、经纬度、时区、接口地址与超时均位于 `bridge/config.toml`，可替换为其他城市。Codex 返回多个限额池时保持接口原始顺序：第一个池驱动主进度条，第二个池显示在卡片底行，并使用限额池名称区分，不再显示两个含义不明的 `WEEKLY`。

接口为 `http://<电脑局域网IP>:8765/v1/usage`。`/healthz` 不需要 Token。Bearer Token 在普通 HTTP 中不加密，只应放在可信局域网中；公共/访客 Wi-Fi 请用防火墙或隔离 VLAN。

## 2. 配置与构建固件

安装脚本默认使用当前稳定版 ESP-IDF v6.0.2，并把源码与缺少的 CMake/Ninja 放在未跟踪的 `.tools/`：

```bash
./scripts/install_idf.sh
source scripts/export_env.sh
idf.py -C firmware set-target esp32c6
idf.py -C firmware menuconfig
```

在 `Coding balance display` 菜单设置：

- Wi-Fi SSID / password
- `Bridge usage URL`：电脑局域网 IP，不能填 `127.0.0.1`
- 与电脑一致的 Bearer Token
- `Bridge request timeout in seconds`：默认 45 秒，覆盖首次启动无头浏览器时较慢的采集过程
- `Fetch interval in minutes`：屏幕刷新频率，当前默认 1 分钟
- Wi-Fi 固定使用 2.4GHz，这是 ESP32-C6 支持的无线频段
- `Optional Wi-Fi BSSID lock`：双频/三频路由器隔离不同无线接口时，可锁定到电脑所在的 BSSID；留空则自动选择
- `Manual refresh HTTP port`：电脑手动触发端口，默认 `8080`
- `POSIX timezone`：默认 `CST-8`（中国标准时间）
- `Use software SPI`：保持开启；原墨水屏与转接板已用软件 SPI 连续整帧写入验证稳定
- 软件 SPI 半周期：默认 5 µs，优先保证长杜邦线和手焊转接板上的信号完整性

构建：

```bash
./scripts/check.sh
```

生成的 `firmware/sdkconfig` 含 Wi-Fi/Token，不应提交。

## 3. 烧录

当前 ESP32-C6FH8（8MB Flash）识别为 `/dev/ttyACM0`，稳定设备路径为：

```text
/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_AC:EB:E6:2C:C8:DC-if00
```

Linux 当前用户需要串口权限；若 `groups` 中没有 `dialout`，先执行并重新登录：

```bash
sudo usermod -aG dialout "$USER"
```

接线复查完成后执行：

```bash
./scripts/flash.sh
```

脚本会烧录并打开串口日志。启动时先完整全刷建立 Base Map；每次局刷前会从 ESP32 内存恢复上一帧到控制器的基准 RAM，局刷后仍进入深度休眠。连续执行 30 次全屏局刷后，再完整全刷清除残影并重新计数。

## 手动刷新

ESP32 联网后在局域网监听 `POST /refresh`，并复用固件中的 Bearer Token。先把 ESP32 的局域网地址保存到未跟踪的 `bridge/state/device.env`：

```bash
CODING_BALANCE_HOST=192.168.31.170
CODING_BALANCE_PORT=8080
```

当前 C6 固定使用 `192.168.31.170/24`，网关和 DNS 均为 `192.168.31.1`。这些值由
`firmware/sdkconfig` 中的 `CONFIG_USAGE_WIFI_STATIC_IP`、`GATEWAY`、`NETMASK` 和
`DNS` 配置，不写死在源码中；若更换局域网，需要同步修改 `bridge/state/device.env`。

电脑端手动选择局刷或整刷：

```bash
./scripts/refresh_display.sh partial
./scripts/refresh_display.sh full
```

也可以在第二个参数临时指定地址，例如 `./scripts/refresh_display.sh partial 192.168.31.170`。

接口只唤醒同一个显示任务；它会重新获取 Codex/Cursor 数据，再执行指定的局刷或整刷。强制整刷会将局刷计数归零，两种手动模式都会从执行时刻重新开始配置的 1 分钟倒计时，因此不会与定时刷新并发或紧邻重复刷新。若已有一条刷新请求在排队，接口会明确返回 `409 busy`，不会静默合并多次命令。

## 屏幕与驱动

已按随屏资料确认：

- 型号：`HINK-E042A13-A0`，参考工程 `GDEY042T81`
- 分辨率：400×300，黑白 1-bit
- 驱动序列：随屏 `GDEY042T81_Arduino` 参考工程，完整刷新 `0xF7`
- BUSY：高电平忙
- 参考工程支持全刷、快刷及带专用 70-byte LUT 的局刷；当前主程序启动全刷后局刷 30 次，再周期性全刷清除残影
- 扫描方向：X/Y 正向递增，400×300 连续整帧写入
- 软件 SPI 使用实物验证稳定的 5 us 半周期；每个字节内保持不可抢占并按参考工程逐字节切换 CS，避免 Wi-Fi 任务或时钟干扰破坏后续字节边界；整刷完成并等待 BUSY 后进入深度休眠

同一 `HINK-E042A13-A0` 丝印存在不同批次资料，驱动命令序列以本项目 `docs/4.2黑白HINK-E042A13-A0/GDEY042T81_Arduino/` 中已在实物验证的示例为准。

## UI

`docs/ui-mockup-v2.png` 由固件同一份 `ui_render()`、字库和坐标直接生成，不是独立绘制的近似图。UI 修改后执行：

```bash
./scripts/render_ui_mockup.sh
```

顶栏优先显示当前时间，并显示日期/联网状态；两张卡片分别展示 Codex 和 Cursor 剩余比例、连续实心进度条与重置信息；底栏固定显示 `Lucas ♥ FiFi`，文字可通过 `CONFIG_USAGE_FOOTER_TEXT` 修改。最终示意图见 [ui-mockup-v2.png](docs/ui-mockup-v2.png)。实际固件使用同样的 400×300、纯黑白布局。

## 验证

```bash
.venv/bin/python -m unittest discover -s bridge/tests -v
.venv/bin/python -m py_compile bridge/usage_bridge.py
.venv/bin/python bridge/usage_bridge.py --config bridge/config.example.toml --once
```

最后一条需要先完成 Cursor 网页登录。登录过期、页面变化或某个 provider 失败时，另一个 provider 仍会独立返回，桥接端会继续提供最近一次成功数据并标记为 stale。
