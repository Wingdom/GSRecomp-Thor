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
- [ ] **Panel chrome.** Location name, coins, play time in a status strip.
      Needs the addresses below, so pair with the next item.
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

- [ ] **Party status**: portraits, HP/PP, level, class. The resting state of
      Dark Dawn's bottom screen, so this is the single highest-value panel.
- [ ] **Djinn on standby**, four element counts in the corner, Dark Dawn's
      exact idiom. `shared_game/djinn_tracker.h` already exists upstream.
- [ ] **Items / inventory** list per character.
- [ ] **Psynergy** list with PP costs.
- [ ] **Equipment / gear**.
- [ ] **Decide map placement.** Dark Dawn puts the map on TOP and status
      below. We currently do the opposite. Pick deliberately; it shapes
      everything above.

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
- [ ] **Menu → bottom.** BG0 alone carries it, and hiding BG0 reveals the
      live field underneath, which is exactly the DS arrangement. Also hide
      priority-0 sprites (portraits and icons).
- [ ] **Battle UI → bottom.** BG0 again; battlers are sprites and survive.
      Only 12.6% of the frame, so the fight stays clean.
- [ ] **Shop → bottom.** The awkward one: no single layer owns it
      (BG0 53%, BG3 18%, BG1/BG2 ~5%). Needs per-layer frame inspection.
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
- [ ] **Measure TBS's in-town main menu.** Slot 2 is the menu opened on the
      overworld, so "the menu moved from BG0 to BG1 between the games" is
      suggestive rather than settled. One more savestate decides it.

## Tier 4 — touch input (writes back into the game)

Every item here writes to guest state, so each one can desync. Read-only
panels cannot.

- [ ] **Touch the panel to drive the real menu**, by synthesising button
      presses rather than writing RAM — slower but far safer.
- [ ] **Tap an item or Psynergy to use it.**
- [ ] **Drag to reorder Djinn and party**, Dark Dawn's own interaction.
- [ ] **Psynergy targeting on the panel**, the most ambitious Dark Dawn
      idiom: aim utility Psynergy by touching the bottom screen.

## Tier 5 — hard, possibly not worth it

- [ ] **Relocate a menu wholesale** so the game's own rendering lands on the
      bottom screen, rather than us redrawing it. Needs the layer's content
      routed to a second render target *and* input redirected back. The
      visual half is solved (the field renders underneath); the input half
      is not.
- [ ] **Battle hardware windows.** Battle is the only scene using win0+win1,
      so its UI is clipped by window registers as well as layered.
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
