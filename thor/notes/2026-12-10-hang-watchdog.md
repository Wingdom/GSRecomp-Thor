# 2026-12-10 · TLA `hang_dump.log` at every launch

## Cause (measured, desktop TLA, launcher env)
- Not the save read. The dump appears with or without a `.sav`: pc 0x03007DAE,
  vblank 307, ~5.0 s after start, every run.
- The Lost Age never writes HALTCNT: 0 writes in 3000 boot frames, and 0 in
  400 frames each from `tla.state1` (field), `tla.state2` (menu),
  `tla.state5` (battle). It polls a VBlank flag.
- The watchdog (`runtime_should_yield_decide`, runtime_bus_bridge.cpp) is
  "no HALT for 4 s of wall time", checked every 2^20 calls (~2.5 s apart on
  desktop). For TLA that is a timer from launch: the first check after 4 s
  trips, and the latch then means a real hang later is never reported.
- The Broken Seal halts nearly every frame: 775 HALTCNT writes in 830 boot
  frames, 385 / 698 from `tbs.state1` / `tbs.state5`.

## Fix
- `GbaIo::halt_entries()` counts HALTCNT writes, whichever path then services
  the halt (run loop, bridge or the yield check).
- The watchdog arms at the first halt and treats a new HALTCNT write as a
  halt. TLA never arms (no dump); TBS arms at boot and still trips on a spin
  with no halt.

## Reproduce
TLA cold boot, `--window --frames 900`, launcher env: before, one trip at
vblank 307; after, 0 trips and no `hang_dump.log`. TBS boot and both states:
armed, 0 trips.

## Open
- TLA has no hang watchdog now (it never had a working one). A TLA-specific
  progress signal (its VBlank flag) would be needed for one.
