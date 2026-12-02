# Party status on the bottom screen, and the question that stopped it — 2026-12-01

The brief was three steps: settle whether the top screen can keep showing the
game once the R-map's own overlay is suppressed, then prove the R-toggle with
the map we already have, then build party status as the panel's resting state.

**Step 1 came back (B).** There is nothing under the R-map but the backdrop, in
both games, and that turns the owner's design into a product decision nobody in
this session can make. So this note is Step 1's evidence, the free half of
Step 3's research — which says the party panel is a *presentation* job and not
reverse engineering — and no feature code.

## 1. Step 1: what is under BG1 on the R-map

### Method

Desktop build, `work/states/tla.state7` (TLA's R/Select overworld map) and
`work/states/tbs.state6` (The Broken Seal's map screen), under **launcher
conditions**: the whole of `add_common_environment()` from
`launcher/session_environment.h`, `GSR_GPU_FIELD=1` and `GSR_GPU_FIELD_ONLY=1`
included. A bare run is what hid this class of bug for weeks
(`2026-11-29-layers-settings.md`).

`GBARECOMP_HIDE_BG=off` for every baseline, never an empty value (README §5,
the baseline trap). Captures are `GBARECOMP_FRAMEDUMP_DIR` — the guest
framebuffer, 240x160, which is what the suppression flags act on.

### The Lost Age

Registers on the captured frame, which are the ones README §6 records:
`DISPCNT 0x1340`, mode 0, BG0 `cnt=0x0400` ON, BG1 `cnt=0x8682` ON and
256-colour, **BG2 and BG3 off**, no window. Eleven sprites on screen, 117
parked: eight at priority 0 (the place label, `y=72`) and three at priority 1
(the cursor and its two fixed world icons, `x[103..119]`).

| hidden | % of frame changed | distinct colours left | what is left |
|---|---|---|---|
| nothing (`off`) | 0.00 | 220 | the map |
| BG1 | **98.62** | **6** | 38 080 black, 278 white, 32 grey — the sprites, and nothing else |
| BG1 + sprites prio 0,1 | **99.43** | **1** | **38 400 of 38 400 pixels black** |
| BG1 + every sprite | 99.43 | 1 | identical to the row above |
| BG0 + BG1 + every sprite | 99.43 | 1 | identical again |

The last three rows being byte-identical is the measurement checking itself
twice over: hiding priorities 0 and 1 is the same as hiding every sprite
(nothing else is on screen), and hiding BG0 as well changes nothing, which is
README §6's "BG0 0.0% on the overworld map" confirmed from the other side —
BG0 is on in DISPCNT and draws no pixels.

**One colour, and it is the backdrop.** Palette entry 0 is 0x0000 on this
screen, as it is on The Broken Seal's map (`2026-12-01-tbs-map-panel.md` §2).

### The positive control, which is the part that makes this trustworthy

A capture that comes back blank proves nothing on its own — the method could
simply be unable to see what is underneath. So the same rig was pointed at the
pause menu, where README §6 records that hiding BG0 *does* reveal the live
field. `GBARECOMP_WINDOW_SHOT` at the 120th present, `--window --frames 150`:

| scene | hidden | distinct colours | top colours |
|---|---|---|---|
| menu (`tla.state2`) | nothing | 145 | the menu's own |
| menu | BG0 + sprites prio 0 | **176** | field blues |
| R-map (`tla.state7`) | nothing | 331 | the map's own |
| R-map | BG1 + every sprite | **5** | black, and 5 210 pixels of the host's own on-screen notice in rows 7..32 |

176 colours of live field against 5 colours of nothing, through the same
binary, the same variables and the same capture path. The method can see a
layer underneath when there is one. On the R-map there is not.

### The Broken Seal, the same

`tbs.state6`, three consecutive framedump frames. Identical registers
(`DISPCNT 0x1340`, BG1 `cnt=0x0682` 256-colour, BG2/BG3 off) and identical
numbers:

| framedump index | BG1 hidden | BG1 + sprites | all four BGs + sprites |
|---|---|---|---|
| 0 (the restored frame) | 61.22% | 61.23% | 61.23% |
| **1** | **98.60%** | **99.42%, 1 colour** | 99.42%, identical |
| **2** | **98.60%** | **99.42%, 1 colour** | 99.42%, identical |

Index 0 is the straddled frame README §6 warns about, caught in the act: the
restore lands mid-frame and that frame's rows disagree with themselves. From
index 1 the numbers are stable and match The Lost Age to two decimals — 98.60
against 98.62, 99.42 against 99.43.

### Launcher versus bare, for this scene

All three R-map captures were re-taken bare, with none of the launcher's
variables. **Byte-identical, all three** (`094dd301…`, `616cba5b…`,
`b166385b…`). So the R-map joins the five Broken Seal scenes of
`2026-12-01-tbs-layers.md` §3: while suppression is active the card stands
down, and these numbers describe the player's screen rather than only the
raster. The torn-picture caveat there is for field scenes; this is mode 0.

### Why it is structurally so, not just measured so

The pause menu keeps the field because the menu is drawn *over* a field scene
that is still being rendered — BG0 on top, the field's own layers still on.
The R-map is not an overlay at all. The game leaves mode 2, turns BG2 and BG3
**off in DISPCNT**, and builds a mode-0 screen out of BG1 alone. The field is
not hidden behind the map; it has stopped being drawn. Nothing the suppression
flags can do will bring it back, because the flags subtract layers and there is
no layer there to reveal.

(Turning BG2/BG3 back on would mean writing DISPCNT in the guest, which is a
different mechanism with its own failure modes — and the layers' own registers
and tile data have been repurposed for the map by then. Not attempted, and not
a thing to decide here.)

## 2. So: the decision that is the owner's

The design was: R swaps the **bottom** screen from status to the map, while the
game's own map overlay is suppressed on the **top** screen, which keeps showing
the game. The first half works. The second half cannot: suppressing the R-map
leaves the top screen a flat black rectangle.

Two ways out, and the choice shapes the feature:

- **(i) Leave the top screen as the game drew it.** R still puts the game's own
  map on the top screen; the bottom screen *also* swaps to our whole-Weyard map
  with the party on it. Nothing is hidden, nothing can get stuck hidden, and
  the panel is strictly better than the console's own map (512x384 of it
  against the 240x160 window the GBA can show). The cost is that it is not the
  DS arrangement: two maps at once, and the top screen stops showing the field
  while you look.
- **(ii) Suppress anyway and accept a blank top screen.** The DS arrangement in
  shape — one map, on the bottom — at the price of a black top screen for as
  long as the map is up.

**Recommended: (i).** Three reasons, in order of weight. It is the only one of
the two that makes the top screen *better* rather than worse than the game as
shipped. It needs no suppression at all on this screen, so the stuck-hidden-
layer failure the brief rightly calls "far worse than a missing feature" cannot
happen. And the panel's own argument is unchanged by it: the whole map, with
the party on it, on every screen — which is what the bottom panel already does
today, and what the R-toggle would add is only that the map gets the bottom
screen's full attention while status steps aside.

What (i) gives up is real and worth naming: pressing R still costs you the top
screen, so the "the game never stops" property that makes the pause-menu plan
attractive does not transfer here. If that property is what the owner wants
most, the honest answer is that this particular screen cannot provide it, and
the place to spend the effort is the **pause menu** instead (Tier 3, measured
true: BG0 at 93.0%, and the live field underneath).

Not picked here. Step 2 and Step 3 wait on it.

## 3. Step 3's free half: party status is a presentation job

Asked before measuring anything, as the brief required. **Every value the party
panel needs is already measured, documented and installed in both games** —
with one exception, the portraits. No new ROM address, and nothing to
hand-maintain in `config/<rev>/address-overrides.toml`.

Character records, `0x14C` bytes each:

| what | offset | width | where it is already read |
|---|---|---|---|
| name | +0x00 | 14 bytes, game text | `run_sheet::hero_name` |
| level | +0x0F | u8 | `save_editor_tbs.h`, `tla_new_game.cpp` |
| HP share (0x4000 = full) | +0x14 | u16 | `challenge_mode.h` `hp_share_offset` |
| max HP | +0x34 | u16 | `tla_hard_mode.cpp`, `challenge_mode.h` |
| max PP | +0x36 | u16 | `tla_new_game.cpp` |
| current HP | +0x38 | u16 | `radial_psynergy.h`, `enemy_hp_bar.h` |
| current PP | +0x3A | u16 | `radial_psynergy.h` |
| learned abilities | +0x58 | 32 words | `radial_psynergy.h` |
| items | +0xD8 | 15 halfwords | `save_editor_tbs.h` |
| Djinn owned bits | +0xF8 + element*4 | u32 | `djinn_tracker.h` |
| Djinn owned counts | +0x118 + element | u8 | `djinn_tracker.h` |
| experience | +0x124 | u32 | `save_editor_tbs.h` |
| class index | +0x129 | u8 | `random_psynergy.h` `kClass` |

And the per-game places, all of them already in an installed table:

| | The Lost Age | The Broken Seal |
|---|---|---|
| record 0 | `0x02000520` | `0x02000500` |
| heroes / party at most | 8 / 8 | 4 / 4 |
| joined flags (bit = id) | `0x02000040` | `0x02000040` |
| party order bytes | `0x02000458` | `0x02000438` |
| class names | `TLA_TEXT(0xB63)` + class | `gs::text(0x741)` + class |
| Djinni names | `TLA_TEXT(0x6D3)` | `gs::text(0x45F)` |

`gsr::challenge::game` carries records, stride, HP, HP share, max HP, joined,
order, heroes and max party, and `gsr::challenge::install()` is already called
by both runners (`tla_new_game.cpp:947`, `runner_main.cpp:9019`). So the active
party is `joined()` filtered through the `order` bytes, whose meaningful length
is `joined_count()` — which `challenge_mode.h` already documents and uses.

These are game-structure EWRAM offsets, so like the map markers they go
**unwrapped**, not through `gs::ram()`: that maps feature-owned slots and
*aborts* on an address it does not list, which would turn "the panel is wrong
on one revision" into "the game stops on one revision". The class-name and
Djinni-name text bases do go through the revision-mapped `gs::text()` /
`TLA_TEXT()`, as they already do.

### Read back, from the owner's own savestates

`GBARECOMP_MEM_DUMP` past the restore (the first frame straddles it, exactly as
§1 found), EWRAM at file offset 0 so a record is at its plain address minus
`0x02000000`:

| | The Lost Age `tla.state1/2/5` | The Broken Seal `tbs.state2/3` |
|---|---|---|
| names | Isaac Garet Ivan Mia Felix Jenna Sheba Piers | Isaac Garet Ivan Mia |
| levels | 28 28 28 28 / 5 5 5 / 18 | 1 1 4 10 |
| joined | `0x70` — Felix, Jenna, Sheba | `0x03` — Isaac, Garet |
| order | `[4,5,6,...]`, first `joined_count()`=3 meaningful | `[0,1,...]`, first 2 meaningful |
| class indices | 71 81 181 100 1 200 20 210 | 1 10 20 30 |

Two independent self-checks fall out, and both pass on every character of every
state: the **popcount of the four owned-Djinn words equals the count byte at
+0x118**, which is the identity `tla_trackers.cpp` records from its own
measurement; and the **HP share is 0x4000 wherever HP is full** and tracks the
ratio where it is not (Broken Seal slot 3 has Garet at 22/45 and a share of
8009, against 0x4000 * 22/45 = 8010).

That is two party configurations across the pair, which is what the brief asked
for — but it is self-consistency, **not** the ground truth it also asked for.
Checking these numbers against the in-game menu's own display
(`work/states/tla.state2` is that menu) is still to do, and belongs with the
code that draws them.

### The one part that is genuine reverse engineering

**Portraits.** Nothing in the tree reads the menu portrait art. The closest
machinery is `djinn_tracker.h`'s, which reads a *field sprite* record from the
cartridge (+0 width, +1 height, +0xA codec, +0xC frame pointer table; codec 3
through The Broken Seal's `0800A97C` unpacker and its `08009BB8` colour
stream), and that is the right shape of reader but the wrong asset — the menu
portraits are their own graphics, drawn as priority-0 sprites
(`gba_ppu.h:620`, and README §6's menu row: portraits + icons, eight sprites,
all priority 0). Finding them is a cartridge search like the one that found The
Broken Seal's map asset (`2026-12-01-tbs-map-panel.md` §2, "Finding the
asset"), and the rig is the same: the live OBJ VRAM of the menu savestate is
the needle, the ROM is the haystack.

Until then the frozen-ABI rule answers it: portraits are **-1 / absent, never
invented**, and the panel shows the four names, classes, levels and bars
without them.

## 4. What this session did not do

- No feature code. The composer, both map readers, the JNI bridge and the
  Android side are untouched; `git diff` against ffd36d0 is this note and the
  two documents it updates.
- No panel PNGs were dumped, so there is nothing to diff and nothing to clean
  up. The dump switch was never turned on.
- **Nothing was done on the Thor**, although it was attached (`b063d8b9`)
  throughout. The two things that would want it are both downstream of the
  decision in §2.

## 5. What needs the device, when the decision is made

In one pass, whichever way §2 goes:

1. **Only if (ii):** the R-map with BG1 and priority-0/1 sprites hidden, eyes
   on the top screen, to confirm it goes black and not magenta. The magenta
   trap is The Broken Seal's (`2026-12-01-tbs-layers.md` §1) and the desktop
   sweep saw none, but the owner's live session hands the card back mid-flight
   where a scripted run never does.
2. **Either way:** the bottom-screen swap itself — R into the map and out of it
   repeatedly, including leaving by a route other than R, with F1 > Video >
   Layers watched to confirm no flag is left set. A stuck hidden layer is the
   failure that matters.
3. **Either way:** the party panel's numbers against the game's own menu, on a
   real save, for two party configurations.

Everything else in §1 and §3 is settled on the desktop, under launcher
conditions, and §1's launcher-versus-bare row says this scene's numbers are the
player's screen.

## 6. Re-running any of it

The capture scripts are in `work/tmp/` (gitignored, like everything that
touches game content):

- `work/tmp/rmap-step1.sh` — The Lost Age's five R-map captures, launcher
  conditions, framedump.
- `work/tmp/rmap-step1-bare.sh` — the same three bare, for the launcher-versus-
  bare row.
- `work/tmp/rmap-step1-shots.sh` — the window shots, including the pause-menu
  positive control. Needs `--window`, so it needs a display.
- `work/tmp/rmap-step1-tbs.sh` — The Broken Seal's, three consecutive frames.
- `work/tmp/party-dump.sh` and `work/tmp/party-read.py` — the memory dumps and
  the record reader behind §3's table. The dump's EWRAM starts at file offset
  **0**, so a record is at its address minus `0x02000000`; reading it at the
  address itself gives plausible-looking garbage that is byte-identical across
  different savestates, which is the tell.

The frame captures themselves are deliberately not kept.
