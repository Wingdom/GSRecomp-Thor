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
- Buttons: `input keyboard keyevent --longpress <code>` (108 START, 52 A, 54 B); a short keyevent can fall between polls.
- It is the owner's daily driver. Do not change system settings. Restore any switch you flip; delete any dumps you leave on it.
- The Thor may be unplugged. Do not block on it: finish the desktop side and list what still needs the device.

## Measurement (desktop build)
- Match launcher conditions: `source work/tmp/launcher-env.sh` (sets `GSR_GPU_FIELD_ONLY=1` etc.). The bare binary is not what a player sees.
- Baseline trap: no-suppression baseline is `GBARECOMP_HIDE_BG=off`, never empty — empty serves a cached latch frame and invalidates the run. Soundness tell: mode-2 scenes read 0.0% on BG0/BG1.
- Capture past the first present after a savestate restore; that frame straddles the restore.
- Frame numbers are absolute PPU frames, not offsets from the savestate.
- OAM census: unused sprites are parked at (192,192); count only entries inside 240×160.
- TLA framedump fires only on the restored frame. For TLA use `GBARECOMP_WINDOW_SHOT` / `_AT` with `--window --frames N`.
- Title screen from a cold boot, no savestate: `work/tmp/title-screen.sh`.
- `--tcp` can observe but not drive a game. Scripted input cannot pass every screen; savestates come from the owner playing (`work/states/`, recipe in README §5).
- Scripted runs can write the battery save next to the ROM. Use a scratch ROM dir with copies of the saves.
- Env-var list and savestate slots: README §5.

## Never launch the game from the Claude desktop terminal
It sets `argv[0]` to the AppImage and injects `GDK_BACKEND=x11`, so config paths and letter keys break. Use headless runs, or ask the owner to launch from a normal terminal.

## Bookkeeping
- Tick the item's box in `thor/ROADMAP.md` when done.
- Do NOT edit the checklist artifact page; the coordinator thread maintains it.
- Use the commit attribution line your own session instructions give you.

## Where things live (reference, not required reading)
- `thor/README.md` — what works, architecture, measurements, full gotcha list.
- `thor/ROADMAP.md` — the tiered task list with checkboxes.
- `thor/notes/` — dated measurement notes; open the one your task names.
