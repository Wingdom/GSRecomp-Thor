# The portrait codec, read and ported — 2026-12-02

The last missing piece of the bottom screen's party panel. Yesterday's note
(`2026-12-01-status-panel.md`) ended with four rounds of honest negative
results and a fifth section that had finally stopped searching: the asset was
found, the palette proved against the pixels, and the codec's bit-stream
reader identified at `0x08015AFC`. What was left was described there as
"ordinary porting against a known answer". It was, and this is what it came
to.

**Both games are done.** The faces are on the panel in The Broken Seal and in
The Lost Age, decoded from the player's own cartridge in memory on the first
frame a file is loaded, and **nothing is stored**. One decoder, in
`shared_game/`, for both — the codec, the container and the character order
turned out to be identical in the pair, so there was nothing to fork.

**And no new ROM address.** The only cartridge address this needs is each
game's asset table, which both already resolve for their map art:
`tbs_flat_map::asset_offset` (`GS_ROM(0x08320000)`) and `tla_rom::asset_offset`
(`TLA_ROM(0x08680000)`). The portraits are identified by their asset *number*,
the way `tbs_flat_map.h` rests the map's identity on asset 27. Nothing had to
be hand-maintained in `config/<rev>/address-overrides.toml`.

---

## 1. The codec

`0x08015AFC` in The Broken Seal, and it is **ARM code** while the rest of this
game is Thumb — which is why it read as nonsense until the disassembler was
told. It is a **bit-granular MTF nibble coder**: a move-to-front recency list
of the sixteen 4-bit pixel values, a prefix code for the position in that
list, and a unary run length. No Huffman tree, no arithmetic coder, and — the
thing that mattered most — **no table built in RAM**.

### The bit reader

```
08015AFC  push   {r5, r6}
08015B00  add    r5, pc, #0x28
08015B04  ldm    r5, {r2, r3}        ; 0xFEDCBA98, 0x76543210 from the pool
08015B08  mov    r5, #0xf            ; the nibble mask
08015B0C  mov    ip, #1              ; the bit buffer, sentinel only
...
08015B54  lsrs   ip, ip, #1          ; pop the low bit into C
08015B58  blo    #0x8015b40          ; the fast path: bit == 0
08015B5C  ldreq  ip, [r0], #4        ; buffer spent -> fetch a word
08015B60  rrxseq ip, ip             ; C (the sentinel) to bit 31, bit 0 out
08015B64  blo    #0x8015b40          ; the same test, after the reload
```

Bits come **LSB first out of 32-bit little-endian words**. The buffer carries
a **sentinel 1** above the data, so `lsrs` setting Z means the word is spent;
`rrxs` then reloads and puts the sentinel back at bit 31. That is why 32 bits
come out of each 32-bit word and not 31.

Two pieces of this are worth naming because they look like bugs and are not:

- The branch at `0x08015B58` and the one at `0x08015B64` **test the same bit**.
  The first is a fast path taken when no reload was needed; the second catches
  the case where the reload replaced the carry. Reading them as two separate
  bits produces a decoder that fails on the third symbol.
- At `0x08015B48`/`0x08015B4C` the bit test is `bhs` into the middle of the
  *other* read's reload. It is safe because the sentinel is always the highest
  set bit: the buffer can only reach 0 on a popped **1**, so the fall-through
  (bit == 0) can never need a reload.

The entry preamble at `0x08015B10` reads the source pointer's **low two bits as
a byte offset** and turns it into a bit position, so the routine can start
mid-word. Every portrait is word-aligned and takes the `beq` past it; the port
implements it anyway, for faithfulness. (That path also relies on the caller's
incoming carry being set, which is why it is not exercised here.)

### The symbol

`r3:r2` is a **16-nibble recency list**, initialised from the two literal-pool
constants `0x76543210` (positions 0..7) and `0xFEDCBA98` (8..15) — i.e. the
identity, 0..15. Every arm of the dispatch does a **pure move-to-front**: it
extracts the nibble at position *k*, shifts 0..*k*-1 up by one, and puts it at
the front. Verified arm by arm; `0x08015BCC`'s `ror r3, r3, #0x1c` is position
**7**, not 1 — it rotates nibbles *up*, which is the one place it is easy to
read backwards.

A symbol is:

1. **one bit.** 0 means *the front entry again* (k = 0). 1 means a coded
   position follows.
2. **the position**, by this prefix code (the branch tree at `0x08015B68`,
   bits in the order read):

   | code | k | code | k |
   |---|---|---|---|
   | `00` | 1 | `11110` | 9 |
   | `010` | 2 | `1111100` | 10 |
   | `011` | 3 | `1111101` | 11 |
   | `100` | 4 | `1111110` | 12 |
   | `101` | 5 | `111111100` | 13 |
   | `110` | 6 | `111111101` | 14 |
   | `11100` | 7 | `111111110` | 15 |
   | `11101` | 8 | `111111111` | **end of stream** |

3. **a unary run length**: 1 + the number of 0 bits before a terminating 1.
   That many pixels of the selected value. The run loop is unrolled into a
   "store twice" pair (`0x08015B44`/`0x08015B50`), which is what makes the
   first bit of the function behave as though a pair had just been written —
   so the stream may open with k = 0, the front entry, which is pixel 0.

After a run the decoder goes to the position code **directly**, never back to
the k = 0 test: k = 0 after a run would just be a longer run, so it is not
encodable.

### The output, and the step the panel skips

One **4-bit pixel per byte**, row-major. The stream self-terminates, so the
size is not carried anywhere: a portrait ends at **exactly 1024 pixels**
(32×32).

The game then packs those 1024 bytes into 16 8×8 4bpp tiles with
`0x08015D74`, eight pixels at a time, with a **merge-with-destination** path
(`mvns`/`ldrne`/`bicne`/`orrne`) that leaves the destination alone where a
pixel is 0 — which is how the five pieces the builder draws compose into one
buffer, and is why **pixel 0 means clear**. The 512 packed bytes then DMA to
object video memory. The panel wants pixels rather than tiles, so it stops
before this; it honours pixel 0 as clear anyway, although no portrait in
either cartridge uses it (all 17 are fully opaque over indices 1..15).

The 0x608-byte buffer the entry at `0x0801A2A4` allocates now reads plainly:
0x400 for the 1024 unpacked pixels, 0x200 for the packed tiles at `+0x400`,
and the copy at `0x0801A2D2` sends exactly those 0x80 words.

---

## 2. How each claim was verified

### The oracle, and it matched first try

Known packed input (ROM `0x084367B8`) against known correct output: the 512
bytes The Broken Seal staged at IWRAM `0x030042EC` and DMA'd to object tile
264 on Isaac's status screen, dumped yesterday with `GSR_VRAM_DUMP` from
`work/states/tbs.state7`.

Decode `0x084367B8` → 1024 pixels → pack with `0x08015D74`'s tile order →
**byte-identical to all 512**. No partial credit and nothing to tune.

### 35 independent confirmations

The decoder was then run over every entry of both games' containers:
**26 of 26** in The Broken Seal and **9 of 9** in The Lost Age decode to
exactly 1024 pixels and end on the end-of-stream code. A misread format does
not survive 35 streams terminating on the pixel.

Rendered with their own palettes they are the faces they should be: The Broken
Seal's entries 0..7 are **Isaac, Garet, Ivan, Mia, Felix, Jenna, Sheba,
Piers**, then Djinn, summons, Kraden and NPCs; The Lost Age's 0..7 are the
same eight in the same order.

### The negative control

The validity test is sharp, not generous: **448 of 448** arbitrary 4-byte
offsets across `0x08436000..0x084366FF` are refused. "Decodes to exactly 1024
pixels" is therefore a real test of having found a portrait, which is what the
port leans on when a cartridge revision does not match.

`work/tmp/portrait/test_portrait.cpp` is all three checks in one standalone
binary against `shared_game/portrait.h` (`g++ -O2 -std=c++17`); it prints
`ALL OK`.

---

## 3. The container — and the code path that was a red herring

`0x08436798` is **not** in any pointer table; a search of the whole cartridge
for the word finds zero hits. It is **0xA0 bytes into asset 240** of the table
at `GS_ROM(0x08320000)`.

Asset 240 is a container: a table of **u16 offsets from its own base**, one per
character id, 0 where there is no portrait. Entry 0 is `0x00A0`, which is
Isaac. Each entry is then `<16 BGR555 colours (32 bytes)><packed stream>` — the
same `<palette><packed picture>` shape as The Lost Age's map file `0x24` and
The Broken Seal's map asset 27, which is the third time that layout has turned
up in this project.

| | The Broken Seal | The Lost Age |
|---|---|---|
| asset table | `GS_ROM(0x08320000)` | `TLA_ROM(0x08680000)` |
| container asset | **240** (`0x084366F8`) | **470** (`0x0895BB58`) |
| entries that decode | 26 | 9 |
| the party's ids | 0..7, slots 8..15 zero | the same, plus a ninth past them |

**A correction to yesterday's reading of the builder.** The note said the asset
pointer reaches the worker as `table[record[+6]]`, from the sequence at
`0x0801A0EC`:

```
0801A0EC  ldr  r3, [pc, #0x19c]   ; 0x604
0801A0F4  ldrh r3, [r1, #6]       ; a picture id out of the character record
0801A0F6  ldr  r2, [pc, #0x19c]   ; 0x08029EE4
0801A0FA  ldr  r3, [r2, r3]
0801A0FE  str  r3, [r2]           ; [context + 0x604] = the asset pointer
```

That is real code and it does write `[context + 0x604]`, but `0x08029EE4`
resolves to a table of pointers into `0x0802Axxx` — one of the builder's other
four pieces, not the face. Every pool constant in `0x0801A088` points into
`0x0802xxxx`. So **the builder was the wrong place to look for the portrait's
address**, and chasing it further would have cost another round.

What found it instead was two cheap structural searches, neither of which
needed the game to be running: every word in the cartridge pointing into
`0x0843xxxx`–`0x0845xxxx`, clustered, gave **one** 26-entry run at
`0x08320390` — which is `0x08320000 + 4 × 228`, i.e. the asset table itself;
and the first halfword of asset 240 is `0x00A0`, the offset Isaac's palette
sits at. Two minutes against the hours the call chain had already taken.

The lesson is the one this project keeps relearning in the other direction:
the call chain was worth reading for the **format** — it is what identified
`0x08015AFC`, which nothing structural would have found — and worth nothing for
the **address**, which the data's own shape gave up immediately.

### The dispatch pointer, which never had to be read

`[0x03001F14]` — the codec function pointer the worker calls through
`0x080072F0` — was yesterday's named next step, because it reads 0 at every
frame boundary and `GBARECOMP_MEM_DUMP` only fires there. **It was never
needed**, and the worker's own literal pool says why:

```
0801A650  08015afc    <- the codec
0801A654  03001e50    ; + 0xC4 = 0x03001F14, the dispatch pointer
0801A658  00000604    ; the context offset the asset pointer sits at
0801A660  08015d74    <- the tile blitter
0801A64C  040000d4    ; the DMA registers
```

The worker at `0x0801A5A4` holds the addresses of **both** routines this
session ported, eight bytes apart, and `0x03001E50 + 0xC4` is exactly the
`0x03001F14` yesterday's note named — so the arithmetic behind that address is
confirmed too. That is static confirmation on top of the oracle, from the
cartridge alone. No hook was written and `GSR_PC_WATCH` was not used this
session.

---

## 4. What carried over to The Lost Age, and what did not

**Everything carried over.** This was not the expectation — yesterday's note
records several things that did not travel between these games — so it was
tested rather than assumed, and the first probe settled it: the palette at
`0x0895C2A0`, plus `0x20`, decodes to exactly 1024 pixels with no change to the
decoder at all.

- **The codec is the same.** Same bit order, same prefix code, same initial
  list. Nothing is parameterised per game.
- **The container is the same shape**, at a different asset number.
- **The character order is the same.** The Lost Age's entry **4** is Felix —
  which is exactly the portrait `work/states/tla.state2` has resident at
  object tiles 412..427, the picture every negative result yesterday was
  measured against. The id the panel already reads from the party order is the
  index, with nothing in between.

One correction to yesterday's hypothesis, which cost nothing because it was
checked first: the `ff 02` that follows each of the three palettes is **not a
two-byte header**. It is the first two bytes of the packed stream. The shape is
`<32-byte palette><stream>` with nothing between them, exactly as The Broken
Seal's is.

**`GSR_PC_WATCH` on The Lost Age is still unproven**, and is still worth
knowing about for other work — but it is no longer on the portrait's path, so
it was left alone rather than investigated for its own sake. The host-side port
uses no hook in either game.

---

## 5. What was built

| file | what changed |
|---|---|
| `shared_game/portrait.h` | **new.** The codec, the container reader, and the per-session cache. One copy for both games. Its header comment is the format. |
| `shared_game/map_panel.h` | `RestingMember` gains `hero` (the character id, -1 when unknown). `compose_resting()` draws the face at the left of each row. |
| `shared_game/party_status.h` | sets `hero`, and primes the cache from the bus it already holds. |
| `The Broken Seal/src/tbs_map_panel.h` | installs `tbs_flat_map::asset_offset` + asset 240. |
| `The Lost Age/src/tla_map_panel.h` | installs `tla_rom::asset_offset` + asset 470. |

The decode runs **once per session**, on the first frame with a file loaded —
not per frame. It is primed in `party_status::read`, which is the side that has
the bus, so the composer stays as free of the machine as the rest of
`map_panel.h`; the composer reads a cache and knows only `hero`.

**Reserved, not conditional.** The portrait slot is drawn at the left of every
row whether or not a face decodes, so a revision whose container was renumbered
gets rows that still line up rather than a second layout. The frame is drawn
empty in that case. **Never another character's face** — the -1 rule the rest
of the panel follows. Layout: the slot scales to the row, which comes out at 4×
(a 128 px face) on both games' panels, and the existing text and gauges moved
right by its width. The four equal party rows and the reserved Djinn row are
untouched.

---

## 6. Verified

- **The oracle**: byte-identical, 512 of 512. §2.
- **The party panel does not regress.** `work/tmp/party-check.sh`, five
  savestates: The Lost Age's three members and The Broken Seal's two all still
  read, and `tla.state2` still agrees with the game's own menu — Felix, Lv 5,
  Squire, HP 77/77, PP 27/27. Garet is 22/45 on `tbs.state3` against 45/45 on
  `tbs.state2`, so the gauges are still live.
- **The map panel does not regress.** `work/states/tla.state7`'s panel is
  **`8bef0085…`**, byte-identical to every previous run.
- **The faces are right, in both games.** `work/tmp/panel-dumps.sh`:
  `tbs.state3` draws Isaac and Garet beside their own rows; `tla.state1` draws
  Felix, Jenna and Sheba beside theirs. Each face matches the character its row
  names, which is the check that the id is the index and not merely a number
  that happens to be in range.
- **Both games build.** The Broken Seal and The Lost Age, clean.
- The panel captures themselves are not kept.

---

## 7. On the device

The Thor was attached (`b063d8b9`) throughout, and this went as far as it can
go without a controller:

- The APK was **built, installed and the engine symlinks re-pointed** to the
  new install hash (§4 of the README).
- The launcher was driven to The Lost Age by synthetic taps and **the game
  ran**: `GSR_THOR_PANEL` publishing at ~6 generations a second,
  `rom=19524427`, no `FATAL`, no `signal 11`, no tombstone.
- The bottom screen was captured and shows **PARTY STATUS / WAITING FOR A
  SAVED GAME / PRESS R FOR THE MAP** — the correct placeholder, because no file
  is loaded (`party=0,0(0)` in the log). So the new code path is live on the
  device and does not crash or disturb the panel.

What cannot be done from here is the last step: **a session like this cannot
load a save** — `input keyevent` does not reach the guest (`thor/README.md`
§5) — and the panel only draws a party while a file is loaded, by design.

**Closed the same day.** The owner looked, in both games, and the panel shows
and hides the party as it should. Getting there first required fixing the
"a file is loaded" gate, which the portraits had just made unmissable — §8.

Everything else is settled on the desktop. There is no reason to expect a
difference — the decode is host-side arithmetic over cartridge bytes, with no
dependence on the renderer, the display or the launcher, and the same binary
produced the captures above — but it is the panel's first new *picture* since
the map, and the device has twice now caught something the panel's own picture
could not.

---

## 8. The gate the portraits exposed, and the second time it was measured wrong

The portraits went on the panel and the owner immediately found a bug that had
been there since the party panel shipped — the faces just made it unmissable.
**The bottom screen showed Felix and Jenna, with portraits, on the game's own
New Game / Continue screen**, before anything had been loaded.

This is the third time a gate on this panel has been wrong, and all three
failed the same way: a plausible test was reasoned about instead of measured.
§3b of `2026-12-01-status-panel.md` records the first two.

### What it was

`party_status::read` takes a `running` flag from each game, and both games
computed it as **map number non-zero**. The previous session's note says why
that was chosen: the title screen reads 0 and the in-game menu reads 2.

Both of those measurements are correct. The gap is that **nobody measured the
screen in between.** `tla_flat_map.h`'s own comment asserted that 0 "is what
the title screen, the file select and the save list read", and that assertion
was never tested. The file select does not read 0.

### How it was measured, since this screen cannot be reached from a script

Scripted input will not pass The Lost Age's title reliably. Four runs with
discrete START presses at different frames either stuck on PRESS START or
skipped straight to New Game name entry; one run out of four did catch a
79-frame window where the gate opened on a cold boot with no file at all
(`[gate] map=0x1 running=1`, then `[party] 2: Felix … Jenna …`), which proved
the bug existed but could not be reproduced on demand. That is the limit
`thor/README.md` §5 already names.

So it was measured **on the device**, without a savestate: a temporary
diagnostic in `tla_map_panel.h` logged the gate's inputs to
`GSR_THOR_PANEL` and, the first time the gate opened, wrote the guest's EWRAM
and IWRAM to the app's own files directory. The owner walked to the screen
once; `adb` pulled 288 KB of guest memory from the exact failing frame. That is
a recipe worth keeping: **a one-shot memory dump from inside the panel, pulled
with `run-as … cat`, is a savestate substitute for anything the owner can reach
and a script cannot.**

What it said:

```
gate map=0x1 room=1 joined=0x30 order=4,5,0,0 running=1
```

### The numbers

| screen | map | room | joined |
|---|---|---|---|
| title | 0 | 0 | 0x30 |
| New Game name entry | 0 | 0 | 0x30 |
| **New Game / Continue menu** | **1** | **1** | 0x30 |
| 13 savestates: field, in-game menu, shop, battle, world map, overworld map, town, status screen — both games | **2, 5, 7, 11** | 2, 5, 7, 11, 510 | 0x70 / 0x03 |

Nothing in play reads below 2, and **both games independently use 2 for the
world map** (`kWorldMapNumber`, already in both flat-map headers), with The
Lost Age's credits flyover at 3. So 0 and 1 belong to the title-and-menu
sequence and the map number is usable as a **threshold**, which is what it is
now: `kFirstPlayableMap = 2`, defined in each game's flat-map header with this
measurement beside it, and the two panels' gate lines read
`reg(ewram, kMapNumber) >= kFirstPlayableMap`.

### Five other candidates, all measured wrong

Worth recording so the next person does not re-derive them:

| candidate | why not |
|---|---|
| room number (`0x02000420` / `0x02000400`, already measured for autosave) | reads **1** on that menu, same as the map number |
| `challenge_mode.h`'s field context word | `0x02030000` on every pre-game screen *and* in play, and **0 in battle** — a pointer, not a flag |
| the joined flags | **0x30 on all three pre-game screens**, which is also a legitimate early save |
| the record name bytes | Isaac/Garet/Ivan/Mia populated identically pre-game and in play |
| a brute-forced "in play" word | words that are 0 on all three pre-game screens and set in every play state leave **15 177 candidates**, and none of the plausible ones is reachable from a ROM literal pool, so its meaning cannot be read out of the code. Picking one would have been a guess |

There is also no event to latch on: the tree's only load hook
(`set_savestate_load_hook`) is for *savestates*, not save files, and no
playtime counter is measured anywhere.

### Verified

- **The owner checked both games on the Thor** and both show and hide the
  party as they should — which also closes the one gap this fix shipped with,
  since The Broken Seal's own title menu was never captured here (its cold boot
  reads map 0, and the code path is identical, but that was convention rather
  than measurement until the owner looked).
- A cold boot now publishes **no party at all**, where it used to publish
  Felix and Jenna.
- All five savestates still read, `tla.state2` still agreeing with the game's
  own menu.
- All four panel dumps byte-identical, `tla.state7` still `8bef0085…`.
- Both games build; the diagnostic is removed from the tree.

### The lesson, stated plainly

The panel's three gates have now each been wrong once, and the pattern is the
same every time: **the screen between the two screens you measured is the one
that breaks it.** Title and in-game menu were both measured; the menu between
them was not. When a gate is a threshold on a game-state number, measure the
whole sequence the player walks through, not its endpoints.
