# Field Dex artwork

The XYX app uses the numbered PNGs in [cards](cards/). The number is the permanent clue ID on the card. Keep it when replacing art or moving a clue between habitats. The [catalogue](../quests/catalog_120.json) groups 120 clues into twelve habitats. Five extra pictures support the four classic hunts. The build packs each picture once to a 64×64 NV21 tile. The app reads only the five tiles on the current page and samples them for the 24×24 finder icons.

The PNGs with IDs 1, 4, 7, 17, 22, 25–27, 32–37, 39–40, 50–54, 56, 59–60, 62–67, 69–74, 77, 80–81, 83–84, 86–94, 96, 99–105, 107–109, 112–113, 115–120, 122–125, 127 are from [Microsoft Fluent Emoji](https://github.com/microsoft/fluentui-emoji/tree/1ffb34c752ecf5d402f04cfb4b392c77f57c54bc), 3D set, under the [MIT licence](cards/FLUENT-LICENSE.txt). The SD build carries this notice in \`CARDS/LICENSE.TXT\`. The other cards are FieldCam illustrations. `menu/magic_wand.png` on the Studio tile is from the same Fluent Emoji commit and licence.

## Alternate indexed sprite packs

FieldCam CFW does **not** require procedural pixel art. `tools/assets/generate_sprites.py` exists only as a zero-dependency placeholder set so `make check` works on a fresh clone.

For production camera builds, you get much crisper, friendlier visuals by dropping **hand-crafted PNGs** (drawn in Aseprite/Figma, illustrated, or generated with an image model) into `assets/custom/`:

```text
assets/custom/
├── 11_LEAF.png        # Any square PNG with transparent background (e.g. 256x256 or 64x64)
├── 12_BUG.png
├── 13_FLOWER.png
└── ...
```

### Packing custom PNGs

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
