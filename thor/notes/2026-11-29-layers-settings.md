# Layer suppression as a real setting, and why it never worked — 2026-11-29

Two checklist items: `settings` (replace the `GBARECOMP_HIDE_*` / `GSR_MAP_PANEL`
environment gates with settings in the game's own F1 menu) and `logspam`
(the panel's `panel failed` log).

## What shipped

**F1 > Video > Layers** (a fourth section beside Display, Colours and Effects,
`draw_layers_page` in `engine/src/runtime/host_config_ui.cpp`). Four
background-layer switches and five sprite switches — one per OBJ priority plus
"hide every sprite" — driving `g_hide_bg0..3`, `g_hide_obj` and
`g_hide_obj_prio`. Render-only and session-only: nothing is written to
config.ini, so a launch always starts with the whole picture.

`ConfigUiState` gained `hide_obj`, `hide_obj_prio[4]` and `layers_env_locked`;
`host_window.cpp` applies all of them in the existing `layers_changed` block.

**The environment still overrides.** `gba::hide_suppression_env_set()` (new,
`gba_ppu.cpp`) answers "was any of the three variables set at startup",
whatever it was set *to*. When it is true the page draws its controls disabled
with the reason, and the apply path is skipped, so a scripted measurement run
cannot be contaminated by whatever the menu was last used for.

**F1 > Game > "Save bottom panel frames"** replaces `GSR_MAP_PANEL`, persisted
in game_options.ini as `MapPanelFrames`. The frames go to `logs/`, the house
convention. `GSR_MAP_PANEL=<dir>` still wins when set and still names the
directory.

**The latch bypass is now asked every frame**, not read once at startup
(`present_first` in runtime.cpp). A once-only environment read cannot see the
menu turning suppression on mid-session. `hide_suppression_requested()` still
answers true for a startup variable that hides nothing, which is what keeps
`GBARECOMP_HIDE_BG=off` a valid measurement baseline.

## The real blocker, measured

**The switches act on the console compositor, and every launcher-started
session has that compositor switched off.**

`launcher/session_environment.h` sets `GSR_GPU_FIELD=1` and
`GSR_GPU_FIELD_ONLY=1` for every launch, on every platform. "Graphics card
only" calls `ppu->set_native_raster_enabled(false)`
(`The Lost Age/src/tla_gpu_field.cpp`), so `ppu.render()` never runs and
`hide_bg_layer()` is never consulted — the picture comes from the field
renderer instead.

Every measurement in `2026-11-27-layer-registers.md` was taken by running
`TLARecomp` directly, with no launcher and therefore no `GSR_GPU_FIELD`. That
is why the feature was "proven on desktop" and did nothing at all on the Thor.

Reproduced on the desktop build in one command — same binary, launcher's own
variables:

    GSR_GPU_FIELD=1 GSR_GPU_FIELD_ONLY=1 GBARECOMP_HIDE_BG=23 ./TLARecomp ...

The field renders normally. Drop the two GPU variables and the terrain
disappears. Nothing about Android was special.

### How it was found

Guessing cost about an hour; three one-shot diagnostics ended it, and all
three are still in the tree because they are what answers this question:

- `[layers] applied bg0=.. prio=..` (host_window.cpp) — one line per
  deliberate change, proving the menu reached the globals.
- `[hide-bg] first consult: ...` (gba_ppu.cpp) — now fires on the *flags*
  being set rather than on the environment variable, so it covers the menu.
- `[layers] present: native_raster=.. latched=.. / override=..`
  (runtime.cpp) — one line the first time suppression is asked for, naming
  how the frame reaches the screen.

On the Thor the first fired and the second never did, with
`native_raster=0 override=1`. That is the whole diagnosis in three lines.

## The fix

`tla_gpu_field.cpp`: while anything is being hidden, the card stands down.
`capture()` follows `gba::hide_suppression_requested()` and puts the console
compositor back on; `tla_gpu_field_present()` declines the frame so the
console's own picture is what reaches the screen. It costs the card's speed
for as long as a switch is on, and gives it back the moment it is off.

The same two edits apply to The Broken Seal
(`src/runner_main.cpp:7400`), and have **not** been made or tested there.

## Verified on the device (b063d8b9, odin2thor)

- F1 > Video > Layers renders and its switches toggle and persist for the
  session.
- On the world map, hiding layers 3+4 (BG2+BG3) removes the whole terrain and
  leaves the player sprite. Adding "hide character sprites (priority 2)"
  removes the player too. Unticking brings the picture back and the log shows
  the card taking over again.
- F1 > Game > "Save bottom panel frames" writes `MapPanelFrames=1` and
  `logs/panel_NNNNNN.png` appears; unticking writes 0 and the files stop.
- The panel log: see below.

## Gotchas worth keeping

- **The phone menu always reopens on the tile grid**, but remembers which
  Video *section* was last used. Blind tap sequences that assume otherwise
  land on the Hotkeys page.
- **`adb shell input tap` does not reach the on-screen buttons.** They are
  polled from SDL finger state once per frame, and a tap's down and up can
  fall between two polls. `input swipe X Y X Y 220` holds the finger long
  enough. Neither `input keyevent` nor `xdotool` reaches the guest at all.
- ~~**Several screens are painted by the runner, not the PPU**: the title,
  the file select and the save list. Hiding layers there changes nothing
  even when everything is working.~~ **Wrong, measured 2026-12-02**, in both
  games under launcher conditions: on the title, the title menu and every
  save list each element is on a BG layer or a sprite priority, and hiding it
  removes exactly that element (PRESS START is priority-0 sprites; the menu
  and the save lists are BG0 plus priority-0 sprites over BG2). Only the
  nine-file save box's scrollbar and red rows are painted by the host. The
  line was probably true before the card learned to stand down (15d8794 /
  6240c21) and the latch learned to match suppression (b5edbae). See
  `2026-12-02-title-screens.md` §1.
- **Do not `pkill -f TLARecomp`** from a shell whose own command line
  contains that string: it kills the shell.
- The desktop binary run directly is *not* a launcher session. Anything
  measured that way may not describe what a player sees.

## logspam

`ThorPanel.java`: `show()` is retried on every resume, start and display
change, so `Log.e(TAG, "panel failed", problem)` repeated several times a
second whenever another process of the app still owned the bottom display —
expected contention during hand-off.

Now a condition is reported once per process and then counted (`sayOnce`),
keyed on the exception's class and message, so a *different* failure reports
at once with its stack trace. The line that says the panel finally came up
carries how many attempts it took, and a condition that never clears is
escalated once at 50 retries with an explicit "this is not another process
handing over". The two other repeating warnings in `bottom()` (this activity
is on the panel; no 1240x1080 display) go through the same helper.
