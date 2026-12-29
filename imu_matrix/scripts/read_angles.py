#!/usr/bin/env python3
"""读取 Matrix USB 串口，每行输出 Roll,Pitch,Yaw，可选 Grip 指令，单位为度。"""

import argparse
from collections.abc import Generator
from contextlib import closing
import math
import time
from typing import NamedTuple

import serial

DEFAULT_PORT = "/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_D4:05:92:40:8E:64-if00"
GRIP_MAX_AGE_MS = 250
Angles = tuple[float, float, float]


class Grip(NamedTuple):
    degrees: int
    time_ms: int


def diagnostics_port(port: str, timeout: float = 0.2) -> serial.Serial:
    """Set the USB-JTAG idle state before opening to avoid pulsing reset."""
    connection = serial.Serial(port=None, baudrate=115200, timeout=timeout, exclusive=True)
    connection.dtr = True
    connection.rts = True
    connection.port = port
    return connection


def _samples(port: str) -> Generator[tuple[Angles, int, Grip | None], None, None]:
    """Pair each new attitude with the last valid grip command on the same USB stream."""
    with diagnostics_port(port) as connection:
        connection.reset_input_buffer()
        deadline = time.monotonic() + 15  # Allow for boot checks and calibration.
        previous_ms = None
        grip = None
        while time.monotonic() < deadline:
            line = connection.read_until(size=512)
            if not line.endswith(b"\n"):
                continue
            try:
                if line.startswith(b"GRIP,"):
                    _, command, timestamp = line.split(b",")
                    at_ms = int(timestamp)
                    if command in (b"0", b"60") and 0 <= at_ms < 2**32:
                        grip = Grip(int(command), at_ms)
                    continue
                if not line.startswith(b"RPY,"):
                    continue
                _, r, p, y, timestamp = line.split(b",")
                angles = float(r), float(p), float(y)
                at_ms = int(timestamp)
            except ValueError:
                continue
            if not all(map(math.isfinite, angles)) or not 0 <= at_ms < 2**32 or at_ms == previous_ms:
                continue
            previous_ms = at_ms
            deadline = time.monotonic() + 1
            yield angles, at_ms, grip
        raise TimeoutError("未收到新姿态，请确认串口、v5 或更新固件和板端校准状态。")


def read_angles(port: str = DEFAULT_PORT) -> Generator[Angles, None, None]:
    """Yield new (roll, pitch, yaw) triples in degrees. No commands are sent."""
    with closing(_samples(port)) as samples:
        for angles, _, _ in samples:
            yield angles


def read_with_grip(port: str = DEFAULT_PORT) -> Generator[tuple[float, float, float, int], None, None]:
    """Yield (roll, pitch, yaw, grip) in degrees. Stop if grip reports expire."""
    first_ms = None
    with closing(_samples(port)) as samples:
        for angles, at_ms, grip in samples:
            if first_ms is None:
                first_ms = at_ms
            # The board uses the same wrapping 32-bit millisecond clock for both messages.
            reference_ms = grip.time_ms if grip is not None else first_ms
            if (at_ms - reference_ms) % 2**32 > GRIP_MAX_AGE_MS:
                raise TimeoutError("未收到有效的 Grip 指令，请检查固件和串口。")
            if grip is not None:
                yield (*angles, grip.degrees)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default=DEFAULT_PORT, help="串口路径，如 /dev/ttyACM0 或 COM3")
    parser.add_argument("--grip", action="store_true", help="第四列输出 Grip 角度指令")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--once", action="store_true", help="只读一组")
    mode.add_argument("--rate", action="store_true", help="统计 10 秒内的新姿态频率")
    args = parser.parse_args()
    start = None
    try:
        samples = read_with_grip(args.port) if args.grip else read_angles(args.port)
        for i, sample in enumerate(samples):
            if args.rate:
                now = time.monotonic()
                if start is None:
                    start = now
                if now - start >= 10:
                    print(f"{i / (now - start):.2f} Hz")
                    break
            else:
                roll, pitch, yaw = sample[:3]
                suffix = f",{sample[3]}" if len(sample) == 4 else ""
                print(f"{roll:.3f},{pitch:.3f},{yaw:.3f}{suffix}", flush=True)
                if args.once:
                    break
    except KeyboardInterrupt:
        pass
    except OSError as exc:
        parser.exit(1, f"{exc}\n")


if __name__ == "__main__":
    main()
