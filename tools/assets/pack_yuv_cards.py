#!/usr/bin/env python3
"""Pack studio PNG artwork into true-color NV21 (.YCA) cards for XYX-4M ARCADE.BIN.

Format (8-byte header + Y plane + interleaved VU plane):
  0..3: b"FCYC"
  4..5: uint16 width  (even)
  6..7: uint16 height (even)
  8..:  w*h bytes Y (BT.601 full range), then (w*h)//2 bytes interleaved V, U.
"""
from __future__ import annotations

import argparse
import os
import struct
from pathlib import Path
from PIL import Image


def rgb_to_nv21(im: Image.Image, w: int, h: int, bg_rgb: tuple[int, int, int] = (248, 246, 240)) -> bytes:
    """Resize/composite PNG onto bg_rgb and convert to BT.601 NV21 (Y + interleaved V, U)."""
    if im.mode != "RGBA":
        im = im.convert("RGBA")
    bg = Image.new("RGBA", im.size, bg_rgb + (255,))
    comp = Image.alpha_composite(bg, im).convert("RGB")
    comp = comp.resize((w, h), Image.Resampling.LANCZOS)
    px = list(getattr(comp, "get_flattened_data", comp.getdata)())

    y_plane = bytearray(w * h)
    uv_plane = bytearray((w * h) // 2)

    for j in range(h):
        row = j * w
        for i in range(w):
            r, g, b = px[row + i]
            y = ((77 * r + 150 * g + 29 * b + 128) >> 8)
            y_plane[row + i] = max(0, min(255, y))

    idx = 0
    for j in range(0, h, 2):
        r0 = j * w
        r1 = (j + 1) * w
        for i in range(0, w, 2):
            c00 = px[r0 + i]
            c01 = px[r0 + i + 1]
            c10 = px[r1 + i]
            c11 = px[r1 + i + 1]
            r = (c00[0] + c01[0] + c10[0] + c11[0] + 2) >> 2
            g = (c00[1] + c01[1] + c10[1] + c11[1] + 2) >> 2
            b = (c00[2] + c01[2] + c10[2] + c11[2] + 2) >> 2
            u = ((-43 * r - 85 * g + 128 * b + 128) >> 8) + 128
            v = ((128 * r - 107 * g - 21 * b + 128) >> 8) + 128
            uv_plane[idx] = max(0, min(255, v))
            uv_plane[idx + 1] = max(0, min(255, u))
            idx += 2

    return struct.pack("<4sHH", b"FCYC", w, h) + bytes(y_plane) + bytes(uv_plane)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--cards-dir", default="assets/cards")
    ap.add_argument("--monster", default="assets/color_lab/monster_red.png")
    ap.add_argument("--out-dir", required=True)
    ap.add_argument("--size", type=int, default=64)
    args = ap.parse_args()

    out = Path(args.out_dir)
    out.mkdir(parents=True, exist_ok=True)
    count = 0

    cards_dir = Path(args.cards_dir)
    if cards_dir.is_dir():
        for png in sorted(cards_dir.glob("*.png")):
            stem = png.stem.split("_")[0]
            try:
                card_id = int(stem)
            except ValueError:
                continue
            data = rgb_to_nv21(Image.open(png), args.size, args.size, bg_rgb=(248, 246, 240))
            dst = out / f"C{card_id:03d}.YCA"
            dst.write_bytes(data)
            count += 1

    if args.monster and os.path.isfile(args.monster):
        data = rgb_to_nv21(Image.open(args.monster), 80, 80, bg_rgb=(18, 22, 31))
        (out / "MONSTER.YCA").write_bytes(data)
        (out / "LAB.YCA").write_bytes(rgb_to_nv21(Image.open(args.monster), 64, 64, (30, 38, 54)))
        count += 2

    from generate_sprites import PALETTE, SPRITE_SPECS, draw_icon
    for sid, name, kind, color, _ in SPRITE_SPECS:
        if (cards_dir / f"{sid:02}_{name}.png").exists() or kind == "COLOR":
            continue
        image = Image.new("RGB", (64, 64))
        image.putdata([PALETTE[i] if i else (248, 246, 240)
                       for i in draw_icon(name, kind, color, 64)])
        (out / f"C{sid:03}.YCA").write_bytes(rgb_to_nv21(image, 64, 64))
        count += 1

    for src in sorted((cards_dir.parent / "frames").glob("*.png")):
        image = Image.open(src).convert("RGBA").resize((160, 120), Image.Resampling.LANCZOS)
        data = bytearray(rgb_to_nv21(image, 160, 120)[8:])
        alpha = image.getchannel("A").tobytes()
        # Zero luma skips a pixel. Black decoration still has a nonzero code.
        for i, opacity in enumerate(alpha):
            data[i] = max(1, data[i]) if opacity >= 128 else 0
        (out / f"F{int(src.name[:2])}.NVF").write_bytes(data)

    for name in ("shoot", "album", "arcade", "quest", "music"):
        icon = Image.open(cards_dir.parent / "menu" / f"{name}.png")
        (out / (name.split("_")[0].upper() + ".YCA")).write_bytes(
            rgb_to_nv21(icon, 64, 64, (30, 38, 54)))
    print(f"Packed {count} true-color NV21 .YCA cards into {out}")


if __name__ == "__main__":
    main()
