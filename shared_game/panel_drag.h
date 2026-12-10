#pragma once

// Drag on the bottom screen, Dark Dawn's way of moving Djinn and party
// members, built only on what each game's own menus allow (measured,
// thor/notes/2026-12-10-drag.md):
//
//  - Party order. Both games: on the main menu's Status, "whose status?",
//    R swaps the member under the hand with the next one and L with the one
//    before, and the hand follows; nothing at either end. A drag of one
//    party-panel row onto another (party_items.h) asks here; pregame_panel.h
//    walks the game's own menu there by buttons (Select, Status, A, the
//    member, then R or L once per place) and backs out to the field with B.
//  - Djinn. On the game's Djinn screen a drag of a Djinni onto another
//    member's column is A on it, then the game's own choice (The Lost Age:
//    the hand to that column, and to the Djinni dropped on, which the game
//    turns into Give or Trade by its own rule; The Broken Seal: Give), A,
//    and A on "Is this OK?". pregame_panel.h does it all; nothing waits here.
//
// Like every touch action: the game's own buttons through panel_touch's
// press(), the cursor re-read before each press, nothing written to the
// game and no game code called. A press that never moves is a tap as ever.

#include <array>
#include <cstdint>

namespace gsr::panel_drag {

// A party-panel row dropped on another, waiting for pregame::update() to
// take it next frame.
struct PartyMove {
    bool pending = false;
    int from = -1, to = -1;                // places in the party order
    std::array<int, 4> heroes{{-1, -1, -1, -1}};   // the rows' characters, as shown
    int members = 0;
    std::uint64_t frame = 0;
};
inline PartyMove& party_move() {
    static PartyMove m;
    return m;
}

// The main menu's Status (ids 01 0F 02 07: Psynergy Djinn Item Status).
inline constexpr int kMainStatus = 3;

}  // namespace gsr::panel_drag
