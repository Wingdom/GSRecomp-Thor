# CLAUDE.md — GSRecomp-Thor

## Working style
- Do the work. Give answers, not essays. Reports lead with the result and stay short.
- No tangents. A bug, idea or cleanup outside the task gets one line in the final report, then stop. The owner decides whether to spend on it.
- Stop when the deliverable is done. No self-audits or polish passes unless asked.
- Notes in `thor/notes/`: at most ~100 lines — the numbers, how to reproduce, what is still open. Write each note once; do not rewrite it across commits.
- Measure, don't assume. Comments and older notes can be stale; two gating bugs came from trusting them.
- Prefer numbers to images. Diff PNGs with a script and report pixel counts. Look at a screenshot only when a human-style check is truly needed; images are expensive.
- Long builds run in the background with output to a log file. Do not poll them or stream whole logs into context; grep for the result.

## What this is
Fork of Shmargus/GSRecomp, Android-only, dual screen on the AYN Thor. Work on `main`, push to the `thor` remote, never `origin`. No PRs go upstream.
- Decided: the target is Android on the Thor only. No Windows, macOS or desktop-Linux compatibility to keep; the Linux desktop build exists for measurement. Don't spend effort on other OSes.

## Non-negotiables
- Never a raw USA ROM address: always `gs::rom()` / `GS_ROM()`. Upstream supports 11 revisions per game; one raw address silently breaks ten.
- Never commit ROMs, savestates, frame captures, translated game code or extracted graphics. `/work/` is gitignored and holds all of it. Record findings as numbers and prose.
- ROM SHA-1s: TLA `b500663220cb9bf56b9f8e8c0c544f1d6fa3a824`, TBS `5c4695205413df7db52b9a184815a07783999971`.

## Build
- Everything builds in the distrobox `gsbuild`: `distrobox enter --name gsbuild -- bash -lc '<command>'`.
- TLA desktop (fast loop, ~3.5 min): `bash work/tmp/build-tla.sh` → `The Lost Age/build/tla-linux/TLARecomp`. Success line: `finished: exit code 0`.
- TBS desktop: `bash "The Broken Seal/scripts/gs_build.sh" --rom "$PWD/ROMs/The Broken Seal.gba" --jobs 16` (`--rom` must be absolute).
- APK, inside `gsbuild` from the repo root:
  ```sh
  export ANDROID_HOME=/var/home/wingdom/android GSR_ANDROID_DIR=/var/home/wingdom/android GSR_JDK=/usr/lib/jvm/java-25-openjdk
  python3 scripts/android/build_apk.py            # add --package-only if only Java/manifest/resources changed
  ```
  Output `Releases/android/GoldenSunRecompiled.apk`. Success line: `Done:`.
- The APK packages pre-built corpora, so build both games first. Symlinks: `The Lost Age/local/tla_block -> local/tla_linux_block`, `The Broken Seal/local/gs011_block -> work/tmp/builder-work/gen`.
- Piped build exit codes lie (`| tail` reports tail's code). Grep the log for the success line.
- Write scripts to a file and run that; nested heredocs through `distrobox enter` in zsh get mangled.
- `timeout` does not propagate through `distrobox enter`. Background the binary inside the container and `kill` it there; check `ps -eo pid,cmd | grep "[T]LARecomp"` for strays.
- `pkill -f TLARecomp` kills your own shell; match `[T]LARecomp`.
- Gitignored files (`/work/`, `*/local`, ROMs) are not in a fresh worktree; reference the main checkout.
- zsh is not bash: no `shopt`; quote globs like `--include='*.h'`.

## Device (AYN Thor)
- `adb` = `/var/home/wingdom/android/platform-tools/adb`, device `b063d8b9`.
- Install: `adb install -r Releases/android/GoldenSunRecompiled.apk`
- After EVERY install, re-point the engine symlinks or the game rebuilds:
  ```sh
  NEW=$(adb shell pm path io.github.shmargus.gsrecomp | head -1 | sed 's|package:||;s|/base.apk||')
  adb shell "run-as io.github.shmargus.gsrecomp ln -sf $NEW/lib/arm64/libtla_engine.so 'files/collection/games/The Lost Age/libtla_engine.so'"
  adb shell "run-as io.github.shmargus.gsrecomp ln -sf $NEW/lib/arm64/libgs_engine.so  'files/collection/games/The Broken Seal/libgs_engine.so'"
  ```
- Launch: `adb shell am start --display 0 -n io.github.shmargus.gsrecomp/.LauncherActivity` (without `--display 0` it can land on the bottom panel).
- Screencap by PHYSICAL id: top `-d 4630946441858561667`, bottom `-d 4630946482288158084` (not 0/1). Log tag `GSR_THOR_PANEL`.
- Taps on the game's on-screen buttons need `input swipe X Y X Y 220`; a plain `input tap` can fall between polls.
- Buttons: `input keyboard keyevent --longpress <code>` (66 START = Enter, 52 A, 54 B, 50 R; 103 and 108 do not reach the game); a short keyevent can fall between polls.
- D-pad one step: `input keyboard keycombination -t 100 59 <19|20|21|22>` (Shift held with the arrow); `--longpress` on an arrow moves twice.
- It is the owner's daily driver. Do not change system settings. Restore any switch you flip; delete any dumps you leave on it.
- The Thor may be unplugged. Do not block on it: finish the desktop side and list what still needs the device.

## Measurement (desktop build)
- Match launcher conditions: `source work/tmp/launcher-env.sh` (sets `GSR_GPU_FIELD_ONLY=1` etc.). The bare binary is not what a player sees.
- Baseline trap: no-suppression baseline is `GBARECOMP_HIDE_BG=off`, never empty — empty serves a cached latch frame and invalidates the run. Soundness tell: mode-2 scenes read 0.0% on BG0/BG1.
- `HIDE_BG=off` also keeps the graphics card stood down, so it hides top-screen glitches the Thor shows. Check those on the card path, as the device runs (`thor/notes/2026-12-17-trip-bugs.md` §2).
- Capture past the first present after a savestate restore; that frame straddles the restore.
- Frame numbers are absolute PPU frames, not offsets from the savestate.
- OAM census: unused sprites are parked at (192,192); count only entries inside 240×160.
- TLA framedump fires only on the restored frame. For TLA use `GBARECOMP_WINDOW_SHOT` / `_AT` with `--window --frames N`.
- Title screen from a cold boot, no savestate: `work/tmp/title-screen.sh`.
- `--tcp` can observe but not drive a game. Scripted input cannot pass every screen; savestates come from the owner playing (`work/states/`, recipe in README §5).
- Scripted runs can write the battery save next to the ROM. Use a scratch ROM dir with copies of the saves.
- Env-var list and savestate slots: README §5.
- States for scenes play has not reached (3+ enemies, boss, 4/8-member party, inn, Sanctum, Artifacts, Repair, Djinn tutorial), both games, and what each save file holds: `thor/notes/2026-12-17-savestates.md`.

## Never launch the game from the Claude desktop terminal
It sets `argv[0]` to the AppImage and injects `GDK_BACKEND=x11`, so config paths and letter keys break. Use headless runs, or ask the owner to launch from a normal terminal.

## Bookkeeping
- When an item is done: delete its line from `thor/CHECKLIST.md`, add one line under **Completed** below (date, what, note), and tick it in `thor/ROADMAP.md`.
- Completed lines stay one line each. This file loads into every session.
- Use the commit attribution line your own session instructions give you.

## Where things live (reference, not required reading)
- `thor/README.md` — what works, architecture, measurements, full gotcha list.
- `thor/CHECKLIST.md` — what's left to do, one line each.
- `thor/ROADMAP.md` — design detail and history for every item.
- `thor/notes/` — dated measurement notes; open the one your task names.

## Completed
- 2026-11-28 · APK and both games build on Linux (`build_apk.py`, `gs_build.sh`).
- 2026-11-28 · Panel owns display 1 from the game's APK; native snapshot → JNI → Bitmap.
- 2026-11-29 · Env-var gates are F1 settings: Video > Layers; Game > Save bottom panel frames.
- 2026-11-29 · Panel log quietened: each failure reported once per process.
- 2026-12-01 · World map on the bottom screen in both games, cartridge palette, party marker from world position (TLA 512×384 ×2, TBS 240×160 ×5); `shared_game/map_panel.h`.
- 2026-12-01 · Layer suppression works on the device in both games, field and affine scenes included.
- 2026-12-01 · Layers and sprites measured in both games, both render modes; priority 0 is the interface.
- 2026-12-01 · Decided, do not reopen: party status rests on the bottom screen; R summons the map.
- 2026-12-02 · Party status with portraits, both games, only while a file is loaded.
- 2026-12-02 · R swaps the bottom screen to the map; the top holds the last field picture (the map leaves nothing underneath).
- 2026-12-02 · Pre-game screens on the bottom in a gold frame: PRESS START, title menu, Continue/Copy/Erase; scaled to fill it (12-04).
- 2026-12-02 · Touch foundation: tap = START on the title and in the intro. Recipe for new taps: `thor/notes/2026-12-02-panel-touch.md` §4.
- 2026-12-03 · Tap a title-menu option to choose it, both games.
- 2026-12-03 · New Game questions on the bottom screen, by touch; same Result as buttons.
- 2026-12-04 · Name keyboard and seed grid on the bottom screen, by touch; same result as buttons.
- 2026-12-07 · Tap a party row for that member's items (icons, names, counts, E), both games; `2026-12-07-party-items.md`.
- 2026-12-07 · Panel chrome: place, coins, live play time on the party panel, both games; `2026-12-07-panel-chrome.md`.
- 2026-12-07 · Member page tabs Items | Equipment; Equipment = the game's View equipment, both games; `2026-12-07-equipment.md`.
- 2026-12-07 · Psynergy tab: the game's field Psynergy list with icons and PP, both games; `2026-12-07-psynergy.md`.
- 2026-12-08 · Djinn on standby: four element counts at the foot of the party panel, both games; `2026-12-08-djinn-standby.md`.
- 2026-12-08 · TBS's in-town main menu measured: BG0 + priority 0, as TLA's; `2026-12-08-main-menu-bottom.md`.
- 2026-12-08 · Main menu and its screens on the bottom screen, both games, from a RAM flag; `2026-12-08-main-menu-bottom.md`.
- 2026-12-08 · START menu (Save, Quality of Life, settings) on the bottom screen too, both games; `2026-12-08-start-menu-bottom.md`.
- 2026-12-08 · Hero stays on the top screen under full-screen menus: held sprites (`g_panel_hold_objects`), both games; `2026-12-08-held-sprites.md`.
- 2026-12-08 · Field background tiles held too under full-screen menus (TBS town squares gone, no flash): `g_panel_hold_bg`; `2026-12-08-held-backgrounds.md`.
- 2026-12-08 · Battle interface on the bottom screen, both games: BG0 + BG1 priority-0 rows + prio-0 sprites, from the battle slot; windows harmless; `2026-12-08-battle-bottom.md`.
- 2026-12-08 · Battle target pointer on both screens: over the battler on top, over its name/HP box below; `2026-12-08-battle-bottom.md` §6.
- 2026-12-08 · Shop windows on the bottom screen, both games: BG0 + prio 0 (BG1-3 are the room), from the menu workspace slot; `2026-12-08-shop-bottom.md`.
- 2026-12-08 · Merged upstream 0.9.3/0.9.4 (to 97e30ef); panel output byte-identical (724/724); Android updater and system seed box off for the fork.
- 2026-12-08 · On the Thor, R keeps the field on top (Android latch was blank; the keep now renders it); Message from Jim removed; panel retry logs once per process; `2026-12-08-map-hold-device.md`.
- 2026-12-09 · Tap a save (Continue/Copy/Erase/Save) and the icon menus (main, Pause, shop, Yes/No; ground = B), both games, tap = buttons; `2026-12-09-menu-touch.md`.
- 2026-12-09 · Touch the lists in the menus: picks, Item/Psynergy lists, item commands, shop wares, QoL, settings; both games, tap = buttons; `2026-12-09-list-touch.md`.
- 2026-12-09 · Touch the Djinn screen: Djinni (A), heads, L/R lines, TBS Set/Give; both games, tap = buttons; `2026-12-09-djinn-touch.md`.
- 2026-12-09 · Touch Sell, Buy carrier, Give/Psynergy targets, Current Djinn; both games, tap = buttons; `2026-12-09-more-lists-touch.md`.
- 2026-12-09 · Djinn "Is this OK?" by touch: question A, R line R, below B; both games, tap = buttons; `2026-12-09-djinn-confirm.md`.
- 2026-12-09 · Touch in battle, both games: command icons, pickers (rows, page marker), ally HP box columns, enemy name = A, ground = B; tap = buttons; `2026-12-09-battle-touch.md`.
- 2026-12-10 · Battle Status screen by touch (L / R), multi-page battle pickers verified, battle entry measured clean, both games; `2026-12-10-battle-touch-more.md`.
- 2026-12-10 · Thor check: battle taps and Status L / R, both games; empty pickers now take ground = B; `2026-12-10-battle-touch-more.md` §7.
- 2026-12-10 · Battle pointer kept on top by the target pick, not BG0 coverage: no blink as it slides in, no hand/icon flash; both games; `2026-12-10-battle-pointer.md`.
- 2026-12-10 · Range targets: side pointers (blended, affine) kept on top, centre only below; keep cap 8; `tla.twoenemy` from the Thor save; `2026-12-10-range-pointers.md`.
- 2026-12-10 · Touch BACK below the frame (bottom right) on menus, shops and battle lists, both games; tap = B; canvas grows into the letterbox only then; `2026-12-10-touch-back.md`.
- 2026-12-10 · Tap an item or field Psynergy on the member page: the game's own menu is driven by buttons to Use / A, both games; rows the game refuses ignore taps; `2026-12-10-tap-to-use.md`.
- 2026-12-10 · Drag a party row onto another (Status R/L) and a Djinni onto another member (A, choice, OK; game picks Give/Trade), both games, = buttons; `2026-12-10-drag.md`.
- 2026-12-10 · TLA `hang_dump.log` at launch gone: TLA never HALTs, so the watchdog arms at the first HALTCNT write (TBS still armed); `2026-12-10-hang-watchdog.md`.
- 2026-12-10 · No empty bottom frame as field menus open/close: party panel before, last menu picture after, both games; `2026-12-10-menu-empty-frames.md`.
- 2026-12-10 · Savestates on the Thor: ≡ → Save capture (upstream report state), pulled by adb and loaded on desktop, both games; README §5; trip sheet `thor/TRIP.md`.
- 2026-12-10 · APK from fdf2dd8 on the Thor; smoke test both games: save load, START menu, R map, battle; no TLA hang dump.
- 2026-12-17 · Trip bug: in a battle target pick the command band (the bobbing icon) is A, allies and enemies, both games; tap = A (0 bytes).
- 2026-12-17 · Trip bug: 2+ enemies show every name in the battle label window; tap a name = walk + A (0 bytes), both games.
- 2026-12-17 · Trip bug: TBS party panel shows prologue Jenna (id 5); panel reads all 8 records, not Challenge Mode's 4 heroes.
- 2026-12-17 · Trip bug: swipe a paged list (menu items/Psynergy, battle pickers) to turn its page, both games; swipe = Right/Left (0 bytes).
- 2026-12-17 · Trip bug: party panel's "R: MAP" only on the world map, where R opens one; towns and dungeons leave it out, both games.
- 2026-12-17 · Trip bug: R map on the Thor, top no longer cut in half: kept field drawn from the VBlank capture's per-row registers; `GSR_KEEP_RENDER=1` tests it on desktop.
- 2026-12-17 · Trip bug: closing a field menu no longer shows the party window on top for 2 frames (card path); menu kept 2 frames past its flag, both games; `2026-12-17-trip-bugs.md`.
- 2026-12-17 · Trip bug: R map top whole on the Thor (3 of 3): keeps from R's close-in refused, desktop card path keeps like the device; `2026-12-17-trip-bugs.md` §4.
- 2026-12-17 · Trip bug: field menu opens with no window on top, Thor 0/3 Sol Sanctum + World Map: menu opens at VBlank; TBS "13 px" was water; `2026-12-17-menu-open.md`.
- 2026-12-18 · Trip bug: TBS Djinn tutorial top no longer garbage: event-opened full-screen screens (flags 0x152/0x166) are field menus, field held from a two-frame copy; `2026-12-18-djinn-tutorial.md`.
- 2026-12-18 · Inn and Sanctum: already shop (0 px leak), now by touch: Yes/No (one double-size highlight wins), Sanctum party pick sites, both games, tap = buttons; `2026-12-18-inn-sanctum.md`.
- 2026-12-18 · Shop Artifacts and Repair by touch, both games: picks share Buy/Sell's sites (already tap = buttons), TBS Repair item grid wired; `2026-12-18-artifacts-repair.md`.
- 2026-12-18 · TBS Djinn with 3 members: no receiver screen (one option per member: Standby/Trade/Give); options counted from the party, Give tappable, drag on for 3+, = buttons; `2026-12-18-tbs-djinn-three.md`.
- 2026-12-18 · TLA Djinn screen with 8 members, scrolled: taps and drag land on the right Djinni, = buttons (0 B), no change; `2026-12-18-djinn-eight.md`.
- 2026-12-18 · Second party (TLA 8 members): panel shows the front four as the game's menus do; Piers's items, stats, Psynergy match; no change; `2026-12-18-second-party.md`.
- 2026-12-18 · Thor check: Flint lesson field whole on top, inn tap = buttons; a list note from a later frame (state load / rewind) is stale now; `2026-12-18-thor-check.md`.
- 2026-12-18 · Trip fixes checked on TLA: event-screen flags 0x152/0x166 ported; menu open/close, R map, band, swipe, Djinn ×4 = TBS (Thor 0/3, 3/3); `2026-12-18-tla-port.md`.
- 2026-12-18 · Battle pointer, 3 enemies: top = game; copy below now over the picked name's slot (was the game's label, under another name), both games; `2026-12-18-battle-states.md` §1.
- 2026-12-18 · Range pointers on 3 enemies, both games (TBS ranges first run): sides + centre on top = game, one copy below; no change; `2026-12-18-battle-states.md` §2.
- 2026-12-18 · Boss pointer (Ruffian, Mystery Man): top = game, copy over the name, 0 px in the HP box; no change; `2026-12-18-battle-states.md` §3.
- 2026-12-18 · Ally pointer, 4-member party: top = game for all four, copy centred above the HP x/x box; no change; `2026-12-18-battle-states.md` §4.
- 2026-12-18 · Battle touch, 4-member party: HP box column i = entry i, tap = buttons (0 B) on all four, both games; no change; `2026-12-18-battle-states.md` §5.
- 2026-12-18 · Battle touch, range / Djinn / summons on 3 enemies: name tap = buttons (0 B); whole-side picks (Vine, Granite, range 0xFF at sp+0x54) now take any name/column as A, both games; `2026-12-18-battle-states.md` §6.
- 2026-12-18 · Battle entry (boss + random, card path): 0 px leak; fixed a 1-3 frame field flash at every entry (card_first) and the boss wipe (BG1 prio 0) moved below; both games; `2026-12-18-battle-states.md` §7.
- 2026-12-18 · Cartridge art back on the picker: our APKs packed local placeholders since 56ced4e; real art from upstream release payload, `build_apk.py` refuses placeholders.
- 2026-12-18 · Side buttons are Android views (Material tonal ≡ and >>) in the black bars, off the picture; engine draws its own only while placing.
- 2026-12-18 · ≡ menu home is an Android dialog grid of Material tiles (same 12 entries, Resume); quit and controller questions are Android dialogs; pages unchanged.
- 2026-12-18 · Settings grid on the bottom screen: ≡ shows it there, tiles open their page on top and switch pages; top dialog only without the panel.
- 2026-12-18 · Quit question on the bottom screen in the settings grid's style (Cancel / Quit Game tiles, Don't ask again); top dialog only without the panel.
- 2026-12-18 · Picker cartridges: APK ships one blank shell; each game writes its label from the ROM's title logo at start, picker lays it in; `2026-12-18-cartridge-label.md`.
