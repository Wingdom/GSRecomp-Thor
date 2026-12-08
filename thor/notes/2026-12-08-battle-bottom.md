# Battle interface on the bottom screen — 2026-12-08

In battle the messages, the HP/PP boxes, the command menus, the Djinn /
Psynergy / Item pickers and their cursors move to the bottom screen; the top
keeps the arena, the battlers and every effect. Both games, one shared change.
View-only: buttons drive the battle, taps are dropped. F1 > Game "Battle
interface on the bottom screen" (`BattleOnBottom`, on). Code:
`shared_game/pregame_panel.h` (`Screen::Battle`), each game's
`*_battle_active` in `tla_map_panel.h` / `tbs_map_panel.h`, and
`gba::g_panel_hide_bg_prio0` in `engine/src/gba/gba_ppu.{h,cpp}`.

## 1. What the interface is (launcher env, baseline `GBARECOMP_HIDE_BG=off`)

`tbs.state5` (frame 8639) and `tla.state5` (26420), driven by input traces
(Fight, Attack / Psynergy / Djinn / Item, targets, the round played out).
Both games are built the same way:

| element | where |
|---|---|
| messages, HP/PP boxes, menu labels, pickers | BG0 (0x0400, priority 0) |
| command icon row | **BG1 rows 136-159**, which the game sets to BG1CNT 0x1F80 (priority 0); BG1's rows above are 0x1F83 |
| message arrow, command highlight, portrait (pal 14), picker hand, target hand | priority-0 sprites |
| battlers | priority-1 and -2 sprites |
| arena | BG2 (affine), or BG1 at priority 3 while a spell is cast |
| attack / spell effects | BG1 at priority 1 (0x1F81); **BG2 at priority 0** (0x0784) during Cure, Flare, Fume, Djinn |

So "every BG at priority 0" is wrong (it took Flare's fire off the top,
2347 px); the interface is BG0, BG1 on its priority-0 rows, and priority-0
sprites. Priority-0 sprite census over a whole round in each game: only the
five interface kinds above, no battler or effect.

Engine: `g_panel_hide_bg_prio0` (bit n hides BG n on the rows where its
BGnCNT priority is 0, read per row) and the mirror's `show_bg_prio0`; part of
the latch's hide state like the other masks.

## 2. Hardware windows

Message and action phases run win0 over rows 0..136 (16..136 in actions);
outside it (WINOUT 0x31 / 0x11) only BG0 and sprites draw, so with BG0 hidden
those rows show the game's own black backdrop. Command phases turn both
windows off and BG2 draws black there. No phase leaves a window-clipped
edge: the bottom band is black in the game's frame too, and battlers that
overlap it stay.

## 3. Detection

The battle slot, RAM: TLA `[0x03000024]` (tla.h `kTlaBattleSlot`), TBS
`[gs::ram(0x03001F00)]` (battle_speed.h), non-zero only in battle and its
fades; AND the first row built as a battle (`gsr::battle::is_battle_frame`:
mode 1, BG1 or BG2 on), which the fades are not. No phase detection is
needed: the same masks are right in every phase measured. No new ROM address.

## 4. Verification (desktop, launcher env, panel up)

`work/tmp/battle-verify.sh` + `battle-check.py`; traces in session scratch.
"Interface px" = own frame vs the top screen.

| frame | phase | top vs BG0+p0 hidden | interface px mirrored equal |
|---|---|---|---|
| TBS 8680 | message | 0 | 3948 / 3948 |
| TBS 8760 | command (Isaac) | 2805 = icon band, rows 136-159 | 8996 / 9109 * |
| TBS 8880 | Psynergy picker | 0 | 27686 / 27686 |
| TBS 8930 | ally target | 0 | 11066 / 11066 |
| TBS 9200 / 9360 | Cure / Flare + message | 0 / 0 | 1919 / 1919, 2230 / 2230 |
| TLA 26460 | message | 0 | 5124 / 5124 |
| TLA 26540 | command (Felix) | 2776 = icon band | 10403 / 10403 |
| TLA 26630 / 26800 / 27030 | Djinn / Psynergy / Item picker | 0 | all equal (34088, 29004, 24973) |
| TLA 26680 | enemy target | 0 | 10387 / 10387 |
| TLA 27180 / 27250 | Djinn / Fume + message | 0 / 0 | 4985 / 4985, 3035 / 3035 |

\* 113 px: the command highlight (priority-0 sprite, rows 132-135) is
alpha-blended, against the arena above and the panel ground below.

Exit: TBS (Run) and TLA (victory) hide through the whole fade; the slot
clears on the last near-black frame (TBS 8882, TLA 27503); from the next frame
top = game's own, 0 px, field included.

Regression: `menu-regress.sh`, old binaries vs new, **312 / 312 identical
outside battle** (title, name entry, field, town, shop, world maps, R-map,
every panel frame). The 45 that differ are the two battle states: interface
gone, plus the arena drawn by the console instead of the GPU card (the card
stands down whenever anything is hidden, as under the menus): ~9k px of
colour rounding, median 1 level, 90th percentile 3.

Thor (b063d8b9), APK installed, both games rebuilt by the launcher: TLA,
owner's file, random encounter on the overworld (two Punch Ants): message
phase and Fight menu on the bottom, arena and battlers alone on top; Run back
to the field, party panel returns. Mirror 1.46 ms a frame. No crash.

## 5. Open

- Battle entry unmeasured: no savestate before a battle. The first battle
  frame may show the interface on top for one frame (masks apply a frame late).
- In-battle Status screen: TLA's (mode 1, BG0) moves below, its battler sprite
  stays on top; TBS's unmeasured.
- BG1 at 0x0C04 (priority 0) on the battle's opening messages was empty in
  both states; an arena that draws there would move below.

## 6. Target pointer on both screens

The spinning crystal (16x16, mode 0, tile 440 TBS / 472 TLA) stays on top
over the battler; the bottom gets a copy over the target's label. Rule: the
priority-0, mode-0 sprites wholly above row 136 with under half their area
on opaque BG0 cells (an ally in front: Garet's pointer touches his HP box)
(`g_panel_keep_obj`, index+tile, engine skips hiding them). Below, the mirror
leaves it out and redraws it from OAM/VRAM above the nearest BG0 box clear of
row 0 and the band, with its rows' BLDCNT brightness (the target flash).
Top = the game's own pixels (TBS 8800/8930, TLA 26680/26840/27070: 78-107 px,
nothing else); below over Amaze, Punch Ant, Set Djinni, HP 41/41, HP 50/50.
Other battle frames unchanged; menu-regress vs the §4 binaries 406/406 equal.
Thor: TLA encounter, Attack target: crystal over the Punch Ant on top, over "Punch Ant" below; mirror 1.58 ms a frame (1.46 before); no crash.
Ally targets (Cure, Herb), stepping Right: TBS 8935-9020, TLA 27075-27160:
top = game in all 8, the copy pixel-equal to the game's pointer (flash
included), always 16 px above the HP box (y 48), no jump up or down.
Thor, d345ed4: TLA encounter, Herb, Right through Felix/Jenna/Sheba: pointer on top over each, copy fixed above the HP box; mirror 1.45 ms a frame; no crash.
