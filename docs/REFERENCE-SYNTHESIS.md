# Reference Ecosystem Synthesis (All 5 Sources)

Every design choice in `fieldcam-cfw` is grounded in five primary reverse-engineering sources. This table separates what applies directly to our `1908:3283` (`XYX-4M`) camera from what is hardware-incompatible.

| Source | Hardware / USB ID | ISA & Update File | Direct Applicability to `XYX-4M` (`1908:3283`) | What We Adopt Into Our Refactor |
| --- | --- | --- | --- | --- |
| **[`6uan/kc02-fw-mod`](https://github.com/6uan/kc02-fw-mod)** | AX3292 (`1908:3283` & `0219:3280`), 4 MiB SPI NOR, ST3030B LCD | **OR1K-LE** (no delay slots; originally mislabeled pi32), `DestBin.bin`, `SFAT` | **HIGHEST (exact USB stack & SoC family)** — `1908:3283` + `GENERAL - AUDIO` + interface 4 MSC matches our unit | Factory USB loader dump (`0xDA` → `1908:3319` + pinned `ThunderSE.elf`), SFAT exact-byte-size slot discipline, `SELFTEST.bin` hardware probe, strict **one-change-per-flash** rule, never touching the SD-update routine |
| **[`andrewspode/hx3302b-x9s-camera`](https://github.com/andrewspode/hx3302b-x9s-camera)** | HX3302B (`349c:3301`), 4 MiB SPI NOR, `3030B` LCD | **OR1K-LE** (no delay slots), `Xly100s.bin`, vendor SCSI `0xCC` | **HIGH (same CPU ISA, cache/RAM profile & UI mode engine)** — addresses & USB opcode (`0xCC` vs `0xCD`/`0xDA`) differ | GCC 14.2 OR1K-LE toolchain, relocatable `GAME.BIN` (`hxsdk`) ABI, measured cache/RAM performance envelope (8 KiB I/D-cache, 22.5 MB/s memcpy, 4.4 MB/s flash), `< 0x290000` flash boundary, direct key polling & watchdog discipline |
| **[Sprite_tm's Kid-cam Teardown](https://spritesmods.com/?art=kid_cam&page=2)** | HX3302B / HX330x, 4 MiB SPI NOR | **OR1K-LE**, `hx330x_sdk.bin` | **HIGH (foundational ISA & boot-mode architecture)** | 1-byte initial mode patch to boot straight into live viewfinder, 512-byte boot header structure, Ghidra OR1K-LE methodology |
| **[GainSec Instant Print Teardown](https://gainsec.com/2025/04/01/reverse-engineering-kids-instaprint-camera/)** | 4 MiB SPI NOR kids' camera | `DestBin.bin` / `@SELFTEST.bin` | **MEDIUM (updater discovery & asset patching validation)** | Confirming `DestBin.bin` as the FAT32 SD-root updater trigger and verifying asset offsets before `dd`/binary patching |
| **[`kelleyvanevert/godox_c100`](https://github.com/kelleyvanevert/godox_c100)** | GeneralPlus GP22B (GC2083 1080p sensor) | **ARMv5TE / FreeRTOS**, `GP_CARDVR_UPGRADE.BIN` | **INCOMPATIBLE ISA/SoC** — zero binary or code-cave overlap | **Architecture goldmine:** build-time slot-overflow & relocation assertions, versioned `build_backups/` discipline, browser-based customizer (`studio/`), SD-card text/quest file (`STORY.TXT` → `QUESTS.TXT`), per-look creative presets & silent-speaker toggle |

## Critical Gotchas Learned from These Repos (Never Repeat These)

1. **Never patch hardcoded menu-count immediates blindly (`kc02-fw-mod` Flash #9 & #10):**
   - In KC02 v1, patching `6 → 4` at `0x002F6C` worked for menu rendering but silently corrupted the adjacent SD update routine, making the camera unable to self-update even with stock `DestBin.bin` (requiring CH341A recovery).
   - **Our invariant:** Never modify bytes inside or adjacent to the SD update routine; verify every code patch in Ghidra against xrefs, and prefer hiding/gating menu entries via handler redirection or the `hxsdk` host rather than mutating shared immediate constants.
2. **Every SFAT replacement asset must match the slot's exact byte size (`kc02-fw-mod`):**
   - 24-bit uncompressed BGR bottom-up BMPs (with exact chroma-key background) and baseline JPEGs must never exceed their original slot size; undersized assets are zero-padded to exact length.
3. **Never touch `0x290000–0x3FFFFF` without intent (`hx3302b-x9s-camera`):**
   - On HX3302B/AX329x builds, `0x290000` holds the checksummed settings block and `0x291000+` holds internal card-free photos. Keep firmware patches and our 15 KiB embedded fallback quest pack strictly below `0x290000`.
4. **Never guess application-mode USB addresses (`kc02-fw-mod` v2 & `hx3302b-x9s-camera`):**
   - Calling an unverified address via `0xCC`/`0xCD` hangs or resets the chip. Always use the factory `Video050Loader` (`0xDA` → `1908:3319`) or verify exact routine prologues first.
5. **Respect the 8 KiB caches (`hx3302b-x9s-camera`):**
   - Cache misses cost **6×** in RAM and **18×** in flash. Full-screen 320×240 (76.8 KiB) software redraws every frame will thrash the 8 KiB D-cache and stutter the viewfinder. All HUD updates must be **event-driven dirty rectangles**.
