# GSRecomp-Thor

A fork of [Shmargus/GSRecomp](https://github.com/Shmargus/GSRecomp) with one
goal: **dual-screen Golden Sun on the AYN Thor, as an Android build.**

The Thor has two internal displays — 1920x1080 on top, 1240x1080 below. The
aim is the arrangement DS and 3DS players expect: the game on the top screen,
and maps, menus, gear and status on the bottom one.

**Android is the only target.** Desktop Linux builds exist here purely as a
research instrument: the engine toggles this work depends on
(`GBARECOMP_HIDE_BG`, `GBARECOMP_HIDE_OBJ_PRIO`, `GSR_LAYER_REPORT`,
`GSR_OAM_REPORT`, `GSR_MAP_PANEL`) are not in any shipped APK, so questions
like "which BG layer owns the menu?" can only be answered on a build we can
patch. Nothing ships for Windows, Linux or the Steam Deck from this fork.

## What is here

| path | what |
|---|---|
| `thor/notes/` | measurements and design, with the method for re-running them |
| `thor/paneltest/` | minimal APK proving a `Presentation` can own the bottom panel |
| `The Lost Age/src/tla_map_panel.h` | the bottom-screen map panel composer |
| `The Broken Seal/scripts/gs_build.sh` | Linux build for The Broken Seal (upstream ships none) |
| `engine/src/gba/gba_ppu.{h,cpp}` | per-BG and per-sprite-priority suppression |
| `engine/src/runtime/runtime.cpp` | layer/OAM reporting, and a stale-framebuffer fix |

## Findings so far

- **The menu is BG0 alone** (93% of the frame); hiding it reveals the live
  field still rendering underneath. **The R-button map is BG1 alone** (98.6%).
  **Battle UI is BG0** with the battlers on sprites.
- **Sprite priority 0 is the interface** in all six scenes measured; 1-3 are
  world content. So one switch hides the sprite-drawn UI.
- **The flat world map is 512x384 but the console shows only 256x192 of it.**
  The bottom screen can show the whole thing at once, which the GBA cannot.
  That is the first feature.
- A `Presentation` holds display 1 at full resolution while the game runs on
  display 0 — verified on LineageOS 24 (Android 17).

## No game data in this repository

No ROM, no savestate, no translated game code, and **no screenshots or frame
captures** — those are Nintendo's artwork. Measurements are recorded as
numbers and addresses, never as extracted content. You supply your own
legally obtained ROM, exactly as upstream requires.

`/work/` is gitignored and is where all of that lives locally.

## Credit

Everything that makes this possible is upstream's: the static recompiler, the
engine, and the reverse engineering behind `tla_flat_map.h`, which already
reconstructs the whole world map host-side. This fork adds a second screen.
