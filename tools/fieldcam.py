#!/usr/bin/env python3
"""Unified FieldCam CFW CLI (`python3 tools/fieldcam.py <command>`).

Commands:
  probe        Read-only hardware & SD card inspection
  check-trial  Check a no-updater SD bundle and decode optional camera samples
  analyze      Inspect a 4 MiB AX329x/HX3302B firmware dump
  pack-cards   Compile picture-book/photo PNGs into Oklab SD .CRD cards
  journal      Export a printable Field Journal scrapbook from an SD card
  studio       Build the interactive 320x240 browser simulator
  build-tier1  Build a safety-verified Tier 1 DestBin.bin for XYX-4M
"""

from __future__ import annotations

from pathlib import Path
import subprocess
import sys

REPO_ROOT = Path(__file__).resolve().parent.parent

COMMANDS = {
    "check-trial": REPO_ROOT / "tools" / "device" / "check_trial.py",
    "probe":       REPO_ROOT / "tools" / "device" / "probe.py",
    "analyze":     REPO_ROOT / "tools" / "fw" / "analyze.py",
    "pack-cards":     REPO_ROOT / "tools" / "assets" / "card_pack.py",
    "journal":        REPO_ROOT / "tools" / "journal" / "export_journal.py",
    "sync-favorites": REPO_ROOT / "tools" / "journal" / "sync_favorites.py",
    "studio":         REPO_ROOT / "studio" / "build_studio.py",
    "build-tier1": REPO_ROOT / "tools" / "fw" / "build_xyx4m_tier1.py",
}


def main(argv: list[str] | None = None) -> int:
    args = sys.argv[1:] if argv is None else argv
    if not args or args[0] in ("-h", "--help"):
        print("Usage: fieldcam.py <command> [args...]")
        print("Commands:", ", ".join(sorted(COMMANDS)))
        return 0
    cmd = args[0]
    if cmd not in COMMANDS:
        print(f"Unknown command: {cmd!r}. Valid: {', '.join(sorted(COMMANDS))}", file=sys.stderr)
        return 2
    python = str(REPO_ROOT / ".venv" / "bin" / "python")
    if not Path(python).is_file():
        python = sys.executable
    return subprocess.call([python, str(COMMANDS[cmd]), *args[1:]])


if __name__ == "__main__":
    raise SystemExit(main())
