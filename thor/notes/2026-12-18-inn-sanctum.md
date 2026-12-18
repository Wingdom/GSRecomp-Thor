# Inn and Sanctum on the bottom screen (2026-12-18)

Both games: an inn or a Sanctum is a shop as far as the panel can tell, so its
windows were already on the bottom screen. What was missing was taps on the
portrait Yes/No (TBS Sanctum) and the Sanctum's party pick (both games).

## 1. Classification and leak (card path / HIDE off, panel up)

| state | workspace | menu bytes | screen | top vs BG0+prio0 hidden | interface mirrored equal |
|---|---|---|---|---|---|
| `tbs.inn` | `[0x03001F2C]` = 0x0300347C (as a shop) | 0 / 0 | shop | 0 px, 10 frames | all |
| `tbs.sanctum` | same | 0 / 0 | shop | 0 px, 12 frames | all |
| `tla.inn` | set | 0 / 0 | shop from the first A | 0 px at 8060/8150/8240/8330 | 4804 / 13194 / 5553 / 0 |
| `tla.sanctum` | set | 0 / 0 | shop | 0 px at the same frames | 18771 / 13588 / 11030 / 13961 |

Reproduce: `work/tmp/battle-verify.sh GAME STATE TRACE OUT F...` +
`battle-check.py`, traces = A every 90 frames from the state's start.

## 2. Yes/No questions ("stay?", "OK?")

Generic menu context (TBS `[0x03001F38]`, TLA `[0x030000E8]`), ids 05 06,
count 2. Two 32×32 priority-0 icons; the highlighted one is affine at double
size (attr0 0x300), the other plain. Inn: centres (72,55) / (96,56).
TBS Sanctum: (72,71) / (96,72).

The TBS Sanctum leaves its three service icons on screen below the question
(y 82–86), two of them affine at plain size (attr0 0x2156). `read_menu` took
every affine icon as a highlight and refused the frame ("two highlights").
Fix (`pregame_panel.h` read_menu): when exactly one icon is affine at double
size, it alone is the highlight; otherwise the old rule. The inn already read
correctly (the first probe tapped 24 px below the icons).

## 3. Sanctum party pick ("who?")

| game | frame-call lr | cursor | count |
|---|---|---|---|
| TBS | `GS_ROM(0x080B2D58)` | r6 | byte +0x3A7 of workspace r7 |
| TLA | `TLA_ROM(0x0810AE68)` (helper call 0x0810AE5C) | sp+0x0C | byte +0x504 of workspace r7 (IWRAM 0x03002780), 3 |

Layout `kShopHeads`, as the shop's own picks. The TLA pick opens with the
cursor on the downed member (1, Jenna). 0x0810AE5C is the Sanctum, not the
Artifacts/Repair pick the 12-09 note guessed.

## 4. Tap = buttons (RAM at the end, tap run vs its presses as pad presses)

| case | presses | tap vs pad | vs no input |
|---|---|---|---|
| tbs.inn Yes / No | A / R,A | 0 B / 0 B | 2437 / 2512 B |
| tbs.sanctum OK? Yes / No | A / R,A | 0 / 0 | 2598 / 3372 |
| tbs.sanctum services 2 / 3 | | 0 / 0 | |
| tbs.sanctum pick 0 / 1 / 2 | | 0 / 0 / 0 | |
| tla.inn Yes / No | A / R,A | 0 / 0 | 2167 / 2102 |
| tla.sanctum services 2 / 3 | R,R,A / L,A | 0 / 0 | 3022 / 3316 |
| tla.sanctum pick 0 / 1 / 2 | L,A / A / R,A | 0 / 0 / 0 | 2194 / 3860 / 2302 |

Sanctum picks need a downed member, poked (`GSR_RAM_POKE`): TBS Garet HP
0x02000684/85 = 0; TLA Jenna HP 0x02000BD4/D5 = 0 (records 0x02000520,
stride 0x14C, HP +0x38). Unpoked, the TLA Sanctum says nobody is down.
Scripted input is `GSR_PANEL_PAD_AT` only: `GBARECOMP_INPUT_REPLAY`
overrides KEYINPUT and swallows panel presses.

Panel → console in fit mode: TBS x = 22 + 4.82·cx, y = 139 + 4.82·cy;
TLA x ≈ 16 + 4.15·cx, y ≈ 114 + 4.15·cy.

## 5. Regression

`menu-regress.sh` vs main: 485/485 after rerunning tla.state1, tla.state6
and tla.titlemenu (a first pass differed there; rerun identical, run noise).

## 6. Open

- Inn stay itself (fade, night) not checked on the top screen past 8330.
- The two new pick sites are USA only (checklist line on non-USA sites).
