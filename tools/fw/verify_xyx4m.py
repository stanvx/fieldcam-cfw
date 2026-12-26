"""Offline checks for the private XYX build. Never reads or writes a mounted card."""
from __future__ import annotations

import hashlib
import os
import re
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile

import build_xyx4m_tier1 as art
import build_xyx4m_tier2 as fw
from patch_manifest import parse_xyx4m_resource_table

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build"
OUT = BUILD / "xyx4m"


def check(test, message):
    if not test:
        raise ValueError(message)


def relocate(binary, base):
    magic, n, count, done, length, bss, zero = struct.unpack_from("<7I", binary, 4)
    check(magic == 0x4F4C4552 and n == length and not done and bss + zero <= n
          and n - bss - zero < 512 and not any(binary[bss + zero:n]) and len(binary) % 512 == 0
          and 52 <= n and n + 8 * count + 4 == len(binary) <= 0xc0000,
          "Bad app header")
    value = 2166136261
    for byte in binary[:-4]:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    check(value == struct.unpack_from("<I", binary, len(binary) - 4)[0], "Bad SD checksum")
    image = bytearray(binary[:length])
    for meta, addend in struct.iter_unpack("<II", binary[n:-4]):
        at, kind = meta & 0x1ffffff, (meta >> 25) & 63
        check(at % 4 == 0 and 32 <= at <= bss - 4, f"Invalid relocation at {at}")
        word = struct.unpack_from("<I", image, at)[0]
        addr = (addend + (0 if meta >> 31 else base)) & 0xffffffff
        if kind == 1:
            word = addr
        elif kind in (4, 5, 35):
            half = addr if kind == 4 else (addr + (0x8000 if kind == 35 else 0)) >> 16
            word = (word & 0xffff0000) | (half & 0xffff)
        elif kind == 39:
            word = (word & ~0x03e007ff) | ((addr & 0xf800) << 10) | (addr & 0x7ff)
        elif kind == 6:
            word = (word & 0xfc000000) | (((addr - base - at) >> 2) & 0x3ffffff)
        else:
            raise ValueError(f"Unknown relocation type {kind}")
        struct.pack_into("<I", image, at, word)
    image[8:32] = bytes(24)
    return bytes(image[:bss])


def verify_links(tc, objects):
    binary = (OUT / "ARCADE.BIN").read_bytes()
    link = (ROOT / "firmware/xyx4m/app.ld").read_text()
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        for base in (0x020a7ff0, 0x02123454):
            script = Path(tmp) / "app.ld"
            script.write_text(link.replace(". = 0;", f". = {base:#x};"))
            elf = Path(tmp) / "reference.elf"
            raw = Path(tmp) / "reference.bin"
            subprocess.run([tc / "or1kle-elf-ld", "-o", elf, "-T", script,
                            "--no-warn-rwx-segments", *objects], check=True)
            subprocess.run([tc / "or1kle-elf-objcopy", "-O", "binary", elf, raw], check=True)
            actual = relocate(binary, base)
            reference = raw.read_bytes()
            check(len(reference) <= len(actual), "ELF section extends into BSS")
            expected = reference.ljust(len(actual), b"\0")
            if actual != expected:
                at = next(i for i, pair in enumerate(zip(actual, expected)) if pair[0] != pair[1])
                raise ValueError(f"SD relocation differs from ELF link at {base:#x} + {at:#x}")
            print(f"PASS  Self relocation matches fresh link at {base:#010x} ({len(actual)} bytes)")


def verify_flash():
    stock = (ROOT / "firmware/dumps/xyx4m_stock_original.bin").read_bytes()
    image = (BUILD / "DestBin.bin").read_bytes()
    check(len(image) == len(stock) == 0x400000, "Wrong flash size")
    check(hashlib.sha256(stock[:0x1e0000]).hexdigest() == art.EXPECTED_PREFIX_SHA256,
          "Not the supported XYX-4M stock firmware")
    expected = bytearray(stock)
    table = parse_xyx4m_resource_table(stock)
    for index, kind, w, h in art.SLOT_SPECS.values():
        offset, size = table[index]
        check(0x70be0 <= offset and offset + size <= 0x1e0000, "Resource outside asset region")
        payload = image[offset:offset+size]
        if kind == "jpg":
            art.verify_jpeg_hw_compat(payload, w, h)
        elif kind == "indexed":
            pal, length = table[51]
            check(index == 50 and payload == art.xyx_icons.restyle(stock[offset:offset+size],
                                                                    stock[pal:pal+length]),
                  "Wrong native camera icon bank")
        elif kind == "wav":
            check(payload[:4] == b"RIFF" and payload[8:12] == b"WAVE", "Invalid sound asset")
        else:
            tile = w*h*3//2
            check(index == 40 and size == 6*tile and payload == payload[:tile]*6,
                  "Expected a matching focus ring for each of the six menu positions")
        expected[offset:offset+size] = payload
    # Everything else must be exactly the listed code patches, resident code and three Games tiles.
    host = (OUT / "host.bin").read_bytes()
    sym = fw.read_symbols(OUT / "host.syms")
    check(b"ARCADE.BIN\0" in host and len(host) <= fw.HOST_LEN, "Invalid resident code")
    expected[fw.at(fw.HOST_RAM):fw.at(fw.HOST_RAM)+len(host)] = host
    patches = fw.code_patches(sym)
    for ram, old, new in patches:
        check(struct.unpack_from("<I", stock, fw.at(ram))[0] == old, f"Stock word differs at {ram:#x}")
        struct.pack_into("<I", expected, fw.at(ram), new)
    for slot, tile in zip(fw.TAIL_SLOTS, art.games_tiles(ROOT / "assets"), strict=True):
        offset, size = table[slot]
        tail = offset + size - fw.TILE_BYTES
        check(b"\xff\xd9" in image[offset:tail] and image[tail:offset+size] == tile,
              f"Wrong Games tile in slot {slot}")
    for lo, hi, what in fw.PROTECTED_RANGES:
        check(image[lo:hi] == stock[lo:hi], f"Changed {what}")
    fw.patch_settings_sector(expected)
    check(expected == image, "Change outside the listed patches")
    print(f"PASS  4 MiB image: {len(art.SLOT_SPECS)} resource slots, {len(patches)} code words, "
          f"{len(host)} B resident code, original games, updater and photo store intact")


def files_for_sd():
    files = {"ARCADE.BIN": OUT / "ARCADE.BIN", "EXPLORER/QUESTS.BIN": BUILD / "QUESTS.BIN"}
    owner = os.environ.get("FIELDCAM_OWNER", "").upper()
    if owner:
        check(re.fullmatch(r"[A-Z0-9 '\-]{1,12}", owner), "Invalid owner label")
        config = OUT / "CONFIG.TXT"
        config.write_text(f"OWNER={owner}\nMODE=POINT_AND_SHOOT\nPHOTO_RES=NATIVE_VGA\n")
        files["EXPLORER/CONFIG.TXT"] = config
    quests = files["EXPLORER/QUESTS.BIN"].read_bytes()
    check(quests in files["ARCADE.BIN"].read_bytes(), "Missing embedded Field Dex catalogue")
    magic, version, packs = struct.unpack_from("<4sHH", quests)
    check(magic == b"WQST" and version == 2 and packs == 28 and len(quests) == 8+92*packs,
          "Quest header invalid")
    names = ["MONSTER"]
    ids = set()
    for i in range(packs):
        page = set()
        for j in range(5):
            sid, label = struct.unpack_from("<H4x10s", quests, 20 + 92*i + 16*j)
            check(1 <= sid <= 144 and sid not in page and label[0] and not label[-1], "Invalid clue")
            page.add(sid)
            if i < 24:
                check(sid not in ids, "Duplicate catalogue clue")
            ids.add(sid)
    names.extend(f"C{sid:03}" for sid in sorted(ids))
    files["CARDS/LICENSE.TXT"] = ROOT / "assets/cards/FLUENT-LICENSE.txt"
    pictures = set()
    for name in names:
        path = f"CARDS/{name}.YCA"
        card = (OUT / path).read_bytes()
        side = 80 if name == "MONSTER" else 64
        check(len(card) == 8+side*side*3//2 and card[:8] == struct.pack("<4sHH", b"FCYC", side, side),
              f"Bad card {name}")
        check(card not in pictures, f"Duplicate picture {name}")
        pictures.add(card)
        files[path] = OUT / path
    for i in range(1, 6):
        path = f"CARDS/F{i}.NVF"
        data = (OUT / path).read_bytes()
        check(len(data) == 28800 and 0 < data[:19200].count(0) < 19200, f"Bad frame {i}")
        files[path] = OUT / path
    return files


def stage(name, files):
    dest = BUILD / name
    with tempfile.TemporaryDirectory(dir=BUILD) as temp:
        draft = Path(temp) / name
        for rel, src in files.items():
            path = draft / rel
            path.parent.mkdir(exist_ok=True, parents=True)
            shutil.copyfile(src, path)
            check(src.read_bytes() == path.read_bytes(), f"Copy mismatch {rel}")
        if dest.exists():
            check(not dest.is_symlink() and dest.is_dir(), f"Unexpected path {dest}")
            # Only replace a generated bundle. Preserve any added photos or settings.
            extra = [p for p in dest.rglob("*") if p.is_symlink() or
                     (p.is_file() and p.relative_to(dest).as_posix() not in files)]
            check(not extra, f"Unexpected files in {dest}: {extra[:3]}")
            dest.rename(Path(temp) / "previous")
        draft.rename(dest)
    digest = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
    (BUILD / f"{name}.sha256").write_text("".join(f"{digest(dest / f)}  {f}\n" for f in sorted(files)))
    print(f"PASS  {len(files)} verified files in {dest}")


if __name__ == "__main__":
    verify_links(Path(sys.argv[1]), sys.argv[2:])
    verify_flash()
    bundle = files_for_sd()
    stage("sd_card", {**bundle, "DestBin.bin": BUILD / "DestBin.bin"})
    print("Offline checks only. Camera acceptance is still required.")
