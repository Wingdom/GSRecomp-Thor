#pragma once

// Tap an item or a field Psynergy on the party panel's member page and the
// game uses it, both games. The tap only makes a request here
// (party_items.h); pregame_panel.h then drives the game's OWN menu with the
// buttons a player would press (Select, the main menu's Item or Psynergy,
// the member's head, the row, then Use / A) through panel_touch's press(),
// re-reading the game's cursor before every press, as the menu taps do. From
// there the game's own screens take over. Nothing is written and no game
// code is called. thor/notes/2026-12-10-tap-to-use.md has the measurements.
//
// What the game lets you use is decided here the way the game decides it,
// so a row the game would refuse ignores the tap:
//  - Psynergy: the menu's list is the tab's (party_items.h read_psynergy);
//    a row whose cost is above the member's PP is drawn red there and A does
//    nothing (measured, PP set to 0): no tap.
//  - Items: the item command grid's Use is on (The Lost Age 0x080FB410 /
//    0x080FB638, The Broken Seal 0x080A448C / 0x080A46B4, the same code) when
//    the slot's 0x400 bit is clear, the item's use ability (+0x28) is set,
//    the item is a consumable (type 0) or one the member can equip whose use
//    kind (+0xC) is not 3, and that ability's flags (+1) have 0x40 or lack
//    0x80. The game also turns Use on for an item the event in front of the
//    player takes (0x080CDFB0 / 0x0808E990, a room event search): not
//    computed here, so such an item is tapped by buttons only.

#include <cstdint>

#include "challenge_mode.h"
#include "gba_bus.h"
#include "radial_psynergy.h"
#include "random_weapons.h"
#include "random_weapons_plan.h"
#include "run_sheet.h"

namespace gsr::member_use {

// Status: the member page's STATUS tab, walked to the game's own Status
// screen for that member (Select, Status, the member's head, A) and left
// there. Idea from GBA-DS, which shows the game's Status screen below.
enum class Kind : std::uint8_t { Item, Psynergy, Status };

// A tap on a row, waiting for pregame::update() to take it next frame.
struct Request {
    bool pending = false;
    Kind kind = Kind::Item;
    int member = -1;        // the panel's row ("Whose ...?" goes by `hero`)
    int hero = -1;          // character id
    int row = -1;           // entry in the game's list
    int count = 0;          // the list's length as the tab shows it
    int id = -1;            // item or ability id
    std::uint64_t frame = 0;
};
inline Request& request() {
    static Request r;
    return r;
}

// Would a walk start now (the player has control, no walk under way)? Set by
// pregame_panel.h each frame before the party panel reads it; the member
// page draws STATUS dim while it is false.
inline bool& walk_ready() {
    static bool ready = false;
    return ready;
}

// Per game (pregame::Game::use_sites): the list sites the walk goes through
// (return addresses of their frame calls, menu_lists.h) and where the game
// keeps what the item command grid acts on.
struct Sites {
    std::uint32_t who_item = 0, who_psy = 0;       // "Whose item?" / "Whose Psynergy?"
    std::uint32_t which_item = 0, which_psy = 0;   // "Which item?" / "Which Psynergy?"
    std::uint32_t commands = 0;                    // Use Equip Details / Give Remove Drop
    // The menu context: an IWRAM word pointing at it; the item word the
    // command grid acts on (a halfword) and its owner (a byte) inside it.
    std::uint32_t context_slot = 0, item_word = 0, item_owner = 0;
    // The member's equip index in the character record (the item's equip
    // mask bit), a halfword or a byte.
    std::uint32_t equip_index = 0;
    bool equip_index_half = false;
    // The main menu's Status > "whose status?" (a list site), where R and L
    // move a member along the party order (panel_drag.h). 0: no party drag.
    std::uint32_t status_who = 0;
    // "Which Psynergy?": the game's list of the member's abilities, this far
    // into the menu context, a halfword each (the id in the low 14 bits, 0
    // ends it), in the tab's order (thor/notes/2026-12-27-pick-by-id.md).
    std::uint32_t psy_list = 0;
};

// Thor fork (direct_use.h): this game's Sites as pregame_panel.h read them
// this frame, for the Use rule (item_usable) outside the walk.
inline Sites& sites() {
    static Sites s;
    return s;
}
inline bool& sites_read() {
    static bool read = false;
    return read;
}

// The main menu's options by id (pregame_panel.h kMenuIds): 01 0F 02 07,
// Psynergy Djinn Item Status, measured both games; 01 02 07 before the first
// Djinni (main_menu_place).
inline constexpr std::uint8_t kMainPsynergy = 0x01u, kMainDjinn = 0x0Fu, kMainItem = 0x02u,
                              kMainStatus = 0x07u;
// The item command grid's Use, and where its six on/off bytes sit at its
// frame call (sp + this; 1 on, 0xFF off; measured both games).
inline constexpr int kUse = 0;
inline constexpr std::uint32_t kCommandBytes = 8;

constexpr std::uint32_t kAbilityFlags = 1u, kHeals = 0x40u, kBattleOnly = 0x80u;
constexpr std::uint32_t kUseAbility = 0x28u;
constexpr std::uint16_t kSlotNoUse = 0x400u;
constexpr std::uint8_t kUseKindOwn = 3u;

inline std::uint32_t hero_record(unsigned hero) {
    const challenge::Game* cg = challenge::game;
    if (cg == nullptr || cg->records == 0 || cg->record_size == 0 || int(hero) >= challenge::kCharacters) return 0;
    return cg->records + hero * cg->record_size;
}

// The member's k-th carried item's slot word (as the tab and the game's list
// number them), or 0.
inline std::uint16_t item_slot_word(gba::GbaBus& bus, unsigned hero, int k) {
    const std::uint32_t rec = hero_record(hero);
    if (rec == 0) return 0;
    for (unsigned slot = 0; slot < random_weapons::kItemSlots; ++slot) {
        const std::uint16_t w = bus.read16(rec + random_weapons::kItems + slot * 2u);
        if ((w & random_weapons::kItemMask) == 0u) continue;
        if (k-- == 0) return w;
    }
    return 0;
}

// The game's Use rule, without the event search (above).
inline bool item_usable(gba::GbaBus& bus, const Sites& s, unsigned hero, std::uint16_t word) {
    const run_sheet::Game* sg = run_sheet::state.game;
    const random_weapons::Game* eg = sg ? sg->equipment : nullptr;
    const radial_psynergy::Game* rg = radial_psynergy::game;
    const std::uint32_t rec = hero_record(hero);
    const unsigned id = word & random_weapons::kItemMask;
    if (eg == nullptr || rg == nullptr || rec == 0 || id == 0u || (word & kSlotNoUse)) return false;
    const std::uint32_t item = eg->item_table + id * random_weapons::kRecordSize;
    if (item + random_weapons::kRecordSize - 0x08000000u > bus.rom_size()) return false;
    const unsigned use = bus.read16(item + kUseAbility) & radial_psynergy::kIdMask;
    if (bus.read16(item + kUseAbility) == 0u) return false;
    if (bus.read8(item + random_weapons::kType) != 0u) {
        if (bus.read8(item + random_weapons::kUse) == kUseKindOwn) return false;
        const unsigned index = s.equip_index_half ? bus.read16(rec + s.equip_index) : bus.read8(rec + s.equip_index);
        if (index > 7u || !((bus.read16(item + random_weapons::kMask) >> index) & 1u)) return false;
    }
    // The ability getter answers ability 0 past its bound, as the games' do.
    const std::uint32_t ab = radial_psynergy::ability(use < rg->ability_count ? use : 0u);
    const unsigned flags = bus.read8(ab + kAbilityFlags);
    return (flags & kHeals) != 0u || (flags & kBattleOnly) == 0u;
}

// Where "Which Psynergy?" holds ability `id` (Sites::psy_list), or -1.
inline int psy_list_place(gba::GbaBus& bus, const Sites& s, int count, int id) {
    if (s.psy_list == 0u || s.context_slot == 0u) return -1;
    const std::uint32_t ctx = bus.read32(s.context_slot);
    if ((ctx >> 24) != 2u && (ctx >> 24) != 3u) return -1;
    for (int i = 0; i < count; ++i) {
        const std::uint16_t w = bus.read16(ctx + s.psy_list + 2u * std::uint32_t(i));
        if (w == 0u) break;
        if ((w & radial_psynergy::kIdMask) == unsigned(id)) return i;
    }
    return -1;
}

// The Psynergy menu's rule: A does nothing on a row the member cannot pay for.
inline bool psy_usable(gba::GbaBus& bus, unsigned hero, unsigned id) {
    const radial_psynergy::Game* rg = radial_psynergy::game;
    const std::uint32_t rec = hero_record(hero);
    if (rg == nullptr || rec == 0 || id >= rg->ability_count) return false;
    const unsigned cost = bus.read8(radial_psynergy::ability(id) + radial_psynergy::kCostOffset);
    return cost <= bus.read16(rec + radial_psynergy::kPp);
}

}  // namespace gsr::member_use
