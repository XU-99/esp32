"""Read one set of whole-degree limits for firmware builds and USB overrides."""

import json
from pathlib import Path
from typing import NamedTuple

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_CONFIG = ROOT / "config/limits.json"


class Limits(NamedTuple):
    roll_total_deg: int
    pitch_deg: int
    yaw_deg: int

    def command(self) -> bytes:
        return f"!L {self.roll_total_deg} {self.pitch_deg} {self.yaw_deg}\n".encode("ascii")


def load_limits(path: Path = DEFAULT_CONFIG) -> Limits:
    """Reject partial or invalid overrides before opening the serial port."""
    data = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(data, dict) or set(data) != set(Limits._fields):
        raise ValueError(f"{path} 必须恰好包含 {', '.join(Limits._fields)}")
    limits = Limits(**data)
    for name, value in zip(Limits._fields, limits):
        if type(value) is not int or not 1 <= value <= 65535:
            raise ValueError(f"{path} 中 {name} 必须为 1 到 65535 的整数")
    return limits


if __name__ == "__main__":
    roll, pitch, yaw = load_limits()
    header = ROOT / "firmware/src/generated/limits.h"
    header.parent.mkdir(exist_ok=True)
    header.write_text(
        "#pragma once\n"
        '#include "../matrix/indicators.h"\n\n'
        f"inline constexpr imu_matrix::matrix::Limits kDefaultLimits{{{roll}, {pitch}, {yaw}}};\n"
        "static_assert(kDefaultLimits.valid());\n",
        encoding="utf-8",
    )
