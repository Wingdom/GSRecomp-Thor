#pragma once

// The bottom-screen panel's frame, the half both games share: the present
// hook's publish_from_bus(), the party marker's projection, the party read
// and the field context's menu bytes. Each game's tla_map_panel.h /
// tbs_map_panel.h holds only what differs -- its map, its addresses and its
// measurements -- in a GameMap, and calls these with it.
//
// Addresses stay per game (gs::ram() / TLA_ROM() / GS_ROM() in the game's
// header); only the logic is here.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "gba_bus.h"
#include "host_config_ui.h"
#include "flag_bank.h"
#include "map_panel.h"
#include "panel_chrome.h"
#include "party_items.h"
#include "party_status.h"
#include "pregame_panel.h"
#include "runtime_arm.h"
#include "runtime_bus_bridge.h"

namespace gsr::panel_frame {

// ---------------------------------------------------------------------------
// The party marker: the party's world position projected onto the map,
// map = round((world - origin) / scale), each game's fit measured from its own
// anchors (the game's header says how). Off the world map the game reuses the
// position words, so the caller says whether the map number agrees first.
struct Projection {
    std::size_t pos_x = 0, pos_y = 0;   // EWRAM offsets of the world position
    int origin_x = 0, origin_y = 0;
    double scale_x = 1, scale_y = 1;
    int map_w = 0, map_h = 0;
};
inline map_panel::Marker project(const std::uint8_t* ewram, std::size_t ewram_bytes,
                                 const Projection& p, bool on_world_map) {
    map_panel::Marker out;
    if (ewram == nullptr || ewram_bytes < p.pos_y + 2u) return out;
    if (!on_world_map) return out;
    auto u16 = [&](std::size_t at) {
        return int(unsigned(ewram[at]) | (unsigned(ewram[at + 1]) << 8));
    };
    const int wx = u16(p.pos_x), wy = u16(p.pos_y);
    if (wx == 0 && wy == 0) return out;
    out.x = int((double(wx - p.origin_x) / p.scale_x) + 0.5);
    out.y = int((double(wy - p.origin_y) / p.scale_y) + 0.5);
    out.valid = out.x >= 0 && out.y >= 0 && out.x < p.map_w && out.y < p.map_h;
    return out;
}

// ---------------------------------------------------------------------------
// The field context's menu bytes (thor/notes/2026-12-08-main-menu-bottom.md,
// 2026-12-08-shop-bottom.md, 2026-12-09-menu-touch.md): the IWRAM slot that
// points at the field context, the menu workspace slot, the main menu's and
// the START menu's bytes in the context, and the Pause cursor's byte. Null
// context in battle.
struct FieldMenus {
    std::uint32_t context_slot = 0, work_slot = 0;
    std::uint32_t main_byte = 0, start_byte = 0, pause_cursor = 0;
    unsigned first_playable = 0;
};

// An IWRAM word, straight from the array (no bus side effects). False for a
// slot outside IWRAM.
inline bool iwram_word(gba::GbaBus* bus, std::uint32_t slot, std::uint32_t* out) {
    if ((slot >> 24) != 3u || (slot & 0x7FFFu) > 0x8000u - 4u) return false;
    const std::uint8_t* p = bus->iwram_ptr() + (slot & 0x7FFFu);
    *out = p[0] | (p[1] << 8) | (p[2] << 16) | (std::uint32_t(p[3]) << 24);
    return true;
}
// The field context, if the slot holds an EWRAM pointer with `bytes` behind it.
inline const std::uint8_t* field_context(gba::GbaBus* bus, std::uint32_t slot, std::uint32_t bytes) {
    std::uint32_t ctx = 0;
    if (!iwram_word(bus, slot, &ctx)) return nullptr;
    if (ctx < 0x02000000u || ctx + bytes > 0x02040000u) return nullptr;
    return bus->ewram_ptr() + (ctx - 0x02000000u);
}

// A menu (A's or START's, or a screen it opened) is up in play. A full-screen
// screen an event opens raises neither byte but sets the menu workspace and
// story flags 0x152 and 0x166, as every full-screen screen does and no shop,
// inn, Sanctum, main menu or map screen does
// (thor/notes/2026-12-18-djinn-tutorial.md, 2026-12-18-tla-port.md §1).
inline bool field_menu_open(gba::GbaBus* bus, unsigned map, const FieldMenus& m) {
    if (bus == nullptr || map < m.first_playable) return false;
    std::uint32_t work = 0;
    if (!iwram_word(bus, m.work_slot, &work)) return false;
    const std::uint8_t* f = field_context(bus, m.context_slot, m.start_byte + 1u);
    if (f == nullptr) return false;
    if (f[m.main_byte] == 1u || f[m.start_byte] == 1u) return true;
    return work != 0u && gsr::read_flag(bus->ewram_ptr(), 0x152u) &&
           gsr::read_flag(bus->ewram_ptr(), 0x166u);
}
// A shop: the menu workspace is set from the keeper's greeting to the
// farewell; the Item, Djinn and Save screens set it too, but the menu bytes
// claim those first.
inline bool shop_open(gba::GbaBus* bus, unsigned map, const FieldMenus& m) {
    if (bus == nullptr || map < m.first_playable) return false;
    const std::uint8_t* f = field_context(bus, m.context_slot, m.start_byte + 1u);
    std::uint32_t work = 0;
    if (f == nullptr || !iwram_word(bus, m.work_slot, &work)) return false;
    return work != 0u && f[m.main_byte] == 0u && f[m.start_byte] == 0u;
}
// The Pause menu's cursor, 0..2, while the START byte is set; -1 otherwise.
inline int pause_cursor(gba::GbaBus* bus, const FieldMenus& m) {
    if (bus == nullptr) return -1;
    const std::uint8_t* f = field_context(bus, m.context_slot, m.pause_cursor + 1u);
    return f != nullptr && f[m.start_byte] == 1u ? int(f[m.pause_cursor]) : -1;
}
// Battle: an IWRAM slot that is non-zero exactly during battles.
inline bool slot_set(gba::GbaBus* bus, std::uint32_t slot) {
    if (bus == nullptr || bus->iwram_ptr() == nullptr) return false;
    std::uint32_t v = 0;
    return iwram_word(bus, slot, &v) && v != 0u;
}

// ---------------------------------------------------------------------------
// What rests on the panel: the active party, read through the tables both
// runners already install (party_status.h), and the status strip
// (panel_chrome.h). Re-read once per presented frame, on the emulation
// thread. A read that fails leaves every number -1 and the composer draws
// its placeholder.
inline const map_panel::Resting* resting(const portrait::Game& faces,
                                         const panel_chrome::Game& (*chrome)(), bool running,
                                         unsigned map_number) {
    portrait::install(faces);
    static map_panel::Resting r;
    party_status::read(&r, running);
    panel_chrome::install(chrome());
    if (gba::GbaBus* bus = gbarecomp::active_bus(); bus != nullptr && r.members > 0)
        panel_chrome::read(*bus, &r, map_number);
    // What a savestate saved now holds, for the ≡ menu's slots: place, play
    // time, the party's names (host_config_ui's savestate summary).
    std::string party;
    for (int i = 0; i < r.members && i < map_panel::kPartySlots; ++i)
        if (r.party[i].name[0]) party += (party.empty() ? "" : ", ") + std::string(r.party[i].name.data());
    const std::string place = r.members > 0 ? std::string(r.location.data()) : std::string();
    const int play = r.members > 0 ? int(r.play_frames) : -1;
    static std::string last;
    if (std::string key = place + '|' + std::to_string(play / 3600) + '|' + party; key != last) {
        last = std::move(key);
        gbarecomp::config_ui_set_savestate_summary(place.c_str(), play, party.c_str());
    }
    return &r;
}

// ---------------------------------------------------------------------------
// One game's map and the parts of the frame that differ.
struct GameMap {
    int map_w = 0, map_h = 0, scale = 1;
    std::size_t row_bytes = 0;       // bytes per row of 8x8 tiles
    std::size_t map_number = 0;      // EWRAM offset of the map number
    unsigned first_playable = 0;     // below it no file is loaded
    // The console's window is BG1's scroll (The Lost Age), or the whole map
    // (The Broken Seal: BG1 does not scroll, so no rectangle is drawn).
    bool scrolls = true;
    bool (*is_map_screen)(const std::uint8_t* io, std::size_t io_bytes, const std::uint8_t* ewram,
                          std::size_t ewram_bytes) = nullptr;
    const std::vector<std::uint8_t>& (*map_rows)(const std::uint8_t* rom, std::size_t rom_size,
                                                 std::uint32_t* generation) = nullptr;
    const std::vector<std::uint16_t>& (*map_palette)(const std::uint8_t* rom,
                                                     std::size_t rom_size) = nullptr;
    map_panel::Marker (*project)(const std::uint8_t* ewram, std::size_t ewram_bytes) = nullptr;
    const map_panel::Resting* (*resting)(bool running, unsigned map_number) = nullptr;
    const pregame::Game* pregame = nullptr;
};

// The VBlank boundary, before the card decides whether to stand down
// (pregame_panel.h at_capture).
inline void at_capture(const GameMap& g) {
    gba::GbaBus* bus = gbarecomp::active_bus();
    if (bus == nullptr || bus->ewram_ptr() == nullptr) return;
    pregame::at_capture(*g.pregame, bus, gbarecomp::active_ppu(),
                        map_panel::reg(bus->ewram_ptr(), unsigned(g.map_number)));
}

// One frame's panel, straight from the running machine. Called once per
// presented frame from each game's present hook (tla_rewind.cpp,
// runner_main.cpp), the seam that runs whatever renderer is in use.
inline void publish_from_bus(const GameMap& g) {
    using map_panel::reg;
    static unsigned long long seen = 0;
    const bool say = (seen++ % 60ull) == 0ull;   // ~1 Hz
    // The F1 switches, read at the same ~1 Hz as the log line, so the file
    // read stays off the per-frame path.
    if (say) {
        map_panel::set_dump_enabled(gbarecomp::game_option_get(map_panel::kDumpOptionKey, 0) != 0);
        map_panel::refresh_hold_enabled();
        pregame::refresh_enabled();
    }
    // Released FIRST, every frame, and only put back by a positive map
    // detection below: a frame that cannot read the bus releases the top
    // screen instead of wedging it on one held picture.
    map_panel::set_hold_top(false);
    panel_touch::set_map_shown(false);   // R closes the map only while it is below
    // Every screen moved below needs the console's own 240x160 view: while
    // the bottom screen is up the host keeps View size on Original (Wide
    // left the menus on top, Thor 2026-12-22).
    runtime_set_view_native_lock(map_panel::panel_up() ? 1 : 0);
#if defined(__ANDROID__) && defined(GSR_MAP_PANEL_JNI)
    map_panel::register_bridge();
#endif
    gba::GbaBus* bus = gbarecomp::active_bus();
    if (bus == nullptr) { if (say) GSR_PANEL_LOG("no active bus"); return; }
    const std::uint8_t* rom = bus->rom_ptr();
    const std::uint8_t* ewram = bus->ewram_ptr();
    const std::uint8_t* io = bus->io().raw();
    if (rom == nullptr || ewram == nullptr || io == nullptr) {
        if (say) GSR_PANEL_LOG("bus has no rom/ewram/io");
        return;
    }
    constexpr std::size_t kEwramBytes = 0x40000u;
    // The pre-game screens, decided before anything below can return early:
    // what it decides is applied at the end of this present and cleared for
    // the next (pregame_panel.h).
    const unsigned map_number = reg(ewram, unsigned(g.map_number));
    const map_panel::PreGameView* pregame =
        pregame::update(*g.pregame, bus, gbarecomp::active_ppu(), map_number);

    // The map comes out of the CARTRIDGE, so it is there on every screen;
    // only the live window and the hold need the map screen itself.
    const bool on_map = g.is_map_screen(io, 0x400u, ewram, kEwramBytes);
    // Set here rather than at the end: what follows can still return early
    // (an unreadable map) and the top screen must not be held on the strength
    // of a frame the panel gave up on.
    map_panel::set_hold_top(on_map && map_panel::hold_enabled());
    panel_touch::set_map_shown(on_map && map_panel::panel_up());

    // The party, and the item list a tap on one of its rows opens
    // (party_items.h). Before the map can return early, because every tap is
    // taken or dropped there once a frame. A file is loaded: the map number is
    // 0 until one is, and not while the title menu's screens are up (mid-Copy
    // it reads 2, the chosen file's own map; pregame_panel.h).
    const map_panel::Resting* resting =
        g.resting(map_number >= g.first_playable && !pregame::in_menu(), map_number);
    battle_menu::note_resting(resting);   // its cards' names and the Status page's class
    counter_menu::note_resting(resting);  // the shop counter's cards' names
    const map_panel::Items* items = party_items::update(!on_map && pregame == nullptr, resting);
    const map_panel::Trackers* trackers = party_items::trackers_page();
    const map_panel::Room* room = party_items::room_page();
#ifdef GBARECOMP_HAVE_IMGUI
    // The menu's Trackers tile opens this page while the party is below.
    static const bool tile_bottom = (gbarecomp::config_ui_set_trackers_bottom(&party_items::open_trackers_from_menu), true);
    (void)tile_bottom;
#endif

    std::uint32_t generation = 0;
    const std::vector<std::uint8_t>& rows = g.map_rows(rom, bus->rom_size(), &generation);
    if (say) GSR_PANEL_LOG("on_map=%d rows=%zu rom=%zu", int(on_map), rows.size(), bus->rom_size());
    // The resting panel does not need the map.
    if (rows.empty() && on_map) return;

    // The map's colours from the cartridge (thor/notes/2026-11-29-map-palette.md);
    // the live palette only as the fallback for a revision shaped differently.
    const std::vector<std::uint16_t>& rom_palette = g.map_palette(rom, bus->rom_size());
    static std::vector<std::uint16_t> live_palette;
    const std::uint16_t* palette = nullptr;
    if (rom_palette.size() >= 256u) {
        palette = rom_palette.data();
    } else {
        const std::uint16_t* live = reinterpret_cast<const std::uint16_t*>(bus->pal_ptr());
        if (on_map || live_palette.empty()) live_palette.assign(live, live + 256);
        palette = live_palette.data();
    }

    // The party's world position while it is on the world map, and otherwise
    // the last position known: held, never invented.
    static map_panel::Marker party;
    const map_panel::Marker projected = g.project(ewram, kEwramBytes);
    if (projected.valid) party = projected;
    // A picture of the field is worth keeping only where R can open the map:
    // on the world map (a valid projection) with the map screen not up.
    map_panel::set_keep_wanted(projected.valid && !on_map && map_panel::hold_enabled());
    map_panel::remember_top_from_console();   // throttled inside

    map_panel::View view;
    view.rows = rows.data();
    view.row_stride = g.row_bytes;
    view.width = g.map_w;
    view.height = g.map_h;
    view.palette = palette;
    view.palette_entries = 256u;
    view.scale = g.scale;
    if (g.scrolls) {
        // BG1's scroll is the window's origin in map pixels (9-bit registers).
        view.view_x = int(reg(io, 0x14) & 0x1FFu);
        view.view_y = int(reg(io, 0x16) & 0x1FFu);
    } else {
        view.view_x = 0;
        view.view_y = 0;
        view.view_w = g.map_w;
        view.view_h = g.map_h;
    }
    view.on_map = on_map;
    view.map_ready = projected.valid;   // R: MAP for the game's map only here
    view.room_button = party_items::room_button();   // towns and dungeons: R: MAP / MAP
    view.marker = party;
    // The map is summoned, not permanent: the game's own map screen is the one
    // thing that swaps it, detected from guest memory, never from input.
    view.content = on_map ? map_panel::Content::Map
                 : pregame != nullptr ? map_panel::Content::PreGame
                 : room != nullptr ? map_panel::Content::Room
                 : trackers != nullptr ? map_panel::Content::Trackers
                 : items != nullptr ? map_panel::Content::Items
                                    : map_panel::Content::Resting;
    view.pregame = pregame;
    view.resting = resting;
    view.items = items;
    view.trackers = trackers;
    view.room = room;
    map_panel::publish(view);

    if (say) GSR_PANEL_LOG("published generation=%u rom_palette=%d party=%d,%d(%d)",
                           map_panel::snapshot_generation(), int(rom_palette.size() >= 256u),
                           party.x, party.y, int(party.valid));
}

}  // namespace gsr::panel_frame
