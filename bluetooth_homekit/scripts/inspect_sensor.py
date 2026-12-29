#!/usr/bin/env python3
"""Read the selected sensor's advertisements and standard GATT information."""

import argparse
import json
import time

import dbus


def inspect(address, duration):
    bus = dbus.SystemBus()
    manager = dbus.Interface(bus.get_object("org.bluez", "/"),
                             "org.freedesktop.DBus.ObjectManager")
    adapter = dbus.Interface(bus.get_object("org.bluez", "/org/bluez/hci0"),
                             "org.bluez.Adapter1")
    device = None
    was_connected = False
    started = False
    try:
        adapter.SetDiscoveryFilter(dbus.Dictionary({"Transport": "le"}, signature="sv"))
        adapter.StartDiscovery()
        started = True
        deadline = time.monotonic() + duration
        path = None
        previous = None
        while time.monotonic() < deadline:
            for candidate, interfaces in manager.GetManagedObjects().items():
                props = interfaces.get("org.bluez.Device1", {})
                if str(props.get("Address", "")).upper() != address.upper():
                    continue
                path = str(candidate)
                was_connected = bool(props.get("Connected", False))
                data = {str(k): bytes(v).hex() for k, v in props.get("ServiceData", {}).items()}
                record = {"address": address, "name": str(props.get("Name", "")),
                          "rssi": int(props.get("RSSI", -127)), "service_data": data}
                if record != previous:
                    print(json.dumps(record), flush=True)
                    previous = record
            time.sleep(0.3)
        if path is None:
            raise RuntimeError("Target sensor was not found")
        obj = bus.get_object("org.bluez", path)
        device = dbus.Interface(obj, "org.bluez.Device1")
        props = dbus.Interface(obj, "org.freedesktop.DBus.Properties")
        if not was_connected:
            device.Connect(timeout=20)
        deadline = time.monotonic() + 10
        while not props.Get("org.bluez.Device1", "ServicesResolved"):
            if time.monotonic() >= deadline:
                raise RuntimeError("GATT discovery timed out")
            time.sleep(0.2)
        fields = {"2a24": "model", "2a26": "firmware", "2a27": "hardware",
                  "2a28": "software", "2a19": "battery", "2a6e": "temperature",
                  "2a6f": "humidity"}
        for candidate, interfaces in manager.GetManagedObjects().items():
            characteristic = interfaces.get("org.bluez.GattCharacteristic1", {})
            key = str(characteristic.get("UUID", ""))[4:8]
            if not str(candidate).startswith(path + "/") or key not in fields:
                continue
            remote = dbus.Interface(bus.get_object("org.bluez", candidate),
                                    "org.bluez.GattCharacteristic1")
            raw = bytes(remote.ReadValue(dbus.Dictionary({}, signature="sv"), timeout=5))
            if key == "2a19":
                value = int.from_bytes(raw, "little")
            elif key in ("2a6e", "2a6f"):
                value = int.from_bytes(raw, "little", signed=key == "2a6e") / 100
            else:
                value = raw.decode("utf-8", "replace").rstrip("\0")
            print(json.dumps({"field": fields[key], "value": value}), flush=True)
    finally:
        if device is not None and not was_connected:
            try:
                device.Disconnect(timeout=5)
            except dbus.DBusException:
                pass
        if started:
            adapter.StopDiscovery()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--address", default="A4:C1:38:33:28:EF")
    parser.add_argument("--seconds", type=int, default=20)
    args = parser.parse_args()
    inspect(args.address, args.seconds)
