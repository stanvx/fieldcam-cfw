#!/usr/bin/env python3
"""Build a verified, 100% studio-artwork Tier 1 DestBin.bin for XYX-4M / 0310+0310 / 3030-8.

Hardened per docs/OPTIMIZATION-AUDIT-2026.md:
  - Uses explicit RuntimeError guards (never Python `assert`, safe under `python -O`).
  - Validates the 60-entry resource table at 0x070A00 before writing.
  - Supports single-slot builds (`--slot main_menu`) or full cohesive bundle (`--all`).
  - Exact pixel-aligned 2x3 main menu (x=58,158,258; y=72,178) + 2x2 block-averaged
    NV21 warm-gold focus ring (zero old-theme flash, zero border clipping).
  - Native OSD sprites retain the stock dimensions, offsets and indexed palette.
"""

from __future__ import annotations

import argparse
import io
from pathlib import Path
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
import patch_manifest  # noqa: E402
import xyx_icons  # noqa: E402

# Immutable firmware prefix [0x000000, 0x1E0000) SHA-256 (excludes mutable internal photo store)
EXPECTED_PREFIX_SHA256 = "02e35fc3071656a312ec185d4827e8113a3fd8bb984ce8ed9aadfe1cfe2a5385"

# Map logical slot name -> (resource_table_index, kind, width, height)
SLOT_SPECS = {
    "music_bg":     (0,  "jpg",  320, 240),
    "frame_01":     (2,  "jpg",  640, 480),
    "frame_02":     (3,  "jpg",  640, 480),
    "frame_03":     (4,  "jpg",  640, 480),
    "frame_04":     (5,  "jpg",  640, 480),
    "frame_05":     (6,  "jpg",  640, 480),
    "games_bg":     (30, "jpg",  320, 240),
    "beep_33":      (33, "wav",    0,   0),
    "tetris_bg":    (38, "jpg",  320, 240),
    "menu_overlay": (40, "nv21",  96,  96),
    "main_menu":    (41, "jpg",  320, 240),
    "shutter_wav":  (43, "wav",    0,   0),
    "beep_44":      (44, "wav",    0,   0),
    "beep_45":      (45, "wav",    0,   0),
    "beep_46":      (46, "wav",    0,   0),
    "beep_47":      (47, "wav",    0,   0),
    "beep_48":      (48, "wav",    0,   0),
    "status_icons": (50, "indexed", 0, 0),
    "boot_splash":  (53, "jpg",  320, 240),
    "settings_bg":  (56, "jpg",  320, 240),
    "usb_screen":   (58, "jpg",  320, 240),
    "battery_low":  (59, "jpg",  320, 240),
}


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


def require_file(path: Path) -> Path:
    if not path.is_file():
        raise FileNotFoundError(f"Required studio asset missing: {path}")
    return path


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
    for q in (90, 86, 82, 78, 74, 70, 65, 60, 55, 50, 45, 40, 35, 30, 25, 20, 15, 10):
        buf = io.BytesIO()
        rgb.save(buf, format="JPEG", quality=q, subsampling="4:2:0", progressive=False, optimize=True)
        raw = buf.getvalue()
        if len(raw) <= max_bytes:
            verify_jpeg_hw_compat(raw, w, h)
            return raw
    raise RuntimeError(f"Could not fit {w}x{h} JPEG within {max_bytes} bytes")


def resample_wav_to_slot(src_wav: bytes, target_rate: int, max_bytes: int) -> bytes:
    """Linearly resample 16-bit mono PCM WAV to target_rate and fit within max_bytes."""
    if src_wav[:4] != b"RIFF" or src_wav[8:12] != b"WAVE":
        raise RuntimeError("Invalid source WAV")
    src_rate = struct.unpack_from("<I", src_wav, 24)[0]
    pos = 12
    pcm = b""
    while pos + 8 <= len(src_wav):
        cid = src_wav[pos : pos + 4]
        csz = struct.unpack_from("<I", src_wav, pos + 4)[0]
        if cid == b"data":
            pcm = src_wav[pos + 8 : pos + 8 + csz]
            break
        pos += 8 + csz
    samples = struct.unpack(f"<{len(pcm) // 2}h", pcm)
    if target_rate <= 0:
        target_rate = src_rate
    out_n = max(1, int(len(samples) * target_rate / src_rate))
    max_n = (max_bytes - 44) // 2
    if out_n > max_n:
        out_n = max(1, max_n)
    out_s = []
    for i in range(out_n):
        f = i * (len(samples) - 1) / max(1, out_n - 1)
        idx = int(f)
        frac = f - idx
        s0 = samples[idx]
        s1 = samples[min(idx + 1, len(samples) - 1)]
        out_s.append(int(s0 + (s1 - s0) * frac))
    out_pcm = struct.pack(f"<{len(out_s)}h", *out_s)
    byte_rate = target_rate * 2
    hdr = struct.pack(
        "<4sI4s4sIHHIIHH4sI",
        b"RIFF", 36 + len(out_pcm), b"WAVE",
        b"fmt ", 16, 1, 1, target_rate, byte_rate, 2, 16,
        b"data", len(out_pcm),
    )
    return hdr + out_pcm


def encode_nv21_gold_focus_ring() -> tuple[bytes, Image.Image]:
    """96x96 NV21 glowing gold ring with 2x2 block chroma averaging & 0x8C/0x80 key."""
    rgba = Image.new("RGBA", (96, 96), (0, 0, 0, 0))
    d = ImageDraw.Draw(rgba)
    d.rounded_rectangle([2, 2, 93, 93], radius=14, outline=(245, 197, 66, 255), width=5)
    d.rounded_rectangle([7, 7, 88, 88], radius=10, outline=(255, 245, 205, 255), width=2)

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
                y_plane[y * 96 + x] = 0x8D if Y == 0x8C else Y

    for y in range(0, 96, 2):
        for x in range(0, 96, 2):
            covered = [
                px[x + dx, y + dy][:3]
                for dy in (0, 1)
                for dx in (0, 1)
                if px[x + dx, y + dy][3] >= 128
            ]
            uv_idx = (y // 2) * 96 + x
            if not covered:
                uv_plane[uv_idx] = 0x80      # V
                uv_plane[uv_idx + 1] = 0x80  # U
            else:
                r = sum(c[0] for c in covered) / len(covered)
                g = sum(c[1] for c in covered) / len(covered)
                b = sum(c[2] for c in covered) / len(covered)
                U = max(16, min(240, int(-0.168736 * r - 0.331264 * g + 0.500000 * b + 128)))
                V = max(16, min(240, int(0.500000 * r - 0.418688 * g - 0.081312 * b + 128)))
                uv_plane[uv_idx] = V
                uv_plane[uv_idx + 1] = U

    tile = bytes(y_plane) + bytes(uv_plane)
    if len(tile) != 13824:
        raise RuntimeError(f"Unexpected NV21 tile length: {len(tile)}")
    return tile * 6, rgba


def encode_rgba_to_nv21_keyed(rgba: Image.Image) -> bytes:
    """Encode an RGBA image to NV21 with 2x2 block chroma averaging & 0x8C/0x80 transparency key."""
    w, h = rgba.size
    if (w & 1) or (h & 1):
        raise RuntimeError(f"NV21 dimensions must be even: {w}x{h}")
    px = rgba.load()
    y_plane = bytearray(w * h)
    uv_plane = bytearray(w * (h // 2))

    for y in range(h):
        row = y * w
        for x in range(w):
            r, g, b, a = px[x, y]
            if a < 128:
                y_plane[row + x] = 0x8C
            else:
                Y = max(16, min(235, int(0.299 * r + 0.587 * g + 0.114 * b)))
                y_plane[row + x] = 0x8D if Y == 0x8C else Y

    for y in range(0, h, 2):
        uv_row = (y // 2) * w
        for x in range(0, w, 2):
            covered = [
                px[x + dx, y + dy][:3]
                for dy in (0, 1)
                for dx in (0, 1)
                if px[x + dx, y + dy][3] >= 128
            ]
            uv_idx = uv_row + x
            if not covered:
                uv_plane[uv_idx] = 0x80      # V
                uv_plane[uv_idx + 1] = 0x80  # U
            else:
                r = sum(c[0] for c in covered) / len(covered)
                g = sum(c[1] for c in covered) / len(covered)
                b = sum(c[2] for c in covered) / len(covered)
                U = max(16, min(240, int(-0.168736 * r - 0.331264 * g + 0.500000 * b + 128)))
                V = max(16, min(240, int(0.500000 * r - 0.418688 * g - 0.081312 * b + 128)))
                uv_plane[uv_idx] = V
                uv_plane[uv_idx + 1] = U
    return bytes(y_plane) + bytes(uv_plane)


def render_games_tile(icon: Image.Image, label: str, rim_rgb: tuple[int, int, int]) -> bytes:
    """120x120 rounded card for the native Games carousel."""
    rgba = Image.new("RGBA", (120, 120), (0, 0, 0, 0))
    d = ImageDraw.Draw(rgba)
    d.rounded_rectangle([2, 2, 117, 117], radius=18, fill=(28, 36, 54, 255), outline=(*rim_rgb, 255), width=4)
    d.rounded_rectangle([8, 8, 111, 111], radius=13, fill=(36, 46, 68, 255), outline=(72, 88, 118, 255), width=1)
    icon = icon.resize((74, 74), Image.Resampling.LANCZOS)
    rgba.paste(icon, (23, 13), icon)
    d.text((60, 99), label, fill=(248, 246, 240, 255), anchor="mm", font=load_font(13))
    tile = encode_rgba_to_nv21_keyed(rgba)
    if len(tile) != 21600:
        raise RuntimeError(f"Unexpected Games tile length: {len(tile)}")
    return tile


def games_tiles(assets: Path) -> list[bytes]:
    """Field Dex, Colour Lab and Studio, in carousel order."""
    art = lambda path: Image.open(require_file(assets / path)).convert("RGBA")
    studio = art("menu/shoot.png").resize((256, 256))
    wand = art("menu/magic_wand.png").resize((150, 150), Image.Resampling.LANCZOS)
    studio.alpha_composite(wand, (106, 0))
    return [
        render_games_tile(art("menu/quest.png"), "FIELD DEX", (245, 197, 66)),
        render_games_tile(art("color_lab/monster_red.png"), "COLOUR LAB", (231, 76, 60)),
        render_games_tile(studio, "STUDIO", (46, 204, 113)),
    ]


def decode_nv21_tile_rgb(tile: bytes, w: int = 120, h: int = 120) -> Image.Image:
    y_plane = tile[: w * h]
    vu_plane = tile[w * h :]
    img = Image.new("RGB", (w, h))
    px = img.load()
    for y in range(h):
        for x in range(w):
            Y = y_plane[y * w + x]
            uv_i = (y // 2) * w + (x & ~1)
            V = vu_plane[uv_i]
            U = vu_plane[uv_i + 1]
            r = max(0, min(255, int(Y + 1.402 * (V - 128))))
            g = max(0, min(255, int(Y - 0.344136 * (U - 128) - 0.714136 * (V - 128))))
            b = max(0, min(255, int(Y + 1.772 * (U - 128))))
            px[x, y] = (r, g, b)
    return img


def render_main_menu_aligned(menu_dir: Path) -> Image.Image:
    """Exact stock-measured 2x3 cell centers: x=58,158,258; y=72,178 (no ring clip!)."""
    im = Image.new("RGB", (320, 240), (18, 22, 31))
    d = ImageDraw.Draw(im)
    d.rectangle([0, 0, 320, 20], fill=(28, 34, 48))
    d.text((160, 10), "FIELD CAM", fill=(245, 197, 66), anchor="mm", font=load_font(11))

    cells = [
        (58,  72, "shoot.png",           "CAMERA"),
        (158, 72, "video_camcorder.png", "VIDEO"),
        (258, 72, "album.png",           "GALLERY"),
        (58, 178, "settings.png",        "SETTINGS"),
        (158,178, "arcade.png",          "ARCADE"),
        (258,178, "music.png",           "MUSIC"),
    ]
    font_lbl = load_font(12)
    for cx, cy, fname, label in cells:
        d.rounded_rectangle(
            [cx - 40, cy - 40, cx + 40, cy + 40],
            radius=11,
            fill=(30, 38, 54),
            outline=(68, 82, 106),
            width=2,
        )
        icon = Image.open(require_file(menu_dir / fname)).convert("RGBA").resize(
            (58, 58), Image.Resampling.LANCZOS
        )
        im.paste(icon, (cx - 29, cy - 38), icon)
        d.text((cx, cy + 29), label, fill=(248, 246, 240), anchor="mm", font=font_lbl)
    return im


def render_music_bg(menu_dir: Path) -> Image.Image:
    im = Image.new("RGB", (320, 240), (16, 20, 30))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([14, 14, 305, 225], radius=16, fill=(24, 30, 44), outline=(62, 76, 102), width=2)
    icon = Image.open(require_file(menu_dir / "music.png")).convert("RGBA").resize(
        (84, 84), Image.Resampling.LANCZOS
    )
    im.paste(icon, (118, 42), icon)
    d.text((160, 150), "MUSIC & STORIES", fill=(245, 197, 66), anchor="mm", font=load_font(13))
    return im


def render_settings_bg() -> Image.Image:
    im = Image.new("RGB", (320, 240), (18, 22, 31))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([18, 34, 302, 224], radius=12, fill=(28, 35, 49), outline=(245, 197, 66), width=2)
    for row_y in (82, 130, 178):
        d.line([(28, row_y), (292, row_y)], fill=(52, 64, 86), width=1)
    d.text((160, 18), "SETTINGS", fill=(245, 197, 66), anchor="mm", font=load_font(13))
    return im


def render_games_bg() -> Image.Image:
    im = Image.new("RGB", (320, 240), (18, 22, 31))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([14, 14, 305, 225], radius=16, fill=(24, 30, 44), outline=(56, 70, 96), width=2)
    d.text((160, 32), "ARCADE", fill=(245, 197, 66), anchor="mm", font=load_font(14))
    d.text((34, 126), "<<", fill=(245, 197, 66), anchor="mm", font=load_font(20))
    d.text((286, 126), ">>", fill=(245, 197, 66), anchor="mm", font=load_font(20))
    return im


def render_tetris_bg() -> Image.Image:
    im = Image.new("RGB", (320, 240), (18, 22, 31))
    d = ImageDraw.Draw(im)
    d.rectangle([10, 10, 184, 230], fill=(28, 36, 52), outline=(245, 197, 66), width=2)
    d.rectangle([198, 10, 310, 230], fill=(28, 36, 52), outline=(71, 85, 105), width=2)
    d.text((254, 42), "SCORE", fill=(245, 197, 66), anchor="mm", font=load_font(14))
    d.text((254, 132), "NEXT", fill=(245, 197, 66), anchor="mm", font=load_font(14))
    return im


def render_frame_640(frame_png: Path) -> Image.Image:
    fg = Image.open(require_file(frame_png)).convert("RGBA").resize((640, 480), Image.Resampling.LANCZOS)
    bg = Image.new("RGB", (640, 480), (0, 0, 0))
    bg.paste(fg, (0, 0), fg)
    return bg


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Build verified Tier 1 DestBin.bin for XYX-4M")
    parser.add_argument("--stock", type=Path, default=Path("firmware/dumps/xyx4m_stock_original.bin"))
    parser.add_argument("--menu-dir", type=Path, default=Path("assets/menu"))
    parser.add_argument("--screens-dir", type=Path, default=Path("assets/screens"))
    parser.add_argument("--frames-dir", type=Path, default=Path("assets/frames"))
    parser.add_argument("--sounds-dir", type=Path, default=Path("assets/sounds"))
    parser.add_argument("--slot", action="append", choices=sorted(SLOT_SPECS), help="Patch specific slot(s)")
    parser.add_argument("--all", action="store_true", help="Build the complete theme")
    parser.add_argument("--out", type=Path, default=Path("build/DestBin.bin"))
    parser.add_argument("--preview-dir", type=Path, default=Path("build/xyx4m_tier1_preview"))
    args = parser.parse_args(argv)

    if args.out.resolve() == args.stock.resolve():
        raise RuntimeError("Refusing to overwrite stock firmware backup!")

    stock = require_file(args.stock).read_bytes()
    if len(stock) != 0x400000:
        raise RuntimeError(f"Expected 4,194,304-byte dump, got {len(stock)} bytes")
    actual_prefix_sha = patch_manifest.image_sha256(stock[:0x1E0000])
    if actual_prefix_sha != EXPECTED_PREFIX_SHA256:
        raise RuntimeError(
            f"Firmware prefix [0, 0x1E0000) SHA-256 mismatch: "
            f"{actual_prefix_sha} != {EXPECTED_PREFIX_SHA256}. Wrong board or revision?"
        )

    table_slots = patch_manifest.parse_xyx4m_resource_table(stock)
    selected = list(SLOT_SPECS.keys()) if (args.all or not args.slot) else args.slot
    args.preview_dir.mkdir(parents=True, exist_ok=True)

    ops: list[patch_manifest.PatchOp] = []
    for name in selected:
        idx, kind, w, h = SLOT_SPECS[name]
        off, slot_sz = table_slots[idx]
        if kind == "jpg":
            studio_frames = [
                "01_polaroid.png",
                "02_field_journal.png",
                "03_botanical.png",
                "04_space_visor.png",
                "05_comic_strip.png",
            ]
            if name.startswith("frame_"):
                fnum = int(name.split("_")[1]) - 1
                img_obj = render_frame_640(args.frames_dir / studio_frames[fnum])
            else:
                img_map = {
                    "boot_splash": lambda: Image.open(require_file(args.screens_dir / "boot_splash.png")).convert("RGB"),
                    "usb_screen":  lambda: Image.open(require_file(args.screens_dir / "usb_connected.png")).convert("RGB"),
                    "battery_low": lambda: Image.open(require_file(args.screens_dir / "battery_low.png")).convert("RGB"),
                    "main_menu":   lambda: render_main_menu_aligned(args.menu_dir),
                    "music_bg":    lambda: render_music_bg(args.menu_dir),
                    "settings_bg": render_settings_bg,
                    "games_bg":    render_games_bg,
                    "tetris_bg":   render_tetris_bg,
                }
                img_obj = img_map[name]()
            payload = encode_baseline_420(img_obj, w, h, slot_sz)
            (args.preview_dir / f"{name}.jpg").write_bytes(payload)
        elif kind == "indexed":
            pal, length = table_slots[51]
            palette = stock[pal:pal+length]
            payload = xyx_icons.restyle(stock[off:off+slot_sz], palette)
            xyx_icons.preview(payload, palette).save(args.preview_dir / "status_icons.png")
        elif kind == "nv21":
            payload, ring_preview = encode_nv21_gold_focus_ring()
            if len(payload) != slot_sz:
                raise RuntimeError(f"NV21 size mismatch: {len(payload)} != {slot_sz}")
            ring_preview.save(args.preview_dir / "focus_ring_overlay.png")
        elif kind == "wav":
            wav_map = {
                "shutter_wav": "shutter_soft.wav",
                "beep_33":     "tick_wood.wav",
                "beep_44":     "tick_wood.wav",
                "beep_45":     "tick_wood.wav",
                "beep_46":     "discovery_marimba.wav",
                "beep_47":     "film_wind.wav",
                "beep_48":     "shutter_soft.wav",
            }
            src_wav = require_file(args.sounds_dir / wav_map[name]).read_bytes()
            stock_rate = struct.unpack_from("<I", stock, off + 24)[0]
            payload = resample_wav_to_slot(src_wav, stock_rate, slot_sz)
            if payload[:4] != b"RIFF" or payload[8:12] != b"WAVE":
                raise RuntimeError("Invalid WAV header")
            if len(payload) > slot_sz:
                raise RuntimeError(f"WAV exceeds slot ({len(payload)} > {slot_sz})")
        else:
            raise RuntimeError(f"Unknown slot kind: {kind}")

        ops.append(
            patch_manifest.PatchOp(
                name=name,
                offset=off,
                expected_old=stock[off : off + 16],
                new_bytes=payload,
                slot_size=slot_sz,
            )
        )
        print(f"Prepared {name:12s} [{idx:02d}] @ 0x{off:06x}: {len(payload):5d} / {slot_sz:5d} B")

    out = patch_manifest.apply_patches(
        stock,
        ops,
        protected_ranges=patch_manifest.XYX4M_ASSET_ONLY_PROTECTED_RANGES,
        allow_multi=(len(ops) > 1),
        recalc_header_checksum=False,
    )

    if bytes(out[:0x070BE0]) != stock[:0x070BE0]:
        raise RuntimeError("SAFETY VIOLATION: header, code, or resource table modified!")
    if bytes(out[0x1E0000:]) != stock[0x1E0000:]:
        raise RuntimeError("SAFETY VIOLATION: internal photo store modified!")

    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(bytes(out))
    print(f"\nVerified Tier 1 DestBin.bin -> {args.out} ({len(out):,} B, sha256={patch_manifest.image_sha256(out)[:16]}...)")
    print("PRIVACY WARNING: This 4 MiB image includes your camera's internal photo store (0x1E0000+).")
    print("Keep DestBin.bin private and NEVER upload or share it. Charge battery fully before flashing.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
