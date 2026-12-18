# 2026-12-18 · TBS Djinn tutorial (Flint): top screen no longer "horrible"

Owner trip report (`2026-12-17-trip-bugs.md` §3). States `tbs.flint-lesson`
(10300), `tbs.flint-exit` (7950). Desktop, launcher env, card path (`HIDE=""`),
panel up (`GSR_MAP_PANEL`), A every 126 frames from 10330.

## 1. What it was
- The lesson's Djinn screens are opened by the event, not the main menu: the
  field context's menu bytes (+0x172 / +0x176) stay 0. The menu workspace
  [0x03001F2C] is set, so the panel read them as a **shop** (10623-11998,
  12102-13130): BG0 + priority 0 moved below, nothing held on top.
- The Djinn screen writes its graphics over the field's tiles and takes the
  field's sprites, so the top showed the world map as garbage tiles.

## 2. Telling the screens apart (RAM dumps, `GBARECOMP_MEM_DUMP`)
| scene | +0x172 | workspace | flags 0x152 / 0x166 |
|---|---|---|---|
| Item / Djinn from the menu, town and world map | 1 | 0x03005AE0 or 0x0300347C | set |
| lesson Djinn screens (10625, 11000, 11995, 12300) | 0 | 0x03005AE0 | set |
| shop, inn, Sanctum, Artifacts, Repair | 0 | 0x0300347C | clear |
| field, main menu, map screen (R), lesson field (10320, 12050) | 0/1 | 0 | clear |

The workspace address is no tell (the town Item screen uses the shop's), nor is
ctx +0xD4C (set by the map screen). Story flags 0x152 and 0x166 are.
`tbs_pregame_field_menu_open`: menu byte, or workspace set and both flags.

## 3. Holding the field
Recognising the screen was not enough: the held field trails a main menu that
the lesson does not have, so its first recognised frame is already damaged.
New: while the field or a shop is up, the last two frames (sprites, tiles,
palette, registers) are kept (`gba_ppu.h` `field_copy_push`, ~100 KB a frame).
A field menu that arrives with the field's sprites already fewer than the older
copy's (lesson: 4 -> 0) holds that copy, frozen. Main-menu opens never take
this path (they arrive with the sprites).

## 4. Result (lesson, 10310-13510)
- Top: field held through both Djinn screens; frame-to-frame changes > 300 px
  only at the opens (16 747, 10 628) and closes (10 526), plus Flint's dialogue
  boxes on the field. Before: garbage tiles for ~2400 frames.
- The held picture is the console's drawing of the world map; it sits ~6000 px
  (rows 40-127) from the card's. Same jump as every world-map menu open on the
  Thor (`2026-12-17-menu-open.md` §4); not new.
- Bottom: the Djinn screens, as from the menu.
- Not changed: the lesson's own main menu (scripted, 10320-10623) stays on
  the top screen; it raises no flag and its window is a plain window.

## 5. No change elsewhere
- `menu-regress.sh` vs main: 485/485 identical.
- tbs.state3 A > Item (town), tbs.state1 A > Djinn (world map): 260 / 250
  frames, 0 differ from main; sudden hold never fired.
- tla.state1 A > Item: window shots at presents 60/120/200 differ only in the
  FPS overlay.

## 6. Reproduce
Scratch scripts: `run.sh STATE TRACE OUT START COUNT GSR_MAP_PANEL=dir`
(framedumps, `GSR_PREGAME_TRACE=1`; a sudden hold logs
"held the field copy (sudden menu)"). Trace: 10300 idle, then A
(0x3FE) for 6 frames every 126 frames from 10330.
