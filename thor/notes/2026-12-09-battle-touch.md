# Touch in battle (2026-12-09)

Taps on the bottom screen drive battle, both games, through the menu lists'
path (`2026-12-09-list-touch.md`): the cursor is read at the frame call, the
walk presses one D-pad key at a time, then A. Code: `shared_game/menu_lists.h`
(`kBattleIcons`, `PagedSite`, `TargetSite`, `on_battle_frame_call`,
`icon_row_x0`, `page_tap`, `target_tap`), `pregame_panel.h` (list branch, now
also `Screen::Battle`), site tables in `tla_new_game.cpp` / `runner_ram_code.cpp`.

## 1. What a tap does

| screen | tap | result |
|---|---|---|
| Fight / Run / Status, a member's commands | an icon on the band (rows 128-159) | Left/Right to it, A |
| Psynergy, Djinn, Summon, Item picker | a row on the page shown | Up/Down to it, A |
| a picker with more than one page | the page marker (top edge, x 204 on) | Right (next page) |
| target pick, allies | a member's column in the HP box (rows 0-25) | Left/Right to it, A |
| target pick, enemies | the enemy's name below (not the HP box, ground or band) | A |
| any of these | empty ground | B |
| messages, the HP box's Djinn counts, the band's portrait and label | | dropped |

Only the targeted enemy's name is on the bottom screen, so another enemy is
chosen with the D-pad (taps on the top screen are out of scope).

## 2. Sites (USA, measured)

All read at the call to the frame routine (TLA 0x08013560, TBS 0x080030F8),
keyed by return address.

| screen | TLA lr | row / first / count | TBS lr | row / first / count |
|---|---|---|---|---|
| icon rows | 08045FF6 | cursor [[sp+18]], count [[sp+10]] | 0802260A | same |
| Psynergy | 0804A814 | r8 / r11 / sp+44 | 08026028 | r10 / sp+3C / sp+44 |
| Djinn | 080490BE | r10 / r11 / sp+34 | 0802489C | r10 / r11 / sp+34 |
| Summon (4 a page) | 08049958 | r10 / r11 / sp+50 | 08025104 | r10 / r11 / sp+50 |
| Item | 0804A0DE | r8 / r9 / sp+48 | 080258C6 | r8 / r9 / sp+48 |
| target | 0804B646 | cursor sp+44, count sp+3C, ids [sp+14] | 08026E1C | ids [sp+1C] |

Pickers: 5 rows a page (Summon 4); Up/Down wrap in the page, Left/Right turn
it. Target ids: halfwords, 0xFE skipped, 0x80+ enemies, allies the character
ids (TLA Felix/Jenna/Sheba = 4/5/6); entry i is HP box column i (pointer
positions over 3 allies, TLA). Found with `GSR_FRAME_CALL_TRACE=64` (stack
words now settable, 16-64) and the code around each frame call (capstone in
`gsbuild`); `GSR_ENTRY_TRACE=<lo>-<hi>` (new) prints every routine entry in a
range, which showed the pickers call the frame routine every frame.

## 3. Layout (console px), both games

- Icons: 24 px apart, rows 136-159. Left edge = highlight x + 15 − 24·cursor
  (the highlight: affine 32×32 priority-0 sprite, tile 472 TLA / 440 TBS,
  x 17 + 24k on a command row, 73 + 24k on Fight). Icon rows start x 32
  (commands) and 88 (Fight).
- Pickers: hand = OAM tile 4, 16×16, priority 0, mode 0 (a blended tile-4
  sprite sits on the band during targets); a row's top is 8 px above the
  hand's, rows 16 px. Taps from the hand's x to x 236.
- HP box: top right, one 48 px column a member, right-aligned (x0 =
  240 − 48n), rows 0-25; the Djinn counts left of the columns drop.

## 4. Verification (desktop, launcher env, scratch saves)

Each case: taps; then the presses they made, replayed (`GSR_PANEL_PAD_AT`);
then no taps. Memory (EWRAM, IWRAM, IO, palette, VRAM, OAM) compared at the
end, timers excluded. Bytes differing, tap vs replay (tap vs none).

| case | TLA (tla.state5) | TBS (tbs.state5) |
|---|---|---|
| Fight icon 0 (A) / Run icon (R, A) | 0 (6131) / 0 (4196) | 0 (5963) / — |
| command Psynergy (R, A) / Item (4 R, A) / Djinn (2 R, A) | 0 (8470) / 0 (9436) / — | — / — / 0 (8881) |
| Psynergy row 2 (D D A), then ally column 1 (R A) | 0 (8713) | row 0, then column 1: 0 (8051) |
| Item page marker (Right), then page 2 row 0 (A) | 0 (1518) | — |
| Item row 2 (D D A) | — | 0 (608) |
| Djinn row 0 / Summon row 0 | 0 / 0 | 0 / 0 |
| enemy name (A) | 0 (3036) | 0 (2606) |
| ground: command row / picker / target → B | 0 / 0 / 0 | 0 / — / 0 |
| HP box Djinn counts (ally pick) | — | dropped |

A tap within 30 frames of an A or B is refused (`kMenuAfterA`, as in the
menus; the pad holds A 6 frames).

Regression: `menu-regress.sh` (no taps; title, name entry, field, town, shop,
both battle states, world maps, R-map, every panel frame) vs the 12-08 tree
in `work/tmp/merge/post2`: 485/485 identical.

## 5. Thor (b063d8b9, APK from 39a7149)

Launcher rebuilt both games. TLA, owner's file, world map encounter with
three enemies (Giant Bat ×2, Wild Wolf), all by `input -d 1 swipe`:
Felix's enemy name → A; Jenna: Item icon (4 moves, A), ground → B, Item
again, Herb row → A, Sheba's HP column (1 move, A); Sheba: Psynergy icon,
Whirlwind row 1 → range target, name → A; the round played. App then
force-stopped, nothing saved. TBS not run on the device.

## 6. Open

- Savestates hold one enemy, two or three allies, one Djinni and one summon
  per member: a 4-member party and multi-page Psynergy, Djinn and Summon
  lists are untested (checklist, "Needs savestates from play"). Three
  enemies (Thor): the name tap confirms the one named; others need the D-pad.
- The in-battle Status screen (Fight row icon 2) is not touched.
- Addresses are USA only; other revisions abort, as for the menu lists.
