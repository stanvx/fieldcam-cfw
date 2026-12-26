"""Read-only verification of the staged app, SD copy and optional camera samples."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import subprocess

from PIL import Image
from probe import DANGEROUS_UPDATER_NAMES

MANIFEST = Path(__file__).resolve().parents[2] / "build" / "sd_only.sha256"


def verify_card(sd: Path, manifest: Path = MANIFEST) -> int:
    sd = sd.resolve(strict=True)
    updaters = [p.name for p in sd.iterdir() if p.name.lower() in DANGEROUS_UPDATER_NAMES]
    if updaters:
        raise ValueError(f"Updater present on trial card: {updaters}")
    entries = {}
    for line in manifest.read_text().splitlines():
        digest, rel = line.split("  ", 1)
        path = sd / rel
        if not path.is_file() or sd not in path.resolve().parents:
            raise ValueError(f"Missing or linked card file: {rel}")
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError(f"Card file differs: {rel}")
        entries[rel] = digest
    if not {"EXPLORER.BIN", "EXPLORER/QUESTS.BIN"} <= entries.keys():
        raise ValueError("Incomplete app manifest")
    return len(entries)


def photo(path: Path, scale: int):
    with Image.open(path) as image:
        if image.format != "JPEG" or image.size != (640*scale, 480*scale):
            raise ValueError(f"Unexpected image format or dimensions: {image.format} {image.size}")
        image.load()


def video(path: Path):
    result = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0",
                             "-show_entries", "stream=width,height,codec_name:format=format_name",
                             "-of", "json", str(path.resolve())], check=True, capture_output=True)
    info = json.loads(result.stdout)
    stream = info["streams"][0] if info.get("streams") else {}
    if (info.get("format", {}).get("format_name") != "avi" or stream.get("codec_name") != "mjpeg"
            or (stream.get("width"), stream.get("height")) != (640, 480)):
        raise ValueError(f"Expected a 640x480 MJPEG AVI, found {stream}")
    subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-xerror", "-i", str(path.resolve()),
                    "-map", "0:v:0", "-abort_on", "empty_output", "-f", "null", "-"], check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sd", type=Path, required=True)
    parser.add_argument("--native", type=Path, help="New native JPEG")
    parser.add_argument("--enlarged", type=Path, help="New 2x JPEG")
    parser.add_argument("--video", type=Path, help="New short video")
    args = parser.parse_args()
    try:
        print(f"PASS  {verify_card(args.sd)} matching app files, no known updater")
        for scale, path in enumerate((args.native, args.enlarged), 1):
            if path:
                photo(path, scale)
                print(f"PASS  JPEG decoded at {640*scale}x{480*scale}")
        if args.video:
            video(args.video)
            print("PASS  640x480 MJPEG video decoded")
        if not all((args.native, args.enlarged, args.video)):
            print("Camera samples incomplete. Only supplied files were checked.")
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"FAIL  {exc}\n")
