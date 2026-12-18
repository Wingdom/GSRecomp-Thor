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

## 2. Range pointers on 3 enemies, TBS ranges

Quake (range 3): TLA Fight A 9810, R 9850, A 9870, A 9910; TBS R 13410,
A 13430, A 13470; centre moved L / R 50 frames later.

| case | kept on top (mode) | top = game | copy below |
|---|---|---|---|
| centre on 2 (TLA 9945–9990 ×5, TBS 13495–13540 ×5) | centre (0) + two sides (1, affine) | 100 % each, 0 px else | one, slot 2 (111–126) |
| centre on 1 (L) | centre + side on 2 | 100 % | one, slot 1 (37–52) |
| centre on 3 (R) | centre + side on 2 | 100 % | one, slot 3 (185–200) |

Side pointers 40–51 px, centre 81–108 px. No change; range of 5 needs 5
enemies (no state).

## 3. Pointer on a boss

Attack on TLA Ruffian (`tla.boss`, A 8890; frames 8960, 8990) and TBS
Mystery Man (`tbs.boss`, A 12410; 12480, 12510). Pointer tile 568, mode 0.

| boss | pointer on top | top = game | copy below | label |
|---|---|---|---|---|
| Ruffian | 92,34–35 (95–101 px) | 100 % | 88,88 | 76–119, y 108 |
| Mystery Man | 92,53 (95–96 px) | 100 % | 84,88 | 58–130, y 108 |

Both pointers sit higher than a Punch Ant's (y 65) but centred, below the
HP/PP box (rows 0–25); the copy is 0 px inside the box. By construction it
cannot land there while a label is drawn: `pointer_place` skips BG0 boxes
touching row 0. A pointer high on the right over the box (a tall enemy at
the side) does not occur in these states. No change.

## 4. Pointer with a 4-member party

`*.party4-battle` (poked party), Item > Herb (row 0), then Right ×1–3:
TLA Fight A 9800, R ×4 9840–9870, A 9890, A 9930, R from 9965, frame
10000 / 10060; TBS R ×4 13410–13440, A 13460, A 13500, R from 13535,
frame 13570 / 13630.

| ally | pointer on top (TLA / TBS) | copy below | "HP x/x" box |
|---|---|---|---|
| Felix / Isaac | 79,92 / 79,91 | x 72–79, y 48–63 | x 25–126, y 64 |
| Jenna / Garet | 119,93 / 119,84 | 120–127 | 73–174 |
| Sheba / Ivan | 161,96 / 161,90 | 160–167 | 113–214 |
| Piers / Mia | 203,89 / 203,90 | 184–191 | 137–238 |

Top = game in the pointer's box, 100 %, 0 px of interface elsewhere. TBS
Garet's pointer (y 84) overlaps the game's HP box: there top = game with
BG0 hidden, 100 % (the box goes below, the pointer stays). Copy centred on
the box every time, 16 px above it; the party HP box (rows 0–26) is
untouched. No change.

## 5. Touch with a 4-member party

Same Herb pick (§4), a tap on each HP box column at console y 12 (TLA tap
9990, TBS 13560; panel = TLA 32 + 4·x, 116 + 4·y; TBS 24 + 4.8·x,
136 + 4.8·y). Columns x0 = 240 − 48·4 = 48. Memory at TLA 10100 / TBS
13680, tap vs the same presses by pad vs no tap:

| column (x) | entry | presses | TLA tap vs pad (vs none) | TBS |
|---|---|---|---|---|
| 0 (72) | 0 | A | 0 (5913) | 0 (3520) |
| 1 (120) | 1 | R A | 0 (7530) | 0 (3604) |
| 2 (167) | 2 | R R A | 0 (8193) | 0 (3663) |
| 3 (214) | 3 | R R R A | 0 (7999) | 0 (3714) |

Entry i is column i: cursor i puts the pointer over battler i (§4, x 79 →
203, left to right), and the HP box names the members in the same order
(Felix Jenna Sheba Piers / Isaac Garet Ivan Mia). The party is poked
(`2026-12-17-savestates.md`); nothing odd seen. No change.

## 6. Name taps on range Psynergy, Djinn and summons (3 enemies)

Djinn and summons need the record poked (`GSR_RAM_POKE` at the state's
first frame): owned +0xF8 = 0xFF (TLA Felix 0x02000B48) / 0x7F (TBS Isaac
0x020005F8), set +0x108 = 0xFE / 0x7E (Flint left on standby for a Venus
summon), count +0x118 = 8 / 7. The game draws the poked lists as from play.
Range per ability is stack word sp+0x54 at the target pick's frame call
(both games): Attack / Flint / Ground 1, Quake 2, summon 6, **Vine and
Granite 0xFF** (whole side).

**Bug found and fixed**: in a whole-side pick the game ignores Left/Right
(Vine: L by pad leaves the centre on Ant 2), so a tap on another name
walked three times, gave up ("too many moves") and confirmed nothing;
Granite's ally columns likewise. Now the target note carries the range
(`TargetSite::range`, `whole_side`) and in such a pick every name, or
every HP column for allies, is A.

Tap vs the same presses by pad (memory at tap + 110), vs no tap:

| case | slot | presses | TLA | TBS |
|---|---|---|---|---|
| Quake | 1 / 2 (picked) / 3 | L A / A / R A | 0 (7308) / 0 (6715) / 0 (7330) | 0 (3711) / 0 (3509) / 0 (3721) |
| Vine (before fix) | 1 | L L L, abandoned | 0 (1) | — |
| Vine | 1 / 3 | A / A | 0 (10382) / 0 | 0 (7246) / 0 |
| Venus summon | 1 / 3 | L A / R A | 0 (6584) / 0 (6606) | 0 (3484) / 0 (3494) |
| Granite, ally column 2 | | A | 0 (9150) | 0 (8268) |

Single-target Djinn (Flint, Ground) are single enemy picks, as §1.
Regression 485/485 identical. The parties' Djinn are poked; nothing odd seen.

## 7. Battle entry: boss and random, card path

From the lobby with the boss recipes' traces (TBS `tbs.battlelobby` +
`recipes/tbs.boss.trace`, battle 10286; TLA `tla.battlelobby` +
`recipes/tla/boss.trace`, battle 7325, shots from a scratch state at
7300) and the random encounters (`tbs.battleentry` 3290, `tla.battleentry`
18045). Top = panel up, `HIDE=""`; TBS framedump, TLA window shots.

Interface leak: 0 px. The game draws no interface until ~22 frames in
(TBS 10309, TLA ~7349); from then the top equals the game with BG0 and
priority-0 sprites hidden, 0 px, up to 4.7k px of interface below.

**Two bugs found and fixed**, both top-screen, card path only (the 12-10
measurement used `HIDE=off`, which keeps the card down):

1. *Field flash at every entry.* The masks go up at a present; the next
   frame is the first the card yields, and the console, off until the
   VBlank hook turns it on, never drew it, so a stale console picture was
   shown: the field before the battle (TBS window shot present 32 mean 140
   vs game 1; TLA 18047–18049 mean 98–111 vs 2–4). Now `at_capture` keeps
   the card's previous capture for that frame, as for the field menu
   (`card_first`): TBS 1 / 2 / 3 / 4, TLA 2 / 3 / 4.
2. *Boss wipe moved below.* Battle Mode's boss entry opens with black
   letterbox bars on BG1 at priority 0 (0x0C04, every row; the 12-08 note's
   open item), which the battle rule hid on top and drew below: the arena
   showed whole from the first frame. The engine now hides priority-0 rows
   only from row 136 (`kPanelHideBgPrio0FirstRow`, the icon band): TBS
   10289–10399 top = game minus BG0 + p0, 0 px (was 27–31k px a frame
   until 10349).

Left: 100–720 px on 2–4 near-black frames at the start (card vs console
rounding, game mean 1–5). Random entries the same, 0 px after them.

Regression: 484/485; the one is `tbs.state5` (loaded mid-battle) at 8642,
where both binaries show the interface (masks a frame late after a load):
before a console frame, now the card's previous one.

Story event battles: not reachable from the states (need play).
