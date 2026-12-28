#!/usr/bin/env python3
"""Prepare the three climate devices for this board's next firmware update."""

import argparse
import hashlib
import hmac
import ipaddress
import json
import os
import re
import struct
from pathlib import Path
from tempfile import TemporaryDirectory

from cryptography.hazmat.primitives.ciphers.aead import AESGCM

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / "work"
SAVED = WORK / "climate-devices.json"
HEADER = ROOT / "firmware/src/generated/climate_bundle.h"
DEVICES = (("空调插座", "lumi.acpartner.mcn02"), ("空调插座2", "lumi.acpartner.mcn02"),
           ("米家石墨烯踢脚线电暖器 2", "xiaomi.heater.ma7"))
CONTEXT = b"room-climate/devices/v1" + bytes.fromhex("48ca43a4ca88")


def atomic_write(path, content):
    path.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=path.parent) as directory:
        tmp = Path(directory) / "new"
        tmp.write_bytes(content)
        tmp.replace(path)


def get_devices(qr_file):
    from mijiaAPI import mijiaAPI
    import qrcode

    with TemporaryDirectory() as session:
        api = mijiaAPI(session)
        if qr_file is None:
            api.login()
        else:
            qr = api._get_qr_login_data()
            qrcode.make(qr["loginUrl"]).save(qr_file)
            print("米家二维码已就绪", flush=True)
            try:
                api._complete_qr_login(qr)
            finally:
                qr_file.unlink(missing_ok=True)
        devices = api.get_devices_list()
        homes = {d.get("home_id") for d in devices if str(d.get("did")) == "2277492036"
                 and d.get("model") == "xiaomi.plug.04"}
        if len(homes) != 1:
            raise ValueError("找不到客厅灯所在的米家家庭")
        selected = []
        for name, model in DEVICES:
            matches = [d for d in devices if d.get("home_id") in homes and
                       (d.get("name"), d.get("model")) == (name, model)]
            if len(matches) != 1:
                raise ValueError(f"请核对该家庭中的设备名称和型号：{name}")
            selected.append(str(matches[0]["did"]))
        rows = api._request("/v2/home/device_list_page", {"dids": selected, "limit": 3},
                            refresh_token=False)["list"]
        return [{k: row[k] for k in ("did", "model", "name", "localip", "token")}
                for row in rows if str(row["did"]) in selected]


def pack(records):
    data = bytearray()
    seen = set()
    for name, model in DEVICES:
        matches = [r for r in records if (r["name"], r["model"]) == (name, model)]
        if len(matches) != 1:
            raise ValueError(f"缺少唯一设备记录：{name}")
        r = matches[0]
        did = int(r["did"])
        token = r.get("token") or ""
        if did in seen or not 0 < did < 2**32 or not re.fullmatch("[0-9a-fA-F]{32}", token):
            raise ValueError(f"设备配置无效：{name}")
        seen.add(did)
        address = ipaddress.IPv4Address(r["localip"])
        if not address.is_private or address.is_loopback or address.is_unspecified:
            raise ValueError(f"局域网地址无效：{name}")
        data.extend(struct.pack("!I4s16s", did, address.packed, bytes.fromhex(token)))
    return bytes(data)


def prepare(refresh=False, qr_file=None):
    os.umask(0o077)
    records = get_devices(qr_file) if refresh or not SAVED.exists() else json.loads(SAVED.read_bytes())
    plain = pack(records)
    lamp_key = bytes.fromhex((WORK / "plug.token").read_text().strip())
    if len(lamp_key) != 16:
        raise ValueError("客厅灯本地密钥无效")
    key = hmac.digest(lamp_key, CONTEXT, hashlib.sha256)
    iv = os.urandom(12)
    sealed = iv + AESGCM(key).encrypt(iv, plain, CONTEXT)
    if AESGCM(key).decrypt(iv, sealed[12:], CONTEXT) != plain:
        raise ValueError("配置校验失败")
    rows = [", ".join(f"0x{x:02x}" for x in sealed[i:i + 12]) for i in range(0, len(sealed), 12)]
    header = ("#pragma once\n#define CLIMATE_BUNDLE_AVAILABLE\n"
              "constexpr uint8_t kClimateBundle[] = {\n  " + ",\n  ".join(rows) + "\n};\n")
    atomic_write(SAVED, json.dumps(records, ensure_ascii=False).encode())
    atomic_write(HEADER, header.encode())
    print("三台设备的加密配置已就绪")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--refresh", action="store_true", help="重新扫码读取这三台设备")
    parser.add_argument("--qr-file", type=Path, help="将一次性二维码显示为本机 PNG")
    args = parser.parse_args()
    try:
        prepare(args.refresh, args.qr_file)
    except (KeyError, OSError, ValueError) as exc:
        parser.exit(1, f"准备配置失败：{exc}\n")
