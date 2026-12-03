# The title screen and the title menu on two screens — 2026-12-02

The brief: give the two pre-game screens a dual-screen layout. **Phase 1**,
the title: PRESS START to the bottom screen. **Phase 2**, the title menu: the
menu to the bottom, and after START nothing on top but the logo.

Both are built and verified on the desktop and **on the Thor**, in both
games: two commits (2020c8d, 5938605), plus one fix the device caught (§9).

The owner changed the design twice after Step 0, both times because of what
Step 0 found:

- **The title's copyright notice stays on the top screen** and is not shown
  below. It is part of the title picture itself (§2), so moving it off the
  top would have meant cropping the art.
- **On the title menu the notice is shown nowhere.** The Broken Seal never
  draws one there, so The Lost Age's is painted out and the two games match.
- **Continue, Copy and Erase come to the bottom screen too**, everything
  they open, not just the main menu.

Method throughout: desktop builds, every run under the launcher's whole
environment (`work/tmp/launcher-env.sh`, `GSR_GPU_FIELD_ONLY=1` included),
`GBARECOMP_HIDE_BG=off` for every measurement baseline. Cold boots are
deterministic, so every frame number below reproduces. Scripts are in
`work/tmp/title/` (`run.sh` framedump, `memdump.sh`, `mktrace.py` input
traces, `seq.py`, `regtab.py` register tables, `cmp.py`, `v1check.py`,
`v2check.py`, `ab.py`, `panel-regress.sh`); captures in `work/traces/title/`.

## 1. Step 0: the 2026-11-29 claim did not survive

`2026-11-29-layers-settings.md` said the title, the file select and the save
list "are painted by the runner, not the PPU; hiding layers there changes
nothing." **Wrong now, in both games.** Every element on those screens is on
a BG layer or a sprite priority, and hiding it removes exactly that element.
The one host-painted thing is the nine-file save box's scrollbar and red
Challenge rows (`save_files_picker.h`), which the game's own box sits under.
It was probably true before the card learned to stand down (15d8794 /
6240c21) and the latch learned to match suppression (b5edbae). The line in
that note is corrected.

## 2. Step 0: the title screen, element by element

The two games build it identically: `DISPCNT 0x1540`, mode 0, BG0 on (empty),
BG2 `cnt 0x0681` 256-colour, OBJ on.

| element | carried by | hiding it (TLA frame 2300 / TBS 5000) |
|---|---|---|
| PRESS START | **3 sprites, priority 0**, x 80/112/144, y 124, 32×8 | `HIDE_OBJ_PRIO=0`: 0.98%, box x[80..167] y[124..131], both games: the text and nothing else |
| copyright + date | **BG2, baked into the title picture** | BG2 owns 96.07% (TLA) / 98.28% (TBS): art, logo and notice together |
| logo, art | BG2 | as above |
| BG0 | nothing | identical |

- **The notice cannot be hidden by any layer.** BG2 is a 600-tile full-screen
  picture (TLA tiles 0x1A0..0x3F7, TBS 0x100..0x357; the notice is in tile
  rows 18–19, console rows ~145–156). TLA loads all 600 tiles in **one** frame
  (2131→2132, dumps at 2129..2134), so the notice is part of the cartridge
  image, not drawn onto it.
- **Its text cannot be keyed off the art either.** It shares palette indices
  with the logo, and a brightness key loses thin strokes and mangles the ©
  and the slash in both games.
- **The blink is the game's own alpha blend**: `BLDCNT 0x2F50` (OBJ first
  target; BG0–3 and the backdrop second; alpha mode), `BLDALPHA` stepping EVA,
  a 60-frame cycle.
- Card versus console with nothing hidden differs by 29.81% (TLA) / 38.15%
  (TBS) of pixels in value, not in content: colour precision.

## 3. Step 0: the title menu and what it opens

Reached by script (START at TLA 2400, TBS 5200); the menu takes replayed input
reliably. Savestate `work/states/tla.titlemenu` (frame 2640).

| element | The Lost Age | The Broken Seal |
|---|---|---|
| small logo | BG2, rows 57–115 | BG2, 13.38%, x[60..189] y[50..109] |
| copyright notice | **BG2, rows 116–126, on black** | **not drawn at all** |
| menu icons + highlight | 6 sprites priority 0, y 119–136 (6.61%) | 5 sprites priority 0, no Update (5.42%) |
| label box ("Continue"…) | BG0, x[168..238] y[136..158] (3.82%) | BG0, x[160..230] (3.82%) |
| BG1, BG3 | nothing | nothing |

Continue, Copy, Erase, Battle and Update all open **the save list**: BG0
windows over BG2's logo and 26–33 priority-0 sprites from y 0 (the party, the
Djinn, the cursor). Copy then shows a "Copying…" box and Erase an "OK to erase
this?" confirmation: **the same construction throughout**, BG0 plus priority-0
sprites over BG2. New Game opens **name entry**: portrait, keyboard, copyright
still drawn.

**The logo stays on top on every one of these** once BG0 and priority 0 are
hidden, in both games (§7). The Broken Seal runner's "the title is still
showing on the Continue screen" holds for The Lost Age too.

## 4. State detection, measured

| screen | TLA map `0x428` | TBS map `0x408` |
|---|---|---|
| intro, attract loop, title | 0 | 0 |
| New Game name entry | 0 | 0 |
| title menu, save list, Erase | 1 | 1 |
| **Copy, once a source file is chosen** | **2** | **2** |

**The map number cannot hold the menu.** Mid-Copy it reads the chosen file's
own map, because the game has read that file's header. This is the TBS
runner's "1 → 111, follows the highlighted save", seen from the other side.
It also means **the party panel's gate opened mid-Copy** and showed that
file's party; fixed in passing (§6).

**The attract loop.** TLA holds the title for ~90 s (frames 2162→7564) and TBS
~60 s, then fades and replays the intro from the Camelot logo. **In both games
the PRESS START sprites leave OAM on the first frame of that fade** (TLA 7563,
TBS 8530), and on START.

**Registers alone cannot find the title**: the Camelot logo has exactly its
`0x1540` / `0x0400` / `0x0681`, just with no sprites. A search of 15 memory
dumps for the game's own screen state found **no** clean variable. No halfword
separates intro, title, menu, save list and name entry. The title-versus-
intro candidates are IWRAM 0x1190 / 0x1248 / 0x7E8E, slots the German
revision moves (a new `gs::ram` mapping). The menu-versus-save-list ones are
allocation-dependent EWRAM structures.

So each screen is recognised by **its construction**, read from the frame the
VBlank latch captured (its first row's registers and its OAM):

- **title**: map 0, the three registers, and every on-screen sprite priority
  0 in one band at most 16 px tall in the lower 40%. It ends on the frame the
  sprites leave, which is exactly the attract fade or START.
- **menu**: a latch. Set by map 1 with BG0 on and the menu's construction:
  mode 0; no BG1, BG3 or windows; BG0CNT `0x0400` and BG2CNT `0x0681` when
  on; every sprite priority 0. Held while the construction holds, whatever
  the map number does. Dropped by anything else on screen, and by map 0
  (name entry). Loading a file drops it on the first field frame (mode 2, or
  BG1/BG3).

Measured transitions, every run: title → none at START and at the attract
fade; none → menu when the menu appears (map 1); menu → none on New Game
(map 0) and on the first field frame after Continue, or after Copy when the
script carried on into the game.

## 5. The approach, and why

**(a), mirror live pixels, for everything.** Every element turned out to be
on the PPU, and the menu has to follow a live cursor and highlight. The
title's PRESS START is a fade the game drives, which (b) would have had to
re-derive. The host-painted save-box scrollbar is the one exception, and it
is **redirected** into the mirror rather than redrawn (§6).

- **Engine** (`gba_ppu`): `g_panel_hide_bg` / `g_panel_hide_obj_prio`, the
  panel's own mask. It is OR'd into every hide check and into
  `hide_suppression_requested()` (so the card stands down exactly as for F1 >
  Layers), and kept apart from the player's F1 flags in both directions.
  `render_latched_scene_showing()` re-renders **the frame the VBlank latch
  captured** (every row's registers, plus VRAM/OAM/palette before VBlank DMA)
  with only the chosen layers, a palette override, and every hide flag
  ignored.
- **Not `render_current_lines()`.** The first cut used it and the mask
  flickered on and off every few frames: a present can land after the next
  frame's first rows have overwritten this frame's records, and the mirror
  refused there. The latched scene is always whole. Since the switch: **0
  refusals** in every run.
- **The backdrop is swapped for the panel's ground** (BGR555 2,2,3, which
  the PPU expands to exactly the panel's 16,16,24; §9 says why that last
  digit mattered). The blend has the backdrop among
  its second targets, so PRESS START fades against the panel exactly as it
  fades against the title, and the mirrored rectangle has no edge.

## 6. What was built (`shared_game/pregame_panel.h`)

- **Draw below before hiding above.** A mask decided on a frame is applied at
  the **end** of that frame's present (`ApplyAtEnd`), so it first acts on the
  next frame's raster. The bottom screen mirrors everything hidden on the
  frame being presented (`applied | wanted`), including what a mask about to
  be dropped still hid.
- **Cleared after every present**, so a frame that skips the decision (no bus)
  hides nothing on the next one.
- **Nothing is hidden** unless the panel is up, the view is 240×160, the
  mirror rendered, and F1 > Game "Title screens on the bottom screen" is on
  (default on). "Up" on Android means ThorPanel polled in the last 500 ms; on
  the desktop it means the PNG dump is on, so an ordinary desktop run hides
  nothing.
- **Layout.** PRESS START is cropped to its sprites' box and centred. The menu
  is a strip while nothing is drawn above row 104, and the whole 240×160
  picture once anything is (the save list, the dialogs). Both use the same ×4
  scale, so a console pixel is one size on every pre-game screen.
- **The strip is centred on the menu, not on the console** (added after the
  owner saw it sit right of centre on the Thor). The games draw their menu
  off-centre: The Lost Age's spans console x 24–240 and The Broken Seal's
  40–232, both low in their rows. So the strip is the menu's own box with an
  equal margin on opposite sides (8 px across, 4 down), and the composer
  centres that box. The margin is wider than what moves inside it: the
  highlight reaches 5 px past the leftmost icon (24→19, 40→35), and the icons
  bob between rows 130 and 132 (measured, both games). The box is fixed once
  the menu's width has held for 8 frames. Fixing it on the first frame was
  tried, and fixed it round a fragment of a menu still drawing in. Where the
  margin runs past the console's edge (The Lost Age's label box touches it),
  the composer draws ground. On the Thor: The Broken Seal **223 / 223 px**
  left and right and 480 / 480 above and below (it was 289 / 157 and 540 /
  424); The Lost Age 148 / 149 and 475 / 470 (the 5 px is the bob). The box
  does not move as the cursor walks the icons, on the desktop or the
  device.
- **The frame.** Ours and procedural, in the party panel's vocabulary: navy
  ground, the marker's gold as an outer rule, a deep-gold inner rule with
  corner brackets, and diamonds at the corners and edge midpoints. It also
  replaces the old "PARTY STATUS / WAITING FOR A SAVED GAME / PRESS R FOR THE
  MAP" placeholder on the intro and name entry; the R hint was wrong on every
  screen it appeared on. **Palette accents from the cartridge were not done**:
  the gold already matches both logos.
- **The save box**: its painter draws into the mirror while BG0 is hidden on
  top, and not over the top's empty windows.
- **The Lost Age's menu notice** is painted out of the top over rows 113–129
  with the backdrop colour. That happens only while BG0 is hidden there, and
  only when rows 112 and 130 are each one flat colour, so a revision whose
  logo moved fails the test and keeps its pixels.
- **The party panel** now also waits for the menu latch to drop (§4).
- **ThorPanel** asks a new `nativeGeneration()` every display frame and copies
  pixels only when it moved, instead of a blind 10 Hz fetch that would have
  held the fade and the cursor to 10 Hz. A failed ask backs off for a second,
  as `size()` does.

**Input is untouched.** The player drives the game's own menu with the
game's own buttons; nothing is intercepted or synthesised.

## 7. Verification (desktop, launcher conditions)

**Phase 1, the title.** On every frame from the one after PRESS START first
appears, the top screen is **byte-identical to the console title with
priority 0 hidden**: 143 consecutive frames in TLA and 147 in TBS. The bottom
panel carries the text on every one, at the blend step the game is on (full
at 2305, faint at 2340). The first frame shows it on top only (the latched OAM
is a frame behind); the next two show it on both screens.

**Phase 2, the menu.** Main menu, save list with cursor moves, Copy (source,
destination, Copying…), Erase to its confirmation, in both games:

| | steady top picture | frames | other frames |
|---|---|---|---|
| The Lost Age | logo only, notice painted out (`98a23a90`) | 1165 | the game's own fades, black |
| The Broken Seal | logo only (`b940ea12`) | 1168 | the same |

**Release.** After New Game and after the attract fade, the top screen is
compared with the same run with the panel absent:

| run | released at | later frames identical |
|---|---|---|
| TLA New Game | 2764 | 436 of 436 |
| TBS New Game | 5663 | 437 of 437 |
| TLA attract fade | 7564 | 174 of 175 |

The one differing frame (7565) is the renderer handover, the same one F1's
Layers switches cause: every pixel within 17 levels (card versus console
colour precision), and PRESS START had already left OAM.

**Soft reset** (F1 > Hotkeys) is not an in-process event: the engine flushes
saves and exits, and the collection relaunches a fresh boot
(`soft_reset.h`). The panel's masks are process globals, so nothing can carry
over; this still wants seeing on the device (§9). The GBA's A+B+Start+Select
on the save list acts as B (back to the menu), not a reset.

**No regressions.** The bottom panel from all 13 savestates (TLA 1, 2, 4, 5,
6, 7; TBS 1–7; map and party panels, portraits included) is **byte-identical,
52 of 52 dumps**, between the parent commit and the final build. The detector
never engaged in any of them.

## 8. Cost

Per presented frame while a pre-game screen is up. The compose runs only
when the mirror changed, which on the title is most frames (PRESS START's
fade) and in a save list most frames (the party bobs).

| | desktop | **Thor** |
|---|---|---|
| TLA title: mirror | 310 µs | **461 µs** |
| TLA title: compose, when changed | ~900 µs | **607 µs** × 349 of 600 frames |
| TLA menu and save list: mirror | 558 µs | **698–714 µs** |
| TLA menu and save list: compose | 982 µs | **~900 µs** × 2976 of 3600 |
| TBS title: mirror / compose | 320 / 883 µs | **459 / 737 µs** × 2099 of 3600 |
| TBS menu: mirror / compose | 367 / 945 µs | **511 / 831 µs** |

The compose was 1.6 ms on the desktop until the static frame was cached.
Worst case on the device is about **1.5 ms a frame**. Off the pre-game
screens the cost is the detector alone.

**Frame rate on the Thor**, from the spacing of the panel's once-every-60-
presents log line (SurfaceFlinger keeps no per-frame data for this layer,
and its debug stats were left alone):

| | windows | rate |
|---|---|---|
| TLA title | 38 | **59.73 fps**, worst window 59.70 (the GBA's own rate) |
| TLA save list | 20 | **59.73**, worst 59.70 |
| TBS title, into the attract loop | 59 | **60.00**, worst 59.94 |
| TBS menu → save list → back | 32 | 59.48 mean, worst window 53.76 |

The TBS dips sit exactly on screen changes: 1.116 s for the window where
the menu appears and 1.098 s where B returns from the save list. **The same
run with the switch off** (nothing hidden or mirrored, `allowed=0`) gives
1.101 s and 1.086 s at the same two changes and the same single-frame blips
elsewhere: the game's own screen loads, not this feature.

## 9. On the Thor (b063d8b9), 2026-12-02

APK from 5938605 and then from the fix below, engines re-linked, launched
with `am start --display 0`, input by `input keyboard keyevent --longpress`.
Both games' `config.ini` have no `Widescreen` entry, so the view is the
console's 240×160 and the feature engages.

**Verified, both games unless noted:**

- Title: PRESS START on the bottom screen and gone from the top; the notice
  stays on top. The fade plays below in step with the game (text brightness
  sampled at 24, 255, 81, 239… across a second).
- START: the logo alone on top, the menu below.
- Continue and Erase: the save list (party, Djinn, the save box's scrollbar)
  below, the logo alone on top, and The Lost Age's notice gone from the top.
  B returns to the menu each time. **Copy was not opened separately**: the
  held key auto-repeats in the game, so "right once" landed on Erase both
  times. Copy opens the same save list, verified on the desktop.
- Loading a file (TLA): the latch drops on the first field frame, the field
  is whole on top and the party panel appears below.
- The attract loop (TBS): released on the frame the title gave way, after
  exactly 60 s, with the intro whole on top.
- F1 > Game "Title screens on the bottom screen": off puts everything back on
  top at once, copyright included; on brings it back. Switched back on in both
  games, and both `game_options.ini` files are restored to their exact
  original bytes.

**Not done on the device:** a soft reset. It is an unbound hotkey on F1 >
Hotkeys, and binding it would change the owner's controls. It relaunches the
process (`soft_reset.h`), and every launch in this session started with
nothing hidden.

**What the device caught.** The title menu showed as the whole 240×160
picture with the icons at the bottom, not as the strip. The desktop had done
the same and it was missed there. The mirror's background came out as
(16,16,24), and the panel's ground was (16,16,25): the PPU expands GBA
colour as `(v << 3) | (v >> 2)`, which is not `map_panel.h`'s `unpack()`
(blue 3 → 24 against 25). So every mirror pixel counted as content above
the strip, and the mirrored rectangle had a one-level edge nobody could see.
The ground is now (16,16,24). Verified on the desktop and on the Thor.

## 10. Gotchas from this session

- **Scripted Copy writes the battery save, and it happened here.** The
  game's `.sav` sits next to the ROM. Three Copy runs per game copied the
  autosave into the main save before it was noticed.
  - **How it was undone, measured rather than guessed.** The autosave lives in
    the nine-file extension (`.sav4-9`), unchanged since the 14:44 backup in
    The Lost Age. Every slot in both main saves was a byte-for-byte copy of an
    extension record, apart from the slot number, counter and checksum, and
    The Broken Seal's carried counters that first appear after that backup.
    So both main saves were blank before. Both were reset to blank flash
    (0xFF). The extension headers (`GSR9 01 01`: the box's scroll position,
    moved by the scripted cursor) went back to the backup's zeros. The game
    then shows exactly the pre-session list in both: "Auto World Map", then
    two empty rows.
  - **What remains.** The Broken Seal's extension still differs from the 14:44
    backup by 70 bytes: its autosave records were rewritten by the game when
    a scripted Continue loaded the file. That is the game's own autosave of
    the same file, and it is left as it is.
  - The pre-restore state is kept in
    `work/save-backup/2026-12-02-after-title-screen-copy-runs/`. Every later
    run used a scratch directory (`ROMDIR` in `run.sh` / `memdump.sh`: a
    symlink to the ROM plus copies of the saves).
- **`cp -p` back into the tree hides an edit from ninja.** Restoring the
  finished files after the Phase 1 commit kept their old mtimes, ninja
  rebuilt nothing, and a "final" check ran on the Phase 1 binary. Touch
  restored files.
- **A cleanup glob ate the input traces** (`f_tla_*` matched the trace
  files as well as the capture folders). `mktrace.py` remakes them in a line.
- **The Lost Age's framedump fires only on a restored frame** (known); cold
  boots plus input traces avoid savestates entirely here and are
  deterministic.
- `GSR_PREGAME_TRACE=1` prints the detector's verdict every frame;
  `GSR_MAP_PANEL_EVERY_FRAME=1` names panel dumps by guest frame, so a panel
  can be put beside the top screen's framedump of the same frame.
- On the device, `pregame …` lines in `GSR_THOR_PANEL` give each transition
  and, every 600 frames, the mirror and compose cost.
