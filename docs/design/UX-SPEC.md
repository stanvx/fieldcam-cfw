# FieldCam • First Words

The compass opens a field journal. Each clue shows one familiar object. Find it, take a picture, and the picture becomes that entry. A retake can improve a page. It never earns another star or opens a game.

| [Menu](mocks/01_main_menu.png) | [Peek · photo set](mocks/02_viewfinder_peek.png) |
| --- | --- |
| ![Four enamel tools with Shoot selected](mocks/01_main_menu.png) | ![Green leaf on a sunlit trail](mocks/02_viewfinder_peek.png) |
| [Field Dex · illustrated set](mocks/03_quest_board.png) | [Parent Settings](mocks/04_parent_settings.png) |
| ![Three collected photos and two illustrated clues](mocks/03_quest_board.png) | ![Camera Mode open with Explorer selected](mocks/04_parent_settings.png) |

These are native-size design references. The screens show separate moments and two interchangeable clue sets. The photos standing in for captures are examples. The device should always use the child's own thumbnails.

## Display

Work at 320 × 240, with the origin at the top left. Rectangles below use (x, y, width, height). Text y values are baselines. Keep art and text on separate layers. Snap positions to whole pixels on the display. Use a one-pixel inset for strokes and antialias the source artwork before indexing.

| Use | sRGB | Palette index |
| --- | --- | --- |
| Ink and status bar | `#12161F` | 1 |
| Raised shadow, header | `#1C2230` | 2 |
| Paper and light text | `#F8F6F0` | 3 |
| Finder brackets | `#FFFFFF` | 4 |
| Focus and discoveries | `#F5C542` | 5 |
| Pressed edge | `#E69126` | 6 |
| Battery and unlock | `#2ECC71` | 7 |
| Strap stripe and errors | `#E74C3C` | 8 |
| Secondary text | `#9AA5B8` | 10 |
| Keyline | `#475569` | 11 |
| Tile | `#242C3E` | 12 |
| Warm inset, empty star | `#F0EADC` | 13 |
| Row divider | `#CCCCCC` | 212 |

Use index 0 for transparency. Avenir Next Heavy sets the mock labels, Bold sets the parent rows. No font is bundled. Match those metrics with a licensed or open sans when baking the device glyphs. Use 22 px for the peek word, 19 for the HUD, 16 for menu actions, 15 for the header, 14 for settings, 12–13 for badges and numbered captions, and 24 for the habitat count. Keep sight words uppercase and unbroken. For a long caption drop the entry number first. For a two-word clue use two centered lines. Never shrink below 12 px.

## Main menu

- Header (9, 6, 302, 30), radius 15. The three stripes identify the camera. Title starts at (45, 27), mode at (146, 11, 81, 20), SD at (240, 13) and battery at (269, 15). Use FIELD CAM for a blank name. For a long owner title, reclaim the stripes and reduce to 12 px, then ellipsize the name only. Keep the full value in the editor. Omit the SD symbol if absent.
- Four 145 × 89 keys at x = 11, 164 and y = 44, 142. Use 14 px corners and a 3 px lower edge. Place each 64 × 64 icon at (+41, +3) and center its label at (+73, +80). Reading order is SHOOT, FIELD DEX, ALBUM, MUSIC. The compass uses `quest.png`. Focus has a 4 px gold rim, ink inset, cream face and paired pointers. Press sinks the face 2 px. No idle motion.
- D-pad moves spatially. Shutter release opens the selection unless the hold has fired. Restore focus on return. If games are OPEN, use three columns at x = 12, 114, 216 with 92 px keys and add the trophy as GAMES. Skip the empty sixth position. HIDDEN HOLD restricts games to parents. LOCKED OFF removes access even for parents.

## Viewfinder

- Fill the screen with live video. In Explorer the bar is (0, 0, 320, 28). Draw the clue at (6, 2, 24, 24), word at (39, 21), then five stars centered at (223 + 20i, 14) for i = 0…4. Fill only the corresponding discovered slots. The example has BUG and RED. Each corner has two 16 × 2 arms inside (12, 36, 296, 192), with a fine dark edge for sunlight.
- Right shows the centered card (108, 62, 104, 116) for 2 s. Place 64 × 64 art at (128, 72) and center the word at (160, 165). The normal finder leaves about 88% visible. The temporary card reduces that to about 72%. A shutter press clears it immediately. Left toggles the overlay. Up and Down cycle through all five entries.
- After a successful save, show NEW FIND or UPDATED for 1.5 s at (100, 196, 120, 26). Retakes update one thumbnail. A failed write leaves the old discovery untouched and shows the storage error. Never composite the overlay into a JPEG. Point & Shoot suppresses the HUD. Film Roll hides review until the configured limit or parent override.

## Field Dex

- The header replaces the owner title with FIELD DEX and shows a habitat selector at (174, 10, 130, 22). The six cells are 92 × 88 at x = 12, 114, 216 and y = 45, 142. A 2 px cream outline sits 3 px outside the focused cell. Move with the D-pad. Shutter on a clue opens its finder. On a collected photo, offer a review and retake.
- For a discovery place the 80 × 60 thumbnail at (+6, +5) on gold, then a dark 20 px disc with a star at (+79, +12). For a clue place the 64 × 64 illustration at (+14, +4) on slate. Use 62% saturation and 88% brightness in the reference. On hardware use a precomputed palette lookup. Center captions at (+46, +82).
- Number by pack order, independently of image IDs. Backyard uses #01 LEAF, #02 BUG, #03 BARK, #04 RED and #05 CLOUD. FLOWER belongs to Camping. The sixth cell shows habitat and total counts from the loaded packs. The example shows 3/5 and 3/20. Select it to change habitat. At five discoveries keep the collection available for retakes.

## Parent Settings

Hold Shutter on the main menu or Up + Down together for 3 s. At 600 ms reveal progress at (80, 212, 160, 14). Release early to cancel. At 3 s open once and consume the release. Use an open lock in the header and return to the locked state on exit.

The gear occupies (12, 5, 28, 28). The paper panel is (9, 38, 302, 194). Align labels at x = 20 and values to x = 300. Owner baseline is 57. The expanded mode panel is (10, 65, 300, 63) with option centers at x = 81 and 224 and baselines 100 and 121. A check and gold fill mark the current mode. The other row baselines are 146, 172, 198 and 224.

| Row | Choices |
| --- | --- |
| Owner Name | Up to 12 uppercase letters, digits, spaces or apostrophes. ALEX is an editor example only. |
| Camera Mode | EXPLORER, POINT & SHOOT, FILM ROLL 24, MENU |
| Games Policy | HIDDEN HOLD, LOCKED OFF, OPEN |
| Photo Size | NATIVE 640x480, CLEAN 1280x960 |
| Sound | SOFT SHUTTER, SILENT, STOCK |
| Look | NATURAL, WARM FILM, RETRO B&W |

Up and Down move rows. Shutter opens an editor and confirms. Left and Right change a value or name position, Up and Down change a character. Back cancels the draft. Keep destructive actions outside this list and require a separate confirmation.

## SD artwork and missing pictures

The default [picture dictionary](../../assets/cards/) uses one illustrated subject on ivory. The [photographic set](../../assets/photos/) has the same ten filenames. Choose one input directory for the card packer and Studio. For example, pass `--in-dir assets/photos` to the packer and `--cards-dir assets/photos` to Studio for the photo treatment. The [menu](../../assets/menu/) uses transparent PNGs. Neither set embeds captions.

Each 256 × 256 master packs to one 4,680-byte FCRD v1 file with an 8-byte header followed by 24 × 24 and 64 × 64 indexed pixels. Ten clues and six icons take 74,880 bytes before filesystem overhead. The 216-colour cube adds grain to pale backgrounds and can lose fine fur, spokes and glass highlights. Keep the large silhouette. Repaint only changed regions, including the full previous card and its shadow when clearing.

If the SD card or an individual `/EXPLORER/CARDS/<ID>_<NAME>.CRD` is absent, unreadable, truncated or invalid, clear the old image immediately. Move the HUD word to x = 6. Pressing Right opens a compact word card (96, 94, 128, 52) with centered text. Center the word in an uncollected Dex cell. Use a colour swatch only for an actual colour clue. Never show an empty picture well, fabricated icon, broken-file glyph or previous target. A valid captured thumbnail always takes priority. If that thumbnail disappears, preserve the discovery and caption without substituting a reference picture for the child's photo. Missing storage must never signal a successful save.

## Artwork sources

The built-in image generator produced the enamel tools and the picture dictionary. The prompt set specified front-facing rounded enamel miniatures with petrol rims, amber, ivory, turquoise, vermilion and upper-left highlights on transparency. The six subjects were a glass-lens field camera, brass compass, instant landscape prints, padded headphones, star cup and gear. The clue plate used opaque gouache, bold coloured contours, ivory paper, one isolated object per cell and no lettering. Subjects were a leaf, ladybug, sunflower, bark-covered trunk, cloud, toy car, wheel, book, glass marble and matching plush bear.

The photos are square crops of PxHere images marked [CC0](https://creativecommons.org/publicdomain/zero/1.0/) on their individual source pages. BOOK uses a stack of hardcovers to make the page edges clear without relying on a particular cover.

| Backyard and Camping | Indoor |
| --- | --- |
| [11 LEAF](https://pxhere.com/en/photo/988250) | [19 TOY](https://pxhere.com/en/photo/124418) |
| [12 BUG](https://pxhere.com/en/photo/965082) | [20 WHEEL](https://pxhere.com/en/photo/855059) |
| [13 FLOWER](https://pxhere.com/en/photo/629870) | [21 BOOK](https://pxhere.com/en/photo/937988) |
| [14 BARK](https://pxhere.com/en/photo/697878) | [23 SHINY](https://pxhere.com/en/photo/915002) |
| [15 CLOUD](https://pxhere.com/en/photo/667137) | [24 SOFT](https://pxhere.com/en/photo/1042472) |

The mockups also use the [forest trail](https://pxhere.com/en/photo/715758) and example captures of a [leaf](https://pxhere.com/en/photo/837788), [ladybug](https://pxhere.com/en/photo/598693) and [red poppy](https://pxhere.com/en/photo/1410691).
