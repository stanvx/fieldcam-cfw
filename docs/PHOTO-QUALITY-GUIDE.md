# Photo Quality Upgrade Guide (`GC0310` Dual-Sensor Tuning)

The live SD card inspection proved why stock output from this camera looks soft and slow:
- `PHOTO/PHO00000.JPG` is **2560×1920** (~165 KB) — a **4× linear (16× area) software upscale** from the native **640×480** GalaxyCore `GC0310` sensor, followed by heavy JPEG quantization.
- `VIDEO/MOV00000.AVI` is **1440×1080** @ 30 fps MJPEG (8.2 Mbps) — also heavily upscaled.

## 1. Use 1M on the main camera and 2× in the app

The matched kitchen photos showed similar detail at 1280×960 in both modes. The 2560×1920 shots took more than twice the space and showed little extra detail. App 1× (640×480) saves space and can look slightly blockier when enlarged.

The app uses JPEG encoder step 3. Steps 1 and 2 produced the same quantization table on the camera. Use 640×480 for video to match the sensor's native dimensions.

## 2. Use gentler sharpening in the app finder

Studio's Photo Test compared factory edge strength `0x65` with `0x43` on the GC0310. With the camera resting and exposure held at 600 lines, the softer setting cut the measured edge halo score by about 30% in both pairs. The app applies `0x43` at runtime and restores the factory value on leaving the finder.

The shorter 360- and 240-line exposure limits made this indoor scene about 26% and 44% darker respectively. The app keeps the factory exposure limits. A handheld comparison is still needed to measure any reduction in motion blur.

### Untested GC0310 tuning targets

| Issue on Stock Firmware | GC0310 Subsystem | Tuning Direction |
| --- | --- | --- |
| Blown-out bright backyard highlights (direct sunlight) | **Page 1 — AEC Target (`Y_target`)** | Lower `AE_target` slightly (~10–15% below OEM default) to protect sky, leaves, and pale surfaces |
| Motion blur when a 7-year-old snaps while moving | **Page 1 — Max Exposure Time & Analog Gain** | Cap max exposure lines tighter and allow moderate analog gain (`0xB0` / `0xB1` global/pre-gain) so shutter stays faster indoors and under shade |
| Muddy or washed-out backyard greens | **Page 2 — Color Matrix & Saturation** | Keep AWB neutral-warm; slight gentle saturation lift without clipping red/green channels |

Use the original `XYX-4M` dump to identify factory register values. Studio's Photo Test can change and restore those values at runtime, so a sensor trial can run from the card.

## 3. Physical Optical Check (Zero Firmware Risk)

Before tuning registers, inspect the clear plastic lens protector over the recessed front GC0310 lens:
- Check for a factory shipping film still stuck to the lens window.
- If the plastic window is scuffed or cloudy, gently polishing with PolyWatch / microfiber (or cleaning inner haze if the case is opened for SPI backup) often adds more real sharpness than any ISP tweak.

## 4. Future Phase: Creative Lo-Fi Film Looks (Inspired by `godox_c100`)

Once Tier 2 (`hxsdk` / capture hook) is running, we can optionally offer a clean toggle for kid-friendly creative looks (e.g. **Natural VGA**, **Warm Film**, **Retro B&W Dither**) — always keeping the primary Quest photo clean and natural unless a look is selected in Settings.
