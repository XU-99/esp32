#!/usr/bin/env python3
"""List Linux USB descriptors and serial nodes without opening any device."""

import argparse
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import sys


def read_attribute(path):
    try:
        return path.read_text().strip()
    except OSError:
        return None


def inspect_usb():
    usb_root = Path("/sys/bus/usb/devices")
    if not usb_root.is_dir():
        raise RuntimeError("Linux USB sysfs is unavailable: /sys/bus/usb/devices")

    attributes = {
        "bus_number": "busnum",
        "device_number": "devnum",
        "vendor_id": "idVendor",
        "product_id": "idProduct",
        "manufacturer": "manufacturer",
        "product": "product",
        "serial": "serial",
        "speed_mbps": "speed",
    }
    devices = []
    for path in sorted(usb_root.iterdir()):
        if not (path / "idVendor").is_file():
            continue
        devices.append({
            "sysfs_name": path.name,
            **{name: read_attribute(path / attr) for name, attr in attributes.items()},
        })

    serial_ports = []
    tty_root = Path("/sys/class/tty")
    for path in sorted(tty_root.iterdir()):
        if not path.name.startswith(("ttyACM", "ttyUSB")):
            continue
        node = Path("/dev") / path.name
        usb_device = next(
            (parent.name for parent in path.resolve().parents
             if (parent / "idVendor").is_file()),
            None,
        )
        serial_ports.append({
            "device": str(node),
            "device_node_present": node.exists(),
            "read_write_access": os.access(node, os.R_OK | os.W_OK),
            "usb_device": usb_device,
            "by_id": sorted(
                str(link) for link in Path("/dev/serial/by-id").glob("*")
                if link.resolve() == node
            ),
        })

    return {
        "captured_at_utc": datetime.now(timezone.utc).isoformat(timespec="seconds"),
        "usb_devices": devices,
        "serial_ports": serial_ports,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", action="store_true", help="print a JSON inventory")
    args = parser.parse_args()
    try:
        inventory = inspect_usb()
    except (OSError, RuntimeError) as exc:
        parser.exit(1, f"{exc}\n")
    if args.json:
        json.dump(inventory, sys.stdout, ensure_ascii=False, indent=2)
        print()
        return

    for device in inventory["usb_devices"]:
        print(f'{device["sysfs_name"]:8} '
              f'{device["vendor_id"]}:{device["product_id"]}  '
              f'{device["manufacturer"] or ""} '
              f'{device["product"] or ""}  '
              f'serial={device["serial"] or "-"}')
    print("\nSerial ports:")
    for port in inventory["serial_ports"]:
        print(f'{port["device"]}: present={port["device_node_present"]}, '
              f'read_write_access={port["read_write_access"]}')
        for link in port["by_id"]:
            print(f"  {link}")
    if not inventory["serial_ports"]:
        print("  (none)")


if __name__ == "__main__":
    main()
