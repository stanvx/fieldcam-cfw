#!/usr/bin/env python3
"""Compile 256-color sprites into /EXPLORER/ASSETS.PAK + 15 KiB flash fallback header.

ASSETS.PAK binary layout (little-endian, O(1) lookup, zero decompression on camera):
  Offset 0x0000: Header (16 bytes)
    - magic[4]      = b"WPAK"
    - version (u16) = 1
    - count   (u16) = number of sprites
    - pal_off (u32) = offset to 768-byte RGB888 palette
    - dir_off (u32) = offset to directory array (count * 24 bytes)
  Palette (768 bytes): 256 * (R, G, B)
  Directory Entry (24 bytes each):
    - id      (u16)
    - flags   (u16) (bit 0 = fallback_included)
    - name    (8s, ASCII, NUL-padded)
    - off_24  (u32) byte offset of 24x24 (576 B) raw 8-bit pixels
    - off_64  (u32) byte offset of 64x64 (4096 B) raw 8-bit pixels
    - reserved(u32)
  Payloads: contiguous raw 8-bit pixel blobs.

Also generates firmware/explorer/fallback_pack.h with RLE-compressed fallback
sprites (6 color swatches + 4 shapes) strictly under 15 KiB for flash < 0x290000.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import struct

FLASH_FALLBACK_BUDGET_BYTES = 15 * 1024  # 15 KiB strict ceiling


def rle_encode(raw: bytes) -> bytes:
    """Simple 2-byte (count, value) RLE; tiny decoder (~15 lines of C)."""
    out = bytearray()
    i = 0
    n = len(raw)
    while i < n:
        val = raw[i]
        run = 1
        while i + run < n and raw[i + run] == val and run < 255:
            run += 1
        out.append(run)
        out.append(val)
        i += run
    return bytes(out)


def write_ppm_sheet(out_path: Path, palette: list[list[int]], sprites: list[tuple[str, bytes]]) -> None:
    cols = 7
    tile = 64
    pad = 8
    rows = (len(sprites) + cols - 1) // cols
    w = cols * (tile + pad) + pad
    h = rows * (tile + pad) + pad
    bg = (22, 26, 34)
    rgb = bytearray(bytes(bg) * (w * h))

    for idx, (_name, px64) in enumerate(sprites):
        r = idx // cols
        c = idx % cols
        ox = pad + c * (tile + pad)
        oy = pad + r * (tile + pad)
        for y in range(tile):
            for x in range(tile):
                pidx = px64[y * tile + x]
                color = bg if pidx == 0 else tuple(palette[pidx])
                dst = ((oy + y) * w + (ox + x)) * 3
                rgb[dst : dst + 3] = bytes(color)

    header = f"P6\n{w} {h}\n255\n".encode("ascii")
    out_path.write_bytes(header + bytes(rgb))


def load_png_override(
    png_dir: Path, sid: int, name: str, palette: list[list[int]]
) -> tuple[bytes, bytes] | None:
    """Optional high-quality PNG override (uses Pillow if installed)."""
    candidates = [
        png_dir / f"{sid:02d}_{name}.png",
        png_dir / f"{name}.png",
        png_dir / f"{name.lower()}.png",
    ]
    match = next((p for p in candidates if p.is_file()), None)
    if match is None:
        return None
    try:
        from PIL import Image
    except ImportError as exc:
        raise RuntimeError(
            f"Found custom PNG {match.name} but Pillow is not installed (pip install Pillow)."
        ) from exc

    img = Image.open(match).convert("RGBA")
    active_pal = [(r, g, b) for idx, (r, g, b) in enumerate(palette) if idx > 0 and (r, g, b) != (0, 0, 0)]

    def quantize_to(size: int) -> bytes:
        resized = img.resize((size, size), Image.Resampling.LANCZOS)
        out = bytearray(size * size)
        px = resized.load()
        for y in range(size):
            for x in range(size):
                r, g, b, a = px[x, y]
                if a < 128:
                    out[y * size + x] = 0
                    continue
                best_idx = 1
                best_dist = 10**9
                for i, (pr, pg, pb) in enumerate(active_pal, start=1):
                    d = (r - pr) ** 2 + (g - pg) ** 2 + (b - pb) ** 2
                    if d < best_dist:
                        best_dist = d
                        best_idx = i
                out[y * size + x] = best_idx
        return bytes(out)

    return quantize_to(24), quantize_to(64)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Compile ASSETS.PAK and fallback_pack.h")
    parser.add_argument("--sprites-dir", type=Path, required=True)
    parser.add_argument("--png-dir", type=Path, required=False, help="Optional custom PNG overrides")
    parser.add_argument("--pak-out", type=Path, required=True)
    parser.add_argument("--header-out", type=Path, required=True)
    parser.add_argument("--sheet-out", type=Path, required=False)
    args = parser.parse_args(argv)

    manifest = json.loads((args.sprites_dir / "manifest.json").read_text(encoding="utf-8"))
    palette: list[list[int]] = manifest["palette"]
    sprites = manifest["sprites"]

    pal_off = 16
    dir_off = pal_off + 768
    data_off = dir_off + len(sprites) * 24

    pak = bytearray()
    pak += struct.pack("<4sHHII", b"WPAK", 1, len(sprites), pal_off, dir_off)
    for rgb in palette:
        pak += struct.pack("<BBB", rgb[0], rgb[1], rgb[2])

    directory = bytearray()
    payload = bytearray()
    fallback_entries: list[tuple[int, str, bytes, bytes]] = []
    sheet_items: list[tuple[str, bytes]] = []

    for sp in sprites:
        override = (
            load_png_override(args.png_dir, sp["id"], sp["name"], palette)
            if args.png_dir and args.png_dir.is_dir()
            else None
        )
        if override is not None:
            raw24, raw64 = override
        else:
            raw24 = (args.sprites_dir / sp["file_24"]).read_bytes()
            raw64 = (args.sprites_dir / sp["file_64"]).read_bytes()
        assert len(raw24) == 24 * 24, f"{sp['name']} 24x24 wrong size"
        assert len(raw64) == 64 * 64, f"{sp['name']} 64x64 wrong size"

        off24 = data_off + len(payload)
        payload += raw24
        off64 = data_off + len(payload)
        payload += raw64

        flags = 1 if sp.get("fallback") else 0
        name_bytes = sp["name"].encode("ascii")[:8].ljust(8, b"\x00")
        directory += struct.pack("<HH8sIII", sp["id"], flags, name_bytes, off24, off64, 0)
        sheet_items.append((sp["name"], raw64))

        if sp.get("fallback"):
            fallback_entries.append((sp["id"], sp["name"], rle_encode(raw24), rle_encode(raw64)))

    pak += directory
    pak += payload
    args.pak_out.parent.mkdir(parents=True, exist_ok=True)
    args.pak_out.write_bytes(bytes(pak))

    # Build embedded flash fallback header (< 15 KiB strict budget)
    total_fallback_bytes = sum(len(a) + len(b) for _, _, a, b in fallback_entries) + 20 * 3
    if total_fallback_bytes > FLASH_FALLBACK_BUDGET_BYTES:
        raise RuntimeError(
            f"Flash fallback pack ({total_fallback_bytes} B) exceeds 15 KiB budget "
            f"({FLASH_FALLBACK_BUDGET_BYTES} B)!"
        )

    lines = [
        "/* Auto-generated by tools/assets/pack.py — DO NOT EDIT BY HAND. */",
        "/* Embedded flash fallback pack (6 color swatches + 4 shapes, < 15 KiB). */",
        "#ifndef FIELDCAM_FALLBACK_PACK_H",
        "#define FIELDCAM_FALLBACK_PACK_H",
        "",
        "#include <stdint.h>",
        "",
        f"#define FALLBACK_SPRITE_COUNT {len(fallback_entries)}",
        f"#define FALLBACK_TOTAL_BYTES  {total_fallback_bytes}",
        "",
        "typedef struct {",
        "    uint16_t id;",
        "    char name[9];",
        "    const uint8_t *rle_24;",
        "    uint16_t rle_24_len;",
        "    const uint8_t *rle_64;",
        "    uint16_t rle_64_len;",
        "} fallback_sprite_t;",
        "",
    ]
    for sid, name, r24, r64 in fallback_entries:
        lines.append(f"static const uint8_t fb_{sid}_24[{len(r24)}] = {{")
        lines.append("    " + ", ".join(str(b) for b in r24))
        lines.append("};")
        lines.append(f"static const uint8_t fb_{sid}_64[{len(r64)}] = {{")
        lines.append("    " + ", ".join(str(b) for b in r64))
        lines.append("};")

    lines.append("static const fallback_sprite_t FALLBACK_SPRITES[FALLBACK_SPRITE_COUNT] = {")
    for sid, name, r24, r64 in fallback_entries:
        lines.append(
            f'    {{ {sid}, "{name}", fb_{sid}_24, {len(r24)}, fb_{sid}_64, {len(r64)} }},'
        )
    lines.append("};")
    lines.append("")
    lines.append("#endif /* FIELDCAM_FALLBACK_PACK_H */")
    lines.append("")

    args.header_out.parent.mkdir(parents=True, exist_ok=True)
    args.header_out.write_text("\n".join(lines), encoding="utf-8")

    if args.sheet_out:
        write_ppm_sheet(args.sheet_out, palette, sheet_items)

    print(
        f"Compiled {args.pak_out} ({len(pak):,} bytes, {len(sprites)} sprites) "
        f"and {args.header_out} ({total_fallback_bytes:,} bytes <= 15,360 B budget)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
