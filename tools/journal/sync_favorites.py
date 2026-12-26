#!/usr/bin/env python3
"""Export camera Favourite (♥) photos with standard XMP Rating=5 metadata.

Reads /EXPLORER/FAVORITES.TXT (one relative photo path/name per line) from the
SD card (100% read-only on SD!), copies matched JPEGs to --out-dir, and injects
a standard Adobe XMP APP1 packet (`xmp:Rating="5"`, `xmp:Label="Favourite"`) so
Apple Photos, Immich, Lightroom, Digikam, and Google Photos recognize them
natively as Favourited / 5-star photos. Pure Python 3 stdlib.
"""

from __future__ import annotations

import argparse
from pathlib import Path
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
    favs = parse_favorites_txt(sd_root / "EXPLORER" / "FAVORITES.TXT")
    out_dir.mkdir(parents=True, exist_ok=True)
    exported: list[Path] = []

    for rel in favs:
        candidates = [
            sd_root / rel,
            sd_root / "PHOTO" / rel,
            sd_root / "QUESTS" / rel,
        ]
        src = next((p for p in candidates if p.is_file() and not p.is_symlink()), None)
        if src is None:
            continue
        tagged = inject_xmp_favourite(src.read_bytes())
        dst = out_dir / src.name
        dst.write_bytes(tagged)
        exported.append(dst)
    return exported


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Export Favourite photos with XMP Rating=5 metadata")
    parser.add_argument("--sd", type=Path, required=True, help="Mounted SD card root (read-only)")
    parser.add_argument("--out-dir", type=Path, required=True, help="Host export directory")
    args = parser.parse_args(argv)
    exported = sync_favorites(args.sd, args.out_dir)
    print(f"Exported {len(exported)} XMP-rated Favourite photo(s) -> {args.out_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
