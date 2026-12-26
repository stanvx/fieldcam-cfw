#!/usr/bin/env python3
"""Minimal little-endian OpenRISC 1000 (no delay slots) disassembler for XYX-4M."""

from __future__ import annotations

import argparse
from pathlib import Path
import struct

DELTA = 0x01FFDE00


def sext(val: int, bits: int) -> int:
    sign = 1 << (bits - 1)
    return (val ^ sign) - sign


def disasm_insn(pc: int, w: int) -> str:
    op = (w >> 26) & 0x3F
    rd = (w >> 21) & 0x1F
    ra = (w >> 16) & 0x1F
    rb = (w >> 11) & 0x1F
    imm16 = w & 0xFFFF
    simm16 = sext(imm16, 16)
    n26 = sext(w & 0x03FFFFFF, 26)

    if op == 0x00:
        return f"l.j       0x{(pc + n26 * 4) & 0xFFFFFFFF:08x}"
    if op == 0x01:
        return f"l.jal     0x{(pc + n26 * 4) & 0xFFFFFFFF:08x}"
    if op == 0x03:
        return f"l.bnf     0x{(pc + n26 * 4) & 0xFFFFFFFF:08x}"
    if op == 0x04:
        return f"l.bf      0x{(pc + n26 * 4) & 0xFFFFFFFF:08x}"
    if op == 0x05:
        return "l.nop"
    if op == 0x06:
        return f"l.movhi   r{rd}, 0x{imm16:04x}"
    if op == 0x11:
        return f"l.jr      r{rb}"
    if op == 0x12:
        return f"l.jalr    r{rb}"
    if op == 0x21:
        return f"l.lwz     r{rd}, {simm16}(r{ra})"
    if op == 0x23:
        return f"l.lbz     r{rd}, {simm16}(r{ra})"
    if op == 0x25:
        return f"l.lhz     r{rd}, {simm16}(r{ra})"
    if op == 0x27:
        return f"l.addi    r{rd}, r{ra}, {simm16}  # 0x{imm16:04x}"
    if op == 0x29:
        return f"l.andi    r{rd}, r{ra}, 0x{imm16:04x}"
    if op == 0x2A:
        return f"l.ori     r{rd}, r{ra}, 0x{imm16:04x}"
    if op == 0x2F:
        cmp_ops = {0: "eq", 1: "ne", 2: "gtu", 3: "geu", 4: "ltu", 5: "leu", 10: "gts", 11: "ges", 12: "lts", 13: "les"}
        return f"l.sf{cmp_ops.get(rd, hex(rd))}i   r{ra}, {simm16}"
    if op == 0x35:
        sw_imm = sext(((w >> 10) & 0xF800) | (w & 0x7FF), 16)
        return f"l.sw      {sw_imm}(r{ra}), r{rb}"
    if op == 0x36:
        sb_imm = sext(((w >> 10) & 0xF800) | (w & 0x7FF), 16)
        return f"l.sb      {sb_imm}(r{ra}), r{rb}"
    if op == 0x37:
        sh_imm = sext(((w >> 10) & 0xF800) | (w & 0x7FF), 16)
        return f"l.sh      {sh_imm}(r{ra}), r{rb}"
    if op == 0x38:
        alu = w & 0x3FF
        alu_map = {0x000: "l.add", 0x002: "l.sub", 0x003: "l.and", 0x004: "l.or", 0x005: "l.xor"}
        if alu in alu_map:
            return f"{alu_map[alu]:9s} r{rd}, r{ra}, r{rb}"
    return f".word     0x{w:08x}  # op=0x{op:02x}"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("bin", type=Path)
    ap.add_argument("ram_start", type=lambda x: int(x, 0))
    ap.add_argument("count", type=int, default=40, nargs="?")
    args = ap.parse_args()
    data = args.bin.read_bytes()
    for i in range(args.count):
        pc = args.ram_start + i * 4
        foff = pc - DELTA
        w = struct.unpack_from("<I", data, foff)[0]
        print(f"0x{pc:08x} (f=0x{foff:05x}): {w:08x}  {disasm_insn(pc, w)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
