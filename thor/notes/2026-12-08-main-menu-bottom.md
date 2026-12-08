# Main menu on the bottom screen — 2026-12-08

The menu A (or Select) opens on the field, and every screen it opens
(Psynergy, Djinn, Item, Status), moves to the bottom screen in both games; the
top keeps the live field. View-only: buttons drive the menu, taps on the
bottom are dropped while it is up. F1 > Game "Main menu on the bottom screen"
(`MainMenuOnBottom`, on). Code: `shared_game/pregame_panel.h`
(`Screen::FieldMenu`), each game's `field_menu_open` in `tla_map_panel.h` /
`tbs_map_panel.h`.

START opens the Pause menu (Save / Quality of Life / Change settings), not
this one. It moved too, the same day: `2026-12-08-start-menu-bottom.md`.

## 1. TBS's in-town menu is BG0, like TLA's (settles the checklist item)

`tbs.state3` (town, frame 13556), A at 13570, captured at 13700, launcher env,
baseline `GBARECOMP_HIDE_BG=off`:

| hide | BG0 | BG1 | BG2 | BG3 | prio-0 sprites |
|---|---|---|---|---|---|
| % of frame | **15.30** | 2.04 | 19.00 | 50.51 | 6.62 (4 icons) |

BG0 = party window (top right) and label box; prio 0 = the icon row. BG1 is
the town's top layer (4.14% with no menu). Hiding BG0 + prio 0 with the menu
open gives the no-menu field at the same frame: **0 px different**. The 74.1%
BG1 of `tbs.state2` is the overworld picture redrawn on BG1 in mode 0 while
the menu is up; the menu itself is BG0 there too. `tla.state2` (README's 93%)
is the Item screen, not the main menu.

## 2. Detection, from RAM

The field loop calls the menu (TBS 0x080151E8 from 0x0808CBB6, TLA 0x080381E8
from 0x080CC2A2). A byte of the field context is 1 exactly while it runs:

| | context pointer | flag |
|---|---|---|
| TBS | `[gs::ram(0x03001EBC)]` (Reveal's S) | +0x172 |
| TLA | `[0x0300006C]` | +0x15A (TBS +0x18, as elsewhere) |

Context is 0x02030000 in play, null in battle. Over 15 dumps: 1 in the main
menu (town and overworld), Item and Djinn screens, `tbs.state7`; 0 on the
field, in the Pause menu, in a shop. Gated on map >= 2. No new ROM address.

## 3. Verification (desktop, launcher env, panel up)

`work/tmp/menu-verify-{tla,tbs}.sh` + `menu-check.py`. "Menu px" = pixels
where the game's frame differs from it with BG0 + prio 0 suppressed.
`GSR_PANEL_MIRROR_DUMP=<frame>:<ppm>` writes what the bottom is given.

| state | top vs suppressed | top vs no-menu field | menu px | mirror equal |
|---|---|---|---|---|
| tbs.state3 + A (town) | 0 | 0 | 8420 | 8420 |
| tbs.state2 (overworld) | 0 | — | 8353 | 8353 |
| tbs.state7 | 0 | — | 8320 | 8320 |
| tla.state1 + A (world map) | 0* | 11568 | 10340 | 10340 |
| tla.state2 (Item screen) | 0 | — | 37578 | 37578 |
| tla.djinnset (Djinn screen) | 0 | — | 36726 | 36726 |

\* 54 px of the desktop FPS overlay. TLA's field is paused under its menu
(the no-menu run keeps animating), so the top matches the suppressed render,
not the no-menu run. Every other non-ground mirror pixel also equals the
game's frame (2–871 px whose window colour equals the colour beneath).

Transitions, frame by frame:
- TBS: flag 1 at 13572, menu drawn from 13573; **13 px leak on 13573** (rows
  0–3, the party window's top edge: those rows are drawn before the mask
  applies). Close: flag 0 at 13702, no leak.
- TLA: flag 1 at 7093, menu drawn from ~7102: no leak. Close: no leak.

Shown whole (240×160, fitted), as the save lists are.

## 4. Unchanged screens

`work/tmp/menu-regress.sh` (top + every panel frame, panel up, no HIDE
variable) on the old binaries (change stashed) and the new: TBS states 1, 3, 4, 5, 6 and
name entry (40 framedumps each), TLA states 1, 4, 5, 6, 7 and the title menu
(window shot at present 40), every composed panel frame of each.
**357 / 357 PNGs identical.** With the switch off the screen is never
recognised, so off is the old behaviour, taps included.

## 5. Open

- TBS's one-frame 13 px sliver on opening; fixing it needs the flag a frame
  earlier (a store hook), not the present.
- The fallen-hero fade is a GPU-card effect; the bottom mirror is the
  console's render and shows the column as the game draws it.
- Other revisions: the flag is RAM; TBS German maps the slot through
  `gs::ram`, the +0x172 offset is assumed unmoved. Device check pending.
