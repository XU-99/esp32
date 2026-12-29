"""USB interface for the Matrix's standalone attitude and indicator mode."""

from collections.abc import Iterator
import math
import sys
import time
from typing import NamedTuple

import serial

from limits import Limits

POLL_SECONDS = 0.02


def wait_for(port: serial.Serial, prefix: bytes, timeout: float) -> bytes:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        line = port.read_until(size=512)
        if line.startswith(prefix) and line.endswith(b"\n"):
            return line.strip()
    raise TimeoutError(f"等待板端 {prefix.decode().strip()} 超时，请检查串口。")


def supports_attitude(port: serial.Serial) -> bool:
    """Detect the firmware before sending anything to the device."""
    status = wait_for(port, b"STATUS uptime_ms=", 15)
    if b"matrix_frames=" not in status or b"imu_errors=" not in status:
        raise RuntimeError("未识别到 Matrix 诊断固件。")
    return b"attitude_v=1" in status.split()


def apply_limits(port: serial.Serial, limits: Limits) -> None:
    port.write(limits.command())
    reply = wait_for(port, b"LIMITS ", 1)
    if reply != b"LIMITS OK " + limits.command()[3:].strip():
        raise RuntimeError(f"板端未确认限值，收到 {reply!r}")


class Reading(NamedTuple):
    time_ms: int
    calibrated_ms: int
    roll: float
    pitch: float
    yaw: float
    total: float
    limits: Limits
    edges: tuple[int, int, int]
    mode: str
    roll_state: str
    grip: int | None = None


def parse_reading(line: bytes) -> Reading | None:
    fields = dict(item.split("=", 1) for item in line.decode("ascii").split()[1:])
    if fields["state"] == "calibrating":
        return None
    if fields["state"] != "ready":
        raise RuntimeError("板端 IMU 采样失效，请检查传感器。")
    angles = [float(fields[name]) for name in ("roll", "pitch", "yaw", "roll_total")]
    edges = tuple(map(int, fields["edges"].split(",")))
    if not all(map(math.isfinite, angles)) or len(edges) != 3 or not set(edges) <= {-1, 0, 1}:
        raise ValueError("姿态或告警方向无效")
    limits = Limits(*map(int, fields["limits"].split(",")))
    roll_state = fields.get("roll_state", "legacy")
    if roll_state not in ("tracking", "held", "pending", "legacy"):
        raise ValueError("Roll 状态无效")
    grip = fields.get("grip")
    if grip not in (None, "0", "60"):
        raise ValueError("Grip 角度指令无效")
    return Reading(int(fields["at_ms"]), int(fields["calibrated_ms"]), *angles,
                   limits, edges, fields["mode"], roll_state, int(grip) if grip is not None else None)


def readings(port: serial.Serial) -> Iterator[Reading | None]:
    """Drain both periodic and requested reports, keeping the newest complete frame."""
    next_poll = 0
    deadline = time.monotonic() + 1
    pending = b""
    while time.monotonic() < deadline:
        now = time.monotonic()
        if now >= next_poll:
            port.write(b"?")
            next_poll = now + POLL_SECONDS
        chunk = port.read(min(max(port.in_waiting, 1), 8192))
        if not chunk:
            continue
        lines = (pending + chunk).split(b"\n")
        pending = lines.pop()[-512:]
        for line in reversed(lines):
            if not line.startswith(b"ATTITUDE "):
                continue
            try:
                sample = parse_reading(line)
            except (KeyError, TypeError, ValueError) as exc:
                raise RuntimeError("板端姿态报文不完整或无效。") from exc
            deadline = time.monotonic() + 1
            yield sample
            break
    raise TimeoutError("等待板端姿态超时，请检查串口。")


def monitor(port: serial.Serial, seconds: float | None, limits: Limits | None,
            recalibrate: bool) -> None:
    if limits:
        apply_limits(port, limits)
    if recalibrate:
        port.write(b"b")
        wait_for(port, b"ATTITUDE state=calibrating", 1)
    started = None
    last = None
    waiting = False
    for sample in readings(port):
        if started is not None and seconds is not None and time.monotonic() - started >= seconds:
            break
        if sample is None:
            if not waiting:
                print("\n请保持静止约 2 秒，等待板端校准。", file=sys.stderr)
                waiting = True
                last = None
        elif (sample.time_ms, sample.grip) != last:
            if started is None:
                started = time.monotonic()
            if last is None:
                age = (sample.time_ms - sample.calibrated_ms) % 2**32 / 1000
                when = time.strftime("%H:%M:%S", time.localtime(time.time() - age))
                r, p, y = sample.limits
                print(f"板端静止校准完成（约 {when}），Yaw 以此为零，Roll 翻面为零。"
                      f"限值 R ±{r}°  P ±{p}°  Y ±{y}°。Ctrl+C 退出。", file=sys.stderr)
                waiting = False
            last = sample.time_ms, sample.grip
            warnings = " ".join(f"{axis}{'+' if edge > 0 else '-'}"
                                for axis, edge in zip("RPY", sample.edges) if edge)
            label = warnings or "正常"
            if sample.mode != "guidance":
                label = f"模式 {sample.mode}"
            roll = f"{sample.total:+8.2f}°"
            yaw = f"{sample.yaw:+8.2f}°"
            if sample.roll_state == "pending":
                roll = yaw = "      -- "
                label += "  近竖直，Roll/Yaw 待定"
            elif sample.roll_state == "held":
                label += "  近竖直，Roll/Yaw 保持"
            elif sample.roll_state == "legacy":
                # Earlier firmware reports displacement since calibration in total.
                roll = f"{sample.roll:+8.2f}°"
                label += "  旧固件，单圈 Roll"
            grip = f"  Grip {sample.grip:2d}°" if sample.grip is not None else ""
            print(f"Roll {roll}  Pitch {sample.pitch:+8.2f}°  Yaw {yaw}{grip}  {label:26}",
                  end="\r" if sys.stdout.isatty() else "\n", flush=True)
