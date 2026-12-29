#!/usr/bin/env python3
"""Capture Matrix diagnostics with DTR/RTS held in the USB-JTAG idle state."""

import argparse
from datetime import datetime, timezone
from pathlib import Path
import time

from read_angles import DEFAULT_PORT, diagnostics_port


def main():
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default=DEFAULT_PORT)
    parser.add_argument("--seconds", type=float, default=30)
    parser.add_argument("--output", type=Path, default=root / "docs/diagnostics-serial.txt")
    parser.add_argument("--command", choices=list("g?btcsa0orzxyuvi+h-"), help="send one diagnostics command after connecting")
    args = parser.parse_args()
    if args.seconds <= 0:
        parser.error("--seconds must be positive")

    connection = diagnostics_port(args.port)
    captured_at = datetime.now(timezone.utc).isoformat(timespec="seconds")
    chunks = []
    try:
        connection.open()
        command_sent = not args.command
        deadline = time.monotonic() + (args.seconds if command_sent else 15)
        while time.monotonic() < deadline:
            chunk = connection.read(min(max(connection.in_waiting, 1), 8192))
            if chunk:
                chunks.append(chunk)
                if not command_sent:
                    received = b"".join(chunks)
                    if b"IMU_MATRIX_READY" in received or b"STATUS " in received:
                        connection.write(args.command.encode("ascii"))
                        connection.flush()
                        command_sent = True
                        deadline = time.monotonic() + args.seconds
    finally:
        connection.close()

    text = b"".join(chunks).decode("utf-8", errors="replace").replace("\r\n", "\n").replace("\r", "\n")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(f"Captured {captured_at}\nPort: {args.port}\nDTR/RTS idle asserted; command={args.command!r}; command_sent={command_sent}\n\n{text}")
    lines = text.splitlines()
    for line in lines:
        if any(tag in line for tag in ["HARDWARE ", "PSRAM_TEST ", "MATRIX_INIT ", "IMU_INIT ", "WIFI_SCAN ", "BLE_SCAN ", "IMU_MATRIX_READY", "ERROR", "FAIL", "panic"]):
            print(line)
    for line in [line for line in lines if line.startswith(("STATUS ", "IMU_SAMPLE ", "ATTITUDE "))][-6:]:
        print(line)
    print(f"Saved {len(b''.join(chunks))} bytes to {args.output}")
    if not command_sent:
        parser.exit(1, "No running diagnostics status within 15 seconds; command was not sent.\n")


if __name__ == "__main__":
    main()
