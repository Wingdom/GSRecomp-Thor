# Touch the Djinn confirmation (2026-12-09)

After Set, Trade or Give on the Djinn screen (`2026-12-09-djinn-touch.md`),
the game asks "Is this OK?". Buttons: A yes, B no; for Trade and Give, R
shows each member's Psynergy in turn. Code: `shared_game/menu_lists.h`
(`ConfirmSite`, `confirm_tap`), `pregame_panel.h` (list branch).

## 1. What a tap does

| tap | result |
|---|---|
| the top box (the question) | A |
| its "R: <name>'s Psy" line (Trade / Give; y 18–33, x from 112) | R |
| anything below the top box (y 34 on) | B |

No walk: one press per tap, once the picture is settled (not right after
an A or a B).

## 2. Where it waits (USA, measured)

One frame call per game, for all three: TLA lr 0810448E, TBS lr 080AE214.
The word at sp+4 tells them apart on every frame:

| sp+4 | screen | R line |
|---|---|---|
| 0 | Set | no |
| 2 | Trade / Give | yes |
| 1 | Trade / Give after R (the other member's page) | yes |

Measured with `GSR_FRAME_CALL_TRACE=1` and the bottom-panel pictures, on
the same test parties as the Djinn note §4. The trade confirmation is TLA
only; TBS offers Set and Give.

## 3. Verification (desktop, launcher env, scratch saves)

The method is the same as the Djinn note §5: taps, then the same presses
replayed, then memory compared. Every press of the case was by touch,
including the Djinn screen before the confirmation.

| case | TLA | TBS |
|---|---|---|
| Set → yes (A) | 0 | 0 |
| Set → no (B) | 0 | 0 |
| Give → yes | 0 | — |
| Give → R → yes | — | 0 |
| Trade → R → R → yes | 0 | — |
| Trade → R → no | 0 | — |

Regression (`menu-regress.sh` against the 4376ce2 outputs): 485/485 panel
outputs identical.

## 4. Open

- Thor (b063d8b9, f601b5f): checked on the owner's TLA file. Echo → Set → tap
  below cancelled (B). Set → tap the question set Echo. The same again put it
  back on standby.
- USA addresses only, as for the rest of the menus.
