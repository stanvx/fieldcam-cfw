# Safety, Brick Prevention & Hardware Recovery Runbook

Cheap AX329x / HX3302B cameras have **no dual-bank A/B firmware** and **no ROM-resident SD updater**. The SD update routine lives inside the flashed application image, and `DestBin.bin` overwrites flash from offset `0x000000` (including the bootloader).

Follow these invariants without exception.

## Hard Safety Invariants

1. **Never flash someone else's `.bin`.**
   - Always dump and double-verify (`shasum -a 256` match across two full 4,194,304-byte reads) **your own** `XYX-4M` flash before modifying a single byte.
2. **Store backups off the SD card, never named `DestBin.bin`.**
   - Keep `firmware/dumps/xyx4m_stock_original.bin` read-only (`chmod 444`) on your Mac and backed up to a second drive.
3. **One change per flash.**
   - Learned directly from `kc02-fw-mod` Flash #9: changing layout, boot screen, icons, and code in a single flash hides root causes. Each build changes **one** logical unit and gets smoke-tested on power-on + SD-update-path sanity.
4. **Never patch inside or adjacent to the SD update routine.**
   - `tools/fw/patch_manifest.py` enforces protected address ranges and rejects any patch touching the boot header (except checksum fixup), SD updater, or `0x290000+` settings/photo area unless explicitly overridden.
5. **Never run out of battery during a flash.**
   - Charge to 100% before any SD flash, and never unplug or press Power until the camera finishes and reboots on its own.
6. **Exact byte sizes for SFAT assets.**
   - Never allow a replacement BMP/JPEG/WAV to exceed its original SFAT slot size. Undersized assets are zero-padded.

## Recommended Backup Sequence (Non-Destructive First)

### Route A: Factory USB Loader (`Video050Loader`, No Disassembly)
Because this unit enumerates as `1908:3283` (`GENERAL - AUDIO`, interface 4 MSC), test the `Video050Loader` route first using `tools/device/backup.sh`:
1. Remove any `DestBin.bin` from the SD card (keep the card inserted).
2. Connect via a known-good USB data cable and power on to the USB/SD screen.
3. Run `tools/device/backup.sh` (downloads and SHA-256-verifies `ThunderSE.elf`, unmounts only the camera's volume, enters `1908:3319`, reads JEDEC chip ID, performs two full 4 MiB reads, and compares hashes).
4. Unplug and power-cycle the camera to return to normal mode.

### Route B: Hardware SPI Programmer (Fallback & Only Brick Recovery)
If `Video050Loader` reports an unsupported loader/NOR ID — or if a bad flash ever bricks the unit:
1. **Unscrew the rear casing** carefully (watch the speaker & battery leads).
2. **Disconnect or isolate the LiPo battery** before clipping the programmer (prevents back-powering the SoC and corrupting SPI reads/writes).
3. Locate the **8-pin SOIC SPI NOR flash** (4 MiB / 32 Mbit, typically `25Q32` / `25VQ32` / `25S32`).
4. Attach an **SOIC-8 test clip** connected to a **CH341A** (3.3 V modded!) or **T48** programmer.
5. Read twice and verify:
   ```bash
   brew install flashrom
   flashrom -p ch341a_spi -r firmware/dumps/read1.bin
   flashrom -p ch341a_spi -r firmware/dumps/read2.bin
   shasum -a 256 firmware/dumps/read1.bin firmware/dumps/read2.bin
   ```
6. To recover from a brick:
   ```bash
   flashrom -p ch341a_spi -w firmware/dumps/xyx4m_stock_original.bin
   ```
