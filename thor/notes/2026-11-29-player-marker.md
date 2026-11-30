# The player marker on the panel map — 2026-11-29

GS Tier 1, "Player marker on the map". The panel already showed the whole
512x384 world; this is what tells you where on it you are.

The brief for this item said: read the priority-1 sprites on the R-button map
screen and convert with BG1HOFS/BG1VOFS. Both halves of that turned out to be
wrong, and the way they were wrong is the most useful thing here.

## The priority-1 sprite is the CURSOR, not the party

The earlier census (2026-11-27-layer-registers.md) recorded "map R prio1
x[103..121] y[74..96] - the player marker", a bounding box over three sprites.
Taking that box's centre is wrong twice over.

First, only one of those sprites is a candidate at all:

- there is exactly **one 16x16 priority-1 sprite** — tile 264, palette 0,
  usually OAM slot 8 — in **all 53** map-screen frames measured;
- every other priority-1 sprite there is **8x8**, and they are **fixed world
  icons**: their map position (screen x + BG1HOFS) holds exactly constant at
  272 and 258 across four frames while the party walks from map x 273 to 290.
  A thing that does not move while the party moves is not the party.
- Some of the 8x8s blink, so the bounding box changes shape frame to frame.
  Mixing them in put the marker up to **16 px** out, and the error looked
  like noise rather than like a wrong sprite.

Second — and this is the part that nearly shipped wrong — **the 16x16 sprite
is not the party either. It is the cursor the player steers with the d-pad.**

The test that settles it: hold RIGHT on the map screen and dump memory.

| frames holding RIGHT | cursor word 0x0202A006 | BG1HOFS | world x |
|---|---|---|---|
| 0   | 273 | 153 | 10429 |
| 60  | 511 | 272 | 10429 |
| 150 | 511 | 272 | 10429 |
| 300 | 511 | 272 | 10429 |

The cursor runs to the map's right edge, the view scrolls to its clamp, the
sprite moves with it — **and the party's world position never changes.** The
map screen is a pannable map with a cursor, not a fixed "you are here".

It looks like the party because it is **initialised on the party** when the
screen opens. That is what made a desktop capture taken moments after opening
the map read perfectly, and it is what makes those frames a sound calibration
anchor. It is also what made the first device test report the party 6 px from
where it actually was, after a few d-pad presses had moved the cursor.

So: `0x0202A006` / `0x0202A00A` (and the copies at 0x0202A64E / 0x0202A652,
next door to the known map file switch at 0x0202A640) are the **cursor**, and
they equal `(BG1HOFS + 120, BG1VOFS + 80)` — the centre of the shown window —
because the view follows the cursor. BG1's scroll clamps at x <= 272 and
y <= 224, exactly 512-240 and 384-160, i.e. "centre on the cursor, then keep
the window inside the map".

**These words are map-screen-only.** Off that screen they read 0. So even if
they had been the party, they could not drive a live marker.

## The live source: the party's world position

Found by differential search, not by guessing: dump all of EWRAM and IWRAM at
six frames while holding one direction, and keep the halfwords that move
monotonically by small steps. Holding RIGHT and holding DOWN each produced the
same shortlist, with x and y 8 bytes apart:

| what | address | copies |
|---|---|---|
| world x | **0x02030D5E** | 0x020321C2, 0x02032942, IWRAM 0x030013E6 |
| world y | **0x02030D66** | 0x020321CA, 0x0203294A, IWRAM 0x030013EA |

The copies agree exactly whenever the map screen is up and drift by a few
units while walking (camera vs party, presumably), which is a fraction of a
map pixel at 19 units per pixel, so any of them would do.

Everything else the search turned up was a timer: IWRAM 0x03001100 is the PPU
frame counter, 0x03001138 / 0x0300117C / 0x0300122C all advance one per frame.
A coordinate *reverses* when the walker reverses; a timer never does. That is
the discriminator that makes this search cheap.

Off the world map these words are reused — a town reads 0 — so the map number
at EWRAM 0x428 has to agree first (`tla_world_map()`, map 2 or 3).

## The projection

Measured from **28 anchors**. An anchor is one frame captured shortly after
the map screen opened, before any d-pad input could move the cursor, so the
cursor still sat on the party and the exact map pixel is known; paired with
the world position live in RAM at that same moment. They were gathered by
walking out of five savestates under `GBARECOMP_INPUT_REPLAY` and reopening
the map.

    map x = (world x - 5192) / 19.15
    map y = (world y - 2892) / 25.5333

Worst residual **0.47 px** in x and **0.40 px** in y — sub-pixel, so the
projection is linear in both axes.

The two scales are not independent. Fitting them freely gave a ratio of
**1.337**; pinning it at exactly **4/3** fit *better* than letting it float
(0.40 px against 0.54 px). 512/384 is 4/3, so **the flat map is a 512x384
rendering of a square piece of world**, and the implied span agrees: 9786
units across against 9779 down.

### A floor() model does not fit, and that cost an hour

`map = floor((world - a) / s)` has no feasible (s, a) over these anchors: one
pair of anchors forces s <= 18.1 and another forces s >= 18.6. The quantiser
is a round, not a floor, and once the model allowed that, the same data fit to
half a pixel. Fit residuals first; only then argue about the exact quantiser.

### Honest limit

The anchors cover map x 255..290 and y 199..220 — a few per cent of Weyard,
because the party cannot walk far before a coast or a town stops it. The scale
is therefore measured locally and extrapolated, so a 1% scale error is about
5 px at the far side of the map. Anyone who gets a savestate elsewhere in the
world, or past the scroll clamps, should re-run the fit and widen this.

An earlier draft of this work re-anchored the projection on the map screen's
"exact" answer every time that screen opened. That is exactly the thing to
*not* do, now that the answer is known to be a cursor: it would snap the
marker to wherever the player had last left the cursor.

## What the panel does

While the party is on the world map, the marker is its world position
projected. Otherwise the last position we knew is held.

Holding is deliberate. Inside a town, a dungeon or a battle the party is still
somewhere on Weyard, and that somewhere is exactly the town you walked into,
so dropping the marker would discard a true fact. A marker that disappears
when you step indoors is the popup behaviour this panel exists to avoid. It is
held, never invented: before the first world-map frame of a session there is
no position and nothing is drawn.

## Method: a measurement rig worth reusing

`GBARECOMP_MEM_DUMP=<frame>:<path>` (EWRAM, IWRAM, IO, palette, VRAM, OAM back
to back) plus `GBARECOMP_INPUT_REPLAY=<trace>` is a complete, deterministic
rig for "what in memory moves when the player does X". A trace line is
`<frame>,0x<keyinput>`, keyinput active-low, and the last line holds. Both
already existed in the engine; neither needed changing.

Gotchas, all of which cost time:

- **Frame numbers everywhere are absolute PPU frames**, not offsets from the
  savestate. A savestate loads at frame 16427, so `FRAMEDUMP_START=1250`
  triggers instantly and the run quits after one frame. Read the frame out of
  the `savestate_loaded` line first.
- **`MEM_DUMP` fires once per run.** A time series means one run per sample;
  they are deterministic, so that is fine, just slow.
- **`--frames` is headless and the panel's present hook does not run**, so
  `GSR_MAP_PANEL` produces nothing. `GBARECOMP_DEMO_INPUT` is the mirror
  image: it is ignored with a window.
- **`INPUT_REPLAY` is ignored with a window too** — `pump_host_input()`
  rewrites KEYINPUT from the host keyboard every frame, overwriting the
  replay. So "replay a walk AND dump the composed panel PNG" cannot be done
  in one run. Dump memory headless and compute the panel's answer offline
  instead; that is what verified the cursor fix.
- **The buttons on the world map:** R opens the flat map screen and R closes
  it again; B also closes it; the d-pad moves the cursor while it is open;
  Select switches the view. Start opens a menu.
- `pkill -f TLARecomp` from a tool-run shell matches the shell's own command
  line and kills the caller. Match on `[T]LARecomp`.

## Driving the game on the Thor over adb

Needed because the device verification has to reach the overworld.

- `adb shell input keyevent` and `sendevent` are both dead ends: the
  gamepad node `/dev/input/event6` ("Xbox Wireless Controller", the Thor's own
  pad) is root-only, and a plain `keyevent` sends down and up microseconds
  apart.
- **`adb shell input keyboard keyevent --longpress <code>` works.** The guest
  POLLS key state once a frame, so an instantaneous down/up is never seen; a
  long press is held across frames. F1 (keycode 131) opening the engine's
  Settings menu is the quick test that injection reaches the app at all —
  that is event-driven, so it works without `--longpress`, which is how you
  tell "input is not arriving" apart from "input is too short".
- Default binds (`files/collection/Controls/keybinds.ini`): Start = Return
  (66), A = X (52), B = Z (54), d-pad = arrows (19-22), R = V (50),
  Select = Right Shift (60).
- The title screen cycles an attract loop that looks like input working when
  it is not. Confirm the screen is stable before concluding anything.

## Verified

Desktop:

- **Map screen (state7):** marker drawn at panel (655, 587) = map (273, 215)
  at the panel's 2x offset, and the viewport rectangle's own centre is
  (654, 586) — the marker sits in the middle of the rectangle.
- **Cursor scrolled to the map edge, party stationary:** cursor word runs
  273 -> 511, marker stays at (273, 215). This is the regression test for the
  correction above.
- **Walking the overworld, map screen never opened:** holding RIGHT gives
  (259,213) -> (263,213), holding DOWN gives (259,213) -> (258,216) — each
  axis moves on its own input.

On the Thor (device b063d8b9, over adb, the owner's level-5 "World Map" save):

- the panel publishes continuously (`rom_palette=1`, generation climbing);
- on the overworld the marker is live and valid off the map screen —
  `party=261,201(1)`;
- walking DOWN takes it to `259,211`, and the red dot on the bottom panel
  moves from (629.7, 503.6) to (626.4, 521.5) in panel pixels, which matches
  at the view's scale;
- walking back UP returns it to `259,205`, so it tracks both ways;
- stepping off the world map into a field location holds the marker rather
  than dropping it.
