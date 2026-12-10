# Checklist — what's left

Only open work. When an item is done, delete its line here and add one line
under **Completed** in `CLAUDE.md`. Detail for every item: `thor/ROADMAP.md`.

## Touch
- [ ] **Drag to reorder** Djinn and party
- [ ] **Thor check: tap-to-use in The Broken Seal** — desktop verified; TLA checked on the device (`thor/notes/2026-12-10-tap-to-use.md`)
- [ ] **Thor check: shop Sell and Buy carrier by touch** — desktop verified; the device save is in the field, no shop at hand (`thor/notes/2026-12-09-more-lists-touch.md` §4)

## Hard, maybe not worth it
- [ ] **Relocate a menu wholesale** — second render target plus input redirect
- [ ] **Romhack parity** — every new address for all 11 revisions; upstream's generator is not in the repo
- [ ] **Pause cursor offsets on non-USA revisions** — field context +0x8A70 (TLA) / +0x6D30 (TBS) measured on USA only

## Known bugs, shippable
- [ ] **Hero missing on top after loading a savestate made inside a full-screen menu** — no field frame to hold (`thor/notes/2026-12-08-held-sprites.md` §5); accepted 2026-12-08
- [ ] **TBS main menu leaks 13 px on its first frame** (rows 0–3 of the party window, one frame) — needs the flag a frame earlier, a store hook (`thor/notes/2026-12-08-main-menu-bottom.md` §5)
- [ ] **TLA bottom shows an empty frame ~0.2 s** after Pause closes (flag lingers 11 frames) and ~9 frames before the main menu draws (`thor/notes/2026-12-08-start-menu-bottom.md` §5)
- [ ] **Field water animates two frames late under the menus** (held backgrounds trail the game; `thor/notes/2026-12-08-held-backgrounds.md` §5)
- [ ] **TLA writes `hang_dump.log` on the Thor at every launch that loads a save** — "guest has not HALTed for several seconds", vblank 307, pc 0x03007DAE (IWRAM), lr 0x080171AB, r4 0x0E00C20F (save memory): likely the save read tripping the watchdog; the game plays on fine (seen 2026-12-10, `files/collection/games/The Lost Age/`)
- [ ] **Name entry and menu lists abort in non-USA revisions** — `TLA_ROM(0x0804476A)` / `GS_ROM(0x08020DCA)`, the list sites (`thor/notes/2026-12-09-list-touch.md` §2) the Djinn screen and confirmation sites and the shop / target / Current Djinn sites (`2026-12-09-more-lists-touch.md` §1) and the battle sites (`2026-12-09-battle-touch.md` §2) and tap-to-use's grid and workspace offsets (`2026-12-10-tap-to-use.md`) (`2026-12-09-djinn-touch.md` §2, `2026-12-09-djinn-confirm.md` §2) are unmapped there; USA unaffected; part of Romhack parity

## Not doing
Dark Dawn content the ROMs don't have (Encyclopedia, Djinn Guide, Atlas) · upstreaming · aiming utility Psynergy by touch (stays on buttons) · anything needing the disassembly ELF.

## Needs savestates from play
Open when play reaches the scene: save a state there (`work/states/`, README §5) and measure.
- [ ] **Tap-to-use: key items used at an event, Antidote-like items, cutscenes** — event items are by buttons only (the game's room search is not computed); the flags-0x80 rule and cutscene gating are read from code, unmeasured (`thor/notes/2026-12-10-tap-to-use.md` §5)
- [ ] **Re-check party status, item lists, Equipment and Psynergy tabs with a second party** — once play reaches a point with two parties, save a state and compare both against the game's menus (`thor/notes/2026-12-07-party-items.md`); only one party per game has been checked
- [ ] **Battle pointer, 3+ enemies** — the top keeps it now whatever it covers (`thor/notes/2026-12-10-battle-pointer.md`); where the copy lands below is unchecked
- [ ] **Battle pointer, range on 3+ enemies, and TBS ranges** — side pointers kept on top since 12-10 (TLA, 2 enemies, `thor/notes/2026-12-10-range-pointers.md`); 3+ targets and TBS untested
- [ ] **Battle pointer, boss or tall enemy** — a pointer high on the right covers the top HP/PP box: kept on top now; the copy below may sit inside the box
- [ ] **Inn and Sanctum unmeasured** — they may share the shop's RAM flag and move below too (`thor/notes/2026-12-08-shop-bottom.md` §5)
- [ ] **Djinn screen with more than four members (TLA late game)** — taps count columns from the hand, so a scrolled screen should work; untested (`thor/notes/2026-12-09-djinn-touch.md` §7)
- [ ] **Shop Artifacts and Repair party picks** — sites known in TLA (`thor/notes/2026-12-09-more-lists-touch.md` §4), not reachable without stock or a broken item; TBS not located
- [ ] **TBS Djinn Give with three or more members** — may ask for the receiver, a screen not yet touched (`thor/notes/2026-12-09-djinn-touch.md` §7)
- [ ] **Battle pointer, 4-member party** — front-row ally pointers over an HP box stay on top now; the copy below is unchecked
- [ ] **Battle touch, 4-member party** — ally columns assume entry i = HP box column i with 4 members (`thor/notes/2026-12-09-battle-touch.md` §6)
- [ ] **Battle touch, 3+ enemies** — a tap confirms only the enemy named; others need the D-pad (Thor, 3 enemies); 16 scripted encounters drew 1 enemy (`thor/notes/2026-12-10-battle-touch-more.md` §5)
- [ ] **Battle touch, range Psynergy / Djinn / summons on 3+ enemies** — the name tap confirms the centre the game picked; untested on desktop
- [ ] **Battle entry, event and boss battles** — only random encounters measured (0 px leak, both games; `thor/notes/2026-12-10-battle-touch-more.md` §3)
