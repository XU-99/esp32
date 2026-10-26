#!/usr/bin/env python3
"""Generate the portrait RGB565 LCD test card and its preview artifacts.

The original test-card design is drawn here with small, crisp vector-like
primitives: a deep-blue sky, a gold moon over layered teal mountains, compact
bitmap labels, an edge frame, and primary-color swatches. Keeping the drawing
in source makes every output deterministic and avoids external image packages.
"""

from __future__ import annotations

import struct
import zlib
from pathlib import Path


WIDTH = 172
HEIGHT = 320

# A compact 5x7 uppercase font. Each row is a five-bit mask, most-significant
# bit first; the limited character set is enough for every label on the card.
FONT = {
    " ": ("00000",) * 7,
    "A": ("01110", "10001", "10001", "11111", "10001", "10001", "10001"),
    "B": ("11110", "10001", "10001", "11110", "10001", "10001", "11110"),
    "C": ("01111", "10000", "10000", "10000", "10000", "10000", "01111"),
    "D": ("11110", "10001", "10001", "10001", "10001", "10001", "11110"),
    "E": ("11111", "10000", "10000", "11110", "10000", "10000", "11111"),
    "F": ("11111", "10000", "10000", "11110", "10000", "10000", "10000"),
    "G": ("01111", "10000", "10000", "10111", "10001", "10001", "01111"),
    "H": ("10001", "10001", "10001", "11111", "10001", "10001", "10001"),
    "I": ("11111", "00100", "00100", "00100", "00100", "00100", "11111"),
    "J": ("00111", "00010", "00010", "00010", "10010", "10010", "01100"),
    "K": ("10001", "10010", "10100", "11000", "10100", "10010", "10001"),
    "L": ("10000", "10000", "10000", "10000", "10000", "10000", "11111"),
    "M": ("10001", "11011", "10101", "10101", "10001", "10001", "10001"),
    "N": ("10001", "11001", "10101", "10011", "10001", "10001", "10001"),
    "O": ("01110", "10001", "10001", "10001", "10001", "10001", "01110"),
    "P": ("11110", "10001", "10001", "11110", "10000", "10000", "10000"),
    "Q": ("01110", "10001", "10001", "10001", "10101", "10010", "01101"),
    "R": ("11110", "10001", "10001", "11110", "10100", "10010", "10001"),
    "S": ("01111", "10000", "10000", "01110", "00001", "00001", "11110"),
    "T": ("11111", "00100", "00100", "00100", "00100", "00100", "00100"),
    "U": ("10001", "10001", "10001", "10001", "10001", "10001", "01110"),
    "V": ("10001", "10001", "10001", "10001", "10001", "01010", "00100"),
    "W": ("10001", "10001", "10001", "10101", "10101", "10101", "01010"),
    "X": ("10001", "10001", "01010", "00100", "01010", "10001", "10001"),
    "Y": ("10001", "10001", "01010", "00100", "00100", "00100", "00100"),
    "Z": ("11111", "00001", "00010", "00100", "01000", "10000", "11111"),
    "0": ("01110", "10001", "10011", "10101", "11001", "10001", "01110"),
    "1": ("00100", "01100", "00100", "00100", "00100", "00100", "01110"),
    "2": ("01110", "10001", "00001", "00010", "00100", "01000", "11111"),
    "3": ("11110", "00001", "00001", "01110", "00001", "00001", "11110"),
    "4": ("00010", "00110", "01010", "10010", "11111", "00010", "00010"),
    "5": ("11111", "10000", "10000", "11110", "00001", "00001", "11110"),
    "6": ("01110", "10000", "10000", "11110", "10001", "10001", "01110"),
    "7": ("11111", "00001", "00010", "00100", "01000", "01000", "01000"),
    "8": ("01110", "10001", "10001", "01110", "10001", "10001", "01110"),
    "9": ("01110", "10001", "10001", "01111", "00001", "00001", "01110"),
}


class Canvas:
    def __init__(self, width: int, height: int, color: tuple[int, int, int]):
        self.width = width
        self.height = height
        self.pixels = [color] * (width * height)

    def pixel(self, x: int, y: int, color: tuple[int, int, int]) -> None:
        if 0 <= x < self.width and 0 <= y < self.height:
            self.pixels[y * self.width + x] = color

    def rect(self, x: int, y: int, width: int, height: int,
             color: tuple[int, int, int], *, fill: bool = True) -> None:
        if fill:
            left, top = max(0, x), max(0, y)
            right, bottom = min(self.width, x + width), min(self.height, y + height)
            for py in range(top, bottom):
                start = py * self.width + left
                self.pixels[start:start + max(0, right - left)] = [color] * max(0, right - left)
        else:
            self.line(x, y, x + width - 1, y, color)
            self.line(x, y + height - 1, x + width - 1, y + height - 1, color)
            self.line(x, y, x, y + height - 1, color)
            self.line(x + width - 1, y, x + width - 1, y + height - 1, color)

    def line(self, x0: int, y0: int, x1: int, y1: int,
             color: tuple[int, int, int]) -> None:
        dx, dy = abs(x1 - x0), abs(y1 - y0)
        sx = 1 if x0 < x1 else -1
        sy = 1 if y0 < y1 else -1
        error = dx - dy
        while True:
            self.pixel(x0, y0, color)
            if x0 == x1 and y0 == y1:
                break
            twice = error * 2
            if twice > -dy:
                error -= dy
                x0 += sx
            if twice < dx:
                error += dx
                y0 += sy

    def circle(self, cx: int, cy: int, radius: int,
               color: tuple[int, int, int]) -> None:
        for y in range(-radius, radius + 1):
            half_width = int((radius * radius - y * y) ** 0.5)
            for x in range(-half_width, half_width + 1):
                self.pixel(cx + x, cy + y, color)

    def polygon(self, points: list[tuple[int, int]],
                color: tuple[int, int, int]) -> None:
        min_y = max(0, min(y for _, y in points))
        max_y = min(self.height - 1, max(y for _, y in points))
        for y in range(min_y, max_y + 1):
            intersections = []
            for index, (x1, y1) in enumerate(points):
                x2, y2 = points[(index + 1) % len(points)]
                if (y1 <= y < y2) or (y2 <= y < y1):
                    intersections.append(x1 + (y - y1) * (x2 - x1) / (y2 - y1))
            intersections.sort()
            for index in range(0, len(intersections), 2):
                if index + 1 < len(intersections):
                    left = int(intersections[index])
                    right = int(intersections[index + 1])
                    for x in range(left, right + 1):
                        self.pixel(x, y, color)

    def text(self, value: str, x: int, y: int,
             color: tuple[int, int, int], scale: int = 1) -> None:
        cursor = x
        for char in value:
            glyph = FONT[char]
            for gy, row in enumerate(glyph):
                for gx, lit in enumerate(row):
                    if lit == "1":
                        self.rect(cursor + gx * scale, y + gy * scale,
                                  scale, scale, color)
            cursor += 6 * scale


def make_card() -> Canvas:
    # Colors are chosen from a quiet blue/teal night palette. Primary swatches
    # at the bottom stay fully saturated so RGB/BGR channel order is obvious.
    bg = (7, 20, 36)
    edge = (68, 169, 173)
    dim_edge = (30, 75, 91)
    white = (222, 241, 239)
    muted = (113, 165, 174)
    teal = (62, 208, 191)
    gold = (255, 211, 119)

    canvas = Canvas(WIDTH, HEIGHT, bg)

    # The one-pixel inset frame exposes clipping and rotation on the physical
    # panel while the open center keeps the image calm and readable.
    canvas.rect(1, 1, WIDTH - 2, HEIGHT - 2, edge, fill=False)
    canvas.rect(3, 3, WIDTH - 6, HEIGHT - 6, dim_edge, fill=False)

    canvas.line(18, 12, 63, 12, dim_edge)
    canvas.line(108, 12, 153, 12, dim_edge)
    canvas.text("TOP", 77, 8, teal)
    canvas.text("HELLO ESP32", 21, 27, white, scale=2)
    canvas.text("SCREEN DEMO", 21, 46, teal, scale=2)
    canvas.line(14, 66, 157, 66, dim_edge)

    # Main scene: moonlight above two distinct mountain ridges. The straight
    # facets and a few stars make a clear, low-noise alignment test at 172x320.
    canvas.rect(11, 78, 150, 120, (10, 33, 50))
    canvas.rect(11, 78, 150, 120, dim_edge, fill=False)
    canvas.circle(127, 104, 13, gold)
    canvas.circle(133, 100, 11, (10, 33, 50))  # geometric crescent cutout
    for sx, sy in ((35, 101), (68, 91), (102, 114), (146, 126), (48, 132)):
        canvas.pixel(sx, sy, white)
        if (sx, sy) == (68, 91):
            canvas.pixel(sx - 1, sy, white)
            canvas.pixel(sx + 1, sy, white)
            canvas.pixel(sx, sy - 1, white)
            canvas.pixel(sx, sy + 1, white)

    canvas.polygon([(13, 181), (49, 132), (70, 158), (90, 124), (127, 181)],
                   (24, 83, 103))
    canvas.polygon([(49, 132), (59, 146), (68, 143), (70, 158)], (132, 194, 192))
    canvas.polygon([(53, 185), (101, 137), (159, 185)], (29, 121, 130))
    canvas.polygon([(101, 137), (110, 148), (120, 146), (128, 158)],
                   (159, 217, 199))
    canvas.line(13, 184, 159, 184, teal)
    canvas.line(20, 190, 62, 190, (27, 83, 96))
    canvas.line(111, 190, 153, 190, (27, 83, 96))

    canvas.text("RGB565 COLOR TEST", 32, 207, white)
    swatch_y = 223
    swatches = (
        (24, (255, 0, 0), "RED"),
        (69, (0, 255, 0), "GREEN"),
        (124, (0, 0, 255), "BLUE"),
    )
    widths = (35, 45, 35)
    for (x, color, label), width in zip(swatches, widths):
        canvas.rect(x, swatch_y, width, 17, color)
        canvas.rect(x, swatch_y, width, 17, white, fill=False)
        label_x = x + (width - (6 * len(label) - 1)) // 2
        canvas.text(label, label_x, 244, white)

    canvas.line(18, 263, 153, 263, dim_edge)
    canvas.text("PORTRAIT TEST", 47, 272, muted)
    canvas.text("172 X 320 PX", 50, 284, teal)
    canvas.line(18, 307, 60, 307, dim_edge)
    canvas.line(112, 307, 153, 307, dim_edge)
    canvas.text("BOTTOM", 68, 303, white)
    return canvas


def quantize_rgb565(pixels: list[tuple[int, int, int]]) -> tuple[bytes, list[tuple[int, int, int]]]:
    packed = bytearray()
    preview = []
    for red, green, blue in pixels:
        red5, green6, blue5 = red >> 3, green >> 2, blue >> 3
        word = (red5 << 11) | (green6 << 5) | blue5
        packed.extend((word >> 8, word & 0xFF))
        # Expand the stored 5/6/5-bit channels back to 8-bit values, so the PNG
        # shows the exact colors that the RGB565 LCD buffer will contain.
        preview.append((
            (red5 * 255 + 15) // 31,
            (green6 * 255 + 31) // 63,
            (blue5 * 255 + 15) // 31,
        ))
    return bytes(packed), preview


def png_chunk(kind: bytes, payload: bytes) -> bytes:
    checksum = zlib.crc32(kind + payload) & 0xFFFFFFFF
    return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", checksum)


def write_png(path: Path, pixels: list[tuple[int, int, int]]) -> None:
    scanlines = bytearray()
    for y in range(HEIGHT):
        scanlines.append(0)  # PNG filter: None
        for red, green, blue in pixels[y * WIDTH:(y + 1) * WIDTH]:
            scanlines.extend((red, green, blue))

    header = struct.pack(">IIBBBBB", WIDTH, HEIGHT, 8, 2, 0, 0, 0)
    content = b"\x89PNG\r\n\x1a\n"
    content += png_chunk(b"IHDR", header)
    content += png_chunk(b"IDAT", zlib.compress(bytes(scanlines), level=9))
    content += png_chunk(b"IEND", b"")
    path.write_bytes(content)


def write_header(path: Path, raw: bytes) -> None:
    lines = [
        "#pragma once",
        "",
        "#include <Arduino.h>",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "// Generated by scripts/generate_demo_image.py; RGB565, big-endian bytes.",
        "static const uint8_t kDemoImage[] PROGMEM = {",
    ]
    for start in range(0, len(raw), 16):
        chunk = raw[start:start + 16]
        lines.append("    " + ", ".join(f"0x{value:02X}" for value in chunk) + ",")
    lines.extend([
        "};",
        "",
        f"static constexpr uint16_t kDemoImageWidth = {WIDTH};",
        f"static constexpr uint16_t kDemoImageHeight = {HEIGHT};",
        "static constexpr size_t kDemoImageSize = sizeof(kDemoImage);",
        "",
    ])
    path.write_text("\n".join(lines), encoding="ascii")


def main() -> None:
    root = Path(__file__).resolve().parents[1]
    asset_path = root / "firmware" / "assets" / "demo.rgb565"
    preview_path = root / "docs" / "demo-preview.png"
    header_path = root / "firmware" / "src" / "generated" / "demo_image.h"

    for directory in (asset_path.parent, preview_path.parent, header_path.parent):
        directory.mkdir(parents=True, exist_ok=True)

    canvas = make_card()
    raw, quantized_preview = quantize_rgb565(canvas.pixels)
    expected_size = WIDTH * HEIGHT * 2
    if len(raw) != expected_size:
        raise RuntimeError(f"RGB565 output has {len(raw)} bytes; expected {expected_size}")

    asset_path.write_bytes(raw)
    write_png(preview_path, quantized_preview)
    write_header(header_path, raw)
    print(f"Wrote {asset_path} ({len(raw)} bytes)")
    print(f"Wrote {preview_path} ({preview_path.stat().st_size} bytes)")
    print(f"Wrote {header_path} ({header_path.stat().st_size} bytes of source)")


if __name__ == "__main__":
    main()
