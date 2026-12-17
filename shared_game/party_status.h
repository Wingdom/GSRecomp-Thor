#pragma once

// The active party, read for the bottom screen's resting panel. One copy for
// both games; the composer that draws it is shared too (map_panel.h).
//
// **No new ROM or RAM address.** Every place this reads was already measured
// and is already read somewhere else in the tree, and the two per-game tables
// it needs are already installed by both runners:
//
//   gsr::challenge::game   (challenge_mode.h) -- records, record size, the
//                          joined flags, the party order bytes, how many
//                          heroes there are. Installed by
//                          tla_new_game.cpp and runner_main.cpp.
//   gsr::run_sheet::state  (run_sheet.h) -- the class-name text line base,
//                          the ROM text tables behind it, and the fallback
//                          hero names for a record with no name yet.
//
// So this file is presentation, not reverse engineering, and nothing had to
// be hand-maintained in config/<rev>/address-overrides.toml. The record
// offsets below are game-structure offsets inside a record whose base those
// tables supply, so like the map markers they are NOT put through
// gs::ram(): that maps feature-owned slots and aborts on an address it does
// not list, which would turn "the panel is wrong on one revision" into "the
// game stops on one revision". The graceful failure is a -1 instead.
//
// thor/notes/2026-12-01-status-panel.md section 3 has the measurements, where
// each offset is already read, and the read-back against the owner's own
// savestates -- including the two self-checks that hold on every character of
// every state (the owned-Djinn popcount equals the count byte; the HP share
// is 0x4000 exactly where HP is full).

#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "challenge_mode.h"
#include "gba_bus.h"
#include "gs_text_encode.h"
#include "map_panel.h"
#include "portrait.h"
#include "run_sheet.h"
#include "runtime_bus_bridge.h"

namespace gsr::party_status {

// Offsets inside a 0x14C-byte character record. Each one names something that
// already reads it, so a change here is a change there too.
constexpr std::uint32_t kName = 0x00u;      // 14 bytes, the game's own text
constexpr std::uint32_t kNameBytes = 14u;   // run_sheet::hero_name
constexpr std::uint32_t kLevel = 0x0Fu;     // u8;  save_editor, tla_new_game
constexpr std::uint32_t kMaxHp = 0x34u;     // u16; tla_hard_mode, challenge_mode
constexpr std::uint32_t kMaxPp = 0x36u;     // u16; tla_new_game
constexpr std::uint32_t kHp = 0x38u;        // u16; radial_psynergy, enemy_hp_bar
constexpr std::uint32_t kPp = 0x3Au;        // u16; radial_psynergy
constexpr std::uint32_t kClass = 0x129u;    // u8;  random_psynergy kClass
// Djinn, four u32 per field, Venus Mercury Mars Jupiter, bit i = that
// element's Djinni i. Owned is djinn_tracker's; set was measured 2026-12-08
// against the game's own Djinn screen (thor/notes/2026-12-08-djinn-standby.md):
// setting a standby Djinni there turns its bit on here and nothing in owned.
constexpr std::uint32_t kDjinnOwned = 0xF8u;
constexpr std::uint32_t kDjinnSet = 0x108u;

// ---------------------------------------------------------------------------
// Class names, decoded from the player's own ROM and cached by class index.
//
// Decoding is Huffman (gs_text_encode.h) and not free, so each class is
// decoded once. The cache is dropped whenever the ROM image moves, which is
// what a different game or a rebuilt image looks like from here.
struct ClassNames {
    const std::uint8_t* rom = nullptr;
    std::size_t rom_bytes = 0;
    std::uint32_t base = 0;
    std::vector<std::string> cache;
};
inline ClassNames& class_names() { static ClassNames c; return c; }

// Drop the control codes and anything the panel's font cannot draw. The font
// upper-cases and covers ASCII 32..95, so a byte outside that is worth
// nothing and a space reads better than a '?'.
inline std::string printable(const std::string& in) {
    std::string out;
    for (unsigned char c : in) {
        if (c < 0x20u) continue;        // name-prefix and line-format codes
        out += c < 0x80u ? char(c) : ' ';
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

inline const std::string& class_name(gba::GbaBus& bus, const run_sheet::Game& g,
                                     unsigned index) {
    static const std::string none;
    ClassNames& c = class_names();
    const std::uint8_t* rom = bus.rom_ptr();
    if (rom == nullptr || g.equipment == nullptr || g.class_name_text == 0)
        return none;
    if (c.rom != rom || c.rom_bytes != bus.rom_size() ||
        c.base != g.class_name_text) {
        c.rom = rom;
        c.rom_bytes = bus.rom_size();
        c.base = g.class_name_text;
        c.cache.assign(256u, std::string());
    }
    if (index >= c.cache.size()) return none;
    if (!c.cache[index].empty()) return c.cache[index];
    mods::TextEncoder text({rom, bus.rom_size()}, g.equipment->text_table,
                           g.equipment->tree_table);
    std::string line;
    if (!text.decode(c.base + index, &line)) return none;
    c.cache[index] = printable(line);
    return c.cache[index];
}

// The record's own name, or the game's default for that hero when the record
// has none yet -- exactly run_sheet::hero_name's rule, for the same reason:
// before a naming screen the bytes are blank, and "ISAAC" beats an empty row.
inline std::string hero_name(gba::GbaBus& bus, const run_sheet::Game& g,
                             std::uint32_t record, unsigned id) {
    std::string name;
    for (std::uint32_t i = 0; i < kNameBytes; ++i) {
        const std::uint8_t c = bus.read8(record + kName + i);
        if (c == 0) break;
        if (c < 0x20u) { name.clear(); break; }
        name += char(c);
    }
    name = printable(name);
    if (!name.empty()) return name;
    return id < g.hero_names.size() && g.hero_names[id] != nullptr
               ? std::string(g.hero_names[id])
               : std::string();
}

inline void put(std::array<char, map_panel::kNameChars>& out,
                const std::string& in) {
    out.fill('\0');
    const std::size_t n = std::min(in.size(), out.size() - 1u);
    for (std::size_t i = 0; i < n; ++i) out[i] = in[i];
}

// ---------------------------------------------------------------------------
// Fill the panel's snapshot from the running game.
//
// `running`: the caller's own test that a file is actually loaded, which is
// its game's map number naming a real location (kFirstPlayableMap, in each
// game's flat-map header). **It is not optional.**
//
// It was **map number non-zero** until 2026-12-02, and that was a bug the
// owner caught on the Thor: the game's own title menu -- the New Game /
// Continue screen -- reads map number **1**, so the panel published the
// party the game builds behind its own title (Felix and Jenna, HP 78/78 and
// PP 44/44) over a screen where nothing had been loaded. The portraits
// landed on it too, which is how obvious it became. A session like this
// cannot reach that screen (scripted input does not pass The Lost Age's
// title), so it was measured by dumping the guest's memory from inside the
// panel on the device itself; thor/notes/2026-12-02-portrait-codec.md has
// the recipe. The lesson is the same one this file already records below:
// the obvious gates here are measured wrong, not reasoned wrong. Before a file
// is chosen the records already hold a party -- the game sets up Felix and
// Jenna at level 5 while the title screen is still up -- and the panel duly
// showed them on the Thor under "PRESS START". Faithful to RAM, and exactly
// the kind of number the -1 rule exists to keep off the panel.
//
// It has to come from the caller because each game keeps its map number in
// its own place (The Lost Age EWRAM 0x428, The Broken Seal 0x408) and both
// panels already read theirs, so this costs no address and no new table.
//
// Things that look like the test and are NOT, measured across the three
// pre-game screens (title, New Game name entry, and the title menu) against
// thirteen savestates covering field, in-game menu, shop, battle, world map,
// overworld map, town and status screen, in both games:
//   - challenge_mode.h's field context word reads **0x02030000 in all of
//     them**, and **0 in battle** -- so it is a pointer, not a flag.
//   - the joined flags are **0x30 on every pre-game screen** (Felix and
//     Jenna), which is also a legitimate early save, so "somebody is joined"
//     means nothing.
//   - the room number tracks the map number, **1 on the title menu**, so it
//     adds nothing.
//   - the record name bytes are populated identically pre-game and in play.
//   - a brute-force search for a word that is 0 on every pre-game screen and
//     set in every play state leaves **15 177 candidates**, none of them
//     reachable from a literal pool, so picking one would be a guess.
// The map number is 0, 0 and 1 against 2, 5, 7 and 11. That is the one that
// separates them -- as a threshold, not as "non-zero".
//
// False means nothing could be read and `out` is left as it was constructed:
// members -1, every number -1. The composer draws its placeholder then, which
// is what a revision whose records moved would see -- never an invented
// number and never a row of zeroes.
inline bool read(map_panel::Resting* out, bool running) {
    if (out == nullptr) return false;
    *out = map_panel::Resting{};
    if (!running) return false;
    gba::GbaBus* bus = gbarecomp::active_bus();
    const challenge::Game* cg = challenge::game;
    const run_sheet::Game* sg = run_sheet::state.game;
    if (bus == nullptr || cg == nullptr || sg == nullptr) return false;
    if (cg->records == 0 || cg->record_size == 0) return false;

    // The party's faces, decoded from the cartridge once and kept (portrait.h).
    // Done here rather than in the composer because this is the side that has
    // the bus, and it runs on the same thread at the same frame boundary.
    portrait::prime(bus->rom_ptr(), bus->rom_size());

    const auto slot = [&](unsigned id, int at) {
        const std::uint32_t record = cg->records + id * cg->record_size;
        map_panel::RestingMember& m = out->party[std::size_t(at)];
        m.hero = int(id);
        put(m.name, hero_name(*bus, *sg, record, id));
        put(m.job, class_name(*bus, *sg, bus->read8(record + kClass)));
        m.level = int(bus->read8(record + kLevel));
        m.max_hp = int(bus->read16(record + kMaxHp));
        m.max_pp = int(bus->read16(record + kMaxPp));
        m.hp = int(bus->read16(record + kHp));
        m.pp = int(bus->read16(record + kPp));
        // A record with no maximum has not been built yet, and a bar needs
        // both numbers to mean anything. -1, not a guess.
        if (m.max_hp <= 0) { m.max_hp = -1; m.hp = -1; }
        if (m.max_pp <= 0) { m.max_pp = -1; m.pp = -1; }
    };

    // The active party, in the game's own party order. The order bytes are
    // only meaningful for as many entries as there are joined characters --
    // challenge_mode.h says so, and the owner's Lost Age save shows why: its
    // order reads [4, 5, 6, 3, ...] with three joined, and that fourth byte
    // is a leftover naming a character who is not in the party.
    const int joined = challenge::joined_count(*bus);
    int at = 0;
    for (int i = 0; i < joined && at < map_panel::kPartySlots; ++i) {
        const unsigned id = bus->read8(cg->order + std::uint32_t(i));
        if (int(id) >= challenge::kCharacters) continue;  // a stale byte
        if (!challenge::joined(*bus, id)) continue;
        slot(id, at++);
    }
    // No usable order: fall back to joined characters in id order, so a
    // revision that moved the order bytes still shows a party.
    if (at == 0) {
        for (unsigned id = 0; int(id) < challenge::kCharacters && at < map_panel::kPartySlots; ++id)
            if (challenge::joined(*bus, id)) slot(id, at++);
    }
    out->members = at;

    // Djinn on standby per element: owned and not set, summed over everyone
    // joined (the game's Djinn screen lists them all, not just the front
    // four). A set bit with no owned bit is not a record shape that was
    // measured, so the whole row stays -1 then rather than a guess.
    {
        std::array<std::int32_t, map_panel::kElements> standby{};
        bool sane = true;
        for (unsigned id = 0; int(id) < challenge::kCharacters; ++id) {
            if (!challenge::joined(*bus, id)) continue;
            const std::uint32_t record = cg->records + id * cg->record_size;
            for (int e = 0; e < map_panel::kElements; ++e) {
                const std::uint32_t owned = bus->read32(record + kDjinnOwned + 4u * e);
                const std::uint32_t set = bus->read32(record + kDjinnSet + 4u * e);
                if ((set & ~owned) != 0u) sane = false;
                standby[std::size_t(e)] += std::int32_t(__builtin_popcount(owned & ~set));
            }
        }
        if (sane && at > 0) out->standby = standby;
    }

    // One line whenever the party changes, and nothing in between. Same
    // reasoning as the panel's other diagnostics: on the device this is the
    // only thing that can say whether a wrong-looking row is a bad read or a
    // bad draw, and it is how these numbers were checked against the game's
    // own menu in the first place.
    {
        static std::string last;
        std::string now;
        for (int i = 0; i < at; ++i) {
            const map_panel::RestingMember& m = out->party[std::size_t(i)];
            char line[160];
            std::snprintf(line, sizeof(line), "%s[%s] lv%d hp%d/%d pp%d/%d  ",
                          m.name.data(), m.job.data(), int(m.level), int(m.hp),
                          int(m.max_hp), int(m.pp), int(m.max_pp));
            now += line;
        }
        {
            char djinn[64];
            std::snprintf(djinn, sizeof(djinn), "standby %d/%d/%d/%d",
                          int(out->standby[0]), int(out->standby[1]),
                          int(out->standby[2]), int(out->standby[3]));
            now += djinn;
        }
        if (now != last) {
            last = now;
            std::fprintf(stderr, "[party] %d: %s\n", at, now.c_str());
            GSR_PANEL_LOG("party %d: %s", at, now.c_str());
        }
    }
    return at > 0;
}

}  // namespace gsr::party_status
