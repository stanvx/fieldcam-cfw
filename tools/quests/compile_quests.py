#!/usr/bin/env python3
"""Validate and compile Field Dex and classic packs into /EXPLORER/QUESTS.TXT & QUESTS.BIN.

Enforces emerging-reader (age ~7) constraints:
  - Exactly 5 targets per quest pack (matches 5-star HUD & 2x3 Trophy Grid)
  - Short uppercase sight-word label (1..9 ASCII chars)
  - Stable card IDs from the artwork filenames, classic sprites from ASSETS.PAK
  - Valid 6-hex-digit RGB swatch
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import struct

HEX_RE = re.compile(r"^[0-9A-Fa-f]{6}$")


def read_pak_sprite_ids(pak_path: Path) -> set[int]:
    data = pak_path.read_bytes()
    magic, _ver, count, _pal_off, dir_off = struct.unpack_from("<4sHHII", data, 0)
    if magic != b"WPAK":
        raise ValueError(f"Invalid ASSETS.PAK magic: {magic!r}")
    ids: set[int] = set()
    for i in range(count):
        sid = struct.unpack_from("<H", data, dir_off + i * 24)[0]
        ids.add(sid)
    return ids


def parse_pack_file(path: Path, valid_sprite_ids: set[int]) -> tuple[str, list[dict]]:
    pack_name: str | None = None
    items: list[dict] = []
    for lineno, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("[") and line.endswith("]"):
            pack_name = line[1:-1].strip().upper()
            if not re.fullmatch("[A-Z0-9 ]{1,11}", pack_name):
                raise ValueError(f"{path.name}:{lineno}: invalid pack name {pack_name!r}")
            continue
        parts = [p.strip() for p in line.split(",", 3)]
        if len(parts) < 3:
            raise ValueError(f"{path.name}:{lineno}: expected ID,LABEL,HEX[,HINT]")
        sid = int(parts[0])
        label = parts[1].upper()
        swatch = parts[2].upper()
        hint = parts[3] if len(parts) > 3 else ""

        if sid not in valid_sprite_ids:
            raise ValueError(f"{path.name}:{lineno}: sprite ID {sid} not in ASSETS.PAK")
        if not (1 <= len(label) <= 9) or not label.isascii():
            raise ValueError(
                f"{path.name}:{lineno}: emerging-reader label {label!r} must be 1..9 ASCII chars"
            )
        if not HEX_RE.match(swatch):
            raise ValueError(f"{path.name}:{lineno}: invalid hex swatch {swatch!r}")

        items.append({"sprite_id": sid, "label": label, "swatch": swatch, "hint": hint})

    if not pack_name:
        raise ValueError(f"{path.name}: missing [PACK_NAME] header")
    if len(items) != 5:
        raise ValueError(
            f"{path.name}: pack [{pack_name}] has {len(items)} items; must have exactly 5"
        )
    return pack_name, items


def field_dex(catalog: Path, cards: Path) -> list[tuple[str, list[dict]]]:
    artwork = {}
    ids = set()
    for p in cards.glob("*.png"):
        number, name = p.stem.split("_", 1)
        sid = int(number)
        if not 1 <= sid <= 144 or sid in ids or name in artwork:
            raise ValueError(f"Invalid or duplicate Field Dex card: {p}")
        artwork[name] = sid
        ids.add(sid)

    packs = []
    used = set()
    for habitat in json.loads(catalog.read_text())["habitats"]:
        name, labels = habitat["id"], habitat["items"]
        if len(labels) != 10 or not re.fullmatch("[A-Z]{1,9}", name):
            raise ValueError(f"Invalid habitat: {name}")
        items = []
        for word in labels:
            if word in used or word not in artwork or not re.fullmatch("[A-Z]{1,9}", word):
                raise ValueError(f"Missing, duplicate or invalid Field Dex card: {word}")
            used.add(word)
            items.append(dict(sprite_id=artwork[word], label=word, swatch="F5C542"))
        packs.extend([(name + " 1", items[:5]), (name + " 2", items[5:])])
    if len(used) != 120:
        raise ValueError("Expected 12 habitats of ten unique cards")
    return packs


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Compile FieldCam quest packs")
    parser.add_argument("--header-out", type=Path)
    parser.add_argument("--catalog", type=Path)
    parser.add_argument("--cards-dir", type=Path, default=Path("assets/cards"))
    parser.add_argument("--packs-dir", type=Path, required=True)
    parser.add_argument("--pak", type=Path, required=True)
    parser.add_argument("--txt-out", type=Path, required=True)
    parser.add_argument("--bin-out", type=Path, required=True)
    args = parser.parse_args(argv)

    valid_ids = read_pak_sprite_ids(args.pak)
    packs: list[tuple[str, list[dict]]] = []
    for pack_file in sorted(args.packs_dir.glob("*.txt")):
        packs.append(parse_pack_file(pack_file, valid_ids))

    if not packs:
        raise RuntimeError(f"No .txt quest packs found in {args.packs_dir}")

    if args.catalog:
        for _, items in packs:
            for it in items:
                if not (args.cards_dir / f"{it['sprite_id']:02}_{it['label']}.png").is_file():
                    raise ValueError(f"Classic clue has no matching picture: {it}")
        packs = field_dex(args.catalog, args.cards_dir) + packs
    if len(packs) > 28:
        raise ValueError("Camera supports up to 28 packs")

    # Emit clean /EXPLORER/QUESTS.TXT
    txt_lines: list[str] = []
    for name, items in packs:
        txt_lines.append(f"[{name}]")
        for it in items:
            txt_lines.append(f"{it['sprite_id']:02d},{it['label']},{it['swatch']}")
        txt_lines.append("")
    args.txt_out.parent.mkdir(parents=True, exist_ok=True)
    args.txt_out.write_text("\n".join(txt_lines), encoding="utf-8")

    # Emit zero-parse /EXPLORER/QUESTS.BIN
    # Header: magic(4s="WQST"), version(u16, 2 prepends 24 catalogue pages), pack_count(u16)
    # Per pack: name(12s) + 5 * (sprite_id:u16, r:u8, g:u8, b:u8, pad:u8, label:10s) = 12 + 80 = 92 B
    buf = bytearray(struct.pack("<4sHH", b"WQST", 2 if args.catalog else 1, len(packs)))
    for name, items in packs:
        buf += name.encode("ascii")[:12].ljust(12, b"\x00")
        for it in items:
            r = int(it["swatch"][0:2], 16)
            g = int(it["swatch"][2:4], 16)
            b = int(it["swatch"][4:6], 16)
            lbl = it["label"].encode("ascii")[:10].ljust(10, b"\x00")
            buf += struct.pack("<HBBBB10s", it["sprite_id"], r, g, b, 0, lbl)

    args.bin_out.parent.mkdir(parents=True, exist_ok=True)
    args.bin_out.write_bytes(bytes(buf))
    if args.header_out:
        if not args.catalog or len(packs) != 28:
            raise ValueError("The embedded Field Dex requires all 28 packs")
        rows = []
        for name, items in packs:
            clues = []
            for item in items:
                rgb = bytes.fromhex(item["swatch"])
                clues.append("{%d,%d,%d,%d,0,%s}" % (item["sprite_id"], *rgb, json.dumps(item["label"])))
            rows.append("    {" + json.dumps(name) + ",{" + ",".join(clues) + "}}")
        args.header_out.write_text('static const quests_t quests = {{87,81,83,84},2,28,{\n'
                                   + ",\n".join(rows) + "\n}};\n")
    print(f"Compiled {len(packs)} quest packs -> {args.txt_out} & {args.bin_out} ({len(buf)} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
