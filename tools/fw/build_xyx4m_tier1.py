#!/usr/bin/env python3
"""Build a 100% cohesive Tier 1 v2 Asset-Only DestBin.bin for XYX-4M / 0310+0310 / 3030-8.

Replaces EVERY stock theme screen, the 6 NV21 menu selection overlays (with a
crisp glowing gold border ring — zero old-theme flashing!), the first 5 photo
frames (640x480 black-keyed), and harsh stock shutter/beep WAVs.

Safety invariants (strictly enforced):
  1. Verifies exact stock dump SHA-256 before patching.
  2. Leaves boot header (0x000000-0x0001FF), ALL code (0x000200-0x0709FF),
     resource table (0x070A00-0x070BDF), and internal store (0x1E0000-0x3FFFFF)
     100% byte-for-byte identical to stock (cannot break DestBin.bin recovery).
  3. Encodes every JPEG as strict baseline SOF0 4:2:0 (0x22, 0x11, 0x11) <= slot size.
  4. Encodes [40] selected-icon overlays as exact 96x96 NV21 (V, U) with
     chroma-key Y=0x8C, V=0x80, U=0x80 for transparent interior.
"""

from __future__ import annotations

import argparse
import hashlib
import io
from pathlib import Path
import struct

from PIL import Image, ImageDraw, ImageFont

EXPECTED_STOCK_SHA256 = "ad24cc906863fdd7ce79facb436bfda5106a6a1d7f8859330825d2bcf926953a"

# Verified XYX-4M JPEG resource slots from 0x070a00 table
JPEG_SLOTS = {
    "music_bg":    (0x070BE0, 37188, 320, 240),  # [00] Music player background
    "frame_01":    (0x085F34, 24984, 640, 480),  # [02] Frame #1 -> Polaroid
    "frame_02":    (0x08C0CC, 29884, 640, 480),  # [03] Frame #2 -> Field Journal
    "frame_03":    (0x093588, 26879, 640, 480),  # [04] Frame #3 -> Botanical
    "frame_04":    (0x099E87, 22926, 640, 480),  # [05] Frame #4 -> Space Visor
    "frame_05":    (0x09F815, 19724, 640, 480),  # [06] Frame #5 -> Comic Strip
    "games_bg":    (0x10BD6F, 32168, 320, 240),  # [30] Games menu background
    "tetris_bg":   (0x133F0F,  7035, 320, 240),  # [38] Tetris background
    "main_menu":   (0x149FB0, 35240, 320, 240),  # [41] Main 2x3 menu background
    "boot_splash": (0x184E5E, 19097, 320, 240),  # [53] Power-on splash
    "settings_bg": (0x1B8C51, 45705, 320, 240),  # [56] Settings menu background
    "usb_screen":  (0x1D935E, 21776, 320, 240),  # [58] USB connected screen
    "battery_low": (0x1DE86E,  4597, 320, 240),  # [59] Low battery / charge screen
}

# Verified [40] selected main-menu overlay sheet: 6 tiles x 96x96 NV21
MENU_OVERLAY_OFFSET = 0x135BB0
MENU_OVERLAY_SIZE   = 82944  # 6 * (96 * 96 * 3 // 2)

# Verified stock WAV slot [43] (16000 Hz 1ch 16-bit PCM, 7896 bytes)
SHUTTER_WAV_OFFSET  = 0x1536BC
SHUTTER_WAV_SIZE    = 7896


def load_font(size: int) -> ImageFont.FreeTypeFont | ImageFont.ImageFont:
    for path in (
        "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
        "/System/Library/Fonts/Helvetica.ttc",
    ):
        try:
            return ImageFont.truetype(path, size)
        except OSError:
            continue
    return ImageFont.load_default()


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


def encode_baseline_420(img: Image.Image, w: int, h: int, max_bytes: int) -> bytes:
    rgb = img.convert("RGB").resize((w, h), Image.Resampling.LANCZOS)
    for q in (90, 86, 82, 78, 74, 70, 65, 60, 55, 50, 45, 40, 35, 30):
        buf = io.BytesIO()
        rgb.save(buf, format="JPEG", quality=q, subsampling="4:2:0", progressive=False, optimize=True)
        raw = buf.getvalue()
        if len(raw) <= max_bytes:
            verify_jpeg_hw_compat(raw, w, h)
            return raw
    raise RuntimeError(f"Could not fit {w}x{h} JPEG within {max_bytes} bytes")


def encode_nv21_gold_focus_ring() -> tuple[bytes, Image.Image]:
    """Build a 96x96 NV21 glowing gold border ring with 100% transparent center.

    Chroma key verified on XYX-4M: Y=0x8C, V=0x80, U=0x80.
    Tile aligns around the 84x84 main-menu tiles so ONLY the crisp golden edge
    flashes on selection — never overwriting the icon with old-theme graphics!
    """
    rgba = Image.new("RGBA", (96, 96), (0, 0, 0, 0))
    d = ImageDraw.Draw(rgba)
    # Outer crisp warm gold glow ring + inner cream highlight bevel
    d.rounded_rectangle([3, 3, 92, 92], radius=14, outline=(245, 197, 66, 255), width=5)
    d.rounded_rectangle([8, 8, 87, 87], radius=10, outline=(255, 245, 205, 255), width=2)

    px = rgba.load()
    y_plane = bytearray(96 * 96)
    uv_plane = bytearray(96 * 48)

    for y in range(96):
        for x in range(96):
            r, g, b, a = px[x, y]
            if a < 128:
                y_plane[y * 96 + x] = 0x8C
            else:
                Y = max(16, min(235, int(0.299 * r + 0.587 * g + 0.114 * b)))
                if Y == 0x8C:
                    Y = 0x8D  # Avoid accidental chroma-key collision
                y_plane[y * 96 + x] = Y

    for y in range(0, 96, 2):
        for x in range(0, 96, 2):
            r, g, b, a = px[x, y]
            uv_idx = (y // 2) * 96 + x
            if a < 128:
                uv_plane[uv_idx] = 0x80      # V
                uv_plane[uv_idx + 1] = 0x80  # U
            else:
                U = max(16, min(240, int(-0.168736 * r - 0.331264 * g + 0.500000 * b + 128)))
                V = max(16, min(240, int(0.500000 * r - 0.418688 * g - 0.081312 * b + 128)))
                uv_plane[uv_idx] = V         # NV21: V first
                uv_plane[uv_idx + 1] = U     # NV21: U second

    tile = bytes(y_plane) + bytes(uv_plane)
    assert len(tile) == 13824
    # Repeat identically for all 6 menu slots
    return tile * 6, rgba


def draw_unmistakable_camcorder(size: int = 56) -> Image.Image:
    """Clean coral-red retro camcorder with glowing REC dot (distinct from Album!)."""
    im = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    # Main coral-red body
    d.rounded_rectangle([6, 16, 38, 44], radius=7, fill=(228, 76, 62, 255), outline=(248, 246, 240, 255), width=2)
    # Lens cone on right
    d.polygon([(38, 23), (50, 17), (50, 43), (38, 37)], fill=(45, 166, 174, 255), outline=(248, 246, 240, 255))
    # Top tape reel / viewfinder bump
    d.rounded_rectangle([12, 9, 32, 17], radius=4, fill=(245, 197, 66, 255), outline=(248, 246, 240, 255), width=2)
    # Bright REC dot inside body
    d.ellipse([13, 24, 25, 36], fill=(255, 255, 255, 255))
    d.ellipse([15, 26, 23, 34], fill=(255, 59, 48, 255))
    return im


def render_boot_splash(menu_dir: Path, title: str = "FIELD CAM") -> Image.Image:
    im = Image.new("RGB", (320, 240), (18, 22, 31))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([14, 14, 305, 225], radius=16, outline=(245, 197, 66), width=3)
    cam_path = menu_dir / "shoot.png"
    if cam_path.is_file():
        icon = Image.open(cam_path).convert("RGBA").resize((92, 92), Image.Resampling.LANCZOS)
        im.paste(icon, (114, 34), icon)
    d.text((160, 152), title, fill=(248, 246, 240), anchor="mm", font=load_font(26))
    d.text((160, 184), "EXPLORER EDITION", fill=(245, 197, 66), anchor="mm", font=load_font(12))
    return im


def render_main_menu_aligned(menu_dir: Path) -> Image.Image:
    im = Image.new("RGB", (320, 240), (18, 22, 31))
    d = ImageDraw.Draw(im)
    d.rectangle([0, 0, 320, 22], fill=(28, 34, 48))
    d.text((160, 11), "FIELD CAM", fill=(245, 197, 66), anchor="mm", font=load_font(11))

    # Stock 2x3 cell centers measured from 041_0x149fb0_320x240.jpg:
    # Columns x=60, 160, 260; Rows y=74, 174
    cells = [
        (60,  74, "shoot.png",           "SHOOT"),
        (160, 74, "video_camcorder.png", "VIDEO"),
        (260, 74, "album.png",           "ALBUM"),
        (60,  174, "settings.png",       "SETTINGS"),
        (160, 174, "arcade.png",         "PLAY"),
        (260, 174, "music.png",          "MUSIC"),
    ]
    font_lbl = load_font(11)
    for cx, cy, fname, label in cells:
        d.rounded_rectangle(
            [cx - 42, cy - 42, cx + 42, cy + 42],
            radius=12,
            fill=(30, 38, 54),
            outline=(68, 82, 106),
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
    d.rounded_rectangle([14, 14, 305, 225], radius=16, fill=(24, 30, 44), outline=(62, 76, 102), width=2)
    p = menu_dir / "music.png"
    if p.is_file():
        icon = Image.open(p).convert("RGBA").resize((84, 84), Image.Resampling.LANCZOS)
        im.paste(icon, (118, 42), icon)
    d.text((160, 150), "MUSIC & STORIES", fill=(245, 197, 66), anchor="mm", font=load_font(13))
    return im


def render_settings_bg() -> Image.Image:
    """Clean dark-slate FieldCam settings card matching exact stock [56] 4-row box."""
    im = Image.new("RGB", (320, 240), (18, 22, 31))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([18, 34, 302, 224], radius=12, fill=(28, 35, 49), outline=(245, 197, 66), width=2)
    for row_y in (82, 130, 178):
        d.line([(28, row_y), (292, row_y)], fill=(52, 64, 86), width=1)
    d.text((160, 18), "SETTINGS", fill=(245, 197, 66), anchor="mm", font=load_font(13))
    return im


def render_games_bg() -> Image.Image:
    """Clean dark-slate FieldCam Play backdrop with crisp gold << / >> arrows."""
    im = Image.new("RGB", (320, 240), (18, 22, 31))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([14, 14, 305, 225], radius=16, fill=(24, 30, 44), outline=(56, 70, 96), width=2)
    d.text((160, 32), "PLAY", fill=(245, 197, 66), anchor="mm", font=load_font(14))
    d.text((34, 126), "<<", fill=(245, 197, 66), anchor="mm", font=load_font(20))
    d.text((286, 126), ">>", fill=(245, 197, 66), anchor="mm", font=load_font(20))
    return im


def render_tetris_bg() -> Image.Image:
    """Clean FieldCam dark-slate Tetris board matching stock [38] playfield + SCORE/NEXT."""
    im = Image.new("RGB", (320, 240), (18, 22, 31))
    d = ImageDraw.Draw(im)
    d.rectangle([10, 10, 184, 230], fill=(28, 36, 52), outline=(245, 197, 66), width=2)
    d.rectangle([198, 10, 310, 230], fill=(28, 36, 52), outline=(71, 85, 105), width=2)
    d.text((254, 42), "SCORE", fill=(245, 197, 66), anchor="mm", font=load_font(14))
    d.text((254, 132), "NEXT", fill=(245, 197, 66), anchor="mm", font=load_font(14))
    return im


def render_usb_screen() -> Image.Image:
    """Crisp FieldCam USB Connected screen (replaces retro CRT PC)."""
    im = Image.new("RGB", (320, 240), (18, 22, 31))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([16, 16, 303, 223], radius=16, fill=(26, 33, 47), outline=(245, 197, 66), width=3)
    # Clean USB plug graphic
    d.rounded_rectangle([136, 54, 184, 102], radius=8, fill=(245, 197, 66))
    d.rectangle([146, 36, 174, 54], fill=(248, 246, 240))
    d.rectangle([152, 42, 157, 48], fill=(26, 33, 47))
    d.rectangle([163, 42, 168, 48], fill=(26, 33, 47))
    d.rectangle([156, 102, 164, 126], fill=(154, 165, 184))
    d.text((160, 152), "USB CONNECTED", fill=(248, 246, 240), anchor="mm", font=load_font(18))
    d.text((160, 180), "FIELD CAM • READY FOR PHOTOS", fill=(245, 197, 66), anchor="mm", font=load_font(11))
    return im


def render_battery_low() -> Image.Image:
    im = Image.new("RGB", (320, 240), (18, 22, 31))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([94, 84, 220, 146], radius=10, outline=(245, 197, 66), width=4)
    d.rectangle([222, 102, 232, 128], fill=(245, 197, 66))
    d.rounded_rectangle([104, 94, 134, 136], radius=4, fill=(231, 76, 60))
    d.text((160, 176), "LOW BATTERY", fill=(248, 246, 240), anchor="mm", font=load_font(14))
    return im


def render_frame_640(frame_png: Path) -> Image.Image:
    fg = Image.open(frame_png).convert("RGBA").resize((640, 480), Image.Resampling.LANCZOS)
    bg = Image.new("RGB", (640, 480), (0, 0, 0))
    bg.paste(fg, (0, 0), fg)
    return bg


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Build complete Tier 1 v2 DestBin.bin for XYX-4M")
    parser.add_argument("--stock", type=Path, default=Path("firmware/dumps/xyx4m_stock_original.bin"))
    parser.add_argument("--menu-dir", type=Path, default=Path("assets/menu"))
    parser.add_argument("--screens-dir", type=Path, default=Path("assets/screens"))
    parser.add_argument("--frames-dir", type=Path, default=Path("assets/frames"))
    parser.add_argument("--sounds-dir", type=Path, default=Path("assets/sounds"))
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
        "boot_splash": Image.open(args.screens_dir / "boot_splash.png").convert("RGB"),
        "main_menu":   render_main_menu_aligned(args.menu_dir),
        "music_bg":    render_music_bg(args.menu_dir),
        "settings_bg": render_settings_bg(),
        "games_bg":    render_games_bg(),
        "tetris_bg":   render_tetris_bg(),
        "usb_screen":  Image.open(args.screens_dir / "usb_connected.png").convert("RGB"),
        "battery_low": Image.open(args.screens_dir / "battery_low.png").convert("RGB"),
        "frame_01":    render_frame_640(args.frames_dir / "01_polaroid.png"),
        "frame_02":    render_frame_640(args.frames_dir / "02_field_journal.png"),
        "frame_03":    render_frame_640(args.frames_dir / "03_botanical.png"),
        "frame_04":    render_frame_640(args.frames_dir / "04_space_visor.png"),
        "frame_05":    render_frame_640(args.frames_dir / "05_comic_strip.png"),
    }

    for name, im in replacements.items():
        off, slot_sz, w, h = JPEG_SLOTS[name]
        jpg = encode_baseline_420(im, w, h, slot_sz)
        (args.preview_dir / f"{name}.jpg").write_bytes(jpg)
        out[off : off + slot_sz] = jpg + (b"\x00" * (slot_sz - len(jpg)))
        print(f"Patched {name:12s} @ 0x{off:06x}: {len(jpg):5d} / {slot_sz:5d} B (baseline 4:2:0 {w}x{h})")

    # Patch [40] NV21 selected-icon overlays -> crisp glowing gold edge ring (zero old-theme flash!)
    nv21_blob, ring_preview = encode_nv21_gold_focus_ring()
    assert len(nv21_blob) == MENU_OVERLAY_SIZE
    out[MENU_OVERLAY_OFFSET : MENU_OVERLAY_OFFSET + MENU_OVERLAY_SIZE] = nv21_blob
    ring_preview.save(args.preview_dir / "focus_ring_overlay.png")
    print(f"Patched menu_overlay @ 0x{MENU_OVERLAY_OFFSET:06x}: {len(nv21_blob):5d} / {MENU_OVERLAY_SIZE:5d} B (6x 96x96 NV21 gold ring)")

    # Patch [43] 16kHz shutter sound with warm acoustic leaf-shutter WAV
    shutter_wav = args.sounds_dir / "shutter_soft.wav"
    if shutter_wav.is_file():
        wbytes = shutter_wav.read_bytes()
        if len(wbytes) <= SHUTTER_WAV_SIZE:
            out[SHUTTER_WAV_OFFSET : SHUTTER_WAV_OFFSET + SHUTTER_WAV_SIZE] = (
                wbytes + b"\x00" * (SHUTTER_WAV_SIZE - len(wbytes))
            )
            print(f"Patched shutter_wav  @ 0x{SHUTTER_WAV_OFFSET:06x}: {len(wbytes):5d} / {SHUTTER_WAV_SIZE:5d} B (16kHz mono PCM)")

    # Hard safety proof: header, code, resource table, and photo store untouched
    assert out[:0x070BE0] == stock[:0x070BE0], "SAFETY VIOLATION: code/header/table modified!"
    assert out[0x1E0000:] == stock[0x1E0000:], "SAFETY VIOLATION: internal photo store modified!"

    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(bytes(out))
    print(f"\nVerified Tier 1 v2 DestBin.bin -> {args.out} ({len(out):,} B, sha256={hashlib.sha256(out).hexdigest()[:16]}...)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
