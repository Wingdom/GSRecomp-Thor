#pragma once

// The Lost Age's half of the bottom-screen map panel: where the map comes
// from, where the party is on it, and the one call the present hook makes.
// The composer, the published snapshot and the JNI entry point are shared with
// The Broken Seal in shared_game/map_panel.h -- read that first for the panel
// geometry and why its size is a runtime value.
//
// The map itself is tla_flat_map.h's reconstruction of ROM file 0x24: 512x384
// 8-bit pixels in 0x1000-byte rows of 8x8 tiles, with the file's own 240
// colours. The console shows 240x160 of it at BG1HOFS/BG1VOFS, so the panel
// draws that window as a rectangle on the whole map.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "gba_bus.h"
#include "tla_flat_map.h"
#include "tla_rom_version.h"
#include "tla_world_map.h"        // tla_world_map: the world-map map numbers
#include "../../shared_game/flag_bank.h"
#include "../../shared_game/map_panel.h"
#include "../../shared_game/party_status.h"
#include "../../shared_game/panel_chrome.h"
#include "../../shared_game/party_items.h"
#include "../../shared_game/pregame_panel.h"

// The save box's own painter (tla_save_files.cpp), drawn into the bottom
// screen's mirror while the title menu is down there; and the START menu's
// Quality of Life window (tla_settings_page.cpp) while that menu is.
bool tla_save_files_paint(std::uint8_t* layer, std::uint8_t* picture,
                          std::uint32_t width, std::uint32_t height);
bool tla_settings_page_paint(std::uint8_t* rgb, std::uint32_t width, std::uint32_t height);
// The file box as a tap sees it (tla_save_files.cpp).
bool tla_save_files_list(gsr::save_files::ListView* out);
bool tla_qol_list(int* cursor, int* count, int* first);

// New Game's questions on the bottom screen (pregame_panel.h NewGame), from
// tla_new_game.cpp: the View while open, its painter with the bottom
// screen's Back, and a tap for the flow's key handler (A on a row, or B).
bool tla_new_game_view(gsr::new_game::View* out);
void tla_new_game_paint_bottom(std::uint8_t* rgb, int width, int height);
bool tla_new_game_tap(std::uint16_t down, int at);

namespace tla_map_panel {

// The panel's own names, kept so the F1 Game page and tla_rewind.cpp read the
// same as they did before the composer moved.
using gsr::map_panel::kDumpOptionKey;
using gsr::map_panel::kDumpSwitchLabel;
using gsr::map_panel::kDumpSwitchCaption;
using gsr::map_panel::set_dump_enabled;
using gsr::map_panel::snapshot_generation;
using gsr::map_panel::Marker;
// The top-screen hold, while the game's own map is up (map_panel.h explains
// why the field cannot simply be revealed underneath). tla_rewind.cpp's
// present hook reads hold_top_frame() a few lines after calling
// publish_from_bus(), which is what sets it.
using gsr::map_panel::kHoldOptionKey;
using gsr::map_panel::kHoldSwitchLabel;
using gsr::map_panel::kHoldSwitchCaption;
using gsr::map_panel::hold_top_frame;

constexpr int kMapW = tla_flat_map::kWidth;    // 512
constexpr int kMapH = tla_flat_map::kHeight;   // 384
// The largest whole scale that still fits the Thor's bottom screen, from the
// shared rule rather than written down here: 2, so 1024x768 of 1240x1080.
constexpr int kScale = gsr::map_panel::panel_scale(kMapW, kMapH);
constexpr int kPanelW = kMapW * kScale, kPanelH = kMapH * kScale;
static_assert(kScale == 2 && kPanelW == 1024 && kPanelH == 768,
              "The Lost Age's panel has changed size; ThorPanelBridge reads it "
              "from the engine, but the dumps this was verified against are 2x.");

// ---------------------------------------------------------------------------
// Where the party is, in map pixels: from its live world position, projected.
//
// There is no second source. The obvious candidate -- the thing the map
// screen draws on the map -- is NOT the party, and this cost a correction:
//
//   On the map screen the single 16x16 PRIORITY-1 sprite (tile 264, palette
//   0, usually OAM slot 8; every other priority-1 sprite there is 8x8) is
//   the CURSOR the player steers with the d-pad, not the party. Holding
//   RIGHT on that screen walks it to the map's right edge -- the sprite
//   moves, the scroll moves, and the word at EWRAM 0x0202A006 counts up to
//   511 -- while the party's world position below does not change at all.
//   It only looks like the party because it is INITIALISED on the party
//   when the screen opens, which is also what makes it a sound calibration
//   anchor (see below) and what made it read correctly on a desktop capture
//   taken the moment the map appeared.
//
//   Reading it live is wrong twice over: it answers "where is the cursor",
//   and on the Thor it duly reported the party 6 px from where it was after
//   a few d-pad presses. The 8x8 sprites beside it are fixed world icons:
//   their map position holds constant at 272 and 258 while the party walks
//   past them.
//
// So the marker comes from the party's own world position, EWRAM
// 0x02030D5E / 0x02030D66, which is live on every world-map frame -- which
// is what makes the marker move while the player walks, the whole point of
// the thing.
//
// The projection was measured from 28 anchors. Each is a frame captured
// shortly after the map screen opened, before any d-pad input could move the
// cursor, so the cursor still sat on the party and the exact map pixel is
// known from 0x0202A006/0x0202A00A; paired with the world position live in
// RAM at that same moment. They were gathered by walking out of five
// savestates under GBARECOMP_INPUT_REPLAY and reopening the map.
//
//   map x = (world x - 5192) / 19.15
//   map y = (world y - 2892) / 25.5333
//
// Worst residual 0.47 px in x and 0.40 px in y -- sub-pixel, so the
// projection is linear in both axes. The two scales are not independent:
// their ratio came out 1.337, and fixing it at exactly 4/3 fit BETTER than
// letting it float. 512 / 384 is 4/3, so the map is a 512x384 rendering of a
// SQUARE piece of world, and the implied span confirms it -- 9786 units
// across against 9779 down. (The Broken Seal's map is a square piece of its
// own world the same way; see tbs_map_panel.h, where the ratio is 3/2.)
//
// A floor() model does not fit these anchors at all: one pair forces the
// scale below 18.1 and another above 18.6. The quantiser is a round.
//
// Honest limit: the anchors cover map x 255..290 and y 199..220, a few per
// cent of Weyard, because the party cannot walk far before a coast or a town
// stops it. The scale is measured locally and extrapolated, so a 1% error is
// about 5 px at the far side of the map.
constexpr double kWorldToMapX = 19.15;
constexpr double kWorldToMapY = kWorldToMapX * 4.0 / 3.0;   // 512 / 384
constexpr int kWorldOriginX = 5192, kWorldOriginY = 2892;
constexpr std::size_t kWorldPosX = 0x30D5Eu, kWorldPosY = 0x30D66u;

// Off the world map the game reuses these words -- a town reads 0 there -- so
// the map number has to agree before they mean anything.
inline Marker project_world(const std::uint8_t* ewram, std::size_t ewram_bytes) {
    Marker out;
    if (ewram == nullptr || ewram_bytes < kWorldPosY + 2u) return out;
    auto u16 = [&](std::size_t at) {
        return int(unsigned(ewram[at]) | (unsigned(ewram[at + 1]) << 8));
    };
    if (!tla_world_map(unsigned(u16(tla_flat_map::kMapNumber)))) return out;
    const int wx = u16(kWorldPosX), wy = u16(kWorldPosY);
    if (wx == 0 && wy == 0) return out;
    out.x = int((double(wx - kWorldOriginX) / kWorldToMapX) + 0.5);
    out.y = int((double(wy - kWorldOriginY) / kWorldToMapY) + 0.5);
    out.valid = out.x >= 0 && out.y >= 0 && out.x < kMapW && out.y < kMapH;
    return out;
}

// The party's portraits, from the cartridge's own asset table -- the same
// table and the same resolver this game's map already uses, so no new ROM
// address. The container is identified by its asset NUMBER, as this game
// rests the flat map's identity on file 0x24; entries 0..7 are the characters
// in the canonical party order. A revision that renumbered assets decodes
// nothing and the rows simply draw no face
// (shared_game/portrait.h, thor/notes/2026-12-02-portrait-codec.md).
inline constexpr std::uint32_t kPortraitAsset = 470u;
inline const gsr::portrait::Game kPortraitGame{&tla_rom::asset_offset, kPortraitAsset,
                                               gsr::portrait::kHeroes};

// What rests on the panel: the active party, read through the tables both
// runners already install (shared_game/party_status.h -- no new address).
// Re-read once per presented frame, on the emulation thread, and composed
// there too, so the Android reader never sees half of it. A read that fails
// leaves every number -1 and the composer draws its placeholder.
inline const gsr::map_panel::Resting* tla_resting(bool running, unsigned map_number) {
    gsr::portrait::install(kPortraitGame);
    static gsr::map_panel::Resting resting;
    gsr::party_status::read(&resting, running);
    // The status strip: the save-header builder (play time) and the file
    // picker's area-text load (place names), the two places the game's own
    // Continue screen takes them from (shared_game/panel_chrome.h).
    static const gsr::panel_chrome::Game chrome{TLA_ROM(0x08043358u), TLA_ROM(0x08043CD8u) + 0x29Au};
    gsr::panel_chrome::install(chrome);
    if (gba::GbaBus* bus = gbarecomp::active_bus(); bus != nullptr && resting.members > 0)
        gsr::panel_chrome::read(*bus, &resting, map_number);
    return &resting;
}

// One frame's panel, straight from the running machine. Called once per
// presented frame from tla_rewind.cpp, which is the seam that runs whatever
// renderer is in use; it needs no screen of its own to be on.
// The title menu's copyright notice is BG2 rows 116..126 on black, with black
// from 107 to 115 and from 127 to 131 (measured on the menu with BG0 and the
// sprites hidden; thor/notes/2026-12-02-title-screens.md). Painted out over
// 113..129 so the flat-row test reads rows 112 and 130.
inline bool pregame_paint_overlays(std::uint8_t* rgb, int width, int height) {
    const bool box = tla_save_files_paint(rgb, rgb, std::uint32_t(width), std::uint32_t(height));
    const bool qol = tla_settings_page_paint(rgb, std::uint32_t(width), std::uint32_t(height));
    return box || qol;
}
// The menu context slot is the one tla_custom_battle.cpp's Yes/No uses; the
// title menu is the same generic menu (cursor +0x8C, measured).
inline std::uint32_t pregame_menu_context_slot() { return 0x030000E8u; }
// New Game's questions (tla_new_game.cpp), on the bottom screen.
inline const gsr::pregame::NewGame kPregameNewGame{&tla_new_game_view, &tla_new_game_paint_bottom,
                                                   &tla_new_game_tap};
// The menus in play. Byte +0x15A of the field context [0x0300006C] is 1 from
// the moment the main menu (A) opens until it closes, through every screen it
// opens; byte +0x15E is the same for the START menu (Save, Quality of Life,
// settings). Both 0 on the field and in a shop; the context is null in battle
// (thor/notes/2026-12-08-main-menu-bottom.md). The Broken Seal's are the
// same fields at +0x172/+0x176. TLA's RAM does not move between revisions,
// so the slot is read as other TLA code reads it.
// A full-screen screen an event opens (The Broken Seal's Djinn tutorial)
// raises neither byte. TLA's Psynergy, Item and Djinn screens set story
// flags 0x152 and 0x166 on entry (routine 0x080F80C4) with the menu
// workspace [0x030000DC] set; no shop, inn, Sanctum, Artifacts, Repair, main
// menu or R map does (thor/notes/2026-12-18-tla-port.md §1). The same rule
// as TBS's.
inline bool pregame_field_menu_open(gba::GbaBus* bus, unsigned map) {
    if (bus == nullptr || map < tla_flat_map::kFirstPlayableMap) return false;
    const auto word = [bus](std::uint32_t at) -> std::uint32_t {
        const std::uint8_t* p = bus->iwram_ptr() + (at & 0x7FFFu);
        return p[0] | (p[1] << 8) | (p[2] << 16) | (std::uint32_t(p[3]) << 24);
    };
    const std::uint32_t ctx = word(0x0300006Cu);
    if (ctx < 0x02000000u || ctx + 0x15Fu > 0x02040000u) return false;
    const std::uint8_t* f = bus->ewram_ptr() + (ctx - 0x02000000u);
    if (f[0x15Au] == 1u || f[0x15Eu] == 1u) return true;
    return word(0x030000DCu) != 0u && gsr::read_flag(bus->ewram_ptr(), 0x152u) &&
           gsr::read_flag(bus->ewram_ptr(), 0x166u);
}
// Battle: allocation slot 0x24 (tla.h kTlaBattleSlot), non-zero exactly
// during battles, its entry fade included.
inline bool pregame_battle_active(gba::GbaBus* bus) {
    if (bus == nullptr || bus->iwram_ptr() == nullptr) return false;
    const std::uint8_t* iw = bus->iwram_ptr() + 0x24u;   // 0x03000024
    return (iw[0] | iw[1] | iw[2] | iw[3]) != 0u;
}
// A shop: the menu workspace [0x030000DC] (tla_new_game.cpp's Djinn and
// field-item hooks read it; The Broken Seal's [0x03001F2C]) is set from the
// keeper's greeting to the farewell, and null on the field, in the main menu
// and in battle; the Item, Djinn and Save screens set it too, but the menu
// bytes claim those first (thor/notes/2026-12-08-shop-bottom.md).
inline bool pregame_shop_open(gba::GbaBus* bus, unsigned map) {
    if (bus == nullptr || map < tla_flat_map::kFirstPlayableMap) return false;
    const auto word = [bus](std::uint32_t at) -> std::uint32_t {
        const std::uint8_t* p = bus->iwram_ptr() + (at & 0x7FFFu);
        return p[0] | (p[1] << 8) | (p[2] << 16) | (std::uint32_t(p[3]) << 24);
    };
    const std::uint32_t ctx = word(0x0300006Cu);
    if (ctx < 0x02000000u || ctx + 0x15Fu > 0x02040000u) return false;   // null in battle
    const std::uint8_t* f = bus->ewram_ptr() + (ctx - 0x02000000u);
    return word(0x030000DCu) != 0u && f[0x15Au] == 0u && f[0x15Eu] == 0u;
}
// The Pause menu's cursor: a byte of the field context, +0x8A70 (The Broken
// Seal +0x6D30), 0..2 as Down moves it; read only while the Pause byte
// +0x15E is set (thor/notes/2026-12-09-menu-touch.md).
inline int pregame_pause_cursor(gba::GbaBus* bus) {
    if (bus == nullptr) return -1;
    const std::uint8_t* iw = bus->iwram_ptr() + 0x6Cu;   // 0x0300006C
    const std::uint32_t ctx = iw[0] | (iw[1] << 8) | (iw[2] << 16) | (std::uint32_t(iw[3]) << 24);
    if (ctx < 0x02000000u || ctx + 0x8A71u > 0x02040000u) return -1;
    const std::uint8_t* f = bus->ewram_ptr() + (ctx - 0x02000000u);
    return f[0x15Eu] == 1u ? int(f[0x8A70u]) : -1;
}
// Tap-to-use (shared_game/member_use.h): the menu lists its walk goes
// through (tla_new_game.cpp's list sites), and the item command grid's item
// word +0x16C and owner +0x216 in the menu workspace [0x030000DC], as its
// builder 0x080FB410 reads them; the equip index is the record's +0x14A.
inline bool pregame_use_sites(gsr::member_use::Sites* out) {
    static const gsr::member_use::Sites s{TLA_ROM(0x080FA726u), TLA_ROM(0x080FD174u),
                                          TLA_ROM(0x080FC886u), TLA_ROM(0x080FDCECu),
                                          TLA_ROM(0x080FB2EAu), 0x030000DCu, 0x16Cu, 0x216u,
                                          0x14Au, true, TLA_ROM(0x080FEA16u)};
    *out = s;
    return true;
}
inline const gsr::pregame::Game kPregame{113, 130, &pregame_paint_overlays,
                                         &pregame_menu_context_slot, &kPregameNewGame,
                                         &pregame_field_menu_open, &pregame_battle_active,
                                         &pregame_shop_open, &tla_save_files_list,
                                         &pregame_pause_cursor, &tla_qol_list, &pregame_use_sites};

// The VBlank boundary (tla_gpu_field.cpp capture, through tla_rewind.cpp),
// before the card decides whether to stand down (pregame_panel.h at_capture).
inline void at_capture() {
    gba::GbaBus* bus = gbarecomp::active_bus();
    if (bus == nullptr || bus->ewram_ptr() == nullptr) return;
    gsr::pregame::at_capture(kPregame, bus, gbarecomp::active_ppu(),
                             gsr::map_panel::reg(bus->ewram_ptr(), tla_flat_map::kMapNumber));
}

inline void publish_from_bus() {
    using gsr::map_panel::reg;
    static unsigned long long seen = 0;
    const bool say = (seen++ % 60ull) == 0ull;   // ~1 Hz
    // The F1 switch's position, read at the same ~1 Hz as the log line. The
    // dump is a diagnostic, so a second's delay in noticing a toggle costs
    // nothing and the file read stays off the per-frame path.
    if (say) {
        set_dump_enabled(gbarecomp::game_option_get(kDumpOptionKey, 0) != 0);
        gsr::map_panel::refresh_hold_enabled();
        gsr::pregame::refresh_enabled();
    }
    // Released FIRST, every frame, and only put back by a positive map
    // detection below. A frame that cannot read the bus at all therefore
    // releases the top screen instead of wedging it on one held picture --
    // a stuck hold is a far worse bug than a missing feature.
    gsr::map_panel::set_hold_top(false);
#if defined(__ANDROID__) && defined(GSR_MAP_PANEL_JNI)
    gsr::map_panel::register_bridge();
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
    // the next, so a skipped decision hides nothing (pregame_panel.h).
    const unsigned map_number = reg(ewram, tla_flat_map::kMapNumber);
    const gsr::map_panel::PreGameView* pregame =
        gsr::pregame::update(kPregame, bus, gbarecomp::active_ppu(), map_number);

    // The map itself is unpacked from the CARTRIDGE, so it is available on
    // every screen -- a dungeon, a shop, a battle. Only two things need the
    // map screen: the live palette, and the viewport rectangle. So the panel
    // always shows Weyard, and gains the window marker when the game is
    // actually showing the map. A bottom screen that is blank until you press
    // a button is not a second screen; it is a popup.
    const bool on_map =
        tla_flat_map::is_map_screen(io, 0x400u, ewram, kEwramBytes);
    // Set here rather than at the end, because what follows can still return
    // early (an unreadable map file) and the top screen must not be held on
    // the strength of a frame the panel gave up on.
    gsr::map_panel::set_hold_top(on_map && gsr::map_panel::hold_enabled());

    // The party, and the item list a tap on one of its rows opens
    // (shared_game/party_items.h). Here, before the map can return early,
    // because every tap is taken or dropped there once a frame. A file is
    // loaded: the map number is 0 until one is (party_status.h says more), and
    // not while the title menu's screens are up, whatever the number says:
    // mid-Copy it reads 2, the chosen file's own map (pregame_panel.h).
    const gsr::map_panel::Resting* resting =
        tla_resting(map_number >= tla_flat_map::kFirstPlayableMap && !gsr::pregame::in_menu(),
                    map_number);
    const gsr::map_panel::Items* items =
        gsr::party_items::update(!on_map && pregame == nullptr, resting);

    std::uint32_t generation = 0;
    const std::vector<std::uint8_t>& rows =
        tla_flat_map::map_rows(rom, bus->rom_size(), &generation);
    if (say) GSR_PANEL_LOG("on_map=%d rows=%zu rom=%zu", int(on_map),
                           rows.size(), bus->rom_size());
    // The resting panel does not need the map, so an unreadable map file
    // costs the map and not the bottom screen.
    if (rows.empty() && on_map) return;

    // The map's colours come out of the CARTRIDGE, with the map rows
    // themselves (tla_flat_map::map_palette). The live BG palette is only the
    // map's own while the map is on screen, so reading it meant the panel was
    // miscoloured until the player had visited the map once. The ROM copy is
    // right on the first frame after boot and needs no calibration visit.
    // The live palette stays as the fallback for a revision whose map file is
    // shaped differently: worse colours beat no map.
    const std::vector<std::uint16_t>& rom_palette =
        tla_flat_map::map_palette(rom, bus->rom_size());
    static std::vector<std::uint16_t> live_palette;
    const std::uint16_t* palette = nullptr;
    if (rom_palette.size() >= 256u) {
        palette = rom_palette.data();
    } else {
        const std::uint16_t* live =
            reinterpret_cast<const std::uint16_t*>(bus->pal_ptr());
        if (on_map || live_palette.empty()) live_palette.assign(live, live + 256);
        palette = live_palette.data();
    }

    // The party's world position while it is on the world map, and otherwise
    // the last position we knew.
    //
    // Holding is deliberate. Inside a town, a dungeon or a battle the party is
    // still somewhere on Weyard, and that somewhere is exactly the town you
    // walked into, so dropping the marker there would throw away a true fact
    // and leave the panel saying less than it knows. A marker that vanishes
    // whenever you step indoors is the popup behaviour this panel exists to
    // avoid. It is held, never invented: before the first world-map frame of
    // a session there is no position and nothing is drawn.
    static Marker party;
    const Marker projected = project_world(ewram, kEwramBytes);
    if (projected.valid) party = projected;
    // A picture of the field is worth keeping only where R can open the map:
    // the party is on the world map (which is exactly what a valid
    // projection means) and the map screen is not already up. Everywhere
    // else -- a town, a dungeon, a battle -- the copy-back is never asked
    // for and the feature costs nothing at all.
    gsr::map_panel::set_keep_wanted(projected.valid && !on_map &&
                                    gsr::map_panel::hold_enabled());
    // And keep one, from the console's own latched picture. Throttled inside.
    gsr::map_panel::remember_top_from_console();

    // BG1's scroll is the window's origin in map pixels: map (X, Y) shows at
    // console (X - BG1HOFS, Y - BG1VOFS). Registers are 9-bit.
    gsr::map_panel::View view;
    view.rows = rows.data();
    view.row_stride = tla_flat_map::kRowBytes;
    view.width = kMapW;
    view.height = kMapH;
    view.palette = palette;
    view.palette_entries = 256u;
    view.scale = kScale;
    view.view_x = int(reg(io, 0x14) & 0x1FFu);
    view.view_y = int(reg(io, 0x16) & 0x1FFu);
    view.on_map = on_map;
    view.map_ready = projected.valid;   // R: MAP on the party panel only here
    view.marker = party;
    // The map is summoned, not permanent: the panel rests on the party and
    // the game's own map screen is the one thing that swaps it. Detected
    // from guest memory, never from input -- the game keeps handling R
    // itself, which is what keeps this out of Tier 4's desync risk.
    view.content = on_map ? gsr::map_panel::Content::Map
                 : pregame != nullptr ? gsr::map_panel::Content::PreGame
                 : items != nullptr ? gsr::map_panel::Content::Items
                                    : gsr::map_panel::Content::Resting;
    view.pregame = pregame;
    view.resting = resting;
    view.items = items;
    gsr::map_panel::publish(view);

    if (say) GSR_PANEL_LOG("published generation=%u rom_palette=%d party=%d,%d(%d)",
                           snapshot_generation(), int(rom_palette.size() >= 256u),
                           party.x, party.y, int(party.valid));
}

}  // namespace tla_map_panel
