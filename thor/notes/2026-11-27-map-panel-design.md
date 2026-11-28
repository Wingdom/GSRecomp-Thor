# Bottom-screen map panel — design v1 (2026-11-27)

GS Tier 1 (read-only companion panel). Scope: put Golden Sun: The Lost Age's
flat world map on the AYN Thor's bottom screen, whole, while the game runs
untouched on the top screen.

## Why this feature first

`The Lost Age/src/tla_flat_map.h` already reconstructs the entire flat world
map host-side, and its measured registers match the slot-7 savestate exactly
(`DISPCNT 0x1340`, mode 0, BG0+BG1+OBJ, `BG1CNT 0x8682` 256-colour). It is the
only scene measured where BG2 and BG3 are disabled, so its content sits on the
fewest layers of anything in the game.

The decisive property: **the map is 512x384 but the console only ever shows a
256x192 window of it** (the game scrolls by rewriting tile graphics; VRAM holds
only the window). The bottom screen can therefore show something the GBA
physically cannot - the whole map at once. That is a real feature, not a
mirror, and it needs no new reverse engineering.

## Data sources (all existing)

| what | where |
|---|---|
| full map pixels, 512x384 | `tla_flat_map` (unpacks ROM file 0x24 via `tla_rom::unpack`) |
| palette | live BG palette, converted `round(c * 255 / 31)` as the GPU does |
| viewport origin | BG1HOFS / BG1VOFS - map pixel (X,Y) shows at console (X-HOFS, Y-VOFS) |
| scene is the flat map | `DISPCNT == 0x1340` and EWRAM+0x428 == 2 |
| trust check | the per-frame row agreement `tla_flat_map` already performs |

Nothing here needs a new address measured, which matters because
`gs::rom()` aborts on an address with no counterpart in every revision.

## Panel contents (v1)

- The whole 512x384 map, integer-scaled 2x to 1024x768, centred on the
  1240x1080 panel (comfortable margins, no filtering, pixel-exact).
- A viewport rectangle showing what the top screen is currently displaying.
- A player marker.
- A status strip in the remaining space: location name, party, coins.

Deliberately NOT in v1: touch input of any kind. Read-only keeps it Tier 1,
which means no desync risk and no guest writes.

## Transport

Follow the DBZ Thor port's structure (same `gbarecomp` lineage):

1. `gs_lower_state.h` - a frozen ABI. Fixed `std::array<std::int32_t, N>` for
   scalars, plus a separate pixel buffer with a `generation` counter.
   Unavailable values stay -1, never invented.
2. Published only at the guest frame boundary, snapshot-style, so the Android
   reader never races the emulation thread.
3. The map bitmap is re-uploaded only when `generation` changes; scalars go
   every frame. Map rows change rarely, so this is nearly free.
4. JNI bridge class exposing the snapshot to the Android side.

**Design rule, non-negotiable:** never hardcode a USA ROM address. Everything
goes through `gs::rom()` / `GS_ROM()`, which buys Reloaded and the other nine
revisions for free. One raw address silently breaks ten revisions.

## Display plumbing (Thor)

A self-starting `ContentProvider` registering `ActivityLifecycleCallbacks` and
a `DisplayManager.DisplayListener`, opening a `Presentation` on the bottom
panel. This never touches the SDL activity.

Two deviations from the DBZ implementation, both forced by findings in
`Ayn/thor/findings/dual-screen.md` for this LineageOS build:

- **Pin the panel by `uniqueId`** (`local:4630946482288158084`, port 132), not
  by DBZ's "any display that isn't mine, scoring 1240x1080". On this build an
  ordinary launch lands on display 1, so the game itself may be on the bottom
  panel - DBZ's heuristic would then put the panel on the top screen, exactly
  inverted.
- **Launch the game with `am start --display 0`.** Do NOT use
  `dontMoveToTop`: it fixes launch targeting but blanks the bottom panel,
  which is measured and fatal here.

`OWN_CONTENT_ONLY` on display 1 is fine - `Presentation` is the supported path
for it.

## Single-screen fallback

Most people have no Thor. Follow the FF7 port: a floating toggle revealing the
panel, or portrait mode with the map below the game. Designed in from the
start, not retrofitted.

## Build order

1. **C++ publisher + desktop preview.** Buildable and testable today on the
   working Linux build: publish the snapshot and render the panel into a
   second window or dump it as PNG. This de-risks the map extraction, the
   palette conversion, the viewport maths and the ABI - everything except
   Android.
2. **Android panel.** Blocked on Track C: `scripts/android/build_apk.py` is
   hardcoded Windows (`.exe` tool invocations, `windows-x86_64` NDK prebuilt
   path, MinGW paths, `%LOCALAPPDATA%`). Porting it is prerequisite work.

Step 1 is the whole feature minus the display surface, and it is unblocked.

## Later (not v1)

Promoting the map to GS Tier 3 - hiding BG1 on the top screen so the map lives
only on the bottom - is attractive but currently impossible: `GBARECOMP_HIDE_BG`
sets the flags and `hide_bg_layer()` is consulted, yet output pixels never
change (see 2026-11-27-layer-registers.md). Unresolved, and not on this path.

---

# Track B: display plumbing verified on the Thor — 2026-11-28

Device b063d8b9, odin2thor, **Android 17** (LineageOS 24), GSRecomp 0.9.1
installed (`io.github.shmargus.gsrecomp`).

## Confirmed

- Display 0: 1920x1080, `local:4630946441858561667`, port 131, layerStack 0
- Display 1: 1240x1080, `local:4630946482288158084`, port 132, layerStack 1
- **Both carry `FLAG_PRESENTATION`**; display 1 also `FLAG_OWN_CONTENT_ONLY`.
  Both `canHostTasks true`. Display 1 `state ON`.
- Two apps run on the two screens simultaneously and independently:
  GSRecomp's launcher on display 0, CocoonShell's `ExternalDisplayActivity`
  on display 1. **This is the architecture the panel needs, working.**

## The predicted bug did NOT occur

`am start` with no `--display` put GSRecomp on **display 0**, and
`mTopFocusedDisplayId` stayed 0. The design doc assumed the opposite, from
`Ayn/thor/findings/dual-screen.md` ("every ordinary launch lands on display
1"), and planned to pin the game with `am start --display 0` and target the
panel by uniqueId to avoid an inverted layout.

`/vendor/etc/display_settings.xml` shows display 1 with
`isHomeSupported="true"` and **no `dontMoveToTop`** — so the old finding's
trade-off (correct launch targeting XOR a live bottom panel) does not apply
on this build. Both hold at once. Something changed since that scan; the
likely cause is CocoonShell now owning display 1, but that is unconfirmed.

**Consequence:** pinning by uniqueId is still the right defensive choice (it
costs nothing and cannot invert), but `am start --display 0` is not required.

## Tooling note

`screencap -d` wants the **physical** display id, not the logical one:
`adb exec-out screencap -p -d 4630946441858561667` (top) /
`-d 4630946482288158084` (bottom). `-a` captures all active displays. This
makes panel output visually verifiable from here.

## Still open

Whether a `Presentation` can take display 1 while CocoonShell holds it with a
real activity. That is now the only untested piece of the plumbing.

## Presentation test app — PROVEN 2026-11-28

Built `work/paneltest/` (minimal APK, 12.7 KB, no Gradle: aapt2 -> javac ->
d8 -> zipalign -> apksigner, against build-tools 37.0.0 / android-37.0).
Installed as `dev.gsdual.paneltest`.

Result: **a Presentation from one app owns display 1 at full 1240x1080 while
GSRecomp runs on display 0.** Verified by screencap of both panels with
GSRecomp `RUNNING` and `mTopFocusedDisplayId=0`.

### Two corrections to this design

1. **uniqueId pinning does not work from a normal app.** `Display.getUniqueId()`
   is hidden API; reflection is blocked on Android 17. The app fell back to
   matching **1240x1080**, which is what DBZ does and what we should do.
   Keep the uniqueId as a comment, not as the mechanism.

2. **Never dismiss the Presentation in `onPause()`.** The first build did
   (copying DBZ's lifecycle) and the panel died the moment anything else
   foregrounded. DBZ gets away with it because its ContentProvider lives in
   the *game's own process*, so the foreground activity IS the game. A panel
   in a separate process must keep the Presentation alive across pause.

### Also measured

Launching GSRecomp rotates display 0 to **rotation 2** (upside down): all its
activities are `screenOrientation="sensorLandscape"`, which permits both
landscape orientations, and auto-rotate is on. Not caused by the panel.
Cameron's `Ayn/thor/findings/display-rotation.md` has the verified runtime
fix: `settings put system user_rotation 0` +
`wm set-ignore-orientation-request true -d 0`.

### Tooling

`adb exec-out screencap -p -d <PHYSICAL id>` — 4630946441858561667 (top),
4630946482288158084 (bottom). Logical ids are rejected.
