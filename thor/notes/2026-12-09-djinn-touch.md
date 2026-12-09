# Touch the Djinn screen (2026-12-09)

A tap becomes D-pad presses and then a button, as for the other menu lists
(`2026-12-09-list-touch.md`). Code: `shared_game/menu_lists.h` (`DjinnSite`,
`djinn_tap`), `pregame_panel.h` (list branch and walk).

## 1. What a tap does

| tap | result |
|---|---|
| a Djinni's name | Left/Right to its member's column, Up/Down to it, then A |
| a member's head | Left/Right to that column; no button |
| a member with no Djinn | dropped (the cursor does not go there) |
| top line, left box ("L: Char. Status") | L |
| top line or above, right box ("R: Set") | R |
| after A ("What will you do?"): a column, head to help box | Left/Right to its option, then A |
| anything else (help box, past the party) | dropped |

A asks what to do with the Djinni, one option per column. TLA: Set (own
column), Trade (a member with Djinn), Give (one without). TBS: Set, Give.
The "Is this OK?" confirmation that follows is not touched (checklist).

## 2. Where the cursor is (USA, measured)

Read when the screen's routine calls the frame routine (TLA 0x08013560, TBS
0x080030F8), keyed by return address. The routine is a state machine under
`[0x030000DC]`, but the cursor itself sits in registers and on the stack.

| | TLA | TBS |
|---|---|---|
| frame call lr | 081025C6 | 080ABCD2 |
| column (party member) | r11 | r5 |
| row (Djinni in the column) | sp+34 | r6 |
| party count | byte [sp+50]+215 | byte [sp+4C]+219 |
| Djinn per column | bytes r10+A0.. | bytes r9+A0.. |
| choice after A | sp+54 = 1; option = column | option sp+38 of sp+34 (r6 then a pointer) |

Found with `GSR_FRAME_CALL_TRACE=1`: Up/Down/Left/Right on the screen, diff
the lines. The disassembly agrees for TLA: Left/Right add ±1 to fp and
clamp to the count at +0x215; Up/Down wrap sp+34 over the column's count.

Moving column: TLA keeps the row (clamped to the new column), TBS resets it
to 0. The walk is closed loop, so either is fine.

## 3. Layout (console px), both games

- Hand: OAM tile 268, 16×16, priority 0 (not the lists' 260). At column c,
  row r it sits at x 56c, y 67 + 8r, bobbing a pixel.
- Columns: 56 px apart; names from x 8. Columns count from the hand's.
- Rows: 8 px on the 8 px grid from y 64; the help box starts at y 120.
- Heads: y 28–63.
- The choice after A: TBS's hand stays on the Djinni, so the option columns
  count from x 8, y 28–119, in both games (four members shown at most).

## 4. Test party

The savestates hold one or two Djinn. For the tests, `GSR_RAM_POKE`
(research; `<frame>@<addr>=<byte>`, menu_lists.h) adds some before the menu
opens. These are the owned bits (+0xF8) and owned counts (+0x118) of the
character records (`2026-12-08-djinn-standby.md`).
- TLA, tla.state1: Felix 3 Venus, Jenna 3 Mars, Sheba 2 Jupiter.
- TBS, tbs.state3: Isaac 3 Venus, Garet 2 Mars.

`GSR_PANEL_PAD_AT` also takes `l` and `r` (shoulders) now, so L/R taps can
be replayed.

## 5. Verification (desktop, launcher env, scratch saves)

Each case runs twice from the same state: once with taps, once with the
presses the touch code made, replayed. Then memory is compared, timers
excluded. The result is bytes differing.

| case | TLA | TBS |
|---|---|---|
| Djinni in column 0 (row 1 / row 2) | 0 | 0 |
| Djinni in another column (TLA Corona, Gust; TBS Garet row 1) | 0, 0 | 0 |
| head → column, no A | 0 | 0 |
| L line → L; R line → R | 0, 0 | 0, 0 |
| A, then a Djinni in another column (TLA) | 0 | — |
| choice: Set; Trade (TLA); Give | 0; 0; 0 | 0; —; 0 |
| member with no Djinn (TLA, party Felix + Jenna only) | dropped | — |
| A, then R line | 0 | 0 (dropped in the choice) |
| empty column 2 (party of 2); help box | dropped | dropped |

## 6. Regression

`menu-regress.sh`, against the 4376ce2 outputs: 485/485 panel outputs
identical (no taps; the Djinn hook only notes).

## 7. Open

- Thor (b063d8b9): TLA, owner's file. A tap on Jenna's head (no Djinn) was
  dropped. Echo → A, then Set → A reached "Is this OK?"; B cancelled it, and
  the menus were closed by buttons. Nothing saved, Djinn unchanged.
- More than four party members (TLA late game): columns count from the
  hand, so a scrolled screen should work, but this is not tested. No such
  savestate.
- TBS Give with three or more members may ask for the receiver. That is
  untested; with two it gives straight away.
- USA addresses only; other revisions abort (checklist, Romhack parity).
