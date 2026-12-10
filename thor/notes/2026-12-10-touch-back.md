# Touch Back below the frame — 2026-12-10

Full-screen screens (Djinn, Quality of Life, Status...) leave no ground to
tap for B. Now a BACK button below the gold frame, bottom right, sends B
through `panel_touch::press`, the path the ground taps use. Both games.
Code: `shared_game/map_panel.h` (`back_canvas_height`, `compose_pregame`,
`MirrorGeometry::on_back`), `pregame_panel.h` (`want_back`, both tap
branches), `ThorPanelBridge.java` / `ThorPanel.java` (size re-asked).

## 1. Room for it (measured)

The panel is the map's size, not the screen's: TLA 1024×768, TBS 1200×800.
The Thor (1240×1080) fits it by width and letterboxes it in navy (8,14,32).
A fitted 240×160 picture inside the frame leaves:

| | inside the frame, above/below | Thor letterbox, each |
|---|---|---|
| TLA | 38 panel px (46 screen px) | 75 screen px |
| TBS | 0 (7 px at the sides) | 127 screen px |

So while Back shows, the canvas grows to the screen's aspect at the same
width: **TLA 1024×891, TBS 1200×1045**. The old frame goes in its middle (top
band 61 / 122 px) unchanged. The screen still fits by width, so the scale is
the same and the frame moves by under 1 screen px (TLA 75.0 → 74.4, TBS
126.7 → 126.2). The bands are letterbox navy. BACK is the party page's box
(40u×14u, u = 4, fill 24,27,38, gold rule and word), 3u from the right edge,
centred in the bottom band: TLA panel (852,832) 160×56, TBS (1028,955).
A tap counts from 8u left of it to the right edge, and from the picture's
bottom edge down (TLA 114 × 204 panel px, TBS 137 × 204).
Thor screen centres: **TLA (1129,1042), TBS (1145,1016).**

## 2. When it shows

- Menus and shops in play (`Screen::FieldMenu`, `Shop`): always. B backs
  out of every screen measured (table below).
- Battle: while a battle list is up (`current_list`: command rows, pickers,
  targets, Status), not on Fight / Run / Status (battle icon row with 3).
  There B only redraws the row: TBS 1 byte of IWRAM, panel identical; TLA
  VRAM/OAM from the restarted icon bob, same picture. Lists hand over with
  3–6 frames between them, so Back lingers 8 frames (`kBackLinger`).
- Never on the title, save lists, name entry, the party panel or the map.

## 3. Verification (desktop, launcher env, scratch saves)

`work/tmp/back/case.sh`: from one state, (1) tap BACK, (2) replay the B the
tap pressed as `GSR_PANEL_PAD_AT` at the same frame, (3) no B. Memory dumped
at the end (`GBARECOMP_MEM_DUMP`, timers left out, `cmp.py`).

| case | tap vs B | tap vs no B | last panel tap = B |
|---|---|---|---|
| TLA Djinn (djinnset) | 0 | 17472 | yes |
| TBS Djinn (djinnset) | 0 | 18491 | yes |
| TLA QoL (state1 + START, Down, A) | 0 | 2599 | yes |
| TBS QoL (state3 + START, Down, A) | 0 | 4769 | yes |
| TLA / TBS main menu | 0 / 0 | 76042 / 1795 | — |
| TLA Item screen (state2) | 0 | 17922 | — |
| TLA / TBS shop (state4) | 0 / 0 | 5053 / 3425 | — |
| TLA / TBS battle command row | 0 / 0 | 4507 / 2220 | — |
| TLA target pick (twoenemy) | 0 | 2144 | — |
| Fight / Run / Status, both | no Back, tap dropped | — | — |

QoL's state is the host's: its panel frames matched as well. Build-dir
`config.ini` / `game_options.ini` unchanged (md5).

## 4. Regression

`menu-regress.sh` on HEAD 258b841 binaries vs these, checked with
`work/tmp/back/regcheck.py`: **399 / 485 PNGs byte-identical**. The other 86
are the shop states (tla.state4 49, tbs.state4 37), which now show Back. In
every one, the middle rows equal the old frame byte for byte, and the bands
hold only navy, the box fill and gold.

## 5. Thor (b063d8b9)

The first install froze the panel on the party screen when Back appeared.
`ThorPanelBridge.size()` cached the size for good, so the taller snapshot
never fitted Java's array and `nativeFetch` refused it. Now the size is
asked each tick once the engine answers, and a tick whose size changed
mid-copy is skipped. Rebuilt `--package-only`, reinstalled, engines
re-linked, launcher rebuilt both.

`input -d 1 swipe` on BACK, owner's files: TLA Djinn → main menu (cursor
on Djinn) → closed; Pause > QoL → Pause → closed. TBS (Isaac) the same.
Each logged `back=1`, `back shown` / `hidden` as expected. Nothing saved
(save and settings md5 equal before and after). Left on the home launcher,
game stopped.

## 6. Open

- Battle and shop on the Thor not tapped (desktop only).
- Non-USA revisions: nothing new read from the ROM; the list sites are
  USA-only as before.
