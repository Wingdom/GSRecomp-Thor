# The Broken Seal: the same two edits, the sweep, and a limit that applies to both games — 2026-12-01

Follow-up to 15d8794, which fixed layer suppression for The Lost Age and named
three things it had not done: the same two edits for The Broken Seal, a
decision on the three diagnostics, and the layer/sprite sweep for TBS.

All three are done. The sweep also turned up a limit in the measurement method
itself that applies to **The Lost Age's committed tables as much as to these**,
and that is the most important thing in this note (§4).

Savestates: `work/states/tbs.state1..6`, made by the owner. A session like this
cannot play the game — see §6.

## 1. The fix (`The Broken Seal/src/runner_main.cpp`)

Identical in shape to `tla_gpu_field.cpp`'s, different in names:

- **`gpu_field_capture_hook()`** — the one-shot `static bool applied` that
  turned the console compositor off once is now a per-frame reconciliation
  against `gba::hide_suppression_requested()`. The card stands down while
  anything is hidden and takes over again when nothing is, logging each
  transition.
- **`gpu_field_present_override()`** — immediately after
  `gbarecomp::gpu_present_withdraw()` and the `gpu_field_enabled()` check, a
  new early return: while suppression is requested, invalidate the readback
  and return **plainly false**.

### The trap TBS has and TLA does not

TBS's present path paints the frame **magenta** through
`gpu_field_paint_refused(...)` whenever `gpu_field_only_enabled()` is set and
nothing was captured — three such branches follow in the same function. The new
check must return false on its own and sit ahead of all of them. Routed through
`gpu_field_paint_refused` instead, the symptom would not be a missing layer: it
would be a **magenta screen every time a switch is on**. Verified: 0 magenta
pixels across all 120 sweep captures.

### Before and after, under the launcher's own variables

`add_common_environment()` in full, on the name-entry savestate:

| | hide BG0 | hide every sprite | hide priority 0 |
|---|---|---|---|
| **before the fix** | identical | identical | identical |
| **after the fix** | **33.47%** | **3.62%** | **3.62%** |

The before column was taken by stashing the two edits and rebuilding, not by
inference. Verified on the Thor in both directions, with the whole chain in the
session log — compositor off, `[layers] applied bg0=1`, compositor on,
`[layers] first consult env=""` (so the flag came from the menu, not a
variable), `applied bg0=0`, compositor off.

## 2. The sweep

Six scenes, ten captures each, in both rendering modes: 120 frames.
`GBARECOMP_HIDE_BG=off` for every baseline (§5's trap). The soundness tell
holds: the mode-2 scene reads **0.00** on BG0 and BG1, layers that do not exist
in mode 2.

### Layer attribution, The Broken Seal (% of frame changed when hidden)

| scene | mode | windows | BG0 | BG1 | BG2 | BG3 |
|---|---|---|---|---|---|---|
| overworld | 2 | — | 0.00 | 0.00 | 56.48 | 39.20 |
| overworld + menu | 0 | — | 15.30 | **74.12** | 0.00 | 0.00 |
| town | 0 | — | 0.00 | 4.14 | 24.20 | **64.48** |
| shop | 0 | — | **58.32** | 2.74 | 10.58 | 20.99 |
| battle | 1 | **win0+win1** | 10.61 | 0.00 | 68.69 | 0.00 |
| map screen | 0 | — | 0.00 | **98.60** | 0.00 | 0.00 |

Measured **bare**. Every row is byte-identical under launcher conditions except
the overworld — see §3. The overworld row under the launcher reads BG2 36.93 /
BG3 59.16 instead; §4 says why neither is authoritative.

### Sprite priority, The Broken Seal

| scene | on screen | all sprites | prio 0 | prio 1 | prio 2 | prio 3 |
|---|---|---|---|---|---|---|
| overworld | 4 | 3.70 | — | — | 3.70 (party) | — |
| overworld + menu | 8 | 10.15 | 6.45 (menu) | — | 3.70 (party) | — |
| town | 5 | 2.29 | — | — | 2.29 (actors) | — |
| shop | 22 | 7.66 | 7.00 (UI) | — | 0.66 (actor) | — |
| battle | 4 | 6.37 | 0.18 (cursor) | — | 6.18 (battlers) | — |
| map screen | 12 | 1.43 | 0.95 (label) | 0.48 (marker) | — | — |

Each row's "all sprites" equals the sum of its priorities to two decimals,
which is the census checking itself. TBS parks unused sprites at exactly
**(192,192)**, the same coordinates as The Lost Age.

### What carries over from The Lost Age, and what does not

- **Priority 0 is the interface in The Broken Seal too**, in every scene that
  has one, and nothing else ever occupies it. The convention holds across both
  games, so `GBARECOMP_HIDE_OBJ_PRIO=0` is a general "hide the sprite-drawn UI"
  switch for the pair.
- **The map screen is the same construction as The Lost Age's R-map, to the
  decimal.** `DISPCNT 0x1340`, BG2/BG3 off, BG1 256-colour, and BG1 owns
  **98.60%** against TLA's 98.6%. Its sprites: label at priority 0 (0.95% vs
  TLA's 0.93%), marker at priority 1 (0.48% vs TLA's 0.49%). Whatever
  `tla_flat_map.h` documents about TLA's map screen is worth trying verbatim
  on TBS.
- **Battle matches in structure**: mode 1, and **the only scene in either game
  using both hardware windows**. UI on BG0 (10.61% vs TLA's 12.6%), battlers
  priority 2, cursor priority 0.
- **The shop is the holdout in both**, spread across all four layers
  (58/3/11/21 against TLA's 53/4/5/18) with its sprites cleanly priority 0.
- **The menu does NOT carry over.** TLA's in-game menu is **BG0 at 93.0%**.
  TBS's overworld menu is **BG1 at 74.12%**, with BG0 holding a further 15.30%.
  This is exactly what the roadmap warned against assuming. Caveat: TBS slot 2
  is the menu opened *on the overworld*, not the full in-town main menu TLA
  slot 2 captured, so part of the gap may be the scene rather than the game.
  The in-town menu is unmeasured.

### Scene equivalence

TBS has no second map screen, so TLA's split of "world map (L)" and "overworld
map (R)" has no counterpart: TBS's single map screen corresponds to TLA's
**R-map**, by register configuration and by sprite layout. TBS's "overworld"
(walking the world, mode 2 affine) corresponds to TLA's **field** and **world
map (L)**, which share that configuration. "Town" is a second TBS field scene
with no counterpart in the TLA set.

## 3. Launcher versus bare

**Five of the six scenes are byte-identical in both modes, across all ten
captures each.** While suppression is active the card stands down, so the
console compositor's own raster is what reaches the screen, and it does not
matter which way the session was started.

The exception is the **mode-2 overworld**, where the two differ by up to
94.17%. That is the scene the card exists to render, and §4 is the reason.

With *nothing* hidden the card is drawing and the pictures differ on every
scene it touches — but that is exactly the case where no layer is being
attributed.

## 4. The limit this sweep found — and the fix

**Suppression only works through the frame-at-once render, and that render
cannot reproduce an affine scene.**

Hiding a layer requires `ppu.render()` — the whole-frame compositor, the only
path that consults `hide_bg_layer()`. Ordinary play does not use it:
`present_first()` serves `ppu.latched_framebuffer()`, which the **per-scanline**
rasteriser built with each row's own registers. For a mode-0 scene the two
agree exactly. For an affine scene whose registers change per scanline they
cannot.

A savestate carries that latch, so it carries the exact frame that was on
screen when it was saved. Comparing it against a forced live render of the same
state measures the gap directly:

| The Lost Age | mode | saved frame vs forced live render |
|---|---|---|
| state1 field | 2 | **84.91%** |
| state2 menu | 0 | identical |
| state4 shop | 0 | 0.35% |
| state5 battle | 1 | **62.59%** |
| state6 world map (L) | 2 | **89.31%** |
| state7 overworld map (R) | 0 | identical |

| The Broken Seal | mode | |
|---|---|---|
| slot 1 overworld | 2 | **85.67%** |
| slot 3 town | 0 | identical |
| slot 6 map screen | 0 | identical |

**It does not settle.** Letting the overworld run before capturing — +1, +30,
+120, +300, +600 frames — gives 85.67, 88.35, 88.35, 89.68, 89.66%. It is not
a restore artefact waiting to heal; it is the two render paths disagreeing.

This is also why the owner saw no artefacting while making the savestates and
this session did: playing shows the scanline-accurate latch, and only a capture
that forces a live render shows the other picture.

### Fixed, the same day

The latch was never the problem; discarding it was. `render_scanline()` already consults
`hide_bg_layer()` while building the latch, so **the latch is both scanline-accurate and
already suppressed**. The old code threw it away whenever anything was hidden because it
could not tell a latch drawn with the current flags from one a savestate had restored.

Three changes, all in shared engine code, so both games get them:

- `GbaPpu` records the suppression flags the latch was drawn with
  (`latched_fb_hide_state_`), exposed as `latched_framebuffer_matches_suppression()`. It
  is deliberately **not** serialized and is cleared on `deserialize()` and `reset()`, so a
  restored latch can never claim to match.
- `GbaPpu::render_current_lines()` re-renders from the registers each row was actually
  drawn with (`line_io_`, `affine_line_ref_`) rather than the end-of-frame snapshot. Same
  `render_scanline_internal`, so `hide_bg_layer()` still applies.
- `present_first()` serves the latch whenever it matches the suppression asked for, and
  when it genuinely must re-render prefers `render_current_lines()`, falling back to
  `render()` only when this frame's rows are incomplete or the view is expanded. An
  ordinary unsuppressed frame keeps exactly the behaviour it always had.

**The A/B, on The Lost Age**: same savestate, same 150th present, only the binary
differing.

| scene | mode | before | after |
|---|---|---|---|
| field | 2 | 0.0 0.0 21.9 97.4 | 0.0 0.0 **14.6 85.1** |
| battle | 1 | 12.3 0.0 **22.0** 0.0 | 12.7 0.0 **62.6** 0.0 |
| world map (L) | 2 | 0.0 0.0 40.1 91.5 | 0.0 0.0 **28.2 68.8** |
| menu | 0 | 92.6 0.1 0.0 0.0 | 92.6 0.1 0.0 0.0 — **identical** |

Capture noise floor 0.00%. **Mode 0 is bit-identical before and after**, which is the
check that the change is confined to the scenes it was meant for.

The committed README table had **battle BG2 at 0.0%** — an affine backdrop owning two
thirds of the frame, recorded as owning none of it, because the renderer doing the
measuring could not draw it. It is 62.6%. The Broken Seal's battle agrees at 64.7%.

The Broken Seal's own numbers moved the same way: the overworld from BG2/BG3 56.5/39.2 to
**34.8/61.3** (so BG3 is the dominant terrain layer, as in TLA's field), battle BG2 68.7
to 64.7 while its regular BG0 moved only 10.6 to 9.8. Every mode-0 scene is unchanged to
two decimals.

And the feature, not just the measurement: **hiding a layer on a field or overworld scene
now produces a correct picture**, which it could not before in either game. Five of The
Broken Seal's six scenes now reproduce their saved frame exactly on the first present
after a restore, where the worst was 85.67%; battle needs one more frame (33.32% on the
straddled frame, 0.12% on the next, and that 0.12% is its blinking cursor).

### Method, now that the latch is what gets served

Capture **past the first present after a restore**: the restore lands mid-frame, that
frame's recorded rows straddle it, and it falls back to the re-render. From the next frame
the latch takes over.

The Lost Age's framedump only ever fires on its restored frame — `FRAMEDUMP_START` set to
anything later produces nothing, and `COUNT=6` still writes one file. Unexplained, and
specific to TLA; The Broken Seal dumps consecutive frames normally. Use
`GBARECOMP_WINDOW_SHOT` / `_AT` for TLA instead, which reads back the window at the Nth
present. Add `--window --frames N`: without a frame cap the process never exits (3 s
versus 180 s per capture), and without `--window` the frame cap turns the run headless and
there is no window to read back.

### The Thor, and what it adds

Driving the owner's live session on the TBS overworld, every switch toggled in
turn: nothing hidden is reproducible to a **0.21%** noise floor, while **hiding
BG0 twice gives two pictures 81.69% different from each other**, torn into
displaced scanlines below the midline.

On the desktop the same scene with the same layer hidden is **identical across
runs**. The difference is *when* the card stands down: on desktop the variable
is set at startup so the card never takes over, while on the Thor it had been
drawing for minutes and handed the scene back mid-flight. So there are two
separate problems — the frame-at-once render cannot draw the scene, and handing
it back mid-session is additionally non-deterministic.

## 5. The diagnostics (15d8794 left this open)

**Kept, with one rename.** The argument for keeping them is good and nothing
here weakened it — `[layers] first consult` is what proved the renderer had
seen the flags, more than once in this session.

What was an accident is the tagging. The engine's convention is a
per-subsystem kebab-case tag — `[cost]`, `[unpacker-slot]`, `[gpu-fault]`,
`[present-cadence]` — while `[gsr]` is a *game-side* house prefix (The Lost
Age's runner uses `[gpu-field]`). So the engine's three should share one
subsystem tag, and `[layers]` already is one: it is what `GSR_LAYER_REPORT`
prints. `[hide-bg]` was the sole outlier:

- `[hide-bg] first consult` → **`[layers] first consult`** (`gba_ppu.cpp`).
- `[layers] applied` and `[layers] present` unchanged.
- One `grep layers` now finds all three, and the gaps between them.

Not gated behind a verbose setting: they are one-shot, and a launcher session
on the device — where no environment variable can be set — is exactly the
situation they exist for. The new TBS line keeps `[gsr]`, matching its
neighbours, as the TLA edit kept `[gpu-field]`.

## 6. Tooling, and what a session cannot do

**A session like this cannot play the game.** Scripted input through
`GBARECOMP_INPUT_REPLAY` or the `--tcp` channel drives some screens and is
ignored by others: TBS's intro prompt took nothing at all — four buttons at
frame 3000, four held and tapped patterns for 6 000 frames each, 24 000 frames
of the engine's own masher track, all byte-identical — while the owner passed
it with a controller on the first try. An earlier draft of this note called
that a broken build. It is not; it is the edge of what a script can drive.

**So the savestates are made by hand**, as TLA's were. README §5 has the
recipe, including the `keybinds.ini` step without which A and B never arrive.

**`GBARECOMP_STATE_OUT=<path>` with `GBARECOMP_STATE_AT=<frame>`**
(`runtime.cpp`, beside the framedump) writes one savestate at a presented frame
and stops — the same shape as `GBARECOMP_WINDOW_SHOT` / `_AT`. Verified against
the engine's own parked save over `--tcp`: byte-identical restores. It is the
right tool whenever a *reachable* frame needs pinning; it is not a substitute
for playing.

Three traps worth keeping, each of which cost real time:

- **`--tcp` cannot drive a game.** Its game thread only calls `step_frame()`;
  the present hooks are installed after the TCP block returns, so a game-side
  runner never runs and the game stalls on the first screen the runner takes
  part in. Still the right tool for *observation* — `read_oam`, `read_io`.
- **The TCP `screenshot` renders from the PPU only**, so it cannot show a
  runner-painted screen. Capture with `GBARECOMP_FRAMEDUMP_DIR`, which writes
  `live_fb` after the present override.
- **A savestate is not automatically restorable.** One saved mid-dialogue in
  TBS's intro restores into a wedge that looks like a plausible screen. All six
  of the owner's in-game states restore cleanly; the intro ones did not.
  Compare a reload against the direct run at the same frame before trusting a
  new one.

## 7. Still unknown

- **How wrong the affine rows are.** §4 shows the render differs; it does not
  say by how much the *attribution* does. Settling it needs suppression inside
  the scanline path — hiding a layer in `render_scanline` rather than in
  `ppu.render()` — which would also be what makes hiding layers on field scenes
  work at all. That is now the highest-value engine item.
- **TBS's in-town main menu**, the true counterpart of TLA slot 2. Slot 2 here
  is the overworld menu, so "the menu moved from BG0 to BG1 between the games"
  is suggestive, not settled.
- **Why no injected input moves the intro prompt** when a controller does.
  It bounds what a future session can drive on its own.
- **Why handing the scene back mid-session is non-deterministic** on the
  device, over and above the render disagreement.
