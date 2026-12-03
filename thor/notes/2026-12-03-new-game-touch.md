# New Game's questions on the bottom screen, by touch — 2026-12-03

The recomp's New Game questions (`shared_game/new_game_flow.h`: Names,
Difficulty, Randomize, Stats, Scaling, Prices, FairPlay, Code, Challenge,
Picks, Extras, Autosave) show on the bottom screen and take taps, in both
games. The letter grid (CodeEntry) and the game's name keyboard are unchanged.
Code: `pregame_panel.h` (`NewGame`, `hit_flow`, the flow mirror),
`tla_new_game.cpp`, `runner_cheats.cpp`.

## 1. The design

- **Showing.** Each game paints the flow's View after the console (host
  painter), so on the bottom its painter draws into the pre-game mirror over
  the panel's ground, as the save box's does; the top screen leaves it out
  while `flow_hidden_on_top()`. Same rule as the layers: decided in
  `update()`, applied at the end of the present, so the bottom shows it from
  the frame before the top drops it, and the top paints it again the frame
  anything stops it being shown (panel down, F1 switch off, CodeEntry).
  Under the questions the top shows the game's own logo screen.
- **Taps.** A tap on a row is A with the cursor put on that row; a tap on
  **Back** (drawn at the left of the title line on the bottom screen only,
  when B goes somewhere) is B. Both are handed to the game's existing key
  handler (`flow_keys` / `cheat_menu_keyinput_filter`) for its next turn and
  enter `Flow::keys(down, at)` beside the buttons' presses, so Back, locked
  rows, the follow-up rules and The Broken Seal's sounds are the buttons'.
- **Hit-test** with `View::row_y()`, the geometry both painters now draw
  with: a row's band is its 12 px pitch from 2 px above its text, across the
  window's inner 208 px (console x 16..224, rows below y 32). Back: the first
  56 px of the title line. Anything else is dropped.
- **Ready** only when the top already leaves the flow out and the panel last
  composed the whole 240×160 picture. While the flow is open no other
  screen's tap action runs (an intro tap would hand START to the flow).

## 2. Verification (desktop, launcher env)

TLA reached by replay (START 2400, Left 2560, A 2580, START 2900 = END,
A 2960; Names at 2974). TBS from `work/states/tbs.nameentry` (frame ~1820;
START 1900, A 1960; Names at 1968). Names answered No, then the rest by tap
in one run and by button in another. `GBARECOMP_INPUT_REPLAY` writes KEYINPUT
past the filter chain and never reaches the flow, so the button runs use the
new desktop hook `GSR_PANEL_PAD_AT=<frame>:<keys>,…` (`panel_touch.h`), which
presses through the same filter a pad does. Compared on the new
`[new-game] result:` line (every answer but the seed, which is fresh each run).

| run | answers | touch = buttons |
|---|---|---|
| TLA A | Hard; Weapons, Items, Psynergy, Enemy Skills; stats on, scaling on; **Back** from Prices; Bargains; Fair Shops off; New seed; Duo: Piers, **Back** (un-pick), Jenna, Felix; skip; autosave on | yes, `difficulty=1 choices=0x333F challenge=2:5,4` |
| TLA C | Normal, nothing; **Back** from Challenge, Djinn; Solo Isaac; **Back** from Autosave, skip; autosave off | yes, `choices=0x4000 challenge=1:0` |
| TBS B | Scaled; Armor, Coins, Djinn; stats off; Fair Coins off, **Back** to Stats, on; scaling off; New seed; Seamless, skip | yes, `difficulty=2 choices=0x43C0 seamless=1 skip=1` |
| TBS D | Hard Scaled; nothing; Triple: Ivan, Isaac, **Back**, Mia, Garet; Seamless refused | yes, `difficulty=3 challenge=3:2,3,1` |

52 taps, all on the intended row; none dropped. Also:

- Panel not up: tap → `dropped, not ready`; the top keeps the questions.
- Top screen at frame 3100 (TLA Difficulty), window colour `006B8C`: 0 px
  with the panel up, 235 759 of 345 600 with it down.
- "Type a seed": on Linux and Android `ask_code` is unset, so it opens the
  letter grid. The questions leave the bottom (227 947 window px on top) and
  taps are dropped there, as before.
- A tap between rows (console y 141 on a 7-row Randomize) is dropped.

## 3. On the Thor (b063d8b9)

APK from this commit, engines re-linked; The Broken Seal rebuilt (~20 s).
TLA: Names No, Hard, Psynergy, Enemy Skills, **Back**, Normal, Continue, Fair
Continue, Play this seed, No challenge, Extras Continue → Autosave, **Back**:
11 taps, each `hit=` the intended row; Autosave on the bottom with the logo
on top (looked). A pad Down then moved the cursor (a short keyevent fell
between polls; `--longpress` works). TBS: 15 taps from Names to Extras,
Back included, each on its row; Seamless refused under Solo (looked).
Neither flow was finished, so the device's Autosave and Seamless settings
were not written. Keys: START `keyevent --longpress 108`, A `52`, B `54`.
Left on the home shell, as found.

## 4. Open

- Rows are 12 console px (50–58 physical px on the Thor): usable, small.
- A tap chooses at once, like the title menu; the help line is read only
  for the highlighted row. A first-tap-highlights design is an owner call.
