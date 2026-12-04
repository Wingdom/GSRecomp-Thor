# Pre-game screens fitted to the frame, no inner box — 2026-12-04

At the owner's request every pre-game screen on the bottom screen except
PRESS START loses the inner gold box and is scaled to fill the frame: the
title menu strip, the save lists (Continue, Copy, Erase, Battle, Update),
New Game's questions and letter grid, and name entry. Code:
`map_panel.h` (`PreGameView::fit`, `MirrorGeometry::edge`, `compose_pregame`),
`pregame_panel.h` (which views fit).

## 1. The rule

- Fitted: the largest scale at which the crop fits inside the frame's inner
  rule (3 units + its width = 14 px on both panels), **whole or not**. Console
  pixel i of the crop starts at `floor(i × scale)` panel px; touches map back
  through the same edges (`panel_to_console`).
- Why fractional: TLA's menu is 232 px wide (icons plus the label box span
  216 of 240), so a whole scale stays 4. The Thor already shows the panel at
  ×1.21 (TLA) / ×1.03 (TBS) with filtering off (`ThorPanel.java`
  `setFilterBitmap(false)`), so whole panel scales were never whole on screen.
- The console's ground is not drawn, so the frame's ornaments show through.
- PRESS START keeps its whole ×4 and no box.
- The menu strip shows the empty frame while its box settles (8 frames, as
  before), so a fitted menu never zooms while it draws in.

## 2. Scales (panel 1024×768 TLA, 1200×800 TBS)

| screen | crop | TLA | TBS |
|---|---|---|---|
| title menu strip | TLA 232×37, TBS 208×38 | 4 → 4.29 | 4 → 5.63 |
| save lists, questions, seed grid | 240×160 | 4 → 4.15 | 4 → 4.83 |
| name entry | 199×111 | 5 → 5.0 | 5 → 5.89 |

## 3. Verification

Desktop, launcher env, panel up:
- Menu tap on option 2 (Copy): TLA panel 323,403 → console 88,150; TBS
  419,428 → 104,150, both exactly as predicted from the edges. One move, A.
- Names and the typed seed, touch = buttons, both games: `Fea?z`, `Gold`,
  `IsaG(`, `choices=0x0012 seed=0x0ABCDEF`; misses still press nothing
  (KEYINPUT 0x3FF for all 220 frames around TLA's five).

Thor: TLA menu seen spanning the frame, tap → New Game, a key tap in name
entry hit; TBS New Game by tap, DEL and `o` by tap, a miss dropped, keyboard
seen at ×5.89. Left on the home shell.

## 4. Open

- Fractional scales give 4- and 5-px (or 5/6) console pixels side by side;
  not seen as a problem on the device, which rescales anyway.
