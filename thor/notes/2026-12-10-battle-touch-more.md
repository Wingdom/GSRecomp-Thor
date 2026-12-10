# Battle touch, the rest from current states — 2026-12-10

Follow-up to `2026-12-09-battle-touch.md`: the Status screen by touch, the
multi-page pickers, battle entry, and TBS's in-battle Status measured.

## 1. Status screen (Fight row, third icon)

Full screen, no cursor of its own: L / R switch the member, B closes it (the
hand only moves the help text). Same kind as Current Djinn (`Kind::Pages`),
flagged `members`:

| tap | press |
|---|---|
| help box ("Use the L & R Buttons...", y ≥ 118), left half (x < 120) | L |
| anything else | R (next member) |

B stays a button: the screen has no ground. Sites, frame-call lr:
TLA `0x080485FE`, TBS `0x08023DFC` (through `TLA_ROM` / `GS_ROM`).

## 2. Verification (tap vs replayed presses, memory diff, timers excluded)

| case | presses made | tap vs replay | tap vs none |
|---|---|---|---|
| TLA Status: R, L, R | r l r | 0 | 8087 |
| TBS Status: R, L | r l | 0 | 3470 |
| TLA Fight icon 2 (Status) | R R A | 0 | 13743 |
| TLA Djinn, 16 entries: page marker, row 3 of page 2 | R, D D D A | 0 | 15331 |
| TLA Summon, 8 entries (4 rows): marker, row 1 | R, D A | 0 | 8104 |
| TLA Psynergy, 8 entries: marker, row 2 | R, D D A | 0 | 7997 |
| TBS Djinn, 14 entries: marker, row 2 | R, D D A | 0 | 11918 |
| TBS Summon, 8 entries: marker, row 1 | R, D A | 0 | 7594 |
| TBS Psynergy, 8 entries: marker, row 2 | R, D D A | 0 | 7523 |

Long lists come from `GSR_RAM_POKE` at the state's first frame (state5):
- Djinn: owned bits record +0xF8 (Venus) / +0xFC (Mercury) = 0xFF and counts
  +0x118 / +0x119 = 8 (TLA Felix 0x02000A50; TBS Isaac 0x02000500, 0x7F / 7).
  That also makes summons affordable.
- Psynergy: record +0x58 words 5..9 (TLA) / 3..9 (TBS) = 0x80nn, ids 3..9.

The game draws each poked list as from play (page marker "1 2 3 4" etc.).
Regression (`menu-regress.sh` vs `work/tmp/merge/post2`): 485/485 identical.

## 3. Battle entry, measured

New states, gitignored, from a scripted walk (`GBARECOMP_INPUT_REPLAY`, Up /
Down alternating) on the world-map states:

| state | from | saved at | battle start | command row |
|---|---|---|---|---|
| `tla.battleentry` | tla.state6 | 18030 | 18045 | 18257 (A at 18191, 18251) |
| `tbs.battleentry` | tbs.state1 | 3260 | 3290 | 3501 (A at 3435, 3495) |

Both reload faithfully: memory at a later frame equals the direct run
(0 bytes). Pads alone (no walk trace) still reach the battle.

Top with the panel vs the game with BG0 + priority-0 sprites hidden:
- TLA, presents 6–60 after the state (fade out, black, fade in, first
  40 battle frames): 0 px on every one. The interface leaves the top from
  present 21 on (245 988 px at 3× scale), so the test sees it.
- TBS, frames 3265–3344: 0 px on all 80. The interface leaves the top from
  3291 (6698 px).

No leak on the first battle frame: the open item in
`2026-12-08-battle-bottom.md` §5 is closed for random encounters.

## 4. TBS in-battle Status, measured

Frames 8784–8883 (Status open, R at 8860): top = BG0 + priority 0 hidden on
all 100 (0 px). Up to 38 118 px move below; the top keeps the battle scene.
Same rule as TLA's (`2026-12-08-battle-bottom.md` §5).

## 5. Not reachable from these states

- 3+ enemies: 16 scripted encounters (8 walk variants per game, early world
  map) all drew one enemy (target count 1 at the target pick).
- 4-member party, range targets, bosses and event battles: no state.
- Thor: unplugged this session; the APK is built (`Done:`), not installed.
  To check: Status L / R by tap (TLA, TBS), TBS command, picker, ally and
  enemy taps.

## 6. Reproduce

Scripts in the session scratchpad (not kept): `vt.sh` runs tap vs replay vs
none, `snap.sh` makes mirror + memory at a frame. A 3-enemy hunt recipe: walk
trace without A (A on the world map opens the menu), find
`[battle-speed] battle start frame=`, then rerun with A presses written into the
same trace. `GSR_PANEL_PAD_AT` is ignored while a replay runs. The target count is
word 15 of the `0x0804B646` / `0x08026E1C` frame-call stack.
