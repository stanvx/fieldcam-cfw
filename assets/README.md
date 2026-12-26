# Custom Artwork & Icon Packs (`assets/custom/`)

FieldCam CFW does **not** require procedural pixel art. `tools/assets/generate_sprites.py` exists only as a zero-dependency placeholder set so `make check` works on a fresh clone.

For production camera builds, you get much crisper, friendlier visuals by dropping **hand-crafted PNGs** (drawn in Aseprite/Figma, illustrated, or generated with an image model) into `assets/custom/`:

```text
assets/custom/
├── 11_LEAF.png        # Any square PNG with transparent background (e.g. 256x256 or 64x64)
├── 12_BUG.png
├── 13_FLOWER.png
└── ...
```

## Packing Custom PNGs

With Pillow installed (`pip install Pillow`), run:

```bash
python3 tools/assets/pack.py \
  --sprites-dir build/sprites \
  --png-dir assets/custom \
  --pak-out build/ASSETS.PAK \
  --header-out firmware/explorer/fallback_pack.h \
  --sheet-out build/sprite_sheet.ppm
```

Any matching `<ID>_<NAME>.png` (or `<NAME>.png`) in `--png-dir` automatically overrides the placeholder sprite:
- Resizes cleanly to `64×64` (Peek Card) and `24×24` (HUD mini-icon)
- Maps transparent pixels (`alpha < 128`) to chroma-key index `0`
- Quantizes visible pixels into the shared 256-color camera palette with zero runtime decoding cost on the AX329x SoC
