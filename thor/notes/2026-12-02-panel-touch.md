# Touch on the bottom screen: the foundation, and tap-for-START — 2026-12-02

The owner wants **full bottom-screen touch input** by the end of the project,
built across several sessions. This session laid the foundation and shipped
the first interaction: **on the title screen, a tap anywhere on the bottom
screen is START**, in both games. Verified on the desktop and on the Thor (§5).

Read this note before adding the next interaction. §4 is the recipe.

## 1. What a tap does today

| screen | tap | why |
|---|---|---|
| title, PRESS START on the bottom screen | **START** | PRESS START is what the bottom screen shows |
| title, panel not up or F1's switch off | nothing | the bottom screen does not say "press start" |
| every other screen | nothing, and the tap is dropped | no action defined yet |

A dropped tap never fires later. A tap made during the intro does not become
START when PRESS START appears a moment afterwards; that was measured, not
assumed (§5).

## 2. The design: four layers, each with one job

```
ThorPanel (Java, UI thread, display 1)
   ImageView.setOnTouchListener
   view coords → PANEL pixels through the inverse of the ImageView's matrix
   ThorPanelBridge.touch(action, x, y)                 (-1,-1) off the picture
   ↓  JNI nativeTouch(III)V  (registered with the other three in register_bridge)
1. RAW EVENTS   panel_touch::push()          one mutex, one vector push
   ↓
2. GESTURES     panel_touch::pump()          emulation thread, once per presented frame
                taps: down→up ≤ 600 ms, ≤ 48 panel px; a tap lives 250 ms
   ↓
3. ACTIONS      the screen that owns the panel takes taps and decides
                (pregame_panel.h: title → press(START))
   ↓
4. BUTTONS      panel_touch::press(mask, frames)  →  panel_touch::apply()
                chained FIRST into RunOptions::keyinput_filter (install())
   ↓
run loop pump_host_input(): filter chain → KEYINPUT → input recorder
```

**Everything is in `shared_game/panel_touch.h`** except the action, which
lives with the screen it belongs to. Both games share all of it.

### Why panel pixels

Everything the bottom screen shows is composed in `map_panel.h` in its own
pixel space (1024×768 for The Lost Age, 1200×800 for The Broken Seal), and
Android scales that to the screen. Java undoes Android's scaling, so a touch
arrives in the same space the composer drew in, and hit-testing is a
comparison against the composer's own rectangles. Nothing in native code
knows the screen's size.

### Why the game's own buttons

An action never writes game memory or calls game code. It presses the GBA
buttons the player would have pressed, through the same filter chain the
physical pad goes through:

- **The game handles it** exactly as a real press: its own edge detection,
  its own menu logic, its own sound.
- **Recording and replay stay honest.** The run loop applies
  `keyinput_filter` *before* the input recorder logs KEYINPUT, so F12's
  capture and `GBARECOMP_INPUT_RECORD` contain the touch's press as an
  ordinary button. Replaying a recording reproduces it with no touch at all.
- **Host menus still win.** The touch filter runs first in the chain, so a
  menu that swallows keys (TLA's Quality of Life page and save-import box, The
  Broken Seal's cheat menu) swallows a touch's keys too.
- **It never releases a held button.** `apply()` only clears bits (pressed is
  0 in KEYINPUT); it never sets one.

This is what keeps touch out of the desync risk Tier 4 warned about: the game
never sees anything a controller could not have produced.

### Why a tap is held 6 frames

The games poll the pad once a frame and act on the press edge. Six frames is
what every scripted trace in this project used, and is far below either
game's auto-repeat. `kPressFrames` is the constant.

### Timing and threads

- `push()` runs on Android's UI thread and does nothing but queue.
- Everything else runs on the emulation thread: `pump()` from
  `pregame::update()`, which every game's `publish_from_bus()` calls once per
  presented frame before anything can return early; `apply()` from the run
  loop's input pump. No lock is held outside the queue.
- While the game is paused (F1 menu) nothing is presented, so `pump()` does
  not run. A tap made then is older than 250 ms when play resumes and is
  dropped, so it cannot act on whatever comes next.

### Focus

The panel's window is `FLAG_NOT_FOCUSABLE`. A tap on display 1 therefore does
not move input focus away from the game on display 0, and the controller
keeps driving the game after a tap. Checked on the Thor (§5).

## 3. Testing

**Desktop.** There is no bottom screen, so `GSR_PANEL_TAP_AT=<frame>[,<frame>…]`
pushes a down and up at those guest frames, by default at the middle of the
panel. `<frame>@<x>:<y>` puts it at panel pixel (x, y). Everything below the
JNI call runs exactly as on the device. The panel counts as up only while it
is being dumped, so set `GSR_MAP_PANEL=<dir>` too. A transition prints
`[touch] title: tap -> START at frame N`.

**Device.** `adb shell input -d <displayId> tap X Y` delivers a real touch
to the bottom screen. It reaches the panel because the panel is an ordinary
View with a listener: the "`input tap` does not reach the on-screen buttons"
limit in `2026-11-29-layers-settings.md` is about SDL polling finger state,
which this does not use. Use the display id `dumpsys display` gives the
1240×1080 display. Taps log `touch title tap -> START` to `GSR_THOR_PANEL`.

## 4. Adding the next interaction: the recipe

1. **Decide which screen owns the tap.** The bottom screen shows one of
   three things: the pre-game panel (`pregame_panel.h`), the party panel
   (`compose_resting`), or the map (`Content::Map`). The code that decides
   what is shown is the code that takes the tap. Taps are pumped once a frame
   in `pregame::update()`. A panel that wants them must take them in the same
   frame (`take_tap()`), or they are dropped at the end of that function's
   pre-game branch. **Move the `drop_taps()` call** to wherever the last
   screen has had its chance.
2. **Hit-test in panel pixels** against the rectangles that screen's
   composer drew. Mirrored content (the title menu, the save lists) can be
   taken back to CONSOLE pixels:
   `console = crop + (panel − origin) / scale`, using
   `map_panel::mirror_geometry()`, which `compose_pregame()` records for
   exactly this.
3. **Express the action as button presses.** One button: `press(mask)`. A
   sequence ("move the cursor three right, then A") needs a press QUEUE: each
   press held kPressFrames and released for at least one frame, so the game
   sees separate edges. `press()` holds one mask at a time today, which is
   all START needs; a queue is the natural next addition to `panel_touch.h`.
4. **Read the game's state from what it shows, not from new addresses.**
   To move a menu cursor to a tapped icon you need the cursor's current
   position. The highlighted icon is in OAM (the census in
   `pregame_panel.h`), and each icon's rectangle is in the mirror. Prefer
   that over a new RAM address (README §7).
5. **Gate on what the bottom screen is actually showing**: the same
   `allowed` condition the hiding uses. A tap must never act on something
   the player cannot see.
6. **Measure it** on the desktop with `GSR_PANEL_TAP_AT`, including a tap
   that must do nothing, then on the Thor with `input -d … tap`.

**Still open**, roughly in the order they will be needed:

- A press queue (step 3) for anything beyond a single button.
- Taps on the title menu's icons (geometry, step 2, then a queue).
- Drags (`kMove` is already queued and ignored): scrolling the map, the
  Djinn and party reordering in Tier 4.
- Long press and multi-touch: only the primary pointer is forwarded today.

## 5. Verification

**Desktop**, launcher conditions, cold boots with no replayed input:

| test | result |
|---|---|
| TLA: tap at 2400 on the title, panel up | `tap -> START` at 2400, menu from 2496: the same path the scripted START took |
| TBS: tap at 5200 on the title, panel up | `tap -> START` at 5200, menu |
| TLA: tap at 2400, **panel not up** | no START; still the title at 2700 |
| TLA: taps at 2200 and 2270, **during the intro**, before PRESS START appears at 2284 | no START, then or later; the top at 2700 is byte-identical to the title with PRESS START moved |
| TLA: tap at 2650, **on the menu** | ignored; still the menu at 2900, not the save list |

Panel-to-console mapping, desktop: a tap at the panel's centre (512,384)
lands on console (128,128), the middle of PRESS START (sprites x 80–176,
y 124–132). A tap in a corner is off the mirror, (−1,−1), and is still START,
because on the title any tap is.

**On the Thor** (b063d8b9), The Broken Seal, `adb shell input -d 1 tap 620 540`:

- The touch arrived as panel (600,400), which is console (128,128). That is
  correct for a 1200×800 panel shown FIT_CENTER on 1240×1080: ×1.033, with
  127 px above and below. It became START, and the game went to its menu
  1.5 s later, as it does for a real button.
- **Focus stays with the game.** After the tap, `dumpsys window` still has
  `mCurrentFocus` on `GameActivity`, and the controller (injected as a key)
  moved the menu cursor.
- A tap on the menu did nothing: no `touch` line in the log, and the cursor
  did not move.

**The Lost Age on the Thor**, the same tap: panel (512,384), the middle of its
1024×768 panel, which is console (128,128) → START → its menu. Both games
are verified on the device.
