# Touch the remaining menu lists (2026-12-09)

Shop Sell and Buy's carrier pick, the Give and Psynergy target picks, and
Status pick > Select ("Current Djinn"), both games. A tap walks the cursor
there with the D-pad, then presses A, as for the other lists
(`2026-12-09-list-touch.md`). Code: `shared_game/menu_lists.h`, the site
tables in `tla_new_game.cpp` / `runner_ram_code.cpp`.

## 1. Sites (USA, measured)

Each is read at the routine's call to the frame routine, keyed by return
address. Cursor / count: a register, `sp+n` (a stack word), or `[reg+n]`
(a signed byte past a pointer; new: `GridSite::count_byte`).

| screen | TLA lr | cursor / count | TBS lr | cursor / count |
|---|---|---|---|---|
| Sell: whose item? | 08109C70 | sp+4 / [r6+504] | 080B1BBA | r7 / [r6+3A7] |
| Sell: which item? | 08109F46 | r10 / sp+8 | 080B1D80 | r7 / r9 |
| Buy: who carries it? | 08108F64 | sp+24 / [r10+504] | 080B0EA8 | r7 / [r10+3A7] |
| Give: to whom? | 080FAAD8 | sp+C / r9 | 080A3B22 | r10 / sp+14 |
| Psynergy: on whom? | 080FD454 | sp+0 / r8 | 080A651A | r8 / r11 |
| Current Djinn | 080FE7D2 | no cursor | 080A79AE | no cursor |

How they were found: TLA's shop lists and target picks move their cursor
through two helpers, `move(int* cursor, count, columns)`: 0x08108690 (shop,
6 callers) and 0x08104C00 (picks, 6 callers). Each caller's arguments give
the cursor's stack slot and the count. Its frame call is the next one after.
TBS has no shared helper. There, the cursor register was found from
`GSR_FRAME_CALL_TRACE=1` and the code around each frame call.

## 2. Layout (console px), same in both games

- Shop heads (Sell, Buy carrier): 32×32 sprites 24 px apart from x 0,
  y 98; cells from x 4, 24 × 32 (`kShopHeads`).
- Sell items: 16 px icons, 5 to a row from (144, 104), 3 rows
  (`kSellItems`).
- Target picks: the heads at the top, as "Whose item?" (`kHeads`); the
  game places its hand at x 24c − 10, y 16.
- Current Djinn: no cursor. Left/Right turn its page (two pages in TLA; one
  in TBS, where Right does nothing). A, B and Select close it. A tap on
  "SE: Return" (x 104 on, above y 34) is B; anywhere else is Right
  (`Kind::Pages`).

## 3. Verification (desktop, launcher env, scratch saves)

Taps, then the same presses replayed, then memory compared, timers excluded.
The number is the bytes that differ.

| case | TLA | TBS |
|---|---|---|
| Sell: member 1 (Right, A) | 0 | — |
| Sell: member 2, then item 3 (Right×3, A) | 0 | — |
| Sell: member 0, then item 5 (row 2: Down, A) | 0 | — |
| Sell: member 1, then item 2 | — | 0 |
| Buy: ware, then carrier 1 | 0 | 0 |
| Give (tapped command), then target 2 / 1 | 0 | 0 |
| Cure, then target 1 | 0 | 0 |
| Current Djinn: tap → Right; Return → B | 0, 0 | —, 0 |

Regression (`menu-regress.sh` against the 4376ce2 outputs): 485/485
identical.

## 4. Open

- TLA shop helper callers 0x0810A622, 0x0810AE5C, 0x0810B97C: party picks
  of the Artifacts and Repair flows (count `[base+504]`, cursor sp+4 /
  sp+C / sp+C). Not wired: tla.state4 has no artifacts in stock and no
  broken item, so they can't be reached to measure.
- TLA pick helper caller 0x080FECBA (lr 0x080FEC88, cursor sp+0, count r10,
  in the Status code) was not reached from any screen tried.
- Thor (b063d8b9, f601b5f), owner's TLA file, all by tap:
  - Give: Felix's Padded Gloves to Jenna; then "Equip?" was answered No by B.
  - Cure → Jenna ("Your HP is maxed out!").
  - Current Djinn: a tap turned the page; Return closed the screen.
  The app was then closed, with nothing saved. Shop Sell and the Buy carrier
  were not run: the save is in the field. Select on the device is Right Shift
  (keyevent 60), not 109.
- USA addresses only.
