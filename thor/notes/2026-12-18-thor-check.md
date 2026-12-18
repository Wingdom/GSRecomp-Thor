# Thor check: Flint lesson and an inn (2026-12-18)

Thor b063d8b9, APK from this session's commits, engines re-linked, the
launcher rebuilt both games on first start (as after every install).
Desktop states pushed as TBS slot 9 and loaded with F10 (keyevent 140).
Saves and settings backed up first (md5 below), restored after.

## 1. Flint lesson (`tbs.flint-lesson`)

A every ~1.6 s, both screens captured four times through the lesson
(the first Djinn screen with "To give your Djinni…", Garet's choice,
Flint's battle talk on the field, the second Djinn screen):

- Top: the world map field with Isaac and Flint, whole, every time; no
  garbage tiles (the trip report's "looks horrible" is gone).
- Bottom: the Djinn screens and the party panel between them.

## 2. Inn (`tbs.inn`, loaded over the lesson)

A, A → "It's 12 coins for a room. Would you like to stay?": field on top,
the inn's windows and Yes/No icons below. A tap on No was **dropped**:

    [touch] djinn: tap at panel 464,379 (console 92,50) at frame 11724
            -> dropped, not ready -1 (cursor 0 of 32)

The lesson's Djinn list note (written at a later frame than the inn
state's) still read as current: loading a state moves the frame counter
back, and `menu_lists::view` only rejected notes too old, not notes from the
future. Rewind (`GSR_FRAME_REWIND`) can do the same in play.

Fix: `menu_lists.h` `view()`: a note dated after `now` is stale. Desktop
runs never move the counter back, so `menu-regress.sh` vs main stays
identical (§4).

## 3. After the fix (APK rebuilt, reinstalled, re-linked)

Same sequence: lesson to its first Djinn screen, inn loaded over it, A, A,
tap No (bottom 480,392):

    [touch] shop: tap at panel 464,379 (console 92,50) at frame 11262 -> option 1 (cursor 0 of 2)
    [touch] menu: Right at frame 11262 (cursor 0 -> option 1)
    [touch] shop: A on option 1 at frame 11270 (1 moves)

"Please come again." below, the inn's room on top.

## 4. Regression

`menu-regress.sh` vs main: 485/485 identical.

## 5. Device left as found

Saves restored from the backup: md5 equal to before (TBS .sav f39ec6fa…,
.sav4-9 5a6b1f8e…, TLA .sav 77fa1a88…, .sav4-9 7dbde8bb…); slot file
deleted; config, options, keybinds md5 unchanged. App force-stopped, home
launcher in front. The game libraries were rebuilt by the launcher (twice,
one per install).

## 6. Open

- Other timers keyed on frame numbers (walks' `since`) may also misread a
  backwards jump; none seen.
