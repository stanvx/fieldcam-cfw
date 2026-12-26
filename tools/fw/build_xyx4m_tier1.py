#!/usr/bin/env python3
"""Build a 100% safe Tier 1 Asset-Only DestBin.bin for XYX-4M / 0310+0310 / 3030-8.

Safety invariants (strictly enforced):
  1. Verifies exact stock dump SHA-256 before patching.
  2. Leaves boot header (0x000000-0x0001FF), ALL code (0x000200-0x0709FF),
     resource table (0x070A00-0x070BDF), and internal store (0x1E0000-0x3FFFFF)
     100% byte-for-byte identical to stock (cannot break DestBin.bin recovery).
  3. Encodes every replacement JPEG as strict baseline SOF0, 4:2:0 subsampling
     (0x22, 0x11, 0x11), exact target dimensions, <= exact slot size, zero-padded.
  4. Writes visual preview JPEGs of every patched screen/frame for inspection
     before flashing.
"""

from __future__ import annotations

import argparse
import hashlib
import io
from pathlib import Path
import struct

from PIL import Image, ImageDraw, ImageFont

EXPECTED_STOCK_SHA256 = "ad24cc906863fdd7ce79facb436bfda5106a6a1d7f8859330825d2bcf926953a"

# Verified XYX-4M resource slots from 0x070a00 table
SLOTS = {
    "boot_splash":  (0x184E5E, 19097, 320, 240),  # [53] Power-on splash
    "main_menu":    (0x149FB0, 35240, 320, 240),  # [41] Main 2x3 menu background
    "music_bg":     (0x070BE0, 37188, 320, 240),  # [00] Music player background
    "frame_01":     (0x085F34, 24984, 640, 480),  # [02] Photo frame #1 -> Polaroid
    "frame_02":     (0x08C0CC, 29884, 640, 480),  # [03] Photo frame #2 -> Field Journal
    "frame_03":     (0x093588, 26879, 640, 480),  # [04] Photo frame #3 -> Botanical
    "frame_04":     (0x099E87, 22926, 640, 480),  # [05] Photo frame #4 -> Space Visor
    "frame_05":     (0x09F815, 19724, 640, 480),  # [06] Photo frame #5 -> Comic Strip
}


def encode_baseline_420(img: Image.Image, w: int, h: int, max_bytes: int) -> bytes:
    """Encode RGB image as strict baseline SOF0 4:2:0 JPEG <= max_bytes."""
    rgb = img.convert("RGB").resize((w, h), Image.Resampling.LANCZOS)
    for q in (90, 86, 82, 78, 74, 70, 65, 60, 55, 50, 45, 40, 35):
        buf = io.BytesIO()
        rgb.save(buf, format="JPEG", quality=q, subsampling="4:2:0", progressive=False, optimize=True)
        raw = buf.getvalue()
        if len(raw) <= max_bytes:
            # Verify SOF0 (not progressive) and exact 4:2:0 (0x22, 0x11, 0x11)
            verify_jpeg_hw_compat(raw, w, h)
            return raw
    raise RuntimeError(f"Could not fit {w}x{h} JPEG within {max_bytes} bytes")


def verify_jpeg_hw_compat(raw: bytes, exp_w: int, exp_h: int) -> None:
    if raw[:2] != b"\xFF\xD8":
        raise ValueError("Missing JPEG SOI")
    i = 2
    while i + 4 < len(raw):
        if raw[i] != 0xFF:
            i += 1
            continue
        while i < len(raw) and raw[i] == 0xFF:
            i += 1
        m = raw[i]
        i += 1
        if m in (0xD8, 0xD9, 0x01) or (0xD0 <= m <= 0xD7):
            continue
        sl = struct.unpack(">H", raw[i : i + 2])[0]
        if m == 0xC2:
            raise ValueError("Progressive JPEG rejected by AX329x hardware decoder")
        if m == 0xC0:
            h, w = struct.unpack(">HH", raw[i + 3 : i + 7])
            ncomp = raw[i + 7]
            comps = [raw[i + 9 + k * 3] for k in range(ncomp)]
            if (w, h) != (exp_w, exp_h) or comps != [0x22, 0x11, 0x11]:
                raise ValueError(f"JPEG mismatch: {w}x{h} comps={comps}")
            return
        i += sl
    raise ValueError("No SOF0 header found in JPEG")


def render_boot_splash(menu_dir: Path, title: str = "FIELD CAM") -> Image.Image:
    im = Image.new("RGB", (320, 240), (18, 22, 31))
    d = ImageDraw.Draw(im)
    # Warm gold explorer border
    d.rounded_rectangle([14, 14, 305, 225], radius=16, outline=(245, 197, 66), width=3)
    # Center tactile camera icon
    cam_path = menu_dir / "shoot.png"
    if cam_path.is_file():
        icon = Image.open(cam_path).convert("RGBA").resize((92, 92), Image.Resampling.LANCZOS)
        im.paste(icon, (114, 36), icon)
    # Crisp centered title
    try:
        font_big = ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial Bold.ttf", 26)
        font_sub = ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial Bold.ttf", 12)
    except OSError:
        font_big = ImageFont.load_default()
        font_sub = ImageFont.load_default()
    d.text((160, 152), title, fill=(248, 246, 240), anchor="mm", font=font_big)
    d.text((160, 184), "EXPLORER EDITION", fill=(245, 197, 66), anchor="mm", font=font_sub)
    return im


def render_main_menu_aligned(menu_dir: Path) -> Image.Image:
    """Render FieldCam 2x3 main menu aligned to stock XYX-4M [41] cursor positions.

    Stock XYX-4M [41] grid order:
      Row 1: Camera (left), Video (mid), Album/Playback (right)
      Row 2: Settings (left), Games (mid), Music (right)
    """
    im = Image.new("RGB", (320, 240), (18, 22, 31))
    d = ImageDraw.Draw(im)
    # Subtle top accent bar
    d.rectangle([0, 0, 320, 22], fill=(28, 34, 48))
    try:
        font_top = ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial Bold.ttf", 11)
        font_lbl = ImageFont.truetype("/System/Library/Fonts/Supplemental/Arial Bold.ttf", 11)
    except OSError:
        font_top = font_lbl = ImageFont.load_default()
    d.text((160, 11), "FIELD CAM", fill=(245, 197, 66), anchor="mm", font=font_top)

    # Stock 2x3 cell centers measured from 041_0x149fb0_320x240.jpg:
    # Columns centered at x=60, 160, 260; Rows centered at y=74, 174
    cells = [
        (60,  74, "shoot.png",    "SHOOT"),
        (160, 74, "video.png",    "VIDEO"),
        (260, 74, "album.png",    "ALBUM"),
        (60,  174, "settings.png", "SETTINGS"),
        (160, 174, "arcade.png",   "PLAY"),
        (260, 174, "music.png",    "MUSIC"),
    ]
    for cx, cy, fname, label in cells:
        d.rounded_rectangle(
            [cx - 42, cy - 42, cx + 42, cy + 42],
            radius=12,
            fill=(30, 38, 54),
            outline=(71, 85, 105),
            width=2,
        )
        p = menu_dir / fname
        if p.is_file():
            icon = Image.open(p).convert("RGBA").resize((54, 54), Image.Resampling.LANCZOS)
            im.paste(icon, (cx - 27, cy - 36), icon)
        d.text((cx, cy + 29), label, fill=(248, 246, 240), anchor="mm", font=font_lbl)
    return im


def render_music_bg(menu_dir: Path) -> Image.Image:
    im = Image.new("RGB", (320, 240), (16, 20, 30))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([14, 14, 305, 225], radius=16, fill=(24, 30, 44), outline=(56, 70, 96), width=2)
    p = menu_dir / "music.png"
    if p.is_file():
        icon = Image.open(p).convert("RGBA").resize((84, 84), Image.Resampling.LANCZOS)
        im.paste(icon, (118, 44), icon)
    return im


def render_frame_640(frame_png: Path) -> Image.Image:
    """Composite transparent-center 30x frame over pure #000000 chroma-key center."""
    fg = Image.open(frame_png).convert("RGBA").resize((640, 480), Image.Resampling.LANCZOS)
    bg = Image.new("RGB", (640, 480), (0, 0, 0))
    bg.paste(fg, (0, 0), fg)
    return bg


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Build safe Tier 1 DestBin.bin for XYX-4M")
    parser.add_argument("--stock", type=Path, default=Path("firmware/dumps/xyx4m_stock_original.bin"))
    parser.add_argument("--menu-dir", type=Path, default=Path("assets/menu"))
    parser.add_argument("--frames-dir", type=Path, default=Path("assets/frames"))
    parser.add_argument("--title", default="FIELD CAM", help="Boot splash title (max 14 chars)")
    parser.add_argument("--out", type=Path, default=Path("build/DestBin.bin"))
    parser.add_argument("--preview-dir", type=Path, default=Path("build/xyx4m_tier1_preview"))
    args = parser.parse_args(argv)

    stock = args.stock.read_bytes()
    actual_sha = hashlib.sha256(stock).hexdigest()
    if actual_sha != EXPECTED_STOCK_SHA256:
        raise RuntimeError(f"Stock dump SHA-256 mismatch: {actual_sha} != {EXPECTED_STOCK_SHA256}")

    out = bytearray(stock)
    args.preview_dir.mkdir(parents=True, exist_ok=True)

    replacements: dict[str, Image.Image] = {
        "boot_splash": render_boot_splash(args.menu_dir, args.title.upper()[:14]),
        "main_menu":   render_main_menu_aligned(args.menu_dir),
        "music_bg":    render_music_bg(args.menu_dir),
        "frame_01":    render_frame_640(args.frames_dir / "01_polaroid.png"),
        "frame_02":    render_frame_640(args.frames_dir / "02_field_journal.png"),
        "frame_03":    render_frame_640(args.frames_dir / "03_botanical.png"),
        "frame_04":    render_frame_640(args.frames_dir / "04_space_visor.png"),
        "frame_05":    render_frame_640(args.frames_dir / "05_comic_strip.png"),
    }

    for name, im in replacements.items():
        off, slot_sz, w, h = SLOTS[name]
        jpg = encode_baseline_420(im, w, h, slot_sz)
        (args.preview_dir / f"{name}.jpg").write_bytes(jpg)
        padded = jpg + (b"\x00" * (slot_sz - len(jpg)))
        out[off : off + slot_sz] = padded
        print(f"Patched {name:12s} @ 0x{off:06x}: {len(jpg):5d} / {slot_sz:5d} B (baseline 4:2:0 {w}x{h})")

    # Hard safety proof: header, code, resource table, and photo store untouched
    assert out[:0x070BE0] == stock[:0x070BE0], "SAFETY VIOLATION: code/header/table modified!"
    assert out[0x1E0000:] == stock[0x1E0000:], "SAFETY VIOLATION: internal photo store modified!"

    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(bytes(out))
    print(f"\nVerified Tier 1 DestBin.bin -> {args.out} ({len(out):,} B, sha256={hashlib.sha256(out).hexdigest()[:16]}...)")
    print("Header, ALL code bytes, resource table, and internal store are 100% IDENTICAL to stock.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
