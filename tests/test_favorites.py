#!/usr/bin/env python3
"""Tests for Favourite (♥) XMP Rating=5 metadata export."""

from __future__ import annotations

from pathlib import Path
import sys
import tempfile
import unittest

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tools" / "journal"))

import sync_favorites  # noqa: E402


class TestSyncFavorites(unittest.TestCase):
    def test_inject_xmp_and_sync_readonly(self) -> None:
        minimal_jpg = b"\xFF\xD8\xFF\xE0\x00\x10JFIF\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00\xFF\xD9"
        with tempfile.TemporaryDirectory() as td:
            sd = Path(td) / "sd"
            out = Path(td) / "out"
            (sd / "PHOTO").mkdir(parents=True)
            (sd / "EXPLORER").mkdir(parents=True)
            (sd / "PHOTO" / "PHO00000.JPG").write_bytes(minimal_jpg)
            (sd / "EXPLORER" / "FAVORITES.TXT").write_text(
                "# Kid favourites\nPHO00000.JPG\n../escape.jpg\n", encoding="utf-8"
            )

            exported = sync_favorites.sync_favorites(sd, out)
            self.assertEqual(len(exported), 1)
            data = exported[0].read_bytes()
            self.assertTrue(data.startswith(b"\xFF\xD8\xFF\xE1"))
            self.assertIn(b'xmp:Rating="5"', data)
            self.assertIn(b'xmp:Label="Favourite"', data)
            # SD original untouched
            self.assertEqual((sd / "PHOTO" / "PHO00000.JPG").read_bytes(), minimal_jpg)


if __name__ == "__main__":
    unittest.main()
