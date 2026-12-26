"""Read-only check of the card after a flash: no updater left, app files intact, samples decode."""
from __future__ import annotations

import argparse
import hashlib
from io import BytesIO
import json
from pathlib import Path
import subprocess

from PIL import Image
from probe import DANGEROUS_UPDATER_NAMES

MANIFEST = Path(__file__).resolve().parents[2] / "build" / "sd_card.sha256"


def verify_card(sd: Path, manifest: Path = MANIFEST) -> int:
    sd = sd.resolve(strict=True)
    updaters = [p.name for p in sd.iterdir() if p.name.lower() in DANGEROUS_UPDATER_NAMES]
    if updaters:
        raise ValueError(f"Updater present, so the camera would flash again at power-on: {updaters}")
    entries = {}
    for line in manifest.read_text().splitlines():
        digest, rel = line.split("  ", 1)
        if rel.lower() in DANGEROUS_UPDATER_NAMES:
            continue  # Staged for the flash, then removed
        path = sd / rel
        if not path.is_file() or sd not in path.resolve().parents:
            raise ValueError(f"Missing or linked card file: {rel}")
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError(f"Card file differs: {rel}")
        entries[rel] = digest
    if not {"ARCADE.BIN", "EXPLORER/QUESTS.BIN"} <= entries.keys():
        raise ValueError("Incomplete app manifest")
    return len(entries)


def photo(path: Path, scale: int):
    with Image.open(path) as image:
        if image.format != "JPEG" or image.size != (640*scale, 480*scale):
            raise ValueError(f"Unexpected image format or dimensions: {image.format} {image.size}")
        image.load()


def decode_packets(file, packets, size):
    frames = padding = 0
    for packet in packets:
        pos, n = int(packet.get("pos", -1)), int(packet.get("size", -1))
        if pos < 8 or not 0 < n <= 4*1024*1024:
            raise ValueError("Invalid AVI packet bounds")
        file.seek(pos-8)
        header, payload = file.read(8), file.read(n)
        if len(payload) != n or int.from_bytes(header[4:], "little") != n:
            raise ValueError("Truncated AVI packet")
        # XYX writes a whole empty sector for a repeated video tick.
        if frames and header[:4] == b"00dc" and n == 504 and not any(payload):
            padding += 1
            continue
        with Image.open(BytesIO(payload)) as image:
            if image.format != "JPEG" or image.size != size:
                raise ValueError("Unexpected MJPEG frame")
            image.load()
        frames += 1
    if not frames:
        raise ValueError("No decodable video")
    return frames, padding


def video(path: Path, size=(640, 480)):
    result = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_packets",
                             "-show_entries", "stream=width,height,codec_name,nb_frames:format=format_name:packet=size,pos",
                             "-of", "json", str(path.resolve())], check=True, capture_output=True)
    info = json.loads(result.stdout)
    stream = info["streams"][0] if info.get("streams") else {}
    packets = info.get("packets", [])
    if (info.get("format", {}).get("format_name") != "avi" or stream.get("codec_name") != "mjpeg"
            or (stream.get("width"), stream.get("height")) != size
            or int(stream.get("nb_frames", 0)) != len(packets)):
        raise ValueError(f"Expected complete {size} MJPEG AVI, found {stream}")
    with path.open("rb") as file:
        return decode_packets(file, packets, size)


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
            frames, padding = video(args.video)
            print(f"PASS  640x480 MJPEG, {frames} decoded frames and {padding} empty sectors")
        if not all((args.native, args.enlarged, args.video)):
            print("Camera samples incomplete. Only supplied files were checked.")
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"FAIL  {exc}\n")
