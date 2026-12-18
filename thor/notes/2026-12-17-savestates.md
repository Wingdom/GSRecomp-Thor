# Savestates for scenes play has not reached — catalogue, both games (2026-12-17)

Start here when a checklist item needs a scene. States live in `work/states/` (gitignored);
scripts and traces in `work/states/recipes/` (`tla/` for TLA). Frame = absolute PPU frame
the state was saved at. ✓ = reload vs direct run at frame+100: 0 bytes differ (EWRAM,
palette, VRAM, OAM; TBS by framedump, 0 px).

Load: `source work/tmp/launcher-env.sh`, then
`./TLARecomp --rom … --load-state work/states/tla.X` (TLA) or `./GoldenSunRecomp --rom …`
(TBS). Use a scratch ROM dir with copies of the saves (`work/tmp/roms-tla`, `roms-edit`).
Top-screen checks run on the card path (`HIDE=""`), not `off` (README §5).

## The Lost Age — party Felix, Jenna, Sheba Lv 5 unless noted

| state | frame | scene | unblocks |
|---|---|---|---|
| `tla.state1` | 7073 | world map, field (owner) | base for the pokes below |
| `tla.state2` / `state4` | 9887 / 13017 | Item menu / Daila shop (owner) | |
| `tla.state5` / `6` / `7` | 26420 / 16427 / 28411 | battle / world map L / overworld map (owner) | |
| `tla.battleentry`, `twoenemy` | 18030 / 3450 | random battle entry / two enemies, Fight row | |
| `tla.djinnset` | 10240 | Djinn screen, Echo set | |
| `tla.titlemenu` | 2640 | title menu, cursor on Continue | |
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

## The Broken Seal

| state | frame | scene | unblocks |
|---|---|---|---|
| `tbs.state1` / `2` | 2440 / 3437 | world map / overworld picture, Isaac + Garet (owner) | |
| `tbs.state3` / `7` | 13557 / 3647 | Vale town (owner) | |
| `tbs.state4` / `5` / `6` | 6777 / 8639 / 18728 | shop buy list / battle / map screen (owner) | |
| `tbs.battleentry`, `djinnset` | 3260 / 3780 | random battle entry / Djinn screen, Flint set | |
| `tbs.nameentry` | 1819 | name entry | |
| `trip-2026-12/tbs.file7..9-*` | | Thor trip saves loaded: Sol Sanctum 0:41, Vale, world map | bases |
| `tbs.battlelobby` ✓ | 6400 | Battle Mode lobby, Isaac Garet Ivan Lv 5 | battle states |
| `tbs.threeenemy` ✓ / `boss` ✓ | 13400 / 12400 | 3 Vermin / Mystery Man, Isaac's commands | as TLA |
| `tbs.djinn3` ✓ | 9300 | Djinn screen, 3 members, Flint and Forge | TBS Djinn Give with 3 |
| `tbs.vault` ✓ | 10500 | Vault entrance (Retreat travel) | interiors |
| `tbs.inn` ✓ / `sanctum` ✓ | 10850 / 10760 | Vault inn / Vale Sanctum, at the counter | inn, Sanctum |
| `tbs.artifacts` ✓ | 11550 | Vault weapon shop, Artifacts: Magic Rod 380 | Artifacts party pick |
| `tbs.flint-exit` ✓ / `flint-lesson` ✓ | 7950 / 10300 | Djinn tutorial, before / at Flint's lesson | Djinn tutorial |

## What is real and what is poked

- Owner-made and Battle Mode states are the game as played. Battle Mode fights use the
  loaded file's party; poking the party in the lobby changes who fights.
- `party4`, `party8`, `djinn8`, `party4-battle`: joined flags and order poked; every TLA
  record (all eight) is already filled in this save, so nothing else was invented.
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
records 0x02000500; Vault = room 21 (inn 7, shop 9), Vale Sanctum = room 9 entrance 2.

Traps: `GSR_RAM_POKE` fires at or after its frame, so a reload of a later state re-fires
it. Reload checks run without the pokes; a re-fired warp gave thousands of bytes. Mid-dialogue
states wedge TBS Battle Mode; save on a menu.

## Still open
- TBS 4-member party (Mia not joined; her record is unchecked) and anything late-game in TBS.
- Repair: no broken item in either game.
- TLA bosses beyond Ruffian: the Bosses page lists only what the save has beaten.
