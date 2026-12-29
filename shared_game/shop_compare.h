#pragma once

// A shop's comparison for every hero at once (Thor fork, 2026-12-28;
// thor/notes/2026-12-28-shop-compare.md; the idea from the unmerged upstream
// PR Shmargus/GSRecomp#52, no code).
//
// The game compares a ware for one hero at a time: the carrier pick's window
// (The Broken Seal 0x080B1260, The Lost Age 0x081093A4, the same code in
// both). Measured with an entry trace in both games, for (window, hero, item):
//   1. can_equip(hero, item) false: "can't equip" and nothing else;
//   2. slot = slot_of_type(hero, item_data(item)->type): the slot holding
//      that type equipped, and the item it replaces; -1: none replaced, and
//      the first slot (0-14) without the equipped bit takes the trial; all
//      fifteen equipped: the first whose item is type 6; none: slot 0;
//   3. the slot's word saved, item | 0x200 written, recalc(hero): Attack
//      +0x3C, Defense +0x3E, Agility +0x40 are the new values;
//   4. the word put back, recalc(hero): the old values. Drawn: each old value,
//      the new one where it differs, an up or down arrow, the replaced name.
// A ware the game does not equip (its test, The Broken Seal 0x08077238, The
// Lost Age 0x080AD1E0) gets the other window (0x080B1470 / 0x081095B0):
// slot_of_item(hero, item) and, when the hero has it, how many ((word >> 11)
// + 1), then the hero's bag.
//
// The window needs a window: with none the routine returns at once. So this
// runs the same calls in the same order, per hero, at the frame hook (where
// guest calls are safe, as direct_use's), inside direct_use::trial(), which
// puts all of EWRAM and IWRAM back after. The numbers are the record's own
// after the game's own recalc; nothing is computed here. Proof: the game's
// drawer traced for each hero, both games (the note, N/N).
//
// A ROM whose routines' first bytes differ from USA's shows no comparison
// (the cards say only who the ware is for).

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <span>
#include <vector>

#include "direct_use.h"
#include "env_flag.h"
#include "field_use.h"
#include "gba_bus.h"
#include "radial_psynergy.h"
#include "runtime.h"
#include "runtime_bus_bridge.h"

namespace gsr::shop_compare {

namespace fu = field_use;

// Per game: the veneers the two windows call, USA addresses through
// GS_ROM()/TLA_ROM() (tbs_map_panel.h, tla_map_panel.h).
struct Game {
    std::uint32_t is_equipment = 0;  // (item) -> nonzero: the comparison window
    std::uint32_t item_data = 0;     // (item) -> its record (+0 price, +2 type)
    std::uint32_t can_equip = 0;     // (hero, item) -> nonzero
    std::uint32_t slot_of_type = 0;  // (hero, type) -> the slot of that type equipped, -1 none
    std::uint32_t slot_of_item = 0;  // (hero, item) -> the slot holding it, -1 none
    std::uint32_t recalc = 0;        // (hero) the record's built stats
    std::span<const fu::Signature> signatures;
};

inline const Game* game = nullptr;
inline bool checked = false, usable = false;
inline void install(const Game& g) {
    game = &g;
    checked = false;
}

inline constexpr int kStats = 3;            // Attack, Defense, Agility: what the window draws
inline constexpr std::uint32_t kStatOff[kStats] = {direct_use::kAttack, direct_use::kDefense,
                                                   direct_use::kAgility};
inline constexpr std::uint32_t kItems = 0xD8u;   // the record's 15 item words
inline constexpr int kSlots = 15;
inline constexpr std::uint16_t kEquipped = 0x200u, kIdMask = 0x1FFu;
inline constexpr int kHeroes = 8, kWares = 16;

struct Verdict {
    bool ok = false;           // computed
    bool equipment = false;    // the game's test: the comparison window
    bool can = false;          // equipment: the hero can equip it
    int replaced = -1;         // equipment: the item whose place it takes, -1 none
    std::array<int, kStats> before{}, after{};
    int carried = 0;           // not equipment: how many the hero has, 0 none
    int bag = 0;               // slots holding something
    int price = 0;             // the item record's +0
};

struct State {
    // What the page asks for (heroes x wares), and when.
    std::array<int, kHeroes> heroes{};
    int nheroes = 0;
    std::array<int, kWares> wares{};
    int nwares = 0;
    std::uint64_t asked_frame = 0;
    // What was computed, and for what.
    std::uint32_t key = 0, computed = 0;
    std::array<std::array<Verdict, kWares>, kHeroes> v{};
    unsigned gen = 0;          // bumped on every computation (the page's hash)
};
inline State& state() {
    static State s;
    return s;
}

inline bool ready(gba::GbaBus& b) {
    if (game == nullptr || b.rom_ptr() == nullptr || radial_psynergy::game == nullptr) return false;
    if (!checked) {
        checked = true;
        usable = std::all_of(game->signatures.begin(), game->signatures.end(), [&](const fu::Signature& s) {
            return b.read32(s.address) == s.first_words[0] && b.read32(s.address + 4u) == s.first_words[1];
        });
        if (!usable) std::fprintf(stderr, "[shop compare] not the USA ROM's code: no comparison\n");
    }
    return usable;
}

inline std::uint32_t fnv(const void* p, std::size_t n, std::uint32_t h) {
    const auto* c = static_cast<const std::uint8_t*>(p);
    for (std::size_t i = 0; i < n; ++i) h = (h ^ c[i]) * 16777619u;
    return h;
}

// What the page shows: `heroes` and `wares` (item ids), from pregame_panel's
// update. The next frame hook computes whatever changed.
inline void ask(const int* heroes, int nheroes, const int* wares, int nwares, std::uint64_t now) {
    State& s = state();
    s.nheroes = std::clamp(nheroes, 0, kHeroes);
    s.nwares = std::clamp(nwares, 0, kWares);
    for (int i = 0; i < s.nheroes; ++i) s.heroes[std::size_t(i)] = heroes[i];
    for (int i = 0; i < s.nwares; ++i) s.wares[std::size_t(i)] = wares[i];
    s.asked_frame = now;
}

// The verdict for `hero` and `item`, or null (not asked, not yet computed,
// or computed for a party or a record that has changed since).
inline const Verdict* verdict(int hero, int item) {
    const State& s = state();
    if (s.computed == 0u || s.computed != s.key) return nullptr;
    for (int h = 0; h < s.nheroes; ++h) {
        if (s.heroes[std::size_t(h)] != hero) continue;
        for (int w = 0; w < s.nwares; ++w)
            if (s.wares[std::size_t(w)] == item && s.v[std::size_t(h)][std::size_t(w)].ok)
                return &s.v[std::size_t(h)][std::size_t(w)];
    }
    return nullptr;
}

inline std::uint32_t ret(std::uint32_t pc, std::uint32_t r0, std::uint32_t r1 = 0, bool* ran = nullptr) {
    std::uint32_t out = 0;
    const bool ok = gbarecomp::guest_call(pc | 1u, r0, r1, 0, 0, &out);
    if (!ok) std::fprintf(stderr, "[shop compare] 0x%08X(%u, %u) did not return\n", pc, r0, r1);
    if (ran != nullptr) *ran = *ran && ok;
    return out;
}

// One hero, one item: the window's calls (above). Inside a trial.
inline Verdict compare(gba::GbaBus& b, unsigned hero, unsigned item) {
    const Game& g = *game;
    Verdict v;
    bool ran = true;
    const std::uint32_t rec = direct_use::record(hero);
    const auto word_at = [&](int slot) { return b.read16(rec + kItems + 2u * std::uint32_t(slot)); };
    const std::uint32_t data = ret(g.item_data, item, 0, &ran);
    const bool rom = (data >> 24) == 8u;
    v.price = rom ? b.read16(data) : 0;
    for (int i = 0; i < kSlots; ++i) v.bag += (word_at(i) & kIdMask) != 0u;
    v.equipment = ret(g.is_equipment, item, 0, &ran) != 0u;
    if (!v.equipment) {
        const auto slot = std::int32_t(ret(g.slot_of_item, hero, item, &ran));
        if (slot >= 0 && slot < kSlots) v.carried = int(word_at(slot) >> 11) + 1;
        v.ok = ran;
        return v;
    }
    v.can = ret(g.can_equip, hero, item, &ran) != 0u;
    if (!v.can) {
        v.ok = ran;
        return v;
    }
    const auto typed = std::int32_t(ret(g.slot_of_type, hero, rom ? b.read8(data + 2u) : 0u, &ran));
    int slot = 0;
    if (typed != -1) {
        slot = typed;
        v.replaced = word_at(slot) & kIdMask;
    } else {
        while (slot < kSlots && (word_at(slot) & kEquipped)) ++slot;
        if (slot == kSlots) {
            slot = 0;
            while (slot < kSlots) {
                const std::uint32_t d = ret(g.item_data, word_at(slot), 0, &ran);
                if ((d >> 24) == 8u && b.read8(d + 2u) == 6u) break;
                ++slot;
            }
            if (slot == kSlots) slot = 0;
        }
    }
    if (slot < 0 || slot >= kSlots) {   // not a slot the window would ever write
        v.ok = false;
        return v;
    }
    const std::uint32_t at = rec + kItems + 2u * std::uint32_t(slot);
    const std::uint16_t word = b.read16(at);
    b.write16(at, std::uint16_t(item | kEquipped));
    ret(g.recalc, hero, 0, &ran);
    for (int k = 0; k < kStats; ++k) v.after[std::size_t(k)] = b.read16(rec + kStatOff[k]);
    b.write16(at, word);
    ret(g.recalc, hero, 0, &ran);
    for (int k = 0; k < kStats; ++k) v.before[std::size_t(k)] = b.read16(rec + kStatOff[k]);
    v.ok = ran;
    return v;
}

// The asked set's key: the heroes, the wares and every asked hero's record
// (a purchase, an equip or a Djinni changes it).
inline std::uint32_t key_of(gba::GbaBus& b, const State& s) {
    std::uint32_t h = 2166136261u;
    h = fnv(&s.nheroes, sizeof s.nheroes, h);
    h = fnv(s.heroes.data(), sizeof(int) * std::size_t(s.nheroes), h);
    h = fnv(&s.nwares, sizeof s.nwares, h);
    h = fnv(s.wares.data(), sizeof(int) * std::size_t(s.nwares), h);
    for (int i = 0; i < s.nheroes; ++i) {
        const std::uint32_t r = direct_use::record(unsigned(s.heroes[std::size_t(i)]));
        if ((r >> 24) != 2u || (r & 0xFFFFFFu) + radial_psynergy::kRecordSize > 0x40000u) continue;
        h = fnv(b.ewram_ptr() + (r & 0xFFFFFFu), radial_psynergy::kRecordSize, h);
    }
    return h | 1u;
}

// Each game's frame hook, after direct_use::frame(): compute what the page
// asked for in the last few frames, once per change.
inline void frame() {
    State& s = state();
    if (s.nheroes == 0 || s.nwares == 0) return;
    gba::GbaBus* bus = gbarecomp::active_bus();
    const std::uint64_t now = direct_use::now_frame();
    if (bus == nullptr || now < s.asked_frame || now - s.asked_frame > 4u || !ready(*bus)) return;
    const std::uint32_t key = key_of(*bus, s);
    s.key = key;
    if (key == s.computed) return;
    static const bool trace = gbarecomp::env_flag("GSR_SHOP_COMPARE_TRACE");
    direct_use::trial(*bus, [&] {
        for (int h = 0; h < s.nheroes; ++h)
            for (int w = 0; w < s.nwares; ++w)
                s.v[std::size_t(h)][std::size_t(w)] =
                    compare(*bus, unsigned(s.heroes[std::size_t(h)]), unsigned(s.wares[std::size_t(w)]));
    });
    s.computed = key;
    ++s.gen;
    std::fprintf(stderr, "[shop compare] %d heroes x %d wares at frame %llu\n", s.nheroes, s.nwares,
                 static_cast<unsigned long long>(now));
    if (!trace) return;
    for (int h = 0; h < s.nheroes; ++h)
        for (int w = 0; w < s.nwares; ++w) {
            const Verdict& v = s.v[std::size_t(h)][std::size_t(w)];
            std::fprintf(stderr,
                         "[shop compare] hero %d item 0x%03X: ok %d equip %d can %d replaces 0x%03X "
                         "ATK %d->%d DEF %d->%d AGL %d->%d carried %d bag %d price %d\n",
                         s.heroes[std::size_t(h)], unsigned(s.wares[std::size_t(w)]), int(v.ok), int(v.equipment),
                         int(v.can), unsigned(v.replaced & 0xFFFF), v.before[0], v.after[0], v.before[1], v.after[1],
                         v.before[2], v.after[2], v.carried, v.bag, v.price);
        }
}

}  // namespace gsr::shop_compare
