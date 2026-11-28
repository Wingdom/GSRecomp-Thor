# TLA layer registers per scene — 2026-11-27

Method: load savestate, capture one frame, dump DISPCNT + BGCNT0..3 at the
captured frame (`GSR_LAYER_REPORT=1`, patch in runtime.cpp beside the
framedump write). Registers come from the savestate, so they are the scene's
real hardware configuration.

**GBA mode semantics matter when reading this.** Only some layers exist per
mode, regardless of their DISPCNT enable bit:
- mode 0: BG0-3 all regular (text) layers
- mode 1: BG0, BG1 regular; BG2 affine; BG3 unavailable
- mode 2: BG2, BG3 affine; BG0, BG1 unavailable

So a layer showing "ON" in mode 2 (BG0/BG1) is a stale register bit, not a
rendering layer.

| scene         | mode | effective layers        | notes |
|---------------|------|-------------------------|-------|
| field         | 2    | BG2, BG3 (affine)       | BG2 cb3/sb10, BG3 cb2/sb8, both size 2 |
| menu          | 0    | BG0, BG1, BG2, BG3      | BG1 is 256-colour; BG2/BG3 prio 3 |
| shop          | 0    | BG0, BG1, BG2, BG3      | all four distinct charbase/screenbase |
| battle        | 1    | BG0, BG1 + BG2 (affine) | ONLY scene using hardware windows (win0+win1) |
| world map (L) | 2    | BG2, BG3 (affine)       | same config as field |
| overworld map (R) | 0 | BG0, BG1 only           | BG2+BG3 disabled — cleanest scene in the set |

## Conclusions

- **The R-button overworld map is the best GS Tier 1/3 candidate.** Only BG0
  and BG1 are live, so its content is isolated on very few layers.
- **Battle is the hardest.** Mode 1 plus both hardware windows means the UI is
  clipped by window registers, not just layered — relocating it is Tier 4 and
  then some.
- **Menus and shops use all four layers**, so attributing the menu graphics to
  one layer needs content inspection, not register inspection.
- Field and the L-button world map share a configuration; the engine's
  existing `WorldMapSource` already reconstructs that map host-side.

## Open

Registers give layer *configuration*, not which pixels each layer owns. To
attribute content, dump each layer's tilemap/VRAM per scene.

The `GBARECOMP_HIDE_BG` subtraction method does NOT work: flags are set and
`hide_bg_layer()` is consulted, but output pixels never change. Suspect the
dumped `live_fb` comes from `ppu.latched_framebuffer()` (runtime.cpp:3325)
rather than the live `ppu.render()` path (runtime.cpp:3349). Unresolved.

---

# Layer attribution by subtraction — 2026-11-28 (on 0.9.2)

The `GBARECOMP_HIDE_BG` failure is **solved**. `present_first` in runtime.cpp
serves `ppu.latched_framebuffer()` whenever a latch exists and the view has
not changed. A savestate restores that latch, and a static scene never dirties
it, so every capture was the picture saved into the state — composed long
before any hide flag existed. Fix: bypass the latch while hiding is requested
(5 lines, read once, no effect when unset).

**Method caveat that bit once:** the baseline must bypass the latch too, or it
compares a cached frame against live renders. Pass a non-empty value with no
0-3 digit (`GBARECOMP_HIDE_BG=off`) — hides nothing, forces a live render.
The contaminated run showed 84%+ on BG0/BG1 in mode-2 scenes, where those
layers do not exist; the corrected run reads 0.0%, which validates the method.

| scene         | BG0   | BG1   | BG2   | BG3   |
|---------------|-------|-------|-------|-------|
| field         |  0.0% |  0.0% | 12.9% | 86.4% |
| menu          | 93.0% |  0.1% |  0.0% |  0.0% |
| shop          | 53.2% |  4.3% |  4.9% | 18.4% |
| battle        | 12.6% |  0.0% |  0.0% |  0.0% |
| world map (L) |  0.0% |  0.0% | 27.1% | 71.6% |
| overworld map |  0.0% | 98.6% |  0.0% |  0.0% |

## What the frames show

- **Menu: BG0 alone.** Hiding it removes every window, panel and text — and
  reveals the **live field still rendering underneath**. Character portraits
  and item icons remain, because they are sprites (OBJ), not BG.
- **Battle: BG0 alone**, carrying the HP/PP bar and the message window. The
  battlers are sprites and are untouched. 12.6% because this battle's backdrop
  is already black.
- **Overworld map (R): BG1 alone**, matching `tla_flat_map.h`'s documented
  32x24 BG1 tile grid.
- **Shop: genuinely spread** (BG0 53%, BG3 18%, BG1/BG2 ~5% each). The only
  measured scene where no single layer owns the UI.
- **Field / world map:** BG3 is the terrain, BG2 an overlay. These layers are
  the game world, not UI — nothing to relocate.

## Correction to an earlier conclusion

I previously argued that relocating a full-screen menu was hard partly because
hiding it "leaves a blank top screen". That is **wrong**: the game keeps
rendering the field behind the menu, so hiding BG0 gives a live world view,
which is exactly the DS/3DS arrangement we want. The remaining GS Tier 4
difficulty is **input only** — the game still believes its menu is on screen
and still takes D-pad/A input for it.

## Consequence for the tiers

- Menu, battle UI and the R-button map are each isolated on ONE layer with
  nothing sharing it. That is the precondition GS Tier 3 needs.
- Suppressing the leftover OBJ sprites (menu portraits/icons) has no
  equivalent flag yet; it would be the same shape of change as `g_hide_bgN`.
- Shop stays Tier 1/2 until someone attributes its four layers properly.

---

# OBJ suppression — 2026-11-28

Added `g_hide_obj`, mirroring `g_hide_bg0..3`:

- declared in `gba_ppu.h` beside the BG flags, same contract (presentational
  only, session-only, guest memory and DISPCNT untouched)
- defined in `gba_ppu.cpp`, seeded from `GBARECOMP_HIDE_OBJ` through the
  house `gbarecomp::env_flag` helper (so "", "0", "false", "off", "no" are off)
- gates **both** OBJ render sites (`dispcnt & 0x1000u`), one per renderer,
  matching how `hide_bg_layer` is consulted from both
- the `[hide-bg]` diagnostic now reports `obj=` as well
- the runtime.cpp latch bypass also triggers on `GBARECOMP_HIDE_OBJ`, or
  setting it alone would hit the stale-latch bug again

## Result

`GBARECOMP_HIDE_BG=0 GBARECOMP_HIDE_OBJ=1` on the menu savestate removes the
**entire** in-game menu from the top screen — windows, text, portraits and
item icons — leaving the live field rendering underneath. That is the exact
top-screen state GS Tier 3 wants for the menu.

## Limitation (measured, not assumed)

`g_hide_obj` is all-or-nothing. On the field savestate with no BG hidden,
enabling it also removes the player character and NPCs. So it suppresses the
menu's sprites and the world's sprites alike.

For a shipping GS Tier 3 menu this is not sufficient; it needs selective
suppression. Candidates to investigate, in rough order of promise:
- sprite priority (menu sprites likely sit at a different priority to field
  sprites, since they draw over BG0's windows)
- OAM index ranges the menu uses while open
- palette bank

As a measurement tool and as the matching half of the BG flags, the global
toggle is correct and is what belongs in the engine.

---

# Sprite priority as a selective-suppression key — 2026-11-28

Added `GSR_OAM_REPORT`: a per-frame census of OAM (128 entries at 0x07000000)
grouped by priority (attr2 bits 10..11) and palette bank (bits 12..15).

**Method note:** an enabled OAM entry says nothing. The game *parks* unused
sprites off-screen rather than disabling them — the field frame has 126
entries sitting at exactly (192,192). Only entries landing inside 240x160
count; the first census reported `visible=128` for every scene and was useless.

| scene  | on screen | priority 0        | priority 2        |
|--------|-----------|-------------------|-------------------|
| field  | 2         | -                 | 2 (the player)    |
| menu   | 8         | 8 (portraits+icons) | -               |
| battle | 5         | 1 (cursor)        | 4 (the battlers)  |

**Priority 0 is the interface; priority 2 is the world.** That is the clean
discriminator selective suppression needed.

## Implemented

`g_hide_obj_prio`, a bitmask (bit N suppresses priority N), driven by
`GBARECOMP_HIDE_OBJ_PRIO` with the same digit-list convention as
`GBARECOMP_HIDE_BG`. Gates both sprite loops immediately after attr2 is read.
`g_hide_obj` (every sprite) is unchanged and independent. The runtime.cpp
latch bypass covers the new variable too.

## Verified

- `HIDE_OBJ_PRIO=0` on the field is **byte-identical to baseline** — nothing
  to suppress, exactly as the census predicts.
- `HIDE_OBJ_PRIO=2` on the field produces the **same hash as hiding all
  sprites** — the player was the only thing on screen.
- `HIDE_BG=0 HIDE_OBJ_PRIO=0` in battle removes the HP/PP bar, the message
  window and the cursor, leaving all four battlers intact. That is the GS
  Tier 3 battle top-screen state.

## Caveats

- Measured on three scenes of The Lost Age only. Shop and the two map screens
  are unmeasured, and The Broken Seal is entirely unmeasured; the priority
  convention may not hold everywhere.
- In the menu, the player sprite is absent from OAM altogether, so the earlier
  "global OBJ hiding also removes the player" limitation does NOT apply to the
  menu scene — only to the field.

---

# Shop and map screens — 2026-11-28

Completing the OAM census across all six scenes, with the changed-pixel
region for each priority group.

| scene         | prio 0            | prio 1          | prio 2          | prio 3        |
|---------------|-------------------|-----------------|-----------------|---------------|
| field         | -                 | -               | player (2)      | -             |
| menu          | portraits+icons(8)| -               | -               | -             |
| shop          | UI (26)           | -               | actor (4)       | shelf deco (4)|
| battle        | cursor (1)        | -               | battlers (4)    | -             |
| world map (L) | -                 | -               | player/ship (3) | -             |
| overworld map | label (8)         | player mark (3) | -               | -             |

Regions (240x160 frame):
- shop  prio0 13.05% x[0..209] y[4..133] - dialogue, price, coins, item row
- shop  prio2  0.90% x[64..79] y[33..62] - the character in the shop
- shop  prio3  0.80% x[67..192] y[24..63] - shelf display behind him
- map R prio0  0.93% x[125..227] y[77..85] - location label (one text strip)
- map R prio1  0.49% x[103..121] y[74..96] - the player marker

## Conclusion

**Priority 0 is the interface in every one of the six scenes measured, and
nothing else ever occupies it.** Priorities 1-3 are world content: map
markers, actors, scenery. So `GBARECOMP_HIDE_OBJ_PRIO=0` is a general
"hide the sprite-drawn UI" switch for The Lost Age, not a per-scene trick.

## Useful for the map panel

The R-map player marker is **priority-1 sprites at x[103..121] y[74..96]**.
Their OAM x/y give the player's position on the map directly, which is the
marker source the panel design needed (work/notes/2026-11-27-map-panel-design.md
listed it as required but unsourced). The location label is priority 0, so
it is reproducible on the panel and suppressible up top.

The L-map screen has no UI sprites at all - only the player/ship at
priority 2.

Still unmeasured: The Broken Seal, entirely.

---

# The Broken Seal now builds on Linux — 2026-11-28

Upstream ships no Linux path for TBS (only `scripts/gs.ps1`, PowerShell).
Two separate gaps had to be worked around; `scripts/gs_build.sh` does both.

**1. The developer pipeline needs inputs we don't have.** `gs.ps1` is
regenerate -> recompile -> verify, and `config/local.json` demands a ROM, a
BIOS and a disassembly ELF. But *regenerate* exists only to rebuild
`config/usa/main.toml`, which is already committed (1.6 MB). Starting at
recompile needs the ROM alone.

**2. CMake has a circular dependency.** `CMakeLists.txt:269` is
`if(GSR_BUILD_LOCAL_RUNNER)` and wraps everything, including the
`gsr_builder` target — yet that same block refuses to configure until a
complete corpus exists, and `gsr_builder` is the only tool that generates the
synth, overlay and stamps corpora. Upstream never hits it because the corpus
is built on Windows first. Broken by compiling `gsr_builder` directly with
g++: `GSR_BUILDER_SOURCES` is eight files and needs no CMake.

`config/usa/game_code_plan.txt` (67 lines, read by `builder_main.cpp`) is the
authoritative corpus list — directory, TOML, symbol prefix and relocatable
origin:size for each. **Read it before anything else**; deriving these by
pattern-matching CMakeLists.txt gives the right directory names but the wrong
symbol prefixes (the plan says `gsr_func2d5c_`, not `transient_func2d5c_`).

## Result

`gsr_builder --generate-only` produced **144 corpora, 636 MB**, from the ROM
alone: main, 35 transients, **95 overlays**, 12 synth, stamps. Then
`GoldenSunRecomp` (5.8 MB) + `libGoldenSunGame.so` (203 MB), 677 targets,
zero errors. Verified running: title screen renders, 413 frames presented,
and `GSR_LAYER_REPORT` works on TBS too.

Correction: overlays were earlier thought to need the disassembly ELF
(`build_all_overlays.py` imports `parse_elf32_arm`). That is true only of the
*developer* regeneration path — the player builder reaches them another way,
as it must, since no player has an ELF.

## Caveats

- `scripts/gs_build.sh` sits in a gitignored directory (`/scripts/*` with an
  allowlist), exactly like the `tla_rom_revisions.py` bug we filed. It will
  not survive a fresh clone of our fork.
- `gs.ps1`'s recompile step carries gates checking that specific hook call
  sites appear in the generated shards. Those are NOT replicated here, so
  this is a working build, not a verified-to-upstream-standard one.
- TBS layer/OAM measurements have not been taken yet; only the build is done.
