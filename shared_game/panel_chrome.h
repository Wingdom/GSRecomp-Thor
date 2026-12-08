#pragma once

// The resting panel's status strip: where the party is, its coins and the
// play time -- the three things the game's own Continue screen shows for a
// file ("World Map", "Play Time: 0:06", "200Coins"). One copy for both games;
// map_panel.h compose_resting() draws it. Read-only.
//
// Where each comes from. Two per-game addresses, both code the games already
// map through TLA_ROM / GS_ROM; everything else is already read upstream.
//
//   coins       save_editor::state.game->coins (0x02000250 in both games,
//               u32). The header builder copies the same word to the file's
//               summary +0x24, which the Continue screen draws.
//   play time   a frame counter in IWRAM that the game's frame routine
//               increments once a frame. Its address is taken from the game's
//               own save-header builder (The Lost Age 0x08043358, The Broken
//               Seal 0x0801F818, both already mapped for the nine-file
//               picker): `ldr r2,=0x02000240; ldr r3,=counter` at +0x12/+0x14,
//               then `str [r2,#4]` -- the file's play time. The Lost Age
//               0x0300117C, The Broken Seal 0x03001C9C. Read from the builder
//               rather than written down, so a revision whose IWRAM moved
//               still gets its own counter, or -1 when the shape differs.
//               Shown as H:MM, frames / 3600 minutes, as the Continue screen
//               does.
//   location    the builder's file location: the game's (room, entrance)
//               lookup over its location records, which
//               treasure_tracker::location() already mirrors, fed the current
//               room/entrance (treasure_tracker::game->current_room). The
//               name is the text line at the file picker's own area-text base
//               (the `ldr rN,=base` the picker draws each row's place with)
//               plus that offset -- the very line the Continue screen draws.
//               Trusted only while the room equals the map number, as it does
//               in every field, town and menu state measured; in battle the
//               room is the battle's (510) and the lookup answers nonsense
//               ("(Clear data)"), so the name read for the same map number is
//               kept, or nothing.
//
// thor/notes/2026-12-07-panel-chrome.md has the measurements.

#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>

#include "gba_bus.h"
#include "gs_text_encode.h"
#include "map_panel.h"
#include "save_editor.h"
#include "tracker_text.h"
#include "treasure_tracker.h"

namespace gsr::panel_chrome {

struct Game {
    std::uint32_t header_builder;   // the save-header builder's entry
    std::uint32_t area_text_load;   // the picker's `ldr rN, =area text base`
};
inline const Game* game = nullptr;
inline void install(const Game& g) { game = &g; }

// A Thumb `ldr rN, [pc, #imm]` at `pc`: its register and literal. False when
// the halfword there is not one.
inline bool pc_literal(gba::GbaBus& bus, std::uint32_t pc, unsigned* reg, std::uint32_t* value) {
    const std::uint16_t op = bus.read16(pc);
    if ((op >> 11) != 0x09u) return false;
    *reg = (op >> 8) & 7u;
    *value = bus.read32(((pc + 4u) & ~3u) + (op & 0xFFu) * 4u);
    return true;
}

// The play-time counter's IWRAM address, or 0.
inline std::uint32_t play_counter(gba::GbaBus& bus, const Game& g) {
    unsigned r2 = 0, r3 = 0;
    std::uint32_t header = 0, counter = 0;
    if (!pc_literal(bus, g.header_builder + 0x12u, &r2, &header) || r2 != 2u || header != 0x02000240u)
        return 0;
    if (!pc_literal(bus, g.header_builder + 0x14u, &r3, &counter) || r3 != 3u) return 0;
    if (counter < 0x03000000u || counter > 0x03007FFCu || (counter & 3u)) return 0;
    return counter;
}

// The game's text, control codes dropped (party_items.h's rule).
inline std::string printable(const std::string& raw) {
    std::string out;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const auto c = static_cast<unsigned char>(raw[i]);
        if (c == 0x1Du) { ++i; continue; }
        if (c < 0x20u) continue;
        out += c < 0x80u ? char(c) : ' ';
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    return out;
}

// The current place's name, decoded once per text line and kept.
inline std::string location(gba::GbaBus& bus, const Game& g, unsigned map_number) {
    const treasure_tracker::Game* tg = treasure_tracker::game;
    const tracker_text::Config* tc = tracker_text::config;
    const std::uint8_t* rom = bus.rom_ptr();
    if (tg == nullptr || tc == nullptr || rom == nullptr) return {};
    unsigned reg = 0;
    std::uint32_t base = 0;
    if (!pc_literal(bus, g.area_text_load, &reg, &base) || base == 0 || base > 0x4000u) return {};
    const std::uint32_t at = 0x02000000u + tg->current_room;
    const unsigned room = bus.read16(at), entrance = bus.read16(at + 2u);
    static unsigned held_map = ~0u;
    static std::string held;
    if (room != map_number) return held_map == map_number ? held : std::string();
    bool found = false;
    const std::uint32_t name = treasure_tracker::location(*tg, rom, bus.rom_size(), room, entrance, &found);
    held_map = map_number;
    held.clear();
    if (!found) return {};
    static const std::uint8_t* cached_rom = nullptr;
    static std::unordered_map<std::uint32_t, std::string> cache;
    if (cached_rom != rom) { cache.clear(); cached_rom = rom; }
    const std::uint32_t line = base + name;
    auto it = cache.find(line);
    if (it != cache.end()) return held = it->second;
    mods::TextEncoder text({rom, bus.rom_size()}, tc->text_table, tc->tree_table);
    std::string raw, out;
    if (text.decode(line, &raw)) out = printable(raw);
    cache.emplace(line, out);
    return held = out;
}

// Fill the strip's fields of `out`. Only called with a party read (a file
// is loaded); anything unread stays -1 / empty.
inline void read(gba::GbaBus& bus, map_panel::Resting* out, unsigned map_number) {
    out->coins = -1;
    out->play_frames = -1;
    out->location.fill('\0');
    if (const save_editor::Game* eg = save_editor::state.game; eg != nullptr && eg->coins != 0) {
        const std::uint32_t c = bus.read32(eg->coins);
        if (c <= eg->max_coins) out->coins = std::int32_t(c);
    }
    const Game* g = game;
    if (g == nullptr) return;
    if (const std::uint32_t counter = play_counter(bus, *g); counter != 0) {
        const std::uint32_t f = bus.read32(counter);
        if (f <= 0x7FFFFFFFu) out->play_frames = std::int32_t(f);
    }
    const std::string where = location(bus, *g, map_number);
    const std::size_t n = std::min(where.size(), out->location.size() - 1u);
    for (std::size_t i = 0; i < n; ++i) out->location[i] = where[i];

    // One line whenever the place or the coins change, and once a minute of
    // play: what the strip shows, to be put beside the game's own screens.
    static std::string last;
    char now[128];
    std::snprintf(now, sizeof(now), "%s | %d coins | %d frames = %d:%02d", out->location.data(),
                  int(out->coins), int(out->play_frames),
                  out->play_frames < 0 ? -1 : int(out->play_frames / 216000),
                  out->play_frames < 0 ? -1 : int(out->play_frames / 3600 % 60));
    std::string key = std::string(out->location.data()) + "|" + std::to_string(out->coins) + "|" +
                      std::to_string(out->play_frames < 0 ? -1 : out->play_frames / 3600);
    if (key != last) {
        last = key;
        std::fprintf(stderr, "[chrome] %s\n", now);
        GSR_PANEL_LOG("chrome %s", now);
    }
}

}  // namespace gsr::panel_chrome
