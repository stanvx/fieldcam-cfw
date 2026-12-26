#!/usr/bin/env python3
"""Generate 28 high-contrast, shared-palette pixel-art sprites for FieldCam CFW.

Covers all 5 emerging-reader quest categories:
  1. COLOR  : RED, BLUE, GREEN, YELLOW, ORANGE, PURPLE
  2. SHAPE  : CIRCLE, STRIPE, TRIANGLE, SPIRAL
  3. NATURE : LEAF, BUG, FLOWER, BARK, CLOUD, STICK, ROCK, SHADOW
  4. HOUSE  : TOY, WHEEL, BOOK, SHOE, SHINY, SOFT
  5. ACTION : CLOSE, SILLY, UP, TWINS

Produces both 24x24 (HUD mini-icon) and 64x64 (Peek Card) 8-bit palette-indexed
pixel arrays using one shared 256-color palette (index 0 = transparent).
Zero external dependencies.
"""

from __future__ import annotations

import argparse
import json
import math
from pathlib import Path

# Shared 256-color palette (index 0 = transparent chroma key)
PALETTE: list[tuple[int, int, int]] = [
    (0, 0, 0),        # 0: transparent
    (22, 26, 34),     # 1: ink dark (outlines / HUD bg)
    (248, 250, 252),  # 2: crisp white
    (231, 76, 60),    # 3: red
    (52, 152, 219),   # 4: blue
    (46, 204, 113),   # 5: green
    (241, 196, 15),   # 6: yellow / gold star
    (230, 126, 34),   # 7: orange
    (155, 89, 182),   # 8: purple
    (139, 90, 43),    # 9: bark brown
    (93, 64, 55),     # 10: dark brown
    (39, 174, 96),    # 11: leaf dark green
    (125, 206, 160),  # 12: leaf highlight
    (149, 165, 166),  # 13: rock / slate light
    (93, 109, 126),   # 14: slate dark / silhouette
    (245, 176, 65),   # 15: warm amber
    (255, 118, 168),  # 16: flower pink
    (133, 193, 233),  # 17: sky light blue
    (52, 73, 94),     # 18: shadow navy
    (213, 219, 219),  # 19: silver / shiny
]
# Pad palette to 256 entries
while len(PALETTE) < 256:
    PALETTE.append((0, 0, 0))

SPRITE_SPECS = [
    # (id, name, category, primary_color_idx, fallback_included)
    (1, "RED", "COLOR", 3, True),
    (2, "BLUE", "COLOR", 4, True),
    (3, "GREEN", "COLOR", 5, True),
    (4, "YELLOW", "COLOR", 6, True),
    (5, "ORANGE", "COLOR", 7, True),
    (6, "PURPLE", "COLOR", 8, True),
    (7, "CIRCLE", "SHAPE", 6, True),
    (8, "STRIPE", "SHAPE", 4, True),
    (9, "TRIANGLE", "SHAPE", 7, True),
    (10, "SPIRAL", "SHAPE", 8, True),
    (11, "LEAF", "NATURE", 5, False),
    (12, "BUG", "NATURE", 3, False),
    (13, "FLOWER", "NATURE", 16, False),
    (14, "BARK", "NATURE", 9, False),
    (15, "CLOUD", "NATURE", 17, False),
    (16, "STICK", "NATURE", 9, False),
    (17, "ROCK", "NATURE", 13, False),
    (18, "SHADOW", "NATURE", 18, False),
    (19, "TOY", "HOUSE", 3, False),
    (20, "WHEEL", "HOUSE", 14, False),
    (21, "BOOK", "HOUSE", 4, False),
    (22, "SHOE", "HOUSE", 7, False),
    (23, "SHINY", "HOUSE", 6, False),
    (24, "SOFT", "HOUSE", 16, False),
    (25, "CLOSE", "ACTION", 17, False),
    (26, "SILLY", "ACTION", 6, False),
    (27, "UP", "ACTION", 5, False),
    (28, "TWINS", "ACTION", 4, False),
]


def new_canvas(size: int) -> list[int]:
    return [0] * (size * size)


def set_px(buf: list[int], size: int, x: int, y: int, c: int) -> None:
    if 0 <= x < size and 0 <= y < size:
        buf[y * size + x] = c


def fill_rect(buf: list[int], size: int, x0: int, y0: int, x1: int, y1: int, c: int) -> None:
    for y in range(max(0, y0), min(size, y1)):
        for x in range(max(0, x0), min(size, x1)):
            buf[y * size + x] = c


def fill_circle(buf: list[int], size: int, cx: float, cy: float, r: float, c: int) -> None:
    r2 = r * r
    for y in range(size):
        for x in range(size):
            if (x - cx) ** 2 + (y - cy) ** 2 <= r2:
                buf[y * size + x] = c


def stroke_circle(
    buf: list[int], size: int, cx: float, cy: float, r_out: float, r_in: float, c: int
) -> None:
    o2, i2 = r_out * r_out, r_in * r_in
    for y in range(size):
        for x in range(size):
            d2 = (x - cx) ** 2 + (y - cy) ** 2
            if i2 <= d2 <= o2:
                buf[y * size + x] = c


def draw_icon(name: str, category: str, color_idx: int, size: int) -> list[int]:
    buf = new_canvas(size)
    s = size
    cx = (s - 1) / 2.0
    cy = (s - 1) / 2.0
    pad = max(2, s // 10)

    if category == "COLOR":
        # Rounded badge swatch with crisp white border & inner glossy highlight
        fill_rect(buf, s, pad, pad, s - pad, s - pad, 1)
        fill_rect(buf, s, pad + 1, pad + 1, s - pad - 1, s - pad - 1, 2)
        fill_rect(buf, s, pad + 3, pad + 3, s - pad - 3, s - pad - 3, color_idx)
        # Small specular highlight in top-left
        fill_rect(buf, s, pad + 5, pad + 5, pad + s // 4, pad + max(7, s // 6), 2)
        return buf

    if name == "CIRCLE":
        stroke_circle(buf, s, cx, cy, s * 0.42, s * 0.24, 1)
        stroke_circle(buf, s, cx, cy, s * 0.39, s * 0.27, color_idx)
    elif name == "STRIPE":
        fill_rect(buf, s, pad, pad, s - pad, s - pad, 1)
        stripe_h = max(3, (s - 2 * pad - 2) // 5)
        for i in range(5):
            y0 = pad + 1 + i * stripe_h
            c = color_idx if i % 2 == 0 else 2
            fill_rect(buf, s, pad + 1, y0, s - pad - 1, min(s - pad - 1, y0 + stripe_h), c)
    elif name == "TRIANGLE":
        for y in range(pad, s - pad):
            frac = (y - pad) / max(1, (s - 2 * pad - 1))
            half = int(frac * (s * 0.42))
            for x in range(int(cx - half), int(cx + half + 1)):
                is_edge = (
                    y <= pad + 2
                    or y >= s - pad - 3
                    or abs(x - (cx - half)) < 2
                    or abs(x - (cx + half)) < 2
                )
                set_px(buf, s, x, y, 1 if is_edge else color_idx)
    elif name == "SPIRAL":
        for deg in range(0, 720, 2):
            ang = math.radians(deg)
            r = (deg / 720.0) * (s * 0.40)
            x = int(cx + math.cos(ang) * r)
            y = int(cy + math.sin(ang) * r)
            fill_circle(buf, s, x, y, max(1.2, s / 22.0), color_idx)
    elif name == "LEAF":
        # Tilted leaf with stem and center vein
        for y in range(s):
            for x in range(s):
                nx = (x - cx) / (s * 0.36)
                ny = (y - cy) / (s * 0.36)
                u = (nx + ny) * 0.707
                v = (ny - nx) * 0.707
                if (u * u) / 1.1 + (v * v) / 0.36 <= 1.0:
                    c = 12 if v < -0.1 else (11 if v > 0.25 else 5)
                    set_px(buf, s, x, y, c)
        for t in range(int(s * 0.2), int(s * 0.85)):
            set_px(buf, s, t, s - 1 - t, 10)
            set_px(buf, s, min(s - 1, t + 1), s - 1 - t, 10)
    elif name == "BUG":
        # Ladybug: red dome, black head & spots
        fill_circle(buf, s, cx, cy + s * 0.06, s * 0.32, 3)
        fill_circle(buf, s, cx, cy - s * 0.24, s * 0.16, 1)
        fill_rect(buf, s, int(cx) - 1, int(cy - s * 0.12), int(cx) + 1, int(cy + s * 0.38), 1)
        for dx, dy in [(-0.14, 0.0), (0.14, 0.0), (-0.11, 0.18), (0.11, 0.18)]:
            fill_circle(buf, s, cx + dx * s, cy + dy * s, max(1.5, s * 0.055), 1)
    elif name == "FLOWER":
        for k in range(6):
            ang = k * math.pi / 3.0
            fill_circle(
                buf, s, cx + math.cos(ang) * s * 0.22, cy + math.sin(ang) * s * 0.22, s * 0.14, 16
            )
        fill_circle(buf, s, cx, cy, s * 0.14, 6)
    elif name == "BARK":
        fill_rect(buf, s, pad + 2, pad, s - pad - 2, s - pad, 9)
        for x in range(pad + 5, s - pad - 4, max(4, s // 6)):
            fill_rect(buf, s, x, pad + 2, x + max(1, s // 24), s - pad - 2, 10)
    elif name == "CLOUD":
        fill_circle(buf, s, cx - s * 0.18, cy + s * 0.06, s * 0.18, 2)
        fill_circle(buf, s, cx + s * 0.18, cy + s * 0.06, s * 0.18, 2)
        fill_circle(buf, s, cx, cy - s * 0.06, s * 0.23, 2)
        fill_rect(buf, s, int(cx - s * 0.18), int(cy), int(cx + s * 0.18), int(cy + s * 0.24), 2)
    elif name == "STICK":
        for t in range(pad, s - pad):
            y = int(s - t)
            fill_circle(buf, s, t, y, max(1.5, s * 0.06), 9)
        for t in range(s // 2, int(s * 0.72)):
            fill_circle(buf, s, t, int(s * 0.48 - (t - s // 2) * 0.6), max(1.2, s * 0.045), 10)
    elif name == "ROCK":
        fill_circle(buf, s, cx, cy + s * 0.08, s * 0.30, 14)
        fill_circle(buf, s, cx - s * 0.08, cy + s * 0.04, s * 0.23, 13)
        fill_circle(buf, s, cx - s * 0.10, cy - s * 0.02, s * 0.09, 19)
    elif name == "SHADOW":
        fill_circle(buf, s, cx - s * 0.08, cy - s * 0.10, s * 0.18, 6)
        fill_circle(buf, s, cx + s * 0.12, cy + s * 0.14, s * 0.22, 18)
    elif name == "TOY":
        # Stacking toy block with star
        fill_rect(buf, s, pad + 2, pad + 2, s - pad - 2, s - pad - 2, 3)
        fill_rect(buf, s, pad + 4, pad + 4, s - pad - 4, s - pad - 4, 6)
        fill_circle(buf, s, cx, cy, s * 0.16, 4)
    elif name == "WHEEL":
        stroke_circle(buf, s, cx, cy, s * 0.40, s * 0.24, 1)
        stroke_circle(buf, s, cx, cy, s * 0.24, s * 0.10, 19)
        fill_circle(buf, s, cx, cy, s * 0.10, 3)
    elif name == "BOOK":
        fill_rect(buf, s, pad + 2, pad + 2, s - pad - 2, s - pad - 2, 4)
        fill_rect(buf, s, pad + 5, pad + 4, s - pad - 3, s - pad - 4, 2)
        fill_rect(buf, s, pad + 2, pad + 2, pad + max(5, s // 5), s - pad - 2, 18)
    elif name == "SHOE":
        fill_rect(buf, s, pad + 2, int(cy), s - pad - 2, s - pad - 2, 7)
        fill_rect(buf, s, pad + 2, int(cy - s * 0.22), int(cx), int(cy), 7)
        fill_rect(buf, s, pad + 2, s - pad - max(3, s // 10), s - pad - 2, s - pad - 1, 2)
    elif name == "SHINY":
        # 4-point sparkle star
        for y in range(s):
            for x in range(s):
                dx = abs(x - cx) / (s * 0.42)
                dy = abs(y - cy) / (s * 0.42)
                if (dx ** 0.6 + dy ** 0.6) <= 1.0:
                    set_px(buf, s, x, y, 6 if (dx + dy) > 0.35 else 2)
    elif name == "SOFT":
        # Fluffy pillow / cloud puff in pink
        fill_circle(buf, s, cx - s * 0.15, cy, s * 0.20, 16)
        fill_circle(buf, s, cx + s * 0.15, cy, s * 0.20, 16)
        fill_circle(buf, s, cx, cy - s * 0.12, s * 0.20, 16)
        fill_circle(buf, s, cx, cy + s * 0.12, s * 0.20, 16)
        fill_circle(buf, s, cx, cy, s * 0.14, 2)
    elif name == "CLOSE":
        # Magnifying glass
        stroke_circle(buf, s, cx - s * 0.08, cy - s * 0.08, s * 0.28, s * 0.18, 2)
        fill_circle(buf, s, cx - s * 0.08, cy - s * 0.08, s * 0.17, 17)
        for t in range(int(s * 0.12), int(s * 0.36)):
            fill_circle(buf, s, cx + t, cy + t, max(1.6, s * 0.06), 15)
    elif name == "SILLY":
        # Playful smiley with tongue out
        fill_circle(buf, s, cx, cy, s * 0.38, 6)
        fill_circle(buf, s, cx - s * 0.14, cy - s * 0.10, max(1.5, s * 0.06), 1)
        fill_circle(buf, s, cx + s * 0.14, cy - s * 0.10, max(1.5, s * 0.06), 1)
        fill_rect(buf, s, int(cx - s * 0.16), int(cy + s * 0.08), int(cx + s * 0.16), int(cy + s * 0.14), 1)
        fill_circle(buf, s, cx + s * 0.06, cy + s * 0.20, s * 0.09, 3)
    elif name == "UP":
        # Upward arrow
        for y in range(pad, int(cy + s * 0.06)):
            frac = (y - pad) / max(1, int(cy + s * 0.06) - pad)
            half = int(frac * s * 0.36)
            fill_rect(buf, s, int(cx - half), y, int(cx + half + 1), y + 1, 5)
        fill_rect(buf, s, int(cx - s * 0.12), int(cy), int(cx + s * 0.12), s - pad, 5)
    elif name == "TWINS":
        # Two matching circles side by side
        fill_circle(buf, s, cx - s * 0.20, cy, s * 0.18, 4)
        fill_circle(buf, s, cx + s * 0.20, cy, s * 0.18, 4)
        fill_circle(buf, s, cx - s * 0.20, cy, s * 0.08, 2)
        fill_circle(buf, s, cx + s * 0.20, cy, s * 0.08, 2)

    return buf


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generate starter pixel-art sprites")
    parser.add_argument("--out-dir", type=Path, required=True)
    args = parser.parse_args(argv)
    args.out_dir.mkdir(parents=True, exist_ok=True)

    manifest = {
        "palette": PALETTE,
        "sprites": [],
    }
    for sid, name, cat, color_idx, fallback in SPRITE_SPECS:
        px24 = draw_icon(name, cat, color_idx, 24)
        px64 = draw_icon(name, cat, color_idx, 64)
        (args.out_dir / f"{sid:02d}_{name}_24.raw").write_bytes(bytes(px24))
        (args.out_dir / f"{sid:02d}_{name}_64.raw").write_bytes(bytes(px64))
        manifest["sprites"].append(
            {
                "id": sid,
                "name": name,
                "category": cat,
                "color_idx": color_idx,
                "fallback": fallback,
                "file_24": f"{sid:02d}_{name}_24.raw",
                "file_64": f"{sid:02d}_{name}_64.raw",
            }
        )

    (args.out_dir / "manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    print(f"Generated {len(SPRITE_SPECS)} sprites (24x24 + 64x64) in {args.out_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
