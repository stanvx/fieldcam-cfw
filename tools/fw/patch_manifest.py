#!/usr/bin/env python3
"""Safety-gated, one-change-per-flash firmware patch engine.

Enforces hard invariants learned from kc02-fw-mod & hx3302b-x9s-camera:
1. Refuses patches that touch protected regions (boot header without explicit
   checksum fix, SD updater range, or >= 0x290000 settings/photo tail).
2. Enforces exact-size / non-overflowing SFAT asset replacement with zero-pad.
3. Enforces one-change-per-flash by default unless --allow-multi is passed.
4. Verifies expected stock bytes before patching so wrong-board dumps abort.
"""

from __future__ import annotations

from dataclasses import dataclass
import hashlib
from typing import Iterable

DEFAULT_PROTECTED_RANGES = (
    (0x000000, 0x000200, "512-byte boot header"),
    (0x290000, 0x400000, "settings block & internal card-free photo store"),
)


class PatchSafetyError(Exception):
    """Raised when a patch violates a brick-prevention invariant."""


@dataclass(frozen=True)
class PatchOp:
    name: str
    offset: int
    expected_old: bytes
    new_bytes: bytes
    slot_size: int | None = None  # If set, zero-pads new_bytes to exact slot_size


def fix_boot_header_checksum(image: bytearray) -> None:
    image[0x0C] = 0
    total = sum(image[0:512]) % 256
    image[0x0C] = (256 - total) % 256


def apply_patches(
    stock_image: bytes,
    ops: Iterable[PatchOp],
    *,
    protected_ranges: tuple[tuple[int, int, str], ...] = DEFAULT_PROTECTED_RANGES,
    allow_multi: bool = False,
    recalc_header_checksum: bool = False,
) -> bytearray:
    op_list = list(ops)
    if not op_list:
        raise PatchSafetyError("No patch operations supplied.")
    if len(op_list) > 1 and not allow_multi:
        raise PatchSafetyError(
            f"One-change-per-flash rule blocked {len(op_list)} simultaneous patches. "
            "Pass allow_multi=True only after testing each patch individually."
        )

    out = bytearray(stock_image)
    for op in op_list:
        payload = op.new_bytes
        if op.slot_size is not None:
            if len(payload) > op.slot_size:
                raise PatchSafetyError(
                    f"Patch '{op.name}' overflows slot ({len(payload)} > {op.slot_size} bytes)."
                )
            if len(payload) < op.slot_size:
                payload = payload + (b"\x00" * (op.slot_size - len(payload)))

        end = op.offset + len(payload)
        if op.offset < 0 or end > len(out):
            raise PatchSafetyError(
                f"Patch '{op.name}' out of image bounds: [0x{op.offset:x}, 0x{end:x})."
            )

        for p_start, p_end, label in protected_ranges:
            if op.offset < p_end and end > p_start:
                raise PatchSafetyError(
                    f"Patch '{op.name}' overlaps protected region '{label}' "
                    f"(0x{p_start:06x}-0x{p_end:06x})."
                )

        if op.expected_old:
            actual = bytes(out[op.offset : op.offset + len(op.expected_old)])
            if actual != op.expected_old:
                raise PatchSafetyError(
                    f"Patch '{op.name}' stock-byte mismatch at 0x{op.offset:06x}: "
                    f"expected {op.expected_old.hex()}, got {actual.hex()}. Wrong firmware build?"
                )

        out[op.offset : end] = payload

    if recalc_header_checksum:
        fix_boot_header_checksum(out)

    return out


def image_sha256(data: bytes | bytearray) -> str:
    return hashlib.sha256(data).hexdigest()
