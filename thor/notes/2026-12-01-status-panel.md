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

## 3a. Route 3, chosen by the owner, and the two wrong cuts it took

Asked after the first report: *is there really no way to leave the player on
the top screen and swap the bottom to the map?* Suppression cannot, and
re-rendering the field cannot either -- but a third route can, and the owner
chose it.

**Re-rendering is dead too**, measured the same day. The field's own video
memory is gone by the time the map is up: the map's picture needs 256x192 of
8bpp tiles, which is 0xC000 bytes, which is the whole of BG video memory, and
it takes it.

| BG VRAM region | field(s1) vs world-map(s6) | R-map(s7) vs either |
|---|---|---|
| field BG3/BG2 tilemaps `0x4000-0x6000` | — | **2% / 3%** |
| field BG3 tile block `0x8000-0xC000` | — | **3% / 3%** |
| field BG2 tile block `0xC000-0x10000` | — | 15% / 15% |
| **all BG VRAM, control** | **76% identical** | — |

Two genuine field scenes share 76% of BG video memory, being built from the
same terrain tiles. The R-map shares 2-3% of the regions the field draws
from. So there is nothing to re-composite, and rebuilding a room host-side
from the game's own room tables (what the expanded view does for field
margins) is Tier 5 and would give terrain without characters.

**Route 3: hold the last field picture.** Not a new mechanism. Each game's
present hook already re-shows the previous picture for a torn battle-spell
frame, and The Lost Age already does exactly this for Retreat, whose Psynergy
opens the game's own native map screen: `tla.h` says it in one line, *"the
native map runs unseen: show the last world view again."* Pressing R is a
third condition on the same path. What it costs is animation, not the
picture.

Finding the picture took two wrong cuts, and both are in the code's comments
because each looked obviously right:

1. **The frame history's last picture.** In a launcher session the card draws
   every frame and nothing is copied back, so `record()` is handed a null
   pointer and the ring holds no picture at all. Worse, the one frame it does
   record around the transition is the field renderer's own **refusal** --
   the map screen is not a field scene, so `tla_gpu_field_present` reports
   "nothing was captured this frame" and paints a flat frame. The hold then
   re-showed that flat frame for as long as the map was open: a black top
   screen, 340 390 of 345 600 pixels, frozen and perfectly faithful.
2. **The present override's own `rgb`.** It is an *output* buffer, pre-filled
   by the engine only while `native_raster_enabled()` -- which
   `GSR_GPU_FIELD_ONLY` switches off for every launcher session. Measured on
   one frame: `rgb` read back a mean of **0** while the console's own latch
   read **140**.
3. **Asking the card to redraw its last scene snapshot** fails differently
   and worse: the map takes the video memory the snapshot reads, and the card
   reports a *successful* draw of a black frame
   (`held_on_card=1 drawn=1 gpu_drawn=1`, black screen).

**The console's latched framebuffer is the picture.** It is there in both
rendering modes -- mean 140 with the card drawing, 122 without -- because the
per-scanline rasteriser keeps building it either way, which is the same fact
README's affine fix rests on. Keeping a copy costs no GPU readback at all:
one 115 KB memcpy every tenth frame, and only while the party is on the
world map, so a town, a dungeon and a battle pay nothing.

Two safety rules, both of which exist because the failure they prevent is
worse than the feature is good:

- **A blank latch is never kept.** Size matching is not enough: a flat latch
  (a fade, or a bare run before it had been drawn) would be a black picture
  of exactly the right size and `have_top_keep()` would accept it. Refused at
  the source instead.
- **The hold engages only when there is a picture.** So the fallback is the
  game's own map on the top screen -- what it has always done -- and never a
  blank one.

### Verified, both games, under launcher conditions

| what | result |
|---|---|
| The Lost Age, window readback, held top screen | the **field** (209 colours, the field's blues), **99.18%** different from the game's map |
| the same, across 20 presents | **0.000%** -- frozen |
| The Broken Seal, 120 consecutive framedumps of what reaches the screen | an **87-frame frozen run** while the map is open |
| the same frames with the switch off | **100.00%** different -- the map |
| the same frames against the field they started on | **25.94%** (the party had walked) against the map's 99.99% |
| R in and out repeatedly, both games, including leaving by **B** | on, off, on -- released every time |
| the map panel | `tla.state7` dumps **8bef0085...**, byte-identical to the hash recorded before any of this |

The hold is the **console's** rendering of the field, not the card's, so it
is not pixel-identical to the frame that was on screen the instant before R.
The two renderers differ on an affine scene -- documented at up to 94%
elsewhere in these notes -- and here by 30% of pixels. Visually it is the
same scene; whether the switch reads as a flicker at the moment R is pressed
is the one thing only play can answer.

`F1 > Game > "Keep the field on the top screen"`, on by default, so it can be
felt both ways in one sitting. `GameOptionSwitch` gained a `fallback` field
for that, since every switch before this one wanted 0.

## 3b. The party panel, and what the device caught

Built as section 3 predicted: presentation, no new address, both tables
already installed. `shared_game/party_status.h` reads it,
`gsr::map_panel::compose_resting` draws it -- four rows of name, class,
level and HP/PP with gauges, in the game's own party order.

**Ground truth, as asked.** `work/states/tla.state2` is the in-game menu and
it displays **Felix, Lv 5, Squire, HP 77/77, PP 27/27**, with three party
sprites. The panel publishes `Felix[Squire] lv5 hp77/77 pp27/27` and
`members=3`. Every field matches, including the experience 289 the menu also
shows and the record's +0x124 holds.

**Three party configurations**, across the pair:

| | party | note |
|---|---|---|
| The Lost Age, `tla.state1/2/5` | Felix, Jenna, Sheba (joined `0x70`) | order `[4,5,6,3,…]`, three joined -- the fourth byte names someone not in the party |
| The Broken Seal, `tbs.state2/3` | Isaac, Garet (joined `0x03`) | Garet 45/45 in one state and **22/45** in the other, so the gauges are live |
| the owner's own save, on the Thor | Felix, Jenna | HP 78/78 and PP 44/44 -- different numbers again |

The class names decode to **Squire, Flame User, Wind Seer, Guard**, which are
those characters' real base classes and are reached by a different path from
the numbers (Huffman text at `TLA_TEXT(0xB63)` / `gs::text(0x741)` + the
class index at +0x129). A third source agreeing.

**What the device caught, which no desktop savestate could.** The panel
showed Felix and Jenna with levels and full bars while the top screen still
said PRESS START. The records had not been loaded from anywhere; that is
simply what EWRAM held, because **the game sets up a party behind its own
title screen**, and the read was faithful to it. Stale rather than invented
-- but the -1 rule is there to stop exactly that.

The first fix was wrong, and wrong in a way worth recording because the
mistake was method and not arithmetic. `challenge_mode.h` describes its
field and battle context words as "nonzero on the field" and "nonzero in
battle", so they were used as the test on the strength of that comment,
with a confident code comment asserting they were both zero on the title.
**Nobody measured it.** They are not:

| | field `0x0300006C` | battle `0x03000024` | joined | map number `0x428` |
|---|---|---|---|---|
| title screen | `0x02030000` | 0 | **0x30** | **0** |
| in-game menu (`tla.state2`) | `0x02030000` | 0 | 0x70 | **2** |

The field word is identical on both, so the gate could never fire and the
device went on showing the party exactly as before. The joined flags are no
better: 0x30 at the title is Felix and Jenna, so "somebody is joined" is
true in both.

**The map number is the one that separates them**, 0 against 2, and each
game already reads its own (The Lost Age EWRAM `0x428`, The Broken Seal
`0x408`) for the map panel -- so the test costs no address and no new table.
It is passed into `party_status::read` as the caller's own answer and the
shared file stays game-agnostic.

The second lesson is cheaper than the first: **a cold boot with no savestate
reproduces the title screen on the desktop in one command**, and it publishes
the same `hp78/78 pp44/44` the Thor did. That is where this should have been
checked before an APK was built, and it is now in `work/tmp/title-screen.sh`.

Verified both ways: a cold boot publishes no party at all, and all five
savestates that have one still read every member.

This is the second time the device has found something the panel's own
picture could not (`2026-12-01-tbs-map-panel.md` §6 was the first, a log
nobody had to read). Both were correctness, not looks.

### Djinn on standby: NOT done, and why

`+0x118` is the count of Djinn **owned**, not of Djinn set to **standby**.
They are the same number only when nothing is set, and the standby state is a
field nobody here has measured. So the row is reserved in the layout, left at
-1 and omitted rather than drawn as four numbers that would be wrong. It
stays its own roadmap item, as the brief allowed.

### Portraits: attempted and NOT found, and the one lead that is not guesswork

The brute-force rig that found The Broken Seal's map asset was built and run
against the portrait. **It does not find it**, and that is itself the finding:
the picture in video memory is not a copy of anything in the cartridge.

What the portrait is, measured on `tla.state2`:

- OAM entry 0: **x 8, y 48, 32x32, priority 0, 4bpp**, **OBJ palette bank
  14**, tiles **412..427** of object video memory (512 bytes, all non-zero),
  using **14 colours, indices 2..15**. (`tla_room_palette.h`'s "banks 4-7" is
  the *background* palette and a different thing.)
- A trap worth naming: the memory dump's regions are EWRAM, IWRAM, IO,
  **palette**, VRAM, OAM. Dropping the palette's 0x400 puts the read 32 tiles
  early and the needle comes out 141/512 non-zero instead of 512/512, which
  looks like a sparse sprite rather than a wrong offset. It cost a scan.

What was ruled out. Every ROM offset, four codecs -- the game's own two
(`gsr::rom_unpack`: its bit-stream format and `gbarecomp::lz_decompress`) and
the BIOS's **LZ77** and **RLE**, which `rom_unpack` does not cover and which
GBA menu art often uses -- against six different needles:

| needle | result |
|---|---|
| the 512 tiled bytes, and 64/48/32/16-byte windows of them | nothing |
| the same re-serialised as **linear rows**, low nibble first | nothing |
| the same, high nibble first | nothing |
| the tiled block with **nibbles swapped** | nothing |
| the 32x32 pixels as **one byte each**, row-major | nothing |
| a staged 8bpp copy anywhere in EWRAM, IWRAM or VRAM, at four palette biases | nothing |

And the 512-byte block occurs **once** in all of video memory, so there is no
second copy to read instead.

**The palette, though, is in the ROM uncompressed**, and that is the lead.
Bank 14's 32 bytes appear at exactly three places, all in one cluster:
**`0x0895C2A0`, `0x0895EED0`, `0x0895F5AC`**. Each is followed immediately by
`ff 02` and then high-entropy data, and two of the three are byte-identical
from the palette onward -- so this is a record of `<16 colours><packed
picture>`, the same shape both map assets turned out to have, with a header
byte (`0xff`) that none of the four codecs accepts. Something in that cluster
is the portrait; the packing is a fifth format.

### The builder hook, and what it ruled out

Done, and it answers the question -- just not the way it was expected to.

**0x08021FA4 itself cannot be hooked.** The engine's `function_entry_observer`
fires at function *entries*, and that address is the instruction immediately
after the builder's `bl` to the allocator, in the middle of one. The vantage
point one instruction earlier is as good and already exists: the branch hook
`tla_sprite_memory_branch` runs at the allocator's result (0x0801431A) with
`caller == 0x08021FA5`, which *is* the builder, and the allocator's prologue
(`push {r5-r7, lr}` then `push {r8}`) is already documented in that file -- so
the builder's r5..r8 come off the stack and r4 and r9..r12 are still live.
`TLA_PORTRAIT_TRACE=1` prints all of them, flags ROM pointers, and walks the
records the builder was handed.

What it shows, on the menu savestate and while the menu is being opened and
its selection moved:

- **No register holds a ROM pointer.** The artwork is reached through a
  0x18-stride EWRAM record whose **+0x08, +0x0C and +0x10 are ROM pointers**
  -- into the sprite tables at `0x0830xxxx`/`0x0831xxxx`, which is where
  `tla_trackers.cpp` already puts this game's sprite records
  (`0x08300000 + sprite * 20`). Not the `0x0895xxxx` palette cluster.
- **The portrait is not a builder grant at all.** Every allocation, from every
  caller, over the menu opening and three selection moves: **three grants,
  1024 bytes each, all from the builder**, landing at offsets 0x3580, 0x3980
  and 0x3D80 -- tiles 428, 460 and 492, which are exactly OAM entries 8, 9
  and 10, the three party **field sprites** in the menu's corner. The
  portrait's own 0x3380 never appears. Nothing allocates it while the menu
  opens.

So the builder builds the little walking sprites, not the face. Whatever puts
the face at tile 412 does not go through the sprite allocator, and the search
space was never the asset tables.

### Where that leaves it

The picture is **produced, not copied**. Five codecs -- the game's own two,
the BIOS's LZ77 and RLE, and **codec 3, the field-sprite format itself** --
across every ROM offset, against eight needle forms including the raw bytes,
find nothing; and the 512 bytes occur once in all of video memory. The most
likely reading is that the menu re-indexes the art into bank 14 as it writes
it, which no byte-level needle can ever match.

### The VRAM hook, and the mechanism it settled

Done: `TLA_VRAM_WATCH` in `tla_sprite_memory.cpp`. The open question about
`g_runtime_mem_write_observer` is answered -- **it fires for every CPU store**,
because `arm_codegen.cpp` emits `runtime_trace_event(RUNTIME_TRACE_MEM_WRITE,
...)` ahead of every generated store with no per-site opt-in. Proven rather
than assumed: it catches stores made by code running from IWRAM.

Three findings, and together they close the question of *how* the picture
gets there:

1. **Almost nothing reaches object video memory as a CPU store.** Three
   hundred frames of the menu with its selection moving: **two stores**, both
   from an IWRAM routine at `pc=0x030053CC`/`0x030053F0`, both writing zero --
   a field sprite being cleared. Nothing at all into the portrait's
   `0x06013380..0x06013580`.
2. **Graphics arrive by DMA3 from EWRAM staging buffers.** Opening a room
   shows the pattern plainly: a long run of DMA3 transfers into background
   video memory, every source in `0x0202xxxx`, all from one routine at
   `pc=0x0802CC3E`. So the chain is **ROM -> unpack -> EWRAM -> DMA -> VRAM**,
   and a DMA's source register will name an EWRAM buffer, not the cartridge.
3. **The portrait is not rewritten when the selection moves.** No store and
   no DMA touches its tiles while the menu's character selection changes, so
   the game uploads the party's portraits once and afterwards only re-points
   OAM. The upload therefore happens when the menu *opens*.

And that is where it stops, for the reason this project already has a name
for: **a session like this cannot reliably play the game**
(`thor/README.md` §5). Opening the menu is what needs catching, and scripted
input drives some screens and ignores others -- four buttons tried from the
field savestate produced the room's own DMA traffic and no menu.

### The Broken Seal's town savestate, and what it changed

Asked whether TBS's savestates would help, given one is in a town. **They
did, substantially**, and the shared watch (`shared_game/vram_watch.h`, both
games) came out of it. Not the portrait, but three things that were blocking
it.

**1. The method is proven end to end.** The caveat this note carried -- "the
upload may not be observable by this hook at all" -- is answered: it is.
`tbs.state3` (a town, menu closed) opens its menu on **START**, found by
sweeping six buttons and comparing a window shot of each against a no-input
baseline: start **35.08%** of the screen changed, select and a 22.07%, and
b/l/r 0.00%. With the menu opening, transfers into object video memory appear,
their staged source bytes can be dumped (`GSR_VRAM_DUMP=<dir>`), and the
content can be read back.

**2. A bug in the watch was hiding the transfers that matter -- in both
games.** The dedup array was 64 entries, and a menu opening fills it with
fills and background uploads *before* reaching the interesting traffic. Widen
the key to (pc, source, destination) and the cap to 512 and the same run that
reported nothing reports five transfers. **Every earlier negative from this
watch is suspect for that reason**, which is why the Lost Age sweeps were
re-run against the fixed build rather than trusted.

Three triggers were tried before one worked, and the two failures are in the
header's comments: the count/control word (some routines arm the channel with
a 16-bit write to its high halfword) and the control word with an enable-bit
check (an immediate transfer runs the moment it is armed and the engine clears
the bit again, so it has always gone by the time the observer reads it back).
**The destination write is the one every routine here makes as a plain 32-bit
store**, at the cost of not knowing the length -- so the dump takes a fixed
1024-byte slot instead of the real count.

**3. What a town menu actually uploads, decoded.** Five transfers, all from
`pc=0x08004016`:

| destination | source | what it is |
|---|---|---|
| obj tile 420 | **ROM `0x080310A4`** | the menu's **arrows and chevrons**, copied **uncompressed** straight from the cartridge |
| obj tile 424 | EWRAM `0x02036DE4` | an item icon |
| obj tile 456 | the same address | another icon |
| obj tile 488 | the same address | another icon |
| obj tile 520 | the same address | **rendered text** (menu labels as sprites) |

The four staged uploads come from **one buffer that is refilled between
them**, which is the pattern a per-character portrait would also follow. And
`0x080310A4` proves some sprite art *is* stored verbatim in the cartridge, so
the portrait being produced rather than copied is a property of portraits and
not of this game's sprites in general.

**But no face.** The Broken Seal's top-level menu uploads arrows, icons and
text, and the portrait is not among them -- so the town state got into a menu,
just not one that draws a face. Nor did backing out and re-entering The Lost
Age's item menu (B then A, four times, 500 frames) retrigger its portrait: on
`tla.state2` the picture is already resident and nothing re-uploads it.

### Which savestate -- asked, tested, and the answer is "not these either"

A first draft of this section claimed the whole thing was now one savestate
away. That was written before testing it, and testing it weakened the claim,
so it is corrected here rather than left standing.

**The two candidate states do not work, and both were swept properly:**

| from | input | result |
|---|---|---|
| `tla.state2`, menu already open | DOWN, UP, LEFT, RIGHT, A, B, each held **30 frames** over 570 frames | **no store and no DMA** into object video memory. Nothing re-uploads the portrait while that menu is up |
| `tla.state1`, field, menu closed | START, SELECT, A, B, L, R, each held **30 frames** over 760 frames | **no upload either -- and no menu.** Window shots at three of the presses show the field, unchanged, ~1297 distinct colours each time |

Input is definitely reaching the guest: **R opens the overworld map from
`tla.state1`**, which is how the whole R-toggle feature was verified. So the
problem is not the harness. None of those buttons opens the main menu from
this state, and this session does not know which one does -- or whether the
state allows it at all. Both `tla.state1` and `tla.state2` read **map number
2**, the world map, so the measured menu was opened out there rather than in
a town.

### Slot 7: the status screen, and the upload caught at last

The owner supplied `tbs.state7`, one A press from The Broken Seal's status
screen. It works, and the chain is now mapped end to end -- bar one link.

**The screen.** Isaac at Lv 1, Exp 5, HP 41/41, PP 18/18, Squire, Normal, and
his **face** in the lower window. (It also shows the Djinn counts, 1/0/0/0,
matching the `+0x118` owned counts measured in §3 -- relevant to that separate
roadmap item.)

**The upload.** Twelve transfers into object video memory, from
`pc=0x08004016`:

| destination | source | what |
|---|---|---|
| obj tile 260 | **ROM `0x080AEA4C`** | the UI arrows, uncompressed again |
| obj tiles 264, 280, 284, 288, 292, 296, 300, 304, 308 | **IWRAM `0x030042EC`** | **the portrait** |

Rendering the dumped source as 4bpp tiles shows **Isaac's face** plainly. So
the portrait is staged in an **IWRAM** buffer -- not EWRAM, as the room loads
use -- and DMA'd into object video memory in pieces, the buffer being refilled
between transfers.

**And the staged form is the finished 4bpp tile form.** Five codecs over the
whole of The Broken Seal's ROM, plus a raw search, find nothing that unpacks
to it -- the same answer The Lost Age gave, now confirmed independently in the
second game and against the *staged* bytes rather than video memory. The
portrait is **composed at run time**, in both games. That is settled.

**Why it stops here.** The last link is whatever writes `0x030042EC`. IWRAM
stores take the engine's fast path, which does not emit a trace event, so the
ordinary write observer never sees them; the purpose-built
`g_runtime_fast_iwram_write_observer` does, but its callback is
`(address, size, phase)` -- **it carries no PC**. It can say the buffer was
written and not by what. Naming the routine therefore needs instruction-level
tracing of a different kind from anything this instrumentation provides, and
that is a different piece of work rather than one more run.

### Can it be pre-calibrated with a profile instead of a picture?

Asked directly, because a calibration visit for portraits would be annoying
in play. The answer is yes in principle, and there are three shapes a
"profile" could take. **All of them store numbers, never pixels** -- which is
no different in kind from the hundred-odd addresses this fork already keeps.

**Shape A -- asset address + a LUT.** If the composer only re-indexes pixels,
the cartridge holds the picture and the profile is: the asset's address, a
codec id, a 16-entry index table and where the palette comes from. **Tested
directly this session** and it does not land yet: the portrait's
*index-invariant structure* was searched for across the whole ROM -- the
back-reference distance per pixel, which survives any one-to-one re-indexing,
tried both as 4bpp nibbles and as 8bpp bytes (`scan --structure`). **No
match.** So if the picture is in the cartridge it is packed, and the structure
search has to run over *unpacked* output -- which needs the codec, which is
the thing that is missing. Circular until the codec is known.

**Shape B -- the address of the game's own routine, and call it.** The
cheapest, and the pattern this tree already uses: `retreat_travel.cpp` drives
guest routines with `travel::call(TLA_ROM(...), ...)`. The panel would call
the composer once per character at a moment of its choosing, read
`0x030042EC`, and keep the pixels **in memory**. The profile is two or three
addresses. What was found toward it this session, from the DMA's caller:

| | |
|---|---|
| the copier | `0x08004016`, generic, shared by everything |
| its immediate caller | **IWRAM `0x03001B10`** -- RAM-resident code |
| the ROM-side caller | **`~0x0801A2D6`** (`0x0801A567` on the first transfer), off the stack |
| per character? | yes -- nine transfers, **nine distinct staged buffers**, the buffer refilled between each |

**That the immediate caller is in IWRAM is the explanation for everything
else.** Games put decompressors in RAM for speed, so the codec is *in IWRAM*,
copied there from ROM at boot -- which is exactly why five cartridge codecs
and a raw search all missed: the format is not one of the ones the cartridge
uses for its other assets.

**Shape C -- port the IWRAM unpacker host-side.** The same class of work
`djinn_tracker.h` already did once for codec 3 ("The Broken Seal's unpacker
`0800A97C`"): find where that RAM code is copied from in ROM, read it, and
reimplement. Then the profile is Shape A after all, and the panel decodes from
the cartridge with no guest call at all.

Recommended order: **B, then C if B proves awkward.** B needs the entry point
at `~0x0801A2D6` pinned down and its character argument identified; that is
bounded work but it is work, not a quick win.

### Shape C, taken: the call chain and the codec, found

The owner chose C -- port the unpacker host-side -- and the chain is now read
out of the ROM with capstone, which this project already depends on
(`work/tmp/portrait/gsdis.py`; mind that a disassembly helper must not be
called `dis.py`, which shadows the stdlib module capstone imports).

A correction first: **the guest link register is not reliable here.** The DMA
reported `lr=0x03001B10`, and the bytes there are a data table
(`00 04 80 20 | 00 00 80 20 | ...`), not code -- a static recompiler does not
maintain `lr` for every call. The addresses that *were* real came off the
**stack**: `0x0801A2D7` and `0x0801A567`.

**The chain**, from the portrait's own entry point down:

```
0x0801A2A4   the portrait entry
             alloc 0x608 bytes from heap 0x11 (0x080048B0)
             decode
             copy 0x200 bytes (32x32, 4bpp) from buffer+0x400 to r2
             free (0x08002DD8); r2 is the video-memory destination
  -> 0x08077018   look the character's record up
  -> 0x0801A088   the builder
       -> 0x0801A5A4   the per-piece worker, called FIVE times
            -> 0x080048B0   alloc, heap 0x31
            -> an INDIRECT call through 0x080072F0, which is a `bx`
               trampoline table (`bx r3`, `bx r4`, ...), with
                 the function pointer from IWRAM [0x03001F14]
                 the asset pointer from [context + 0x604]
            -> 0x08002DD8   free
  -> 0x080022FC
```

So the picture is **not** composed out of nothing: it is a sprite whose codec
is **dispatched per record through a function pointer**, exactly as
`djinn_tracker.h` describes for the field sprites (its `+0xA` "frame codec"
byte, and its `decode()` refuses anything that is not codec 3). The portrait
simply uses a codec nobody has ported. That is why five cartridge formats and
a raw search all missed, and it is a much better answer than "composed".

**The codec is ARM code, and `0x08015AFC` is its bit-stream reader.** It
disassembles as nonsense in Thumb and cleanly in ARM -- worth remembering,
since the rest of this game's code is Thumb:

```
08015AFC  push   {r5, r6}
08015B00  add    r5, pc, #0x28
08015B04  ldm    r5, {r2, r3}        ; two constants from the pool
08015B10  ands   r6, r0, #3          ; r0's low 2 bits are a BIT offset
08015B18  rsbs   r6, ip, r6, lsl #3  ; -> bit position within the word
08015B1C  bic    r0, r0, #3          ; align the pointer
08015B20  ldr    ip, [r0], #4        ; fetch a word, post-increment
08015B24  rrx    ip, ip              ; bit-level extraction
08015B28  lsr    ip, ip, r6
```

A **bit-granular source pointer** is the signature of a Huffman or
arithmetic-coded stream, which is consistent with everything the byte searches
found: nothing, in any byte-aligned format.

**One value still missing**, and it is the next thing to get: the live codec
pointer at `[0x03001F14]`. It reads 0 at every frame boundary sampled (3690,
3695, 3700, 3706, 3712), because the builder sets it up and tears it down
inside a single frame, and `GBARECOMP_MEM_DUMP` only fires at frame
boundaries. Read it from inside a hook instead -- the write observer already
runs mid-execution -- or hook the alloc at `0x080048B0` with heap id 0x31 and
read it there.

### The asset, found and proved

Function-entry hooking **works on The Broken Seal** -- it installs
`golden_sun_function_entry_observer`, gated on the ROM's SHA-1, and
`GSR_PC_WATCH=<hex>[,...]` (shared_game/vram_watch.h) now reports a routine's
arguments on its first entry. All three portrait routines fire. (The Lost Age
is a separate question: its entry observer did not fire in any run here.)

At `0x0801A5A4`, the worker's context is `r0 = 0x03003EEC` and
**`[r0 + 0x604] = 0x084367B8`** -- a ROM address. And the bytes around it are
the layout both map assets in this project turned out to have:

```
0x08436798   00 01 f7 2d 7b 3e 1e 47 ...   16 BGR555 colours, 32 bytes
0x084367B8   bf af 2f c1 fd a4 9a 9f ...   the packed stream (142 distinct
                                            bytes in its first 256)
```

`0x084367B8` is exactly `0x08436798 + 0x20`, so the worker is handed a pointer
*past* the palette -- `<16 colours><packed picture>`, the same shape as The
Lost Age's map file and The Broken Seal's map asset 27.

**Proved, not assumed.** Colouring the decoded 512 bytes from the staging
buffer with the 16 colours at `0x08436798` reproduces Isaac's portrait exactly
as the status screen draws it -- skin, blue eyes, orange hair, the blue
surround. The palette fits the pixels, so this asset is this portrait.

### What remains, and why the path is clear

| | |
|---|---|
| the asset | **`0x08436798`** -- palette, then stream at `+0x20`. Confirmed |
| the decoded form | 512 bytes, 32x32 4bpp, as dumped from `0x030042EC` |
| the codec | ARM, bit-stream, `0x08015AFC` is its reader |
| how to read any of it live | `GSR_PC_WATCH` on `0x0801A2A4` / `0x0801A088` / `0x0801A5A4` |

So the remaining work is **ordinary porting against a known answer**: read
`0x08015AFC` and its callees, reimplement host-side as `djinn_tracker.h` did
for codec 3, and test each step against the pair (ROM `0x084367B8` in, those
512 bytes out). That is the difference between this and the four rounds
before it -- nothing is being searched for any more.

Two things still to pin down, neither of them blocking:

- **Which asset belongs to which character.** `0x08436798` is one entry; the
  town run saw `0x08436798` on the stack too, so the per-character table is
  in that neighbourhood. `GSR_PC_WATCH` on the worker, with the status screen
  moved between party members, enumerates it.
- **Whether the codec needs a table built in RAM.** A bit-stream decoder
  usually wants a tree, and `[0x03001F14]` -- the dispatch pointer -- reads 0
  at every frame boundary, so something is set up and torn down inside a
  single frame. If the tree is built in RAM from ROM, that is one more chase.
  `gs_text_encode.h` already handles per-block Huffman trees for this game's
  *text*, so there is precedent for how such tables are stored and found.

**The profile is Shape A after all**: an asset-table address, a codec, and a
palette that travels with the asset. All numbers, no pixels, no calibration
visit.

**The fallback this replaces, for the record.** Because the picture
is composed rather than stored, there is a second way to have it: **read the
finished portrait out of the game's own memory when a status screen is
visited, and cache it per character.** That is the "calibration visit"
dependency this project deliberately removed from the map palette
(`2026-11-29-map-palette.md`), so it is a step down in quality -- but it is
cheap, needs no reverse engineering at all, and the panel would show real
portraits for every character the player has looked at. Whether that trade is
worth making is a product decision, not this session's.

### What was blocked before, for the record What would unblock it:

1. **A session played normally with `GSR_VRAM_WATCH=1` set, opening the
   STATUS screen** -- the one that shows a character's face, not the
   top-level menu. The `[vram-write] DMA3 -> 0601xxxx ... src=0202xxxx` line
   plus its dumped source is the whole answer.
2. Or a savestate taken **one button press away from that screen**.

The screen matters more than the state: a town menu was reached and it
uploads no portrait.

From either, the next step is short: dump the EWRAM staging buffer the DMA
names, and brute-force the ROM for the stream that unpacks to **its**
contents. That also explains every miss so far -- each needle was taken from
video memory *after* the DMA, not from the staged form the cartridge holds.

That caveat is now **closed**: uploads are observable, and the watch has
dumped and decoded five of them. What is left is reaching the right screen.

Then: which record is which character, the format, the 4bpp tile unpack, and
OBJ palette bank 14 for the colours. Read from the player's ROM at run time,
never committed -- as the Djinn pictures already are.

**The premise is sound, and that was checked rather than assumed**: tiles
412..427 rendered with OBJ palette bank 14 are unmistakably Felix's face, the
same picture the menu shows. So every negative above is a real negative and
not a wrong needle.

The scanner is kept at `work/tmp/portrait/scan.cpp` (it builds standalone with
`g++ -O2`, scans the whole 16 MB in 0.4 s, and takes a needle file, an output
cap and an optional needle length), with `work/tmp/portrait-oam.py` for
reading the sprite out of a memory dump.

### Parity between the games, audited

Asked directly: is The Broken Seal done the same way, reusing the same code?
Audited line by line, and yes -- there was nothing left to port, because all
of it was written shared from the start.

- **`shared_game/map_panel.h` (830 lines)** and
  **`shared_game/party_status.h` (232 lines)** are one copy for both games:
  the composer, the resting panel, the `Paint` primitives, the frozen-ABI
  snapshot, the kept top-screen picture, the hold state, the F1 switch keys
  and the JNI entry point.
- The two `*_resting()` functions are **identical but for their own name**.
- The two `publish_from_bus()` bodies differ in **exactly two places**, both
  forced: The Lost Age reads BG1HOFS/BG1VOFS for the viewport rectangle while
  The Broken Seal pins it to the whole map (its console never scrolls -- see
  `2026-12-01-tbs-map-panel.md` §2), and each names its own map-number
  constant.
- The hold wiring in the two present hooks is **line for line the same**:
  the same `map_hold`, the same `have_top_keep` guard, the same `paint_top`
  branch, the same first-held-frame diagnostic. What differs around it is
  each game's own spell-hold condition, which was already different.

One asymmetry was found and removed: The Lost Age tested its map number as a
raw `0x428` in three places while The Broken Seal had `kMapNumber`. It now
has `tla_flat_map::kMapNumber` and `kWorldMapNumber` too, so the two games'
lines read the same.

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
