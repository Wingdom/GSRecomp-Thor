# Held sprites: the hero stays on the top screen under full-screen menus — 2026-12-08

With menus on the bottom screen, the top showed the field without the hero
(and NPCs) whenever a full-screen screen was open: Psynergy, Djinn, Item,
Status. The top now keeps the field's sprites as they were when the menu
opened. Both games, one shared change.

## 1. Why the hero vanished

The game takes the field's sprites away for those screens. TLA `tla.state1`,
OAM in view (`GBARECOMP_MEM_DUMP`, entries inside 240×160):

| | hero | shadow | menu |
|---|---|---|---|
| field | #0 32×32 tile 260 prio 2 | #1 16×8 tile 256 prio 2 | — |
| main menu (A) | #4, same | #5, same | 4 icons, prio 0 |
| Item / Djinn screen | gone | gone or moved | prio-0 graphics on tiles 260+ |

Hiding BG0 + priority 0 cannot bring back what the game removed; the hero's
OAM entries are gone and his tiles hold menu graphics.

## 2. The mechanism (engine, reusable)

`engine/src/gba/gba_ppu.{h,cpp}`:
- `gba::g_panel_hold_objects`: while set, the console compositor's sprite pass
  (and the OBJ window) reads a held copy of OAM, sprite tiles (VRAM 0x10000+)
  and the sprite palette; backgrounds stay live. Part of the latch's
  hide state, so a cached latch frame is never served across a change.
- `GbaPpu::hold_latched_objects()`: copy the latched frame's sprite state
  (the frame on screen). False with no latched frame.
- `render_latched_scene_showing()` (the bottom mirror) never reads the copy.

Only the console compositor honours it; that is the one drawing whenever a
`g_panel_hide_*` bit is set (the card stands down), so use it only together
with a hide.

## 3. Recipe for another screen

In `pregame_panel.h` `update()`, where `next_bg` / `next_obj` are decided:

```cpp
if (<screen whose own construction removes the field's sprites> && (want_bg | want_obj) != 0u)
    st.next_hold = gba::g_panel_hold_objects || ppu->hold_latched_objects();
```

`end_of_present()` applies `next_hold` with the masks and clears it, so the
copy is taken on the first frame the screen is recognised and served until
the frame it is no longer. Take the copy only while the sprites are still
there (here: the A menu always precedes the full-screen ones, and the field
is frozen under every menu). Today it is on for `Screen::FieldMenu`.

## 4. Verification (desktop, launcher env, panel up)

Traces `tla1_item.trace` (A at 7090, Right ×2, A at 7180) and
`tbs3_item.trace` (A at 13570, Right ×2, A at 13670), session scratch.
"Suppressed" = the game's frame with BG0 + priority 0 hidden, no panel (the
old top screen).

| | TLA (Item, world map) | TBS (Item, town) |
|---|---|---|
| A menu: top vs suppressed | 1480 px = FPS overlay only (3× shot) | 0 (and 0 vs no-menu field) |
| Item: top vs A-menu top | FPS overlay only | 864: game reuses BG tiles + live water (below) |
| Item: top vs suppressed (old) | hero + shadow back (2117 px, 3×) | hero + 2 NPCs back (880 px) |
| Item: menu px mirrored equal | 37330 / 37407 * | 38367 / 38377 * |

\* the rest is the bobbing hand cursor, one frame apart (as before).

Regression: `menu-regress.sh` against the pre-feature outputs, 357 / 357
identical.

Thor (b063d8b9), rebuilt by the launcher: top under TBS Psynergy (world map)
and TLA Item (world map) equals the top under the A menu, 0 px, hero on
screen; party panel back after closing, 0 px.

## 5. Open

- TBS town Item screen: the game overwrites a few field BG tiles with menu
  graphics, so small squares show on the top (old and new alike). Holding the
  BG tiles too would fix it; not done.
- A savestate made inside a full-screen menu has no field frame to hold.
