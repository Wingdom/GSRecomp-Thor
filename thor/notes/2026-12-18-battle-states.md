# Battle checks from the Battle Mode states — 2026-12-18

The "Needs savestates from play" battle items, on `*.threeenemy`, `*.boss`,
`*.party4-battle` (`2026-12-17-savestates.md`). Launcher env, card path
(`HIDE=""`) for the top; TLA by window shot (frame = state frame + present),
TBS by framedump. Per case: panel up (pointer trace, mirror dump), game's
own (`HIDE=off`), BG0 + priority 0 hidden; taps = tap vs the same presses
by `GSR_PANEL_PAD_AT` vs none, memory diff, timers excluded. Scripts were
session scratch. Panel px = TLA 32 + 4·x, 116 + 4·y; TBS 24 + 4.8·x, 136 + 4.8·y.

## 1. Pointer, 3 enemies — fixed
TLA Fight A 9810, Attack A 9850, L/R 9900, frame 9970; TBS A 13410, L/R
13460, frame 13530. Top = game 100 % in the pointer's box (82–105 px), 0 px
elsewhere. Below, the copy went over the game's single label, under the
targeted battler, while the panel draws every name in equal slots there:
Ant 3 picked, copy over "PUNCH ANT2". The name row is now built before the
copy, which goes over the picked slot: centres 45 / 119 / 193 = slots
(TLA before 56 / 88 / 124). One enemy keeps the old placement.

## 2. Range pointers, 3 enemies and TBS — verified
Quake (TLA Fight A 9810, R 9850, A 9870, A 9910; TBS R 13410, A 13430,
A 13470), centre on each enemy, 10-frame sweep: centre (mode 0) and side
pointers (mode 1, affine) all kept, each = game 100 %, 0 px else; one copy
below over the centre's slot. Range of 5 needs 5 enemies.

## 3. Pointer on a boss — verified
Ruffian (A 8890) at 92,34; Mystery Man (A 12410) at 92,53: centred, below
the HP/PP box (rows 0–25). Top = game 100 %; copy at y 88 over the name,
0 px in the box (`pointer_place` skips boxes touching row 0). A pointer
over the box (tall enemy at the side) does not occur here.

## 4. Pointer, 4-member party — verified
Item > Herb, Right ×0–3 (TLA pads 9800 A, 9840–9870 R×4, 9890 A, 9930 A;
TBS 13410–13440 R×4, 13460 A, 13500 A). Pointers x 79 / 119 / 161 / 203,
top = game 100 % (TBS Garet's overlaps the game's HP box: top = game with
BG0 hidden, 100 %). Copy centred 16 px above the "HP x/x" box, y 48.

## 5. Touch, 4-member party — verified
A tap on each HP column (x 72, 120, 167, 214, y 12; x0 = 240 − 48·4):
entry 0–3, presses A / RA / RRA / RRRA, tap vs pad 0 B in both games (vs
none TLA 5913–8193, TBS 3520–3714). Entry i is column i: cursor i is
battler i left to right, as the HP box names them. Party poked; nothing odd.

## 6. Name taps: range Psynergy, Djinn, summons — fixed
Djinn poked at the state's first frame: owned +0xF8 = 0xFF / 0x7F (TLA
Felix 0x02000B48, TBS Isaac 0x020005F8), set +0x108 = 0xFE / 0x7E (Flint
on standby, for a Venus summon), count +0x118 = 8 / 7. Range = stack word
sp+0x54 at the target pick (both games): Attack, Flint, Ground 1; Quake 2;
summon 6; Vine, Granite 0xFF (whole side). In a 0xFF pick the game ignores
Left/Right, so a tap on another name walked three times and gave up, no A.
The note now carries the range (`TargetSite::range`); there any name, or
any ally column, is A.

| case (tap vs pad, vs none) | TLA | TBS |
|---|---|---|
| Quake name 1 / 2 (picked) / 3 | 0 (7308) / 0 (6715) / 0 (7330) | 0 (3711) / 0 (3509) / 0 (3721) |
| Vine name 1 / 3 (A) | 0 (10382) / 0 | 0 (7246) / 0 |
| Venus summon name 1 / 3 | 0 (6584) / 0 (6606) | 0 (3484) / 0 (3494) |
| Granite, ally column 2 (A) | 0 (9150) | 0 (8268) |

## 7. Battle entry, boss and random — fixed
Boss: lobby + `recipes/tbs.boss.trace` (battle 10286) / `recipes/tla/boss.trace`
(7325); random: `tbs.battleentry` (3290), `tla.battleentry` (18045).
Interface leak 0 px: the game draws none until ~22 frames in, then top =
game minus BG0 + p0, 0 px, with up to 4.7k px of interface below. Two
card-path bugs (12-10 ran `HIDE=off`):
- **Field flash, every entry.** The masks go up at a present; the next
  frame is the first the card yields, and the console, off until the VBlank
  hook, never drew it: the field before the battle was shown (TBS present
  32 mean 140 vs game 1; TLA 18047–18049 ~100 vs 2–4). `at_capture` now
  keeps the card's previous capture for that frame (`card_first`, as the
  field menu): TBS 1 2 3 4, TLA 2 3 4.
- **Boss wipe moved below.** Battle Mode boss entries open with letterbox
  bars on BG1 at priority 0 (0x0C04, every row; 12-08 note §5), which the
  battle rule hid on top. Priority-0 rows are now hidden only from row 136,
  the icon band (`kPanelHideBgPrio0FirstRow`): TBS 10289–10399 0 px (was
  27–31k px a frame to 10349).
Left: 100–720 px on 2–4 near-black first frames (card vs console rounding).

## Thor (b063d8b9, APK from c14e44e, engines re-linked)
States pushed as slot 9, loaded with F10. `tbs.threeenemy`: Attack, Right
×2: pointer on Vermin 1 on top, copy over gold "VERMIN1"; tap VERMIN3 →
entry 2, 2 moves, A. Ivan's Ray: centre + both sides on top, one copy over
"VERMIN2"; tap VERMIN1 → entry 0, 1 move, A. `tbs.battleentry` recorded
(screenrecord, top): fade, black, ramp 1 2 3 4…, no bright frame.
`tla.boss`: pointer over Ruffian, copy over "Ruffian" clear of the HP box;
name tap = A (Jenna's commands next). Saves and settings md5 as before,
slot files deleted, app stopped.

## Regression and open
`menu-regress.sh` vs HEAD (ae73873): §1 and §6 485/485; §7 484/485, the one
`tbs.state5` loaded mid-battle, frame 8642: both show the interface (masks
a frame late after a load), now from the card's previous frame.
Open: story event battles (need play); 5+ enemies; a tall enemy at the side.
