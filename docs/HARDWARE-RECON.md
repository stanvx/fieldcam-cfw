# Hardware Reconnaissance — Reference Unit (`XYX-4M`)

Captured read-only from the physically connected unit on **2026-12-26** (macOS host).

## 1. Identity & Hardware Fingerprint

| Field | Value | Source |
| --- | --- | --- |
| Firmware version dialog | `XYX-4M / 0310+0310 / 3030-8` | On-screen settings dialog |
| USB Vendor ID | `0x1908` (`6408`, Generic / BuildWin / AppoTech) | `ioreg -p IOUSB` |
| USB Product ID | `0x3283` (`12931`, composite UVC + UAC + MSC) | `ioreg -p IOUSB` |
| USB Product String | `GENERAL - AUDIO` | `ioreg -p IOUSB` |
| USB BCD Device | `0x0100` (`256`) | `ioreg -p IOUSB` |
| Mass Storage Interface | Interface `4`, Class `8`, SubClass `6` (SCSI), Protocol `80` (BOT) | `IOUSBHostInterface` |
| UVC Interface | Interface `0`/`1`, Class `14` (Video) | `IOUSBHostInterface` |
| Mounted Volume | `/Volumes/NO NAME` (FAT32 / `msdos`, 183 GiB) | `mount` / `df` |

### What `XYX-4M / 0310+0310 / 3030-8` Decodes To

- **`XYX-4M`**: OEM firmware/board identifier (`XYX`) paired with a **4 MiB (32 Mbit) SPI NOR flash** (`4M`).
- **`0310+0310`**: Dual **GalaxyCore GC0310** VGA CMOS image sensors (front + selfie/rear).
  - Native resolution: **640×480 (0.3 MP)**, 1/10" optical format, 10-bit ADC, integrated ISP (AWB, AE, gamma, denoise, color matrix) configured over I2C (`0x42` write / `0x43` read).
- **`3030-8`**: 2.0-inch 320×240 LCD driven by an `ST3030`-family controller (8-bit parallel/MCU bus).
- **SoC Family**: **BuildWin / AppoTech AX329x** (same family as `HX3302B` — little-endian OpenRISC 1000 / OR1K-LE without delay slots, ~82–120 MIPS, 8 KiB I-cache, 8 KiB D-cache, ~2 MiB RAM, 4 MiB SPI NOR flash).

## 2. Live SD Card Analysis (`/Volumes/NO NAME`)

Directory structure observed on the card:

```text
/Volumes/NO NAME/
├── MP3/                   (empty — confirms built-in MP3 player)
├── PHOTO/
│   ├── PHO00000.JPG       (168,960 bytes — 2560x1920 yuvj420p JFIF)
│   └── PHO00001.JPG       (163,840 bytes — 2560x1920 yuvj420p JFIF)
├── VIDEO/
│   ├── MOV00000.AVI       (7,995,392 bytes — 1440x1080 @ 30fps MJPEG, 8.24 Mbps + 16 kHz mono PCM)
│   ├── MOV00001.AVI
│   ├── MOV00002.AVI
│   ├── MOV00003.AVI
│   └── MOV00004.AVI       (1,277,952 bytes — 1440x1080 @ 30fps MJPEG, 5.76 Mbps + 16 kHz mono PCM)
└── VIDEO.LST              (16,000 bytes — binary media index)
```

### Key Findings from the Media Files

1. **Aggressive fake upscaling is active right now:**
   - `PHO00000.JPG` is **2560×1920** (4× linear upscale / 16× pixel inflation from the 640×480 GC0310 sensor!), compressed down to ~165 KB (`~0.27 bits/pixel`). That combination (4× bilinear stretch + heavy JPEG quantization) is why stock kids' camera photos look smeared and painterly.
   - `MOV00000.AVI` is **1440×1080** @ 30 fps MJPEG (2.25× upscale from VGA), burning 8.2 Mbps on interpolated pixels.
   - Neither JPEG contains EXIF maker/model tags — they are bare JFIF headers (`FF D8 FF E0 ... JFIF`).

2. **`VIDEO.LST` binary index format decoded:**
   - Fixed 16,000 bytes (2,000 × 8-byte records, unused slots filled with `0xFF`).
   - Observed records:
     - `00 00 00 44  00 00 00 00` → type `0x44` (`'D'`, PHOTO), index `0` (`PHO00000.JPG`)
     - `00 00 00 43  00 00 00 00` → type `0x43` (`'C'`, VIDEO), index `0` (`MOV00000.AVI`)
     - `00 00 00 44  01 00 00 00` → type `0x44` (`'D'`, PHOTO), index `1` (`PHO00001.JPG`)
     - `00 00 00 43  01 00 00 00` → type `0x43` (`'C'`, VIDEO), index `1` (`MOV00001.AVI`)
     - `00 00 00 43  02 00 00 00` .. `04 00 00 00` → `MOV00002.AVI`..`MOV00004.AVI`
   - **Why this matters:** When FieldCam Explorer mode saves clean photos into `/QUESTS/YYYY-MM-DD/02_LEAF.JPG`, stock playback (`VIDEO.LST`) won't be confused by them, while our Quest Board reads `/QUESTS/` directly!

## 3. Firmware Dump Strategy (Ordered by Safety)

1. **Primary (No Soldering, No Application-Address Guessing): `Video050Loader` (`0xDA` → `1908:3319`)**
   - Because this unit enumerates as `1908:3283` (`GENERAL - AUDIO`, interface 4 Mass Storage), it matches the BuildWin/AppoTech USB stack documented in `6uan/kc02-fw-mod/docs/USB_LOADER_BACKUP.md`.
   - Sending SCSI `0xDA` switches the camera temporarily into RAM-only factory loader `1908:3319` (`BuildWinVideo050Loader`), where the pinned `ThunderSE.elf` (3,840 bytes, SHA-256 verified) reads JEDEC chip ID (`0x9F`) and performs two full 4 MiB SPI reads (`0x03`) with zero flash writes.
   - Requires `sudo` on macOS solely to detach `IOUSBMassStorageDriver` from the camera while reading; unplug + power-cycle restores normal operation.
2. **Secondary (Read-Only Probe): Application-Mode `0xCD`**
   - Only executes if the 3 KC02 v1 routine prologues match; on `XYX-4M` they almost certainly differ and the script aborts cleanly before uploading RAM code.
3. **Hardware Fallback (100% Universal + Only Brick Recovery Path): CH341A / T48 + SOIC-8 Clip**
   - Unscrew rear shell, **disconnect/isolate the LiPo battery**, clip onto the 8-pin SPI NOR flash, and run two `flashrom` reads verified by `shasum -a 256`.
