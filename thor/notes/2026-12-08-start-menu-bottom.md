# START menu on the bottom screen too — 2026-12-08

Follow-up to `2026-12-08-main-menu-bottom.md`: the menu START opens (Pause:
Save your quest / Quality of Life / Change settings) and every screen it
opens now go to the bottom screen the same way, both games. One F1 switch
for both menus, renamed "Menus on the bottom screen" (key unchanged,
`MainMenuOnBottom`).

## 1. Layers

From `tbs.state3` (START at 13570) and `tla.state1` (START at 7090), launcher
env, baseline `GBARECOMP_HIDE_BG=off`. Pixels that BG0 + priority 0 own:

| screen | TBS | TLA |
|---|---|---|
| Pause | 13572 | 13035 |
| Save your quest | 13097 + save-box scrollbar (host) | 13020 + scrollbar (host) |
| Change settings | 31402 | 30237 |
| Quality of Life | 0: the window is all host-painted | 0, same |

Hiding BG0 + prio 0 on Pause leaves the field; TBS differs from the no-menu
run by 48 px, the leader sprite frozen under the window.

## 2. Detection

The byte 4 past the main menu's: TBS context +0x176, TLA +0x15E. 1 on Pause,
Save, QoL and settings in both games; 0 on the field, in the main menu, Item,
Djinn, shop; context null in battle (18 dumps). `field_menu_open` now returns
either byte.

## 3. Host painters

Each game's `paint_overlays` (the save box, already used for the title menu)
also paints the Quality of Life window, and is now called for the menus in
play. On the top screen the QoL window, like the save box, is skipped while
`menu_hidden_on_top()`.

## 4. Verification (desktop, panel up)

`menu-verify-{tla,tbs}.sh`, `menu-check.py`; traces in the session scratch.

| screen | top vs suppressed | menu px mirrored equal |
|---|---|---|
| TBS Pause | 0 (no-menu field: 48, the frozen sprite) | 13572 / 13572 |
| TBS Save | 71 = the scrollbar, now below | 13097 / 13097 |
| TBS settings | 0 | 31402 / 31402 |
| TLA Pause | 0 | 13035 / 13035 |
| TLA Save | 71 = the scrollbar | 13020 / 13020 |
| TLA settings | 0 | 30237 / 30237 * |
| QoL window, TBS / TLA | gone from the top: 26867 / 26873 px | all equal |

\* against the next frame: the TLA window shot landed one frame before the
mirror (presents skip frames at transitions), and the slider knob animates;
against the same-numbered shot 35 px differ, all in the knob.

Transitions: TBS Pause, flag 1 at 13571, drawn from 13573, closes at 13702,
no leak either way. TLA Pause, flag 1 at 7092, drawn after 7099, no leak; on
close (B at 7250) the window is gone at 7255 but the flag holds until 7266,
so the bottom shows the empty frame for 11 frames; the top is correct.

Regression: `menu-regress.sh` against the pre-feature binaries, 357 / 357
PNGs identical. Main menu re-checked: unchanged.

## 5. Open

- TLA's 11-frame empty bottom after Pause closes (and the ~9 frames before
  the main menu draws in): cosmetic.
- Device check pending.
