#!/usr/bin/env python3
"""Read-only hardware & SD-card probe for AX329x / HX3302B kids' cameras.

Zero writes, zero USB driver detach, zero sudo required.
Detects connected USB VID:PIDs, matches them against boards/*.json,
inspects mounted FAT32 SD volumes (PHOTO/, VIDEO/, MP3/, VIDEO.LST),
checks for fake JPEG megapixel upscaling, and warns if an updater
filename (DestBin.bin / Xly100s.bin) is sitting on the card.
"""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import platform
import re
import struct
import subprocess
import sys

KNOWN_USB_IDS = {
    (0x1908, 0x3283): ("AX329x / BuildWin MSC+UVC", "video050_loader"),
    (0x0219, 0x3280): ("AX329x / KC02 MSC+UVC", "video050_loader_or_0xCD"),
    (0x1908, 0x3319): ("BuildWin Video050Loader (Factory Loader)", "loader_active"),
    (0x1908, 0x3282): ("AX329x Webcam-Only (no MSC)", "switch_to_usb_sd_mode"),
    (0x349C, 0x3301): ("HX3302B X9S MSC+UVC", "vendor_0xCC_or_spi"),
}

DANGEROUS_UPDATER_NAMES = {
    "destbin.bin",
    "xly100s.bin",
    "hx330x_sdk.bin",
    "gp_cardvr_upgrade.bin",
}


def parse_jpeg_dimensions(path: Path) -> tuple[int, int] | None:
    """Parse JPEG SOF0/SOF2 dimensions without external dependencies."""
    try:
        data = path.read_bytes()
    except OSError:
        return None
    if len(data) < 4 or data[0:2] != b"\xFF\xD8":
        return None
    i = 2
    while i + 4 <= len(data):
        if data[i] != 0xFF:
            i += 1
            continue
        while i < len(data) and data[i] == 0xFF:
            i += 1
        if i >= len(data):
            break
        marker = data[i]
        i += 1
        if marker in (0xD8, 0xD9, 0x01) or (0xD0 <= marker <= 0xD7):
            continue
        if i + 2 > len(data):
            break
        seg_len = struct.unpack(">H", data[i : i + 2])[0]
        if seg_len < 2 or i + seg_len > len(data):
            break
        if marker in (0xC0, 0xC1, 0xC2):
            if i + 7 <= len(data):
                h, w = struct.unpack(">HH", data[i + 3 : i + 7])
                return (w, h)
        i += seg_len
    return None


def parse_video_lst(data: bytes) -> list[dict]:
    """Decode AX329x VIDEO.LST (8-byte records: u32be type, u32le index)."""
    entries: list[dict] = []
    for offset in range(0, len(data) - 7, 8):
        rec = data[offset : offset + 8]
        if rec == b"\xFF" * 8:
            break
        kind_code = struct.unpack(">I", rec[0:4])[0]
        index = struct.unpack("<I", rec[4:8])[0]
        kind = {0x44: "PHOTO", 0x43: "VIDEO"}.get(kind_code, f"0x{kind_code:08x}")
        entries.append({"kind": kind, "index": index})
    return entries


def detect_usb_macos() -> list[dict]:
    """Read USB VID:PID & product strings via ioreg (read-only, no sudo)."""
    try:
        proc = subprocess.run(
            ["ioreg", "-p", "IOUSB", "-l", "-w", "0"],
            capture_output=True,
            text=True,
            check=False,
        )
    except OSError:
        return []
    found: list[dict] = []
    seen: set[tuple[int, int]] = set()
    cur: dict[str, str] = {}
    def flush(node: dict[str, str]) -> None:
        if "idVendor" in node and "idProduct" in node:
            vid = int(node["idVendor"])
            pid = int(node["idProduct"])
            if (vid, pid) in KNOWN_USB_IDS and (vid, pid) not in seen:
                seen.add((vid, pid))
                family, dump_route = KNOWN_USB_IDS[(vid, pid)]
                found.append(
                    {
                        "vid": f"0x{vid:04x}",
                        "pid": f"0x{pid:04x}",
                        "product": node.get("USB Product Name", ""),
                        "vendor": node.get("USB Vendor Name", ""),
                        "family": family,
                        "recommended_dump_route": dump_route,
                    }
                )

    for line in proc.stdout.splitlines():
        if "+-o " in line:
            flush(cur)
            cur = {}
            continue
        m = re.search(r'"(idVendor|idProduct|USB Product Name|USB Vendor Name)" = (.*)', line)
        if m:
            cur[m.group(1)] = m.group(2).strip().strip('"')
    flush(cur)
    return found


def find_sd_volume(explicit_path: str | None) -> Path | None:
    if explicit_path:
        p = Path(explicit_path)
        return p if p.is_dir() else None
    candidates = [Path("/Volumes/NO NAME")]
    volumes = Path("/Volumes")
    if volumes.is_dir():
        for entry in sorted(volumes.iterdir()):
            if entry not in candidates and entry.is_dir():
                if (entry / "PHOTO").is_dir() and (entry / "VIDEO").is_dir():
                    candidates.append(entry)
    for cand in candidates:
        if cand.is_dir() and ((cand / "PHOTO").is_dir() or (cand / "VIDEO.LST").is_file()):
            return cand
    return None


def inspect_sd(volume: Path) -> dict:
    report: dict = {
        "volume": str(volume),
        "has_mp3_dir": (volume / "MP3").is_dir(),
        "has_explorer_dir": (volume / "EXPLORER").is_dir(),
        "dangerous_updater_files": [],
        "photos": [],
        "video_count": 0,
        "video_lst_entries": [],
        "upscale_detected": False,
    }
    try:
        for child in volume.iterdir():
            if child.is_file() and child.name.lower() in DANGEROUS_UPDATER_NAMES:
                report["dangerous_updater_files"].append(child.name)
    except OSError:
        pass

    photo_dir = volume / "PHOTO"
    if photo_dir.is_dir():
        for jpg in sorted(photo_dir.glob("*.JPG"))[:10]:
            dims = parse_jpeg_dimensions(jpg)
            size = jpg.stat().st_size
            upscaled = bool(dims and (dims[0] > 640 or dims[1] > 480))
            if upscaled:
                report["upscale_detected"] = True
            report["photos"].append(
                {
                    "name": jpg.name,
                    "bytes": size,
                    "dimensions": list(dims) if dims else None,
                    "likely_upscaled_from_vga": upscaled,
                }
            )

    video_dir = volume / "VIDEO"
    if video_dir.is_dir():
        report["video_count"] = len(list(video_dir.glob("*.AVI")))

    video_lst = volume / "VIDEO.LST"
    if video_lst.is_file():
        report["video_lst_entries"] = parse_video_lst(video_lst.read_bytes())

    return report


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Read-only FieldCam hardware & SD probe")
    parser.add_argument("--sd", help="Explicit SD volume mount path (default: auto-detect)")
    parser.add_argument("--json", action="store_true", help="Emit machine-readable JSON")
    args = parser.parse_args(argv)

    usb_devices = detect_usb_macos() if platform.system() == "Darwin" else []
    sd_vol = find_sd_volume(args.sd)
    sd_report = inspect_sd(sd_vol) if sd_vol else None

    result = {
        "host_os": platform.system(),
        "usb_devices": usb_devices,
        "sd_card": sd_report,
    }

    if args.json:
        print(json.dumps(result, indent=2))
        return 0

    print("=== FieldCam CFW — Read-Only Hardware Probe ===")
    if usb_devices:
        for dev in usb_devices:
            print(
                f"USB: {dev['vid']}:{dev['pid']} ({dev['vendor']} / {dev['product']})\n"
                f"     Family: {dev['family']}\n"
                f"     Recommended dump route: {dev['recommended_dump_route']}"
            )
    else:
        print("USB: No supported AX329x/HX3302B camera detected (check power & USB data cable).")

    if sd_report:
        print(f"SD : {sd_report['volume']}")
        print(
            f"     Photos sampled: {len(sd_report['photos'])}, Videos: {sd_report['video_count']}, "
            f"MP3/: {'yes' if sd_report['has_mp3_dir'] else 'no'}, "
            f"VIDEO.LST entries: {len(sd_report['video_lst_entries'])}"
        )
        for p in sd_report["photos"][:3]:
            dims = f"{p['dimensions'][0]}x{p['dimensions'][1]}" if p["dimensions"] else "unknown"
            flag = " [FAKE UPSCALE vs VGA]" if p["likely_upscaled_from_vga"] else ""
            print(f"     - {p['name']}: {dims}, {p['bytes']} bytes{flag}")
        if sd_report["dangerous_updater_files"]:
            print(
                f"     WARNING: Updater file present on SD card: "
                f"{', '.join(sd_report['dangerous_updater_files'])} — remove before USB dumping!"
            )
    else:
        print("SD : No camera SD card mounted.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
