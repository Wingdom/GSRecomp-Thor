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

## The single compose, measured

The grep above is structural, not behavioural, so the compose rate was
measured too. `GSR_MAP_PANEL` names each dump `panel_%06llu.png` keyed on
`calls / 60`, so the highest index times 60 is the number of `publish()`
calls.

On the map savestate (`tla.state7`), same binary:

| | result |
|---|---|
| `GSR_GPU_FIELD=0`, ~312 s | index reached 310 -> ~60 publishes/sec |
| `GSR_GPU_FIELD=1`, 20 s (`[gpu-field] on`) | index reached 19 -> ~60 publishes/sec |

Identical, and one per presented frame. With both call sites live this was
120/sec on the map screen with the GPU renderer on; the rate is now
independent of which renderer draws the top screen, which is the whole point
of `tla_rewind.cpp` being the seam.

Both runs' panels are **byte-identical** to the reference map panel, so the
removed call site was contributing nothing to the output.

The deleted block was also provably side-effect-free: it called only
`tla_flat_map::map_rows()` (an idempotent static cache that
`publish_from_bus` fills every frame anyway) and `is_trusted()`, which is
pure. Nothing the field renderer uses was lost.

Worth knowing: the launcher defaults `gpu_field` and `gpu_field_only` to
**true** (`launcher/session_environment.h`), so this path is opt-OUT in real
play, not opt-in. The duplicate compose was reaching players.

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
- **`timeout` does not propagate through `distrobox enter`.** `timeout 15
  ./TLARecomp ...` inside the container ran for five minutes until killed by
  hand. Start the binary in the background inside the container's own shell
  and `sleep N; kill -KILL $!` there, or let a `grep -m1` close the pipe and
  SIGPIPE it. Check for strays with `ps -eo pid,cmd | grep "[T]LARecomp"`
  afterwards; a stray holds the GPU and skews the next timing run.
- **Building the APK from a clean `git worktree` needs three gitignored
  things linked in from the main checkout**, or it fails one at a time:
  `The Lost Age/local` and `The Broken Seal/local` (the generated game code),
  `assets/cartridge_*.png` plus `assets/ic_launcher_foreground.png`, and
  `local/android/gsrecomp-sideload.keystore`. A fresh keystore builds fine and
  then fails at install with `INSTALL_FAILED_UPDATE_INCOMPATIBLE`; copy the
  main checkout's in and rebuild rather than uninstalling, which would take
  the owner's saves with it. The APK itself contains no ROM, so no ROM is
  needed for it.
- Comparing panels with a mask over the viewport rectangle and marker is the
  cheap way to ask "did the colours change?" without the rectangle's movement
  drowning the answer.

## Verified on the Thor

Device b063d8b9. APK built from a **clean worktree at this commit**, not from
the working tree: another session had in-progress engine edits
(`host_config_ui.cpp` was mid-edit and did not compile), and an APK off that
tree would have shipped half-finished work onto the owner's daily driver.

`adb logcat -s GSR_THOR_PANEL`, on the field, never having opened the map:

```
on_map=0 rows=196608 rom=19524427
published generation=... rom_palette=1 party=0,0(0)
```

`rom_palette=1` is the ROM path being taken, `on_map=0` the game not being on
the map screen, `rows=196608` the full 48 x 0x1000 map. The panel publishes
roughly 6 generations a second with the game on the field.

A screencap of display 4630946482288158084 confirms the pixels. The panel's
dominant colours against the two desktop references:

| region | device | correct (ROM palette) | wrong (live palette) |
|---|---|---|---|
| sea | (38, 17, 205) | (41, 16, 214) | (41, 181, 148) |
| sea, 2nd band | (38, 17, 198) | (41, 16, 206) | (255, 255, 255) |
| ice / snow | (204, 197, 243) | (206, 197, 247) | (230, 239, 247) |

The device matches the ROM palette within a few units per channel, and the
wrong palette's signature colours — the teal sea (41,181,148) and the large
flat white — do not appear on the panel at all. The few-unit drift and the
~82k distinct colours in the capture are the panel view scaling the bitmap
with filtering plus the compositor, not a palette difference.

So the DONE WHEN holds on the device as well: correct colours with no
calibration visit.

## One thing I got wrong

Commit a588f4b swept in three TEMPORARY RAM probes (`probe_scan`,
`probe_watch`, `probe_track`, gated on `GSR_POS_PROBE` / `GSR_POS_WATCH` /
`GSR_POS_TRACK`) that a **concurrent session** had just written into
`tla_map_panel.h` while hunting the live party address for the "player marker"
item. They are not mine and the commit message does not mention them. They are
env-gated and cannot change behaviour unless one of those variables is set, and
that session has since replaced them with `probe_dump`, so nothing is broken —
but the commit is untidy and the probes are still marked for removal once the
address is measured.

Not rewritten, deliberately: a588f4b is pushed and that session has committed
on top of it and is still working in this tree. Rewriting pushed history under
a live concurrent session would cost more than the untidiness.

Lesson for the next person: in this repo a second session may be editing the
**same files** you are. Re-read a file (or `git diff` it) immediately before
`git add`, and stage by explicit path, never `git add -A`.

## Still open, noticed while here

An **unresolved inconsistency in the device log**, worth one instrumented run
by whoever next owns the Android panel. `publish_from_bus` logs on every 60th
call (`seen++ % 60`). On the Thor those lines came 1.0 s apart, which implies
60 calls/sec — but `published generation=` advanced by only **6** between
consecutive lines. Every call that reaches the second log line has already
completed `publish()`, and `publish_snapshot` increments the generation
unconditionally, so 60 calls/sec should give +60. On the desktop the rate is
confirmed at ~60/sec independently (the PNG index above).

So either the panel is only composing at ~6 Hz on the device while the log
suggests 60 calls/sec, or `seen` and `snapshot_generation` are not the same
copies of those statics in that process (the engine is dlopen()ed as a
plug-in, so a second copy of an inline function's statics is not far-fetched
— and if the JNI fetch reads the other copy, the panel's refresh logic is
reading a counter nobody increments). I did not resolve this; it needs a log
line printing both counters side by side. It does not affect the palette,
which is verified by the pixels, not by the counters.

The panel view **scales and filters** the bitmap rather than blitting it 1:1,
and letterboxes it on the launcher's dark blue. The composed panel is already
exactly 1240x1080, so this is pure loss — the design doc's "integer scale and
nearest sampling only: this is pixel art and must not be filtered" is being
violated on the Android side, not in the compose. Worth a look when someone
is next in `ThorPanel.java`; it is a separate bug from this one and it does
not affect the palette.
