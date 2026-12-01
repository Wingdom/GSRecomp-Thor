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
- **The whole 512×384 world map renders on it**, live from the running game, on every
  screen rather than only the map screen. The GBA can only ever show 256×192 of that
  map, so this is something the hardware cannot do.
- **Layer and sprite attribution is measured** for six scenes of The Lost Age.
- **Per-BG and per-sprite-priority suppression works on the device**, for both games,
  through F1 > Video > Layers.

Known-wrong or unfinished: everything except the map is missing from the bottom
screen; every in-game measurement is still The Lost Age's, because The Broken Seal has no
savestates yet (see §5 and §6).

---

## 2. Architecture of the second screen

```
running game (emulation thread)
   └─ tla_map_panel::publish_from_bus()      once per presented frame
        ├─ reads ROM / EWRAM / IO / palette from gbarecomp::active_bus()
        ├─ decodes the map via tla_flat_map::map_rows()
        └─ composes 1240×1080 ARGB into a mutex-guarded snapshot + generation
   ↓
ThorPanelBridge.nativeFetch(int[])            JNI, 10 Hz poll
   ↓
ThorPanel (Application subclass)              Presentation on display 1
```

**Key files**

| file | role |
|---|---|
| `The Lost Age/src/tla_map_panel.h` | panel composer, published snapshot, JNI entry |
| `The Lost Age/src/tla_flat_map.h` | upstream's reconstruction of the flat world map from ROM file `0x24`; its header comment documents the tile layout, the palette conversion and the registers. Read it first. |
| `The Lost Age/src/tla_rewind.cpp` | installs the per-frame present hook `publish_from_bus()` rides |
| `scripts/android/java/.../ThorPanel.java` | Application subclass; opens the Presentation |
| `scripts/android/java/.../ThorPanelBridge.java` | JNI; loads the engine by soname |
| `engine/src/gba/gba_ppu.{h,cpp}` | `g_hide_bg0..3`, `g_hide_obj`, `g_hide_obj_prio` |
| `engine/src/runtime/runtime.cpp` | `GSR_LAYER_REPORT`, `GSR_OAM_REPORT`, latch bypass |
| `engine/src/runtime/host_config_ui.h` | `ConfigUiState`, already carries `hide_bg0..3` |

### Four non-obvious things that make it work

1. **`publish_from_bus()` hangs off `tla_rewind.cpp`'s present hook**, which the runner
   installs unconditionally. Its original home in `tla_field_draw.h` only runs on the
   opt-in `GSR_GPU_FIELD` path — an environment variable, and environment variables
   cannot be set for an app launched from the Android launcher. That made it dead on
   the only platform that matters.
2. **The panel is an `Application` subclass, not a `ContentProvider`.** A multiprocess
   provider is only created in a process that *touches* it, and nothing in the game
   process ever did. An `Application` is instantiated in every process of the app.
3. **Java loads the engine by soname itself** (`System.loadLibrary("tla_engine")`).
   Java binds `native` methods only against libraries *it* loaded; the game `dlopen()`s
   the engine as a plug-in by path, so `nativeFetch` could never resolve otherwise. It
   threw `UnsatisfiedLinkError` forever while the native side published happily into a
   buffer nobody read. Registering from native via `FindClass` does **not** work either:
   `publish_from_bus()` runs on the emulation thread, and `FindClass` off the main
   thread uses the bootstrap classloader, which cannot see app classes.
4. **The display is matched by size (1240×1080) and nothing else.** `Display.getUniqueId()`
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
bash "The Broken Seal/scripts/gs_build.sh" --rom ROMs/"The Broken Seal.gba" --jobs 16
```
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

---

## 6. What has been measured

### Layer attribution, The Lost Age (% of frame changed when that layer is hidden)

| scene | BG0 | BG1 | BG2 | BG3 |
|---|---|---|---|---|
| field | 0.0 | 0.0 | 12.9 | **86.4** |
| menu | **93.0** | 0.1 | 0.0 | 0.0 |
| shop | **53.2** | 4.3 | 4.9 | 18.4 |
| battle | **12.6** | 0.0 | 0.0 | 0.0 |
| world map (L) | 0.0 | 0.0 | 27.1 | **71.6** |
| overworld map (R) | 0.0 | **98.6** | 0.0 | 0.0 |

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
  it. That is the precondition for hiding them on top and redrawing below.
- **Hiding BG0 in the menu reveals the live field still rendering underneath** — exactly
  the DS arrangement. The remaining difficulty is *input*, not visuals: the game still
  believes its menu is on screen and still takes D-pad and A for it.
- **The shop is the holdout**: no single BG layer owns it, though its sprites are cleanly
  priority 0.

### Bare raster versus what a player sees — settled

Every table above was taken by running the binary directly, with no launcher. A
launcher session sets `GSR_GPU_FIELD_ONLY=1`, which switches the console compositor off
and lets the graphics card draw instead, so for a year the open question was whether
those numbers describe the screen or only the raster.

**On a screen the card barely touches, they are the same picture, byte for byte.**
Measured on The Broken Seal's name entry with the full `add_common_environment()` set:
baseline and every per-layer and per-priority capture has an identical MD5 in both modes.
Hiding anything makes the card stand down (that is the 15d8794 / 2026-12-01 fix), so the
console's own raster is what reaches the screen. With *nothing* hidden the two differ by
4.08% — the card's rendering against the console's — but that is exactly the case where no
layer is being attributed.

**Do not generalise that to scenes the card actually renders.** On The Broken Seal's world
map, standing the card down produces a **torn, non-deterministic** picture: hiding BG0
twice gives two frames 81.69% different from each other, while nothing-hidden is
reproducible to a 0.21% noise floor. The world map is what the card exists for (per-row
affine, `world_rows_mixed` / `ShutterRows`), and the console compositor cannot stand in for
it. Hiding a layer there is not usable as it stands — see
`notes/2026-12-01-tbs-layers.md` §3b, which names the experiment that decides whether the
fault is the hand-back or the compositor.

### The Broken Seal — measured 2026-12-01, and mostly blocked

TBS gets the same two edits as The Lost Age and they are verified on the Thor: F1 > Video
> Layers now changes the picture in a launcher session, both ways, with no magenta.

The sweep is **deferred, waiting on TBS savestates**. Nothing a scripted session can
inject moves the intro's "Name the other characters?" prompt (four buttons at frame 3000,
four held/tapped patterns for 6 000 frames each under the launcher environment, and
24 000 frames of the engine's own masher track all give byte-identical frames) — but a
controller moves it immediately. **Savestates for this project are made by hand**, which
is where `work/states/tla.state1..7` came from; see "Savestates are made by hand" in §5.
Field, menu, shop, battle and world map are unmeasured, not unreachable.

What the two reachable scenes give, in **both** modes, with identical numbers:

| scene | mode | BG0 | BG1 | BG2 | BG3 | sprites |
|---|---|---|---|---|---|---|
| name entry | 0 | **33.5** | 0.0 | 0.0 | 0.0 | 3.62, all priority 0 (6 on screen) |
| intro prompt | 0 | 0.0 | 0.0 | 0.0 | 0.0 | none on screen |

- Both scenes are `DISPCNT 0x1540`: BG0 (prio 0) and BG2 (prio 1, 256-colour) enabled,
  BG1 and BG3 off, **no hardware windows**.
- **BG0 alone carries the name entry**, and hiding priority 0 is byte-identical to hiding
  every sprite — so as far as one scene can show it, TBS agrees with The Lost Age that
  **priority 0 is the interface**.
- **BG2 is occluded, not empty.** Hiding BG2 alone changes nothing, but hiding BG0 reveals
  the Golden Sun logo on BG2 underneath. Subtraction cannot tell "no content" from
  "content behind something opaque".
- **TBS parks unused sprites at exactly (192,192)**, the same as The Lost Age — 122 of 128
  entries on the name entry, none disabled. The census caveat carries over unchanged.
- The intro prompt is immune to hiding *everything* at once while `[layers] first consult`
  confirms the renderer saw the flags. The game is also wedged on that screen; treat the
  row as an artefact rather than a scene.

`thor/notes/2026-12-01-tbs-layers.md` has the method, the before/after, and the three
tooling traps that cost the most time.

---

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
and `ic_launcher_foreground.png` are locally generated placeholders, also gitignored.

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
