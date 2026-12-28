#!/usr/bin/env python3
"""Install the plug's local token over USB on the paired climate board."""

import argparse
import os
from pathlib import Path
import re
import select
import termios
import time
import tty


SERIAL = "48:CA:43:A4:CA:88"
PORT = f"/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_{SERIAL}-if00"
TOKEN_FILE = Path(__file__).resolve().parents[1] / "work" / "plug.token"


def check_board(fd):
    dev = os.fstat(fd).st_rdev
    path = (Path("/sys/dev/char") / f"{os.major(dev)}:{os.minor(dev)}").resolve()
    for parent in path.parents:
        serial = parent / "serial"
        if serial.is_file() and (parent / "idVendor").is_file():
            if serial.read_text().strip().upper() == SERIAL:
                return
            break
    raise ValueError("USB serial number does not match the climate board")


def exchange(fd, command, expected, timeout=30):
    remaining = command
    while remaining:
        remaining = remaining[os.write(fd, remaining):]
    deadline = time.monotonic() + timeout
    pending = b""
    while time.monotonic() < deadline:
        if not select.select([fd], [], [], max(0, deadline - time.monotonic()))[0]:
            break
        data = os.read(fd, 4096)
        if not data:
            raise OSError("USB board disconnected")
        *lines, pending = (pending + data).split(b"\n")
        for line in lines:
            if line.rstrip(b"\r") == expected:
                return
            if line.rstrip(b"\r") == b"PLUG_TOKEN_ERROR":
                raise ValueError("Board could not save the plug token")
        pending = pending[-128:]
    raise TimeoutError("Board did not acknowledge the USB provisioning command")


def provision(port):
    token = TOKEN_FILE.read_bytes().strip()
    if not re.fullmatch(rb"[0-9a-fA-F]{32}", token):
        raise ValueError("Run inspect_plug.py to obtain the plug token first")
    fd = os.open(port, os.O_RDWR | os.O_NOCTTY)
    try:
        check_board(fd)
        tty.setraw(fd, termios.TCSANOW)
        settings = termios.tcgetattr(fd)
        settings[2] = (settings[2] | termios.CLOCAL | termios.CREAD) & ~termios.HUPCL
        settings[4] = settings[5] = termios.B115200
        termios.tcsetattr(fd, termios.TCSANOW, settings)
        termios.tcflush(fd, termios.TCIFLUSH)
        # USB CDC may drop the first line immediately after opening the port.
        for attempt in range(10):
            try:
                exchange(fd, b"@P\n", b"PLUG_TOKEN_READY", timeout=3)
                break
            except TimeoutError:
                if attempt == 9:
                    raise
        exchange(fd, b"@P " + token + b"\n", b"PLUG_TOKEN_SAVED")
    finally:
        os.close(fd)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default=PORT)
    args = parser.parse_args()
    try:
        provision(args.port)
    except (OSError, ValueError) as exc:
        parser.exit(1, f"{exc}\n")
    print("Plug token saved on the climate board.")
