# The bottom panel in The Broken Seal — 2026-12-01

The panel showed Weyard and only Weyard. It now shows Angara too, out of the
same composer. Two commits: the composer moves to `shared_game/` with runtime
dimensions and The Lost Age's output byte-identical, then The Broken Seal gets
its own map source, its own marker and its place on the present hook.

The sweep earlier today (`2026-12-01-tbs-layers.md`) said TBS's map screen is
TLA's R-map "to the decimal" and that `tla_flat_map.h` was worth trying
verbatim. The screen is; the data behind it is not. That is the main thing in
this note (§2).

## 1. The route, and why the obvious one was not available

The brief's first candidate was to move the panel onto
`gbarecomp::WorldMapSource` — the shared complete-world-map source in
`engine/src/runtime/world_map_source.h` that both games already implement
(`gsr::WorldMapSource`, `kSideTiles` 1024 for TLA and 512 for TBS) — so one
code path would serve both and the whole task would collapse.

**It does not hold this map.** `WorldMapSource` reconstructs the **affine**
overworld: `tiles()` is one affine tile index per byte over a grid
`side_tiles()` wide and twice that tall (BG3's world then BG2's), plus
`cell_attributes()`, one byte per 16-pixel cell. That is what the console's
mode-2 sailing and zoom-out view is built from, and it is the thing the
expanded-view renderer needs. The panel draws the **flat map screen**: 8-bit
pixels from a separate cartridge asset, in ordinary 8x8 tile order, with the
map's own palette.

Putting the panel on `WorldMapSource` would not have been a port. It would
have meant writing a tile-graphics renderer for the terrain view, and the
result would have been a different picture — the overworld as the game draws
it when you sail, not the drawn map the map screen shows. So the answer to
"does it genuinely provide the rows and geometry" is **no**, plainly.

What was worth sharing is the **composer**, and that turned out to be most of
the value the brief expected from route (a):

- `shared_game/map_panel.h` has the compose loop, the published snapshot, the
  PNG dump, the marker disc, the viewport rectangle and the JNI entry point.
  Nothing in it knows either game's dimensions: the map's size, row stride,
  palette, integer scale and the console's own window arrive in a
  `gsr::map_panel::View`.
- `The Lost Age/src/tla_map_panel.h` and `The Broken Seal/src/tbs_map_panel.h`
  are each a map source, a marker projection and one `publish_from_bus()`.
- Each game keeps its own flat-map reader, because the two constructions
  really are different (§2) and generalising one reader over both would have
  been a worse lie than two readers.

The move is its own commit (28ff7ff) and The Lost Age's panel is byte-identical
across it, which is what makes it reviewable apart from the behaviour change.

## 2. What TBS's map screen actually is

Measured from `work/states/tbs.state6` (`GBARECOMP_MEM_DUMP`) and a
`GBARECOMP_WINDOW_SHOT` readback of the same frame.

The **registers** are the R-map's, as the sweep said: `DISPCNT 0x1340`, mode 0,
BG1 on in 256 colours, BG2/BG3 off, no window, `EWRAM+0x408 == 2`.

The **geometry is not**:

| | The Lost Age | The Broken Seal |
|---|---|---|
| map | 512 x 384 | **240 x 160** |
| BG1CNT | `0x8682` (256x512) | `0x0682` (**256x256**) |
| BG1HOFS/VOFS | the window's origin, clamped to 272 / 224 | **0 / 0, always** |
| BG1 tilemap | fixed 32x24 grid, graphics rewritten to scroll | contiguous 30x20 block, tiles **0x1A8..0x3FF** |
| staged in | ring at EWRAM 0x02010000, 24 slots of 0x1000 | one buffer at EWRAM 0x02010000, 20 rows of **0x780** |
| cartridge | file 0x24 of the table at 0x08680000, 48 packed rows | **asset 27** of the table at **0x08320000**, one packed picture |

Row *r* of the tilemap is tiles `0x1A8 + 30r .. 0x1A8 + 30r + 29`, and row 19
ends at exactly tile `0x3FF`: 600 tiles, 240x160 pixels, the whole screen and
nothing past it. **So the console shows the entire map.** There is no scroll
and nothing for the game to rewrite.

That takes away the panel's original argument — "the GBA can only show
256x192 of a 512x384 map" — and leaves the other one standing: the panel shows
the map on **every other screen**, in a town, a dungeon, a shop, a battle, a
menu, with the party on it. The GBA still cannot do that. It also means the
viewport rectangle is pointless here, so the composer draws it only when the
console's window is smaller than the map; in TBS it is the map, and a
rectangle around the whole panel is a border, not information.

### Finding the asset

Two scans that did not work, because they assumed TLA's shape: unpacking each
of the 975 table entries whole, and treating each as a row-offset table with
separately packed rows. The table at `0x08320000` is also not uniform —
entries 0..18 are page-aligned bank pointers and the table's own address, real
assets start at 19, and 271 entries begin with a byte `gsr::rom_unpack` does
not accept, so "unpack every asset" is not a way to enumerate this cartridge.

What worked was going at it from the data. The EWRAM buffer is the picture, so
a small C brute-forcer walked every ROM offset, ran both of `rom_unpack`'s
formats with a 0x9600 cap, and looked for row 1 of the buffer in the output.
**One hit**, in 0.05 s: `ROM 0x083372C4`, type 0, output exactly 38400 bytes,
with the needle at output + 0x780 — the whole picture, same tiled layout, from
offset 0. `0x083372C4` is asset 27 (`0x08337104`) **+ 0x1C0**.

It reproduces the savestate's buffer byte for byte except for 826 bytes at the
front of row 0, which the game has reused by the time the frame is captured —
which is itself the argument for reading the cartridge rather than that buffer.

### The palette: the same answer as The Lost Age's, for the same reason

`0x1C0` is 448 bytes, which is **224 BGR555 colours**, and they are what sits
in front of the stream. Against the live BG palette of the map-screen
savestate: **223 of 224 equal, byte for byte.** The exception is entry 0,
where the cartridge holds `0x42DD` and the live palette holds `0x0000`.

That is not a discrepancy, it is the hardware: on a 256-colour background
index 0 is transparent, BG2 and BG3 are off on this screen, and the backdrop
is palette entry 0, which the game leaves at 0. So `map_palette()` forces
entry 0 to black rather than using the cartridge's colour for it, and the
panel shows what the screen shows. Exactly one pixel of the measured map uses
index 0.

Against the live frame, every one of the 38 399 non-index-0 pixels agrees, up
to a one-unit-per-channel difference: the panel converts BGR555 as
`round(c * 255 / 31)` (what `tla_flat_map.h` documents and measured) while the
host renderer uses `(v << 3) | (v >> 2)`. Left alone — changing it would move
The Lost Age's panel, and the panel is self-consistent and verified against
the cartridge.

**No new ROM address.** `0x08320000` is already in
`The Broken Seal/src/rom_addresses.inc` — `custom_battle_tbs.cpp` names it as
the asset table — so `GS_ROM(0x08320000u)` resolves for every revision the
table covers and nothing had to be hand-maintained in
`config/<rev>/address-overrides.toml`. That was the brief's main stated risk
and it did not materialise.

`0x1C0` itself is validated, not written down as a fact: `find_stream()`
accepts it only if it unpacks to exactly 0x9600 bytes, and otherwise looks for
the even offset that does, requiring at least 224 colours in front of it. A
revision that moved the colours still works; one whose asset 27 is not this
picture yields no map rather than garbage.

## 3. The marker

Same trap as The Lost Age, same shape, avoided the same way — and it is worth
recording that **TBS's cursor sprite is tile 264 too**, the same tile number.
The 16x16 priority-1 sprite on the map screen is the cursor the player steers;
the two 8x8 priority-1 sprites beside it are fixed world icons.

The regression test the 2026-11-29 correction asked for, run here before
anything was believed:

| frames holding RIGHT on the map screen | cursor sprite | party words | panel marker |
|---|---|---|---|
| 5 | (87, 56) | (5680, 1226) | (83, 56) |
| 60 | (230, 56) | (5680, 1226) | (83, 56) |
| 180 | (230, 56) | (5680, 1226) | (83, 56) |
| 420 | (230, 56) | (5680, 1226) | (83, 56) |

The cursor runs to its clamp at map x 230 and the party never moves. It is the
cursor.

### The party's own position

By differential search, as in TLA: dump all of EWRAM and IWRAM at four frames
while holding one direction and keep the halfwords that move monotonically.

| what | address | copies |
|---|---|---|
| world x | **0x02030CDA** | 0x02030DAE, 0x020322AE, IWRAM 0x030020E6 |
| world y | **0x02030CE2** | 0x02030DB6, 0x020322B6, IWRAM 0x030020EA |

x and y are **8 bytes apart**, the same spacing TLA's pair has, in the same
`0x0203 0Dxx`/`0Cxx` neighbourhood. The discriminator: holding nothing moves
neither (so they are coordinates, not timers), holding DOWN moves y while x
stands still, holding LEFT moves x back until it hits a coast. Holding RIGHT
moves **both** — which is this game, not an error: its overworld is an affine
scene the camera turns in, so screen-right is not world +x.

Off the world map the words are reused and a town reads 0, so the map number
at EWRAM `0x408` has to agree first — `2` on the world map, `5` in the town
savestate. Same arrangement as TLA's `0x428`.

These are game-structure RAM offsets, so they are **not** put through
`gs::ram()`. That maps feature-owned slots for the German revision and *aborts*
on an address it does not list, so wrapping them would turn "the marker is
missing on one revision" into "the game stops on one revision". The
projection's own bounds check is the graceful failure instead: a revision that
moved these words reads nonsense, the nonsense falls outside 240x160, and no
marker is drawn. (TBS's `world_map_source.h` uses `gs::ram()` for an IWRAM
pointer slot, which is a feature slot and is listed; this is not the same kind
of address.)

### The projection, and a rig TLA did not have

    map x = round((world x - 4258) / (256 / 15))      # 17.0666...
    map y = round((world y + 218) / (256 / 10))       # 25.6

Worst residual **0.508 px in both axes**, over **152 anchors** — 121 distinct
world x and 31 distinct world y — covering **map x 8..215 and y 25..154**,
nearly the whole map. TLA's 28 anchors covered a few per cent of Weyard and
its note says so; this one does not need that caveat.

The two scales are not independent, as in TLA. Fitting them freely gave a
ratio of **1.5045**; pinning it at exactly **3/2** cost 0.0009 px of worst
residual and drove the x scale to exactly **256/15**. 240/160 is 3/2, so **the
map is a 240x160 rendering of a square piece of world** — the same fact TLA's
4/3 says about its 512x384. Two games, two aspect ratios, same construction.

The coverage comes from a rig worth reusing. The party cannot walk far in this
save — 1800 frames of RIGHT ends on the same coast as 600 — and random
encounters end a long walk anyway (`EncounterRate=2` in `game_options.ini`
turns them off; `WalkThroughWalls=1` plus `GSR_DEVELOPER_SESSION=1` does not
help, because that cheat is on the *field* walking routine and the overworld
is not a field map). So:

1. **The savestate is uncompressed and EWRAM starts at byte 0xFC.** Found by
   searching the state file for a window of the memory dump: one occurrence.
2. Write the position into all three EWRAM copies in a *copy* of
   `tbs.state1`, load it, press R under `GBARECOMP_INPUT_REPLAY` (R is
   `0x2FF` and it does open the map screen from a script — unlike the intro
   prompt, this screen takes injected input), and dump memory 70 frames later.
3. Read the cursor sprite out of OAM and the position out of EWRAM: one
   anchor, anywhere in the world, in about a second.

A 13x13 grid gave 169 samples. The honest part:

**The game clamps a written position to the world's own extent** — x down to
8208, y up from 120 to 136 — and **25 of the 169 came back clamped**,
reporting a position the game had chosen rather than the one asked for.
Including them put the worst residual at **0.84 px** and made *both* a round
and a floor model infeasible over any scale; that looked for a while like the
projection being non-linear or two-stage. Dropping the samples whose position
the game had changed under us brought the worst residual to **0.508 px** at
once, which is the bound a correct round model has. So: **check that a patched
position survived before trusting the anchor.** The 0.5 is also the witness's
own precision rather than a model error — exactly 2 of the 37 ordinary walking
anchors disagree with the cursor by one pixel, and both sit on a rounding
boundary.

A fine sweep (step 2 over 200 world units) gave a local scale of 17.0 against
the global 17.0667, which is not a contradiction: localising 11 plateau
boundaries to ±1 over a 170-unit window cannot distinguish them. The wide grid
is the authoritative one.

## 4. The panel's size became a runtime value

TLA's map is 512x384 at 2x, so 1024x768. TBS's is 240x160, and 2x would be
480x320 on a 1240x1080 screen — the Android side doing all the magnifying,
against the design doc's "integer scale and nearest sampling only". **Scale 5**
gives 1200x800, so the panel's own scale to the screen is 1.03x.

Two consequences:

- `ThorPanelBridge.width()/height()` were constants and could not stay so. A
  second native method, `nativeSize()`, reports `(width << 16) | height`;
  Java caches the first positive answer and falls back to 1024x768 while the
  engine has not answered. **`nativeFetch`'s name and signature are
  untouched** — Java binds it by name and README §2.3 explains why that
  binding is fragile. `RegisterNatives` now registers two methods instead of
  one. The fallback is deliberately *not* latched on
  `UnsatisfiedLinkError`: the panel starts polling before the engine library
  is loaded, and latching there would pin 1024x768 and TBS's panel would never
  be read at all.
- `ThorPanel`'s bitmap is re-made when the size changes, since the first real
  answer can arrive after the first bitmap.

The JNI gate `TLA_MAP_PANEL_JNI` is now `GSR_MAP_PANEL_JNI`, defined in
`tla_rewind.cpp` for TLA and `runner_main.cpp` for TBS — one translation unit
per engine, as before. TBS's panel hangs off `golden_sun_present_override()`,
which is TBS's equivalent of the seam README §2.1 explains: the one place that
runs every presented frame whatever the renderer is doing.

## 5. Verified

All on the desktop build; §6 has the device. The Lost Age, before and after,
`GSR_MAP_PANEL` with `--window --frames 90`:

| savestate | SHA-1 before | after |
|---|---|---|
| `tla.state1` field | `a614317c…` | **identical** |
| `tla.state7` map screen | `8bef0085…` | **identical** |

The Broken Seal:

| run | result |
|---|---|
| **cold boot, map never opened** | 240x160 at 5x published; **all 960 000 panel pixels equal the cartridge picture coloured by the cartridge palette** |
| `tbs.state3` town | **byte-identical to cold boot** — the colours need no calibration visit |
| `tbs.state6` map screen | marker at map **(83, 56)**, exactly where the screen's own cursor sprite sits; differs from the cold-boot panel in **197 pixels, every one inside the marker's 8-px rim** |

Walking the overworld with the map screen never opened:

| held | world -> map |
|---|---|
| RIGHT | (5680,1226)→(83,56) … (5744,1271)→(87,58) |
| DOWN | (5680,1226)→(83,56) … (5675,1311)→(83,60) |
| LEFT | (5679,1226)→(83,56) … (5654,1227)→(82,56) |
| nothing | (83,56) four times |

And the cursor table in §3: steering the in-game map cursor does not move the
marker. Both halves of the brief's TBS condition hold on the desktop.

Both documented full builds pass, checked by grepping the logs rather than
reading a piped exit code (README §8): `work/tmp/build-tla.sh`, and
`The Broken Seal/scripts/gs_build.sh` with an **absolute** `--rom` — the
relative form in README §3 fails, because that script `cd`s into the game
directory before parsing its arguments and then reports the mismatch as
"Supply --rom with your USA/Europe ROM". README §3 now says so. The Broken
Seal's was a clean 677-object build in `build/gs-linux`.

## 6. On the Thor

The device turned up partway through, so this section is results rather than a
list of things to do. Device b063d8b9, APK installed and the engine symlinks
re-pointed (README §4), both games rebuilt on the phone.

**The Broken Seal's panel works.** `libgs_engine.so` has never carried the
panel before, so this is the JNI registration path running for the first time:

```
on_map=0 rows=38400 rom=10109207
published generation=1 rom_palette=1 party=0,0(0)
```

`rows=38400` is the whole 240x160 picture and `rom_palette=1` is the cartridge
palette, and the map was on the bottom screen **while the game sat on its title
screen** — no save loaded, no button pressed, the map never opened. That is the
cold-boot condition, on the device.

**The marker tracks, and the cursor does not move it.** The owner's "Isaac —
World Map" save loads at map **(83, 56)** — the same pixel the desktop
savestate gives, which is a pleasing coincidence and a free cross-check. Then:

| | marker |
|---|---|
| save loaded | (83, 56) |
| after walking DOWN | (83, 60) |
| after walking RIGHT | (86, 62) |
| map screen opened (`on_map=1`) | (86, 62) |
| **cursor steered RIGHT x12** | **(86, 62)** |
| map closed (`on_map=0`) | (86, 62) |

The screenshots make the last row the whole point: the game's own pointer ends
up on the far east coast, labelled "Present location.", while the red disc on
the bottom panel stays in the west where the party actually is. RIGHT moving
both axes is the affine overworld, as on the desktop.

**The Lost Age has not regressed**, through the changed bridge: `rows=196608`,
`rom=19524427` (the figure 2026-11-29-map-palette.md recorded), `rom_palette=1`,
Weyard on the panel at 4:3.

**`nativeSize()` reaches Java**, which the two panels prove between them
without needing a log line: The Broken Seal's fills the width with ~126 px of
background above and below (1200x800, 3:2) and The Lost Age's with ~75 px
(1024x768, 4:3). A wrong size would have left the panel in its waiting state,
because `nativeFetch` refuses a short array.

**The cost is nothing measurable.** `publish_from_bus()` runs 60 times a second
on the device with the 1200x800 panel — a full frame rate — which also answers
the question this note opened about pushing 22% more pixels through JNI.

### The log line that was never wrong

2026-11-29-map-palette.md left an open question: on the Thor, `published
generation=` advanced by only **6** between log lines a second apart, where 60
calls a second "should" give +60, and it wondered whether the engine being a
plug-in had given the header two copies of its statics.

It had not. The device gives exactly +6 per log line, every line, for both
games — and that is correct. `publish()` returns early on nine calls in ten
(`calls % 10`, the compose throttle), and the generation only moves past that
return. 60 presented frames a second, 6 composes. The desktop cross-check in
that note measured the PNG dump's index, which is keyed on `calls / 60` — a
**call** rate, not a compose rate — so the two numbers were always consistent
and were being compared as though they were not. Nothing to fix; one open
question closed.

### What the device did find

Not in the panel — in logcat. The launcher process was filling the log with
`No implementation found for ThorPanelBridge.nativeSize`, at **3580 throws
against nativeFetch's 1794**, exactly 2:1. `width()` and `height()` each asked
`size()`, and `size()` retried on every call; the launcher and session
processes never load an engine and poll for as long as the app is up. Before
this work there was one throw per poll in total, so I had tripled it.

Fixed (6317141): the poll asks once and splits the packed value, and `size()`
backs off a second after a failed ask. It is still never latched — that would
pin The Lost Age's size and The Broken Seal's panel would never be read.
After: **12 throws in 12 s against nativeFetch's 118**, 1 Hz against the poll's
10 Hz. Both games re-verified on the repackaged APK.

The lesson is the one worth keeping: **the panel looked perfect in both games
while this was happening.** It was only visible in a log nobody had to read.

### Still not answered

- Whether anything in the panel costs battery over a long session. Nothing
  here ran for more than a few minutes.
- The panel view still scales and filters the bitmap on the Android side
  rather than blitting it, noted at the end of 2026-11-29-map-palette.md and
  untouched here.

## 7. Parity: what differs between the two games, and why

Asked after the fact: are both games doing this the same way, with the same
features, and is every difference forced? Audited file by file.

**The same, and verifiably so.** The two `publish_from_bus()` bodies are line
for line identical bar the reader they name. Same throttle, same ~1 Hz log,
same F1 switch read, same bus guards, same cartridge-palette-with-live-
fallback, same hold-the-last-position marker, same `View` fill, same compose,
same JNI. One call site each, from each game's present hook; one translation
unit each emitting the JNI entry point; the dump switch in the same place in
each game's F1 Game page.

**Forced differences**, each with the technical reason:

| difference | why it cannot be the same |
|---|---|
| 512x384 vs 240x160 map | the cartridges' maps are those sizes |
| scale 2 vs 5 | **not** a difference any more: one shared rule, "largest whole scale that fits 1240x1080", which gives 2 and 5 |
| ring of 48 packed rows vs one packed picture | The Lost Age scrolls its map by rewriting tile graphics; The Broken Seal's fits the screen and never scrolls |
| viewport rectangle drawn vs not | the composer draws it when the console's window is smaller than the map. It always is in The Lost Age and never is in The Broken Seal |
| world map number 2 or 3 vs 2 | The Lost Age's credits flyover is a second number over the same world (`kTlaCreditsWorldMapNumber`); The Broken Seal has no second |
| different marker origin and scale | different worlds. Both are `round((world - origin) / scale)` with the ratio pinned to the map's aspect, 4/3 and 3/2 |
| palette entry 0 forced to black in The Broken Seal only | its map uses index 0, which a 256-colour background treats as transparent; The Lost Age's never does, and changing it there would move a verified panel for nothing |

**A shared limit, equal in both.** Each game's map is identified by a number in
the cartridge's own table -- file `0x24` for The Lost Age, asset `27` for The
Broken Seal -- so a revision that renumbered assets would show a different
picture rather than none. The Lost Age additionally has a second map file
(`0x23`, selected by EWRAM `0x0202A640`) that its panel does not follow; The
Broken Seal has no counterpart, so there is nothing for it to ignore. Neither
is worse off than the other.

## 8. What did not port

- **`gbarecomp::WorldMapSource`** — §1. It is the affine overworld, not the
  flat map.
- **`tla_flat_map.h`** — the ring, the 24 slots, the row-offset table, the
  per-row unpack, `past_table()`, `is_trusted()` and the scroll clamp all
  describe a scrolling 512x384 map assembled from 48 packed rows. TBS has one
  packed picture and no scroll. The *palette* idea ported exactly, and that
  was the half worth having.
- **The viewport rectangle.** Nothing to outline.
- **TLA's `tla_world_map()` map-number test.** TBS's map number lives at
  EWRAM `0x408` rather than `0x428`, and the world map is the single value 2
  rather than a set, so `tbs_flat_map.h` tests it directly.
- **`GBARECOMP_FRAMEDUMP_DIR` for the panel.** `--frames` without `--window`
  is headless and the present hook does not run, so the panel publishes
  nothing; `--window --frames N` is what works, for both games. (TLA's
  framedump quirk from `2026-12-01-tbs-layers.md` §4 is unrelated and
  unchanged.)
