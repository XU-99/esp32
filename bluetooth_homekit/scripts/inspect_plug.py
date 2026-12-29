#!/usr/bin/env python3
"""Check the Xiaomi Smart Plug 4 relay over the local network."""

import argparse
import re
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

from miio import Device
from miio.exceptions import DeviceException
from mijiaAPI import APIError, LoginError, mijiaAPI
from requests import RequestException


TOKEN_FILE = Path(__file__).resolve().parents[1] / "work" / "plug.token"
MODEL = "xiaomi.plug.04"


def login(did):
    if not sys.stdin.isatty():
        raise ValueError("请在本机终端运行扫码登录。")
    with TemporaryDirectory() as session:
        api = mijiaAPI(session)
        api.login()
        result = api._request("/v2/home/device_list_page",
                              {"dids": [did], "limit": 1}, refresh_token=False)
        for device in result.get("list", []):
            if str(device.get("did")) == did and device.get("model") == MODEL:
                token = device.get("token") or ""
                if re.fullmatch(r"[0-9a-fA-F]{32}", token):
                    return token
                raise ValueError("小米返回了插座记录，但没有提供有效的局域网 token。")
        raise ValueError("该账号下没有找到指定设备 ID 的小米智能插座 4。")


def save_token(token):
    TOKEN_FILE.parent.mkdir(exist_ok=True)
    with TemporaryDirectory(dir=TOKEN_FILE.parent) as directory:
        path = Path(directory) / "plug.token"
        path.touch(mode=0o600)
        path.write_text(token + "\n", encoding="ascii")
        path.replace(TOKEN_FILE)


def read_state(address, did, token):
    plug = Device(address, token)
    if str(plug.device_id) != did:
        raise ValueError("此 IP 返回的设备 ID 与目标插座不符。")
    prop = {"did": did, "siid": 2, "piid": 1}
    result = plug.send("get_properties", [prop])
    if isinstance(result, list) and len(result) == 1 and isinstance(result[0], dict):
        row = result[0]
        if (row.get("siid") == 2 and row.get("piid") == 1
                and row.get("code") == 0 and isinstance(row.get("value"), bool)):
            return row["value"]
    raise ValueError("插座未返回有效的开关状态。")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--address", default="192.168.0.123")
    parser.add_argument("--did", default="2277492036")
    parser.add_argument("--login", action="store_true", help="log in again by QR code")
    args = parser.parse_args()
    try:
        token = TOKEN_FILE.read_text(encoding="ascii").strip() if TOKEN_FILE.exists() else ""
        if args.login or not token:
            print("请用绑定插座的米家 App 扫描终端二维码，并在手机上确认登录。", flush=True)
            token = login(args.did)
            save_token(token)
            print("已保存插座 token。", flush=True)
        if not re.fullmatch(r"[0-9a-fA-F]{32}", token):
            raise ValueError("本地 token 格式有误，请用 --login 重新扫码。")
        print("插座状态：开" if read_state(args.address, args.did, token) else "插座状态：关")
    except DeviceException:
        parser.exit(1, "未能通过局域网读取插座状态。\n")
    except LoginError:
        parser.exit(1, "小米扫码授权未完成或二维码已过期，请重新运行。\n")
    except APIError:
        parser.exit(1, "小米未能返回指定插座的信息。\n")
    except RequestException:
        parser.exit(1, "连接小米服务失败，请检查网络后重试。\n")
    except (OSError, ValueError) as exc:
        parser.exit(1, f"{exc}\n")
