# FieldCam CFW

An open, modular custom firmware toolkit, visual-first scavenger hunt engine, pixel-art asset pipeline, and interactive 320×240 simulator for AX329x / HX3302B kids' cameras (`XYX-4M / 0310+0310 / 3030-8`, HiMont KC02, X9S, and similar 4 MiB SPI NOR OR1K-LE boards).

Designed to turn cheap white-label kids' cameras into calm, fast, customizable explorer cameras — **without recompiling firmware to change a child's name, camera mode, game policy, or daily quests.**

## What Makes FieldCam CFW Shareable & Customizable

1. **Board-Profile Driven (`boards/*.json`):** Separate hardware definitions (`xyx-4m-0310`, `kc02-v1`, `hx3302b-x9s`) from the UX and firmware engine. Run `make probe` + `tools/fw/analyze.py` on any compatible camera to generate a new board profile.
2. **On-Device Parent Settings & `/EXPLORER/CONFIG.TXT`:** Locked behind a 3-second parent hold combo, parents can customize everything right on the camera (or drop a plain-text `CONFIG.TXT` on the SD card):
   - **Owner Name & Boot Banner** (e.g., `SAM'S CAM`, `EXPLORER` — editable via D-pad letter picker or `CONFIG.TXT`, persisted in `STATE.BIN`)
   - **Camera Mode:** `EXPLORER` (instant viewfinder + Quest HUD), `POINT_AND_SHOOT` (pure toddler-friendly viewfinder), `FILM_ROLL` (24-shot screen-free mystery roll), or `STOCK_MENU` (4-icon ribbon)
   - **Games Policy (Decoupled from Photography):** `HIDDEN_HOLD` (3s parent override), `LOCKED_OFF`, or `OPEN` — photography uses a Pokémon Snap-style **Field Dex** collection (`#01 LEAF`, `#02 BUG`, etc.) where kids collect and upgrade their own real photos instead of cheesing a reward unlock
   - **Photo & Sound:** `NATIVE_VGA` (640×480, kills fake megapixel upscaling) vs `CLEAN_2X` (1280×960); `SOFT_SHUTTER` vs `SILENT` vs `STOCK`; creative look presets (`NATURAL`, `WARM_FILM`, `RETRO_BW`)
3. **Zero-Stutter Architecture:** Built for ~100 MHz, 2 MiB RAM, 8 KiB I/D-cache hardware — event-driven dirty-rect 320×240 OSD, flat O(1) `ASSETS.PAK` sprites, instant `80×60` `.THM` Quest Board thumbnails, atomic checksummed 512-byte `STATE.BIN`, and a `< 15 KiB` embedded flash fallback pack when no SD card is inserted.

## Live Hardware Verified on Connected Reference Unit (`XYX-4M`)

| Signal | Observed Value | Significance |
| --- | --- | --- |
| Version dialog | `XYX-4M / 0310+0310 / 3030-8` | 4 MiB SPI NOR (`4M`), dual GalaxyCore `GC0310` VGA sensors (`0310+0310`), 2.0" `ST3030`-family 320×240 LCD (`3030-8`) |
| USB VID:PID | `1908:3283` (`Generic` / `GENERAL - AUDIO`) | Matches `kc02-fw-mod` AX329x USB mass-storage stack (Interface 4 MSC + UVC + UAC) |
| SD Card Layout | `PHOTO/PHO00000.JPG`, `VIDEO/MOV00000.AVI`, `MP3/`, `VIDEO.LST` | Confirms built-in MP3 player and 8-byte `VIDEO.LST` media index |
| Stock Photo Output | `2560×1920` JFIF (~165 KB, no EXIF) | **Fake 5 MP upscale** from 640×480 VGA sensor — primary cause of soft photos and save lag |

## Repository Structure

```text
fieldcam-cfw/
├── boards/                 # Hardware profiles (xyx-4m-0310, kc02-v1, hx3302b-x9s)
├── profiles/               # Shareable build/SD default presets (default-explorer.json)
├── docs/                   # Hardware recon, 5-repo synthesis, architecture, GC0310 tuning, safety
├── tools/
│   ├── device/             # Read-only USB + SD probe (probe.py) & safe loader backup wrapper
│   ├── fw/                 # 4 MiB AX329x/SFAT firmware analyzer & one-change-per-flash patch engine
│   ├── assets/             # 256-color pixel-art generator, ASSETS.PAK compiler & 15 KiB flash fallback
│   └── quests/             # Emerging-reader quest validator & QUESTS.TXT / QUESTS.BIN compiler
├── quests/packs/           # Editable starter quest packs (backyard, indoor, explorer_mix, camping)
├── firmware/explorer/      # Portable C99 engine (STATE.BIN, CONFIG.TXT, Parent Settings, HUD, Gatekeeper)
├── studio/                 # Interactive 320x240 browser simulator driven by real compiled assets/quests
└── tests/                  # Automated Python + native C verification suite
```

## Quick Start

```bash
# 1. Inspect a connected camera & SD card (100% read-only)
make probe

# 2. Build ASSETS.PAK, 15 KiB flash fallback header, compiled quests, C engine & simulator
make build

# 3. Run the full verification suite (native C tests + Python unit tests)
make check
```

## Documentation Index

- [docs/HARDWARE-RECON.md](docs/HARDWARE-RECON.md) — Live USB, SD card, `VIDEO.LST`, and sensor findings
- [docs/REFERENCE-SYNTHESIS.md](docs/REFERENCE-SYNTHESIS.md) — Comparative matrix of all 5 reference projects
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — 7-component architecture, Parent Settings customization, cache budget & UX
- [docs/PHOTO-QUALITY-GUIDE.md](docs/PHOTO-QUALITY-GUIDE.md) — Killing fake upscaling and tuning the GC0310 I2C init table
- [docs/SAFETY-AND-RECOVERY.md](docs/SAFETY-AND-RECOVERY.md) — Brick-prevention invariants and CH341A / SOIC-8 recovery runbook
