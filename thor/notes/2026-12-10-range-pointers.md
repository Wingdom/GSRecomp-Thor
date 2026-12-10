# Range targets: side pointers kept on top — 2026-12-10

Fixes "Range target: the side pointer is missing on top" (Thor, TLA
Earthquake on two enemies). Follows `2026-12-10-battle-pointer.md`.

## 1. A two-enemy state

The desktop states only ever drew one enemy (16 tries). The Thor's TLA
battery save (`Saves/The Lost Age.sav` and `.sav4-9`, pulled read-only
into a scratch ROM dir; it differs from `ROMs/`) gives two from a cold
boot:

| step | frame |
|---|---|
| START (skip intro) | 500 |
| START on the title | 760 |
| A Continue, A "Felix World Map" | 1000, 1100 |
| world map | ~1250 |
| walk Up / Down from 1320 (8 variants) | battle at 3166–3211, all 2 enemies |
| variant 0: three intro texts (A 3314, 3374, 3434) | Fight row 3442 |

`work/states/tla.twoenemy` is saved at 3450 on the Fight row (gitignored).
Reload vs direct run, memory at 3560: 0 bytes differ. Path to the range
target: pads 3460 A, 3500 R, 3520 A (Psynergy), 3560 D, 3580 A (Earthquake).

## 2. Cause

OAM at the Earthquake target pick (frame 3630), priority 0 above row 136:

| # | at | tile | mode | affine | what |
|---|---|---|---|---|---|
| 4 | 73,74 | 504 | 0 | no | centre pointer |
| 3 | 106,78 | 504 | 1 (blended) | yes (drawn smaller) | side pointer |

The keep rule read sprites through `obj_at`, which skips affine ones, and
took mode 0 only, so the side pointer was hidden on top and left in the
bottom picture, where it floated with no label (only the centre enemy is
named below). Both the 12-08 and the 12-10 rules did this.

## 3. Fix (`pregame_panel.h` battle_pointers, `gba_ppu.h`)

- In the target pick, keep priority-0 sprites of mode 0 or 1, affine or
  not, wholly above row 136 (box doubled for double-size affine).
- Below, only mode-0 plain sprites are redrawn over a label. A kept side
  pointer leaves the bottom picture (the mirror drops kept sprites) and is
  not drawn there: the bottom shows the centre target only.
- `kPanelKeepObjMax` 4 → 8 (engine), for range targets of 5.

The tile is not a usable key: this battle's pointer is tile 504, the 12-10
states' 472 (TLA) and 440 (TBS).

## 4. Measured

Window shots, presents 176–190 after `tla.twoenemy` (pointer region, game
vs game with BG0 + prio 0 hidden, against the top):

| | game pointer px | top pointer px | top = game |
|---|---|---|---|
| centre | 77–96 | same | all |
| side | 38–43 | same | all (blend included) |

Bottom mirror at 3630: one pointer, over "Giant Bat 1"; no side copy.
Census of kept sprites (5 runs: TLA / TBS Attack, Psynergy, Item, ally;
`tla.twoenemy` Attack): only the pointer, mode 0, in single-target picks;
plus the mode-1 side pointer in the range pick. Regression
(`menu-regress.sh` vs `work/tmp/merge/post2`): 485/485 identical.

## 5. Thor

TLA, two Punch Ants, Earthquake: both pointers on top (centre and smaller
side), one below over "Punch Ant 1"; Right: centre to Ant 2, "Punch Ant2"
below, side pointer on Ant 1 on top in three captures. No crash.

## 6. Open

- TBS range targets: not run (no multi-enemy TBS state); same code path.
- 3+ targets in one range: untested (needs 3+ enemies).
