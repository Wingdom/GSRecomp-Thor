# Panel chrome: place, coins, play time — 2026-12-07

The resting party panel's header names the place (where it said PARTY); its foot
shows coins and play time, right-aligned. Hidden with the party (no file loaded:
the pre-game frame). Code: `shared_game/panel_chrome.h` (reader),
`map_panel.h` `compose_resting()` (drawing), installed from each game's
`*_resting()` in `tla_map_panel.h` / `tbs_map_panel.h`.

## Ground truth: the game's own Continue screen

The file picker's detail box shows exactly these three for a file
("World Map", "Play Time: 0:06", "200Coins"). The game's save-header builder
(TLA 0x08043358, TBS 0x0801F818, both already mapped) fills them:

| what | builder does | panel reads |
|---|---|---|
| coins | `[0x02000250]` → summary +0x24 | `save_editor::state.game->coins` (same word, already upstream) |
| play time | `ldr r2,=0x02000240; ldr r3,=counter` at +0x12/+0x14; `[counter]` → 0x02000244, summary +0x20 | the counter's address **from that literal** |
| place | `0x080C8648(room, entrance)` → summary +0x1E; picker draws text `base + that` | `treasure_tracker::location()` (upstream's mirror of the lookup), text base from the picker's own `ldr rN,=base` (TLA picker+0x29A, TBS +0x1F0) |

- Counter: TLA IWRAM `0x0300117C`, TBS `0x03001C9C`; the frame routine adds 1
  per frame (TLA 0x0801371C). Load restores it from 0x02000244, New Game zeroes it.
  Taken from the builder's literal pool, so a revision whose IWRAM moved (German)
  gets its own; a different instruction shape gives -1, not a guess.
- Area text base from the picker: TLA 0xE58, TBS 0x99B — equal to the bases
  `area_music` already uses for the English ROMs.
- Format: H:MM, **floor**(frames / 3600) minutes: 24476 frames shows 0:06 (6.8 min).
- Battle: room is 510 while the map number stays the field's; the lookup then
  answers "(Clear data)" (TBS) or nothing (TLA). Room == map number in all 11
  non-battle states, so the name is trusted only then; in battle the name read
  for the same map number is kept, else the header says PARTY.

## Verified, desktop, launcher conditions

| run | game shows | panel `[chrome]` |
|---|---|---|
| TLA `tla.titlemenu` → Continue → load Auto | Continue box: World Map, 0:06, 200Coins | World Map \| 200 \| 24476 f = 0:06 |
| same run, +724 frames | — | 25200 f = 0:07 (ticks at the minute) |
| TBS cold boot, tap title ×2, A×3 → load Auto | Continue box: World Map, 0:04, 306Coins | World Map \| 306 \| 17144 f = 0:04 |
| `tla.state2` Item menu | 200 Coins | 200 |
| `tbs.state2` → Right, Right, A, Item menu | 300 Coins | 300 |
| `tla.state4` / `tbs.state3`,`state4` (towns) | — | Daila / Vale / Vale |
| `tla.state5` / `tbs.state5` (battle, from a state) | — | place blank → PARTY |

Party configurations: one per game (TLA Felix/Jenna/Sheba, TBS Isaac/Garet) —
the only ones on this machine (see `2026-12-07-party-items.md`).

**Unchanged.** HEAD vs this build, `*.state1` with R at +20, B at +150, item
taps at +8/+200/+204/+208/+240, every panel frame dumped: map 12/12 (TLA) and
13/13 (TBS), items 13/13 and 11/11 byte-identical; resting frames all differ
(the strip). Pre-game (`tla.titlemenu`, `tbs.nameentry`, 200 frames): 177/177
and 110/110 identical.

## Reproduce

Session scratch (not kept): `run.sh` (items' recipe with `HEAD=1` picking a
saved HEAD binary), `ident.sh` + `cmp2.py` (identity), savestate EWRAM/IWRAM
diff from two `GBARECOMP_STATE_OUT` states 60 frames apart (`BUS0` chunk:
EWRAM at 0, IWRAM at 0x40000) — the play-time counter is the word that rose by
exactly 60 and that the builder names.

## Open

- Device check on the Thor (strip legible at panel scale, ticking).
- A second party per game (owner's savestate).
