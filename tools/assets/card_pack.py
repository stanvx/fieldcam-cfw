#!/usr/bin/env python3
"""Compile real photographs & illustrated menu icons into SD-card camera assets.

Replaces crude procedural pixel art with real photographic cards stored on the
SD card under /EXPLORER/CARDS/<ID>_<NAME>.CRD (and /EXPLORER/MENU/<name>.CRD).

Palette architecture (256 colors total):
  - Index 0       : Transparent chroma key
  - Indices 1..39 : Curated FieldCam UI palette (ink, warm cream, gold, emerald, slate)
  - Indices 40..255: Full 6x6x6 RGB photographic color cube (216 colors)

Any real PNG/JPG photograph is center-cropped, downscaled cleanly to 64x64
(Peek Card / Quest Board) and 24x24 (HUD mini-badge), and Floyd-Steinberg
dithered into the 216-color photographic cube — zero runtime JPEG decoding on
the 100 MHz AX329x SoC!

If a quest item has NO .CRD file on the SD card, the camera cleanly omits the
photo slot and shows a crisp color-swatch + sight-word card (never ugly
procedural fallback art).

Uses Pillow if installed; on macOS falls back to built-in `sips` -> BMP so it
works with zero third-party pip packages.
"""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile

# Curated 39 UI colors (indices 1..39), index 0 = transparent
UI_PALETTE: list[tuple[int, int, int]] = [
    (0, 0, 0),        # 0: transparent
    (18, 22, 31),     # 1: deep slate ink
    (28, 34, 48),     # 2: card surface dark
    (248, 246, 240),  # 3: warm field-journal cream
    (255, 255, 255),  # 4: pure white
    (245, 197, 66),   # 5: warm explorer gold
    (230, 145, 38),   # 6: amber accent
    (46, 204, 113),   # 7: success emerald
    (231, 76, 60),    # 8: coral red
    (52, 152, 219),   # 9: sky blue
    (154, 165, 184),  # 10: muted slate text
    (71, 85, 105),    # 11: subtle border slate
    (36, 44, 62),     # 12: elevated tile dark
    (240, 234, 220),  # 13: warm cream border
]
while len(UI_PALETTE) < 40:
    UI_PALETTE.append((0, 0, 0))

# Build 6x6x6 photographic RGB cube at indices 40..255
CUBE_LEVELS = (0, 51, 102, 153, 204, 255)
FULL_PALETTE: list[tuple[int, int, int]] = list(UI_PALETTE)
for r in CUBE_LEVELS:
    for g in CUBE_LEVELS:
        for b in CUBE_LEVELS:
            FULL_PALETTE.append((r, g, b))
assert len(FULL_PALETTE) == 256


def _cube_nearest(r: float, g: float, b: float) -> tuple[int, tuple[int, int, int]]:
    ri = max(0, min(5, int(round(r / 51.0))))
    gi = max(0, min(5, int(round(g / 51.0))))
    bi = max(0, min(5, int(round(b / 51.0))))
    idx = 40 + ri * 36 + gi * 6 + bi
    return idx, (CUBE_LEVELS[ri], CUBE_LEVELS[gi], CUBE_LEVELS[bi])


def dither_rgba_to_indexed(rgba: list[tuple[int, int, int, int]], w: int, h: int) -> bytes:
    """Floyd-Steinberg dither an RGBA image into the 216-color photo cube (alpha<128 -> 0)."""
    buf = [[list(rgba[y * w + x]) for x in range(w)] for y in range(h)]
    out = bytearray(w * h)
    for y in range(h):
        for x in range(w):
            r, g, b, a = buf[y][x]
            if a < 128:
                out[y * w + x] = 0
                continue
            idx, (qr, qg, qb) = _cube_nearest(r, g, b)
            out[y * w + x] = idx
            er, eg, eb = r - qr, g - qg, b - qb
            for dx, dy, wt in ((1, 0, 7 / 16), (-1, 1, 3 / 16), (0, 1, 5 / 16), (1, 1, 1 / 16)):
                nx, ny = x + dx, y + dy
                if 0 <= nx < w and 0 <= ny < h and buf[ny][nx][3] >= 128:
                    buf[ny][nx][0] += er * wt
                    buf[ny][nx][1] += eg * wt
                    buf[ny][nx][2] += eb * wt
    return bytes(out)


def _read_bmp_rgba(bmp_path: Path) -> tuple[int, int, list[tuple[int, int, int, int]]]:
    data = bmp_path.read_bytes()
    if data[:2] != b"BM":
        raise ValueError(f"Not a BMP file: {bmp_path}")
    pixel_off = struct.unpack_from("<I", data, 10)[0]
    w, h = struct.unpack_from("<ii", data, 18)
    bpp = struct.unpack_from("<H", data, 28)[0]
    top_down = h < 0
    h = abs(h)
    bytes_per_px = bpp // 8
    stride = ((w * bytes_per_px + 3) // 4) * 4
    rgba: list[tuple[int, int, int, int]] = [(0, 0, 0, 255)] * (w * h)
    for row in range(h):
        src_y = row if top_down else (h - 1 - row)
        base = pixel_off + row * stride
        for x in range(w):
            p = base + x * bytes_per_px
            b, g, r = data[p], data[p + 1], data[p + 2]
            a = data[p + 3] if bytes_per_px == 4 else 255
            rgba[src_y * w + x] = (r, g, b, a)
    return w, h, rgba


def load_resized_rgba(src_path: Path, size: int) -> list[tuple[int, int, int, int]]:
    """Load any PNG/JPG, center-crop to square, and resize to size x size RGBA."""
    try:
        from PIL import Image

        img = Image.open(src_path).convert("RGBA")
        side = min(img.width, img.height)
        left = (img.width - side) // 2
        top = (img.height - side) // 2
        img = img.crop((left, top, left + side, top + side)).resize(
            (size, size), Image.Resampling.LANCZOS
        )
        return list(img.getdata())
    except ImportError:
        # macOS zero-dependency fallback using built-in `sips`
        with tempfile.TemporaryDirectory() as td:
            tmp_bmp = Path(td) / "out.bmp"
            proc = subprocess.run(
                ["sips", "-s", "format", "bmp", "-z", str(size), str(size), str(src_path), "--out", str(tmp_bmp)],
                capture_output=True,
                text=True,
                check=False,
            )
            if proc.returncode != 0 or not tmp_bmp.is_file():
                raise RuntimeError(
                    f"Could not convert {src_path.name} (install Pillow or run on macOS with sips): {proc.stderr}"
                )
            w, h, rgba = _read_bmp_rgba(tmp_bmp)
            assert w == size and h == size
            return rgba


def encode_crd(img_path: Path) -> bytes:
    """Encode a real photo/icon into a .CRD binary (24x24 + 64x64 dithered 8-bit).

    Format (little-endian):
      - magic[4] = b"FCRD"
      - version(u16) = 1, flags(u16) = 0
      - 24x24 raw indexed pixels (576 bytes)
      - 64x64 raw indexed pixels (4096 bytes)
    Total: 4,680 bytes per real photographic card!
    """
    px24 = dither_rgba_to_indexed(load_resized_rgba(img_path, 24), 24, 24)
    px64 = dither_rgba_to_indexed(load_resized_rgba(img_path, 64), 64, 64)
    return struct.pack("<4sHH", b"FCRD", 1, 0) + px24 + px64


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Compile real PNG/JPG photos into SD .CRD cards")
    parser.add_argument("--in-dir", type=Path, required=True, help="Directory of PNG/JPG photos")
    parser.add_argument("--out-dir", type=Path, required=True, help="Output directory for .CRD files")
    args = parser.parse_args(argv)

    args.out_dir.mkdir(parents=True, exist_ok=True)
    images = sorted(
        p for p in args.in_dir.iterdir()
        if p.is_file() and p.suffix.lower() in (".png", ".jpg", ".jpeg")
    )
    for img in images:
        crd = encode_crd(img)
        dst = args.out_dir / (img.stem + ".CRD")
        dst.write_bytes(crd)
    print(f"Compiled {len(images)} real photo/icon cards into {args.out_dir} ({len(images) * 4680:,} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
