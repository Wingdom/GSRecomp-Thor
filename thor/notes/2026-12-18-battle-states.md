# Battle checks from the Battle Mode states — 2026-12-18

The "Needs savestates from play" battle items, run on the states in
`2026-12-17-savestates.md` (`*.threeenemy`, `*.boss`, `*.party4-battle`).
Launcher env, card path (`HIDE=""`) for the top. Script (session scratch,
not kept): three runs per case from the state with `GSR_PANEL_PAD_AT` —
panel up (pointer trace, mirror dump), game's own (`HIDE=off`), BG0 +
priority 0 hidden — then per kept pointer box: game's pointer px vs top's.
TLA by window shot (frame = state frame + present), TBS by framedump.

## 1. Pointer with 3 enemies

TLA 3 Punch Ants (Fight A 9810, Attack A 9850, L/R 9900, frame 9970);
TBS 3 Vermin (Attack A 13410, L/R 13460, frame 13530).

Top: the pointer (tile 536, mode 0) kept on all six, top = game 100 % in
its box (TLA 82–105 px, TBS 90–99 px), 0 px of interface elsewhere.

Below, **bug found and fixed**: the copy went over the game's own label
(the targeted enemy's name under its battler), but with 2+ enemies the
panel draws every name in equal slots over that window (12-17 trip fix),
so the copy sat over the wrong name — Ant 3 picked, copy over
"PUNCH ANT2". Now the name row is built before the copy is drawn and the
copy goes centred over the picked slot, 16 px above row 104
(`pregame_panel.h`).

| target | TLA copy x (before) | TLA after | TBS after | slot centre |
|---|---|---|---|---|
| 1 | 49–62 | 38–51 | 37–52 | 45 |
| 2 | 80–95 | 112–125 | 111–126 | 119 |
| 3 | 117–130 | 186–199 | 185–200 | 193 |

One enemy (no name row) keeps the old placement. Regression
(`menu-regress.sh`, HEAD binaries vs new): every frame identical in at
least one of two runs; each run had one TLA window scene differ by pacing
(title menu, then Daila shop), unrelated to battle.
