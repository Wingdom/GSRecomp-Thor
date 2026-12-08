# Checklist — what's left

Only open work. When an item is done, delete its line here and add one line
under **Completed** in `CLAUDE.md`. Detail for every item: `thor/ROADMAP.md`.

## Bottom-screen panels (read-only)
- [ ] **Re-check party status, item lists, Equipment and Psynergy tabs with a second party** — once play reaches a point with two parties, save a state and compare both against the game's menus (`thor/notes/2026-12-07-party-items.md`); only one party per game has been checked

## Hide on top, draw below
- [ ] **Battle UI → bottom** — BG0 12.6%; the backdrop is BG2 (62.6%); battlers are sprites and survive
- [ ] **Shop → bottom** — no single layer owns it (BG0 53%, BG3 18%)

## Touch
- [ ] **Tap a save on the save list** (Continue / Copy / Erase) — taps are dropped there today
- [ ] **Touch the in-game menu**, by synthesised button presses
- [ ] **Tap an item or Psynergy** to use it
- [ ] **Drag to reorder** Djinn and party
- [ ] **Aim utility Psynergy** by touch

## Hard, maybe not worth it
- [ ] **Relocate a menu wholesale** — second render target plus input redirect
- [ ] **Battle hardware windows** — win0+win1 clip battle's UI as well as layering it
- [ ] **Romhack parity** — every new address for all 11 revisions; upstream's generator is not in the repo

## Known bugs, shippable
- [ ] **Hero missing on top after loading a savestate made inside a full-screen menu** — no field frame to hold (`thor/notes/2026-12-08-held-sprites.md` §5); accepted 2026-12-08

## Not doing
Dark Dawn content the ROMs don't have (Encyclopedia, Djinn Guide, Atlas) · upstreaming · anything needing the disassembly ELF.
