"""Run the device UI in an isolated FAT-shaped folder. Use the shipping artwork."""
from pathlib import Path
from PIL import Image
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"


class DeviceUITest(unittest.TestCase):
    def test_journeys(self):
        with tempfile.TemporaryDirectory() as folder:
            sd = Path(folder)
            for d in ("EXPLORER", "MP3", "PHOTO", "VIDEO"):
                (sd / d).mkdir()
            for name in ("MP3/A.MP3", "MP3/B.MP3", "VIDEO/MOV00000.AVI"):
                (sd / name).touch()
            for name, scale in (("native", 1), ("enlarged", 2), ("wrong", 4)):
                Image.new("RGB", (640*scale, 480*scale), (120, 87, 62)).save(sd / f"{name}.jpg")
            (sd / "truncated.jpg").write_bytes((sd / "native.jpg").read_bytes()[:-2])
            (sd / "EXPLORER/CONFIG.TXT").write_text("OWNER=SAM\nPHOTO_RES=5MP\n")
            shutil.copyfile(BUILD / "QUESTS.BIN", sd / "EXPLORER/QUESTS.BIN")
            subprocess.run([sys.executable, "tools/assets/pack_yuv_cards.py",
                            "--out-dir", sd / "CARDS"], cwd=ROOT, check=True)
            subprocess.run([BUILD / "test_xyx"], cwd=sd, check=True)
            for file in sd.glob("*.nv21"):
                self.assertEqual(file.stat().st_size, 115200)
                shutil.copy(file, BUILD)
            screens = "home shoot frame dex peek found album record music tools lab settings".split()
            grid = Image.new("RGB", (984, 992), (76, 80, 90))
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
                self.assertIn("#01 LEAF", journal.read_text())


if __name__ == "__main__":
    unittest.main()
