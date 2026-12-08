# Djinn on standby — 2026-12-08

The resting party panel's foot shows four element gems (Venus, Mercury, Mars,
Jupiter) with the number of Djinn on standby, at the left; coins and play time
stay right-aligned. Hidden with the party (no file loaded). Reader:
`shared_game/party_status.h`; drawing: `map_panel.h` `compose_resting()`.

## The field

Character record (0x14C bytes), four u32 per field, bit i = the element's Djinni i:

| offset | what | evidence |
|---|---|---|
| +0xF8  | owned bits | djinn_tracker (upstream) |
| +0x108 | **set** bits | flips when the game's Djinn screen sets a Djinni |
| +0x118 | owned counts, u8 per element | = popcount(+0xF8) |
| +0x11C | **set** counts, u8 per element | = popcount(+0x108) |

Standby per element = popcount(owned & ~set), summed over every joined
character (the Djinn screen lists them all). A set bit without its owned bit
never occurs in any state; if it ever does, the panel leaves the row out (-1).
Record offsets inside a table-supplied base, same rule as the other party
fields: no new absolute address, nothing through `gs::ram()`.

## Ground truth: the game's own Djinn screen

Reached by scripted input (`GBARECOMP_INPUT_REPLAY`) from the menu states.

| state | Djinn screen shows | +0x108 / +0x11C | panel |
|---|---|---|---|
| `tla.state1/2` | Felix's Echo red, "R: Set"; A offers **Set** | Felix 0 / 0 (owned 0x80) | 1/0/0/0 |
| `tla.djinnset` (state2, Echo set) | Echo white, "R: Standby" | Felix 0x80 / 1 | 0/0/0/0 |
| `tbs.state1/2` | Isaac's Flint red; A offers **Set** | Isaac 0 / 0 (owned 0x1) | 1/0/0/0 |
| `tbs.djinnset` (state2, Flint set) | Flint white, "R: Standby" | Isaac 0x1 / 1 | 0/0/0/0 |

The "Set → Is this OK?" page shows the post-change set counts (1/0/0/0),
matching +0x11C after confirming. Setting changes nothing at +0xF8 / +0x118.
In TLA the imported Golden Sun party (not joined) has every Djinni set.

New savestates (gitignored, `work/states/`): `tla.djinnset` (frame 10240),
`tbs.djinnset` (frame 3780).

## Unchanged

HEAD vs this build, launcher env, `GSR_MAP_PANEL` dumps: map 2/2 per game,
member pages (tap row, Equipment, Psynergy, Items) 4/4 per game, pre-game
(`tla.titlemenu`, `tbs.nameentry`) 4/4 per game byte-identical. Resting frames
differ only inside x 12–331, the foot row (3952 px each).

## Reproduce

TLA from `tla.state2` (restored at 9887): B 9900, Left 9930, A 9960 (Djinn
screen), A 10030 (Echo), A 10080 (Set), A 10150 (OK). TBS from `tbs.state2`
(3437): Right 3450, A 3480, A 3550, A 3600, A 3670. Each press held 6 frames.
EWRAM is at offset 0 of the savestate's `BUS0` chunk, so fields read straight
from a state file without running it.

## Open

- **Recovery** (after a summon) is unmeasured: if the game clears the set bit
  for a recovering Djinni, it counts as standby here until it recovers.
- Device check on the Thor (gems legible, count changes when set in the menu).
- Width on The Lost Age's panel (256 units of 4 px; TBS has 300): gems take 91 units with
  one-digit counts, 123 with two; the right strip starts at unit 101 for
  "99999 COINS   10:00". Two-digit standby counts on a long save can touch it.
