# FieldCam CFW

An open, modular custom firmware platform, studio artwork & Oklab asset pipeline, printable Field Journal exporter, and interactive 320×240 simulator for **AX329x / HX3302B** kids' cameras (`XYX-4M / 0310+0310 / 3030-8`, HiMont KC02, X9S, and compatible 4 MiB SPI NOR `OR1K-LE` boards).

Built around **tactile craft, zero gimmicks, and safety-gated engineering**: calm acoustic feedback, unmistakable studio enamel iconography, a Pokémon Snap–style **Field Dex** collection model, a 64-pixel YUV **Color Lab**, and strict binary safety fences.

<p align="center">
  <img src="docs/design/mocks/01_main_menu.png" width="320" alt="FieldCam 6-Mode Enamel Main Menu" />
  <img src="docs/design/mocks/05_styles_and_frames.png" width="320" alt="30x Styles and Transparent Botanical Frame" />
</p>
<p align="center">
  <img src="docs/design/mocks/03_quest_board.png" width="320" alt="Field Dex Collection Grid" />
  <img src="docs/design/mocks/09_color_lab_monster.png" width="320" alt="Color Lab Hungry Monster YUV Reticle" />
</p>

## Status & Clear Tier Separation

FieldCam CFW separates **what runs on physical hardware today** from **verified host C99 engines & Tier 2 native bringing-up**:

| Layer | Status | What It Does |
| --- | --- | --- |
| **USB Backup & Recon** (`tools/device/`) | **Hardware-verified on `XYX-4M`** | Read-only USB probe (`1908:3283`) + zero-soldering two-pass 4 MiB SPI dump (`Video050Loader` + SHA-256-pinned `ThunderSE.elf`, verified identical reads on Zbit `ZB25VQ32`) |
| **Tier 1: Complete Studio Theme (`DestBin.bin`)** | **Flashed & verified on `XYX-4M`** | Asset-only resource swap (0 code/header/table bytes changed in the image): studio Boot Splash, 6-icon pixel-aligned Enamel Main Menu, glowing NV21 gold focus ring, USB Connected, Low Battery, Settings, Music, Play/Tetris backdrops, 5 transparent-center 640×480 Photo Frames, and warm 16 kHz acoustic shutter WAV. *(Requires Pillow; see brick & privacy notice below.)* |
| **Field Journal Exporter** (`tools/journal/`) | **Working today on stock & CFW SD cards** | 100% read-only offline Python stdlib exporter generating a print-ready A4/Letter scrapbook & fridge sticker sheet from `/PHOTO/` or `/QUESTS/` + `STATE.BIN` |
| **Interactive 320×240 Studio** (`build/studio.html`) | **Working today in any browser** | Test-drive the 6-mode menu, Field Dex, 6 Photo Styles, 5 transparent 30× Frames, missing-SD-card omission, Parent Settings, and live `/EXPLORER/CONFIG.TXT` generation |
| **Native C99 Engines** (`firmware/`) | **Host-verified (`-std=c99 -pedantic-errors`)** | Allocation-free C99 modules for 512-byte `FCW3` `STATE.BIN` (256-entry Field Dex, customizable owner name, `NATIVE_VGA`/`CLEAN_2X`/`5MP`, 6 Styles, 6 Frames), 44× dirty-rect HUD, 64-pixel zero-copy NV21 YUV Color-Sensing Engine (512 B dual Daylight/Indoor BT.601 LUTs), 3s Parent Gatekeeper, Zero-Delete Album, 3-2-1 Selfie Timer, 10s Music Dimmer, 3-min Sleep, and Stop-Motion |
| **Tier 2: Native OR1K-LE Execution** | **Mapped (`RAM = file + 0x01FFDE00`), next** | Phase 2A: 3-second hold Games Gatekeeper + Zero-Delete Album; Phase 2B: SD-resident `EXPLORER.BIN` (`hxsdk`-compatible) so Field Dex & Color Lab run natively with zero brick risk |

## Quick Start (`fieldcam` CLI)

```bash
# 1. Inspect a connected camera & SD card (100% read-only)
python3 tools/fieldcam.py probe

# 2. Build assets, Oklab cards, quests, 320x240 simulator & run all C99 + Python tests
make check

# 3. Export a printable Field Journal scrapbook from a mounted SD card
python3 tools/fieldcam.py journal --sd "/Volumes/NO NAME" --out build/journal.html

# 4. Analyze your own 4 MiB stock dump (locates SFAT, updater, and GC0310 I2C tables)
python3 tools/fieldcam.py analyze firmware/dumps/xyx4m_stock_original.bin

# 5. Build a safety-verified Tier 1 DestBin.bin (requires Pillow: pip install Pillow)
python3 tools/fieldcam.py build-tier1 --all
python3 tools/fieldcam.py build-tier1 --slot main_menu
```

> **Brick & Privacy Notice:** `DestBin.bin` overwrites the full 4 MiB SPI flash from `0x000000` (including the bootloader) — an interrupted flash or dead battery can brick the camera, requiring a CH341A SPI programmer + your verified stock backup to recover. Your built `DestBin.bin` also contains your camera's internal photo store (`0x1E0000+`): **keep it private and never share or upload it.**

## Key 2026 Engineering Highlights

- **Zero-Brick Safety Fences:** [patch_manifest.py](tools/fw/patch_manifest.py) parses the 60-entry resource table at `0x070a00`, blocks any write to the boot header (`0x000000..0x000200`), `DestBin.bin` updater (`0x016000..0x018500`), resource table, or internal photo store (`0x1E0000..0x400000`), and enforces strict errors even under `python -O`.
- **Perceptual Oklab Card Pipeline:** [card_pack.py](tools/assets/card_pack.py) quantizes `24×24` + `64×64` picture-book clues into exact 4,680-byte `FCRD` v1 SD cards with **32.7% lower mean colour error** than sRGB Floyd-Steinberg and zero diffusion grain. Missing SD cards cleanly omit the image slot.
- **44× HUD Render Reduction:** [hud_renderer.c](firmware/explorer/hud_renderer.c) uses fine-grained dirty rects (`576 px` isolated badge updates vs `25,364 px`) and unsigned wrap-safe elapsed timers for 8 KiB-cache hardware.
- **Microsecond 64-Pixel YUV Color Engine:** [color_engine.c](firmware/color_engine/color_engine.c) samples an `8×8` center ROI directly from borrowed NV21 preview memory using a 512-byte dual Daylight/Indoor BT.601 UV LUT (zero floats, zero muddy averaging) powering **Paint-by-World**, **Hungry Monster**, **Color Alchemy**, **Rainbow Rush**, and **Chameleon Run**.

## Repository Map

```text
fieldcam-cfw/
├── boards/                 # Hardware profiles (xyx-4m-0310, kc02-v1, hx3302b-x9s)
├── profiles/               # Shareable default presets
├── assets/                 # Studio enamel menu icons, 30x transparent frames, picture-book cards, acoustic WAVs
├── docs/                   # Hardware recon, 5-repo synthesis, UX spec, Color Lab, 2026 optimization audit
├── firmware/
│   ├── explorer/           # Strict C99 state, 44x dirty-rect HUD, gatekeeper, ergonomics & stop-motion
│   ├── color_engine/       # Strict C99 64-pixel NV21 YUV color-sensing engine & dual BT.601 LUTs
│   └── capture/            # Strict C99 VGA psychovisual DQT, Laplacian sharpness gate, 48B shake, CLUT & PCM synth
├── quests/                 # Habitat packs + 120-entry master catalog (catalog_120.json)
├── studio/                 # Interactive 320x240 browser simulator
├── tools/                  # Unified fieldcam.py CLI, device probe/loader, analyzer, Oklab packer, journal exporter
└── tests/                  # Native C99 (-pedantic-errors) + Python unittest suites
```

## Documentation Index

- [docs/OPTIMIZATION-AUDIT-2026.md](docs/OPTIMIZATION-AUDIT-2026.md) — Full 2026 performance, Oklab, safety, and Tier 2 audit
- [docs/HARDWARE-RECON.md](docs/HARDWARE-RECON.md) — Live USB, SD card, `VIDEO.LST`, and sensor findings
- [docs/REFERENCE-SYNTHESIS.md](docs/REFERENCE-SYNTHESIS.md) — Comparative matrix of the 5 upstream reverse-engineering projects
- [docs/COLOR-GAMES-ENGINE.md](docs/COLOR-GAMES-ENGINE.md) — 64-pixel YUV Color-Sensing Engine & 5 real-world games
- [docs/design/UX-SPEC.md](docs/design/UX-SPEC.md) — 320×240 visual system, palette, and missing-card specification
- [docs/SAFETY-AND-RECOVERY.md](docs/SAFETY-AND-RECOVERY.md) — Brick-prevention invariants & CH341A / SOIC-8 recovery runbook

## Licence

MIT — see [LICENSE](LICENSE). Stock firmware dumps are copyrighted by their manufacturers and are strictly gitignored and never distributed here.
