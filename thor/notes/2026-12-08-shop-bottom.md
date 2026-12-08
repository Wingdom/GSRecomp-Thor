# Shop windows on the bottom screen — 2026-12-08

From the keeper's greeting to the farewell, the shop's windows, item icons,
price tags, portrait and hand move to the bottom screen; the top keeps the
shop's room, the keeper and the party. Both games, same mechanism as the
menus. View-only: buttons drive it, taps are dropped. Under F1 > Game "Menus
on the bottom screen" (`MainMenuOnBottom`). Code: `shared_game/pregame_panel.h`
(`Screen::Shop`), `shop_open` in `tla_map_panel.h` / `tbs_map_panel.h`.

## 1. The shop is not a holdout (launcher env, baseline `GBARECOMP_HIDE_BG=off`)

TBS `tbs.state4` frame 6790, TLA `tla.state4` present 40 (buy list). % of the
frame changed by hiding:

| | BG0 | BG1 | BG2 | BG3 | prio 0 | prio 2 | prio 3 | BG0 + prio 0 |
|---|---|---|---|---|---|---|---|---|
| TBS | 58.0 | 2.8 | 10.6 | 21.0 | 7.3 | 0.7 | 0.0 | 64.8 |
| TLA | 53.0 | 4.3 | 5.3 | 18.4 | 13.1 | 0.9 | 0.8 | 65.4 |

TBS's shop registers are its town's (BG1 `0709`, BG2 `060A`, BG3 `0503`,
mode 0) plus BG0 `0400` at priority 0. BG1-3 are the room showing between
the windows (e.g. rows 128-135 between the item row and the description box);
priority 2/3 are the keeper, party and shelf deco. Hiding BG0 + priority 0
leaves the room clean in both games. The README's "spread across all four
layers" counted the room.

No tile damage: TBS shop with BG0 + prio 0 hidden vs the same room after the
farewell, 251-450 px, all the keeper's and hero's animation. So no held
sprites or backgrounds (unlike the full-screen menus).

## 2. Detection, from RAM

The menu workspace slot, the same one existing hooks read (TBS
`runner_ram_code.cpp` Djinn/field-item, TLA `tla_new_game.cpp`):

| | slot | shop | field, main menu, Pause, battle | Item, Djinn, Save |
|---|---|---|---|---|
| TBS | `[gs::ram(0x03001F2C)]` | 0x0300347C | 0 | set |
| TLA | `[0x030000DC]` | 0x03002780 | 0 | set |

Shop = slot set, both menu bytes (+0x172/+0x176, TLA +0x15A/+0x15E) 0, field
context non-null (null in battle), map >= 2. The menu screens that set the
slot are claimed by `field_menu_open` first. No new ROM address.

## 3. Verification (desktop, launcher env, panel up)

"Leak" = top differs from the game's frame with BG0 + prio 0 suppressed.

| run (traces, scripts: `work/tmp/shop/traces/`) | frames | shop | leaks |
|---|---|---|---|
| TBS buy: list, who-for, how many, here you go, anything else, menu, farewell | 6779-7599 | 633 | 0 |
| TBS sell (item list, price Yes/No), Artifacts, farewell, greeting, buy | 6779-8799 | 1444 | 0 |
| TBS repair | 6780-7199 | 420 | 0 |

TBS mirror (`battle-verify.sh` / `battle-check.py`), interface px mirrored
equal: buy list 24894/24894, who-for 22453/22453, how many 27068/27068,
here you go 21784/21784, anything else 25265/25265, menu 11008/11008,
farewell 7362/7362, sell who 27850/27850, Yes/No 26917/26917, price refused
26458/26458, Artifacts 10241/10241, greeting 8360: 11871/11871.

TLA (window shots, FPS overlay masked): top vs suppressed 0 px at who-for
with the equip comparison (ATK/DEF/AGL arrows), "equip it now?" Yes/No,
trade-in Yes/No, shop menu; mirror equal 21214/21214, 20035/20035,
23144/23144, 7827/7828 (one icon pixel, shot and mirror a frame apart).
Bottom panel dumps show sell, repair, farewell, greeting, buy in order.

Transitions: TBS flag drops at 7413 / 8713 after the windows are gone; on the
greeting it rises at 8302, a frame before the box draws. TLA rises at 13964
(nothing drawn yet, masks from 13965), drops at 13894 / 15014 after the
windows are gone. No leak either way.

Negative: TBS town (`tbs.state3`), walk to a villager, two lines of dialogue
and a Yes/No: `none` on all 440 frames. Menus: every frame `field menu` or
`none` on tbs.state2/7, tbs.djinnset, TBS Item/Save/QoL, tla.state2,
tla.djinnset, TLA Item/Save.

Regression `menu-regress.sh` vs the pre-change binaries: 361/361 identical
outside the two shop states (field, town, battle, world maps, R-map, name
entry, title, every panel frame); the 45 that differ are tbs.state4/tla.state4.

## 4. Device

Thor (b063d8b9), APK from 43e237b installed, TLA rebuilt by the launcher:
owner's file loads (overworld), main menu on the bottom as before, mirror
1.29 ms a frame, no crash. TBS armour shop on the Thor (owner's play): top
the room, keeper and party only; bottom the buy list, coins, tags, hand. The
owner confirms the weapon and armour comparisons sit on the bottom screen.

## 5. Open

- Not reached: Inns and Sanctums (may set the same slot and so move below
  too), TLA plain NPC dialogue (TBS checked).
- Other revisions: RAM only; TBS German through `gs::ram`.
