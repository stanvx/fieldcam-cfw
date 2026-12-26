# Photo Quality Upgrade Guide (`GC0310` Dual-Sensor Tuning)

The live SD card inspection proved why stock output from this camera looks soft and slow:
- `PHOTO/PHO00000.JPG` is **2560×1920** (~165 KB) — a **4× linear (16× area) software upscale** from the native **640×480** GalaxyCore `GC0310` sensor, followed by heavy JPEG quantization.
- `VIDEO/MOV00000.AVI` is **1440×1080** @ 30 fps MJPEG (8.2 Mbps) — also heavily upscaled.

Software cannot change sensor physics (a 1/10" VGA CMOS will always be lo-fi), but fixing the OEM firmware's self-inflicted sabotage yields a dramatic jump in crispness, exposure balance, and shot-to-shot speed.

## 1. Kill Fake Megapixel Upscaling (Biggest Immediate Win)

1. **Default & lock capture size to native `640×480`** (with an optional `1280×960` 2× mode if desired; remove fake 5M/12M/20M/40M options).
2. **Raise JPEG quality quantization table**: At 640×480, a high-quality JPEG (~60–90 KB) has **~2–3× more bits per real pixel** than a 165 KB 2560×1920 upscaled JPEG, while cutting encode + SD write latency by ~4×.
3. **Lock video to native `640×480` @ 30 fps**: Eliminates interpolation mush and makes MJPEG compression dramatically cleaner.

## 2. Tune the GalaxyCore `GC0310` I2C Register Init Table

Once the 4 MiB flash dump is captured, `tools/fw/analyze.py` scans for GC0310 sensor strings (`0310`, `GC0310`) and I2C register-pair sequences (`reg, val` pairs with page-select register `0xFE = 0x00 / 0x01 / 0x02`).

### Key GC0310 Register Pages & Tuning Targets (Bright Sunlight + Indoor Play)

| Issue on Stock Firmware | GC0310 Subsystem | Tuning Direction |
| --- | --- | --- |
| Blown-out bright backyard highlights (direct sunlight) | **Page 1 — AEC Target (`Y_target`)** | Lower `AE_target` slightly (~10–15% below OEM default) to protect sky, leaves, and pale surfaces |
| Motion blur when a 7-year-old snaps while moving | **Page 1 — Max Exposure Time & Analog Gain** | Cap max exposure lines tighter and allow moderate analog gain (`0xB0` / `0xB1` global/pre-gain) so shutter stays faster indoors and under shade |
| Harsh white "electric" halos around tree branches & toys | **Page 0 / Page 2 — Edge Enhancement / Sharpening** | Dial back digital edge-sharpening gain by ~25–35% for a cleaner, more natural lo-fi look |
| Muddy or washed-out backyard greens | **Page 2 — Color Matrix & Saturation** | Keep AWB neutral-warm; slight gentle saturation lift without clipping red/green channels |

> **Verification rule:** Never guess register addresses blindly — extract the exact OEM `GC0310` init table from the `XYX-4M` dump first, diff every register against the GC0310 datasheet, and test one register group at a time under the one-change-per-flash discipline.

## 3. Physical Optical Check (Zero Firmware Risk)

Before tuning registers, inspect the clear plastic lens protector over the recessed front GC0310 lens:
- Check for a factory shipping film still stuck to the lens window.
- If the plastic window is scuffed or cloudy, gently polishing with PolyWatch / microfiber (or cleaning inner haze if the case is opened for SPI backup) often adds more real sharpness than any ISP tweak.

## 4. Future Phase: Creative Lo-Fi Film Looks (Inspired by `godox_c100`)

Once Tier 2 (`hxsdk` / capture hook) is running, we can optionally offer a clean toggle for kid-friendly creative looks (e.g. **Natural VGA**, **Warm Film**, **Retro B&W Dither**) — always keeping the primary Quest photo clean and natural unless a look is selected in Settings.
