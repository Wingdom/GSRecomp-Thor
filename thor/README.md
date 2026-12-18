# GSRecomp-Thor

A fork of [Shmargus/GSRecomp](https://github.com/Shmargus/GSRecomp) with one goal:
**dual-screen Golden Sun on the AYN Thor, as an Android build.**

The Thor has two internal displays — 1920×1080 on top, 1240×1080 below. The aim is
the arrangement DS and 3DS players expect: the game on the top screen, and maps,
menus, gear and status on the bottom one.

**Android is the only target.** Desktop Linux builds exist here purely as a research
instrument: the engine toggles this work depends on ship in no APK, so questions like
"which BG layer owns the menu?" can only be answered on a build we can patch. Nothing
ships for Windows, Linux or the Steam Deck from this fork, and nothing goes back
upstream.

Planned work, ordered easiest first: [thor/ROADMAP.md](ROADMAP.md).
Measurements and method: [thor/notes/](notes/).

---

## 1. What works today

- **The APK builds on Linux.** `scripts/android/build_apk.py` is ported off Windows.
- **The Broken Seal builds on Linux.** `The Broken Seal/scripts/gs_build.sh`; upstream
  ships no Linux path for TBS at all.
- **A panel owns the bottom screen** from inside GSRecomp's own APK, surviving the
  launcher → session → game process handoff.
- **The world map renders on it in BOTH games**, live from the running game, on every
  screen rather than only the map screen, with the party marked on it. The Lost Age's
  map is 512×384 at 2× and the GBA can only ever show 240×160 of it, so that part is
  something the hardware cannot do; The Broken Seal's is 240×160 at 5× and its map
  screen does show all of it, so what the panel adds there is the map being up
  everywhere else. Correct colours from the cartridge on the first frame after a cold
  boot in both, **verified on the Thor** for both — including that walking moves
  the party marker and steering the game's own map cursor does not. See
  `notes/2026-12-01-tbs-map-panel.md`.
- **Layer and sprite attribution is measured** for six scenes of each game,
  swept in both rendering modes (§6).
- **Per-BG and per-sprite-priority suppression works on the device**, for both games,
  through F1 > Video > Layers.
- **There is nothing under the R-map but the backdrop**, in both games. Hiding
  BG1 and the map's own sprites leaves **38 400 of 38 400 pixels black** — one
  colour, palette entry 0. The field is not behind the map; the game leaves
  mode 2 and turns BG2/BG3 off in DISPCNT, so it has stopped being drawn.
  Measured under launcher conditions and byte-identical bare, with the pause
  menu as a positive control (176 colours of live field there against 5 here,
  same binary, same capture path). §6's "BG0 0.0% on the overworld map" proved
  BG0 invisible, not the field absent; this settles the second question.
  See `notes/2026-12-01-status-panel.md`.
- **The bottom screen rests on PARTY STATUS and the map is summoned with R**,
  in both games — name, class, level and HP/PP with gauges for the active
  party, in the game's own party order, **each with its own portrait**.
  **No new ROM address**: every value was already measured and installed
  (`gsr::challenge::game`, `run_sheet`, `radial_psynergy`), and the portraits
  come through the asset table each game's map already resolves. Verified
  against the game's own menu, which displays exactly this data, and on the
  Thor in both games. **It shows only while a file is in play**, which is the
  map number naming a real location (`kFirstPlayableMap`); "map number
  non-zero" was wrong because the game's own New Game / Continue screen reads
  **1**, and the panel duly published the party the game builds behind its own
  title. Measured on the device and corrected — `notes/2026-12-02-portrait-codec.md` §8.
- **R is the game's own button and the game still handles it.** The map
  screen is detected from guest memory (`is_map_screen`), never from input,
  so none of Tier 4's desync risk applies — all that changes is what each
  screen draws in response to a state the game entered by itself.
- **While the map is up the top screen keeps the last field picture.** It
  cannot keep showing a live field (see below), so it holds the console's own
  last picture of it — which is what The Lost Age already did for Retreat's
  native map, on the same code path. Verified in pixels in both games: the
  held screen is the field, 99.18% different from the game's map, frozen to
  0.000% across 20 presents, and an 87-frame frozen run across 120
  consecutive framedumps on The Broken Seal. F1 > Game > "Keep the field on
  the top screen", on by default.
  See `notes/2026-12-01-status-panel.md` §3a.
- **The portraits are on the panel in BOTH games**, decoded from the player's
  own cartridge in memory on the first frame a file is loaded, and never
  stored. The codec is The Broken Seal's `0x08015AFC` — ARM code in an
  otherwise Thumb game, a bit-granular move-to-front nibble coder — ported
  host-side into `shared_game/portrait.h`, one copy for both games because the
  codec, the container and the character order are identical in the pair.
  **No new ROM address**: the containers are asset **240** of
  `GS_ROM(0x08320000)` and asset **470** of `TLA_ROM(0x08680000)`, both tables
  the map art already resolves, and a portrait is identified by its asset
  number as the map is. Proved against an oracle rather than by eye: the
  decoder's output, packed to tiles, is **byte-identical** to the 512 bytes The
  Broken Seal staged and DMA'd to object tile 264 on Isaac's status screen, and
  all 35 entries of the two containers decode to exactly 1024 pixels while 448
  of 448 arbitrary offsets are refused. See
  `notes/2026-12-02-portrait-codec.md`.

- **The pre-game screens use both screens**, in both games, **verified on
  the Thor** and on the desktop. On the title, PRESS START moves to the
  bottom screen and fades there with the game's own blend; the copyright
  notice stays on top because it is part of the title picture. After START
  the top shows the logo alone, and the menu and everything Continue, Copy
  and Erase open from it (save lists, the Copying box, the erase
  confirmation) are on the bottom. Mirrored from the console's own
  VBlank-latched frame with only the hidden layers, so cursor, highlight and
  blink are the game's; nothing intercepts input. Detected by each screen's
  construction, because the map number reads 2 mid-Copy. On the desktop the
  top screen is byte-identical to the console picture without the moved
  elements on every steady frame, and the in-game map and party panels from
  all 13 savestates are byte-identical to before. On the Thor the title and
  save list hold 59.73 fps (The Lost Age) and 60.00 (The Broken Seal), at
  about 1.5 ms a frame at worst. F1 > Game "Title screens on the bottom
  screen". See `notes/2026-12-02-title-screens.md`.

- **Touch on the bottom screen has a foundation, and its first use**: on the
  title, a tap anywhere on the bottom screen is START, and during the intro
  (and the attract loop's replay of it) a tap is the START that skips to the
  title, in both games, verified on the Thor and the desktop. Since then
  the title menu, New Game's questions, its letter grid and the game's name
  keyboard take taps too (`notes/2026-12-02-panel-touch.md` §1). A
  touch goes Java → panel pixels → `shared_game/panel_touch.h` (queue, taps)
  → the screen's own action → the game's own buttons through
  `keyinput_filter`, so the game, F12's capture and input replays see an
  ordinary button press. **Read `notes/2026-12-02-panel-touch.md` before
  adding any touch interaction**: it is the design and the recipe.

Known-wrong or unfinished: items, Psynergy, equipment and Djinn-on-standby are
still missing from the bottom screen.
**Djinn on standby is deliberately absent rather than wrong**: `+0x118` counts
Djinn *owned*, not Djinn *on standby*, and the standby state is unmeasured, so
the row is reserved in the layout and left at -1.

---

## 2. Architecture of the second screen

```
running game (emulation thread)
   └─ <game>_map_panel::publish_from_bus()    once per presented frame
        ├─ reads ROM / EWRAM / IO / palette from gbarecomp::active_bus()
        ├─ decodes the map from the CARTRIDGE (per game)
        ├─ projects the party's world position onto it (per game)
        └─ fills a gsr::map_panel::View and calls the shared composer
   ↓
gsr::map_panel::publish()                     shared; map × integer scale, ARGB,
                                              into a mutex-guarded snapshot that
                                              carries its own width and height
   ↓
ThorPanelBridge.nativeFetch(int[])            JNI, 10 Hz poll
ThorPanelBridge.nativeSize()                  the snapshot's size; the two games differ
   ↓
ThorPanel (Application subclass)              Presentation on display 1
```

The composer is shared and knows neither game's dimensions; each game keeps its own
map reader, because the two map screens are not the same construction — see
`notes/2026-12-01-tbs-map-panel.md` §2 for the table, and §1 for why
`gbarecomp::WorldMapSource` is **not** the source for either of them (it is the
affine overworld, not the flat map).

**Key files**

| file | role |
|---|---|
| `shared_game/portrait.h` | the party's faces: The Broken Seal's `0x08015AFC` MTF nibble codec ported host-side, the portrait container and the per-session cache. One copy for both games; its header comment is the format. |
| `shared_game/map_panel.h` | the composer, the published snapshot, the PNG dump and the JNI entry point. One copy for both games; geometry arrives in a `View`. |
| `shared_game/panel_touch.h` | bottom-screen touch: the event queue from JNI, tap recognition, synthesised button presses and the `keyinput_filter` link. Its header comment and `notes/2026-12-02-panel-touch.md` are the design. |
| `shared_game/pregame_panel.h` | the title, title menu and save lists on the bottom screen: detection by construction, the menu latch, the mirror and the panel's own hide mask. Its header comment is the design. |
| `The Lost Age/src/tla_map_panel.h` | TLA's map source, marker projection and `publish_from_bus()` |
| `The Lost Age/src/tla_flat_map.h` | upstream's reconstruction of the flat world map from ROM file `0x24`: 512×384 behind a scrolling window. Its header comment documents the tile layout, the palette conversion and the registers. Read it first. |
| `The Lost Age/src/tla_rewind.cpp` | installs the per-frame present hook `publish_from_bus()` rides; defines `GSR_MAP_PANEL_JNI` |
| `The Broken Seal/src/tbs_map_panel.h` | TBS's map source, marker projection and `publish_from_bus()` |
| `The Broken Seal/src/tbs_flat_map.h` | TBS's map screen: one 240×160 picture from cartridge asset `27` (table `0x08320000`), with its own 224 colours. No ring, no scroll. |
| `The Broken Seal/src/runner_main.cpp` | `golden_sun_present_override()` is TBS's seam; defines `GSR_MAP_PANEL_JNI` |
| `scripts/android/java/.../ThorPanel.java` | Application subclass; opens the Presentation |
| `scripts/android/java/.../ThorPanelBridge.java` | JNI; loads the engine by soname; `nativeSize()` |
| `engine/src/gba/gba_ppu.{h,cpp}` | `g_hide_bg0..3`, `g_hide_obj`, `g_hide_obj_prio` (the player's, F1 Layers); `g_panel_hide_bg` / `g_panel_hide_obj_prio` (the panel's); `g_panel_hold_objects` + `hold_latched_objects()` (held sprites: keep sprites the game takes away on the top screen, recipe in `notes/2026-12-08-held-sprites.md`); `g_panel_hold_bg` + `hold_backgrounds_stage/commit()` (held background tiles, `notes/2026-12-08-held-backgrounds.md`); `render_latched_scene_showing()` |
| `engine/src/runtime/runtime.cpp` | `GSR_LAYER_REPORT`, `GSR_OAM_REPORT`, latch bypass |
| `engine/src/runtime/host_config_ui.h` | `ConfigUiState`, already carries `hide_bg0..3` |

### Five non-obvious things that make it work

1. **`publish_from_bus()` hangs off `tla_rewind.cpp`'s present hook**, which the runner
   installs unconditionally. Its original home in `tla_field_draw.h` only runs on the
   opt-in `GSR_GPU_FIELD` path — an environment variable, and environment variables
   cannot be set for an app launched from the Android launcher. That made it dead on
   the only platform that matters.
2. **The panel is an `Application` subclass, not a `ContentProvider`.** A multiprocess
   provider is only created in a process that *touches* it, and nothing in the game
   process ever did. An `Application` is instantiated in every process of the app.
3. **Java loads the engine by soname itself** (`System.loadLibrary("tla_engine")`,
   and `"gs_engine"` for The Broken Seal).
   Java binds `native` methods only against libraries *it* loaded; the game `dlopen()`s
   the engine as a plug-in by path, so `nativeFetch` could never resolve otherwise. It
   threw `UnsatisfiedLinkError` forever while the native side published happily into a
   buffer nobody read. Registering from native via `FindClass` does **not** work either:
   `publish_from_bus()` runs on the emulation thread, and `FindClass` off the main
   thread uses the bootstrap classloader, which cannot see app classes.
4. **The snapshot's size comes from the engine, not from Java.** The two games'
   panels are 1024×768 and 1200×800, so `ThorPanelBridge.width()/height()` ask
   `nativeSize()` and cache the first positive answer. It is deliberately not cached
   on `UnsatisfiedLinkError`: the panel polls before the engine library is loaded, so
   the first calls throw by design, and latching there would pin The Lost Age's size
   and The Broken Seal's panel would never be read. It is asked **once per tick
   and at most once a second**, because the launcher and session processes never
   load an engine and every ask there is a thrown `UnsatisfiedLinkError` — a
   first cut asked three times a tick and filled logcat while the panel itself
   looked perfect. `nativeFetch`'s name and signature are left alone for the
   reason in §2.3.
5. **The display is matched by size (1240×1080) and nothing else.** `Display.getUniqueId()`
   is hidden API and reflection is blocked. An earlier "any other display" fallback put
   the panel on the 1920×1080 **top** screen, over the game, whenever the activity itself
   landed on the bottom panel. A wrong screen is worse than no screen.

---

## 3. Building

Everything builds inside a distrobox container called `gsbuild` (the host is Bazzite;
`/usr` is immutable, so dev headers live in the container):

```sh
distrobox enter --name gsbuild -- bash -lc '<command>'
```

Container needs: `gcc-c++ cmake ninja-build git pkgconf-pkg-config util-linux-core
SDL2-devel mesa-libGL-devel zlib-devel libstdc++-static python3 python3-pip
java-25-openjdk-devel`, plus pip `unicorn` and `capstone`. Fedora 45 gives GCC 16;
`BUILDING.md` requires GCC 15+ for its guaranteed tail transfers.

### The Lost Age, desktop — the fast loop

```sh
bash work/tmp/build-tla.sh          # ~3.5 min with --jobs 16
# binary: "The Lost Age/build/tla-linux/TLARecomp"
```
Use this for anything visible in a frame dump. It is far faster than the APK cycle.

### The Broken Seal, desktop

```sh
bash "The Broken Seal/scripts/gs_build.sh" --rom "$PWD/ROMs/The Broken Seal.gba" --jobs 16
```
**`--rom` must be absolute.** `gs_build.sh` does `cd "$repo"` into `The Broken Seal/`
before it parses its arguments, so a path relative to the collection root fails its
`-f` check with "Supply --rom with your USA/Europe ROM" — which reads like a missing
ROM rather than a missing `$PWD`.

Upstream has no Linux path for TBS. Two gaps this works around:
- `gs.ps1`'s **regenerate** step needs a BIOS and a disassembly ELF, but it only exists
  to rebuild `config/usa/main.toml`, which is already committed. Start at *recompile*
  and the ROM alone suffices.
- `CMakeLists.txt:269` wraps everything in `if(GSR_BUILD_LOCAL_RUNNER)` — including the
  `gsr_builder` target — yet that block refuses to configure until a corpus exists that
  only `gsr_builder` can generate. Broken by compiling `gsr_builder` directly from its
  eight sources.

`config/usa/game_code_plan.txt` is the authoritative corpus list: directory, TOML,
symbol prefix and relocatable origin:size for every one of the 144 corpora. **Read it
before deriving anything** — pattern-matching CMakeLists gives the right directory
names and the wrong symbol prefixes.

### Android APK

```sh
distrobox enter --name gsbuild -- bash -lc '
  cd /var/home/wingdom/workspace/gs-dualscreen
  export ANDROID_HOME=/var/home/wingdom/android \
         GSR_ANDROID_DIR=/var/home/wingdom/android \
         GSR_JDK=/usr/lib/jvm/java-25-openjdk
  python3 scripts/android/build_apk.py'
```
Add `--package-only` when **only** Java, manifest or resources changed — much faster,
skips the native build.

Toolchain lives in `~/android`: NDK `29.0.14206865`, build-tools 37.0.0, platform
android-37.0, `SDL2-2.32.10/`, `llvm/` (llvm-project 21.1.8). The phone's Clang and lld
are built once from that LLVM source (~1 h) and cached; the APK ships them because
GSRecomp compiles the game **on the device**.

The Android build **packages** a pre-built corpus rather than generating one, so both
games must already be built on this machine. The corpora are symlinked to the names it
expects:
```
The Lost Age/local/tla_block      -> local/tla_linux_block
The Broken Seal/local/gs011_block -> work/tmp/builder-work/gen
```

---

## 4. The device

`adb` is at `/var/home/wingdom/android/platform-tools`. Device `b063d8b9`, `odin2thor`,
**LineageOS 24 / Android 17**.

| | display 0 | display 1 |
|---|---|---|
| size | 1920×1080 | 1240×1080 |
| uniqueId | `local:4630946441858561667` | `local:4630946482288158084` |
| port | 131 | 132 |
| flags | PRESENTATION, SECURE, TRUSTED | the same **plus OWN_CONTENT_ONLY** |

```sh
adb install -r Releases/android/GoldenSunRecompiled.apk
adb shell am start --display 0 -n io.github.shmargus.gsrecomp/.LauncherActivity
adb exec-out screencap -p -d 4630946441858561667 > top.png      # PHYSICAL id, not 0
adb exec-out screencap -p -d 4630946482288158084 > bottom.png   # not 1
adb logcat -d -s GSR_THOR_PANEL
```

**After every install, re-point the engine symlinks** or the game forces a rebuild. The
link targets a path containing the install hash, which changes on each install:

```sh
NEW=$(adb shell pm path io.github.shmargus.gsrecomp | head -1 | sed 's|package:||;s|/base.apk||')
adb shell "run-as io.github.shmargus.gsrecomp ln -sf $NEW/lib/arm64/libtla_engine.so 'files/collection/games/The Lost Age/libtla_engine.so'"
adb shell "run-as io.github.shmargus.gsrecomp ln -sf $NEW/lib/arm64/libgs_engine.so  'files/collection/games/The Broken Seal/libgs_engine.so'"
```
This reduces but does not always eliminate the rebuild — the launcher also validates the
build against the APK, so expect ~20 s sometimes.

Reaching a game by synthetic taps: The Lost Age at `(1440,660)`, then "Only this game"
at `(720,740)`, wait ~45 s.

Launch with `--display 0`: an ordinary launch can land on the bottom panel, and the
panel then correctly refuses to draw over itself.

The Thor is the owner's daily driver. **Do not change system settings.** Installing this
app, reading, and screenshots are fine.

---

## 5. Measurement tooling

All on the desktop build. Savestates in `work/states/`:

| slot | scene |
|---|---|
| `tla.state1` | field |
| `tla.state2` | in-game menu |
| `tla.state4` | shop |
| `tla.state5` | battle |
| `tla.state6` | world map (L) |
| `tla.state7` | overworld map (R / Select) |
| `tla.titlemenu` | the title menu, cursor on Continue (scripted: START at 2400, saved at 2640) |
| `tla.battlelobby` … `tla.repair` | eleven scripted TLA states: Battle Mode lobby, 3 enemies, boss, 4-member battle, Piers / all eight joined, Djinn screen with 8, inn, Sanctum, Artifacts, Repair |
| `tbs.party4`, `tbs.party4-battle`, `tbs.repair` | Mia joined (field, battle vs 3 Vermin); Repair with a broken Travel Vest |
| `tbs.battlelobby` | Battle Mode lobby (6400), trip file 9 party: Isaac Garet Ivan Lv 5. Title START 5000, Right×3 to Battle, A, A |
| `tbs.threeenemy` | Custom Battle, 3 Vermin, Isaac's commands (13400). Unblocks: battle pointer / touch / ranges on 3+ enemies |
| `tbs.boss` | Custom Battle, Bosses page: Mystery Man alone, commands (12400). Unblocks: battle pointer, boss or tall enemy |
| `tbs.djinn3` | Djinn screen, Isaac Garet Ivan, Flint and Forge (9300, from `trip-2026-12/tbs.file9-worldmap`). Unblocks: TBS Djinn Give with 3 members |
| `tbs.vault` | Vault entrance (10500): file9, Retreat travel to Vault (`FieldPsynergyRetreat=1`, picker by `GSR_PANEL_PAD_AT`) |
| `tbs.inn` | Vault inn, Isaac at the counter, A = "Welcome to our inn." (10850). Unblocks: inn |
| `tbs.sanctum` | Vale Sanctum, below the Great Healer, A = "What aid do you seek?" (10760). Unblocks: Sanctum |
| `tbs.artifacts` | Vault weapon shop, Artifacts list: Magic Rod 380, 667 coins; A, A = carrier pick (11550). Unblocks: Artifacts party pick |
| `tbs.flint-exit` | Djinn tutorial, before it: Isaac + Garet at Vale's world-map exit (7950); Down ~60 frames fires Flint's event ("Oh!"). Unblocks: Djinn tutorial |
| `tbs.flint-lesson` | Djinn tutorial, Flint's "Now, I'll briefly teach you how to use Djinn." (10300); A every ~126 frames runs the lesson's Djinn screens |

Every state (its frame, party, what it unblocks, what was poked to get it), what each
battery save file holds, and the scripts and RAM addresses that make more: `thor/notes/2026-12-17-savestates.md`. Each scripted
state reloads to the byte (or pixel) of a direct run.

```
GSR_LAYER_REPORT=1          DISPCNT + BGCNT for the captured frame
GSR_OAM_REPORT=1            on-screen sprite census by priority and palette
GBARECOMP_HIDE_BG=02        suppress BG layers, digits 0..3
GBARECOMP_HIDE_OBJ=1        suppress every sprite
GBARECOMP_HIDE_OBJ_PRIO=0   suppress sprites by OBJ priority
GSR_MAP_PANEL=<dir>         dump the composed panel as PNG
GBARECOMP_FRAMEDUMP_DIR=<dir> GBARECOMP_FRAMEDUMP_START=2 GBARECOMP_FRAMEDUMP_COUNT=1
GBARECOMP_STATE_OUT=<path> GBARECOMP_STATE_AT=<frame>   write one savestate, then stop
GBARECOMP_INPUT_REPLAY=<trace>   frame-indexed KEYINPUT, "<frame>,0x3ff" per line
--load-state <path>         load a savestate
GSR_RAM_POKE=<frame>@<hex addr>=<hex byte>,…   byte writes at or after a frame (warps, party, coins)
GBARECOMP_MEM_DUMP=<frame>:<path>   EWRAM, IWRAM, IO, palette, VRAM, OAM back to back
```

`GBARECOMP_STATE_OUT` / `_AT` and `GBARECOMP_INPUT_REPLAY` are how a game with no
savestates gets one: savestates are otherwise only writable from the keyboard, which a
scripted run cannot press. Three traps, each of which cost real time (details in
`notes/2026-12-01-tbs-layers.md`):

- **`--tcp` cannot drive a game.** Its game thread only calls `step_frame()`; the present
  hooks are installed after the TCP block returns, so a game-side runner never runs and
  the game stalls on the first screen the runner takes part in. It is still the right
  tool for *observation* (`read_oam`, `read_io`, `screenshot`).
- **The TCP `screenshot` renders from the PPU only**, so it cannot show a runner-painted
  screen. Capture with `GBARECOMP_FRAMEDUMP_DIR`, which writes `live_fb` after the
  present override — what actually reaches the screen.
- **A savestate is not automatically restorable.** On TBS, one saved on a stable screen
  round-trips perfectly while one saved mid-dialogue restores into a wedge that looks
  like a plausible screen. **Compare a reload against the direct run at the same frame
  before trusting a new savestate.**

### Savestates are made by hand

**A session like this cannot play the game.** Scripted input through
`GBARECOMP_INPUT_REPLAY` or the `--tcp` channel drives some screens and is ignored by
others — The Broken Seal's intro prompt takes nothing at all, from any button, in any
pattern, over tens of thousands of frames, while a controller passes it on the first try.
Do not read that as a broken build; it is the edge of what can be driven from a script.

So the savestates come from the owner playing, which is where `work/states/tla.state1..7`
came from. The recipe, in full:

```sh
cp thor/keybinds.ini "The Broken Seal/build/gs-linux2/"     # ONCE per build dir
cd "The Broken Seal/build/gs-linux2"
GBARECOMP_STATE_BASE=…/work/states/tbs ./GoldenSunRecomp --rom "…/The Broken Seal.gba"
```

**The `keybinds.ini` step is not optional.** The engine's defaults put A on `X` and B on
`Z` (`kDefaultBinds`), and on this machine letter scancodes never reach the guest while
arrows, Return and the function keys do — so a default build lets you walk around and
talk to nobody. `thor/keybinds.ini` moves A to `Space`, B to `Backspace`, L/R to
`PageUp`/`PageDown`. The engine reads the file from the directory holding the binary, and
build directories are gitignored, so the tracked copy is the one that survives; each
game's build dir needs its own. This has cost two sessions now.

`Shift+F2`..`Shift+F10` write slots 1..9 as `<base>.stateN`; plain `F2`..`F10` load them.
Those are handled ahead of the rebindable path on the raw keycode, so `keybinds.ini` does
not affect them. Launch from a normal terminal, never from the Claude desktop terminal
(§8). One play-through yields every scene a sweep wants.

**On the Thor** (no keyboard, so no slots): tap ≡ at the right edge of the top screen,
then **Save capture** (upstream's report feature, 8d65742). It writes a loadable state at
the next safe boundary, plus the last two seconds of frames (57–68 MB a folder), to
`files/collection/games/The Lost Age/logs/tla_rewind_NNNN/report.state` or
`…/The Broken Seal/logs/gpu_rewind_NNNN/report.state`. Pull it and load it as any state:

```sh
adb shell "run-as io.github.shmargus.gsrecomp ls 'files/collection/games/The Lost Age/logs'"
adb exec-out run-as io.github.shmargus.gsrecomp cat "files/collection/games/The Lost Age/logs/tla_rewind_0001/report.state" > work/states/tla.<scene>
./TLARecomp --rom … --load-state work/states/tla.<scene>
```

Checked 2026-12-10 in both games: written on the Thor, loaded by the desktop build
(`savestate_loaded`, TLA frame 8463, TBS 7046).

The other way works too: push a desktop state to the Thor as a slot,
`/storage/emulated/0/Golden Sun Recompiled/Saves/<game>.state9`, and load it with
`adb shell input keyboard keyevent 140` (F10 = slot 9). **Loading one rewrites
`Saves/<game>.sav4-9`** (measured 2026-12-10: 1206 bytes of the owner's TBS file).
Back up `Saves/` first, restore it after, and delete the slot file.

**THE BASELINE TRAP.** For a no-suppression baseline pass `GBARECOMP_HIDE_BG=off`, never
an empty value. A savestate restores a *latched framebuffer*, and `present_first()` serves
that latch instead of re-rendering whenever one exists and the view has not changed — so a
static scene never refreshes. The latch is only bypassed while suppression is requested
(non-empty variable). An empty baseline therefore compares a **cached** frame against
live renders and silently invalidates the whole run. `off` contains no digit 0–3, so it
hides nothing while still forcing a live render.

This cost a full 30-capture sweep before it was caught. The tell: mode-2 scenes reported
84%+ change on BG0 and BG1, layers that do not exist in mode 2. The corrected run reads
0.0% there, which is how you know a sweep is sound.

**The other side of it.** `off` also keeps the graphics card stood down for the whole run,
so every frame is the console's. The player sees the card's frames, which differ on the
frames around a mask change. A check of what the top screen *shows* (menu flashes, the R
map's held picture) therefore runs with `HIDE=""` (launcher conditions) and reads the
frames themselves. Two trip bugs read 0 px under `off` and thousands under `""`
(`thor/notes/2026-12-17-trip-bugs.md` §2).

---

## 6. What has been measured

### Layer attribution, The Lost Age (% of frame changed when that layer is hidden)

| scene | mode | BG0 | BG1 | BG2 | BG3 |
|---|---|---|---|---|---|
| field | 2 | 0.0 | 0.0 | 14.6 | **85.1** |
| menu | 0 | **93.0** | 0.1 | 0.0 | 0.0 |
| shop | 0 | **53.2** | 4.3 | 4.9 | 18.4 |
| battle | 1 | **12.7** | 0.0 | **62.6** | 0.0 |
| world map (L) | 2 | 0.0 | 0.0 | 28.2 | **68.8** |
| overworld map (R) | 0 | 0.0 | **98.6** | 0.0 | 0.0 |

The "menu" row is `tla.state2`, the Item screen. The main menu itself is BG0 + priority 0
in both games (TBS town: BG0 15.30%), `notes/2026-12-08-main-menu-bottom.md`.

**The three affine rows were corrected on 2026-12-01**; the mode-0 rows are unchanged and
were never affected. Suppression used to be measured through a renderer that could not
draw an affine layer, so **battle's BG2 read 0.0% when it is really 62.6%** — the affine
backdrop owning two thirds of the frame, recorded as owning none of it. Field and world
map (L) moved a few points. See "The affine fix" below; the A/B is in
`notes/2026-12-01-tbs-layers.md`.

GBA modes gate which layers exist: mode 0 all four regular; mode 1 BG0/BG1 regular plus
BG2 affine; mode 2 BG2/BG3 affine only. A layer showing `ON` in mode 2 is a stale
register bit.

Per-scene registers: field and world map are **mode 2**; menu, shop and overworld map
**mode 0**; battle is **mode 1 and the only scene using hardware windows** (win0+win1),
so its UI is clipped as well as layered. The overworld map is `DISPCNT 0x1340`, BG1
256-colour — matching `tla_flat_map.h`'s documented values exactly.

### Sprite priority — the clean discriminator

| scene | prio 0 | prio 1 | prio 2 | prio 3 |
|---|---|---|---|---|
| field | — | — | player (2) | — |
| menu | portraits + icons (8) | — | — | — |
| shop | UI (26) | — | actor (4) | shelf deco (4) |
| battle | cursor (1) | — | battlers (4) | — |
| world map (L) | — | — | player/ship (3) | — |
| overworld map (R) | label (8) | **player marker (3)** | — | — |

**Priority 0 is the interface in all six scenes, and nothing else ever occupies it.**
So `GBARECOMP_HIDE_OBJ_PRIO=0` is a general "hide the sprite-drawn UI" switch.

The R-map player marker is priority-1 sprites at `x[103..121] y[74..96]`. Map pixel
(X,Y) shows at console (X − BG1HOFS, Y − BG1VOFS); BG1HOFS is io `0x14`, BG1VOFS io
`0x16`, both 9-bit.

**OAM census caveat:** an enabled entry means nothing. The game *parks* unused sprites
off-screen rather than disabling them — a field frame has 126 entries at exactly
(192,192). Count only entries inside 240×160, or every scene reports "128 visible".

### What this implies

- **Menu, battle UI and the R-map are each isolated on one layer**, with nothing sharing
  it. That is the precondition for hiding them on top and redrawing below — but it is
  only half of it, and the two halves come apart on the R-map. Isolation says the layer
  can be removed cleanly; it says nothing about what is left when you do.
  **Measured 2026-12-01: on the R-map, nothing is left but the backdrop**, in both
  games, because the game turns BG2/BG3 off in DISPCNT and the field stops being
  rendered. The menu is the case where both halves hold.
  Re-rendering the field instead is also out: the map's picture needs all 48 KB
  of background video memory and takes it, so **2–3% of the field's tilemap
  region survives**, against a **76%** control between two genuine field scenes.
  What works is holding the console's last picture of the field.
  See `notes/2026-12-01-status-panel.md` §1 and §3a.
- **Hiding BG0 in the menu reveals the live field still rendering underneath** — exactly
  the DS arrangement. This is the menu only; see the previous point for the R-map. The remaining difficulty is *input*, not visuals: the game still
  believes its menu is on screen and still takes D-pad and A for it.
- **The shop is the holdout**: no single BG layer owns it, though its sprites are cleanly
  priority 0. *Corrected 2026-12-08:* BG1-3 are the shop's room (the town's registers);
  the interface is BG0 + priority 0 alone, as the menus (`notes/2026-12-08-shop-bottom.md`).

### Bare raster versus what a player sees — settled

Every Lost Age table above was taken by running the binary directly, with no launcher. A
launcher session sets `GSR_GPU_FIELD_ONLY=1`, which switches the console compositor off
and lets the graphics card draw instead, so the open question was whether those numbers
describe the screen or only the raster.

**While suppression is active they are the same picture.** Measured across six Broken Seal
scenes, ten captures each, with the full `add_common_environment()` set: five of the six
are byte-identical in both modes, every capture. Hiding anything makes the card stand down
(15d8794 / 2026-12-01), so the console's own raster is what reaches the screen.

The exception is the **mode-2 overworld**, which differs by up to 94.17% — and for the
reason in the next heading, neither of its two numbers is authoritative.

### The affine fix — why the affine rows moved

**Hiding a layer used to force `ppu.render()`, the frame-at-once compositor, which cannot
reproduce a scene whose registers change per scanline.** Ordinary play never uses that
path: `present_first()` serves the latched framebuffer that the *per-scanline* rasteriser
built — and `render_scanline()` consults `hide_bg_layer()` while building it, so **the
latch is already suppressed and scanline-accurate**. It was being discarded because a
savestate carries `latched_fb_`, so a restored latch predates the suppression request and
the old code could not tell the two apart.

It can now. `GbaPpu` records which suppression flags the latch was drawn with
(`latched_framebuffer_matches_suppression()`, deliberately not serialized and cleared on
restore), and `present_first()` serves the latch whenever it matches. When a re-render is
genuinely needed — the first present after a restore — `render_current_lines()` re-renders
from each row's own recorded registers instead of the end-of-frame snapshot.

Measured on The Lost Age: same savestate, same 150th present, only the binary differing.

| scene | mode | before | after |
|---|---|---|---|
| field | 2 | 0.0 0.0 21.9 97.4 | 0.0 0.0 **14.6 85.1** |
| battle | 1 | 12.3 0.0 **22.0** 0.0 | 12.7 0.0 **62.6** 0.0 |
| world map (L) | 2 | 0.0 0.0 40.1 91.5 | 0.0 0.0 **28.2 68.8** |
| menu | 0 | 92.6 0.1 0.0 0.0 | 92.6 0.1 0.0 0.0 — **identical** |

Mode 0 is bit-identical before and after, which is the check that the change is confined
to the scenes it was meant for. Capture noise floor: 0.00%.

The same fix makes **hiding a layer on a field or overworld scene actually work**, which
it previously could not in either game — and it is why the Thor's torn world map (below)
is worth re-testing.

**Method, now that the latch is what gets served:** capture **past the first present after
a restore**. The restore lands mid-frame, so that frame's recorded rows straddle it and it
falls back to the re-render; from the next frame the latch takes over. Five of The Broken
Seal's six scenes reproduce their saved frame exactly on the first present and all six do
from the second. The Lost Age's framedump only ever fires on its restored frame, so use
`GBARECOMP_WINDOW_SHOT` / `_AT` there instead (add `--window --frames N` or the run never
exits).

### The Broken Seal — measured 2026-12-01

Savestates `work/states/tbs.state1..6`, made by hand (§5). Measured bare; every row is
byte-identical under launcher conditions except the overworld.

| scene | mode | windows | BG0 | BG1 | BG2 | BG3 |
|---|---|---|---|---|---|---|
| overworld | 2 | — | 0.0 | 0.0 | 34.8 | **61.3** |
| overworld + menu | 0 | — | 15.3 | **74.1** | 0.0 | 0.0 |
| town | 0 | — | 0.0 | 4.1 | 24.2 | **64.5** |
| shop | 0 | — | **58.3** | 2.7 | 10.6 | 21.0 |
| battle | 1 | **win0+win1** | 9.8 | 0.0 | **64.7** | 0.0 |
| map screen | 0 | — | 0.0 | **98.6** | 0.0 | 0.0 |

| scene | on screen | prio 0 | prio 1 | prio 2 |
|---|---|---|---|---|
| overworld | 4 | — | — | party (3.70) |
| overworld + menu | 8 | menu (6.45) | — | party (3.70) |
| town | 5 | — | — | actors (2.29) |
| shop | 22 | UI (7.00) | — | actor (0.66) |
| battle | 4 | cursor (0.19) | — | battlers (6.18) |
| map screen | 12 | label (0.95) | marker (0.48) | — |

**What carries over:**

- **Priority 0 is the interface in both games**, in every scene that has one, and nothing
  else ever occupies it. `GBARECOMP_HIDE_OBJ_PRIO=0` is a general "hide the sprite-drawn
  UI" switch for the pair.
- **The map screen is the same construction as TLA's R-map, to the decimal**: `DISPCNT
  0x1340`, BG1 256-colour owning **98.6%** against TLA's 98.6%, label at priority 0 (0.95
  vs 0.93), marker at priority 1 (0.48 vs 0.49). `tla_flat_map.h`'s documentation is worth
  trying verbatim on TBS.
- **Battle matches in structure** and is the only scene in either game using both hardware
  windows. **The shop is the holdout in both**, spread across all four layers (the room;
  its interface is BG0 + priority 0, `notes/2026-12-08-shop-bottom.md`).
- **TBS parks unused sprites at exactly (192,192)**, same as TLA — the census caveat
  carries over unchanged.

**What does not:** TLA's in-game menu is **BG0 at 93.0%**; TBS's overworld menu is **BG1 at
74.1%**. The layer conventions are not shared. (Caveat: TBS slot 2 is the menu opened on
the overworld, not the in-town main menu TLA slot 2 captured; the in-town menu is
unmeasured.)

**And the map screen's identical registers do not mean identical data.** Measured
2026-12-01 while giving the panel to TBS: the screen is the R-map's configuration to
the decimal, but TBS's map is **240×160 with BG1HOFS/VOFS pinned at 0** and a
contiguous 30×20 tilemap — the console shows the whole map, there is no scroll, and
the picture is **one** packed cartridge asset (27 of the table at `0x08320000`, 224
colours then the image) rather than TLA's 48 packed rows behind a ring. The sweep's
"`tla_flat_map.h` is worth trying verbatim" was right about the screen and wrong about
what is behind it. `notes/2026-12-01-tbs-map-panel.md` §2 has the full comparison.

**Scene equivalence:** TBS has no second map screen, so its single map screen corresponds
to TLA's **R-map**. Its "overworld" shares the mode-2 configuration of TLA's **field** and
**world map (L)**. "Town" is a second TBS field scene with no counterpart in the TLA set.

`thor/notes/2026-12-01-tbs-layers.md` has the method and the before/after.

## 7. Rules that are not negotiable

**Never hardcode a USA ROM address.** Always `gs::rom()` / `GS_ROM()`. Upstream supports
11 revisions per game — five languages, Portuguese, Polish, and the romhacks (Reloaded,
Dawn of Djinn ×2, Jenna Edition, Maheo, Balance Age) — and the address table has a
`reloaded` column already measured. One raw address silently breaks ten revisions.
`gs::rom()` aborts loudly on an address with no measured counterpart, and upstream's
address-table generator is **not** in the repository, so a new address means
hand-maintaining `config/<rev>/address-overrides.toml`.

**Never commit or publish ROMs, savestates, translated game code, or frame captures.**
They are Nintendo's. `/work/` is gitignored and holds all of it. Record findings as
numbers, addresses and prose — never extracted content or images. `assets/cartridge_*.png`
(gitignored) come from an upstream release's `assets/payload.zip`; `build_apk.py` refuses
the old 2-3 KB placeholders. `ic_launcher_foreground.png` is a local placeholder, also gitignored.

**ROM SHA-1s.** Stock TLA `b500663220cb9bf56b9f8e8c0c544f1d6fa3a824`; stock TBS
`5c4695205413df7db52b9a184815a07783999971`. Reloaded is supported upstream as revision
`rl` but at **1.83a** (TBS `448e73f5…`) and **1.83** (TLA `e045d22f…`) — 1.82c will not
be recognised.

---

## 8. Gotchas that have each cost real time

- **A build piped through `tail` lies.** `set -e` cannot see through a pipe and the exit
  code is `tail`'s. Grep the log for `Done:` or `finished: exit code 0`. This produced
  false "success" reports three separate times, including one where a stale APK got
  installed and tested.
- **`nohup … &` inside a tracked command** detaches the real work and reports a
  meaningless exit code. Run it in the foreground of a background task instead.
- **Gitignored files do not travel into a git worktree.** `/work/` — ROMs, savestates,
  build scripts — will not be in a fresh worktree. Reference the main checkout.
- **Letter keys do not reach the guest.** A and B default to `X` and `Z`, and neither
  arrives; arrows, Return and F-keys do. Copy `thor/keybinds.ini` next to each game's
  binary before playing — see §5. The same symptom is worse from the Claude desktop
  terminal (below), but it is not limited to it.
- **Don't launch GUI apps from the Claude desktop terminal.** It sets `argv[0]` to the
  AppImage (so anything resolving paths from its own executable looks in the wrong
  place — GSRecomp reads its config dir from `argv[0]`) and injects `GDK_BACKEND=x11`,
  `DISPLAY=:0` on a Wayland session, under which SDL silently drops letter-key scancodes
  while arrows and Return still work.
- **XML comments cannot contain `--`.** `aapt2` reports it only as "invalid token" on the
  line below.
- **The engine is a plug-in, not a loaded library** — see §2.3.
- **Nested heredocs through `distrobox enter` inside zsh get mangled.** Write the script
  to a file and run that.
- **zsh is not bash**: `shopt` fails, and unquoted globs in `--include=*.h` get expanded
  by the shell before `grep` sees them.

---

## 9. Relationship to upstream

Work on `main` and push to this fork; conflicts get fixed when upstream is pulled in.
No PRs go back. Upstream is active — multiple releases a week — and the engine is
vendored rather than a submodule, so merges will be merges, not fast-forwards.

Two bugs were reported upstream and fixed in `c6d65fb`: `tla_rom_revisions.py` and
`verify_rom.py` were imported by published tools but excluded by each game's
`/tools/*` gitignore allowlist, so a clean clone could not run the documented Linux
build. The same pattern still hides `The Broken Seal/scripts/gs_build.sh` in our own
fork (force-added here).

## 10. Credit

Everything that makes this possible is upstream's: the static recompiler, the engine,
and the reverse engineering behind `tla_flat_map.h`, which already reconstructs the
whole world map host-side. This fork adds a second screen.
