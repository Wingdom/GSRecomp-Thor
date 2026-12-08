# R map: the top screen keeps the field on the Thor (2026-12-08)

## 1. What was wrong

On the device the top screen showed the game's own map while R was up;
desktop was fine. Every device log before this (TBS 12-02, 12-07; TLA 12-08)
has `[map-hold] on` / `off` and never `first held frame`: the hold never
engaged on Android.

One diagnostic line (`map-hold no picture`, once per process) said why:

    present 240x160 keep 0x0 due=31 no_latch=0 bad_size=0 blank=31 kept=0

All 31 copies of the console's latched picture were blank. On Android the card
draws the field and the console's rasteriser is off (a host renderer disables
`native_raster_enabled()`), so the latch is never drawn. Status-panel note
§3a's "the latch is there in both rendering modes" holds only on desktop.

## 2. Fix

`map_panel.h remember_top_from_console()`: if there is no latch or it is
blank, draw the console's picture of the frame from video memory with
`GbaPpu::render()` (const, no state change) into the keep. That costs one CPU
frame every tenth frame, and only on the world map. Desktop still takes the
latch. Both games share it; `hold_ready()` replaces `have_top_keep()` at
the two present hooks and holds the diagnostic.

## 3. Verified

- Thor, TLA, owner's world-map file, R:
  `first held frame: held_frame=1 held_on_card=0 direct=0 kept=1 kept_mean=138`.
  Top is the field, bottom is the map. Top screen held: 0 of 2,073,600 px
  changed over 1 s and across a map-cursor move. B releases it
  (`[map-hold] off`), and the field returns.
- Desktop, 17 states: 724/724 frames identical to pre-merge (`work/tmp/merge/`).

## 4. Logs quietened in the same change

- `ThorPanel.sayOnce` keyed on the exception message, which names a new
  window object every attempt (`ViewRootImpl$W@3cb7fe8`), so every retry
  printed a warning and a stack trace. Object ids are now stripped from the
  key. `InvalidDisplayException` (another process of this app owns display 1)
  prints one line with no trace and is never escalated.
- `ThorPanelBridge` "engine not loaded yet": once per process, not every 5 s.
- Launch to game, 30 s: 3 refusal lines (one per process), 0 stack-trace
  lines, 2 not-loaded lines.

## 5. Open

- TBS on the device not run (same shared code; needs a TBS world-map file).
- The render's cost on the Thor is not measured.
