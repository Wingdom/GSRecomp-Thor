# Picker cartridges: one shell in the APK, labels from the ROM — 2026-12-18

The APK ships one blank cartridge, `assets/cartridge_shell.png`. Each game
writes its label from the player's ROM; the picker lays it into the shell.
No label art is committed or packed.

## 1. The shell

- Cut from The Lost Age's cartridge art (192×128), cropped to its alpha box
  (6,0)–(186,127): **180×127**, 17 KB.
- Label area cleared to black (0,0,0): **x 25–154, y 34–106 inclusive,
  130×73** (`cartridge_art.h` `kShellLabel` = {25,34,155,107}, x1/y1
  exclusive). The 1-px dark border around it is kept.
- No Nintendo / Game Boy Advance / Camelot wordmark exists on the plastic at
  this size; nothing else needed clearing.

## 2. The logo in the ROM

Method: memory dumps (`GBARECOMP_MEM_DUMP`) at the title menu (TLA state
`tla.titlemenu` frame 2660; TBS cold boot, START at 5200, dump 5450), BG2
rendered from VRAM, then every asset of the table unpacked and searched.

| | TLA | TBS |
|---|---|---|
| asset table | `TLA_ROM(0x08680000)` | `GS_ROM(0x08320000)` |
| asset | **34** (USA at 0x086A8AB4) | **26** (USA at 0x083357F4) |
| +0x000 | 224 BGR555 colours (0x1C0 B) | same |
| +0x1C0 | `rom_unpack` stream → 38400 B | same |

- The 38400 bytes are a 240×160 picture: 600 8-bit tiles in reading order.
  It is the title menu's screen: logo on black (index 219 = 0x0000), TLA's
  copyright notice below it.
- The asset's palette equals the title menu's palette RAM: **224/224
  colours, both games**.
- The VRAM tiles are not stored verbatim anywhere (0 hits): the game
  dedupes them when it loads the picture. The decoded picture matches the
  rendered BG2 by eye; it is the source, not a copy of VRAM.
- Logo = first band of rows with content (a gap of 4+ empty rows ends it):
  TLA x 56–173, y 57–106 (118×50; the notice, rows 116–126, is left out);
  TBS x 60–189, y 50–109 (130×60, ™ included, exactly the label's width).
  Placed 1:1, centred on the label's black.

## 3. Where it runs

- The game library has `gs::rom()` / `TLA_ROM()`; the launcher and the
  builder do not. Each game's `rom_patch` (runs with the ROM bytes at load)
  calls `gsr::cartridge_label::write` (`shared_game/cartridge_label.h`),
  which writes **`cartridge_label.png` (130×73 RGB) beside the engine**
  (`argv[0]`'s folder, as `game_options.ini`). Rewritten only when the bytes
  change, renamed into place.
- The game library has no zlib, so it cannot read the compressed shell: the
  launcher composites (it already decodes PNGs). `make_cartridge` lays the
  label into `kShellLabel`; the glow and the Seamless cover BMP are made
  from that composite.
- So a cartridge shows its logo **after the game first starts** (a build
  with "Start the game when the build finishes", or a pick). Before that:
  the shell with "Golden Sun / <stem>" in plain text on the label.
- The picker stats both label files once a second and re-makes a cartridge
  whose file changed or vanished.
- Any revision whose asset is not laid out as measured (stream ≠ 38400 B,
  an index past the palette) writes nothing and logs one line; the picker
  keeps the named shell. Only the two USA ROMs were available to check.

## 4. Desktop check

In `gsbuild`: `bash work/tmp/cartridge-label-run.sh` runs each game headless
for 2 frames from a symlinked ROM and leaves `cartridge_label.png` in its
build folder. Against an independent Python decode of the same asset:
**0 px differ**, both games (TBS 5137 / TLA 2446 non-black px of 9490).
APK payload `assets/`: `cartridge_shell.png`, `launcher_logo.png` only.

Thor (APK from this commit, old `assets/cartridge_*.png` deleted from the
app's files first): named shells until built; "Build both" (~50 s) started
TBS, which wrote its label; a pick of TLA wrote its own within 4 s. Both
cartridges show the logo; saves md5-identical before/after (4 files).

## 5. Open

- Other revisions (Spain, Italy, France, Germany, romhacks): untested.
