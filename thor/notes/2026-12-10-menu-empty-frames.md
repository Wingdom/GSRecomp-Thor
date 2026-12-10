# 2026-12-10 · No empty bottom frame around the field menus

Follow-up to `2026-12-08-start-menu-bottom.md` §5.

## Rule (`pregame_panel.h`, layout step)
On a field-menu frame (flag up, or the one frame after it drops) whose
mirror is all panel ground, the bottom screen keeps a picture instead of
going empty: the last menu picture drawn in this menu session, or, before
any, the party panel (no view; its taps are dropped that frame). Top-screen
masks are unchanged. `GSR_PREGAME_TRACE=1` prints each such frame.

## Measured (desktop, launcher env, panel up)
| case | empty frames before | now |
|---|---|---|
| TLA Pause opens (`tla.state1`, START 7090) | 12 (7092–7104) | party panel |
| TLA Pause closes (B 7250) | 12 (7254–7266) | Pause held |
| TLA main menu opens (A 7090) | 10 (7093–7103) | party panel |
| TBS Pause opens (`tbs.state3`, START 13570) | 2 (13571–13572) | party panel |
| TBS main menu opens (A 13570) | 0 | — |

No empty frame inside either menu in these runs, so the hold never showed
mid-menu. Traces: `work/tmp/shop/traces/tla1_sb`, `tla1_a`, `tbs3_ab`.

## Open
- Not checked on the Thor beyond the smoke test.
