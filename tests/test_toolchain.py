#!/usr/bin/env python3
"""Automated unit & integration tests for FieldCam CFW Python toolchain."""

from __future__ import annotations

from pathlib import Path
import hashlib
from io import BytesIO
from PIL import Image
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
import check_trial  # noqa: E402
import xyx_icons  # noqa: E402


class TestDeviceProbe(unittest.TestCase):
    def test_trial_excludes_updaters_and_stale_files(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            (root / "EXPLORER").mkdir()
            files = ("ARCADE.BIN", "EXPLORER/QUESTS.BIN")
            for name in files:
                (root / name).write_bytes(b"bundle")
            digest = hashlib.sha256(b"bundle").hexdigest()
            manifest = root / "demo.sha256"
            manifest.write_text("".join(f"{digest}  {name}\n" for name in (*files, "DestBin.bin")))
            self.assertEqual(check_trial.verify_card(root, manifest), 2)
            updater = root / "DeStBiN.BIN"
            updater.touch()
            with self.assertRaisesRegex(ValueError, "Updater present"):
                check_trial.verify_card(root, manifest)
            updater.unlink()
            (root / "ARCADE.BIN").write_bytes(b"old")
            with self.assertRaisesRegex(ValueError, "differs"):
                check_trial.verify_card(root, manifest)

    def test_xyx_video_padding(self):
        jpeg = BytesIO()
        Image.new("RGB", (16, 16)).save(jpeg, "JPEG")
        frame = jpeg.getvalue()
        def decode(*chunks):
            packets, source = [], BytesIO()
            for chunk in chunks:
                source.write(struct.pack("<4sI", b"00dc", len(chunk)))
                packets.append(dict(pos=source.tell(), size=len(chunk)))
                source.write(chunk)
            return check_trial.decode_packets(source, packets, (16, 16))

        self.assertEqual(decode(frame, bytes(504), frame), (2, 1))
        for chunks in [(bytes(504),), (frame, bytes(503)), (frame, bytes(503)+b"x"), (frame[:-20],)]:
            with self.assertRaises((OSError, ValueError)):
                decode(*chunks)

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

        # Blocks touching app code, DestBin.bin updater, and 60-entry resource table by default
        for bad_off in (0x000200, 0x015FFC, 0x0174F0, 0x05E068, 0x070A00):
            with self.assertRaises(patch_manifest.PatchSafetyError):
                patch_manifest.apply_patches(
                    stock,
                    [patch_manifest.PatchOp(f"bad-0x{bad_off:x}", bad_off, stock[bad_off : bad_off + 1], b"\x00")],
                )

        # Blocks >1 change unless allow_multi=True (use safe resource region >= 0x070BE0)
        with self.assertRaises(patch_manifest.PatchSafetyError):
            patch_manifest.apply_patches(
                stock,
                [
                    patch_manifest.PatchOp("p1", 0x080000, b"\xFF", b"\x01"),
                    patch_manifest.PatchOp("p2", 0x080004, b"\xFF", b"\x02"),
                ],
            )

        # Blocks SFAT slot overflow
        with self.assertRaises(patch_manifest.PatchSafetyError):
            patch_manifest.apply_patches(
                stock,
                [patch_manifest.PatchOp("overflow", 0x080000, b"\xFF", b"ABCD", slot_size=3)],
            )

        # Blocks empty expected_old
        with self.assertRaises(patch_manifest.PatchSafetyError):
            patch_manifest.apply_patches(
                stock,
                [patch_manifest.PatchOp("no-expected", 0x080000, b"", b"AB")],
            )

        # Zero-pads undersized SFAT replacement cleanly
        patched = patch_manifest.apply_patches(
            stock,
            [patch_manifest.PatchOp("ok-asset", 0x080000, b"\xFF\xFF\xFF\xFF", b"AB", slot_size=4)],
        )
        self.assertEqual(bytes(patched[0x080000:0x080004]), b"AB\x00\x00")


class TestBuildOutputs(unittest.TestCase):
    def test_native_icon_bank(self):
        table, pixels = bytearray(), bytearray()
        for w, h in xyx_icons.SIZES:
            table.extend(struct.pack("<III", w, h, len(xyx_icons.SIZES)*12+len(pixels)))
            pixels.extend(bytes(w*h))
        stock = table + pixels
        palette = bytes(4) + b"\0\0\x1f\0"*255
        result = xyx_icons.restyle(stock, palette)
        self.assertEqual(result[:len(table)], table)
        icons = set()
        for i, start, w, h in xyx_icons.sprites(result):
            data = result[start:start+w*h]
            if 7 <= i <= 31:
                self.assertIn(0, data)
                self.assertTrue(any(data))
                icons.add(data)
            else:
                self.assertEqual(data, stock[start:start+w*h])
        self.assertEqual(len(icons), 25)
        stock[8] ^= 1
        with self.assertRaisesRegex(ValueError, "layout"):
            xyx_icons.restyle(stock, palette)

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
