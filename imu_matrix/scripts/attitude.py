#!/usr/bin/env python3
"""通过 USB 查询 Matrix 诊断固件，实时显示倾角和相对航向。"""

import argparse
from collections import deque
from collections.abc import Iterable, Iterator
import math
from pathlib import Path
from statistics import fmean
import sys
import time
from typing import NamedTuple

import serial

from limits import DEFAULT_CONFIG, load_limits
import onboard
from read_angles import DEFAULT_PORT, diagnostics_port

POLL_INTERVAL = 0.02
CALIBRATION_MS = 2000
MAX_GAP_MS = 250
GRAVITY_GAIN = 2.0  # 1/s
GRAVITY_TOLERANCE_G = 0.15
ROLL_OFFSET_DEG = 180.0
ROLL_RATIO = -1.0
Vector = tuple[float, float, float]
Quaternion = tuple[float, float, float, float]


class Sample(NamedTuple):
    time_ms: int
    counter: int
    accel_g: Vector
    gyro_dps: Vector


def parse_sample(status: bytes, line: bytes) -> Sample | None:
    """Pair one STATUS with its IMU_SAMPLE and recover the board capture time."""
    if not status.startswith(b"STATUS ") or not line.startswith(b"IMU_SAMPLE "):
        return None
    try:
        info = dict(item.split(b"=", 1) for item in status.split()[1:])
        data = dict(item.split(b"=", 1) for item in line.split()[1:])
        if data[b"who"] != b"0x05" or data[b"address"] not in (b"0x6A", b"0x6B"):
            return None
        age = int(data[b"age_ms"])
        counter = int(data[b"counter"])
        accel = tuple(map(float, data[b"accel_g"].split(b",")))
        gyro = tuple(map(float, data[b"gyro_dps"].split(b",")))
        if not 0 <= age <= 100 or not 0 <= counter < 2**24:
            return None
        if len(accel) != 3 or len(gyro) != 3:
            return None
        if not all(abs(a) <= 4 for a in accel) or not all(abs(g) <= 512 for g in gyro):
            return None
        return Sample((int(info[b"uptime_ms"]) - age) % 2**32, counter, accel, gyro)
    except (KeyError, ValueError):
        return None


def read_samples(port: serial.Serial) -> Iterator[Sample]:
    """Wait for a valid diagnostics pair before sending read-only status queries."""
    deadline = time.monotonic() + 15  # Allow for the board's startup checks.
    next_poll = math.inf
    last_counter = None
    previous = pending = b""
    while time.monotonic() < deadline:
        now = time.monotonic()
        if now >= next_poll:
            port.write(b"i")
            next_poll = now + POLL_INTERVAL
        chunk = port.read(min(max(port.in_waiting, 1), 4096))
        lines = (pending + chunk).split(b"\n")
        pending = lines.pop()[-512:]
        for line in lines:
            sample = parse_sample(previous, line)
            previous = line
            if sample is None or sample.counter == last_counter:
                continue
            if last_counter is None:
                next_poll = 0
            last_counter = sample.counter
            deadline = time.monotonic() + 1
            yield sample
    raise TimeoutError("未收到新的 IMU 样本，请检查串口和 Matrix 诊断固件。")


def calibrate(window: deque[Sample]) -> tuple[Quaternion, Vector] | None:
    """Estimate tilt and gyro bias from a stationary window. Yaw starts at zero."""
    accel = tuple(map(fmean, zip(*(s.accel_g for s in window))))
    rates = [s.gyro_dps for s in window]
    bias = tuple(map(fmean, zip(*rates)))
    # Allow for this sensor's nonzero resting rate and small desk vibrations.
    if abs(math.hypot(*accel) - 1) > GRAVITY_TOLERANCE_G or math.hypot(*bias) > 6:
        return None
    if any(math.dist(s.accel_g, accel) > 0.1 or math.dist(s.gyro_dps, bias) > 25
           for s in window):
        return None
    # A brief yaw turn may leave gravity unchanged but skew the mean rate.
    n = len(rates)
    for i in range(4):
        section = rates[i * n // 4:(i + 1) * n // 4]
        if math.dist(tuple(map(fmean, zip(*section))), bias) > 1.5:
            return None

    ax, ay, az = accel
    roll = math.atan2(ay, az)
    pitch = math.atan2(-ax, math.hypot(ay, az))
    cr, sr = math.cos(roll / 2), math.sin(roll / 2)
    cp, sp = math.cos(pitch / 2), math.sin(pitch / 2)
    return (cr * cp, sr * cp, cr * sp, -sr * sp), bias


def rotate(q: Quaternion, rate: Vector, dt: float) -> Quaternion:
    """Apply a body-frame rotation at a constant rate in radians per second."""
    w, x, y, z = q
    speed = math.hypot(*rate)
    if not speed:
        return q
    half_angle = speed * dt / 2
    c = math.cos(half_angle)
    scale = math.sin(half_angle) / speed
    dx, dy, dz = (scale * v for v in rate)
    updated = (
        w * c - x * dx - y * dy - z * dz,
        x * c + w * dx + y * dz - z * dy,
        y * c + w * dy + z * dx - x * dz,
        z * c + w * dz + x * dy - y * dx,
    )
    length = math.hypot(*updated)
    return tuple(v / length for v in updated)


def integrate(q: Quaternion, sample: Sample, bias: Vector, dt: float) -> Quaternion:
    """Predict at the sample time before comparing the two gravity directions."""
    gyro = tuple(math.radians(g - b) for g, b in zip(sample.gyro_dps, bias))
    q = rotate(q, gyro, dt)
    norm = math.hypot(*sample.accel_g)
    if abs(norm - 1) > GRAVITY_TOLERANCE_G:
        return q
    ax, ay, az = (a / norm for a in sample.accel_g)
    w, x, y, z = q
    # Measured up × predicted up, both expressed in sensor axes.
    ux = 2 * (x * z - w * y)
    uy = 2 * (y * z + w * x)
    uz = 1 - 2 * (x * x + y * y)
    error = (ay * uz - az * uy, az * ux - ax * uz, ax * uy - ay * ux)
    return rotate(q, tuple(GRAVITY_GAIN * e for e in error), dt)


def angles(samples: Iterable[Sample]) -> Iterator[Vector]:
    """Yield right-handed ZYX roll, pitch and relative yaw in degrees."""
    window = deque()
    q = None
    calibration_deadline = None
    previous = None
    for sample in samples:
        dt_ms = 0 if previous is None else (sample.time_ms - previous.time_ms) % 2**32
        previous = sample
        if dt_ms > MAX_GAP_MS:
            if q is not None:
                raise RuntimeError("采样中断或板子重启，航向基准已丢失，请重新运行。")
            window.clear()
        if q is None:
            if calibration_deadline is None:
                calibration_deadline = time.monotonic() + 15
            if time.monotonic() > calibration_deadline:
                raise RuntimeError("静止校准未通过，请将板子放稳后重新运行。")
            window.append(sample)
            if (sample.time_ms - window[0].time_ms) % 2**32 < CALIBRATION_MS:
                continue
            while (sample.time_ms - window[1].time_ms) % 2**32 >= CALIBRATION_MS:
                window.popleft()
            result = calibrate(window)
            if result is None:
                continue
            q, bias = result
            window.clear()
        else:
            q = integrate(q, sample, bias, dt_ms / 1000)

        w, x, y, z = q
        roll = math.atan2(2 * (w * x + y * z), 1 - 2 * (x * x + y * y))
        pitch = math.asin(max(-1, min(1, 2 * (w * y - z * x))))
        yaw = math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z))
        yield math.degrees(roll), math.degrees(pitch), math.degrees(yaw)


def display_roll(roll_deg: float, previous: float | None = None) -> float:
    """Apply the fixed zero and direction, selecting the turn nearest the last reading."""
    adjusted = (roll_deg + ROLL_OFFSET_DEG) * ROLL_RATIO
    wrapped = (adjusted + 180) % 360 - 180
    if previous is None:
        return wrapped
    return wrapped + 360 * round((previous - wrapped) / 360)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default=DEFAULT_PORT, help="串口路径，默认按本板 USB 序列号选择")
    parser.add_argument("--seconds", type=float, help="校准后显示的秒数，默认持续到 Ctrl+C")
    parser.add_argument("--config", nargs="?", const=DEFAULT_CONFIG, type=Path,
                        help="将 config/limits.json 或指定文件的限值应用到板端 RAM")
    parser.add_argument("--recalibrate", action="store_true", help="静止校准陀螺仪并重设 Yaw 零位")
    args = parser.parse_args()
    if args.seconds is not None and not 0 < args.seconds < math.inf:
        parser.error("--seconds 需要是正数")

    interactive = sys.stdout.isatty()
    try:
        limits = load_limits(args.config) if args.config else None
        with diagnostics_port(args.port, timeout=0.005) as port:
            port.write_timeout = 0.2
            if onboard.supports_attitude(port):
                onboard.monitor(port, args.seconds, limits, args.recalibrate)
                return
            if limits or args.recalibrate:
                raise RuntimeError("当前固件不支持板端配置，请使用版本 4 或更新的固件。")
            # Original diagnostics firmware only supplies raw IMU samples.
            print(f"请保持静止约 {CALIBRATION_MS / 1000:g} 秒，等待校准完成。Ctrl+C 退出。",
                  file=sys.stderr)
            started = None
            next_display = 0
            continuous_roll = None
            for roll, pitch, yaw in angles(read_samples(port)):
                continuous_roll = display_roll(roll, continuous_roll)
                now = time.monotonic()
                if started is None:
                    started = now
                    print(f"{time.strftime('%H:%M:%S')} 静止校准完成，当前朝向为 Yaw 0°。"
                          f"Roll 偏移 {ROLL_OFFSET_DEG:+g}°，倍率 {ROLL_RATIO:g}。"
                          "可以转动板子了。", file=sys.stderr)
                if args.seconds and now - started >= args.seconds:
                    break
                if now >= next_display:
                    print(f"Roll {continuous_roll:+8.2f}°   Pitch {pitch:+7.2f}°   "
                          f"Yaw {yaw:+7.2f}°",
                          end="\r" if interactive else "\n", flush=True)
                    next_display = now + 0.1
    except KeyboardInterrupt:
        pass
    except (OSError, RuntimeError, ValueError) as exc:
        parser.exit(1, f"\n{exc}\n")
    finally:
        if interactive:
            print()


if __name__ == "__main__":
    main()
