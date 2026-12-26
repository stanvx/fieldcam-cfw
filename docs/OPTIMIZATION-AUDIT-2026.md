# FieldCam CFW | 2026 performance and cleanup audit

**26 December 2026 · XYX-4M / 0310+0310 / 3030-8 · source `c52c6ea`**

**Protect the camera first.** The generic patcher accepts writes to the XYX photo store. The current Tier 1 output preserves that region in the file, but contains a complete copy of it. Keep the image private. Build a single-slot verifier before another device experiment.

**The strongest 5× opportunity is avoiding work.** A hidden Peek card costs 14,848 unnecessary writes when picture availability changes. A 24×24 badge update can drop from 25,364 writes to 576. Native VGA has 16× fewer output pixels than the observed still. Neither ratio establishes shutter speed. No target timing, physical panel comparison, flash or device I/O was performed.

### What actually runs

- [Makefile](../Makefile) builds Studio, assets, quests, two generated headers and three **host** test executables. It has no OR1K link, SD host, native camera adapter or Tier 1 target. The [Tier 1 builder](../tools/fw/build_xyx4m_tier1.py) replaces resources only. It cannot enable parent settings, block deletion, change capture resolution or run Color Lab.
- I compared the local 4,194,304-byte stock dump with both loader reads. All three match the [board profile](../boards/xyx-4m-0310.json) SHA-256 `ad24cc906863fdd7ce79facb436bfda5106a6a1d7f8859330825d2bcf926953a`. The existing local Tier 1 image hashes to `846e3ff49bd5f5b2caa3c7f456673d9a267093ce91c0e651e60cf3400d97ab1d`. I inspected that artifact without rebuilding it.
- Difference against stock totals **401,187 bytes in 15 slots**. JPEGs [00], [02]–[06], [30], [38], [41], [53], [56], [58], [59] decode at the expected dimensions and pass the SOF0/4:2:0 check. [40] matches six generated 13,824-byte NV21 tiles. [43] is mono 16-bit PCM at 16 kHz. No other WAV changed. Prefix through `0x070bdf` and suffix from `0x1dfa63` match. File equality cannot establish how much of the chip the updater erases or writes.
- **Product release gate** — split [README](../README.md) into installed theme, host prototype and proposed native features. [Architecture](ARCHITECTURE.md) still describes FCW1 and `QUEST_REWARD`. C uses FCW3 and accepts HIDDEN_HOLD, LOCKED_OFF or OPEN. A child should never have to find an object to change game access.

## 1. Immediate cleanup and dead code

### Close the two patch paths before touching firmware

[patch_manifest.py](../tools/fw/patch_manifest.py) defaults to protecting only the header and `[0x290000,0x400000)`. That leaves **704 KiB** of XYX storage exposed, plus the application, updater and resource table. In-memory single-byte probes with matching originals succeeded at `0x1e0000`, `0x05e068` and `0x070a00`. The optional zero-sum fix changes stock byte `0x0c` from 0 to 40 and the header sum from 216 to 0. [test_toolchain.py](../tests/test_toolchain.py) tests the synthetic zero-sum case. Preserve this board's entire header verbatim.

The Tier 1 builder checks the full stock hash, but bypasses that engine, bundles 15 changes, and relies on Python `assert` for final invariants. Its hard-coded map exceeds the JSON by [30], [38], [40], [43], [58] and [59]. The [recovery rules](SAFETY-AND-RECOVERY.md) call for one change per flash.

1. Give the profile one resource allowlist. Parse 60 little-endian `<II` pairs at `0x070a00`, adding the table base to the relative offset. Check bounds, non-overlap, index, original span, format and board hash. Reject empty expected data, wrong lengths and unlisted writes. Disable header repair for XYX. Keep code changes in a separately reviewed Tier 2 path.
2. Build one named change by default. Use explicit errors even under `python -O`. Require every selected source. Missing menu icons currently disappear silently and a missing or oversized WAV is skipped. Validate PCM, exact NV21 length, JPEG decode and zero padding. Re-read the staged output and prove every diff lies inside the selected slot before publishing it locally. Refuse output aliases of the stock file, backups or mounted card.
3. Add synthetic tests for the three probes above, a one-byte crossing, reordered table, wrong hash, bad WAV, optimized Python and a second selection. Keep an optional private stock regression. Test the updater's actual write extent with disposable data before assuming a preserved image tail protects newer photos. Never distribute a complete image or truncate one by guesswork.

### Delete first, migrate second

| Location | Evidence and smallest change |
|---|---|
| [build_xyx4m_tier1.py](../tools/fw/build_xyx4m_tier1.py) lines 155–181, 262–285, 302 | **First cleanup PR** — remove `draw_unmistakable_camcorder`, `render_boot_splash`, `render_usb_screen`, `render_battery_low`. No callers. The menu uses `video_camcorder.png` and the three screens load PNGs. Reject or retire ignored `--title` with a migration message. Keep `load_font`, live background renderers and the Journal's separate title option. Require identical default output on the same toolchain. |
| [generate_lut.py](../tools/color/generate_lut.py), [patch_manifest.py](../tools/fw/patch_manifest.py) | `rgb_to_bt601_uv` and `image_sha256` have no in-tree callers. Use the first for calibration fixtures or remove it. Use one hash implementation in the shared verifier. Remove unused imports `os` in card_pack, `struct` in build_studio, `re` and `sys` in analyze, `os` and `sys` in probe. |
| [Explorer C](../firmware/explorer/) | No C callers even in tests for `fc_gatekeeper_can_open_parent_settings`, `fc_settings_cycle_{mode,game_policy,photo_res,sound,look,frame}`, `fc_hud_trigger_capture_toast`, `fc_hud_mark_dirty`, `fc_state_reset_dex` or `fc_state_reset_film_roll`. These are pending integration points. Exercise them through event tests before deciding which to drop. No equivalent uncalled public Color Engine function found. |
| [Makefile](../Makefile), [pack.py](../tools/assets/pack.py) | All build steps run through phony dependencies. Give the generated artefacts real input dependencies, separate simulator, SD, legacy and host tests, and check regenerated headers for drift. Keep a fresh-clone test. Avoid rewriting source headers during ordinary local checks. |

### One catalogue, one palette, one SD format

[generate_sprites.py](../tools/assets/generate_sprites.py) still supplies 28 IDs, procedural art and the legacy palette. [compile_quests.py](../tools/quests/compile_quests.py) reads the whole **132,272-byte** WPAK just for IDs. Tests require it. [card_pack.py](../tools/assets/card_pack.py) runs separately. Studio embeds original images. No production C reader for either format exists. The duplication is in tooling and incompatible contracts, with no evidence that the device loads both.

- Move IDs and names to one manifest. Preserve sprite ID 11 for LEAF, display #01 for the first Backyard clue and bit 0 in FCW3. Freeze the existing sorted pack order for migration. Adding an earlier filename must never silently move discoveries. Bind state to a pack revision and migrate by stable entry identity, keeping a backup on ambiguity. The [120-item catalogue](../quests/catalog_120.json) is disconnected, uses 12×10 and includes nine-letter FIRETRUCK. Split into 24 five-item pages, assign stable IDs and approve an eight-character display label before importing. Hints are parsed and discarded by both output writers.
- Make FCRD v1 the photo path. Enforce magic, version 1, flags 0, exactly 4,680 bytes, allowed indices and unique case-folded IDs/stems. Read badge at byte 8 and Peek at 584. Absent or corrupt art uses the [specified word-only view](design/UX-SPEC.md), retaining discovery status. Test actual bytes in Studio and C. Move WPAK and its [documented PNG overrides](../assets/README.md) behind a compatibility target after migrating the quest validator and tests. The ten source clues cost **46,800 bytes**. Select icons by menu manifest since the source directory has eight PNGs.
- Generate C and Studio palette constants from the same data. HUD white/green/gold/slate currently use 2/5/6/14. In FCRD those mean dark/gold/amber/padded black. Use 4/7/5 and an explicitly assigned slate. Preserve index 0 transparency. The NV21 key is a separate encoding. Opaque card pixels actually used index 140 (`0x8c`) **47 times** in my ten-card build. Test a palette chart before mapping either layer.
- I expanded all 20 fallback RLE arrays and matched their WPAK pixels. Payload is **7,568 B**. The reported 7,628 B adds 60 B for colours and omits the descriptor array and alignment. Only the host test includes [fallback_pack.h](../firmware/explorer/fallback_pack.h), checking constants. Prefer text and colour swatches without SD. If retaining RLE, check exact expansion, corrupt runs and the target linker map against 15,360 B including metadata. Never assume flash placement from this macro.

## 2. A measurable 5× performance plan

Use OR1K-LE, ~100 MHz, 2 MiB RAM and 8 KiB each of I/D cache for planning. The [X9S measurements, §§2–4](https://github.com/andrewspode/hx3302b-x9s-camera/blob/main/docs/hardware-and-firmware-guide.md) provide the 4.4 MB/s flash, 22.5 MB/s memcpy and 64-byte line references. Re-measure XYX cache geometry, free heap under preview, SD latency and display write-back. One 320×240 indexed plane is 76,800 B (75 KiB). Copying it at that rate models 3.41 ms, reading it from flash 17.45 ms. Neither estimates SD or LCD speed. At 30 fps one frame is 33.3 ms.

### Fix invalidation before speeding up drawing

[Hud renderer](../firmware/explorer/hud_renderer.c) lines 13–143 already skips idle frames. Counts below are calls to fill spans summed by area, counting overdraw. They exclude text, real image transfer, cache maintenance and presentation. Current “photos” are solid white and gold rectangles.

| Isolated event | Current writes | Proposed writes | Reduction |
|---|---:|---:|---:|
| Idle | 0 | 0 | Preserve |
| Photo availability false → true, Peek hidden, unchanged label area | 10,516 + 14,848 | 576 badge | 44.0× |
| Single pip changes with photo present, excluding toast | 10,516 | 196 | 53.7× |
| New discovery with photo and toast | 13,636 | 196 + 3,120 | 4.1× |
| Visible photo Peek alone | 12,064 + 11,200 + 4,096 | 12,064 | 2.27× |
| Compact word Peek expires | 14,848 | 6,656 | 2.23× |

- Track last drawn geometry and content identity. Changing between two pictures currently leaves `has_photo` true and sets no dirty bit. Invalidate old and new text bounds when labels move. On switching photo ↔ compact during Peek, erase the old-only edges. On HUD disable the current 320×28 and 96×96 clears leave corner brackets, toast and card edges behind. Clear all previously owned spans once, cancel overlays and invalidate on re-entry. Suppress Explorer elements in other modes.
- Use the existing bitmask plus a fixed list of badge, label, pip, bracket, card and toast bounds. Intersect with the screen first, reject empty or out-of-range origins before subtracting, then compute clipped width once and increment the row pointer by the verified pitch. Merge overlapping row spans. Merge gaps only when the measured extra fill is cheaper than another transfer and the gap can be safely repainted. Draw border strips, paper and opaque image runs once in layer order. Present once per event batch. Measure whether stock present flushes a full layer anyway.
- Replace absolute deadline comparisons with unsigned elapsed time from start. Test at `UINT32_MAX - 500`, after 1,499/1,500 and 1,999/2,000 ms. Compare every incremental result to a fresh reference frame including toggles, repeated events and SD removal. Assert canaries around the buffer, zero idle writes and zero idle presents.

### C99 hot paths and memory ownership

| File | Change and test |
|---|---|
| [explorer_state.c](../firmware/explorer/explorer_state.c) | Count 32 bytes with two 4-bit popcount lookups per byte when opening the Dex, instead of 256 bit queries per count. Compare all byte values and random masks. Keep the 508-byte checksum at public mutation boundaries. Eliminate the extra seal inside config parsing by sanitizing a draft once. Skip unchanged full-roll actions. Do not optimize an occasional 508-byte scan ahead of a blocking save. |
| [ux_features.c](../firmware/explorer/ux_features.c) | Dispatch resolved events once. Wake for the next selfie second, 10 s dim or 180 s sleep deadline, while continuing required preview and watchdog service. Write the backlight only on transitions. Replace countdown division with elapsed thresholds at 1,000/2,000/3,000 ms only if target assembly merits it. Cancel pending capture on screen exit. A byte action table costs 40 B vs 160 B with four-byte enums. Verify enum range and link size before changing it. |
| [color_engine.c](../firmware/color_engine/color_engine.c) lines 6–51 | Keep the 192-byte triplet scanner as the reference. Add a frame-view adapter with format, dimensions, planes, byte lengths, pitches and frame generation. Sample 8×8 directly from the completed, borrowed preview before HUD composition. Precompute 8 column offsets and 8 row bases per geometry. If confirmed NV21, Y is at `y*ys+x`, V/U at `(y/2)*cs+(x&~1u)` and the next byte. Confirm UV order, range, mirroring and crop on both lenses. Overlay format proves nothing about the preview. Release before DMA reuse. If lifetime is too short, gather 192 B once. Never copy a frame for 64 votes. |
| [color_engine.c](../firmware/color_engine/color_engine.c) lines 53–106 | Select the 256-byte lighting LUT once per scan. Retain Y gates below 28 and above 235, 18/30 vote thresholds and first-winner ties. Reject NONE and out-of-range targets. Lock takes 17 matching updates, so fix the cadence or scale by elapsed time before throttling. Calibrate per lens under daylight and indoor lighting. Compare padded-stride frame fixtures with triplet results, including 17/18/29/30 votes. |
| `fc_paint_by_world_apply_mask` | Walk one mask byte per eight pixels. Skip zero, bulk copy full runs when buffers are disjoint, and benchmark mixed-byte branchless selection `m = 0u - ((bits >> k) & 1u)`, `dst = (old & ~m) \| (src & m)`. Preserve LSB-first order and scalar tails. Compare all 256 mask bytes and lengths 0–17 to the current loop. Sparse masks may favour conditional stores. Add `restrict` only with a proven non-alias contract. |

**Memory budget.** Keep one active card (4,680 B), both LUTs (512 B), state (512 B) and a sector buffer (512 B) at **6,216 B** before stack, padding, display and other activity. Five 80×60 single-byte thumbnails total 24,000 B. Stream one at a time on review. Stage SD reads at sector boundaries into dedicated aligned storage, handling the 72-byte final FCRD remainder with a checked short read. Avoid direct DMA into card byte 584. Use target linker alignment or an overallocated C99 arena with a rounded pointer and retained base. Isolate complete cache lines from unrelated dirty state. Validate 64-byte alignment on XYX. Perform board-specific write-back before device reads, invalidate after completed DMA writes and synchronize I-cache after loading code. Compare `-Os` and `-O2` maps and hot-loop disassembly. The header's “3-cycle” claim is unmeasured.

**Honest C99 gate.** The usual host flags pass syntax checks. Adding `-pedantic-errors` rejects [explorer_state.h:102](../firmware/explorer/explorer_state.h#L102) for C11 `_Static_assert` and [test_color_engine.c:88](../tests/test_color_engine.c#L88) for the binary literal. Use a C99 compile-time array-size check and `0x55`. Keep assertions for size 512 and offsets 36, 40 and 508 on both toolchains.

### Flash reclamation decision

All **23** [07]–[29] slots decode as 640×480 JPEGs. The contiguous half-open interval `[0x0a4521,0x10bd6f)` totals **424,014 B (414.08 KiB)**. The last resource ends at `0x1dfa63`, followed by 1,437 zero bytes before `0x1e0000`. **Verified free space is zero.** No evidence proves these frames unreachable. Tier 1 keeps them all.

Only revisit if SD hosting fails a measured requirement. Trace frame enumeration, saved selections, wraparound, slideshow and capture consumers. Retire references first, migrate stale selections and verify stock recovery. Prove erase-block boundaries and shared neighbours. Reserve only whole isolated blocks inside the approved interval, keep a machine-checked allocation map and restore test, and never cross into [06], [30] or internal storage. Prefer immutable fallback data over executable code or frequently rewritten state.

### Benchmark contract

Replay the same stock and candidate actions on the same board, lens, card, charge and scene. Separate cold boot from warm runs. Record 100 samples per action and report median, p95, worst, dropped preview frames, heap/stack high-water marks, bytes read/written and watchdog resets. Timestamp key → first visible response, exposure → JPEG complete → SD close → next shutter accepted, badge update → present, and Dex open → usable. Compare 5× against the same event baseline only. Require p95 ≤20% of baseline for a 5× latency claim, no lost saves and no regressions on untouched paths. If only writes improve, publish only the write ratio.

## 3. Visual and sensor quality

### NV3030B · measure the card at 1:1

The profile says 320×240, 8-bit OSD. Stock contains `nv3030b` at file `0x06fe38`. IPS panel construction, palette channel order, gamma and viewing angles still require physical checks.

I used Pillow 13.0.0 and the ten 256×256 clue PNGs with the packer's crop and Lanczos resize. For each opaque pixel I compared the source against its displayed cube colour in [Oklab](https://bottosson.github.io/posts/oklab/) using linearized sRGB, D65 and unscaled Euclidean distance. The alternatives use the same 216 colours at indices 40–255. No artwork or binaries were written.

| Sample | Current RGB + Floyd–Steinberg mean / p95 | Nearest RGB, no diffusion | Nearest Oklab, no diffusion |
|---|---:|---:|---:|
| 24×24 · 5,760 pixels | .04569 / .10564 | .03496 / .06768 | .03351 / .06279 |
| 64×64 · 40,960 pixels | .04910 / .11431 | .03438 / .06852 | .03302 / .06403 |

At 64×64 the last column reduces mean error **32.7%**. Most of the gain comes from stopping diffusion. This metric favours nearest colours by construction and misses the benefit of spatial averaging. It cannot certify perceived sharpness.

1. Decode each master once, orient and square-crop once, then derive both sizes. Current Pillow path opens twice and the `sips -z` fallback lacks the explicit crop. Pin a reference encoder for releases. Use nearest Oklab offline with cached converted palette and repeated RGB hits. Keep alpha <128 transparent. No extra device math or file bytes.
2. Compare against a fixed 8×8 blue-noise rank tile, anchored to card coordinates. Project onto the segment between two close palette candidates and threshold the mixing weight only in smooth ramps. Disable on ivory backgrounds, outlines, lettering, transparency boundaries and small high-contrast details. Try no dither first at 24 px. Check LEAF edges, BUG spots, WHEEL spokes and SHINY highlights in sun and indoors. Rate recognition, banding, grain and shimmer at actual size. Include a lightly blurred error metric and blind paired preferences.
3. If gradients still fail, learn one **pack-wide** palette from both sizes with UI entries pinned. Version the palette and bind it to the pack. A per-card 216×RGB888 palette costs 648 B extra per card and requires remapping when several cards share one indexed screen. Reject global palette swaps that recolour the HUD or other cards. For [40], sample chroma from covered pixels across each 2×2 block instead of just its top-left pixel. Confirm key boundaries on all six focus positions.

### Dual GC0310 · distinguish a candidate table from a verified write

[analyze.py](../tools/fw/analyze.py) returned **zero** sensor candidates. Its 512-byte scan requires FE00, FE01 and FE02. The dump contains two stronger pair-aligned candidates. The repeated reset and page pattern has a [Linux GC0310 driver analogue](https://github.com/torvalds/linux/blob/master/drivers/media/i2c/gc0310.c). That driver targets a different integration.

| File start | Evidence before apparent FF FF terminator | Interpretation limit |
|---|---|---|
| `0x07064c` | 294 pairs, FE F0 twice, then pages 00, 01, 03, back to 00. Terminator at `0x070898`. | No FE02. The page-0 55–58 values form 480 and 640 in high/low pairs. |
| `0x07089c` | 121 pairs, FE F0 once, pages 00, 01, 03, back to 00. Terminator at `0x07098e`. | Could be another mode. Lens assignment and actual use remain unverified. |

Teach the analyzer to score aligned reset runs, plausible page transitions, bounded termination and repeated register groups, including negative random-data fixtures. Require a traced table consumer and matching bus traffic during boot, lens switch, still and video before assigning roles. Confirm page meanings, address convention and later overrides against the exact sensor documentation. Do not apply the percentage guesses in [the photo guide](PHOTO-QUALITY-GUIDE.md).

**Capture experiment order**

1. Establish a clean lens and fixed light, distance and motion target. Save stock JPEGs for both lenses. The [recorded 2560×1920 still](HARDWARE-RECON.md) has 4,915,200 output pixels vs 307,200 at native VGA. Trace the Photo Encode resolution selection and request 640×480 before scaling. Verify SOF dimensions, field of view, no HUD, focus detail, playback and save latency. No evidence yet for the claimed fourfold save improvement. Keep video unchanged for this experiment.
2. Extract each captured JPEG's DQT, SOF sampling, component table IDs and bytes. Normalize zigzag order before comparison. The only `FF DB` before the resource table is at `0x05ed77`, followed by `FF DC` in a numeric sequence. No capture quantizer has been identified. Resource JPEG DQTs and the builder's Pillow quality ladder describe artwork. Trace the capture encoder controls, compare DQT changes across stock quality settings, and check for shared MJPEG tables.
3. Keep a stock VGA baseline. Trial one encoder quality step at a time, prioritizing mid-frequency luma detail and conservative chroma. Compare text edges, clipped highlights, shadow noise, block boundaries, file-size distribution, p95 next-shot time and worst-case buffer use on foliage. Reject dropped frames or video regressions. Only then vary one confirmed sensor group per build, starting with exposure ceiling and gain tradeoff, then anti-flicker under 50/60 Hz lighting, AWB and edge strength. Repeat the colour-vote corpus after any ISP change.

## 4. Tier 2 hardware execution

### Correct the map first

For the mapped application region, `RAM = file + 0x01ffde00` takes file `0x002200` to `0x02000000`. Descriptor strings and repeated calls corroborate this mapping. Do not extrapolate it to the entire flash.

**The updater filename is at RAM `0x0205be68`**, file `0x05e068`. RAM `0x020152f0` is file `0x0174f0`, the OR1K immediate-OR instruction completing the address in r3 after the high half at `0x020152e8`. It is a reference inside a sensitive path. Keep that path and its neighbours untouched. Its complete boundaries still need mapping.

| RAM address completing descriptor pointer | Mode | Descriptor → stock string | Following call site |
|---|---:|---|---|
| `0x02000034` | 3 | `0x0206ad4c` → Photo Encode | `0x02000038` |
| `0x02000044` | 4 | `0x0206b0b0` → Play Back | `0x02000048` |
| `0x02000074` | 6 | `0x0206c638` → Main menu | `0x02000078` |
| `0x02000084` | 7 | `0x0206c768` → Game menu | `0x02000088` |
| `0x02000094` | 11 | `0x0206c754` → Game | `0x02000098` |
| `0x020000a4` | 8 | `0x0206c70c` → setting menu | `0x020000a8` |

Each listed call resolves to `0x02006b90`. These are registration landmarks. The event IDs, destructive action handlers, call conventions and safe insertion space have yet to be proven. Require an independently reviewed map, exact original bytes, a bounded diff, verified recovery on a spare unit and separate smoke tests for boot, stock capture, playback and updater availability after each change. Stop if any mapping or recovery step is uncertain.

### Phase 2A · three-second Games gate and Zero-Delete Album

1. Trace Main menu dispatch to both Game menu and Game, including shortcuts, resume and saved mode. Record key down, repeats, release, cancellation and clock wrap. Start with [gatekeeper.c](../firmware/explorer/gatekeeper.c) in a host replay. Verify simultaneous Up + Down physically. The X9S SDK reports one key at a time. Use menu Shutter as the dependable candidate pending XYX tests.
2. Defer normal selection to release. Show progress after 600 ms. At 3,000 ms fire once, consume the release and require all keys up before rearming. Current OR logic can carry elapsed time between gestures. Latch the gesture and screen and reset on change, sleep, disconnect or exit. Test 599/600/2,999/3,000 ms, bounce, stuck keys, switching chords and wrap. OPEN allows ordinary entry, HIDDEN_HOLD requires a fresh parent session, LOCKED_OFF denies both game routes even with override. Test without SD too. Keep this policy resident so losing the SD app cannot reopen games.
3. In a **separate build**, make child playback read-only. Route left/right to browsing and Shutter to a favourite sidecar only after that storage path is proven. Otherwise consume it. Trace delete-one, delete-all, format, long press, confirmation, video review and settings shortcuts through final dispatch. Suppress destructive child operations there. Keep parent confirmation separate from Games access. Preserve stock save and index maintenance. Never disable a shared filesystem primitive globally.
4. On a disposable fixture exercise all entry points, rapid repeats, card removal and reboot. Require unchanged hashes and listing for photos, videos and `VIDEO.LST` during review, no delete/format calls and successful subsequent capture. Verify the stock store independently with SD absent. A hidden icon alone fails this test.

### Phase 2B · hxsdk-compatible SD host

- Pin the [upstream SDK ABI](https://github.com/andrewspode/hx3302b-x9s-camera/blob/main/sdk/README.md). Reuse the little-endian no-delay-slot toolchain, link-at-zero packaging and RELO format. Upstream expects root `GAME.BIN`. Teach a small XYX host to take root `EXPLORER.BIN` with the same format. The name fits 8.3. Verify long filename support separately for card names such as `13_FLOWER.CRD`. Keep the implementation independent of X9S addresses, flash fallback and its power-off-on-quit path.
- Start with a trusted test image and a measured, isolated RAM arena. Validate board/build compatibility, trusted digest pinned independently of the card, entry, image size, BSS, relocation counts/types, write ranges, alignment and overflow before execution. Reject malformed, stale, oversized or unexpected binaries. Native code has device privileges. Keep quest packs strictly data-only. If no reviewed host location exists, stop at the emulator.
- Match HXSV v2 service layout and `entry(services, cmd, keys, ctx)` for INIT, FRAME and QUIT. Translate keys explicitly. Upstream bit 5 is ESC and bit 6 TAP, while FieldCam uses 5 for power tap and 6 for two-second hold. Verify timing independently. Initialize after display allocation. Bound work per tick, preserve capture processing and service the watchdog. Restore palette, layer, keys and handles on every exit. Test an immediate return to the gated stock UI before enabling writes.
- Bring up a palette chart and key log, then read-only Dex with one card, then save-confirmed capture, then Color Lab. HXSV v2 lacks a preview lease and camera capture API. Keep those in a separately versioned XYX adapter with acquire/release, capture completion and storage capabilities. Retain the C triplet scanner for parity. No live frame access means no sensing. Verify cache coherency, camera responsiveness, repeated entry/exit, invalid binary, missing/full card, SD removal and watchdog recovery before widening access.

### Save integrity for both phases

[explorer_state.c](../firmware/explorer/explorer_state.c) mutates counters and bits in memory. The 512-byte layout alone offers no atomic storage. Before capture, enforce roll capacity. After successful JPEG close, advance state once and then show success. Keep old photos on retakes. A failed optional thumbnail can be regenerated. A failed JPEG must never mark a discovery. Serialize pending saves and reconcile after interruption.

Keep FCW3 little-endian offsets compatible with [export_journal.py](../tools/journal/export_journal.py). Check owner termination within the allowed 12 characters before formatting, validate HUD, roll, pack and target bounds and reject malformed numeric suffixes or overflow in config. Compute the slot in 16 bits before indexing. The HUD currently narrows `pack*5+i` to 8 bits, so pack 51 item 1 aliases bit 0. Limit complete packs to 51 until the schema changes. Define saturation or migration for the 16-bit photo count.

For durable writes, retain two preallocated records with generation and integrity metadata, using a versioned extension or separate journal. Commit the inactive copy, flush, verify and recover the newest valid generation. Keep the previous readable after any failure. A checksum detects some damage and cannot authorize changes. Add C/Python/browser golden fixtures, simulated torn writes, card-full, removed card and duplicate completion tests. Confirm filesystem flush behaviour on hardware before promising durability.

## 5. Parent companion and community support

**First parent journey** — choose a mounted card or local files, preview ALEX'S CAM, drop a five-clue pack, review the actual indexed pictures, export the EXPLORER folder, then make a local Field Journal. Mark name and pack support as simulator-only until the native host passes its gates. Stock PHOTO imports can already feed the Journal.

- **One CLI.** Put thin `fieldcam probe`, `inspect`, `pack`, `studio`, `journal` and maker-only `build --board … --slot …` commands over existing modules. Share validation, error codes, dry-run diffs and versioned JSON. Keep build output local and never include firmware in a family export. [backup.sh](../tools/device/backup.sh) requires an external script while a [local loader](../tools/device/kc02_dump_loader.py) exists. Verify provenance, dependencies, hash checks and parity before consolidating. Probe only warns and exits successfully on updater files. Require a separate fail-closed preflight for any write or device transition, including unreadable roots and ambiguous volumes.
- **Browser first, optional WebUSB.** Ordinary sites cannot claim [protected USB classes](https://github.com/whatwg/usb/blob/main/index.bs), including MSC, UVC and audio. Interface 4 is mass storage. Use [directory selection](https://developer.mozilla.org/en-US/docs/Web/API/Window/showDirectoryPicker) in supporting secure contexts after a gesture, otherwise file input/drop and a downloadable ZIP. Reserve WebUSB for a future confirmed vendor interface with explicit permission. Keep the factory loader out of this workflow. Allowlist data paths, reject traversal, duplicate names, executables and excessive dimensions/counts. Never touch PHOTO, VIDEO, the media index or updater. Show a change preview, back up existing config, read back writes and offer undo.
- **Field Journal.** Reuse the existing escaped labels, FCW3 parsing, dated quest folders and sticker print layout. Add one Print / Save PDF action after image decode. Browser print still requires a destination choice. For literal one-click PDF download, generate the document locally with bounded, paginated images, embedded fonts and no network calls. Test A4 and Letter, empty, corrupt, rotated and large collections. Default to selected pictures, optional owner name and no telemetry. Do not embed original metadata in shared output.
- **Studio fidelity.** [build_studio.py](../studio/build_studio.py) lines 64–78 and 641–647 serialize ten card URIs twice by ID and label. Reconstructing the payload yielded 4,179,475 bytes including **1,455,400 redundant URI bytes**. Use aliases to one image per ID, or decode the same FCRD files as hardware. Render static screens on changes, reuse one AudioContext and thumbnail the clean scene directly into a canvas before overlays. Escape embedded data for the HTML script context or load separate JSON before accepting community packs.
- **Fix the simulator as a test instrument.** Lines 502–518 draw six items but lines 584–588 navigate modulo four and Shutter returns to the finder regardless of selection. Studio loads `video.png`, Tier 1 uses `video_camcorder.png`. The design specifies four default actions, plus Games when open. Model stock and Explorer menus separately from shared action lists. Reconcile C Left = flip lens with Studio/spec Left = HUD. Test all reachable tiles, hold cancellation by pointer/keyboard, Games policy and keeping illustrations on caught entries. Studio currently substitutes a captured thumbnail.
- **Board recognition.** [probe.py](../tools/device/probe.py) uses a hard-coded USB map and first plausible volume. XYX and [KC02](../boards/kc02-v1.json) share `1908:3283`. A resolution over VGA also misclassifies the KC02 profile's native 1280×720. Treat IDs as candidate filters. Match version, size, chip, verified immutable build identity and table fingerprint locally. Keep the exact own-dump check for current builds. Unknown or ambiguous results permit read-only inspection and generic data export only.
- **Contributions.** Normalize flat KC02/[X9S](../boards/hx3302b-x9s.json) and nested XYX fields under a versioned schema. Require bounded integer ranges, explicit protected spans, sensor roles, display format, aliases, evidence and per-feature status. Promote reference → dump verified → asset tested → native tested independently per revision. Require two matching private reads, redacted metadata, synthetic fixtures, recovery evidence and a device smoke log. CI should check clean builds, strict C99, board overlap rejection, output reproducibility and no dumps. Pin Pillow and a redistributable font instead of platform-dependent font selection. No tracked root licence or notices were present. Establish code and artwork terms and audit the imported device scripts before advertising open-source reuse.

## 6. Ranked top ten

Impact measures user benefit or loss prevented. Effort S means one component, M spans components, L needs hardware integration or a new workflow. Risk is the cost of a faulty implementation. Execute in this order of priority while respecting hardware prerequisites.

| Rank | Deliverable | Impact | Effort | Risk | Acceptance evidence |
|---:|---|---|:---:|:---:|---|
| 1 | XYX slot verifier and private single-change builds | Critical | M | High | Reject all three unsafe probes, preserve header and tail, no unknown diffs |
| 2 | Remove four dead renderers and ignored title option | Medium | S | Low | Identical default image, explicit obsolete-option error |
| 3 | Fix HUD invalidation and old-region clearing | High | M | Low | Pixel parity, zero idle presents, ≥5× fewer writes on isolated badge change |
| 4 | Make FCW3 save and retake recovery reliable | Critical | M | High | Failed and interrupted saves retain previous discovery and original |
| 5 | Unify catalogue, FCRD, palette and Studio validation | High | M | Medium | LEAF maps 11 → #01 → bit 0 across tools, bad cards clear cleanly |
| 6 | Ship a low-grain offline card encoder | High | S | Low | 4,680 B each, blinded panel preference and reproducible colour metrics |
| 7 | Prove Phase 2A games policy and read-only Album | Critical | L | High | No unauthorized entry or deletion across all tested paths |
| 8 | Prove Phase 2B host, preview and Color Lab | High | L | High | Safe exit and fallback, frame parity, measured memory headroom |
| 9 | Enable native VGA, then tune encoder and sensor | High | L | High | Both lenses, matched scenes, p95 shot time and image-quality evidence |
| 10 | Deliver CLI, offline companion, PDF and board onboarding | High | L | Medium | Parent journey with no terminal or upload, ambiguous boards stay read-only |

**Verification record.** I ran the three existing host test executables and all four `test_toolchain.py` cases successfully. Current sources passed `cc -std=c99 -Wall -Wextra -Werror -O2 -fsyntax-only` with both firmware include directories. Strict portability failures are recorded above. I inspected stock and the existing build in memory, parsed all 60 spans, decoded the frame candidates, checked Tier 1 JPEGs and overlay, expanded fallback data and measured the ten cards. I skipped rebuilding, `make check` and journal export tests because they write files outside the report. No target build, emulator run, USB connection or flash was attempted.
