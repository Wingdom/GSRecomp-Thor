# Party items on the bottom screen — 2026-12-07

Tap a member's row on the party panel: that member's item list replaces it.
Back, or any tap off the list, returns. Read-only: nothing is pressed, nothing
is written. Code: `shared_game/party_items.h` (reader, taps),
`map_panel.h` `compose_items()` (drawing, `Content::Items`).

## Where the data comes from (no new address)

| what | from | already read by |
|---|---|---|
| 15 slots, record +0xD8, `id \| 0x200 equipped \| (count-1)<<11` | `challenge::game` records | `save_editor.h`, `random_weapons.h` |
| item name: text line `item_name_text + id` | `run_sheet::state.game->equipment` | save editor, run sheet |
| icon index: item record (0x2C) +6, **halfword** (TLA: 113 items above 255) | same item table | — |
| icon palette, icon codec | `radial_psynergy::game->icon_palette`, `decode_icon()` | radial menu |
| **item icon table** | found from the Psynergy icon table, below | — |

Both games answer "how many icons" with the same 5-instruction routine,
`ldr r0,=end; ldr r3,=start; sub; asr #2; bx lr`, and the item routine sits
0x14 bytes before the Psynergy one:

| | item routine | item table | icons | Psynergy routine |
|---|---|---|---|---|
| TLA | 0x0803D4BC | 0x0804EB58 | 371 | 0x0803D4D0 (already `TLA_ROM`) |
| TBS | 0x08019EBC | 0x08029EE4 | 255 | 0x08019ED0 |

So the ROM is searched once for the Psynergy routine whose start literal is the
table the radial menu already maps, and the literals 0x14 earlier give the item
table. 371 is the count upstream's decoder was checked against. A revision
without that shape (Reloaded's Psynergy table moved) gets names and no icons.
Item icons index ≥ count fall back to icon 0, as the game's routine does.

## Verified on the desktop, launcher conditions

Ground truth is the game's own Item menu, reached by input replay from the
savestate that already has the menu up (`tla.state2` "Whose item?"; `tbs.state2`
→ Right, Right, A). For each member the game's cursor was walked there and the
panel's row tapped in the same run. `iconmatch.py`: every icon the panel drew,
sampled back to 16×16, found on the game's screen with all opaque pixels equal
outside the lower-right corner (rows 8–15, cols 6–15, where both draw E/count).

| state | member | items (panel) | icons + order |
|---|---|---|---|
| tla.state2 | Felix | Short Sword E, Cotton Shirt E, Padded Gloves E, Herb 2, Shaman's Rod, Mythril Bag E | 6/6, grid (116..212,40),(116,56) |
| | Jenna | Wooden Stick E, One-Piece Dress E, Padded Gloves E, Herb 3 | 4/4 |
| | Sheba | Wooden Stick E, Travel Vest E, Leather Armlet E, Circlet E, Herb | 5/5 |
| tbs.state2 | Isaac | Short Sword E, Cotton Shirt E, Padded Gloves E, Herb 3, Catch Beads | 5/5 |
| | Garet | Short Sword E, Cotton Shirt E, Padded Gloves E, Herb 2 | 4/4 |

- **E marks**: the game's green E (15 px in the cell corner) on exactly the
  cells the panel marks equipped, in all 24 cells.
- **Counts**: the game draws a digit only for more than one (white 13 px on
  Herb ×2/×3; none on Sheba's Herb ×1 or Catch Beads). The panel does the same.
- **Names**: the game's list view (A on the member) reads Short Sword, Cotton
  Shirt, Padded Gloves, Herb, Shaman's Rod (Felix) and … Catch Beads (Isaac),
  identical to the panel.

**Party configurations.** Two: TLA Felix/Jenna/Sheba (3) and TBS Isaac/Garet
(2). Each game has only that one party on this machine: every savestate holds
it, and the battery saves (`.sav` is blank; `.sav4-9`) hold one file each.
A second party per game needs a savestate from the owner.

**Panel unchanged when closed.** HEAD vs this change, `tla.state1`/`tbs.state1`,
R at +20 (map), B at +150, every panel frame dumped: 31/31 (TLA) and 32/32 (TBS)
frames byte-identical, resting → map → resting. With taps (open, R while open,
open again, tap on the list, tap off it) only the frames showing the list differ;
every resting and map frame stays byte-identical. R with the list open shows the
map and closes the list; leaving the map shows the party, not the list.

**Buttons.** `GBARECOMP_INPUT_RECORD` over a run with five taps (open, on list,
Back, open, off list) has the same data lines as a run with none (all 0x3FF). A
real A while the list is open is recorded (TLA 7103–7109, TBS 2470–2476).
Pre-game taps are unchanged (intro tap → START at 2200, title tap → START at
2400): `pregame::update()` now leaves taps for the party only when no pre-game
screen is up and the map number is not 0.

## Reproduce

`work/tmp/items/` (gitignored; they write to the session scratchpad path set
at their top): `verify.sh` + `iconmatch.py` + `overlay.py` (game menu vs panel),
`scen.sh` + `cmp.py` (byte-identity vs a HEAD build). The recipe: `GSR_MAP_PANEL=<dir>
GSR_MAP_PANEL_EVERY_FRAME=1 GSR_PANEL_TAP_AT=<frame>@<x>:<y>`. Party row k
centre: TLA (512, 136+162k), TBS (600, 136+170k). Back: TLA (930,40), TBS
(1100,40). `[items]` lines log every open, close and list.

## Device

APK from this change on b063d8b9, engines re-linked, launcher rebuilt both.
Files loaded through the title (tap START, A, A). `input -d 1 tap`, mapped
exactly: TBS screen (620,268) -> panel (600,136), TLA (620,632) -> (512,459).

- TBS: Isaac's row opened his list (same 5 items as the desktop, seen); a tap
  on the list kept it; Back closed; Garet's row opened his 4; a tap off the
  list closed; R (keycode 50) with Isaac's list open showed the map and logged
  `items closed (the party panel is not up)`; B returned to the party panel
  (0.446 of the screen ground-coloured vs 0.000 on the map), not the list.
- TLA: Sheba's row opened her 5 (seen), Back closed.
- Left on the home screen, app stopped, nothing saved.

## Open

- A second party configuration per game (needs the owner's savestate).
