# Dual-screen Golden Sun — the path, easiest first

Each item is written to be spun off into its own session. Every one names
what is already proven, what is unknown, and how you know it is done.

**Templates.** [PokeDaisy](https://github.com/lidor30/pokedaisy) is the shape
we want: game on top, a permanent companion below — map, party, items, stats,
guide — never a popup. [Golden Sun: Dark Dawn](https://goldensunwiki.net/wiki/General_Gameplay_Concepts_and_Troubleshooting_(DS_titles))
is the content template, and it chose differently than we did: **its map is on
the TOP screen (Y toggles it), and the bottom screen's resting state is party
status plus Djinn on standby**, with four element icons counting standby Djinn
in the corner. Its menu is Settings, Travel Log, Psynergy, Djinn, Items,
Status, Encyclopedia, Djinn Guide and Atlas; the stylus navigates menus,
drags Djinn and party members to reorder them, and aims utility Psynergy.

## Already working

- [x] APK builds on Linux (`build_apk.py` ported)
- [x] The Broken Seal builds on Linux (`gs_build.sh`; upstream ships no path)
- [x] Panel owns display 1 from inside the game's APK, survives process handoff
- [x] Native snapshot → JNI → `Bitmap`, live on device
- [x] Whole 512×384 world map on the bottom screen at 2× (The Lost Age)
- [x] Per-BG and per-sprite-priority suppression, reachable on the device in
      both games (F1 > Video > Layers)
- [x] Layer map measured: menu = BG0 (93%), battle UI = BG0, R-map = BG1
      (98.6%), shop spread across all four, field = BG3 + BG2 — and
      confirmed to describe the player's screen, not just the raster
- [x] Sprite priority measured: 0 = interface, 1 = map marker, 2 = actors,
      3 = scenery — in all six scenes

---

## Tier 1 — easy, mechanics already proven

- [x] **Fix the map palette.** Colours were wrong until the map screen was
      visited once, because the BG palette only holds the map's own colours
      while the map is displayed. The map file carries its own 240 BGR555
      colours between its header and row 0, so load those instead
      (`tla_flat_map::map_palette`, no new ROM address). Verified: the
      cold-boot panel is byte-identical to the field panel, and identical to
      the map-screen panel outside the viewport rectangle and marker.
      See `thor/notes/2026-11-29-map-palette.md`.
- [x] **Player marker on the map.** Not from OAM in the end: the priority-1
      sprite on the R-map is the CURSOR the player steers, not the party —
      it only starts on the party. The marker comes from the party's live
      world position (EWRAM 0x02030D5E/0x02030D66) projected onto the map,
      `map = (world - origin) / scale` measured from 28 anchors to within
      half a pixel; off the world map the last position is held. Verified on
      the Thor: walking moves it, dragging the map cursor does not.
      See `thor/notes/2026-11-29-player-marker.md`.
- [x] **Panel chrome.** Location name, coins, play time in a status strip.
      Done 2026-12-07: place in the header, coins and H:MM play time at the foot,
      as the game's Continue screen shows them; play-time counter and area-text
      base read from the game's own save-header builder and file picker.
      See `thor/notes/2026-12-07-panel-chrome.md`.
- [x] **Remove the last env-var gates.** `GSR_MAP_PANEL` and
      `GBARECOMP_HIDE_BG` / `_OBJ` / `_OBJ_PRIO` are now F1 settings
      (Video > Layers, and Game > "Save bottom panel frames"); the variables
      still override when set. Verified hiding a layer on the Thor.
      See `thor/notes/2026-11-29-layers-settings.md`.
- [x] **Quieten the panel log.** `panel failed` is reported once per process
      and then counted; a different failure still reports at once.
- [x] **The panel works in BOTH games** (2026-12-01). It was The Lost Age's
      only. The composer, the published snapshot and the JNI entry point are
      now `shared_game/map_panel.h` with the geometry arriving in a
      `gsr::map_panel::View`, so the two maps need not be the same size; each
      game keeps its own reader, because they are not the same construction.
      **`gbarecomp::WorldMapSource` is not the source for either** — it is the
      affine overworld (tile indices over a 1024²/512² grid), not the flat map
      screen's pixels, so the one-code-path shortcut the roadmap would have
      assumed does not exist. The Broken Seal's map is **240×160 at 5×**, one
      packed cartridge asset (27 of the table at `0x08320000`, already a known
      address, so **no new ROM address**) carrying its own 224 colours ahead of
      the picture — the same palette trick that fixed The Lost Age. Its console
      shows the whole map, so there is no viewport rectangle; the marker comes
      from EWRAM `0x02030CDA`/`0x02030CE2` projected with scale `256/15` and
      `256/10`, measured from **152 anchors covering nearly the whole map** to
      within **0.508 px**. Verified on the desktop: cold boot matches the
      cartridge in all 960 000 pixels, walking moves the marker, steering the
      in-game map cursor does not, and The Lost Age's panel is byte-identical
      to its pre-change dumps. **Verified on the Thor**: The Broken Seal's map
      is on the bottom screen at its title screen, before a save is loaded or
      the map is ever opened; the marker tracks the party and ignores the
      cursor; The Lost Age is unaffected; both panel sizes reach Java; the
      game holds 60 fps. The device also found a defect the panel's own
      picture could not show — see the note's §6.
      See `thor/notes/2026-12-01-tbs-map-panel.md`.

## Tier 2 — read-only panels (the Dark Dawn resting screen)

Each needs its address measured, then published through the existing
snapshot. **Always via `gs::rom()`, never a raw USA address** — that is what
buys Reloaded and the nine other revisions for free.

- [x] **Party status** (2026-12-02) -- **including portraits**.
      HP/PP with gauges, level, class and name for the active party, in the
      game's own party order, on the bottom screen's resting panel in both
      games. `shared_game/party_status.h` reads it,
      `gsr::map_panel::compose_resting` draws it. Verified against the game's
      own menu, which displays exactly this data: `work/states/tla.state2`
      shows **Felix, Lv 5, Squire, HP 77/77, PP 27/27** and the panel
      publishes the same, with `members=3`. Three party configurations across
      the pair, including the owner's own save on the Thor. The class names
      decode from the cartridge to Squire, Flame User, Wind Seer and Guard --
      a third source agreeing, by a different path from the numbers.
      **Only while a file is loaded**, and getting that right took two
      goes. The game sets up a party behind its own title screen, and the
      panel showed it there until the map number became the test. "Map
      number non-zero" was then wrong too: the game's own title menu -- the
      New Game / Continue screen -- reads map number **1**, so the panel
      published Felix and Jenna (HP 78/78, PP 44/44) over a screen where
      nothing had been loaded. The owner caught it on the Thor once the
      portraits made it unmissable. The test is now the map number naming a
      real location (`kFirstPlayableMap`, 2 in both games): measured 0, 0 and
      1 on the three pre-game screens against 2, 5, 7 and 11 across thirteen
      savestates covering field, menu, shop, battle, world map, overworld
      map, town and status screen. Five other candidate tests are measured
      wrong in the notes, including the room number and the field context
      word.
      **Portraits are DONE** (2026-12-02), in both games. The codec is The
      Broken Seal's **`0x08015AFC`** -- ARM code in an otherwise Thumb game,
      a bit-granular **move-to-front nibble coder**: a 16-entry recency list
      seeded from two literal-pool constants (so **no table is built in RAM**),
      a prefix code for the list position, and a unary run length, ending on
      its own end-of-stream code at exactly 1024 pixels. Ported host-side into
      `shared_game/portrait.h`, **one copy for both games** -- the codec, the
      container and the character order are identical in the pair.
      The asset is a **container indexed by u16 offsets from its own base**,
      one per character id, each entry `<16 BGR555 colours><packed stream>`:
      asset **240** of `GS_ROM(0x08320000)` in The Broken Seal and asset
      **470** of `TLA_ROM(0x08680000)` in The Lost Age, both tables the map art
      already resolves. **No new ROM address**, and a portrait is identified by
      its asset NUMBER as the map is.
      Proved against an oracle, not by eye: the decoder's 1024 pixels, packed
      with the game's own tile blitter (`0x08015D74`), are **byte-identical to
      all 512** bytes The Broken Seal staged at IWRAM `0x030042EC` and DMA'd to
      object tile 264 on Isaac's status screen. Then **35 of 35** entries
      across the two containers decode to exactly 1024 pixels and render as the
      right faces, while **448 of 448** arbitrary offsets are refused -- so the
      size test is a real test. Entries 0..7 are Isaac, Garet, Ivan, Mia,
      Felix, Jenna, Sheba, Piers in both games, which is the order the party
      records already use, so the id the panel reads IS the index.
      One correction worth keeping: the `ff 02` after each Lost Age palette is
      **not** a header, it is the first two bytes of the stream; the shape is
      `<32-byte palette><stream>` with nothing between.
      See `thor/notes/2026-12-02-portrait-codec.md`.

      *The four rounds of negative results below are kept as the record of the
      hunt, and because two of their findings -- the call chain that named the
      codec, and the oracle the VRAM dump produced -- are what made the port
      possible. Their forward-looking guidance is superseded.*
      The brute-force rig was built and run rather than merely planned, and it
      does **not** find the picture, which was itself the finding: Every ROM offset, four codecs (the game's own two
      plus the BIOS's LZ77 and RLE), six needle forms -- the tiled block and
      windows of it, linear rows in both nibble orders, nibbles swapped, and
      one byte per pixel -- and a search of EWRAM/IWRAM/VRAM for a staged
      copy. Nothing. The block occurs once in all of video memory.
      What IS known: OAM entry 0, **x 8 y 48, 32x32, priority 0, 4bpp, OBJ
      palette bank 14, object VRAM tiles 412..427**, 14 colours (indices
      2..15); and **the palette is in the ROM uncompressed at `0x0895C2A0`,
      `0x0895EED0` and `0x0895F5AC`**, each followed by `ff 02` and packed
      data, two of the three identical -- a `<16 colours><packed picture>`
      record in a fifth format none of the four codecs accepts.
      **The builder hook is done and ruled the asset tables out.**
      0x08021FA4 itself cannot be hooked (the engine's observer fires at
      function entries; that address is mid-function), so the vantage point
      is the allocator's result one instruction earlier, where the caller is
      the builder and its registers are reachable through the documented push
      layout -- `TLA_PORTRAIT_TRACE=1`. Result: **no register holds a ROM
      pointer**, the artwork is reached through a 0x18-stride EWRAM record
      pointing into the sprite tables at `0x0830xxxx`, and **the portrait is
      not a builder grant at all** -- every allocation while the menu opens
      is one of three 1024-byte field-sprite grants at tiles 428/460/492
      (OAM entries 8-10), never the portrait's 0x3380.
      Codec 3, the field-sprite format itself, was then added to the scanner
      and also misses. The picture is **produced, not copied** -- most likely
      re-indexed into bank 14 as it is written, which no byte needle can
      match. The premise was checked, not assumed: tiles 412..427 with bank
      14 render as Felix's face.
      **The VRAM hook is done too** (`TLA_VRAM_WATCH`), and it settles the
      mechanism: the observer does fire for every CPU store (proven -- it
      catches IWRAM code), **almost nothing reaches object video memory as a
      store** (two in 300 frames, an IWRAM routine clearing a field sprite),
      and graphics arrive by **DMA3 from EWRAM staging buffers** (a room load
      shows a long run of them, all sources `0x0202xxxx`, all from
      `pc=0x0802CC3E`). So the chain is ROM -> unpack -> EWRAM -> DMA -> VRAM.
      The portrait is **not** rewritten when the menu selection moves, so it
      is uploaded when the menu OPENS -- and that is the one thing a scripted
      session cannot reliably reach (README §5).
      **The Broken Seal's town savestate moved this on** (2026-12-02). The
      watch is now shared (`shared_game/vram_watch.h`, `GSR_VRAM_WATCH`, both
      games) and **proven end to end**: `tbs.state3` opens its menu on START
      (found by comparing a window shot per button against a no-input
      baseline -- start 35.08% of the screen, select/a 22.07%, b/l/r 0.00%),
      uploads then appear, `GSR_VRAM_DUMP` writes their staged source bytes,
      and the content decodes. So "the hook may never see an upload" is
      **closed**.
      It also found a bug that was hiding transfers **in both games**: the
      dedup array held 64 entries and a menu opening fills it with clears and
      background uploads before reaching the interesting traffic. Widened to
      (pc, src, dst) and 512 entries, the same run reports five transfers
      where it had reported none -- so every earlier negative from this watch
      was suspect and the Lost Age sweeps were re-run.
      What a town menu uploads, decoded: obj tile 420 from **ROM
      `0x080310A4`, uncompressed** (the menu's arrows), and four from one
      EWRAM buffer refilled between transfers (three item icons and rendered
      text). **No face** -- so a town menu is a menu, just not one that draws
      a portrait; and `0x080310A4` proves some sprite art IS stored verbatim,
      so "produced rather than copied" is a property of portraits and not of
      this game's sprites generally.
      **The status screen was then reached** from `tbs.state7` (the owner's,
      one A press away) and the upload is caught: twelve transfers from
      `pc=0x08004016`, one from ROM `0x080AEA4C` (the UI arrows again) and
      **nine from IWRAM `0x030042EC`, which is the portrait** -- the dumped
      source renders as Isaac's face. The staged form is the finished 4bpp
      tile form, and five codecs plus a raw search over the whole Broken Seal
      ROM find nothing that unpacks to it. So **the picture is composed at run
      time, in both games** -- settled, and confirmed in the second game
      against the staged bytes rather than video memory.
      **The last link is what writes `0x030042EC`, and this instrumentation
      cannot name it**: IWRAM stores take the engine's fast path, which emits
      no trace event, and the purpose-built
      `g_runtime_fast_iwram_write_observer` carries **no PC** -- only
      (address, size, phase). Naming the routine needs instruction-level
      tracing of a different kind, which is its own piece of work.
      (Both of those are moot: the picture was not composed out of nothing but
      decoded by a codec dispatched per record, `0x030042EC` is written by that
      codec, and the host-side port needs no hook, no guest call and no
      calibration visit.)
      The earlier savestate sweeps, kept because the measurements are the
      reason: From `tla.state2` (menu open) six buttons held 30 frames
      over 570 frames upload nothing; from `tla.state1` (field) six more over
      760 frames upload nothing **and open no menu** -- window shots show the
      field unchanged. Input is fine: R opens the overworld map from that same
      state. Both states are on the **world map** (map number 2), and this
      session does not know the button that opens the main menu.
      (Superseded: `tbs.state7` reached the status screen and the dumped
      staging buffer became the oracle the port was tested against. The needles
      missed because the format is the codec above, which no byte-aligned
      search can match.) Scanner at `work/tmp/portrait/scan.cpp` (five codecs,
      `--probe` mode); the codec's own test is
      `work/tmp/portrait/test_portrait.cpp`.
      See `thor/notes/2026-12-01-status-panel.md` §3b.
      **No reverse engineering needed** for the rest (2026-12-01): every value is already
      measured and installed in both games. Records `0x02000520` (TLA, 8
      heroes) / `0x02000500` (TBS, 4), stride `0x14C`; name +0x00 (14 bytes),
      level +0x0F, HP share +0x14, max HP +0x34, max PP +0x36, HP +0x38,
      PP +0x3A, Djinn bits +0xF8 and counts +0x118, class +0x129. Who is in
      the party: joined bits `0x02000040`, order bytes `0x02000458` (TLA) /
      `0x02000438` (TBS), `joined_count()` of them meaningful — all of it
      already carried by `gsr::challenge::game`, which both runners install.
      Class names `TLA_TEXT(0xB63)` / `gs::text(0x741)` + class index.
      **No new ROM address**, so nothing to hand-maintain in
      `config/<rev>/address-overrides.toml`. Read back from the owner's
      savestates and self-checked two ways (Djinn popcount == the count byte;
      HP share == 0x4000 at full HP). The portraits **were** the exception, and
      they turned out to be a cartridge search like The Broken Seal's map
      asset after all -- the same asset tables, found the same way (above). A
      character whose portrait does not decode keeps its reserved slot empty,
      never another face. So this is a presentation job.
      See `thor/notes/2026-12-01-status-panel.md` §3.
- [x] **Djinn on standby**, four element counts in the corner, Dark Dawn's
      exact idiom. Done 2026-12-08: standby = owned (+0xF8) and not set
      (+0x108), summed over the joined party, checked against the game's Djinn
      screen. See `thor/notes/2026-12-08-djinn-standby.md`.
- [x] **Items / inventory** list per character. Done 2026-12-07: tap a member's row on
      the party panel; Back or a tap off the list returns. Slots, names and the
      equipped bit were already read upstream (save editor); the item icon table is
      found from the Psynergy one, no new address. See `thor/notes/2026-12-07-party-items.md`.
- [x] **Psynergy** list with PP costs. Done 2026-12-07: Psynergy tab on the
      member page, the game's own field Psynergy list (0x080FD6F0's rule) with
      icon, name and PP, in its order; class/Djinn changes follow. See
      `thor/notes/2026-12-07-psynergy.md`.
- [x] **Equipment / gear**. Done 2026-12-07: Equipment tab on the member page,
      what the game's hold-R "View equipment" shows (Weapon/Head/Shield/Chest by
      item type; Lv, Attack, Defense, Agility, Luck). See
      `thor/notes/2026-12-07-equipment.md`.
- [x] **Decide map placement — DECIDED 2026-12-01 by the owner. Do not
      reopen.** Dark Dawn puts the map on TOP and status below; **we do the
      opposite.** The bottom screen's resting state is **party status** (plus
      Djinn on standby), and **the map is summoned, not permanent**. The
      summon button is **the R trigger — the same button the game itself
      already uses to open its map**, which is the owner's idea rather than
      Dark Dawn's and is what makes it cheap: *the game keeps handling R
      itself*. We never synthesise or intercept input, so none of Tier 4's
      desync risk applies; we only change what each screen draws in response
      to a state the game entered on its own. Detect that state from guest
      memory (TLA `tla_flat_map::is_map_screen` + `tla_world_map` on EWRAM
      `0x428`; TBS tests EWRAM `0x408 == 2`), never from input.
      **One thing the decision did NOT settle**, and it is the next question
      anyone picking this up must answer first: see the open item below.
- [x] **Decide whether R suppresses the top screen's map -- ANSWERED
      2026-12-02: neither. The top screen HOLDS THE LAST FIELD PICTURE.**
      Suppression cannot work (nothing underneath) and re-rendering cannot
      either (the map takes all 48 KB of background video memory; 2-3% of the
      field's tilemap region survives against a 76% control between two real
      field scenes). So the top screen keeps the console's own last picture
      of the field for as long as the map is up -- which is what The Lost Age
      already did for Retreat's native map, on the same code path. It costs
      animation, not the picture, and the player cannot walk while the map is
      open anyway. Verified in pixels in both games: The Lost Age's held top
      screen is the field, 99.18% different from the game's map and frozen to
      0.000% across 20 presents; The Broken Seal gives an 87-frame frozen run
      across 120 consecutive framedumps, 100.00% different from the same
      frames with the switch off. F1 > Game > "Keep the field on the top
      screen", on by default. See
      `thor/notes/2026-12-01-status-panel.md` §3a.
      The original question, kept because the measurements are the reason:
- [x] ~~**Decide whether R suppresses the top screen's map.**~~ The design
      assumed the top screen could keep showing the game once the game's own
      map overlay was hidden. **It cannot.** Measured 2026-12-01 in both
      games, under launcher conditions and byte-identical bare: hiding BG1 and
      the map's own priority-0/1 sprites on the R-map leaves **38 400 of
      38 400 pixels of backdrop**, one colour. The field is not behind the
      map — the game leaves mode 2 and turns BG2/BG3 **off in DISPCNT**, so it
      has stopped being drawn, and suppression can only subtract layers, not
      restore one. (The pause menu is the opposite case and still holds: 176
      colours of live field under BG0, same rig.) So two options, and it is a
      product decision:
      **(i)** leave the top screen as the game drew it — R still shows the
      game's own map up top, and the bottom screen *also* swaps to our
      whole-Weyard map with the party on it. No suppression at all, so no
      layer can get stuck hidden, and the top screen is never worse than the
      game as shipped. **Recommended.**
      **(ii)** suppress anyway and accept a black top screen while the map is
      up — the DS arrangement in shape, at that price.
      Either way the bottom-screen half of the R-toggle is unaffected and is
      the cheap proof of the idea. Everything in Tier 2's party panel waits on
      nothing here; only the suppression does.
      See `thor/notes/2026-12-01-status-panel.md` §1 and §2.

- [x] **Temporary members on the party panel** (2026-12-17, trip bug).
      Jenna joins in the prologue (TBS id 5, joined flag and order byte
      set) but the panel only took ids below Challenge Mode's 4 heroes; it
      now takes the game's 8 records. File 7 (Sol Sanctum): Isaac, Garet,
      Jenna. Kraden is no record and stays off.

- [x] **"R: MAP" only where R opens a map** (2026-12-17, trip bug). The
      party panel's hint shows only while the party is on the world map
      (the projection the top-screen keep uses); towns, dungeons and battle
      leave it out. Trip files: World Map R = map, Vale and Sol Sanctum R =
      nothing, hint 3760 / 0 / 0 gold px.

- [x] **R map on the Thor: top screen whole** (2026-12-17, trip bug). With
      no latch (Android) the kept field was drawn by render() from
      end-of-frame registers; the world map changes them mid-frame, so its
      lower half was noise. It is now drawn from the VBlank capture's
      per-row registers. Desktop, forced to that path (GSR_KEEP_RENDER=1):
      TBS file 9, 32 544 -> 4 288 px from the latch (cloud tint, top half);
      TLA state1, 0 px. **Not the cause on the Thor:** a keep taken during
      R's close-in (black rows from both edges) held a band. Keeps with a
      black top or bottom row are refused now, and the desktop card path
      keeps from the captured rows too. Thor: 3 of 3 whole
      (`thor/notes/2026-12-17-trip-bugs.md` §4).

- [x] **Menu close: no party window on the top screen** (2026-12-17, trip
      bug). The field menu's flag drops two frames before the party window
      leaves the card's picture; the console path never showed them, the card
      (every launcher session) did. The menu now stays recognised 2 frames
      past its flag (`kMenuTail`). tbs.state3 card path: 4 064 px on 2 frames
      -> 2 px; Thor, Sol Sanctum and World Map: 0 of 3 closes.
- [x] **Menu open: no party window on the top screen** (2026-12-17, trip
      bug). The flag and the window's map are written before the same
      VBlank; the masks were decided only at a present, and on the Thor a
      VBlank can pass with none, so the card drew the window's text. The
      menu now opens at the VBlank (`pregame_panel.h` at_capture): masks up
      at once, the card keeps its previous capture for that one frame. Desktop
      card path 0 px (tbs.state3, file 9, tla.state1); Thor 0 of 3 opens in
      Sol Sanctum and on the World Map. TBS's "13 px" first-frame leak was
      water, not window. `2026-12-17-menu-open.md`.
- [x] **Djinn tutorial: field on top** (2026-12-18, trip bug). Flint's
      lesson opens Djinn screens from the event, menu bytes 0, so they read
      as a shop and the top showed the field's tiles overwritten. Full-screen
      screens set story flags 0x152 and 0x166 (no shop, inn or Sanctum does);
      with the workspace set they count as field menus. A screen that
      arrives with the field's sprites gone holds a two-frame-old copy of
      the field. `notes/2026-12-18-djinn-tutorial.md`.
- [x] **Inn and Sanctum** (2026-12-18). Both read as a shop (same
      workspace, menu bytes 0), so their windows were below with 0 px left on
      top. Taps: the portrait Yes/No reads with one double-size highlight
      (TBS Sanctum leaves plain-size affine service icons under it), and the
      Sanctum's "who?" pick is wired in both games. All tap = buttons, 0 B.
      `notes/2026-12-18-inn-sanctum.md`.
- [x] **Shop Artifacts and Repair picks** (2026-12-18). The carrier and
      "whose?" picks run through Buy's and Sell's frame calls, so they were
      tappable already (0 B, both games); TBS Repair's item grid had its own
      call (0x080B22CC, Sell's layout) and is wired now.
      `notes/2026-12-18-artifacts-repair.md`.
- [x] **TBS Djinn with three members** (2026-12-18). A on a Djinni offers
      one option per member (Standby, Trade, Give); the column is the
      receiver, no extra screen. The panel had read the option count from a
      slot that stays 2, so Give was dropped; options now count the party.
      Taps and the drag (now on for 3+) equal buttons.
      `notes/2026-12-18-tbs-djinn-three.md`.
- [x] **Djinn screen with more than four members** (2026-12-18, TLA).
      Scrolled to Isaac–Mia, taps on Djinn and heads and a drag between
      columns equal buttons; columns count from the hand, so no change.
      `notes/2026-12-18-djinn-eight.md`.
- [x] **Second party re-check** (2026-12-18, TLA eight members). The
      game's field menus offer the front four, as the panel shows; Piers's
      items, equipment stats and Psynergy match the game's menus.
      `notes/2026-12-18-second-party.md`.
- [x] **Trip fixes on The Lost Age** (2026-12-18). The 12-17/12-18 fixes
      were found on TBS. TLA's full-screen screens set the same flags
      0x152/0x166, so its menu test takes TBS's event-screen rule (no TLA
      event state yet). Menu open/close, R map keep, band tap, swipe and the
      Djinn choice with four members measured on TLA: same as TBS; Thor 0 of
      3 menu flashes, 3 of 3 R maps whole. `notes/2026-12-18-tla-port.md`.

## Tier 3 — hide on top, draw below (measurements done, device work left)

The engine switches exist and are reachable on the device in both games.
What is left is the drawing: each panel must exist below before its layer is
hidden up top.

- [x] **Make suppression reachable on device** — F1 > Video > Layers drives
      `g_hide_bg*`, `g_hide_obj` and `g_hide_obj_prio`, verified on the Thor
      for **both games**. Every launcher session runs with
      `GSR_GPU_FIELD_ONLY=1`, which switches the console compositor off, and
      the switches act on that compositor and nothing else; both games now
      make the card stand down while anything is hidden and take it back when
      nothing is. The Broken Seal's edits landed 2026-12-01, measured before
      and after (hiding BG0 under launcher conditions: identical before,
      33.5% after) and verified on the device both ways with no magenta.
      **The raster-versus-screen question is settled for UI scenes:** on a
      screen the card barely touches, launcher and bare are byte-identical
      while suppression is active, so the Lost Age menu/battle/shop tables
      describe what a player sees. **It is not settled for field scenes** —
      on TBS's world map, standing the card down yields a torn,
      non-deterministic picture (hiding BG0 twice differs from itself by
      81.69%), because that is the scene the card exists to render.
      See `thor/notes/2026-12-01-tbs-layers.md`.
- [x] **Map → bottom, on R** (2026-12-02). The first "hide on top, draw
      below" feature, except that nothing is hidden: the bottom screen rests
      on party status and swaps to the whole map while the game's own map
      screen is up, and the top screen holds the last field picture instead
      of showing the map. The state is detected from guest memory
      (`is_map_screen`, which both games already had), never from input --
      the game keeps handling R itself, so none of Tier 4's desync risk
      applies. Verified entering and leaving repeatedly in both games,
      including leaving by B rather than by R, with the hold released every
      time. The map panel does not regress: `tla.state7`'s dump is still
      `8bef0085...`.
- [x] **Pre-game screens → bottom** (2026-12-02, verified on the Thor in
      both games). The title screen's PRESS START, and after START the title
      menu and everything Continue, Copy and Erase open from it, are mirrored
      onto the bottom screen from the console's own VBlank-latched frame,
      with only the layers the top hides; the top keeps the title, then the
      logo alone. The copyright notice stays on the title (it is baked into
      the title picture) and is shown nowhere on the menu (The Broken Seal
      never draws one there). Detected by each screen's construction, not
      the map number, which reads 2 mid-Copy. 59.73 / 60.00 fps held on the
      device. Battle and Update open the same save list, so it moves for
      them too; Battle's later screens are unmeasured and come back to the
      top intact if their construction differs. New Game's name entry stays
      on top by design. See `thor/notes/2026-12-02-title-screens.md`.
- [x] **Menu → bottom** (2026-12-08). The main menu (A / Select) and every
      screen it opens, both games; detected from the field context's menu
      byte, shown whole and fitted; F1 switch `MainMenuOnBottom`.
      The START menu and its screens followed the same day
      (`thor/notes/2026-12-08-start-menu-bottom.md`).
      `thor/notes/2026-12-08-main-menu-bottom.md`. Original plan: BG0 alone carries it, and hiding BG0 reveals the
      live field underneath, which is exactly the DS arrangement. Also hide
      priority-0 sprites (portraits and icons). **This is the one scene where
      "hide on top, draw below" is measured to work end to end** — the R-map
      is not (see Tier 2's suppression item), so if the "the game never stops"
      property is what matters most, this is where to spend the effort.
- [x] **Keep the field whole on top under full-screen menus** (2026-12-08).
      Item / Psynergy / Djinn / Status take the hero off OAM and reuse field
      tiles; the top holds the field's sprites (`g_panel_hold_objects`) and
      background tiles (`g_panel_hold_bg`, two frames behind, frozen when
      the field's sprites drop). `thor/notes/2026-12-08-held-sprites.md`,
      `thor/notes/2026-12-08-held-backgrounds.md`.
- [x] **Battle UI → bottom.** BG0 again; battlers are sprites and survive.
      Only 12.6% of the frame, so the fight stays clean. Done 2026-12-08:
      BG0 + BG1's priority-0 rows (the command icons) + priority-0 sprites,
      from the battle slot; `notes/2026-12-08-battle-bottom.md`.
- [x] **Battle target pointer on both screens.** Done 2026-12-08: kept on top
      over the battler (`g_panel_keep_obj`), and below moved over the
      target's name or HP box; note §6.
- [x] **Shop → bottom.** The awkward one: no single layer owns it
      (BG0 53%, BG3 18%, BG1/BG2 ~5%). Needs per-layer frame inspection.
      Done 2026-12-08: BG1-3 are the room; the interface is BG0 + priority 0,
      the menus' masks, from the menu workspace slot;
      `notes/2026-12-08-shop-bottom.md`.
- [x] **Verify on The Broken Seal** — done. Fix verified on the Thor; six
      scenes swept in both rendering modes from the owner's savestates
      (`work/states/tbs.state1..6`). **Priority 0 is the interface in both
      games**, and TBS's map screen is TLA's R-map to the decimal (`DISPCNT
      0x1340`, BG1 98.6% vs 98.6%, label prio 0, marker prio 1) — so
      `tla_flat_map.h` was worth trying verbatim on TBS. (It was not, in the
      end: same screen, different data — see the Tier 1 panel item.) Battle matches in
      structure and is still the only scene using both hardware windows; the
      shop is the holdout in both. **The menu does not carry over**: TLA's is
      BG0 at 93.0%, TBS's overworld menu is BG1 at 74.1%. Sprites park at
      (192,192) in both. See `thor/notes/2026-12-01-tbs-layers.md`.
- [x] **Make suppression work on field scenes** (2026-12-01). It never
      needed a new renderer: `render_scanline()` already consults
      `hide_bg_layer()` while building the latched framebuffer, so the latch
      is scanline-accurate *and* already suppressed. `present_first()` was
      discarding it whenever anything was hidden, because it could not tell a
      latch drawn with the current flags from one a savestate had restored.
      `GbaPpu` now records what the latch was drawn with (not serialized,
      cleared on restore) and the latch is served when it matches;
      `render_current_lines()` is the fallback, re-rendering from each row's
      own registers. Shared engine code, so both games.
      A/B on TLA, same state and frame: battle BG2 **0.0 -> 62.6%** (an
      affine backdrop recorded as owning none of the frame), field and world
      map (L) moved 12-23pp, **mode 0 bit-identical**. README §6's affine
      rows are corrected.
- [x] **Measure TBS's in-town main menu** (2026-12-08): BG0 15.30% + four
      priority-0 icons, like TLA; hiding both leaves the field to the pixel.
      `thor/notes/2026-12-08-main-menu-bottom.md` §1. Slot 2 is the menu opened on the
      overworld, so "the menu moved from BG0 to BG1 between the games" is
      suggestive rather than settled. One more savestate decides it.

## Tier 4 — touch input (writes back into the game)

Every item here writes to guest state, so each one can desync. Read-only
panels cannot.

- [x] **Touch foundation, and tap = START on the title and in the intro**
      (2026-12-02; the intro skip added the same day). Java
      sends every touch in panel pixels; `shared_game/panel_touch.h` turns
      them into taps once a frame; the screen that owns the panel decides
      what a tap means; actions press the game's own buttons through
      `keyinput_filter`, which the input recorder sees too. Verified on the
      Thor and the desktop in both games, including taps that must do
      nothing. **The design and the recipe for the next interaction are
      `thor/notes/2026-12-02-panel-touch.md`.** Next, in order: a press
      queue, taps on the title menu's icons, drags.
- [x] **Tap an option on the title menu** (2026-12-03). The cursor is read
      from the games' generic menu context and walked to the tapped icon
      with Left/Right, one press at a time, then A; hit-tested against the
      live icons in OAM. Desktop: every option in both games, one A each;
      taps off the options, too early, on the save lists and with no saves
      are dropped. `thor/notes/2026-12-03-title-menu-touch.md`. Next: the
      save list.
- [x] **New Game's questions on the bottom screen, by touch** (2026-12-03).
      The flow's View is painted into the bottom mirror and left off the
      top; a tap is A on that row (or B on the drawn Back) through the
      flow's own key handler. Touch and buttons give identical Results in
      four answer sets across both games, Back included; walked on the Thor
      in both. `thor/notes/2026-12-03-new-game-touch.md`.
- [x] **New Game's typing screens on the bottom screen, by touch**
      (2026-12-04). The game's name keyboard is mirrored like the menu; a
      tap walks its cursor (read from the naming routine's registers on its
      frame call, checked against the hand sprite) to the key with the
      D-pad, then A; DEL, END and misses (which press nothing) included.
      The letter grid joins the questions on the bottom; taps go through
      the flow with the grid's own geometry. Touch = buttons for names and
      a typed seed in both games; walked on the Thor in both. The keyboard
      is fitted to the frame at x5 (was x4) with no inner box, and never
      reaches the top, not even its first frame.
      `thor/notes/2026-12-04-name-entry-touch.md`.
- [x] **Pre-game screens fill the frame, with no inner box** (2026-12-04).
      Every pre-game screen but PRESS START is scaled to the frame's inner
      rule, fractionally: TBS menu ×5.63, TLA menu ×4.29 (its menu spans
      216 of 240 px), lists and questions ×4.15 / ×4.83. Taps map back
      through the same edges. `thor/notes/2026-12-04-pregame-fit.md`.
- [x] **Tap a save on the save list, and the icon menus in play**
      (2026-12-09). Save lists (Continue, Copy, Erase, Pause > Save): a row
      walks the file box's cursor (the picker's r8) with Up/Down, then A; the
      scrollbar scrolls. Main menu, Pause, shop menu, Yes/No: an icon walks
      the cursor (generic menu ctx; Pause's own byte) there, then A; empty
      ground in play is B. Tap = buttons, byte-identical memory, every case
      in both games. `thor/notes/2026-12-09-menu-touch.md`.
- [x] **Touch the lists inside the menus** (2026-12-09). Party picks,
      Item/Psynergy lists, item commands, shop wares, Quality of Life,
      Pause > settings: each cursor read on its routine's frame call, a tap
      walks it with the D-pad then A. Tap = buttons in both games.
      `thor/notes/2026-12-09-list-touch.md`.
- [x] **Touch the remaining menu lists** (2026-12-09). Shop Sell (member,
      item) and Buy's carrier, Give and Psynergy target picks, Current
      Djinn (page / Return). Tap = buttons, both games.
      `thor/notes/2026-12-09-more-lists-touch.md`. Left: Artifacts and
      Repair picks (unreachable in the savestates).
- [x] **Touch the Djinn screen** (2026-12-09). A Djinni: walk there, A; a
      head: its column; the L / R lines: L / R; TBS's Set / Give after A.
      Tap = buttons in both games. `thor/notes/2026-12-09-djinn-touch.md`.
- [x] **Touch the Djinn confirmation** (2026-12-09). "Is this OK?": the
      question is A, its R line R, below it B. Both games, tap = buttons.
      `thor/notes/2026-12-09-djinn-confirm.md`.
- [x] **Touch in battle** (2026-12-09), by synthesised button presses
      rather than writing RAM. Icon rows (Fight, commands), the four
      pickers (row, page marker), ally targets by HP box column, the
      enemy's name as A, ground as B. Tap = buttons, both games.
      `thor/notes/2026-12-09-battle-touch.md`. 2026-12-10: Status screen
      (help box left half L, else R), multi-page pickers checked with poked
      lists, battle entry measured clean from new `*.battleentry` states
      (`2026-12-10-battle-touch-more.md`). Left: 3+ enemies, 4 members,
      range targets, event/boss battles (no savestates).
- [x] **Touch B on full-screen screens** (2026-12-10). A BACK button below
      the gold frame, bottom right, while a menu, shop or battle list is on
      the bottom screen; the canvas grows into the Thor's letterbox only then
      (TLA 1024×891, TBS 1200×1045), the picture unmoved. Tap = B, both
      games, Thor checked. `thor/notes/2026-12-10-touch-back.md`.
- [x] **Tap an item or Psynergy to use it.** Done 2026-12-10: the member
      page drives the game's own menu by buttons (`notes/2026-12-10-tap-to-use.md`).
- [x] **Drag to reorder Djinn and party**, Dark Dawn's own interaction.
      Done 2026-12-10, both games, on the games' own routes: a party row
      onto another runs Status > "whose?" R / L; a Djinni onto another
      member's column runs the Djinn screen's A, choice and "Is this OK?"
      (the game picks Give or Trade). `notes/2026-12-10-drag.md`.
- [x] **Confirm a battle target from the command band** (2026-12-17, trip
      bug). During a target pick the whole band (rows 136–159, where the
      chosen command's icon bobs) is A, allies and enemies; it was dropped.
      Tap = replayed A (0 bytes), both games share the code.
- [x] **Every enemy's name below, tap one to target it** (2026-12-17, trip
      bug). With two or more enemies the label window shows all the
      candidates' names (record +0), the picked one in gold; a tap walks
      Left/Right to that name and presses A (TLA two Giant Bats: tap =
      Right + A by pad, 0 bytes). One enemy keeps the game's own name.
- [x] **Battle pointer with 3 enemies** (2026-12-18). The copy below goes
      over the picked name's slot in the name row, not the game's label;
      both games. `notes/2026-12-18-battle-states.md` §1.
- [x] **Range pointers on 3 enemies, TBS ranges** (2026-12-18). Verified,
      no change. `notes/2026-12-18-battle-states.md` §2.
- [x] **Battle pointer on a boss** (2026-12-18). Verified, no change.
      `notes/2026-12-18-battle-states.md` §3.
- [x] **Battle pointer, 4-member party** (2026-12-18). Verified, no
      change. `notes/2026-12-18-battle-states.md` §4.
- [x] **Battle touch, 4-member party** (2026-12-18). Column i = entry i,
      tap = buttons. `notes/2026-12-18-battle-states.md` §5.
- [x] **Battle touch, range / Djinn / summons on 3 enemies** (2026-12-18).
      Name tap = buttons; a whole-side pick (range 0xFF) takes any name or
      column as A. `notes/2026-12-18-battle-states.md` §6.
- [x] **Battle entry, boss and random, card path** (2026-12-18). 0 px
      leak; the field no longer flashes on top as a battle starts, and the
      boss entry's wipe stays on top. Event battles still need play.
      `notes/2026-12-18-battle-states.md` §7.
- [x] **Swipe a list's pages** (2026-12-17, trip bug). On a list of more
      than one page (the menus' Item / Psynergy lists, battle's pickers) a
      sideways swipe of 160+ panel px turns the page: right to left = Right,
      left to right = Left. TBS 10-Herb list: swipe = pad Right (0 bytes).
- [x] **Cartridge pictures on the game picker** (2026-12-18). Empty frames
      since our first Linux APK (56ced4e, 2026-11-28): the art is gitignored
      upstream and here, and our builds packed 2.7 KB local placeholders. Real
      art (~40 KB each) comes from an upstream release's `assets/payload.zip`;
      `build_apk.py` now refuses files under 10 KB. Not the 3efb660 merge.
- [x] **Cartridge labels from the player's ROM** (2026-12-18). The APK
      packs one blank shell (`assets/cartridge_shell.png`, from TLA's art,
      label 130x73 at 25,34 cleared to black) and no label art. Each game
      decodes its title-menu logo (TLA asset 34, TBS 26, via `TLA_ROM` /
      `GS_ROM`) at startup and writes `cartridge_label.png` beside its engine;
      the picker lays it into the shell. Before a game first starts: the
      shell with its name. `notes/2026-12-18-cartridge-label.md`.
- [x] **Android side buttons** (2026-12-18). ≡ and >> are Android views
      (`GameOverlay.java`): Material filled tonal icon buttons centred in the
      black bars, never over the picture, >> in the accent colour while on.
      The engine keeps the logic and draws its own only while placing or if
      Java stops polling. Drag-to-move and idle tuck are gone (the bars hold
      them; their places were never saved).
- [x] **Android settings menu** (2026-12-18). The ≡ home grid is an Android
      dialog of Material tonal tiles, 4 a row, same 12 entries and order,
      Resume button; the quit and controller questions are Android dialogs.
      Pages stay the engine's. Controller: D-pad focus outline, A picks.
- [x] **Settings grid on the bottom screen** (2026-12-18). ≡ puts the 12
      tiles on the Thor's panel (620x540 dp: tiles 131x84 dp, ~440 dp tall);
      a tile opens its page on top and stays lit; another tile switches page
      (settings save as they change); Resume closes. The quit question goes
      on top with the grid kept below. Controller at the menu's home: D-pad
      outline, A picks, B resumes. No panel, or too small: the top dialog.
- [x] **Quit question on the bottom screen** (2026-12-18). In the grid's
      style: title, message, "Don't ask again", Cancel / Quit Game as tiles;
      from the menu or Back during play. The controller question goes there
      too. Controller: D-pad outline (first press on Cancel), A, B = Cancel.
- ~~**Psynergy targeting on the panel**, the most ambitious Dark Dawn
      idiom: aim utility Psynergy by touching the bottom screen.~~ Dropped
      2026-12-10: aiming stays on the physical controls.

## Tier 5 — hard, possibly not worth it

- [ ] **Relocate a menu wholesale** so the game's own rendering lands on the
      bottom screen, rather than us redrawing it. Needs the layer's content
      routed to a second render target *and* input redirected back. The
      visual half is solved (the field renders underneath); the input half
      is not.
- [x] **Battle hardware windows.** Battle is the only scene using win0+win1,
      so its UI is clipped by window registers as well as layered. Measured
      2026-12-08: harmless, the rows outside win0 are the game's own black
      band (`notes/2026-12-08-battle-bottom.md` §2).
- [ ] **Romhack parity.** Reloaded is a first-class upstream revision, but
      every new address we measure must exist for all 11 revisions or
      `gs::rom()` aborts — and upstream's address-table generator is not in
      the repository.

## Out of scope

- Rebuilding Dark Dawn's content that does not exist in the GBA games —
  Encyclopedia, Djinn Guide, Atlas. The data is not in these ROMs.
- Upstreaming. This fork is Android-only for the Thor.
- Anything requiring the disassembly ELF (overlay regeneration): the player
  builder reaches overlays another way, and we have no ELF.

---

## Notes for whoever picks one of these up

- `thor/notes/` holds the measurements and the method to re-run them.
- Build: `python3 scripts/android/build_apk.py` (full) or `--package-only`
  (Java/manifest only, much faster).
- **After every install, re-point the engine symlinks** or the game forces a
  rebuild — the link targets a path containing the install hash:
  `adb shell run-as io.github.shmargus.gsrecomp ln -sf <apkdir>/lib/arm64/libtla_engine.so 'files/collection/games/The Lost Age/libtla_engine.so'`
- Launch with `am start --display 0`: an ordinary launch can land on the
  bottom panel, and the panel then correctly refuses to draw over itself.
- Measure with `GSR_LAYER_REPORT=1`, `GSR_OAM_REPORT=1`,
  `GBARECOMP_HIDE_BG=`, `GBARECOMP_HIDE_OBJ_PRIO=` on the desktop build.
  Set `GBARECOMP_HIDE_BG=off` for a baseline: the latch bypass only triggers
  when the variable is non-empty, and comparing a cached frame against live
  renders invalidates the whole measurement.
