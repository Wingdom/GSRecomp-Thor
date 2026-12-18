# Savestates for scenes play has not reached — catalogue, both games (2026-12-17)

Start here when a checklist item needs a scene. States live in `work/states/` (gitignored);
scripts and traces in `work/states/recipes/` (`tla/` for TLA). Frame = absolute PPU frame
the state was saved at. ✓ = reload vs direct run at frame+100: 0 bytes differ (EWRAM,
palette, VRAM, OAM; TBS by framedump, 0 px).

Load: `source work/tmp/launcher-env.sh`, then
`./TLARecomp --rom … --load-state work/states/tla.X` (TLA) or `./GoldenSunRecomp --rom …`
(TBS). Use a scratch ROM dir with copies of the saves (`work/tmp/roms-tla`, `roms-edit`).
Top-screen checks run on the card path (`HIDE=""`), not `off` (README §5).

## The Lost Age — owner's desktop file: Felix, Jenna, Sheba Lv 5, 200 coins, unless noted

| state | frame | scene | unblocks |
|---|---|---|---|
| `tla.state1` | 7073 | world map, field (owner) | base for the pokes below |
| `tla.state2` / `4` / `5` / `6` / `7` | 9887 / 13017 / 26420 / 16427 / 28411 | Item menu / Daila shop / battle / world map L / overworld map (owner) | |
| `tla.battleentry` / `twoenemy` / `djinnset` / `titlemenu` | 18030 / 3450 / 10240 / 2640 | battle entry / two enemies, Fight row / Djinn screen, Echo set / title, cursor on Continue | |
| `tla.battlelobby` ✓ | 3300 | Battle Mode lobby. Title: Right×3 to Battle, A, A | all battle states |
| `tla.threeenemy` ✓ | 9800 | Custom Battle, 3 Punch Ants, Fight menu; A = Felix's commands | 3+ enemies: pointer, touch, ranges |
| `tla.boss` ✓ | 8880 | Bosses page: Ruffian alone (the only boss beaten), Felix's commands | boss / tall enemy pointer |
| `tla.party4-battle` ✓ | 9790 | as threeenemy with Piers: 4 members vs 3 Punch Ants, Fight menu | 4-member battle pointer and touch |
| `tla.party4` ✓ | 7700 | state1 + Piers joined (Lv 18), world map | 4-member party panel, menus |
| `tla.party8` ✓ | 7700 | state1 + all eight joined; Isaac's four (Lv 28, 15 Djinn) in reserve | second party: panel, items, Equipment, Psynergy |
| `tla.djinn8` ✓ | 8400 | party8, Djinn screen: 4 heads and a scroll arrow | Djinn screen with more than four |
| `tla.inn` ✓ | 8000 | Shop Test room, Felix under the innkeeper; A = "…coins for a room. Would you like to stay?" | inn |
| `tla.sanctum` ✓ | 8000 | Shop Test room, under the healer; A = "…downed in battle and need reviving?" | Sanctum |
| `tla.artifacts` ✓ | 8680 | Shop Test, shop 24's Artifacts list: Shamshir 10000 + 4, 99,999 coins; A, A = carrier pick | Artifacts party pick |
| `tla.repair` ✓ | 8730 | Shop Test, shop 24 Repair party pick, Felix's Short Sword broken; A = "Short Sword Price 30Coins" | Repair party pick |

## The Broken Seal

Party: owner states (top rows) Isaac + Garet Lv 1, 300 coins. Battle Mode, Djinn, Vault and
shop states: trip file 9, Isaac Garet Ivan Lv 5, 667 coins, Djinn Flint + Forge. Flint
states: trip file 7 with Jenna taken out, Isaac + Garet Lv 1, 322 coins.

| state | frame | scene | unblocks |
|---|---|---|---|
| `tbs.state1` / `2` / `3` / `7` | 2440 / 3437 / 13557 / 3647 | world map / overworld picture / Vale / Vale (owner) | |
| `tbs.state4` / `5` / `6` / `battleentry` / `djinnset` / `nameentry` | 6777 / 8639 / 18728 / 3260 / 3780 / 1819 | shop buy list / battle / map screen / battle entry / Djinn screen, Flint set / name entry | |
| `trip-2026-12/tbs.file7..9-*` | | Thor trip saves loaded: Sol Sanctum 0:41, Vale, world map | bases |
| `tbs.battlelobby` ✓ | 6400 | Battle Mode lobby, Isaac Garet Ivan Lv 5 | battle states |
| `tbs.threeenemy` ✓ / `boss` ✓ | 13400 / 12400 | 3 Vermin / Mystery Man, Isaac's commands | as TLA |
| `tbs.djinn3` ✓ | 9300 | Djinn screen, 3 members, Flint and Forge | TBS Djinn Give with 3 |
| `tbs.vault` ✓ | 10500 | Vault entrance (Retreat travel) | interiors |
| `tbs.inn` ✓ / `sanctum` ✓ | 10850 / 10760 | Vault inn / Vale Sanctum, at the counter | inn, Sanctum |
| `tbs.artifacts` ✓ | 11550 | Vault weapon shop, Artifacts: Magic Rod 380 | Artifacts party pick |
| `tbs.flint-exit` ✓ / `flint-lesson` ✓ | 7950 / 10300 | Djinn tutorial, before / at Flint's lesson | Djinn tutorial |
| `tbs.party4` ✓ | 10800 | Vault entrance, Mia joined (Lv 10) | 4-member party panel, menus |
| `tbs.party4-battle` ✓ | 13400 | Isaac Garet Ivan Mia vs 3 Vermin, Isaac's commands | 4-member battle pointer and touch |
| `tbs.repair` ✓ | 11450 | Vault weapon shop Repair party pick, Isaac's Travel Vest broken; A, Right ×4 = "Price 12Coins" | Repair party pick |

## Battery saves (the game's own files, not savestates)

| file | holds |
|---|---|
| `work/states/trip-2026-12/saves/The Broken Seal.sav` | file 1: world map 2:50, Isaac Garet Ivan Lv 5, 667 coins |
| same, `.sav4-9` | file 7 Sol Sanctum 0:41 (Isaac Garet Jenna Lv 1, 322 coins); file 8 Vale 0:25 (310); file 9 world map 2:49 (as file 1) |
| `trip-2026-12/saves/The Lost Age.sav` | file 1: world map 0:02, Felix Jenna Sheba Lv 5, 200 coins |
| `work/states/edited/` | byte-identical copies of the trip TBS saves, the ones scripts copy into scratch dirs |
| `ROMs/The Broken Seal.sav4-9`, `The Lost Age.sav4-9` | desktop: file 9, world map; TBS 0:04 Isaac + Garet Lv 1, 306 coins; TLA 0:06, as the TLA states |

`ROMs/*.sav` are empty. Copy saves into a scratch ROM dir before a run (scripts can write
the battery save); never edit the originals. Load a file from the title (Continue), or
start from a state above, which carries its own RAM.

## What is real and what is poked

- Owner-made and Battle Mode states are the game as played. Battle Mode fights use the
  loaded file's party; poking the party in the lobby changes who fights.
- `party4`, `party8`, `djinn8`, `party4-battle` (both games): joined flags and order poked.
  The records are already filled (TLA all eight; TBS file 9 has Mia's at Lv 10).
- `repair` (both games): one item word given the broken bit 0x400. Measured: with it the
  Repair grid prices the item (TBS Travel Vest 12, TLA Short Sword 30); without it,
  "It's not broken." Item word: id 0x1FF | 0x200 equipped | 0x400 broken | (count-1) << 11.
- `inn`, `sanctum`, `artifacts` (TLA) are in the leftover **Shop Test** room (324), whose
  NPCs open the real inn, Sanctum and shops (front row x 392 inn, 440 Sanctum,
  488 shop 1, 536 shop 2, 584 item shop, 632 shop 24). The Daila Sanctum is
  room 12 entrance 1; that healer opens with a story question. Coins were poked.
- TBS Flint states skip the story between Sol Sanctum and the tutorial (warp).

## Recipes

TLA (`recipes/tla_make.sh NAME FROM LOADFRAME END TRACE POKE` makes and checks one;
`tla_run.sh`, `tla_multi.sh` for contact sheets, `tla_warp.sh`, `tla_info.py`, `tla_actors.py`):
- Warp: room/entrance halfwords 0x02000420/422, then 999 to [0x0300006C]+0x158.
- Joined bits 0x02000040 (Isaac 0 … Felix 4, Jenna 5, Sheba 6, Piers 7), order bytes
  0x02000458, records 0x02000520 + id × 0x14C (level +0xF, Djinn +0xF8), coins 0x02000250.
- Forced encounter: counter u32 0x02000498 ≥ [[0x0300006C]+0x198]; poke 0x00FF0000 and
  take a step (gave Punch Ant ×1 with four members).
- Shop table 0x0810C3F4 + id × 0x42 (stock, Artifacts at +0x30); an open shop's stock is
  copied to 0x030029F0.
- Battle Mode: talk to the blond man behind the left counter (64 left, up), A ×3, pick
  (A), "Add another?" A = yes / B = no, A to fight, wait ~1330 frames, A, A, walk into the
  circle (62 right, 36 up), A ("Good luck!"). "The link was disconnected" shows on the
  way and is harmless in TLA.
- Walking ~1 px/frame in rooms; talk reach about one tile; line up on the tile.

TBS (`run.sh`, `visit.sh`, `warp.sh`, `walk7.sh`, `menu.py`, `actors.py`): warp writes
0x02000400/402 and 999 to [0x03001EBC]+0x170; joined bits 0x02000040, order 0x02000438,
records 0x02000500 (items +0xD8); Vault town = room 20, interiors room 21 (inn 7, shop 9),
Vale Sanctum = room 9 entrance 2. Shop icons: Buy, Sell, Artifacts, Repair (Right ×3).
`tbs_make.sh NAME FROM END TRACE POKE` makes and checks one, as `tla_make.sh`.

Traps: `GSR_RAM_POKE` fires at or after its frame, so a reload of a later state re-fires
it. Reload checks run without the pokes; a re-fired warp gave thousands of bytes. Mid-dialogue
states wedge TBS Battle Mode; save on a menu.

Still open: anything late-game in TBS; TLA bosses beyond Ruffian (the Bosses page lists
only what the save has beaten).
