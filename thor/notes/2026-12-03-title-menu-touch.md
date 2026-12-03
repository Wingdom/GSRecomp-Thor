# Tap an option on the title menu — 2026-12-03

On the title menu mirrored on the bottom screen, a tap on an option chooses
it: the game's cursor is walked there with Left/Right and A is pressed. Both
games. Built on `2026-12-02-panel-touch.md` (§4's recipe); code in
`shared_game/pregame_panel.h` (`read_menu`, `hit_option`, the walk) and
`panel_touch.h` (`idle()`).

## 1. What was measured

Desktop, cold boots, launcher env, each run with its own copy of the saves.
Memory dumps with the cursor moved 0..6 times (`GBARECOMP_MEM_DUMP`).

| | The Lost Age | The Broken Seal |
|---|---|---|
| menu context slot | IWRAM `0x030000E8` | `gs::ram(0x03001F38)` (German `0x03001F48`) |
| cursor / count | ctx +0x8C / +0x8E, u16 | the same |
| option ids at ctx +0x84 | `15 16 17 18 1D 1F` (6) | `15 16 17 18 1D` (5) |
| cursor on opening | 1 (Continue) | 1 |
| Right / Left | +1 / −1, wraps both ends | the same |
| icons | one 32×32 sprite each, x 24+24i, y 136 | x 40+24i |
| highlighted icon | affine double-size, y 119, bobs | the same |

- The title menu is the games' **generic menu**: the same context and +0x8C
  cursor `tla_custom_battle.cpp` and `custom_battle_tbs.cpp` already use for
  the arena's Yes/No. The Lost Age has no RAM mapping (`gs::ram` is The Broken
  Seal's); its slot is taken as the custom battle takes it.
- **Input opens before the icons are drawn.** TLA: context from ~2530, a Right
  at 2540 ignored, at 2550 taken; icons first in OAM at 2562. TBS: Right at
  5330 ignored, 5340 taken. Nothing in the context flips at that moment.
- **After A the icons leave OAM within 3 frames** (TLA A at 2700: gone at 2703,
  the save list's sprites at 2718).
- **No saves: there is no title menu.** Both games boot to a blank map-1
  screen (TLA 402–479, TBS 372–443: no context, no sprites) and on into name
  entry. Only one layout was seen with saves, the full one, with the current
  saves and with the 12-02 backup's main saves alone.

## 2. The design

- **Ready** = the menu latch, the strip (not the save lists' whole picture),
  its box settled and equal to the geometry the panel was last composed with,
  no press in flight, no A in the last 30 frames, and `read_menu()` true:
  context pointer in EWRAM, 1 ≤ count ≤ 8, cursor < count, **exactly count
  sprites on screen, exactly one of them affine, and its rank left to right is
  the RAM cursor.** RAM and screen must agree, so a stale pointer fails.
- **Hit-test** against those live icons: each option's column runs halfway to
  its neighbours (±12 px at 24 px spacing), ±20 rows about the icon's centre.
  The label box and the margins are misses. A miss, or any tap while not
  ready, is dropped.
- **The walk** is closed loop: before each press the cursor is re-read; on
  target → A, else Left/Right the shorter way (a tie goes Right). Each press
  is held 6 frames and released 2 (`idle()`). Abandoned without A if the main
  menu goes, after 120 frames, or after count moves. Taps during a walk are
  dropped.

## 3. Verification (desktop)

Tap the title at START's frame, then an option; `GBARECOMP_INPUT_RECORD`
counts the A edges the game saw. Scripts and outputs in the session scratch
(`tt.sh`, `matrix.sh`, `summ.py`), not kept.

| test | result |
|---|---|
| TLA options 0–5, tap at 2700 | 1, 0, 1, 2, 3, 2 moves (0 and 5 by Left, wrapping); **one A edge each**, on the tapped option. Option 0 → name entry (map 0); the others → the save list |
| TBS options 0–4, tap at 5500 | 1, 0, 1, 2, 2 moves (4 by Left from 0); one A edge each; option 0 → name entry |
| TLA taps at 2500 (blank menu) and 2563 (first icon frame) | dropped; a tap at 2566 walked correctly (2 moves, A at 2582) |
| TBS tap at 5300 (menu opening) | dropped; 5360 → A, 0 moves |
| TLA tap on the label box; above the icons | dropped; no A |
| TLA second tap during a walk; tap 6 frames after the walk's A | dropped; one A |
| TLA/TBS taps on the save list after Continue | dropped |
| back from the save list with B (state at 2860 / 5660) | menu returns, tap → option 3, one A |
| no saves, taps on the blank menu (TLA 410–470, TBS 380–440) | dropped, no A; name entry as without taps |

## 4. On the Thor (b063d8b9)

APK from this commit, engines re-linked; The Broken Seal asked for its ~20 s
rebuild. `input -d 1 tap`, B by `input keyboard keyevent --longpress 54`.
The panel-to-console mapping is the desktop's to the pixel.

| game | tap | log | result |
|---|---|---|---|
| TLA | label box | ready=1 option=-1 | dropped |
| TLA | option 3 | 2 moves, A 268 ms after the tap | the Erase save list (seen) |
| TLA | B, then option 5 | cursor back at 1; 2 moves (Left, wrapping) | A |
| TBS | option 4 | 2 moves (Left, wrapping), A 266 ms | A |
| TBS | B, then option 2 | 1 move, A 132 ms | A |

Left on the launcher afterwards, as it was found.

## 5. Open

- TLA on a non-English revision: the slot is unmeasured there (as for the
  custom battle).
- Next screen worth doing: the save list (Continue/Copy/Erase file choice).
