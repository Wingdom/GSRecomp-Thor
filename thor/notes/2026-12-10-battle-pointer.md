# Battle pointer: kept by the target pick, not by BG0 coverage — 2026-12-10

Fixes the checklist bug "TLA battle pointer blinks off for 2 frames as it
slides in", and the hand / icon showing on top for a frame as a list opens.
Background: `2026-12-08-battle-bottom.md` §6 (the keep mechanism).

## 1. Cause (TLA state5, Fight > Attack, `GSR_PREGAME_TRACE`)

| frame | pointer (tile 472) | old rule | top showed |
|---|---|---|---|
| 26567 | 79,112, half over the command box (128/256 on BG0) | hide | hidden |
| 26568 | not in OAM | — | — |
| 26569 | 79,112, 128/256 | hide | hidden |
| 26570 | 86,85, 0/256 | keep (applies 26571) | hidden |
| 26571 on | sliding up to 92,65 | keep | shown |

The old rule kept a priority-0, mode-0 sprite above row 136 only with under
half its area on opaque BG0 cells. At exactly half it was hidden, and a
decision lands a frame late. The same rule kept tiles 4 / 476 / 480 (hand and
icons) for one frame as a list opened, before its box drew (census: one
"keep" each in TLA and TBS pickers).

## 2. New rule (`pregame_panel.h` battle_pointers)

- Keep only while the menu_lists note is `Kind::Target` (frame-call sites
  `0x0804B646` / `0x08026E1C`, §2 of `2026-12-09-battle-touch.md`). In TLA,
  tile 472 is also an icon inside the Psynergy picker, so a tile test alone
  would not do.
- During the target pick, every priority-0, mode-0 sprite above row 136 is
  kept, with no coverage test.
- A frame with none in the pick keeps the previous frame's keys (the pointer
  skips 26568), else the next frame would hide it.

The target note is made at the frame call before the pointer's first frame
is published, so the first decision lands on 26568.

## 3. Measured

Census of kept sprites (4 runs: TLA Attack / Psynergy / Item / ally, TBS
Attack / Psynergy / ally, 400 frames each):
- before: tiles 472, 476, 480 and 4 (TLA); 440, 4, 472, 476, 480 (TBS).
- after: 472 only (TLA), 440 only (TBS), all inside target picks.

TLA window shots, presents 140–160 after state5 (`tla-shot.sh`). In the
pointer's box, game vs game with BG0 + prio 0 hidden (= pointer) against the
top with the panel:

| present | game shows pointer | top shows it |
|---|---|---|
| 147 (26567) | yes | no (first frame: masks a frame late) |
| 148 (26568) | no | no |
| 149 on | yes | yes, 101–119 px equal to the game's |

Before: 149 and 150 were hidden as well. The first frame stays hidden, as for
every mask (§5 of the battle-bottom note): the pointer arrives a frame late,
with no gap after it appears.

Regression (`menu-regress.sh` vs `work/tmp/merge/post2`, battle states
included): 485/485 identical.

## 4. Thor

TLA encounter (Punch Ant): Attack target, crystal over the ant on top, copy
over "Punch Ant" below; Item list open, no hand or icons on top; Herb, ally
pointer over Felix on top, copy above his HP box. No crash.
Bottom screen, both games (new APK): TBS Vermin, Attack: copy over
"Vermin"; Psynergy list hand and icons below only; Cure on Isaac / Garet:
copy above "HP 41/41" / "HP 45/45", pointer on top for both (Garet's sits
next to his HP box). TLA Psynergy list (Quake, Earthquake, Cure): icons
below only. TLA Earthquake on Punch Ant + a bird: the main pointer is right
(top over the ant, copy over "Punch Ant"), but the bird's smaller pointer is
missing on top and floats unlabelled below. Both rules ignore it, so it is
another sprite type (affine or blended), not this change: checklist,
Known bugs.

## 5. Open

- Range targets with more than 4 pointers: kPanelKeepObjMax is still 4
  (checklist, needs savestates).
- The pointer's first frame is hidden (one frame, see §3).
