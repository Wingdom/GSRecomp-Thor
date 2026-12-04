# New Game's typing screens on the bottom screen, by touch — 2026-12-04

Both typing screens of New Game now sit on the bottom screen and take taps,
in both games: the game's own name keyboard, and the recomp's letter grid
("Type a seed", CodeEntry). The questions stay on the bottom throughout.
Code: `shared_game/name_entry.h` (the cursor), `pregame_panel.h` (screen,
hit-tests, walk), `run_code.h` (`Entry::cell_at`, `put`), `new_game_flow.h`
(`Flow::kTapBack`), the two painters, and one hook line per game.

## 1. The name keyboard, measured

Both games run the same naming routine: TBS `0x08020BD8`, TLA `0x08044558`
(behind the veneer at `0x080382F8`). Read from the disassembly, confirmed by
dumps with the cursor moved:

| | value |
|---|---|
| construction | DISPCNT `0x1540`, BG0CNT `0x0400`, BG2CNT `0x0681`, map 0; keyboard, name box, portrait = BG0 + priority-0 sprites (the menu's own construction); BG2 = TLA's copyright |
| cursor | **registers, not memory**: column r7 / row r8 (TLA), r6 / r7 (TBS); window r10 / r8, tile position at +0xC / +0xE = (3, 6) in both |
| per-frame call | frame routine from `0x08044766` (TLA, returns `0x0804476A`), `0x08020DC6` (TBS, returns `0x08020DCA`) |
| grid | rows 0–5; columns 0–16 with 5, 11 skipped (three groups of five); column 18 = DEL (row 4), END (row 5) |
| moves | Up/Down wrap over 6 rows, swap DEL/END on column 18; Left/Right step over the row's valid columns and wrap; START → END |
| hand sprite | 16×16 at ((3+col)·8−7, (6+row)·8+15), one frame after the cursor moves |
| name | 5 letters; the 5th moves the cursor to END; a letter into a full name is ignored |

Each game notes (col, row, window) on that frame call (`name_entry::note`).
A scratch-stack copy exists too (TLA IWRAM `0x7DC8`/`0x7E04`), but it is a
callee's spill and was not used.

## 2. The design

- **Name entry** is a pre-game screen: map 0, the menu's construction with
  BG0 on, and a cursor note ≤ 3 frames old, or the routine started (each
  game's hook, only where it runs, not held or skipped) and not yet noted.
  Mirrored like the menu (BG0 + priority 0 below, hidden above). The start
  sets the masks at once, mid-frame: TLA draws the keyboard on the frame of
  its first note, so the end-of-present masks let it reach the top for 1
  frame (2723, 12 284 px). Now 0 frames in both games.
- **Fitted** (`PreGameView::fit`): cropped to what it draws plus the hand's
  reach, x 17..216, y 8..119, at the largest whole scale inside the frame's
  inner rule: ×5 on both panels (×4 before), no box, ground transparent so
  the frame's ornaments show. Shown once the box has held 1 frame (the
  portrait comes a frame after the keyboard), so it never shifts.
- **Hit-test** against the live grid from the noted window: each key is its
  glyph's 8×8 cell; a tap in a group gap goes to the nearer key; DEL/END
  reach across their three letters. Anything else, or any tap before the
  top hides the keyboard, is dropped and **presses nothing**.
- **Walk**, closed loop like the menu's: each press only once the cursor
  note and the hand sprite agree; off column 18 sideways first, then the
  row, then along it, the shorter way. Held 3 frames, released 2. Then A.
  Taps during a walk queue (16). Abandoned without A after 24 moves, 240
  frames, or if the keyboard goes away. END by tap = walk to END + A.
- **Letter grid**: the questions' own path. `want_flow` no longer excludes
  it; a tap on a symbol or action is A with the cursor put there
  (`Entry::cell_at`, the painters' geometry); the drawn Back is B with
  `kTapBack`, which leaves the grid even with symbols typed (B alone still
  erases one). Back and the three actions are drawn in both painters.

## 3. Verification (desktop, launcher env, panel up)

TLA from a state at 2840 (replay START 2400, Left 2560, A 2580); TBS from
`tbs.nameentry`. Buttons by `GSR_PANEL_PAD_AT`, same keys. Scripts in the
session scratch (`gen.py`, `tn.sh`), not kept.

| run | touch | buttons |
|---|---|---|
| TLA name: DEL×3, a, 9, DEL, ?, z, END | `Fea?z` (EWRAM `0x02000A50`), minimal moves each | `Fea?z` |
| TLA burst, taps 6 frames apart: DEL×5, F m l d, END | `Fmld` (queue) | `Fmld` |
| TBS name: DEL×2, G o 9(full, ignored) DEL ( END | `IsaG(` (`0x02000500`) | `IsaG(` |
| TLA seed: Back out of grid, 5 E 7 X Erase 5 U V A R 5, OK | `choices=0x0012 seed=0x0ABCDEF` | same line |
| TBS seed: the same | `choices=0x0012 seed=0x0ABCDEF` | same line |

- Misses (portrait, name box, right of row 1, below the keys, the window's
  border): 7 taps dropped; KEYINPUT 0x3FF on all 220 frames around TLA's five.
- Questions on the bottom from Difficulty to Autosave with the grid open in
  between: no "off the bottom" line (both games).
- Window colour on top during name entry, panel down → up: TLA `006B8C`
  60 093 → 0 px (106 976 on the bottom); TBS `006384` 60 057 → 0 (106 480).
  Grid: 0 on top, 407 312 below, both games.
- `[new-game] result:` now ends with `seed=`, so typed seeds compare.

## 4. On the Thor (b063d8b9)

APK from this commit, engines re-linked, launcher rebuilt both (~45 s).
TLA: title and New Game by tap; DEL, DEL, a, 7 → `Fela7` (seen), a tap on
the portrait dropped, END → Names on the bottom; then the questions by tap
to Seed, Type a seed, `5E` (seen), Erase, Back. TBS: DEL, o, DEL, ! →
`Isaa!` (seen), a miss dropped, END → Names; grid `5`, Back. Every tap's
`key=`/`hit=` the intended one; walks as on the desktop. Flows not finished,
so no setting was written. Left on the home shell.

- `keyevent --longpress 21` (Left) auto-repeats on the menu: use taps there.

Fitted build: the same taps in both games, each on its key; ×5 seen.

## 5. Open

- Keys are 40 panel px: 48 physical on TLA's panel, 41 on TBS's (×1.21 and
  ×1.03 to the 1240×1080 screen). ×6 needs ≤ 166 px across; the keyboard is
  199.
- There is no open/close animation: BG0 fills in one frame and clears on
  END's frame (measured, both games).
