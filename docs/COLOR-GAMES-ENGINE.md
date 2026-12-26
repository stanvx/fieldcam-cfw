# Microsecond YUV Color-Sensing Engine & Camera Games

Implemented in [`firmware/color_engine/`](../firmware/color_engine/) and [`tools/color/generate_lut.py`](../tools/color/generate_lut.py).

## Why This Works on 100 MHz / 8 KiB-Cache Hardware
- **Native YUV (YCbCr):** The GC0310 / AX329x preview buffer is natively YUV — brightness (`Y`) is already separated from chromaticity (`U`, `V`).
- **Sparse 8×8 ROI (64 pixels) + Bucket Voting:** Never averages colors (so Red + Green never falsely averages to muddy Yellow). Requires `>= 30/64` votes (>45%) to charge up.
- **256-Byte LUT (`(u & 0xF0) | (v >> 4)`):** Zero floats, zero division, zero branching. Center cells around `(U=128, V=128)` map to `FC_COL_NONE` (free saturation floor). Dual **Daylight + Indoor** LUTs total **512 bytes**.
- **Anti-AWB & Shadow Guard:** Small 20–25% center ROI keeps AWB anchored; `avg_y < 42` triggers a subtle sun/pull-back cue.
- **Leaky-Integrator Reticle (`0..100`):** Outer ring fills clockwise (`+6` match, `0` hold band `18..29`, `-4` drain); inner dot tints live to whatever color the sensor sees right now.

## Five Real-World Camera Games (Same 64-Pixel Engine)
1. **Hungry Monster:** Cute corner monster holds a colored gem — lock onto that color in the real world and snap to feed & grow it.
2. **Paint-by-World:** 4-color 1-bit masks (dinosaur, rocket, butterfly) filled via `fc_paint_by_world_apply_mask()` with the **actual live camera textures** (grass, red toy, blue sky, yellow flower).
3. **Color Alchemy:** Scan two physical colors (`BLUE + YELLOW → Green Frog`, `BLUE + RED → Purple Dragon`) so Purple is *crafted* rather than sensed.
4. **Rainbow Rush:** Timed 5-color tag sprint around the house or backyard.
5. **Chameleon Run:** Bottom-30% live-HUD runner whose chameleon color is live-bound to the camera reticle.
