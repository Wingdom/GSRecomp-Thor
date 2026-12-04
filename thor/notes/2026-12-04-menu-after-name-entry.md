# The title menu after backing out of name entry — 2026-12-04

Owner's report: New Game from the bottom-screen menu, B until the name is
empty, B once more: the title menu came back **on the top screen**, and
everything chosen from it stayed there.

## 1. Cause, measured

The menu latch (`pregame_panel.h`) was set only by map 1 and dropped by
map 0. New Game sets the map number to 0 and nothing sets it back until a
file loads, so after the B-out the menu and its save lists read map 0
(TLA dump at 3100: context cursor 1 of 6, six icons, one affine — the
menu's own check `read_menu` agrees; at 3350, Continue's list: map 0).

## 2. Fix

- The latch is also set at map 0 when the construction holds, BG0 is on and
  `read_menu` agrees (RAM and icons).
- At map 0 it is no longer dropped by the map number, only by a dark screen
  (neither BG0 nor BG2): the first frames of a cold boot in both games, and
  so of a reset. The menu session is DISPCNT `0x1540` throughout.
- Boot check, why the drop matters: before the title, 34 frames in each
  game have the menu's construction with BG0/priority-0 content (logos, the
  title fading in); a latch carried over a reset would hide those. A reset
  could not be driven from a script (A+B+Start+Select is taken as A on the
  menu), so the dark-screen drop is from the boot measurement.

## 3. Verification

Desktop, both games: B×6 out of name entry → menu on the bottom (map 0),
tap New Game → name entry on the bottom, B out again, tap Continue → the
save list on the bottom, B → menu; masks applied on every menu frame (3
dark frames between name entry and menu). TBS checked from a cold boot (the
`tbs.nameentry` state re-enters name entry on B-out instead: an artifact of
the state). Regressions unchanged: menu taps, names and typed seeds equal
by touch and by buttons.

Thor, TLA: the owner's steps by tap and long-press B; menu back on the
bottom at map 0, Continue by tap → its list on the bottom. Left on the home
shell.
