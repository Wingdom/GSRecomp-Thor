# The map panel's palette comes out of the cartridge — 2026-11-29

Tier 1, "Fix the map palette". Closes the roadmap item. Also removes the
duplicate panel compose on the map screen.

## The bug

`tla_map_panel::publish_from_bus()` coloured the map from the **live BG
palette** (`bus->pal_ptr()`). But the BG palette only holds the map's own
colours while the map view is actually on screen; on the field, in a dungeon,
in a shop it holds that scene's. So the bottom screen showed Weyard in
whatever palette the top screen happened to be using — wrong and washed out —
until the player opened the R-button map once, after which a cached copy made
it look right. A second screen that needs a calibration visit is not a second
screen.

## The fix

The map's colours are carried by the map file itself, next to its rows.

File 0x24's header is a row-offset table: word 0 is the table's end, then 48
row offsets. **Word 0 (0xC4) is also the start of a block of BGR555 colours
that runs to row 0's offset (0x2A4): 0x1E0 bytes = 240 colours.** Those 240
halfwords equal BG palette entries 0..239 byte for byte while the map is
displayed. No row of the map ever uses a palette index above 223, so the 240
are the whole of the map's colour.

File 0x23 (the alternate map, used when halfword EWRAM 0x0202A640 != 0) has
the same shape: 0x5C..0x23C, also 240 colours.

`tla_flat_map::map_palette()` reads that block and converts it the way the
graphics card does, `round(c * 255 / 31)`. Unpacked once per ROM and cached.

**No new ROM address.** The asset table is reached through `TLA_ROM(0x08680000)`
in `tla_rom::asset_offset`, exactly as `map_rows` already does, and the 0xC4
and 0x2A4 above are read out of the file's own header rather than written
down. So this holds for every revision `asset_offset` resolves, Reloaded
included. For this ROM (SHA-1 b500663220cb9bf56b9f8e8c0c544f1d6fa3a824) the
block lands at ROM 0x086B174C, but nothing in the code knows that.

The live palette stays as a fallback for a revision whose map file is shaped
differently (fewer than 224 colours in the block): worse colours beat no map.
The guard is deliberately "say nothing rather than paint the map wrong".

## Verified, desktop build

Three panel dumps, same binary, `GSR_MAP_PANEL` + `--load-state`:

| run | result |
|---|---|
| cold boot, no savestate, first published frame | — |
| `work/states/tla.state1` (field) | **byte-identical to cold boot** |
| `work/states/tla.state7` (R-button map) | identical except 3403 px |

Those 3403 differing pixels are **entirely** inside the viewport rectangle and
the party marker — 0 differing pixels outside them, by mask. The map itself is
coloured identically whether the game is on the field, on the map screen, or
has only just booted.

Two independent cross-checks:

1. **Against the ROM, in Python.** The field-state panel's map area uses 222
   distinct RGB triples. Decoding the 240 halfwords at file 0x24 + 0xC4 gives
   222 distinct triples. The two sets are *equal*: no panel colour comes from
   anywhere else, and no palette colour goes unused.
2. **Against the game's own output.** Temporarily forcing the old
   live-palette path (a throwaway `TLA_FORCE_LIVE_PAL` env gate, reverted)
   reproduced the bug — the field-state panel differed from the map-state
   panel in **774,923 of the map area's 786,432 pixels (98.5%)**, mean RGB
   (96,144,144) teal instead of (94,102,192) sea blue. And with that gate on,
   the *map-state* panel was byte-identical to the new ROM-palette panel. So
   the ROM block is not merely "different", it is exactly what the game uses.

That second check matters: without it, "field panel == map panel" would also
pass if the two palettes happened to be the same and the bug had never been
real.

## Duplicate compose removed

`tla_map_panel::publish()` had two call sites:

- `tla_field_draw.h` — the original, but it only runs on the opt-in
  `GSR_GPU_FIELD` path, only fires on the map screen, and passed
  `in.room_palette`, which is empty there.
- `tla_rewind.cpp`'s present hook — runs once per **presented** frame
  whatever renderer is in use.

On the map screen with the GPU field renderer on, the 1240x1080 panel was
composed twice per update. The `tla_field_draw.h` call site (and its
`tla_map_panel.h` include) is gone; `tla_rewind.cpp` is the correct seam
because it does not care which renderer is drawing the top screen.
`grep -rn "map_panel::publish" "The Lost Age/src/"` now finds exactly one
call.

While here, `publish()`'s last parameter was renamed `trusted` -> `on_map`.
It had stopped meaning `tla_flat_map::is_trusted()` — `publish_from_bus`
passes `is_map_screen()` — and it now gates only whether the viewport
rectangle is drawn, never whether the panel is published. Comment-only and
rename-only; all three dumps are byte-identical across the change.

## Method notes for the next person

- **Always grep the build log for `finished: exit code 0`.** A pipe through
  `tail` reports tail's status. This bit again here in a new way: a build
  whose compile and link both succeeded still exited 1 on the post-link
  "Developer build record" step, because another session edited the tree
  mid-build.
- `build.lock` in `build/tla-linux` is a real `flock`, and
  "A Linux build is already running" can mean a *concurrent session*, not a
  stale lock. `fuser -v` on the lock file names the holder.
- The panel is published every presented frame, so `GSR_MAP_PANEL` writes
  `panel_%06llu.png` keyed on `calls / 60` — roughly one per second, and a
  short run overwrites `panel_000000.png` repeatedly. Fine for a first-frame
  check; use the frame counter if you need a sequence.
- Comparing panels with a mask over the viewport rectangle and marker is the
  cheap way to ask "did the colours change?" without the rectangle's movement
  drowning the answer.

## Not done here

Device verification on the Thor was **not** performed. The working tree had
concurrent in-progress engine edits from another session (a layers settings
page: `host_config_ui.cpp` was mid-edit and did not compile), and an APK built
from it would have shipped that half-finished work onto the owner's daily
driver. The palette is a pure host-side computation with no Android-specific
path — it is the same `publish_from_bus` on both targets — so the desktop
evidence above carries. Worth a confirming screencap of display
4630946482288158084 on the next clean APK build.
