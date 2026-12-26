#!/usr/bin/env python3
"""Export camera Favourite (♥) photos with standard XMP Rating=5 metadata.

Reads /EXPLORER/FAVS.TXT or legacy FAVORITES.TXT (one relative photo path/name per line) from the
SD card (100% read-only on SD!), copies matched JPEGs to --out-dir, and injects
a standard Adobe XMP APP1 packet (`xmp:Rating="5"`, `xmp:Label="Favourite"`) for
readers that support ratings. Video favourites are copied unchanged.
"""

from __future__ import annotations

import argparse
from pathlib import Path
import shutil
import struct

XMP_HEADER = b"http://ns.adobe.com/xap/1.0/\x00"
XMP_PACKET = (
    b'<?xpacket begin="\xef\xbb\xbf" id="W5M0MpCehiHzreSzNTczkc9d"?>'
    b'<x:xmpmeta xmlns:x="adobe:ns:meta/">'
    b'<rdf:RDF xmlns:rdf="http://www.w3.org/1999/02/22-rdf-syntax-ns#">'
    b'<rdf:Description rdf:about="" '
    b'xmlns:xmp="http://ns.adobe.com/xap/1.0/" '
    b'xmp:Rating="5" xmp:Label="Favourite"/>'
    b'</rdf:RDF></x:xmpmeta>'
    b'<?xpacket end="w"?>'
)


def inject_xmp_favourite(jpeg_bytes: bytes) -> bytes:
    """Insert an XMP APP1 segment right after JPEG SOI (0xFFD8)."""
    if len(jpeg_bytes) < 4 or jpeg_bytes[:2] != b"\xFF\xD8":
        raise ValueError("Not a valid JPEG file")
    payload = XMP_HEADER + XMP_PACKET
    app1 = b"\xFF\xE1" + struct.pack(">H", len(payload) + 2) + payload
    return jpeg_bytes[:2] + app1 + jpeg_bytes[2:]


def parse_favorites_txt(path: Path) -> list[str]:
    if not path.is_file():
        return []
    out: list[str] = []
    for raw in path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw.strip().replace("\\", "/")
        if not line or line.startswith("#") or ".." in line or line.startswith("/"):
            continue
        out.append(line)
    return out


def sync_favorites(sd_root: Path, out_dir: Path) -> list[Path]:
    sd_root = sd_root.resolve(strict=True)
    out_dir = out_dir.resolve()
    if out_dir == sd_root or sd_root in out_dir.parents:
        raise ValueError("Choose an output folder outside the SD card")
    folder = sd_root / "EXPLORER"
    if folder.is_symlink():
        raise ValueError("Linked EXPLORER folder")
    for file in ("FAVS.TXT", "FAVS.BAK", "FAVORITES.TXT"):
        path = folder / file
        if path.is_symlink() or not path.is_file():
            continue
        if file != "FAVORITES.TXT":
            data = path.read_bytes()
            if not data.endswith(b"#\n") or len(data) % 19 != 2:
                continue
        favs = parse_favorites_txt(path)
        break
    else:
        return []
    out_dir.mkdir(parents=True, exist_ok=True)
    exported: list[Path] = []

    for rel in favs:
        candidates = [
            sd_root / rel,
            sd_root / "PHOTO" / rel,
            sd_root / "QUESTS" / rel,
        ]
        src = next((p for p in candidates if p.is_file() and not p.is_symlink()), None)
        if src is None or sd_root not in src.resolve().parents or src.suffix.lower() not in (".jpg", ".jpeg", ".avi"):
            continue
        dst = out_dir / src.name
        if dst.is_symlink() or (dst.exists() and dst.stat().st_nlink > 1):
            raise ValueError("Refusing linked export destination")
        if src.suffix.lower() == ".avi":
            shutil.copyfile(src, dst)
        else:
            dst.write_bytes(inject_xmp_favourite(src.read_bytes()))
        exported.append(dst)
    return exported


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Export Favourite photos with XMP Rating=5 metadata")
    parser.add_argument("--sd", type=Path, required=True, help="Mounted SD card root (read-only)")
    parser.add_argument("--out-dir", type=Path, required=True, help="Host export directory")
    args = parser.parse_args(argv)
    exported = sync_favorites(args.sd, args.out_dir)
    print(f"Exported {len(exported)} favourite media file(s) -> {args.out_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
