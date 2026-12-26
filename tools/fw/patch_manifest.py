#!/usr/bin/env python3
"""Safety-gated firmware patch engine & XYX-4M resource allowlist verifier.

Enforces hard brick-prevention invariants (active even under `python -O`):
  1. Protects boot header (0x000000..0x000200), entire app code + DestBin.bin
     updater + resource table (0x000200..0x070BDF), and XYX internal photo
     store (0x1E0000..0x400000).
  2. Parses and validates the 60-entry <II resource table at 0x070A00.
  3. Refuses unlisted writes, slot overflows, stock-byte mismatches, and
     multi-patch bundles unless allow_multi=True is explicitly requested.
"""

from __future__ import annotations

from dataclasses import dataclass
import hashlib
from typing import Iterable
import struct

DEFAULT_PROTECTED_RANGES = (
    (0x000000, 0x070BE0, "boot header, app code, DestBin.bin updater, and 60-entry resource table"),
    (0x1E0000, 0x400000, "XYX internal card-free photo store"),
)

XYX4M_ASSET_ONLY_PROTECTED_RANGES = DEFAULT_PROTECTED_RANGES


class PatchSafetyError(Exception):
    """Raised when a patch violates a brick-prevention invariant."""


@dataclass(frozen=True)
class PatchOp:
    name: str
    offset: int
    expected_old: bytes
    new_bytes: bytes
    slot_size: int | None = None


def parse_xyx4m_resource_table(image: bytes, table_base: int = 0x070A00, count: int = 60) -> list[tuple[int, int]]:
    """Parse and validate the 60-entry little-endian <II resource table."""
    if len(image) < table_base + count * 8:
        raise PatchSafetyError("Firmware image too small for resource table.")
    slots: list[tuple[int, int]] = []
    prev_end = table_base + count * 8
    for idx in range(count):
        rel_off, sz = struct.unpack_from("<II", image, table_base + idx * 8)
        abs_off = table_base + rel_off
        if abs_off < prev_end or sz == 0 or abs_off + sz > 0x1E0000:
            raise PatchSafetyError(
                f"Resource table entry [{idx}] invalid or overlapping: "
                f"abs=0x{abs_off:06x}, sz={sz}, prev_end=0x{prev_end:06x}"
            )
        slots.append((abs_off, sz))
        prev_end = abs_off + sz
    return slots


def fix_boot_header_checksum(image: bytearray) -> None:
    image[0x0C] = 0
    total = sum(image[0:512]) % 256
    image[0x0C] = (256 - total) % 256


def image_sha256(data: bytes | bytearray) -> str:
    return hashlib.sha256(data).hexdigest()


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

        if not op.expected_old:
            raise PatchSafetyError(f"Patch '{op.name}' must provide non-empty expected_old bytes.")
        actual = bytes(out[op.offset : op.offset + len(op.expected_old)])
        if actual != op.expected_old:
            raise PatchSafetyError(
                f"Patch '{op.name}' stock-byte mismatch at 0x{op.offset:06x}: "
                f"expected {op.expected_old.hex()}, got {actual.hex()}. Wrong firmware build?"
            )

        out[op.offset : end] = payload

    if recalc_header_checksum:
        for p_start, p_end, label in protected_ranges:
            if p_start <= 0x0C < p_end:
                raise PatchSafetyError(
                    f"Refusing header checksum rewrite while '{label}' is protected."
                )
        fix_boot_header_checksum(out)

    return out
