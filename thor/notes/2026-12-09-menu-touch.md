# Touch on the save lists and the icon menus — 2026-12-09

Taps on the bottom screen now drive the save lists and every icon menu, in
both games, by the recipe of `2026-12-02-panel-touch.md` §4: the cursor is
read from RAM, walked with the D-pad one press at a time (re-read before
each), then A. Code: `shared_game/pregame_panel.h` (save-list branch,
generic-menu branch, `read_menu`, `ground_around`), `save_files_picker.h`
(`list_view`), each game's `*_pause_cursor` / `*_save_list`.

## 1. What a tap does

| screen | tap | cursor from |
|---|---|---|
| save list: Continue, Copy, Erase; Save in the Pause menu | a file's row: Up/Down to it, A. Scrollbar upper/lower half: to the file just past the box (scrolls), no A | the picker's r8 at its frame wait; highlight = the per-move blit's r8; window = extension header |
| title menu (strip) | an icon: Left/Right, A (unchanged) | generic menu ctx `[0x030000E8]` / `[gs::ram(0x03001F38)]` +0x8C, count +0x8E |
| Yes/No questions (Erase, Copy) | an icon: Left/Right, A | the same generic menu (count 2) |
| main menu (A), shop menu | an icon: Left/Right (shorter way, wraps), A | the same generic menu (count 4) |
| Pause menu (START) | an icon: Up/Down (straight, no wrap), A | field ctx byte: TLA `[0x0300006C]`+0x8A70, TBS `[gs::ram(0x03001EBC)]`+0x6D30, while +0x15E / +0x176 = 1 |
| any menu or shop in play | empty ground outside every window (9×9 px of panel ground in the mirror): **B** | — |
| everything else (windows, lists, battle) | dropped | — |

## 2. Why taps were dropped on the save lists

Measured before the change, TLA Continue list, tap at console (120,59):
`menu: ... dropped, not ready` — the only Menu tap branch was the title
menu's, which needs the strip; the lists are the whole picture.

## 3. Measured

- Main menu, shop menu, Yes/No: generic ctx valid (TLA ctx 0x0203850C main,
  0x02037230 shop; TBS 0x020367CC, 0x02036CFC), ids `01 0F 02 07` (main),
  `11 12 13 14` (shop). Icon centres x 64/88/112/136, y 152, both games. The
  shop adds the keeper's 32×32 portrait (4,4) and 16×16 text sprites, the
  Yes/No adds text sprites: in play only priority-0 32×32 sprites within 8 px
  of the highlight's row count. The title strip keeps the old exact test.
- Pause: generic ctx null. Cursor byte 0/1/2 after START, +Down, +Down
  (`cand.py` over three dumps), both games; icons a column at x 76, y centres
  60/84/108.
- Save box: rows from window tile (x,y,w,h): x0 = 8x+4, y0 = 8y+4, 16 px per
  row; scrollbar column 8(x+w−1)..8(x+w), ±4 px. Up/Down step one file
  through all nine (`save_files_picker.h`), so moves = |target − file|.

## 4. Verification (desktop, launcher env, scratch saves)

Each case: the taps run, every press the touch code made is replayed as
`GSR_PANEL_PAD_AT` at the same frames, and the memory dumps (EWRAM, IWRAM,
IO, palette, VRAM, OAM) are compared. Timer counters (IO 0x100–0x10F) are
left out: they moved with host load alone (a mirror dump in the run, 10 runs
at once), never with input.

| case | TLA | TBS |
|---|---|---|
| Continue row 0 (A), row 1 or 2 (Down…, A on an empty file) | 0 B differ | 0 |
| scrollbar lower half (3 Downs, window 0→1), then a row | 0 | 0 (+2 Ups, A) |
| Erase row 0, then Yes on "OK to erase this?" (Right, A) | 0 | 0 |
| title strip option 1 (A) and 3 (2 Rights, A), old code path | 0 | — |
| main menu options 0, 1, 2, 3 | 0 each | 0 each |
| Pause options 0 (Save, then a row), 1 (QoL), 2 (settings) | 0 each | 0 each |
| shop menu options 1, 3 | 0 each | 0 each |
| ground tap on main menu / Pause → B | 0 / 0 | 0 / 0 |
| tap on the party window (150,20) | dropped, 0 | dropped, 0 |

The save-list tap runs also differ from a no-tap run (1.9k–198k bytes): the
presses landed. Every other case logs its presses.
Unchanged screens: `menu-regress.sh` with the pre-session binaries vs these,
see §6.

## 5. Open

- **Lists inside the menus are not touched yet**: the character pick
  ("Whose item?"; TLA cursor is a stack local, 0x03007DE8), the Item grid,
  Psynergy list, Djinn screen, Status, settings sliders, Quality of Life
  window, the shop's buy/sell lists and who-for/how-many, and battle
  (command row is BG1, cursor not in the generic ctx; pickers; targets).
  Each needs its own cursor found in RAM.
- Non-USA revisions: the Pause offsets are measured on USA only.
- Title-menu ground taps do nothing (no B there); a choice, not measured.

## 6. Regression and device

`menu-regress.sh` (no taps; title menu, name entry, field, town, shop, battle,
world maps, R-map, every panel frame) on binaries built from 3aaa71e vs these:
**485 / 485 PNGs identical**.

Thor (b063d8b9), this APK, engines re-linked, launcher rebuilt both. TLA:
intro and title by tap; a stray title-menu tap chose Battle (option 4, 3
moves) and its file list took a row tap (Up, A, refused on the empty
Autosave, as by button); title menu Continue by tap; the Felix row by tap
loaded the file; main menu Djinn by tap (1 move, A); Pause Quality of Life
by tap (1 move, A); ground tap on Pause → B. Focus stayed on GameActivity.
No save written; left on the launcher. TBS and the shop menu: desktop only.

Full-screen sub-screens (Djinn, Quality of Life) show no ground, so they
have no touch B: a button backs out of them (seen on the Thor).
