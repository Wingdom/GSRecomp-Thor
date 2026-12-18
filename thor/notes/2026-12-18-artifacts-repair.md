# Shop Artifacts and Repair picks by touch (2026-12-18)

Both games. The Artifacts carrier pick and the Repair party pick are not
sites of their own: they run through the same frame calls as Buy's carrier
and Sell's "whose?", which were wired on 12-09. Only TBS's Repair item grid
was new.

## 1. Frame calls (`GSR_FRAME_CALL_TRACE=24`)

| flow | TLA lr | TBS lr | wired |
|---|---|---|---|
| Artifacts: who carries it? | 0x08108F64 | 0x080B0EA8 | yes (Buy carrier) |
| Repair: whose? | 0x08109C70 | 0x080B1BBA | yes (Sell whose?) |
| Repair: which item? | 0x08109F46 | **0x080B22CC** | TLA yes (Sell grid); TBS new |

TBS Repair grid: cursor r7, count r9 (13 for Isaac), Down adds 5: the Sell
grid's code shape and screen (`kSellItems`, 5 × 3 from 144,104; checked on
the mirror: every icon inside its cell). Added to `kGrids` in
`The Broken Seal/src/runner_ram_code.cpp` as `GS_ROM(0x080B22CC)`.

The 12-09 note's TLA helper callers: 0x0810AE5C is the Sanctum's pick
(`2026-12-18-inn-sanctum.md` §3). 0x0810A622 and 0x0810B97C were not reached
by Artifacts or Repair; their screens are still unknown.

## 2. Tap = buttons (RAM at the end; tap run vs its presses as pad presses)

| case | presses | tap vs pad | vs no input |
|---|---|---|---|
| tla.artifacts carrier 1 / 2 | R,A / R,R,A | 0 / 0 B | 4976 / 5352 B |
| tbs.artifacts carrier 1 / 2 | R,A / R,R,A | 0 / 0 | 5027 / 3634 |
| tla.repair whose? 1 | R,A | 0 | 2401 |
| tbs.repair whose? 1 | R,A | 0 | 3799 |
| tla.repair item 1 | R,A | 0 | 3720 |
| tbs.repair item 4 (the broken vest) | R×4,A | 0 | 8235 |
| tbs.repair item 7 | D,R,R,A | 0 | 4531 |

States: `tla.artifacts` A at 8690 then tap at 8730; `tbs.artifacts` A at
11560, tap 11600; `tla.repair` tap 8760 (item grid: A 8740, tap 8780);
`tbs.repair` tap 11480 (grid: A 11460, tap 11500). Scripts as in
`2026-12-18-inn-sanctum.md` §4. The repair states are poked (broken bit
0x400 on one item); the pick and grid behave as the game's own.

## 3. Open

- TLA helper callers 0x0810A622, 0x0810B97C: screen unknown.
- The new TBS site is USA only (checklist line on non-USA sites).
