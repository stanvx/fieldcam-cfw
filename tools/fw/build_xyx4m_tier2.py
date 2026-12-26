#!/usr/bin/env python3
"""Build FieldCam CFW Tier 2 (Studio Theme + EXPLORER.BIN Host) for XYX-4M.

Strictly preserves:
  - Boot header & startup code  [0x000000, 0x017E28)  (includes DestBin.bin updater!)
  - Resource table              [0x070A00, 0x070BE0)
  - Internal photo store        [0x1E0000, 0x400000)

Code patches (menu OK handler and user-entered Game mode, zero boot-path edits):
  1. [0x017E28, 0x0187B8)  RAM 0x02015c28: EXPLORER.BIN SD host (isolated Game 0)
  2. 0x05E248              RAM 0x0205c048: Game slot 0 fn ptr -> 0x02015c28
  3. 0x01B3D4              RAM 0x020191d4: Game menu enter -> launch Game 0 (EXPLORER.BIN)
  4. 0x06E890              RAM 0x0206c690: Main menu OK dispatch -> fc_menu_ok
  5. 0x01B174              RAM 0x02018f74: Game (11) exit -> Main Menu (Mode 6)
"""
from __future__ import annotations

import argparse
import hashlib
import struct
import sys
from pathlib import Path

RAM_BASE = 0x02000000
FILE_BASE = 0x002200

HOST_RAM = 0x02015C28
HOST_FILE = HOST_RAM - RAM_BASE + FILE_BASE  # 0x017E28
HOST_MAX_LEN = 0x020165B8 - HOST_RAM         # 2448 bytes

GAME0_PTR_FILE = 0x0205C048 - RAM_BASE + FILE_BASE      # 0x05E248
GAMEMENU_ENTER_RAM = 0x020191D4
GAMEMENU_ENTER_FILE = GAMEMENU_ENTER_RAM - RAM_BASE + FILE_BASE  # 0x01B3D4
GAME_EXIT_MODE_FILE = 0x02018F74 - RAM_BASE + FILE_BASE          # 0x01B174

MENU_OK_FILE = 0x0206C690 - RAM_BASE + FILE_BASE
PROTECTED_RANGES = [
    (0x000000, 0x017E28, "boot header, startup code, and DestBin.bin SD updater"),
    (0x070A00, 0x070BE0, "resource table"),
    (0x1E0000, 0x400000, "internal photo store"),
]


def enc_movhi(rd: int, imm16: int) -> int:
    return (0x06 << 26) | ((rd & 0x1F) << 21) | (imm16 & 0xFFFF)


def enc_ori(rd: int, ra: int, imm16: int) -> int:
    return (0x2A << 26) | ((rd & 0x1F) << 21) | ((ra & 0x1F) << 16) | (imm16 & 0xFFFF)


def enc_addi(rd: int, ra: int, imm16: int) -> int:
    return (0x27 << 26) | ((rd & 0x1F) << 21) | ((ra & 0x1F) << 16) | (imm16 & 0xFFFF)


def enc_sw(ra: int, rb: int, simm16: int) -> int:
    u = simm16 & 0xFFFF
    hi = (u >> 11) & 0x1F
    lo = u & 0x7FF
    return (0x35 << 26) | (hi << 21) | ((ra & 0x1F) << 16) | ((rb & 0x1F) << 11) | lo


def enc_j(pc: int, target: int) -> int:
    rel = ((target - pc) >> 2) & 0x03FFFFFF
    return (0x00 << 26) | rel


def build_gamemenu_trampoline() -> bytes:
    """8-instruction tail-call trampoline at 0x020191d4 (Game menu enter):
    *(uint32_t *)0x02075f30 = 0x02015c28;  // select fc_host_entry
    fw_mode_request(11, 0);                // tail-jump to 0x02006c28 (Mode 11 Game)
    """
    pc = GAMEMENU_ENTER_RAM
    insns = [
        enc_movhi(3, 0x0207),            # r3 = 0x02070000
        enc_ori(3, 3, 0x5F30),           # r3 = 0x02075f30 (&game_fn_ptr)
        enc_movhi(4, 0x0201),            # r4 = 0x02010000
        enc_ori(4, 4, 0x5C28),           # r4 = 0x02015c28 (fc_host_entry)
        enc_sw(3, 4, 0),                 # *r3 = r4
        enc_addi(3, 0, 11),              # r3 = 11 (XYX_MODE_GAME)
        enc_addi(4, 0, 0),               # r4 = 0
        enc_j(pc + 7 * 4, 0x02006C28),   # tail-call fw_mode_request(11, 0)
    ]
    return b"".join(struct.pack("<I", w) for w in insns)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--tier1", required=True, help="Input Tier 1 DestBin.bin (Studio Theme)")
    ap.add_argument("--host-bin", required=True, help="Compiled OR1K-LE host.bin")
    ap.add_argument("--out", required=True, help="Output Tier 2 DestBin.bin")
    args = ap.parse_args()

    base = Path(args.tier1).read_bytes()
    if len(base) != 4 * 1024 * 1024:
        sys.exit(f"Expected 4 MiB Tier 1 image, got {len(base)} B")

    host = Path(args.host_bin).read_bytes()
    if len(host) == 0 or len(host) > HOST_MAX_LEN:
        sys.exit(f"host.bin size {len(host)} B exceeds isolated Game 0 slot ({HOST_MAX_LEN} B)")

    if hashlib.sha256(base[:0x70be0]).hexdigest() != "85399e2e31c277618dea3750cc2d9540a68a775a4db84b48271532090a84de94":
        sys.exit("Code or table differs from the supported XYX-4M revision")
    if len(host) <= 0x400 or struct.unpack_from("<II", base, MENU_OK_FILE - 4) != (27, 0x020137E4):
        sys.exit("Missing XYX-4M menu callback or mismatched OK handler")
    out = bytearray(base)
    struct.pack_into("<I", out, MENU_OK_FILE, HOST_RAM + 0x400)

    # 1. Verify expected stock words before patching
    old_ptr = struct.unpack_from("<I", out, GAME0_PTR_FILE)[0]
    if old_ptr != 0x020164A8:
        sys.exit(f"Unexpected Game 0 ptr @ {GAME0_PTR_FILE:#x}: {old_ptr:#010x} (expected 0x020164a8)")

    old_exit = struct.unpack_from("<I", out, GAME_EXIT_MODE_FILE)[0]
    if old_exit != 0x9C600007:  # l.addi r3, r0, 7
        sys.exit(f"Unexpected Game exit insn @ {GAME_EXIT_MODE_FILE:#x}: {old_exit:#010x}")

    # 2. Apply surgical Tier 2 patches
    out[HOST_FILE : HOST_FILE + len(host)] = host
    struct.pack_into("<I", out, GAME0_PTR_FILE, HOST_RAM)

    tramp = build_gamemenu_trampoline()
    out[GAMEMENU_ENTER_FILE : GAMEMENU_ENTER_FILE + len(tramp)] = tramp

    # Return directly to Main Menu (Mode 6) when FieldCam Explorer exits
    struct.pack_into("<I", out, GAME_EXIT_MODE_FILE, 0x9C600006)  # l.addi r3, r0, 6

    # 3. Hard fence verification against base Tier 1 image
    for lo, hi, desc in PROTECTED_RANGES:
        if out[lo:hi] != base[lo:hi]:
            sys.exit(f"FENCE VIOLATION: protected range [{lo:#x}, {hi:#x}) ({desc}) was modified!")

    Path(args.out).write_bytes(out)
    sha = hashlib.sha256(out).hexdigest()
    print(f"Tier 2 DestBin.bin written: {args.out}")
    print(f"  host.bin: {len(host)} / {HOST_MAX_LEN} B @ RAM {HOST_RAM:#010x}")
    print(f"  trampoline: {len(tramp)} B @ RAM {GAMEMENU_ENTER_RAM:#010x}")
    print(f"  exit mode: 7 -> 6 (Main Menu)")
    print(f"  Protected ranges verified untouched (0 boot/updater/photo-store bytes changed)")
    print(f"  SHA-256: {sha}")
    print("  WARNING: Image contains your dump's internal photo store [0x1E0000..0x400000). Never share DestBin.bin.")


if __name__ == "__main__":
    main()
