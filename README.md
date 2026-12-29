# GSRecomp-Thor

Golden Sun and Golden Sun: The Lost Age on two screens, for the **AYN Thor**
and other dual-screen Android handhelds. The game plays on the top screen;
the party, menus, map and battle commands sit on the touch screen below.

This is an unofficial fork of
[Golden Sun Recompiled](https://github.com/Shmargus/GSRecomp), which turns
the Game Boy Advance games into native programs by static recompilation. This
fork, based on its 0.9.7, builds only the Android app.

<p align="center">
  <img src="screenshots/press-start.png" width="45%" alt="Golden Sun on the AYN Thor: the title screen on top, PRESS START on the bottom screen">
  &nbsp;
  <img src="screenshots/world-map.png" width="45%" alt="The Lost Age on the AYN Thor: the overworld on top, the world map on the bottom screen">
</p>
<p align="center"><sub>On the AYN Thor. Left: Golden Sun's title, PRESS START below.
Right: The Lost Age's overworld; R brings up the world map below.</sub></p>

> [!IMPORTANT]
> Unofficial, noncommercial fan project. Not affiliated with, endorsed or
> sponsored by Nintendo or Camelot Software Planning; Golden Sun is a
> trademark of Nintendo. **No game data is included.** You need your own
> legally obtained USA ROMs:
>
> | Game | SHA-1 |
> |---|---|
> | Golden Sun (The Broken Seal) | `5c4695205413df7db52b9a184815a07783999971` |
> | Golden Sun: The Lost Age | `b500663220cb9bf56b9f8e8c0c544f1d6fa3a824` |

## Devices

| Device | Status |
|---|---|
| AYN Thor, LineageOS (Android 17) | Tested: both games, both screens, touch |
| AYN Thor, stock Android | Should work, not tested yet |
| Other dual-screen Android handhelds | Should work, not tested yet: the bottom panel goes to whatever second screen Android reports, at any size |
| Single-screen Android devices | Not tested; there is no bottom panel without a second screen |

Needs Android 9 or newer, 64-bit ARM and OpenGL ES 3.1.

## Features

### The bottom screen

- **Party status** while a save is in play: portraits, level, HP and PP,
  the current place, coins, play time and Djinn on standby.
- **Tap a party member** for their Items, Equipment, Psynergy, Djinn and
  Status. Tap an item, a healing Psynergy or a field Psynergy to use it at
  once, without opening the game's menu: if it needs a target, tap who. A
  line shows what happened ("Herb on Garet: +30 HP"), or the game's reason
  when nothing does ("Garet's HP is already full"). On the Djinn tab, tap a
  Djinni to Set it or put it on Standby, or drag it onto another member to
  give or trade it; the page shows the class and stat change before you
  confirm. Tap the name, or swipe it left or right, for the next or
  previous member. With the controller, L and R change the tab, the D-pad
  moves the highlight, A uses it and B closes the page; while the page is
  open the game doesn't see those presses.
- **Trackers:** tap the Djinn gems for every Djinni found so far and where
  the rest hide, and for each place's treasure, taken or not.
- **Drag** a party member onto another to change the order, or, on the
  game's Djinn screen, a Djinni onto another member to give or trade it.
- **World map:** press R on the world map to see the whole map on the bottom
  screen, with the party marked. The field stays on top. R or B closes it.
- **Room map:** in towns and dungeons, tap **MAP** in the top-right corner (or
  the place name) for the whole room, with the party leader marked as they
  walk. Tap the map to zoom in on the leader, and again for the whole room.
  Where R does nothing in the game the corner reads **R: MAP**, and R opens
  and closes the map; B closes it too. With a Psynergy shortcut set on R, R
  stays the game's.
- **Menus below, game above:** the main and START menus, the Djinn screens,
  the title screen, New Game questions and name entry all open on the bottom
  screen.
- **Shops, inns and sanctums:** the keeper and their words stay on top; the
  bottom screen is a counter of its own. Buying lists the wares with their
  prices (greyed when the coins don't reach) and every party member at once:
  can they equip the highlighted ware, what it would replace, and how Attack,
  Defense and Agility change (green up, red down), or how many they carry;
  BAG FULL when theirs is. Tap a hero to buy it for them. The game still
  sells: its prices, its "equip it now?" question and its refusals. Sell
  (with how many), Artifacts, Repair (broken items in red), the inn's and the
  sanctum's choices and Yes/No are big buttons too. With a controller, the
  D-pad moves the highlight, A on a ware goes to the heroes, A aims, B
  cancels, A again buys. Out on the field, when someone asks a Yes/No
  question, their words stay on top and YES and NO are big buttons below (B
  is No, as in the game). **Shop counter of our own** off (START ▸ Quality of
  Life) shows the game's own shop windows below instead, and field questions
  on top.
- **Battles:** the bottom screen has its own battle menu: big buttons for the
  commands, the Psynergy (with PP costs), Djinn, Summon and Item lists, and
  the targets, with every fighting hero's HP and PP along the foot and a
  Status page for any of them (tap a hero). The game still decides: greyed
  entries are the ones it would refuse, and each pick goes back as its own
  buttons. The round's messages show below too; the fight stays on top with
  the game's target marker. With a controller, the D-pad moves the highlight,
  A picks (on a target, A aims and a second A picks), L/R turn a list's page.
  **Battle menu of our own** off (START ▸ Quality of Life) shows the game's
  own battle interface below instead.

### Touch

- A tap does exactly what the buttons would do, so saves and progress are the
  same either way.
- Swipe a list to turn its page. In menus, **BACK** in the bottom-right
  corner is the B button; in battle it is top right.
- **≡** (beside the top picture) opens the settings on the bottom screen.
  Clicking the left stick (L3) opens and closes them too; change or clear
  that button under **Hotkeys ▸ Settings Menu**. Every page opens there too, with switches, sliders and lists to tap (or
  the D-pad and A; B goes back), while the game stays on top. **Save state**
  and **Load state** show nine slots with place, party and play time;
  **Bottom screen** dims it, or lets it go black when idle. **>>** is fast
  forward.

### From Golden Sun Recompiled

Quality of Life options (walking speed, encounter rate, battle speed and
more), Randomizer and Challenge Mode, cheats (now also walking through
walls), wider views, and music mods. The
Romhack button loads Golden Sun Reloaded, Dawn of Djinn and Jenna Edition
(The Broken Seal) and Golden Sun Reloaded and Maheo Hack (The Lost Age) from
your patched ROM. Reloaded for The Broken Seal is played on the Thor; the
others are tested on the desktop build.
A romhack's saves are named after the hack, not its version (`The Broken Seal
(Reloaded).sav`), so your progress carries when the hack updates; saves under
older names are copied over once and left in place. A save state
made with another version shows "Made with …" on its slot and asks before it
loads, since it may not work in the new version.

## Install

1. Download the APK from
   [Releases](https://github.com/Wingdom/GSRecomp-Thor/releases) and install
   it (allow installs from your browser or file manager when Android asks).
2. Open **GSRecomp Thor** on the top screen. When asked, allow access to all
   files: your ROMs, saves and music live in the `GSRecomp` folder on internal
   storage.
3. Tap The Broken Seal or The Lost Age and choose your ROM. The first start
   builds the game from your ROM on the device, with a progress bar. It does
   this once, and again after an update.
4. Load a save or start a new game; the bottom screen fills in.

To update, install the new APK over the old one. Saves are kept.

**Start from a frontend.** Cocoon, ES-DE, NeoStation or any frontend that
starts emulators by activity can start a game straight away: point it at
`io.github.shmargus.gsrecomp/.PlayActivity` and pass the ROM as the intent's
data (a file or content URI) or as the string extra `rom` (a path), or name
the game with the extra `game` (`tbs` or `tla`). The ROM only says which game
(from its header, else its file name); the app plays its own copy in
`GSRecomp/ROMs`, so pointing the frontend at that folder is simplest. The
game opens on the top screen with the panel below; quitting it returns to the
frontend, and a game that is already running comes back instead. From a
computer:

```sh
adb shell am start -n io.github.shmargus.gsrecomp/.PlayActivity --es game tla
```

**Launch from Cocoon.** Cocoon 3.12 and later can add GSRecomp Thor as a
player for the Golden Sun ROMs it already lists. Set each game up once in the
app first (step 3 above).

1. In Cocoon, open **Settings ▸ Library & data ▸ Platforms ▸ Custom players**
   and press **Y**.
2. Fill in: Type **App**, Name `GSRecomp Thor`, Platform **Game Boy
   Advance**, App **GSRecomp Thor**, Activity
   `io.github.shmargus.gsrecomp.PlayActivity`, Game sent as **File (URI)**
   (File (Path) works too), File types `gba`. Leave the advanced settings as
   they are.
3. On each Golden Sun game in Cocoon, press **Y ▸ Edit ▸ Player** and choose
   **GSRecomp Thor**. Leave your usual emulator as the platform's default
   player: GSRecomp Thor plays only Golden Sun, and any other ROM opens its
   game picker.
4. Tap the game in Cocoon. It opens on the top screen with the bottom screen
   below; quitting it returns to Cocoon.

If the Activity list has no PlayActivity, turn on **Show advanced settings**
and enter the launch arguments by hand:
`-n io.github.shmargus.gsrecomp/.PlayActivity`,
`-a android.intent.action.VIEW`, `-d {file.uri}`, one per line.

```text
GSRecomp/
  ROMs/    the ROMs you chose (copied here)
  Saves/   battery saves and save states
  Music/   optional music mods
```

**Music mods.** FLAC recordings in `Music/TBS` (`1-01` to `1-43`) and
`Music/TLA` (`2-01` to `2-54`), each folder with its `loops.txt`, replace the
soundtrack and loop where the game loops. Turn them on with **Enable Music
Mod** in the launcher's settings or in game under Audio. Vincent Dortel aka
[Juste-D](https://www.youtube.com/@JusteDni)'s remastered soundtracks are
available as a
[ready-made music mod](https://drive.google.com/file/d/1oMiW5pYbjg3Dl9LHHVEYZLpP3jZoryLo/view?usp=drive_link),
shared with his permission.

## Build from source (Linux)

The APK carries no game code: it builds each game on the phone from the
player's ROM. Building the APK still needs both games built on the PC first,
from your own ROMs.

**Tools.** GCC 15 or newer, CMake, Ninja, Git, pkg-config, the SDL2, OpenGL
and zlib development packages, static libstdc++, Python 3 with `unicorn`,
`capstone` and Pillow, and a JDK 21 or newer. On Fedora:

```sh
sudo dnf install gcc-c++ cmake ninja-build git pkgconf-pkg-config util-linux-core \
    SDL2-devel mesa-libGL-devel zlib-devel libstdc++-static python3 python3-pip \
    java-25-openjdk-devel
python3 -m pip install --user unicorn capstone pillow
```

For the Android part, put these in one folder (for example `~/android`): the
Android SDK with NDK `29.0.14206865`, build-tools `36.1.0` and platform
`android-36`; the SDL `2.32.10` source as `SDL2-2.32.10`; and the
llvm-project `21.1.8` source as `llvm`.

**Build.** From the repository root, with your ROMs at
`ROMs/The Broken Seal.gba` and `ROMs/The Lost Age.gba`:

```sh
bash "The Lost Age/scripts/tla_build.sh" --rom "$PWD/ROMs/The Lost Age.gba" --jobs "$(nproc)"
bash "The Broken Seal/scripts/gs_build.sh" --rom "$PWD/ROMs/The Broken Seal.gba" --jobs "$(nproc)"
ln -sfn builder-work/gen "The Broken Seal/local/gs011_block"

export ANDROID_HOME=~/android GSR_ANDROID_DIR=~/android GSR_JDK=/usr/lib/jvm/java-25-openjdk
python3 scripts/android/build_apk.py --release --version <version>
```

The APK lands in `Releases/android/GoldenSunRecompiled.apk`. Without `--release`
you get a separate test app instead, "GSRecomp Thor Dev"
(`io.github.shmargus.gsrecomp.dev`, `Releases/android/GSRecomp-Thor-dev.apk`).
It installs beside the real one and keeps its files in its own `GSRecomp-Dev`
folder.

The first APK build also compiles Clang and lld for the phone, which takes
about an hour. The APK is signed with `local/android/gsrecomp-sideload.keystore`,
made on first use: keep it, or a new APK will not install over the old one.

## Licence and credits

- The engine in `engine/` is an edited copy of Matthew Stan's
  [gbarecomp](https://github.com/mstan/gbarecomp), licensed under the
  [PolyForm Noncommercial License 1.0.0](engine/LICENSE). Nothing here runs
  without it, so **this project is noncommercial**.
- The rest of the repository: see [LICENSE](LICENSE).
  [ATTRIBUTION.md](ATTRIBUTION.md) says who owns what;
  [engine/THIRD_PARTY_ATTRIBUTION.md](engine/THIRD_PARTY_ATTRIBUTION.md) and
  [engine/MODIFICATIONS.md](engine/MODIFICATIONS.md) cover the code taken from
  mGBA (MPL-2.0) and JRickey/gba-recomp (MIT or Apache-2.0); font licences
  are in [licenses/](licenses/).
- [Golden Sun Recompiled](https://github.com/Shmargus/GSRecomp) by Shmargus
  is the project this fork is built on: the recompilation, the launcher and
  everything that makes the games run.
- Vincent Dortel aka [Juste-D](https://www.youtube.com/@JusteDni), for the
  remastered soundtracks and his permission to share them.
- David Reid, for [dr_flac](https://github.com/mackron/dr_libs).
- [ethubert](https://github.com/ethubert), for Golden Sun Recompiled's own
  second screen (0.9.7). This app shows its bottom screen instead wherever
  it finds one, so only one of the two is ever up.
