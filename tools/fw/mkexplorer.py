#!/usr/bin/env python3
"""Pack a linked OR1K-LE ELF (linked at 0 with -q) into self-relocating ARCADE.BIN."""
from __future__ import annotations

import struct
import sys

SUPPORTED_REL = {1, 4, 5, 35, 39}


def pack_elf(elf_path: str, out_path: str) -> None:
    with open(elf_path, "rb") as f:
        e = f.read()

    if e[:4] != b"\x7fELF" or e[5] != 1:
        sys.exit("mkexplorer: expected little-endian ELF32")

    (shoff,) = struct.unpack_from("<I", e, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", e, 0x2E)
    sh = [struct.unpack_from("<10I", e, shoff + i * shentsize) for i in range(shnum)]
    strtab_sec = sh[shstrndx]

    def read_name(off: int, sec: tuple[int, ...]) -> str:
        start = sec[4] + off
        end = e.index(b"\0", start)
        return e[start:end].decode("ascii", "replace")

    secs = {read_name(s[0], strtab_sec): (i, s) for i, s in enumerate(sh)}
    symtab = secs[".symtab"][1]
    strtab = sh[symtab[6]]
    syms = [
        struct.unpack_from("<IIIBBH", e, symtab[4] + i * 16)
        for i in range(symtab[5] // 16)
    ]

    def symname(idx: int) -> str:
        return read_name(syms[idx][0], strtab)

    end = max(s[3] + s[5] for s in sh if s[2] & 2)
    img = bytearray((end + 3) & ~3)
    for s in sh:
        if (s[2] & 2) and s[1] != 8:  # SHF_ALLOC, not SHT_NOBITS
            img[s[3] : s[3] + s[5]] = e[s[4] : s[4] + s[5]]

    rel: list[tuple[int, int, int]] = []
    for _nm, (_i, s) in secs.items():
        if s[1] != 4:  # SHT_RELA
            continue
        tgt = sh[s[7]]
        if not (tgt[2] & 2):
            continue
        for k in range(s[5] // 12):
            off, info, add = struct.unpack_from("<IIi", e, s[4] + k * 12)
            typ, si = info & 0xFF, info >> 8
            sv, _ssz, _sinfo, _sother, sndx = syms[si][1:]
            is_abs = sndx == 0xFFF1
            val = (sv + add) & 0xFFFFFFFF
            if typ == 6:  # R_OR1K_INSN_REL_26
                if is_abs:
                    rel.append((off | 0x80000000, 6, val))
                continue
            if typ not in SUPPORTED_REL:
                sys.exit(f"mkexplorer: unsupported reloc {typ} at {off:#x} ({symname(si)})")
            rel.append((off | (0x80000000 if is_abs else 0), typ, val))

    symval = {symname(i): syms[i][1] for i in range(len(syms))}
    bss_s = symval["__bss_start"]
    bss_e = symval["__bss_end"]

    if struct.unpack_from("<I", img, 4)[0] != 0x4F4C4552:
        sys.exit("mkexplorer: missing 'RELO' magic at offset 4")

    table = b"".join(
        struct.pack("<II", (o & 0x01FFFFFF) | (t << 25) | (o & 0x80000000), v)
        for o, t, v in rel
    )
    # Old loaders invalidate D-cache after FAT reads. Avoid a CPU-copied partial sector.
    img.extend(bytes(-(len(img) + len(table) + 4) % 512))
    struct.pack_into("<6I", img, 8, len(img), len(rel), 0, len(img), bss_s, bss_e - bss_s)

    out_bytes = bytes(img) + table
    checksum = 2166136261
    for byte in out_bytes:
        checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
    out_bytes += struct.pack("<I", checksum)
    with open(out_path, "wb") as f:
        f.write(out_bytes)

    counts: dict[int, int] = {}
    for _o, t, _v in rel:
        counts[t] = counts.get(t, 0) + 1
    print(
        f"{out_path}: image={len(img)} B (bss={bss_e - bss_s} B), "
        f"relocs={len(rel)} {counts}, total={len(out_bytes)} B"
    )


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: mkexplorer.py in.elf out.bin")
    pack_elf(sys.argv[1], sys.argv[2])
