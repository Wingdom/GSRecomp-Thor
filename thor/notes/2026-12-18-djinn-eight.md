# TLA Djinn screen with eight members, scrolled (2026-12-18)

State `tla.djinn8` (8400): party8 on the Djinn screen. Felix (Echo), Jenna,
Sheba, Piers on the first page (only Felix holds a Djinni), a scroll arrow;
Isaac, Garet, Ivan, Mia (Lv 28, 15 Djinn) past it.

## 1. The screen

Frame call `TLA_ROM(0x081025C6)`, party count 8 at [sp+50]+0x215. Right
skips members with no Djinn: four Rights from Felix (col 0) end on Mia
(col 7, r11 = 7), and the screen shows columns 4–7 with the hand on Mia's
Ground at the right edge (mirror at 8405 and 8515).

Taps and drags count columns from the hand (`menu_lists.h` djinn_tap /
djinn_cell: the hand's column on screen ↔ the cursor's column), so the
scrolled page maps on its own: on-screen column 0 = member 4.

## 2. Tap / drag = buttons (scrolled: Right at 8420/8440/8460/8480; act at 8530)

| case | console | entry | presses | vs pad | vs no input |
|---|---|---|---|---|---|
| tap Ivan's Mist | 147,84 | 98 (6.2) | L,D,D,A | 0 B | 8331 B |
| tap Isaac's Granite | 37,75 | 65 (4.1) | L,L,L,D,A | 0 | 7593 |
| tap Isaac's head | 40,45 | col 4 | L,L,L (no A) | 0 | 4755 |
| drag Granite → Garet's Torch | 37,75 → 95,75 | 4.1 → 5 row 1 | L,L,L,D,A, R,D,A, A | 0 | 10375 |

The drag's choice is TLA's hand over the members (Right to Garet, Down to
Torch); the game took it as a Trade. Pad runs replay the logged presses with
no tap or drag; the no-input runs have the four Rights only.

Panel → console (TLA, fit): x ≈ 16 + 4.15·cx, y ≈ 114 + 4.15·cy.

## 3. Result

No change needed: taps and drags work on the scrolled screen.

## 4. Open

- A tap on the scroll arrow (unscrolled page, right edge) does nothing;
  members past it are reached with the buttons first. Not a mismatch: the
  arrow is not a button in the game.
- A page scrolled part way (columns 2–5) was not seen: Right jumps the
  empty members, so this party never shows one.
