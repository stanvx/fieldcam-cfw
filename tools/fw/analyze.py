#!/usr/bin/env python3
"""Analyzer for 4 MiB AX329x / HX3302B SPI NOR firmware dumps.

Validates BLDR / 0x55AA / SFAT headers, computes 512-byte boot checksum,
locates SD updater filenames, SFAT asset tables, and GalaxyCore GC0310
sensor signatures / candidate I2C init sequences.
"""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import struct

UPDATER_CANDIDATES = (
    b"DestBin.bin",
    b"Xly100s.bin",
    b"hx330x_sdk.bin",
    b"SELFTEST.bin",
    b"exmend.bin",
)

SENSOR_STRINGS = (
    b"GC0310",
    b"gc0310",
    b"0310",
    b"BF20A1",
    b"H63P",
    b"3030",
)


def parse_header(data: bytes) -> dict:
    if len(data) < 0x400:
        raise ValueError(f"Firmware image too small ({len(data)} bytes)")
    bldr_magic = data[0x04:0x08]
    boot_sig = struct.unpack("<H", data[0x1FE:0x200])[0]
    marker_30 = struct.unpack("<I", data[0x30:0x34])[0]
    marker_34 = struct.unpack("<I", data[0x34:0x38])[0]
    sfat_magic = data[0x304:0x308]
    header_sum = sum(data[0:512]) % 256
    return {
        "size_bytes": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "bldr_magic_ok": bldr_magic == b"BLDR",
        "boot_sig_55aa_ok": boot_sig == 0xAA55 or data[0x1FE:0x200] == b"\x55\xAA",
        "validity_markers_ok": (marker_30 == 0x01234567 and marker_34 == 0x01234567),
        "sfat_magic_ok": sfat_magic == b"SFAT",
        "header_sum_mod256": header_sum,
        "header_checksum_byte": data[0x0C],
    }


def find_string_hits(data: bytes, needles: tuple[bytes, ...]) -> dict[str, list[str]]:
    hits: dict[str, list[str]] = {}
    for needle in needles:
        offsets: list[str] = []
        # ASCII search
        start = 0
        while True:
            idx = data.find(needle, start)
            if idx == -1:
                break
            offsets.append(f"0x{idx:06x}")
            start = idx + 1
            if len(offsets) >= 8:
                break
        # UTF-16LE search (v2 AX329x builds store DestBin.bin in UTF-16LE)
        utf16 = needle.decode("ascii").encode("utf-16le")
        start = 0
        while True:
            idx = data.find(utf16, start)
            if idx == -1:
                break
            offsets.append(f"0x{idx:06x}(utf16)")
            start = idx + 2
            if len(offsets) >= 12:
                break
        if offsets:
            hits[needle.decode("ascii")] = offsets
    return hits


def scan_gc0310_init_candidates(data: bytes) -> list[str]:
    """Scan for pair-aligned GC0310 I2C init tables (FE F0 reset + page switches).

    Matches both classic (FE 00/01/02) and XYX-4M GC0310 tables (FE F0 reset
    followed by pages 00, 01, 03 and FF FF terminator).
    """
    candidates: list[str] = []
    idx = 0
    while True:
        pos = data.find(b"\xFE\xF0", idx)
        if pos == -1:
            break
        window = data[pos : pos + 768]
        if b"\xFE\x00" in window and b"\xFE\x01" in window and (b"\xFF\xFF" in window or b"\xFE\x03" in window):
            candidates.append(f"0x{pos:06x}")
            idx = pos + 512
            if len(candidates) >= 10:
                break
        else:
            idx = pos + 2
    if not candidates:
        idx = 0
        while True:
            pos = data.find(b"\xFE\x00", idx)
            if pos == -1:
                break
            window = data[pos : pos + 512]
            if b"\xFE\x01" in window and b"\xFE\x02" in window:
                candidates.append(f"0x{pos:06x}")
                idx = pos + 512
                if len(candidates) >= 10:
                    break
            else:
                idx = pos + 2
    return candidates


def analyze_firmware(data: bytes) -> dict:
    return {
        "header": parse_header(data),
        "updater_strings": find_string_hits(data, UPDATER_CANDIDATES),
        "sensor_strings": find_string_hits(data, SENSOR_STRINGS),
        "gc0310_i2c_table_candidates": scan_gc0310_init_candidates(data),
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Analyze a 4 MiB AX329x/HX3302B firmware dump")
    parser.add_argument("dump", type=Path, help="Path to 4 MiB firmware dump (.bin)")
    parser.add_argument("--json", action="store_true", help="Emit JSON output")
    args = parser.parse_args(argv)

    data = args.dump.read_bytes()
    report = analyze_firmware(data)

    if args.json:
        print(json.dumps(report, indent=2))
        return 0

    h = report["header"]
    print(f"=== Firmware Analysis: {args.dump.name} ===")
    print(f"Size      : {h['size_bytes']:,} bytes")
    print(f"SHA-256   : {h['sha256']}")
    print(
        f"Markers   : BLDR={h['bldr_magic_ok']} 55AA={h['boot_sig_55aa_ok']} "
        f"01234567={h['validity_markers_ok']} SFAT={h['sfat_magic_ok']} "
        f"hdr_sum={h['header_sum_mod256']}"
    )
    print(f"Updaters  : {report['updater_strings'] or 'none found'}")
    print(f"Sensors   : {report['sensor_strings'] or 'none found'}")
    print(f"GC0310 I2C: {report['gc0310_i2c_table_candidates'] or 'none found'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
