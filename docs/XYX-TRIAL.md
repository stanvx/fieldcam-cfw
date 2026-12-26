# XYX-4M firmware specification

Applies only to the captured XYX-4M / 0310+0310 / 3030-8 revision. Building never flashes anything.

| Layer | Behaviour | Evidence |
| --- | --- | --- |
| Everyday use | Power-on opens the native camera. Back opens the original 2×3 menu. Camera, video, gallery, settings and music are the factory code with new artwork. Defaults are 1280×960 photos and 640×480 video. | The verifier rebuilds the image from stock and allows only listed changes. The smoke test dispatches all six menu positions with zero app opens. |
| Games | The original carousel holds eight tiles: Field Dex, Colour Lab, Studio, Snake, Sokoban, Maze, Planes, Tetris. Left and Right slide and wrap. OK opens one and Back returns to the same tile. | The smoke test runs the patched carousel code: every slide, wrap, resume, exit and allocation failure. |
| Resident code | 1.7 KB in one stock function that has no caller. It loads two tiles at a time (stock kept five in RAM), applies the parent lock and starts ARCADE.BIN. | `tools/fw/build_xyx4m_tier2.py` lists every changed word next to the stock word and refuses any mismatch. |
| Artwork | 22 resource slots are themed at their original sizes and offsets. Three new Games tiles use the free tails of slots 0, 30 and 56. The five stock tiles are unchanged. | The verifier checks each picture, tile and protected range. |
| Privacy | A dump or DestBin.bin holds the camera's internal photos. Never share or upload either. Flashing restores the internal photo store from the original dump. | Protected range 0x1E0200 to the end. |

ARCADE.BIN lives on the card. Without it, or with a damaged copy, the three new tiles return to Games and everything else works.

## Build and test

Use Pillow in the project virtual environment. Set `OR1KLE_PREFIX` if the toolchain is elsewhere. The private build needs the original dump in `firmware/dumps/xyx4m_stock_original.bin`.

```sh
FIELDCAM_OWNER=SAM sh firmware/xyx4m/build_tier2.sh
```

It runs `make check`, compiles and links, checks relocation against two independent links, rebuilds every allowed flash change against stock and stages `build/sd_card/` with a SHA-256 manifest.

The two CPU tests need a trusted checkout of andrewspode/hx3302b-x9s-camera at 09d0343ace0f2f02429b4fb3756a3af630218420. They execute the compiled code with simulated memory, card, camera and display.

```sh
sed '/^main()$/d' "$HX/sdk/hxsdk/emu.py" > build/emu_core.py
PYTHONPATH=build .venv/bin/python tools/fw/xyx_smoke.py "$NATIVE_640x480_JPEG"
PYTHONPATH=build .venv/bin/python tools/fw/xyx_update_smoke.py
```

The second replays the factory updater on in-memory flash: header sector last, then a read-back of all 4 MiB. Neither tests sensor timing, cache behaviour or flash hardware. Set FIELDCAM_SAMPLES to a folder of native JPEGs to replay them through the C tests. Never commit those files.

`build/xyx-screen-test.png` shows the C-rendered screens. `build/xyx4m_tier1_preview/` holds the native artwork and the Games tiles.

## Flash

The camera flashes itself whenever `DestBin.bin` is in the root of the card at power-on, then switches off. The updater has no version check, so the file must come off the card afterwards.

1. Back up the card. Copy everything in `build/sd_card/` to it and keep PHOTO, VIDEO and EXPLORER.
2. Charge the camera. **Losing power during the update can leave it needing an external programmer.**
3. Put the card in and power on. Wait for "Upgrading" to finish and the camera to switch off.
4. Take the card out, delete `DestBin.bin` on a computer, put it back and power on.
5. `python3 tools/fieldcam.py check-trial --sd "$CARD"` confirms the updater is gone and the app files match.

Rollback: the updater runs before any patched code, so the original dump saved as `DestBin.bin` restores stock the same way.

Existing progress wins over defaults. New saves go to EXPLORER/DEX.BIN with a verified previous copy in DEX.BAK.

## Field Dex

The executable embeds the full clue list. The SD copy of QUESTS.BIN supplies the desktop journal. The game still opens when this copy is missing or damaged. Each saved clue shows a star and its linked photo loads into the board one thumbnail per idle tick. Missing photos leave the illustration visible.

**This Week** offers five pictures every Monday through Sunday, using the camera clock. The 24-week rotation covers all 120 pictures before repeating. At least two picks each week come from Backyard, Indoor, Kitchen, Living, Toys or Shapes. A toy, picture in a book or drawing can count. No streak, deadline or locked activity depends on completing the five.

- Choose **All 120** to preview any page. Left and Right turn one page. Up and Down jump six. OK picks the page and Back cancels. The twelve habitats have two pages each. The four earlier hunts follow them.
- Choose any picture, then take a photo. Weekly picks earn stars even from a habitat page. Quick retakes update the link and leave the original photo on the card. Back from a habitat returns to the weekly board.
- The upper count is page progress. The lower count covers the 120 distinct catalogue pictures. Classic hunts reuse the same IDs. Their five extra challenges stay outside that total.
- An unset clock before 2024 opens the full catalogue. Check the camera date if the weekly picks are missing or stale. On the device, confirm a Sunday restart retains stars and Monday changes the five while preserving previous finds and photo links. The desktop Studio uses the computer's local calendar.

The tests write `build/field-dex.png` from all 120 packed pictures. The bottom row of `build/xyx-screen-test.png` shows the weekly board, page chooser and completed hunt.

## Check on the camera

| Screen | Controls and checks |
| --- | --- |
| Power-on | The live camera appears. Back opens the menu. Take a photo and a video, then open both in the gallery. |
| Games | Slide right through all eight tiles and wrap to Field Dex, then left. Open and leave each one. |
| Field Dex | OK on a picture opens the finder. Right peeks for two seconds, Left toggles the overlay, Up and Down change target. OK saves a clean photo and earns one star. Reopen a clue to review or retake; a retake keeps the old JPEG. Repeat after a power cycle. |
| Colour Lab | Left or Right switches Monster, Paint and Alchemy. Up selects daylight, Down indoors. A stable target colour locks and a different colour fails. Check under real light. |
| Studio | Left flips the lens. Up opens Album, Down opens Video, Right opens Tools. OK saves a photo. Borders and looks appear only on the preview. |
| Studio → Album | Left and Right browse photos and clips. Up toggles a favourite. OK hearts a photo or plays a clip. There is no delete or format in the app. |
| Studio → Down | OK starts and stops recording. It stops at ten minutes, 1 GiB or the card reserve. |
| Studio → Tools → Parents | Hold OK for three seconds. Games: Open plays the five originals freely, Parent asks for the same hold when one is chosen, Off keeps them closed until a parent changes it. Field Dex, Colour Lab and Studio stay open. The hold deters a child; it is not a password. |
| Errors | A numbered error names the failed step, and `EXPLORER/LOG.TXT` holds the photo and picture steps of the last session. PHOTO ERROR: 1 card, 2 create file, 3 name, 4 encoder. SAVE ERROR: 1 open, 2 start of file, 3 size, 4 end of file, 5 name. FILE ERROR: 1 open, 2 decode, 3 list. |
| Recovery | Without the card, or with ARCADE.BIN missing, the three new tiles return to Games. The camera and the five original games still work. |

The app requests an 8-bit baseline JPEG at **2×** (1280×960) by default. **1×** saves at the native 640×480. Enlarging the saved file adds no sensor detail. Legacy 4MP and 5MP selections fall back to native. The app checks the encoded dimensions and end marker before recording a find.

While the app's finder is open, it uses gentler sharpening on the GC0310 if the expected factory value is present. It restores that value on exit. Studio → Tools → Photo Test still compares the factory setting with gentler sharpening and shorter exposure limits. The board routines, physical timing, audio, preview and actual files still require camera tests.

Reattach the card and pass fresh sample paths to decode them. The Studio video check uses ffprobe and Pillow. It decodes every JPEG and reports the exact 504-byte empty sectors used in these AVI recordings separately. Verify audio independently.

```sh
python3 tools/fieldcam.py check-trial --sd "$CARD" \
  --native "$CARD/PHOTO/PHO00001.JPG" --enlarged "$CARD/PHOTO/PHO00002.JPG" \
  --video "$CARD/VIDEO/MOV00001.AVI"
python3 tools/fieldcam.py sync-favorites --sd "$CARD" --out-dir build/favourites
python3 tools/fieldcam.py journal --sd "$CARD" --out build/journal.html
```

The journal reads both the older five-digit links and the compact three-byte links in DEX.BIN. A compact value is the photo number plus one, with zero reserved for no photo. The favourites exporter uses EXPLORER/FAVS.TXT, falls back to FAVS.BAK or the legacy FAVORITES.TXT, and writes XMP rating 5 to JPEG copies. Video copies remain unchanged. Whether a gallery maps the rating to its own heart depends on that application.
