# Held backgrounds: no menu graphics in the field under full-screen menus — 2026-12-08

Follow-up to `2026-12-08-held-sprites.md` (its §5 first item). In The
Broken Seal's town, the Item screen left small squares of menu graphics in
the field on the top screen. The top now holds the field's background
tiles, maps and palette as well as its sprites. Both games, shared code.

## 1. Cause (desktop trace, `tbs.state3`, `tbs3_item.trace`)

Town registers: BG1 `0709` and BG2 `060A` on tile block 2, BG3 `0503` on
tile block 0, which the menu's BG0 also uses. Per latched frame:

| frame | what changes |
|---|---|
| 13572 | main menu opens (flag); block 0 rewritten, no tile the field shows |
| 13590… | blocks 2 water animation, every 8 frames, menu or not |
| 13673 | Item opens: field sprites 9 → 0 **and** block 0 rewritten |

The rewrite is already in the frame drawn as 13673, so nothing seen at its
present can keep it off screen (a first version that froze on the drop
flashed 472 px for that one frame).

## 2. Mechanism

`engine/src/gba/gba_ppu.{h,cpp}`: `g_panel_hold_bg` (only with
`g_panel_hold_objects`). Every layer reads VRAM 0x0000–0xFFFF and palette
0x000–0x1FF from the held copy, on rows whose video mode and BG0CNT–BG3CNT
equal the copy's; other rows draw live. `hold_backgrounds_stage()` /
`GbaPpu::stage_latched_backgrounds()` stage the latched frame;
`hold_backgrounds_commit()` moves the stage into the held copy.

Policy, `pregame_panel.h` `update()`, for `Screen::FieldMenu`: each present
commits the frame staged on the previous one and stages its own, so the top
draws backgrounds two frames behind the game. On the first present where
`field_sprites()` (on screen, not disabled, priority ≠ 0) is lower than the
staged frame's, it stops doing both: what it holds is two frames older than
the drop. Released with the sprites when the menu closes.

Why not hold from the first menu frame: The Lost Age's world map leaves mode
2 for mode 0 as its menu opens (the overworld redrawn on BG1); a copy from
before would not fit the menu's registers. The register check covers the
frames of the switch.

## 3. Recipe

Same as the sprites (held-sprites note §3), plus, where `next_hold` is set,
the staging/commit block and `st.next_hold_bg = st.next_hold && st.bg_held`.
Any screen whose own construction damages field tiles can use the same
"trail by two, freeze on a drop" rule, given a signal that drops with the
damage (here the field's sprite count).

## 4. Verification (desktop, launcher env, panel up)

- TBS town, framedumps 13560–13789, top: unchanged from 13673 (Item opens)
  to 13789, **0 px per frame, no flash**; Item top = A-menu top (13672), 0 px.
  Under the A menu the water moves two frames late (13–114 px every 4
  frames, as before, shifted).
- TBS Item, bottom: 38367 / 38377 menu px equal (the rest: hand cursor).
- TLA `tla.state1`, window shots every 2nd present 18–46 (frames ~7088–7116,
  menu opening and mode switch): top = old top (BG0 + prio 0 suppressed),
  0 px each (FPS overlay masked). Item (present 200) = A menu (55), 0 px.
- Regression `menu-regress.sh`: 357 / 357 identical.

## 5. Open

- The two-frame lag shows only as late water under the menus. A palette fade
  started with a menu open would also run two frames late on the top.
- The freeze needs the field's sprite count to drop with the damage; a
  screen that damages tiles while keeping every field sprite is not covered.
