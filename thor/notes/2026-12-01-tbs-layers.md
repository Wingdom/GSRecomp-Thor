# The Broken Seal: the same two edits, and how far the sweep got — 2026-12-01

Follow-up to 15d8794, which fixed layer suppression for The Lost Age and named
three things it had not done: the same two edits for The Broken Seal, a
decision on the three diagnostics, and the layer/sprite sweep for TBS.

The first two are done. The third is **mostly blocked**, for a reason worth
writing down carefully: the TBS desktop build cannot be played past the
opening naming ceremony, so five of the six scenes the sweep wants do not
exist to be measured. What *could* be measured is here, including the one
result that matters most — whether hiding a layer under the launcher looks the
same as hiding it bare. It does, byte for byte.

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
nothing was captured — three such branches follow in the same function. The
new check must return false on its own and must sit ahead of all of them.
Routed through `gpu_field_paint_refused` instead, the symptom would not be a
missing layer: it would be a **magenta screen every time a switch is on**.

Verified: 0 magenta pixels in all 20 sweep captures, both modes, and in the
card-draws-everything capture.

### Measured before and after, on the desktop build, under the launcher's own
### variables

`launcher/session_environment.h`'s `add_common_environment()` in full
(`GSR_GPU_FIELD=1`, `GSR_GPU_FIELD_ONLY=1`, `GBARECOMP_PRESENT_IN_PLACE=0`,
`GBARECOMP_AUDIO_STEREO=1`, `GBARECOMP_EXPERIMENTAL_FIXES=1`,
`GSR_HOST_EFFECTS=1`, `GSR_FRAME_REWIND=1`, `GSR_SCREEN_FILTERS=1`,
`GSR_UNPACKER_CATCH=1`), on the one savestate the build can produce:

| | hide BG0 | hide every sprite | hide priority 0 |
|---|---|---|---|
| **before the fix** | identical | identical | identical |
| **after the fix** | **33.47%** | **3.62%** | **3.62%** |

Before the fix the log says `[gsr] console compositor off` in all ten runs and
the switches change nothing whatsoever — exactly the TLA bug, reproduced on
TBS. The before column was taken by stashing the two edits and rebuilding, not
by inference.

## 2. Launcher versus bare — the question that validates the TLA tables

**While suppression is active, the two are byte-identical.** Every capture in
the table below has the same MD5 in both modes: `base`, `bg0`, `bg1`, `bg2`,
`bg3`, `obj`, `prio0`. That is the answer the roadmap's Tier 3 caveat was
waiting for: once a switch is on, the card is out of the picture entirely and
what reaches the screen is the console compositor's own raster. **The existing
Lost Age tables therefore describe what a player sees once suppression is
active, and they stand.**

The other half matters too, and is *not* the same:

- **launcher, nothing suppressed:** the card draws, and its picture differs
  from the console's by **4.08%** (`x[25..214] y[10..113]`) on the same scene.
  So "what a player sees" and "the raster" are different pictures — but only
  while nothing is hidden, which is precisely when the difference cannot
  matter to a layer measurement.

One consequence of this worth keeping: `GBARECOMP_HIDE_BG=off`, the documented
baseline, is non-empty, so `hide_suppression_env_set()` is true and the
compositor is on for the **baseline** run as well. Baseline and hidden run are
therefore compared on the same renderer. A baseline that left the card drawing
would differ from its own hidden runs by that 4.08% before any layer was
touched.

## 3. What could be swept, and what could not

### The blocker: TBS cannot be played past the naming ceremony

A bare boot lands on Isaac's name-entry screen with the cursor on **End**.
Pressing A confirms the name and the game moves to the one-line message window
reading "Name each of the other heroes now, one after another." with a
**Name the other characters? / Yes / No** prompt below.

**That prompt never becomes interactive.** Measured, not assumed:

- From the same savestate, a single clean press of A, B, Start or Down at
  frame 3000 — long after the prompt is drawn — produces four **byte-identical**
  frames at 3400.
- The engine's own campaign masher track, replayed for 24 000 frames
  (6.7 minutes), leaves the same prompt on screen with the message still
  scrolling.
- The guest is not crashed: it executes about two dispatches per frame and
  exactly one SWI per frame (867 records over 868 frames) — a main loop in
  `VBlankIntrWait` with nothing to do. `dispatch_misses=0`,
  `interpreted_insns=0`, no self-heal failures, no unmapped reads.

So field, in-game menu, shop, battle and world map are all unreachable, and
there is no TBS battery save to skip the intro with. This is the most likely
consequence of the caveat already in `2026-11-28`'s TBS build note: `gs.ps1`'s
recompile step carries gates checking that specific hook call sites appear in
the generated shards, and `scripts/gs_build.sh` does **not** replicate them.
It is a working build, not a verified one, and this is where that shows.

### The two scenes that exist

Both are mode 0, no hardware windows, `DISPCNT 0x1540` — BG0 (prio 0) and BG2
(prio 1, 256-colour) enabled, BG1 and BG3 off.

**Layer attribution, The Broken Seal** (% of frame changed when that layer is
hidden). Identical in both modes; the mode column says which, and both were
taken.

| scene | mode measured | BG0 | BG1 | BG2 | BG3 |
|---|---|---|---|---|---|
| name entry | bare **and** launcher | **33.5** | 0.0 | 0.0 | 0.0 |
| intro prompt | bare **and** launcher | 0.0 | 0.0 | 0.0 | 0.0 |

**Sprite priority, The Broken Seal**

| scene | on screen | prio 0 | prio 1 | prio 2 | prio 3 |
|---|---|---|---|---|---|
| name entry | 6 | portrait + cursor + text (6), 3.62% `x[28..176] y[12..117]` | — | — | — |
| intro prompt | 0 | — | — | — | — |

- **BG0 alone carries the name entry**, and `prio0` is byte-identical to
  hiding every sprite — so on the one TBS scene available, **priority 0 is the
  interface**, exactly as in all six Lost Age scenes. One scene is not a
  convention, but it is not evidence against one either.
- **BG2 reads ON and is entirely occluded, not empty.** Hiding BG2 alone is
  byte-identical to the baseline, which on its own reads as "an enable bit
  with no pixels". The device run settled it: hiding **BG0** reveals the
  Golden Sun logo sitting on BG2 underneath, full size. So BG0 covers BG2
  completely on this screen, exactly the way hiding BG0 in The Lost Age's
  menu reveals the live field. Subtraction cannot tell "no content" from
  "content behind something opaque"; only lifting the layer above can.
- **The intro prompt is immune to everything.** Hiding all four BG layers and
  every sprite at once (`GBARECOMP_HIDE_BG=0123 GBARECOMP_HIDE_OBJ=1`) leaves
  that frame **byte-identical**, with `[layers] first consult` confirming the
  renderer did see the flags. The same all-hidden run on the name entry at the
  same frame index (3400, so not a frame-index artefact) changes 35.2%. The
  picture on the prompt screen does not come from the BG/OBJ compositor and I
  cannot say what draws it. The game is also wedged on that screen, so treat
  this row as an artefact of the wedge, not as a scene measurement.

**OAM parking: TBS parks at exactly (192,192)**, the same coordinates as The
Lost Age — 122 of 128 entries on the name entry, none disabled. So the census
caveat carries over unchanged: an enabled entry means nothing, count only what
lands inside 240x160.

## 3a. Verified on the Thor (b063d8b9, odin2thor)

A full `build_apk.py`, installed, both engine symlinks re-pointed, launched
with `am start --display 0`, The Broken Seal built on the device from the
launcher's "Only this game".

TBS lands on the **same name-entry screen** as the desktop build, which is
worth recording on its own: the intro blocker is in the recompiled game, not
in the desktop runner.

F1 > Video > Layers renders for TBS with every switch enabled (no environment
variable set, so nothing is frozen). Ticking **Hide layer 1 (BG0)** and
resuming removes every window frame, the alphabet grid and the blue panels,
and reveals the Golden Sun logo on BG2 underneath. The portrait, the name and
the cursor stay — they are sprites. Unticking restores the screen exactly. No
magenta in either direction.

The session log carries the whole chain, in order:

    [gsr] console compositor off: the graphics card draws every frame, ...
    [layers] applied bg0=1 bg1=0 bg2=0 bg3=0 obj=0 prio=0x0
    [gsr] console compositor on: a layer or sprite group is hidden, so the
          card stands down
    [layers] first consult: env="" bg0=1 bg1=0 bg2=0 bg3=0 obj=0 prio=0x0
    [layers] present: native_raster=1 latched=1 view_changed=0
    [layers] present: override=0
    [layers] applied bg0=0 bg1=0 bg2=0 bg3=0 obj=0 prio=0x0
    [gsr] console compositor off: the graphics card draws every frame, ...

That is the fix working in both directions on a real launcher session, and
`env=""` in the consult line proves the flag came from the menu rather than
from a variable. The device menu reopened straight onto the Layers page, as
15d8794's note said it would — it remembers the Video *section*.

## 4. The diagnostics (15d8794 left this open)

**Kept, with one rename.** The argument for keeping them is good and nothing
here weakened it — `[layers] first consult` is what proved the renderer saw
the flags on the immune prompt screen, which is exactly the "separate the
possible causes" job they were defended for.

What was an accident is the tagging. The engine's convention is a
per-subsystem kebab-case tag — `[cost]`, `[unpacker-slot]`, `[gpu-fault]`,
`[present-cadence]` — and `[gsr]` is a *game-side* house prefix (6 uses in
TBS's runner, 0 engine-wide significance; The Lost Age's runner uses
`[gpu-field]`). So the engine's three diagnostics should not take `[gsr]`;
they should share one subsystem tag, and `[layers]` already is one — it is
what `GSR_LAYER_REPORT` prints. `[hide-bg]` was the sole outlier, so:

- `[hide-bg] first consult` → **`[layers] first consult`** (`gba_ppu.cpp`).
- `[layers] applied` and `[layers] present` unchanged.
- One `grep layers` now finds all three, and the gaps between them, which is
  how the set is meant to be read.

Not gated behind a verbose setting: they are one-shot, and the launcher
session on the device is exactly the situation they exist for — the one where
no environment variable can be set to turn them on.

The new TBS line keeps `[gsr]`, matching its neighbours in `runner_main.cpp`,
the same way the TLA edit kept `[gpu-field]`.

The old tag appears in `2026-11-28-layer-registers.md` and
`2026-11-29-layers-settings.md`; those are a record of what was true then and
are left alone.

## 5. New tooling, and why it had to exist

**`GBARECOMP_STATE_OUT=<path>` with `GBARECOMP_STATE_AT=<frame>`**
(`runtime.cpp`, beside the framedump). Writes one savestate at that presented
guest frame and stops. Same shape as `GBARECOMP_WINDOW_SHOT` / `_AT`, and the
counterpart of `GBARECOMP_FRAMEDUMP_*` — placed after it so one run records
both the picture and the state that produced it.

It had to exist because savestates could only be written **from the keyboard**
(`ev.save_slot`), which a scripted run cannot press, and TBS has no battery
save and no savestates at all. Verified against the engine's own parked save
over the `--tcp` channel: at the same moment, the two states restore to
byte-identical frames.

Three things learned building the rig, each of which cost real time:

- **`--tcp` cannot drive the game.** Its game thread calls `step_frame()` only;
  the present hooks are installed *after* the TCP block returns, so a
  game-side runner never runs. The symptom is subtle and misleading: the game
  accepts input on PPU-drawn screens and then stalls forever on the first
  screen the runner takes part in. Several hours went into "the title card is
  a hang" before that was separated out. The channel is still the right tool
  for *observation* — `read_oam`, `read_io`, `screenshot` — and the parking
  census above came from it.
- **The TCP `screenshot` command renders from the PPU only**, so it cannot
  show a runner-painted screen. Capture through `GBARECOMP_FRAMEDUMP_DIR`,
  which writes `live_fb` after the present override — what actually reaches
  the screen.
- **A savestate saved during the intro's dialogue restores into a wedge.**
  Saved on the stable name-entry screen it round-trips perfectly; saved at the
  "name the others" prompt, the first presented frame after restore is already
  wrong and the guest never recovers. The direct run and the reload diverge at
  the very first frame, which is how it was caught — the reload looked exactly
  like a plausible screen, which is why it was believed for so long. **Compare
  a reload against the direct run at the same frame before trusting any new
  savestate.**

Scripts are in `work/tmp/` (gitignored): `gsdrive.py` (TCP), `tbsnav.py` and
`tbs-trace-run.sh` (replay + checkpoint), `demo_trace.py` (the engine's demo
track as a replay trace), `tbs-sweep.sh` and `diffpng.py` (the sweep).

## 6. Still unknown

- **Why the TBS intro prompt never takes input.** The suspicion is the
  unreplicated recompile gates in `gs_build.sh`; it has not been confirmed,
  and confirming it means reading `gs.ps1`'s gates and checking the generated
  shards for the hook call sites they look for. That is the single thing
  blocking every remaining TBS measurement.
- **What draws the intro prompt**, given that suppressing all four layers and
  every sprite leaves it untouched.
- **Whether TBS's layer and priority conventions hold in play.** One scene
  agrees with The Lost Age on both counts. Five scenes are unmeasured and will
  stay unmeasured until the intro can be got past.
- **Why a savestate taken during the dialogue cannot be restored**, and
  whether the same is true of in-game scenes once they are reachable. If it
  is, the sweep needs replay traces rather than savestates throughout.
