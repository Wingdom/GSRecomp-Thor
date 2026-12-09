# Touch the lists inside the menus (2026-12-09)

A tap becomes D-pad presses then A, as on the icon menus
(`2026-12-09-menu-touch.md`). Code: `shared_game/menu_lists.h`, `pregame_panel.h`.

## 1. What a tap does

| screen | tap | result |
|---|---|---|
| Whose item? / Whose Psynergy? / Status pick | a party head | Left/Right to it, A |
| Which item? / Which Psynergy? / Status > A (Psynergy) | a row on the page shown | Up/Down to it, A |
| an item's commands (Use Equip Details / Give Remove Drop) | a command | Up/Down, Left/Right, A |
| a shop's wares (Buy) | an icon or its price tag | Left/Right to it, A |
| Quality of Life | a row; title line; help line | Up/Down, A (A cycles a value or opens a page); L; R |
| Pause > settings | a row's label; its value left/right of x 176 | Up/Down only; then Left / Right |
| any of these | empty ground | B (as on the icon menus) |

## 2. Where each cursor is (USA, measured)

Read at the list routine's call to the frame routine (TLA 0x08013560, TBS
0x080030F8), keyed by return address; registers at the call, `sp+n` words.

| list | TLA lr | cursor / count | TBS lr | cursor / count |
|---|---|---|---|---|
| Whose item? | 080FA726 | sp+14 / sp+10 | 080A3762 | r8 / sp+18 |
| Whose Psynergy? | 080FD174 | sp+14 / sp+10 | 080A624A | r10 / sp+18 |
| Status pick | 080FEA16 | sp+4 / r8 | 080A7BC4 | r10 / r11 |
| item commands | 080FB2EA | r8 / 6 | 080A4350 | r10 / 6 |
| shop wares | 08108D2A | sp+24 / r8 | 080B0C58 | r7 / r9 |
| settings | 080403C4 | r9 / 5 | 0801D772 | r9 / 5 |

Paged lists share a helper (TLA 0x080F8F9C, TBS 0x080A1FD4): (0, count, 5,
&row, &page); Left/Right page, Up/Down row; the object's +0x14 is the count.

| list | TLA lr | object / row / page | TBS lr | object / row / page |
|---|---|---|---|---|
| Which item? | 080FC886 | r8 / sp+38 / sp+30 | 080A5962 | r8 / sp+38 / sp+30 |
| Which Psynergy? | 080FDCEC | [sp+8] / sp+48 / sp+40 | 080A6ED6 | [sp+8] / sp+44 / sp+3C |
| Status Psynergy | 080FFDC0 | r6 / sp+24 / sp+1C | 080A91E0 | r6 / sp+20 / sp+18 |

Quality of Life is the host's: `gsr::qol::menu` (game callback `qol_list`).
Found with `GSR_FRAME_CALL_TRACE=1` (every frame call's lr, sp, r4–r11, 16
stack words): move the cursor, diff.

## 3. Layout (console px)

- Heads: 4 a row, 24 px from x 4, y 0–32 (the cursor's four shown).
- Paged lists: 16 px rows placed from the hand (OAM tile 260, 16×16, prio 0):
  cursor row top = hand y − 10; taps from hand x to x 236.
- Item commands: 3 × 40 px from x 108, 2 × 8 px from y 29, ±3 px slack.
- Shop: icons 32 px apart from x 8, y 104; tags count (y 98–134).
- QoL: 6 × 12 px rows from y 36, x 16–224; title from y 22, help from y 118.
- Settings rows: 46, 62, 78, 104, 130, 154. A and B close it: no A on labels.

## 4. Walk

Closed loop: before each press, re-read the list's latest note (≤ 2 frames
old; a move's redraw makes other frame calls for a few frames, so it waits).
Rows first, then along the row, never across a wrap. Abandoned with no A
after 30 frames without a note, a page/scroll change, more moves than
entries, or 120 frames.

## 5. Verification (desktop, launcher env, scratch saves)

Taps, then the presses they made replayed by `GSR_PANEL_PAD_AT` at the same
frames; memory dumps compared, timers excluded (menu-touch note §4).

| case | TLA | TBS |
|---|---|---|
| Item pick: head 0 (A), head 2 (2 R, A) / head 1 | 0, 0 | 0 |
| Item pick: head 2 with a party of 2 | — | dropped (no entry) |
| Psynergy pick head 1; Status pick head 2 / 1 | 0, 0 | 0, 0 |
| Item list row 3 (3 D, A); page 2 row 0 (A) / row 4 | 0, 0 | 0 |
| Psynergy list row 2 / row 1 | 18 B* | 0 |
| Status Psynergy row 2 | 0 | 0 |
| item commands Use, Details, Give / Use, Equip, Drop | 0, 0, 0 | 0, 0, 0 |
| shop item 0 (A), item 3 (3 R, A) / item 1 | 0, 0 | 0 |
| QoL row 1 / row 3 (D…, A) | 0 | 0 |
| QoL help line → R, title → L | cursor 0→6 | 0→6→0 |
| settings label → reached (no A); value → Left/Right | 0, 0, 0 | 0, 0 |

\* 0x03007B24–3A: dead stack below the live frames. QoL state is the host's,
so those were checked by the logged cursor. QoL changes `config.ini` /
`game_options.ini`: back them up and restore after each run (a trace left
`ViewMode=1`, which turned the panel off; restored).

## 6. Regression

`menu-regress.sh`, b4f26e3 binaries vs this change: 485/485 panel outputs
identical (no taps: every list hook only notes, never writes).

## 7. Open

- Djinn screen: cursor not near the frame call (state machine, `[0x030000DC]`).
- Give/Equip target pick (TLA lr 0x080FAAD8), Status > Select (TLA lr
  0x080FE7D2), shop Sell etc. (TLA helper 0x08108690, 6 callers), the paged
  helper's 4th caller (TLA 0x08100388 / TBS 0x080A9852): not wired.
- Addresses are USA only; other revisions abort, as name entry already does.

## 8. Thor (b063d8b9, APK from 4376ce2)

Game sources changed, so the launcher rebuilt both games ("Build both").
TLA by `input -d 1 swipe`: Item → head 1 Jenna → row 2 Padded Gloves →
Details, each logged `touch ... A` and showed the next screen. Left in the
field, nothing saved. TBS, QoL, settings, shops not run on the device.
