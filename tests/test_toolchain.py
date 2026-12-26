#!/usr/bin/env python3
"""Automated unit & integration tests for FieldCam CFW Python toolchain."""

from __future__ import annotations

from pathlib import Path
import struct
import sys
import tempfile
import unittest

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tools" / "device"))
sys.path.insert(0, str(REPO_ROOT / "tools" / "fw"))

import analyze  # noqa: E402
import patch_manifest  # noqa: E402
import probe  # noqa: E402


class TestDeviceProbe(unittest.TestCase):
    def test_video_lst_parser(self) -> None:
        raw = (
            struct.pack(">I", 0x44) + struct.pack("<I", 0)
            + struct.pack(">I", 0x43) + struct.pack("<I", 0)
            + struct.pack(">I", 0x44) + struct.pack("<I", 1)
            + (b"\xFF" * 16)
        )
        entries = probe.parse_video_lst(raw)
        self.assertEqual(
            entries,
            [
                {"kind": "PHOTO", "index": 0},
                {"kind": "VIDEO", "index": 0},
                {"kind": "PHOTO", "index": 1},
            ],
        )


class TestFirmwareAnalyzerAndPatcher(unittest.TestCase):
    def _make_synthetic_fw(self) -> bytearray:
        img = bytearray(b"\xFF" * 0x400000)
        img[0x04:0x08] = b"BLDR"
        img[0x30:0x34] = struct.pack("<I", 0x01234567)
        img[0x34:0x38] = struct.pack("<I", 0x01234567)
        img[0x1FE:0x200] = b"\x55\xAA"
        img[0x304:0x308] = b"SFAT"
        img[0x5000:0x500B] = b"DestBin.bin"
        img[0x6000:0x6006] = b"GC0310"
        img[0x7000:0x7006] = b"\xFE\x00\xFE\x01\xFE\x02"
        patch_manifest.fix_boot_header_checksum(img)
        return img

    def test_analyze_synthetic_ax329x_dump(self) -> None:
        img = bytes(self._make_synthetic_fw())
        rep = analyze.analyze_firmware(img)
        self.assertTrue(rep["header"]["bldr_magic_ok"])
        self.assertTrue(rep["header"]["boot_sig_55aa_ok"])
        self.assertTrue(rep["header"]["validity_markers_ok"])
        self.assertTrue(rep["header"]["sfat_magic_ok"])
        self.assertEqual(rep["header"]["header_sum_mod256"], 0)
        self.assertIn("DestBin.bin", rep["updater_strings"])
        self.assertIn("GC0310", rep["sensor_strings"])
        self.assertEqual(rep["gc0310_i2c_table_candidates"], ["0x007000"])

    def test_patch_safety_guards(self) -> None:
        stock = bytes(self._make_synthetic_fw())

        # Blocks touching >= 0x1E0000 XYX internal photo store (closes 704 KiB gap!)
        with self.assertRaises(patch_manifest.PatchSafetyError):
            patch_manifest.apply_patches(
                stock,
                [patch_manifest.PatchOp("bad-tail", 0x1E0000, b"\xFF", b"\x00")],
            )

        # Blocks touching DestBin.bin SD updater routine (0x016000..0x018500)
        with self.assertRaises(patch_manifest.PatchSafetyError):
            patch_manifest.apply_patches(
                stock,
                [patch_manifest.PatchOp("bad-updater", 0x0174F0, b"\xFF", b"\x00")],
            )

        # Blocks touching 60-entry resource table (0x070A00..0x070BE0)
        with self.assertRaises(patch_manifest.PatchSafetyError):
            patch_manifest.apply_patches(
                stock,
                [patch_manifest.PatchOp("bad-table", 0x070A00, b"\xFF", b"\x00")],
            )

        # Blocks >1 change unless allow_multi=True
        with self.assertRaises(patch_manifest.PatchSafetyError):
            patch_manifest.apply_patches(
                stock,
                [
                    patch_manifest.PatchOp("p1", 0x10000, b"\xFF", b"\x01"),
                    patch_manifest.PatchOp("p2", 0x10004, b"\xFF", b"\x02"),
                ],
            )

        # Blocks SFAT slot overflow
        with self.assertRaises(patch_manifest.PatchSafetyError):
            patch_manifest.apply_patches(
                stock,
                [patch_manifest.PatchOp("overflow", 0x10000, b"\xFF", b"ABCD", slot_size=3)],
            )

        # Blocks empty expected_old
        with self.assertRaises(patch_manifest.PatchSafetyError):
            patch_manifest.apply_patches(
                stock,
                [patch_manifest.PatchOp("no-expected", 0x10000, b"", b"AB")],
            )

        # Zero-pads undersized SFAT replacement cleanly
        patched = patch_manifest.apply_patches(
            stock,
            [patch_manifest.PatchOp("ok-asset", 0x10000, b"\xFF\xFF\xFF\xFF", b"AB", slot_size=4)],
        )
        self.assertEqual(bytes(patched[0x10000:0x10004]), b"AB\x00\x00")


class TestBuildOutputs(unittest.TestCase):
    def test_compiled_pak_and_quests_exist(self) -> None:
        pak = REPO_ROOT / "build" / "ASSETS.PAK"
        qbin = REPO_ROOT / "build" / "QUESTS.BIN"
        studio = REPO_ROOT / "build" / "studio.html"
        self.assertTrue(pak.is_file(), "build/ASSETS.PAK missing (run make build)")
        self.assertTrue(qbin.is_file(), "build/QUESTS.BIN missing")
        self.assertTrue(studio.is_file(), "build/studio.html missing")
        self.assertEqual(pak.read_bytes()[:4], b"WPAK")
        self.assertEqual(qbin.read_bytes()[:4], b"WQST")


if __name__ == "__main__":
    unittest.main()
