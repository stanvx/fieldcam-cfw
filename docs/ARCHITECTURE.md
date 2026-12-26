# System Architecture — FieldCam CFW

> This document describes the original design. See the [XYX-4M trial guide](XYX-TRIAL.md) for implemented controls, file locations, preview effects and hardware validation status.

FieldCam CFW refactors kids'-camera firmware modding into a **generic, board-profile-driven, 7-component custom firmware platform** engineered for ~100 MHz, 2 MiB RAM, 8 KiB-cache AX329x / HX3302B (OR1K-LE) cameras.

## 1. Three-Tier Risk & Rollout Model

| Tier | Scope | Flash Risk | What Users Get |
| --- | --- | --- | --- |
| **Tier 0: Zero-Flash & Studio** | `tools/device/probe.py`, `tools/assets/`, `tools/quests/`, `studio/studio.html`, SD `/EXPLORER/` + `/MP3/` | **Zero** | Interactive 320×240 simulator to test UX & Parent Settings before flashing, compiled `ASSETS.PAK` & `QUESTS.TXT`, curated MP3 folder, verified two-pass USB flash backup |
| **Tier 1: Asset & Safe-Config Patches** | SFAT asset swaps + verified config patches (`DestBin.bin`) | **Low** (SD reversible; CH341A fallback) | Custom boot splash, muted shrill key beeps + soft shutter audio, native 640×480 capture default (kills fake 5MP/40MP upscaling), tuned GC0310 I2C init table |
| **Tier 2: Native OR1K-LE `Explorer` Engine** | Ported `hxsdk` game-slot host + `firmware/explorer/` (`EXPLORER.BIN`) + direct-to-viewfinder boot + Parent Settings | **Medium** (requires Ghidra symbol map per board) | Instant-on customizable modes (`EXPLORER`, `POINT_AND_SHOOT`, `FILM_ROLL`, `STOCK_MENU`), on-device kid-name & mode settings, non-destructive HUD, 2s `64×64` Peek Card, instant 2×3 Quest Board (`80×60` `.THM`), smart Game Gatekeeper |

## 2. Runtime & Parent Settings Customization (No Recompile Needed)

Instead of hardcoding a child's name, mode, or rules into flash, FieldCam CFW stores all personalization in the atomic 512-byte `/EXPLORER/STATE.BIN` and supports two zero-flash ways to configure it:

### A. On-Device Parent Settings Menu (Locked Behind 3s Hold Combo)
Holding **Shutter** (3.0 s on main menu) or **UP + DOWN** (3.0 s) opens the **Parent Settings** screen:
- **Owner Name (`owner_name`, up to 12 uppercase chars):** D-pad letter picker (`A-Z`, `0-9`, space, `'`) — automatically renders `"<NAME>'S CAM"` (or `"FIELD CAM"` if blank) on the boot splash and Quest Board header.
- **Camera Mode:**
  - `EXPLORER` — Boot directly to live viewfinder with active Quest HUD.
  - `POINT_AND_SHOOT` — Boot directly to clean viewfinder (zero HUD; ideal for toddlers).
  - `FILM_ROLL` — Screen-free 24-shot mystery roll counter (hides instant playback until roll is full or parent unlocks).
  - `STOCK_MENU` — Boot to the clean 4-icon ribbon (`SHOOT · QUEST · ALBUM · MUSIC`).
- **Games Gatekeeper Policy (Decoupled from Photography):**
  - `HIDDEN_HOLD` — Games hidden from menu; 3-second parent hold opens Games.
  - `LOCKED_OFF` — Games disabled completely.
  - `OPEN` — Games shown directly on menu.
  - *(Why no photo-count game unlock: tying games to photo counts incentivizes kids to spam fake floor photos. Instead, photography is its own Pokémon Snap-style **Field Dex** collection where kids discover entries and upgrade their shots!)*
- **Capture & Audio:**
  - `Photo Size`: `NATIVE 640x480` (default, crispest/fastest) or `CLEAN 1280x960`.
  - `Sound`: `SOFT SHUTTER` (gentle click + chimes, no shrill key beeps), `SILENT`, or `STOCK`.
  - `Look`: `NATURAL`, `WARM FILM`, or `RETRO B&W`.
- **Protected Actions:** `RESET QUEST`, `DELETE ALL`, and `FORMAT SD` live only inside this locked menu.

### B. Plain-Text SD-Card Override (`/EXPLORER/CONFIG.TXT`)
Parents can also drop a plain-text file on the SD card from any computer or phone — applied on next boot:
```ini
OWNER=ALEX
MODE=EXPLORER
GAMES=QUEST_REWARD
PHOTO_RES=NATIVE_VGA
SOUND=SOFT
LOOK=NATURAL
FILM_ROLL_LIMIT=24
```

## 3. Emerging-Reader UX & Controls (Visual-First)

- **Clean 4-Icon Ribbon**: `SHOOT` · `QUEST` · `ALBUM` · `MUSIC`.
- **Viewfinder Hotkeys**:
  - **Shutter (short press)**: Instant capture → saves clean, borderless full-res JPEG to `/QUESTS/YYYY-MM-DD/02_LEAF.JPG` + downsamples preview RAM buffer to `80×60` 8-bit `02_LEAF.THM` (~4.8 KB) → 1.5s `"GOT IT!"` badge + gold star + chime.
  - **Right (tap)**: **Peek Hotkey** — centered `64×64` pixel-art Target Card + big 1–2 word sight label (`LEAF`, `RED`, `CIRCLE`) for 2.0 seconds, then auto-clears.
  - **Up / Down (tap in Quest Mode)**: Cycle between the 5 quest targets in any order.
  - **Left (tap)**: Toggle HUD overlay on/off.
- **Field Dex (2×3 Pokémon Snap-Style Collection Book):**
  - Every discovery has a numbered entry (`#01 LEAF`, `#02 BUG`, `#03 FLOWER`, `#04 BARK`, `#05 CLOUD`, etc.) grouped by habitat (`BACKYARD`, `INDOOR`, `EXPLORER`, `CAMPING`).
  - **Uncaught slots** show a mystery / reference field card (using real SD-card photos from `/EXPLORER/CARDS/`, or cleanly omitting the photo if absent).
  - **Caught slots** display **the child's own captured `80×60` `.THM` photo** inside a warm collector frame — and selecting any caught entry lets them **upgrade / retake** for an even better shot!
  - Slot 6 shows total Field Dex progress (`3/20 CAUGHT`) and switches habitats.

## 4. Zero-Stutter Performance & Memory Budget

Grounded in measured HX3302B/AX329x hardware limits (~82–120 MIPS, 8 KiB I-cache, 8 KiB D-cache, 22.5 MB/s `memcpy`, 4.4 MB/s flash read):

| Subsystem | Design Choice | Budget / Cost |
| --- | --- | --- |
| **OSD Redraw** | Event-driven **dirty rectangles** (`hud_dirty_rect_t`) | `< 0.5 ms` per state change; **0 ms** on idle viewfinder frames |
| **Sprite Assets (`ASSETS.PAK`)** | Flat 8-bit palette-indexed binary + fixed directory offsets (`24×24` = 576 B, `64×64` = 4,096 B) | 28 sprites = **~131 KiB**; O(1) seek, zero decoding |
| **Quest Board Thumbnails** | Capture-time downsample from RAM preview to `80×60` `.THM` (4.8 KiB) | 5 thumbnails = **24 KiB**; Quest Board opens in `< 10 ms` |
| **Persistent State (`STATE.BIN`)** | Fixed **512-byte** binary struct (magic `FCW1`, owner name, mode, policies, 5-star mask, film roll count, 32-bit additive checksum) | Atomic write `STATE.TMP` → flush → rename |
| **Missing-SD Fallback** | Auto-generated `fallback_pack.h` (6 color swatches + 4 shapes, RLE) in flash `< 0x290000` | **< 15 KiB** in flash; degrades gracefully to Color & Shape Quest |
