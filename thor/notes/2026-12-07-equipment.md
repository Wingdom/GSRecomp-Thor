# Equipment tab on the member page — 2026-12-07

The member page (tap a party row) has tabs in its header: **Items | Equipment**,
Items first, as before. Equipment shows what the game's own "View equipment"
shows. Code: `shared_game/party_items.h` (`read_equipment()`, tab taps),
`map_panel.h` (`tabs_layout()`, `compose_equipment()`). Read-only.

## The game's screen

"View equipment" is **hold R** on the Item menu's "Whose item?" (a short R does
nothing; it is up only while R is held). Same code in both games:

| | labels | item rows |
|---|---|---|
| TLA | 0x081004B8: text 0x1053.. Weapon y0, Head y16, Shield y32, Chest y48 | 0x08100540 |
| TBS | 0x080A9A7C: text 0x0B24.. same layout | 0x080A9AEC |

The row routine walks the 15 slots in order; for an equipped item it reads the
item record's type byte (+2, `random_weapons` kType): **1 Weapon, 4 Head,
3 Shield, 2 Chest**; other types are not drawn (Felix's equipped Mythril Bag is
type 11 and is absent from the game's view, and from the tab). A later slot of
the same type is drawn over an earlier one; the tab keeps the last.

Stats beside it: Lv, Attack, Defense, Agility, Luck. Not read anywhere upstream,
so measured from `tla.state2` against that screen: record **+0x3C Attack,
+0x3E Defense, +0x40 Agility (u16), +0x42 Luck (u8)**; bases 0x24 earlier
(+0x18.., agreeing with `tla_hard_mode.cpp`'s base Defense +0x1A).

## Verified, desktop, launcher conditions

Per member: Right k times on "Whose item?", hold R, window shot; in the same
run tap row k and the EQUIPMENT tab. `eqmatch.py`: every icon the tab drew,
sampled to 16×16, found on the game's screen with all opaque pixels equal.

| state | member | tab (Weapon / Head / Shield / Chest; Lv Atk Def Agi Luck) | icons on game rows |
|---|---|---|---|
| tla.state2 | Felix | Short Sword / – / Padded Gloves / Cotton Shirt; 5 44 17 28 2 | 3/3 at y 32, 64, 80 |
| | Jenna | Wooden Stick / – / Padded Gloves / One-Piece Dress; 5 33 18 31 3 | 3/3 |
| | Sheba | Wooden Stick / Circlet / Leather Armlet / Travel Vest; 5 23 28 37 5 | 4/4 at y 32, 48, 64, 80 |
| tbs.state2 (→ Right, Right, A) | Isaac | Short Sword / – / Padded Gloves / Cotton Shirt; 1 27 13 13 3 | 3/3 |
| | Garet | same items; 1 23 15 7 2 | 3/3 |

Names and every number read off the game's screen equal the tab's. One party
per game (the only ones on this machine).

**Unchanged.** Against the panel-chrome build, same scenario as
`2026-12-07-panel-chrome.md` (R, B, five item taps): map 12/12 and 13/13,
resting 10/10 and 10/10, pre-game 177/177 and 110/110 byte-identical; items
frames 13 and 11 differ **only above y = 17 units** (the tab bar replaced the
"ITEMS" label); the list below is byte-identical.

## Taps

Header: name (2 units, or 1 unit where the tabs would not fit), one box per
tab, Back. A tap on a tab switches; the rest as before (Back closes, a tap off
the content closes, a tap on it does nothing). Opening a member starts on
Items. EQUIPMENT tab: (580, 40) on both panels with two tabs.

## Open

- Device check on the Thor (tab taps, legibility).
- A second party per game (owner's savestate).
