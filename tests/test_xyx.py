"""Run the device UI in an isolated FAT-shaped folder. Use the shipping artwork."""
from pathlib import Path
from PIL import Image, ImageDraw
import json
import os
import struct
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"


class DeviceUITest(unittest.TestCase):
    def check_catalogue(self, sd):
        quests = (sd / "EXPLORER/QUESTS.BIN").read_bytes()
        self.assertEqual(struct.unpack_from("<4sHH", quests), (b"WQST", 2, 28))
        catalogue = json.loads((ROOT / "quests/catalog_120.json").read_text())
        sheet = Image.new("RGB", (900, 12 * 95), "#12161f")
        draw = ImageDraw.Draw(sheet)
        pictures = set()
        for row, habitat in enumerate(catalogue["habitats"]):
            for col, label in enumerate(habitat["items"]):
                offset = 20 + (row*2 + col//5)*92 + col%5*16
                sid, word = struct.unpack_from("<H4x10s", quests, offset)
                self.assertEqual(word.rstrip(b"\0").decode(), label)
                data = (sd / f"CARDS/C{sid:03}.YCA").read_bytes()
                self.assertEqual(data[:8], struct.pack("<4sHH", b"FCYC", 64, 64))
                self.assertEqual(len(data), 6152)
                self.assertNotIn(data, pictures)
                pictures.add(data)
                y = Image.frombytes("L", (64, 64), data[8:4104])
                v, u = [Image.frombytes("L", (32, 32), data[i::2]).resize(y.size)
                        for i in (4104, 4105)]
                card = Image.merge("YCbCr", (y, u, v)).convert("RGB")
                lo, hi = y.resize((24, 24)).getextrema()
                self.assertGreater(hi-lo, 30, label)
                x, top = 45 + col*90, 6 + row*95
                sheet.paste(card, (x-32, top))
                draw.text((x, top+74), label, fill="#f8f6f0", anchor="mm")
        self.assertEqual(len(pictures), 120)
        sheet.save(BUILD / "field-dex.png")

    def test_journeys(self):
        with tempfile.TemporaryDirectory() as folder:
            sd = Path(folder)
            for d in ("EXPLORER", "MP3", "PHOTO", "VIDEO"):
                (sd / d).mkdir()
            for name in ("MP3/A.MP3", "MP3/B.MP3", "VIDEO/MOV00000.AVI"):
                (sd / name).touch()
            for name, scale in (("native", 1), ("enlarged", 2), ("wrong", 4)):
                Image.new("RGB", (640*scale, 480*scale), (120, 87, 62)).save(sd / f"{name}.jpg")
            jpeg = (sd / "native.jpg").read_bytes()
            (sd / "truncated.jpg").write_bytes(jpeg[:-2])
            (sd / "unaligned.jpg").write_bytes(jpeg + b"junk")
            tail = b"\xad" * (-len(jpeg) % 512)
            (sd / "sector.jpg").write_bytes(jpeg + tail)
            (sd / "missing-eoi.jpg").write_bytes(jpeg[:-2] + b"xx" + tail)
            (sd / "boundary.jpg").write_bytes(jpeg[:-2] + b"\x11" * (len(tail)+1)
                                              + jpeg[-2:] + b"\x77"*511)
            (sd / "EXPLORER/CONFIG.TXT").write_text("OWNER=SAM\nPHOTO_RES=NATIVE_VGA\n")
            shutil.copyfile(BUILD / "QUESTS.BIN", sd / "EXPLORER/QUESTS.BIN")
            subprocess.run([sys.executable, "tools/assets/pack_yuv_cards.py",
                            "--out-dir", sd / "CARDS"], cwd=ROOT, check=True)
            self.check_catalogue(sd)
            samples = []
            if source := os.getenv("FIELDCAM_SAMPLES"):
                samples = sorted(Path(source).resolve().glob("*.JPG"))
                self.assertTrue(samples)
                for sample in samples:
                    with Image.open(sample) as photo:
                        photo.load()
                        self.assertEqual(photo.size, (640, 480))
            subprocess.run([BUILD / "test_xyx", *samples], cwd=sd, check=True)
            for file in sd.glob("*.nv21"):
                self.assertEqual(file.stat().st_size, 115200)
                shutil.copy(file, BUILD)
            screens = "week dex choose peek found complete lab shoot frame tools album record locked settings test".split()
            grid = Image.new("RGB", (984, 1240), (76, 80, 90))
            for i, name in enumerate(screens):
                data = (sd / f"{name}.nv21").read_bytes()
                y = Image.frombytes("L", (320, 240), data[:76800])
                v, u = [Image.frombytes("L", (160, 120), data[offset::2]).resize(
                        y.size, Image.Resampling.NEAREST) for offset in (76800, 76801)]
                screen = Image.merge("YCbCr", (y, u, v)).convert("RGB")
                grid.paste(screen, (4 + i % 3 * 328, 4 + i // 3 * 248))
            grid.save(BUILD / "xyx-screen-test.png")
            self.assertIn(b"PHOTO/PHO00001.JPG", (sd / "EXPLORER/FAVS.TXT").read_bytes())
            with tempfile.TemporaryDirectory() as exports:
                out = Path(exports)
                subprocess.run([sys.executable, ROOT / "tools/journal/sync_favorites.py",
                                "--sd", sd, "--out-dir", out], check=True)
                self.assertIn(b'xmp:Rating="5"', (out / "PHO00001.JPG").read_bytes())
                with Image.open(out / "PHO00001.JPG") as tagged:
                    tagged.load()
                    self.assertEqual(tagged.size, (640, 480))
                self.assertNotIn(b'xmp:', (sd / "PHOTO/PHO00001.JPG").read_bytes())
                self.assertTrue((out / "MOV00000.AVI").is_file())
                journal = out / "journal.html"
                subprocess.run([sys.executable, ROOT / "tools/journal/export_journal.py",
                                "--sd", sd, "--out", journal], check=True)
                page = journal.read_text()
                self.assertIn("#01 LEAF", page)
                self.assertIn("#02 DIGGER", page)
                self.assertIn("#04 ZIGZAG", page)
                self.assertIn("120 Field Dex discoveries", page)


if __name__ == "__main__":
    unittest.main()
