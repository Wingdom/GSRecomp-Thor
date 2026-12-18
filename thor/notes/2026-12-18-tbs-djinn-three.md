# TBS Djinn screen with three members: Give, Trade, drag (2026-12-18)

State `tbs.djinn3` (9300): Isaac (Flint), Garet (Forge), Ivan (none).

## 1. What the game asks

A on Flint (9310) → one option per member, under the heads:
Standby (Isaac, its own), Trade (Garet, has a Djinni), Give (Ivan, has none).
Right moves along them; A → "Trade / Give, Is this OK?" → A does it. No
receiver screen: the column is the receiver, as with two members. Checked
on the mirror at 9305 / 9360 / 9420 / 9500 / 9580 (after the trade, Garet
holds Flint and Isaac Forge).

Frame call `GS_ROM(0x080ABCD2)` throughout; the question is 0x080AE214.

| slot | screen | Standby | Trade | Give |
|---|---|---|---|---|
| sp+0x38 (option) | – | 0 | 1 | 2 |
| sp+0x34 | 0 | 2 | 2 | 2 |
| sp+0x3C | | 0 | 0 | 0xFFFFFFFF |
| sp+0x44 | 3 | 3 | 3 | 3 |

sp+0x34 was taken for the option count (2 with two members, 12-10). With
three it is still 2, so the panel saw two options and a tap on Give was
dropped ("no entry", cursor 15 of 32). It only says the choice is up.

## 2. Fix

- `menu_lists.h` (Djinn site, TBS choice): the options are the party's
  members (the count read from the party, as on the screen); sp+0x34 nonzero
  still marks the choice; the option must be below the member count.
- `pregame_panel.h`: the Djinn drag runs for TBS parties of two **or more**
  (`list_view.cols >= kTbsDjinnMembers`).

## 3. Tap / drag = buttons (RAM at 9560 / 9600)

| case | presses | vs pad | vs no input |
|---|---|---|---|
| tap Give (console 140,52) | R,R,A (+ A on the question) | 0 B | 11149 B |
| tap Trade (88,52) | R,A (+ A) | 0 | 11407 |
| drag Flint → Ivan's column | A,R,R,A,A | 0 | 10710 |
| drag Flint → Garet's Forge | A,R,A,A | 0 | 10673 |

Drags at 9320: panel 191,462 → 745,462 / 446,462 (console 35,67 → 150,67 /
88,67). Pad runs replay the drag's logged presses without the drag; the
no-input run has neither. (A first pass passed the drag to all three runs
and read 0 B everywhere: invalid, rerun.)

With two members the count reads the same as before (2), so the 12-10
results stand. `menu-regress.sh` vs main: 485/485 identical.

## 4. Open

- Trade with a member holding two or more Djinn may ask which one; no such
  state (`tbs.djinn3` has one each). The drag would then abandon at the
  question and back out with B, as with two members.
- Four members: same rule (one option per member), not run.
