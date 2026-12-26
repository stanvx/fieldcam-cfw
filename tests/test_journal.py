import base64
from datetime import datetime
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

SCRIPT = Path(__file__).resolve().parents[1] / "tools/journal/export_journal.py"


class JournalTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.sd = self.root / "NO NAME"
        self.sd.mkdir()
        self.output = self.root / "journal.html"

    def put(self, name, data):
        path = self.sd / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return path

    def export(self, *args, output=None):
        before = {p: p.stat().st_mtime_ns for p in self.sd.rglob("*")}
        result = subprocess.run([sys.executable, SCRIPT, "--sd", self.sd, "--out",
                                 output or self.output, *args], capture_output=True, text=True)
        self.assertEqual(before, {p: p.stat().st_mtime_ns for p in self.sd.rglob("*")})
        if output:
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("outside the SD", result.stderr)
            return
        self.assertEqual(result.returncode, 0, result.stderr)
        return self.output.read_text(encoding="utf-8")

    def test_stock(self):
        data = b"\xff\xd8stock\xff\xd9"
        photo = self.put("PHOTO/PHO00000.JPG", data)
        stamp = datetime(2025, 3, 21, 12).timestamp()
        os.utime(photo, (stamp, stamp))
        self.put("PHOTO/._PHO00000.JPG", b"metadata")
        page = self.export("--title", "My <Trip> & Me")
        self.assertIn("My &lt;Trip&gt; &amp; Me", page)
        self.assertIn("data:image/jpeg;base64," + base64.b64encode(data).decode(), page)
        self.assertIn("PHO00000", page)
        self.assertEqual(page.count("<time>2025-03-21</time>"), 2)
        self.assertNotIn(str(self.sd), page)
        self.assertEqual(page.count("<figure>"), 1)
        self.assertIn("@media print", page)

    def test_field_dex(self):
        state = bytearray(512)
        struct.pack_into("<4sHH16s", state, 0, b"FCW3", 3, 0, b"SAM")
        struct.pack_into("<H", state, 36, 513)
        state[40], state[71] = 3, 128
        struct.pack_into("<I", state, 508, sum(state[:508]))
        self.put("EXPLORER/STATE.BIN", state)
        self.put("QUESTS/2026-12-26/01_LEAF.JPG", b"leaf")
        self.put("QUESTS/2026-12-25/02_BUG.jpg", b"bug")
        self.put("QUESTS/2026-12-25/02_BUG.THM", b"thumbnail")
        page = self.export()
        self.assertIn("SAM'S FIELD JOURNAL", page)
        self.assertIn("2 photos", page)
        self.assertIn("513 taken on camera", page)
        self.assertIn("3 Field Dex discoveries", page)
        self.assertLess(page.index("#02 BUG"), page.index("#01 LEAF"))
        self.assertIn("#01 LEAF<time>2026-12-26", page)
        self.assertEqual(page.count("<article>"), 2)
        self.assertIn("Fridge stickers", page)

    def test_mixed_card_ignores_corrupt_state_and_escapes_labels(self):
        self.put("PHOTO/PHO00001.JPG", b"stock")
        self.put("QUESTS/2026-02-01/01_<script>.JPG", b"quest")
        for data in (b"FCW3", b"FCW3\x03\0\0\0SAM".ljust(512, b"\0")):
            self.put("EXPLORER/STATE.BIN", data)
            page = self.export()
            self.assertNotIn("SAM", page)
            self.assertNotIn("<script>", page)
            self.assertIn("#01 &lt;script&gt;", page)
            self.assertEqual(page.count("<figure>"), 2)

    def test_empty(self):
        page = self.export()
        self.assertIn("No photos yet", page)
        self.assertIn("PHOTO/", page)
        self.assertIn("QUESTS/", page)
        self.assertNotIn("<img", page)
        self.assertNotIn("<article>", page)

    def test_read_only_and_symlinks(self):
        photo = self.put("PHOTO/PHO00000.JPG", b"keep")
        self.output.symlink_to(photo)
        alias = self.root / "alias"
        alias.symlink_to(self.sd)
        hardlink = self.root / "linked.jpg"
        os.link(photo, hardlink)
        for output in (hardlink, photo, self.sd / "new.html", alias / "new.html", self.output):
            self.export(output=output)
        self.assertEqual(photo.read_bytes(), b"keep")
        self.output.unlink()
        (self.sd / "PHOTO/leak.JPG").symlink_to(SCRIPT)
        self.assertEqual(self.export().count("<figure>"), 1)
