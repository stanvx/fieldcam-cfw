"""Make an offline FieldCam scrapbook. Open the HTML and print or save as PDF."""

import argparse
import base64
from datetime import date
from html import escape
import os
from pathlib import Path
import re
import struct
import sys
import tempfile


def valid_state(path):
    if path.is_symlink() or not path.is_file():
        return None
    with path.open("rb") as source:
        data = source.read(513)
    # Match fieldcam_state_t and fc_state_validate in firmware/explorer.
    if (len(data) != 512 or data[:6] != b"FCW3\x03\x00"
            or any(v >= limit for v, limit in zip(data[24:30], (5, 3, 3, 3, 6, 6)))
            or b"\0" not in data[8:24] or data[34] >= 5 or sum(data[:508]) != struct.unpack_from("<I", data, 508)[0]):
        print(f"Ignoring invalid {path.name}", file=sys.stderr)
        return None
    return data


def read_state(sd, labels=None):
    folder = sd / "EXPLORER"
    if folder.is_symlink():
        return None
    for path in ("DEX.BIN", "DEX.BAK", "STATE.BIN", "STATE.BAK"):
        data = valid_state(folder / path)
        if data:
            break
    else:
        return None
    compact = path.startswith("DEX.")
    owner = data[8:20].split(b"\0")[0].decode("ascii", "replace").strip()
    total = struct.unpack_from("<H", data, 36)[0]
    caught = sum(bin(byte).count("1") for byte in data[40:72])
    packs = folder / "QUESTS.BIN"
    if labels is not None and packs.is_file() and not packs.is_symlink():
        with packs.open("rb") as source:
            clues = source.read(8 + 28*92 + 1)
        if (clues[:6] in (b"WQST\x01\x00", b"WQST\x02\x00") and len(clues) >= 8
                and len(clues) == 8 + int.from_bytes(clues[6:8], "little") * 92):
            for pack in range(clues[6]):
                for slot in range(5):
                    sid, word = struct.unpack_from("<H4x10s", clues, 20 + 92*pack + 16*slot)
                    if not 1 <= sid <= (144 if compact else 87) or not data[40+sid//8] & (1 << (sid % 8)):
                        continue
                    if compact:
                        n = int.from_bytes(data[72+(sid-1)*3:72+sid*3], "little")
                        if not 1 <= n <= 100000:
                            continue
                        name = f"PHO{n-1:05}"
                    else:
                        digits = data[72+(sid-1)*5:72+sid*5]
                        if not digits.isdigit():
                            continue
                        name = "PHO" + digits.decode()
                    labels.setdefault(name, f"#{slot+1:02} " + word.split(b"\0")[0].decode("ascii", "replace"))
    return owner, total, caught


def photos(sd, labels=None):
    stock = sd / "PHOTO"
    quests = sd / "QUESTS"
    folders = [stock]
    if not quests.is_symlink() and quests.is_dir():
        folders.extend(quests.iterdir())
    for folder in folders:
        if folder.is_symlink() or not folder.is_dir():
            continue
        day = None
        if folder != stock:
            try:
                day = date.fromisoformat(folder.name)
            except ValueError:
                continue
        for path in folder.iterdir():
            if (path.name.startswith(".") or path.suffix.lower() not in (".jpg", ".jpeg")
                    or path.is_symlink() or not path.is_file()):
                continue
            label = (labels or {}).get(path.stem.upper(), path.stem)
            if day:
                label = re.sub(r"^(\d+)_", r"#\1 ", label).replace("_", " ")
            yield day or date.fromtimestamp(path.stat().st_mtime), path, escape(label)


STYLE = """
:root{color:#183e34;background:#f8f1df;font:16px Georgia,serif}
body{max-width:940px;margin:auto;padding:4%;overflow-wrap:anywhere}
header,section{text-align:center;border-block:4px double;padding:1em 0;margin-bottom:2em}
small,time,p{font: bold .8rem/1.5 system-ui,sans-serif;letter-spacing:.08em}
small{color:#994129;text-transform:uppercase}
h1,h2{margin:.3em 0;letter-spacing:.03em}
h1{font-size:clamp(1.7rem,5vw,3.1rem)}
main,aside{display:grid;gap:1.6rem;grid-template-columns:repeat(auto-fit,minmax(min(100%,300px),1fr))}
figure{margin:0;padding:4% 4% 6%;background:#fffefa;border:1px solid #dacdb4;
box-shadow:1px 5px 10px #42371e20;position:relative}
figure:before{content:"";position:absolute;top:-.55em;left:36%;width:28%;height:1.25em;
background:#e9bd69bc;transform:rotate(-3deg)}
img{display:block;width:100%;aspect-ratio:4/3;object-fit:contain;background:#faf7ef}
figcaption{display:flex;align-items:center;justify-content:space-between;gap:1em;
margin-top:.8em;font-size:1.25rem;font-weight:bold}
time{font-size:.75rem;white-space:nowrap}
section{margin-top:3em}
aside{grid-template-columns:repeat(auto-fit,minmax(min(100%,170px),1fr));gap:1em}
article{text-align:center;border:2px dashed;border-radius:2em;padding:1em .5em;
background:#ffedbf;outline:1px solid;outline-offset:-7px}
article:nth-child(even){background:#dcebdc}
strong{display:block;font-size:1.25em;margin:.3em 0}
@page{size:auto;margin:12mm}
@media print{
 body{padding:0;font-size:10pt;print-color-adjust:exact;-webkit-print-color-adjust:exact}
 :root{background:white}
 header{margin-bottom:6mm}h1{font-size:22pt}
 main{grid-template-columns:repeat(2,minmax(0,1fr));gap:6mm}
 figure,article{break-inside:avoid;box-shadow:none}
 section{break-before:page;margin:0 0 6mm}
 aside{grid-template-columns:repeat(3,minmax(0,1fr));gap:4mm}
}
"""


def render(out, title, state, entries):
    owner, total, caught = state or ("", None, None)
    heading = escape((owner + "'S " if owner else "") + title, quote=False)
    summary = "1 photo" if len(entries) == 1 else f"{len(entries)} photos"
    if state:
        discovery = "discovery" if caught == 1 else "discoveries"
        summary += f" · {total} taken on camera · {caught} Field Dex {discovery}"
    else:
        count = len({label for _, path, label in entries if path.parent.name != "PHOTO"})
        noun = "entry" if count == 1 else "entries"
        summary += f" · {count} Field Dex {noun} on card"
    out.write(f"""<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>{heading}</title><style>{STYLE}</style>
<body><header><small>✦ FieldCam · {date.today()} ✦</small>
<h1>{heading}</h1><p>{summary}</p></header>
""")
    if not entries:
        out.write("<h2>No photos yet</h2><p>Take a photo, then export the folder containing "
                  "PHOTO/*.JPG or QUESTS/YYYY-MM-DD/*.JPG.</p>")
    else:
        out.write("<main>")
        for day, path, label in entries:
            out.write(f'<figure><img alt="{label}" src="data:image/jpeg;base64,')
            out.write(base64.b64encode(path.read_bytes()).decode("ascii"))
            out.write(f'"><figcaption>{label}<time>{day}</time></figcaption></figure>\n')
        out.write("</main><section><small>Cut along the dashed lines</small>"
                  "<h2>Fridge stickers</h2></section><aside>")
        for day, path, label in entries:
            badge = "Field Dex" if path.parent.name != "PHOTO" or label.startswith("#") else "Explorer"
            out.write(f"<article><small>★ {badge} ★</small><strong>{label}</strong>"
                      f"<time>{day}</time></article>\n")
        out.write("</aside>")
    out.write("</body></html>\n")


def export(sd, output, title):
    sd = sd.resolve(strict=True)
    if not sd.is_dir():
        raise ValueError("--sd must be a directory")
    # Check filesystem identity too, including case aliases on macOS.
    parent = output.parent.resolve(strict=True)
    if (output.is_symlink() or (output.exists() and output.stat().st_nlink > 1)
            or any(sd.samefile(p) for p in (parent, *parent.parents))):
        raise ValueError("Choose an output file outside the SD card, without links")
    labels = {}
    state = read_state(sd, labels)
    entries = sorted(photos(sd, labels))
    with tempfile.TemporaryDirectory(dir=parent) as staging:
        draft = Path(staging) / "journal.html"
        with draft.open("w", encoding="utf-8") as out:
            render(out, title, state, entries)
        os.replace(draft, parent / output.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sd", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--title", default="FIELD JOURNAL")
    args = parser.parse_args()
    try:
        export(args.sd, args.out, args.title)
    except (OSError, ValueError, RuntimeError) as error:
        parser.error(str(error))
