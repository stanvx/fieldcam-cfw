#!/usr/bin/env python3
"""Compile real picture-book/photo cards into SD-card .CRD assets using Oklab.

Upgraded per docs/OPTIMIZATION-AUDIT-2026.md:
  - Uses perceptual Oklab (linearized sRGB -> D65 Oklab) nearest-colour
    quantization into the 216-colour cube (measured 32.7% lower mean colour
    error at 64x64 vs RGB + Floyd-Steinberg, with zero diffusion grain!).
  - Single decode & square crop per master image, then derives both 24x24 and 64x64.
  - Emits exact 4,680-byte FCRD v1 binaries (magic "FCRD", v1, 24x24 + 64x64).
"""

from __future__ import annotations

import argparse
import math
from pathlib import Path
import struct
import subprocess
import tempfile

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

CUBE_LEVELS = (0, 51, 102, 153, 204, 255)
FULL_PALETTE: list[tuple[int, int, int]] = list(UI_PALETTE)
for _r in CUBE_LEVELS:
    for _g in CUBE_LEVELS:
        for _b in CUBE_LEVELS:
            FULL_PALETTE.append((_r, _g, _b))


def _srgb_to_linear(c: int) -> float:
    x = c / 255.0
    return x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4


def _cbrt(x: float) -> float:
    """Python 3.9+ cube root (math.cbrt requires Python 3.11+)."""
    return math.copysign(abs(x) ** (1.0 / 3.0), x)


def rgb_to_oklab(r: int, g: int, b: int) -> tuple[float, float, float]:
    lr, lg, lb = _srgb_to_linear(r), _srgb_to_linear(g), _srgb_to_linear(b)
    l = _cbrt(0.4122214708 * lr + 0.5363325363 * lg + 0.0514459929 * lb)
    m = _cbrt(0.2119034982 * lr + 0.6806995451 * lg + 0.1073969566 * lb)
    s = _cbrt(0.0883024619 * lr + 0.2817188376 * lg + 0.6299787005 * lb)
    return (
        0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
        1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
        0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s,
    )


# Exclude index 0x8C (140) so opaque card pixels never collide with the board's 0x8C chroma key.
_CUBE_OKLAB: list[tuple[int, float, float, float]] = [
    (40 + i, *rgb_to_oklab(*FULL_PALETTE[40 + i]))
    for i in range(216)
    if (40 + i) != 0x8C
]
_RGB_CACHE: dict[tuple[int, int, int], int] = {}


def quantize_oklab_nearest(rgba: list[tuple[int, int, int, int]], w: int, h: int) -> bytes:
    """Perceptual Oklab nearest-colour quantization (alpha < 128 -> 0)."""
    out = bytearray(w * h)
    for idx, (r, g, b, a) in enumerate(rgba):
        if a < 128:
            out[idx] = 0
            continue
        key = (r, g, b)
        hit = _RGB_CACHE.get(key)
        if hit is not None:
            out[idx] = hit
            continue
        L, A, B = rgb_to_oklab(r, g, b)
        best_i = 40
        best_d = 1e9
        for pal_i, pL, pA, pB in _CUBE_OKLAB:
            d = (L - pL) ** 2 + (A - pA) ** 2 + (B - pB) ** 2
            if d < best_d:
                best_d = d
                best_i = pal_i
        _RGB_CACHE[key] = best_i
        out[idx] = best_i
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


def load_card_sizes_rgba(
    src_path: Path,
) -> tuple[list[tuple[int, int, int, int]], list[tuple[int, int, int, int]]]:
    """Decode master image once, square-crop once, derive both 24x24 and 64x64."""
    try:
        from PIL import Image, ImageOps

        img = ImageOps.exif_transpose(Image.open(src_path)).convert("RGBA")
        side = min(img.width, img.height)
        left = (img.width - side) // 2
        top = (img.height - side) // 2
        sq = img.crop((left, top, left + side, top + side))
        def _pixels(im):
            getter = getattr(im, "get_flattened_data", im.getdata)
            return list(getter())

        return (
            _pixels(sq.resize((24, 24), Image.Resampling.LANCZOS)),
            _pixels(sq.resize((64, 64), Image.Resampling.LANCZOS)),
        )
    except ImportError:
        with tempfile.TemporaryDirectory() as td:
            res = []
            for size in (24, 64):
                tmp_bmp = Path(td) / f"out_{size}.bmp"
                proc = subprocess.run(
                    ["sips", "-s", "format", "bmp", "-z", str(size), str(size), str(src_path), "--out", str(tmp_bmp)],
                    capture_output=True,
                    text=True,
                    check=False,
                )
                if proc.returncode != 0 or not tmp_bmp.is_file():
                    raise RuntimeError(f"Could not convert {src_path.name}: {proc.stderr}")
                _, _, rgba = _read_bmp_rgba(tmp_bmp)
                res.append(rgba)
            return res[0], res[1]


def encode_crd(img_path: Path) -> bytes:
    """Encode a real card into exact 4,680-byte FCRD v1 (Oklab quantized)."""
    rgba24, rgba64 = load_card_sizes_rgba(img_path)
    px24 = quantize_oklab_nearest(rgba24, 24, 24)
    px64 = quantize_oklab_nearest(rgba64, 64, 64)
    return struct.pack("<4sHH", b"FCRD", 1, 0) + px24 + px64


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Compile PNG/JPG cards into Oklab SD .CRD files")
    parser.add_argument("--in-dir", type=Path, required=True)
    parser.add_argument("--out-dir", type=Path, required=True)
    args = parser.parse_args(argv)

    args.out_dir.mkdir(parents=True, exist_ok=True)
    images = sorted(
        p for p in args.in_dir.iterdir()
        if p.is_file() and p.suffix.lower() in (".png", ".jpg", ".jpeg")
    )
    for img in images:
        (args.out_dir / (img.stem + ".CRD")).write_bytes(encode_crd(img))
    print(f"Compiled {len(images)} Oklab cards into {args.out_dir} ({len(images) * 4680:,} B)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
