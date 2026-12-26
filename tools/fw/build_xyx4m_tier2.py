#!/usr/bin/env python3
"""Build FieldCam CFW Tier 2 for XYX-4M: camera on power-up and an eight-tile native Games carousel.

Every changed instruction is listed in code_patches() with the stock word it replaces. The SD updater
runs before any of them, so a stock DestBin.bin on the card can still restore the camera.
"""
from __future__ import annotations

import argparse
import hashlib
import struct
import sys
from pathlib import Path

import build_xyx4m_tier1 as art
import patch_manifest

ROOT = Path(__file__).resolve().parents[2]
RAM_BASE = 0x02000000
FILE_BASE = 0x2200
HOST_RAM = 0x02047580
HOST_LEN = 0x02047C5C - HOST_RAM  # one stock function with no caller
TILE_COUNT = 8
TILE_BYTES = 120 * 120 * 3 // 2
TAIL_SLOTS = (0, 30, 56)          # music, games and settings backgrounds

SETTINGS_SECTOR_FILE = 0x1E0000
SETTINGS_VIDEO_OPT = 14
SETTINGS_PHOTO_OPT = 26
VAL_VIDEO_VGA = 0x81000095        # 640x480
VAL_PHOTO_1M = 0x810000A2         # 1280x960

PROTECTED_RANGES = [
    (0x000000, 0x0026E4, "boot header, start-up and board init"),
    (0x017434, 0x017854, "SD updater"),
    (0x017E28, 0x01B3D4, "original game code and game mode"),
    (0x05E248, 0x05E25C, "stock game table"),
    (0x06E838, 0x06E8A8, "native main menu and input callbacks"),
    (0x070A00, 0x070BE0, "resource table"),
    (0x113B17, 0x12E0F7, "stock Games tiles"),
    (0x1E0200, 0x400000, "internal photo store"),
]


def at(ram: int) -> int:
    return (ram & 0xFFFFFF) + FILE_BASE


def movhi(rd, value): return 0x18000000 | rd << 21 | value >> 16
def ori(rd, ra, value): return 0xA8000000 | rd << 21 | ra << 16 | value & 0xFFFF
def branch(op, pc, target): return op << 26 | ((target & 0xFFFFFF) - (pc & 0xFFFFFF)) >> 2 & 0x03FFFFFF


J, JAL, BF = 0, 1, 4


def code_patches(sym: dict[str, int]) -> list[tuple[int, int, int]]:
    """(RAM offset, stock word, new word)."""
    out = [
        (0x004E4, 0x9C600006, 0x9C600003),  # first mode: main menu -> camera
        (0x03224, 0xA8A30097, 0xA8A30095),  # factory default video: 640x480
        (0x0324C, 0xA8E300A0, 0xA8E300A2),  # factory default photo: 1280x960
    ]

    def immediate(pc, stock, value):
        out.append((pc, stock, stock & 0xFFFF0000 | value & 0xFFFF))

    # Tile pointers move from five words of .bss to our eight.
    tiles = sym["fc_tiles"]
    for hi, lo, reg in [(0x19350, 0x19358, 7), (0x19450, 0x19458, 3), (0x194C0, 0x194C8, 11),
                        (0x19558, 0x19564, 11), (0x196E4, 0x196E8, 3)]:
        out += [(hi, movhi(reg, 0x02070000), movhi(reg, tiles)), (lo, ori(reg, reg, 0x2804), ori(reg, reg, tiles))]
    last = TILE_COUNT - 1
    immediate(0x19428, 0xBC4B0003, last - 1)           # slide right: wrap after the last tile
    immediate(0x19440, 0x9C400004, last)               # slide left: wrap to the last tile
    immediate(0x1970C, 0xBC220014, 4 * TILE_COUNT)     # leave: free every tile
    immediate(0x19C14, 0x9C400004, last)               # Left key
    immediate(0x19CC8, 0xBC440003, last - 1)           # Right key
    # Slide: load the incoming tile. The stock reload path is replaced.
    out += [(0x1946C, movhi(3, 0x02070000), ori(3, 2, 0)),
            (0x19470, movhi(4, 0x02070000), branch(JAL, 0x19470, sym["fc_tile_load"])),
            (0x19474, ori(3, 3, 0x2802), branch(J, 0x19474, 0x194C0))]
    # Enter: two tiles, or the stock out-of-memory exit.
    out += [(0x1984C, 0x9C60001F, branch(JAL, 0x1984C, sym["fc_tiles_enter"])),
            (0x19850, branch(JAL, 0x19850, 0x181EC), 0xBC0B0000),
            (0x19854, movhi(3, 0x02070000), branch(BF, 0x19854, 0x199C4)),
            (0x19858, 0xBC0B0000, branch(J, 0x19858, 0x19888))]
    # OK: copy eight functions to the stack, then let fc_launch apply the games lock.
    immediate(0x19B44, 0x9C21FFDC, -48)
    immediate(0x19B58, 0x9CA00014, 4 * TILE_COUNT)
    immediate(0x19BAC, 0x9C210024, 48)
    games = sym["fc_games"]
    out += [(0x19B48, movhi(4, 0x02050000), movhi(4, games)), (0x19B54, ori(4, 4, 0xC048), ori(4, 4, games)),
            (0x19BA8, branch(JAL, 0x19BA8, 0x06C28), branch(JAL, 0x19BA8, sym["fc_launch"]))]
    return out


def patch_settings_sector(out: bytearray) -> None:
    """Update the persisted 512-byte settings sector and its checksum."""
    words = list(struct.unpack_from("<128I", out, SETTINGS_SECTOR_FILE))
    total = lambda: sum(words[:127]) & 0xFFFFFFFF or 0xAA55AA55
    if words[127] != total():
        sys.exit(f"Unexpected settings checksum: {words[127]:#010x} != {total():#010x}")
    words[SETTINGS_VIDEO_OPT] = VAL_VIDEO_VGA
    words[SETTINGS_PHOTO_OPT] = VAL_PHOTO_1M
    words[127] = total()
    struct.pack_into("<128I", out, SETTINGS_SECTOR_FILE, *words)


def read_symbols(path: Path) -> dict[str, int]:
    return {name: int(value, 16) for value, _, name in (l.split() for l in path.read_text().splitlines())}


def tile_offsets(host: bytes, sym: dict[str, int], image: bytes) -> list[int]:
    """Read the resident code's own table and prove each new tile lands after a picture ends."""
    offsets = struct.unpack_from(f"<{TILE_COUNT}I", host, sym["fc_tile_flash"] - HOST_RAM)
    table = patch_manifest.parse_xyx4m_resource_table(image)
    for offset, slot in zip(offsets, TAIL_SLOTS):
        start, size = table[slot]
        end = image.find(b"\xff\xd9", start) + 2
        if not start < end <= offset or offset + TILE_BYTES != start + size:
            sys.exit(f"Tile at {offset:#x} does not fit the tail of slot {slot} (picture ends {end:#x})")
    stock = table[31][0]
    if list(offsets[3:]) != [stock + i * TILE_BYTES for i in range(5)]:
        sys.exit("Stock tile offsets do not match resource slot 31")
    return list(offsets[:3])


def apply(base: bytes, host: bytes, sym: dict[str, int], tiles: list[bytes]) -> bytes:
    if len(base) != 0x400000 or len(host) > HOST_LEN:
        sys.exit("Unexpected image or resident code size")
    out = bytearray(base)
    out[at(HOST_RAM) : at(HOST_RAM) + len(host)] = host
    for ram, stock, new in code_patches(sym):
        actual = struct.unpack_from("<I", base, at(ram))[0]
        if actual != stock:
            sys.exit(f"Unexpected word at {ram:#07x}: {actual:#010x}, expected {stock:#010x}")
        struct.pack_into("<I", out, at(ram), new)
    for offset, tile in zip(tile_offsets(host, sym, base), tiles, strict=True):
        out[offset : offset + TILE_BYTES] = tile
    patch_settings_sector(out)
    for lo, hi, what in PROTECTED_RANGES:
        if out[lo:hi] != base[lo:hi]:
            sys.exit(f"Refusing to change protected range [{lo:#x}, {hi:#x}): {what}")
    return bytes(out)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tier1", type=Path, required=True, help="Path to tier1_base.bin")
    parser.add_argument("--host-bin", type=Path, required=True)
    parser.add_argument("--host-syms", type=Path, required=True, help="nm output for host.elf")
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()

    tiles = art.games_tiles(ROOT / "assets")
    host = args.host_bin.read_bytes()
    image = apply(args.tier1.read_bytes(), host, read_symbols(args.host_syms), tiles)
    args.out.write_bytes(image)

    sheet = art.Image.new("RGB", (120 * TILE_COUNT, 120))
    stock = image[0x113B17 : 0x113B17 + 5 * TILE_BYTES]
    for i, tile in enumerate(tiles + [stock[k * TILE_BYTES :][:TILE_BYTES] for k in range(5)]):
        sheet.paste(art.decode_nv21_tile_rgb(tile), (120 * i, 0))
    sheet.save(args.out.parent / "xyx4m_tier1_preview/games_carousel.png")
    print(f"Tier 2 image: {args.out}, SHA-256 {hashlib.sha256(image).hexdigest()}")
    print(f"  resident code {len(host)} / {HOST_LEN} B, {TILE_COUNT} Games tiles, camera on power-up")
    print("  PRIVATE: contains this camera's internal photos. Never share or upload it.")


if __name__ == "__main__":
    main()
