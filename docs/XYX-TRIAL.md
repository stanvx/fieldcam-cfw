# XYX-4M native camera and Arcade specification

Applies only to the captured XYX-4M / 0310+0310 / 3030-8 revision. The firmware candidate needs physical acceptance. No update runs as part of the build or the SD trial.

| Layer | Behaviour | Evidence required |
| --- | --- | --- |
| Everyday use | Original startup, 2×3 menu, button dispatcher, photo capture, video, gallery, settings and music. These five modes work independently of Arcade. | Verify all six mode numbers and zero app opens during dispatch. On the camera check each mode with and without the Arcade file. |
| SD trial | The earlier Games-only v1/v2 loader opens EXPLORER.BIN. The new Games-only v4 loader opens ARCADE.BIN. The trial includes identical copies under both names. A factory camera without a loader ignores them. The experimental all-menu v3 host is unsupported. | Confirm both hashes and that there is no updater. The trial cannot replace a flashed menu or update native icons. |
| Private firmware | The bottom-centre Games tile becomes Arcade. Slot 50 changes 25 native status images at their original sizes and offsets. The menu, focus ring, startup, backgrounds, sounds and five special frames are themed. The other 23 frame slots remain original. | Verify 22 resource slots, four Games code changes and exact equality everywhere else. Inspect the status icons on both lenses, recording, playback and charging. |
| Arcade | Field Dex is first and selected on entry. Colour, Classics, Studio, Hearts and Player share the other tiles. Back returns to Arcade, then the original menu. | Check tap, hold, Back, missing artwork and failed saves separately. |
| Privacy and rollback | The SD installation must preserve photos, videos, favourites and previous state. Keep rollback copies outside the app filenames. Never upload a dump or full updater. | Verify copies using SHA-256. The internal photo region in a full updater is from the original dump and can overwrite newer internal photos. |

Native exposure, image processing, recording options, game-free usage, file removal and format controls retain factory behaviour. The 640×480 default, optional 1280×960 enlargement, preview effects, favourites and parent restrictions below apply inside Arcade. A Classic game occupies each of the four remaining factory slots. The loader occupies the original first game slot. The parent hold is a child deterrent, not authentication.

## Build and inspect locally

Use Pillow in the project virtual environment and set `OR1KLE_PREFIX` to the installed OR1K-LE toolchain prefix if required. Run `make check PYTHON=.venv/bin/python` for the portable tests. The private build needs the original dump in `firmware/dumps/xyx4m_stock_original.bin`. An optional owner label stays in ignored local output.

```sh
FIELDCAM_OWNER=SAM sh firmware/xyx4m/build_tier2.sh
python3 tools/fieldcam.py check-trial --sd build/sd_only
```

The cross-build runs the tests, checks the Games entry address and native menu dispatch, compares runtime relocation to two independent linker outputs, validates the resource slots and reconstructs every allowed flash change against stock. It checks the SD file copies and writes separate SHA-256 manifests. The CRC-free app trailer detects incomplete copies on the v4 host. This integrity check does not authenticate executable code. Use only your own trusted SD app.

- `build/sd_only/` contains the app, cards, previews, clue packs and optional owner defaults. It excludes every updater.
- `build/sd_card/` contains the v4 app and private 4 MiB updater, without the legacy app alias. **Keep this folder off the camera during testing.** A full flash can restore older internal photos over newer ones. A failed update can require an external programmer. Keep the original dump and an independent verified copy off the card.
- `build/xyx-screen-test.png` shows actual C-rendered screens with synthetic frame buffers. The desktop Studio is a design and configuration preview. Its media screens are illustrative.
- No recorded photo, video, music or saved progress is bundled. Existing valid state takes precedence over defaults. A legacy root STATE.BIN stays untouched. The app reads earlier EXPLORER/STATE.BIN or STATE.BAK without editing them. New saves go to EXPLORER/DEX.BIN with a verified previous copy in DEX.BAK. Restoring a backup can lose the most recent change.

## Compiled target smoke test

With a trusted checkout of andrewspode/hx3302b-x9s-camera at 09d0343ace0f2f02429b4fb3756a3af630218420, extract the CPU module without its command-line entry point. The optional second argument is a private earlier Games-only image next to its STATE.BIN. The emulator simulates memory, SD, the camera, time and display services. It executes the compiled native dispatch, Games entry, loader, relocation, app and exit. It checks the rendered pixels, JPEG link and saved star. It does not test real sensor timing, cache coherency, storage hardware or the flash process.

```sh
sed '/^main()$/d' "$HX/sdk/hxsdk/emu.py" > build/emu_core.py
PYTHONPATH=build .venv/bin/python tools/fw/xyx_smoke.py "$NATIVE_JPEG"
PYTHONPATH=build .venv/bin/python tools/fw/xyx_smoke.py "$NATIVE_JPEG" "$PREVIOUS_IMAGE"
```

Set FIELDCAM_SAMPLES to a folder of native JPEGs before running the tests to replay them through the simulated camera. Never commit these fixtures.

## Field Dex

The executable embeds the full clue list. The SD copy of QUESTS.BIN supplies the desktop journal. The game still opens when this copy is missing or damaged. Each saved clue shows a star and its linked photo loads into the board one thumbnail per idle tick. Missing photos leave the illustration visible.

**This Week** offers five pictures every Monday through Sunday, using the camera clock. The 24-week rotation covers all 120 pictures before repeating. At least two picks each week come from Backyard, Indoor, Kitchen, Living, Toys or Shapes. A toy, picture in a book or drawing can count. No streak, deadline or locked activity depends on completing the five.

- Choose **All 120** to preview any page. Left and Right turn one page. Up and Down jump six. OK picks the page and Back cancels. The twelve habitats have two pages each. The four earlier hunts follow them.
- Choose any picture, then take a photo. Weekly picks earn stars even from a habitat page. Quick retakes update the link and leave the original photo on the card. Back from a habitat returns to the weekly board.
- The upper count is page progress. The lower count covers the 120 distinct catalogue pictures. Classic hunts reuse the same IDs. Their five extra challenges stay outside that total.
- An unset clock before 2024 opens the full catalogue. Check the camera date if the weekly picks are missing or stale. On the device, confirm a Sunday restart retains stars and Monday changes the five while preserving previous finds and photo links. The desktop Studio uses the computer's local calendar.

The tests write `build/field-dex.png` from all 120 packed pictures. The bottom row of `build/xyx-screen-test.png` shows the weekly board, page chooser and completed hunt.

## Device acceptance is outstanding

First verify the camera has a working FieldCam host and back up the current SD contents. Use a spare card with the normal camera folders and only the SD trial files. Keep every updater off it. Check the mounted trial copy with `python3 tools/fieldcam.py check-trial --sd "/Volumes/NO NAME"`. Preserve the previous working card for rollback. Never use a failed launch as a reason to flash.

| Screen | Controls and device checks |
| --- | --- |
| Arcade → Studio | Start in Studio. Check the live lens, SD, charge and steady indicators. Left flips the lens. Up opens Album, Down opens Video and Right opens Tools. OK saves a photo. Confirm both lenses work without stutter or dropped saves. |
| Tools | Left and Right change a value. OK selects it. Confirm all six looks and five borders appear only on the preview. Check the three-second timer and Back cancellation. Motion blends a quarter of the previous luma preview. Up or Down toggles the ghost. Left undoes the counter without deleting a file. |
| Field Dex | Choose a habitat through the sixth cell. Select a clue. Right peeks for two seconds, Left toggles the overlay, Up and Down cycle five targets. Check four corners and the icon. OK saves a clean photo and earns one star for the selected clue. The camera trusts the child to identify objects. Reopen that clue to review or retake. A retake keeps the old JPEG. Repeat after a power cycle. |
| Arcade → Colour | Choose Monster, Paint or Alchemy. Left or Right switches games. Up selects daylight, Down selects indoors. Confirm a stable target colour locks and a different colour fails. OK saves before changing progress. Check samples under real indoor and outdoor light. |
| Arcade → Hearts | Left and Right browse camera JPEGs and AVI clips. OK toggles a photo heart or starts, pauses and resumes a movie. Up toggles a favourite on either type. Back stops playback. Verify the heart survives a restart. There are no delete or format actions in the app. |
| Studio → Down | OK starts and stops. Confirm the recording indicator, elapsed time, clean video, audio when enabled, file finalisation and return to live preview. Recording requests a fresh clip and stops at ten minutes, a 1 GiB cap or the card reserve. Test low space only on a disposable trial card. |
| Arcade → Player | Use local MP3 files in MP3/. OK plays or pauses. Left and Right skip. Up and Down adjust volume. Confirm advancing tracks, the ten-second dark screen, wake and clean exit. The app darkens the picture without changing backlight power. |
| Arcade → Classics | Select Classics. In Open mode select Parents at the bottom. Release OK, then hold OK for three seconds. Releasing early must cancel. Check owner, native size, enlarged size, shutter sound, film roll and Arcade. Parent requires the hold. Open adds a Right shortcut on the lock screen. Off blocks Classics even for parents. Field Dex and Colour remain available. Leaving settings locks them. Test auto-sleep after three idle minutes. |
| Recovery | With power off, try a spare card missing a picture. Confirm the word replaces it. Test missing or malformed packs and check ordinary shooting still works. Confirm missing files and failed writes give no new star. With v4, missing or corrupt ARCADE.BIN must return to the native menu. |

Arcade requests an 8-bit baseline JPEG at 640×480 by default. **2×** requests 1280×960. Enlarging the saved file adds no sensor detail. Legacy 4MP and 5MP selections fall back to native. The app checks the encoded dimensions and end marker before recording a find. The board routines, physical timing, audio, preview and actual files still require camera tests.

Reattach the trial card and pass fresh sample paths to decode them. The Studio video check uses ffprobe and Pillow. It decodes every JPEG and reports the exact 504-byte empty sectors used in these AVI recordings separately. Verify audio independently.

```sh
python3 tools/fieldcam.py check-trial --sd "$CARD" \
  --native "$CARD/PHOTO/PHO00001.JPG" --enlarged "$CARD/PHOTO/PHO00002.JPG" \
  --video "$CARD/VIDEO/MOV00001.AVI"
python3 tools/fieldcam.py sync-favorites --sd "$CARD" --out-dir build/favourites
python3 tools/fieldcam.py journal --sd "$CARD" --out build/journal.html
```

The journal reads both the older five-digit links and the compact three-byte links in DEX.BIN. A compact value is the photo number plus one, with zero reserved for no photo. The favourites exporter uses EXPLORER/FAVS.TXT, falls back to FAVS.BAK or the legacy FAVORITES.TXT, and writes XMP rating 5 to JPEG copies. Video copies remain unchanged. Whether a gallery maps the rating to its own heart depends on that application.
