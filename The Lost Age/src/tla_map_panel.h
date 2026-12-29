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
#include "tla_thor_rom.h"
#include "tla_world_map.h"        // tla_world_map: the world-map map numbers
#include "../../shared_game/panel_frame.h"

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
inline gsr::map_panel::Marker project_world(const std::uint8_t* ewram, std::size_t ewram_bytes) {
    static constexpr gsr::panel_frame::Projection kProjection{
        kWorldPosX, kWorldPosY, kWorldOriginX, kWorldOriginY, kWorldToMapX, kWorldToMapY, kMapW, kMapH};
    const bool world = ewram != nullptr && ewram_bytes >= kWorldPosY + 2u &&
                       tla_world_map(gsr::map_panel::reg(ewram, tla_flat_map::kMapNumber));
    return gsr::panel_frame::project(ewram, ewram_bytes, kProjection, world);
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

// What rests on the panel (panel_frame.h resting). The status strip: the
// save-header builder (play time) and the file picker's area-text load
// (place names), the two places the game's own Continue screen takes them
// from (shared_game/panel_chrome.h).
inline const gsr::panel_chrome::Game& tla_chrome() {
    static const gsr::panel_chrome::Game chrome{TLA_ROM(0x08043358u), TLA_ROM(0x08043CD8u) + 0x29Au};
    return chrome;
}
inline const gsr::map_panel::Resting* tla_resting(bool running, unsigned map_number) {
    return gsr::panel_frame::resting(kPortraitGame, &tla_chrome, running, map_number);
}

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
inline constexpr gsr::panel_frame::FieldMenus kFieldMenus{
    0x0300006Cu, 0x030000DCu, 0x15Au, 0x15Eu, 0x8A70u, tla_flat_map::kFirstPlayableMap};
inline bool pregame_field_menu_open(gba::GbaBus* bus, unsigned map) {
    return gsr::panel_frame::field_menu_open(bus, map, kFieldMenus);
}
// Battle: allocation slot 0x24 (tla.h kTlaBattleSlot), non-zero exactly
// during battles, its entry fade included.
inline bool pregame_battle_active(gba::GbaBus* bus) {
    return gsr::panel_frame::slot_set(bus, 0x03000024u);
}
// A shop: the menu workspace [0x030000DC] (tla_new_game.cpp's Djinn and
// field-item hooks read it; The Broken Seal's [0x03001F2C]) is set from the
// keeper's greeting to the farewell, and null on the field, in the main menu
// and in battle; the Item, Djinn and Save screens set it too, but the menu
// bytes claim those first (thor/notes/2026-12-08-shop-bottom.md).
inline bool pregame_shop_open(gba::GbaBus* bus, unsigned map) {
    return gsr::panel_frame::shop_open(bus, map, kFieldMenus);
}
// The Pause menu's cursor: a byte of the field context, +0x8A70 (The Broken
// Seal +0x6D30), 0..2 as Down moves it; read only while the Pause byte
// +0x15E is set (thor/notes/2026-12-09-menu-touch.md).
inline int pregame_pause_cursor(gba::GbaBus* bus) {
    return gsr::panel_frame::pause_cursor(bus, kFieldMenus);
}
// Tap-to-use (shared_game/member_use.h): the menu lists its walk goes
// through (tla_new_game.cpp's list sites), and the item command grid's item
// word +0x16C and owner +0x216 in the menu workspace [0x030000DC], as its
// builder 0x080FB410 reads them; the equip index is the record's +0x14A.
inline bool pregame_use_sites(gsr::member_use::Sites* out) {
    if (!tla_rom::thor::measured()) return false;   // the fork's addresses, not measured here
    static const gsr::member_use::Sites s{TLA_ROM(0x080FA726u), TLA_ROM(0x080FD174u),
                                          TLA_ROM(0x080FC886u), TLA_ROM(0x080FDCECu),
                                          TLA_ROM(0x080FB2EAu), 0x030000DCu, 0x16Cu, 0x216u,
                                          0x14Au, true, TLA_ROM(0x080FEA16u), 0x1C4u};
    *out = s;
    return true;
}
// Our own battle menu (shared_game/battle_menu.h): the battle's context
// [0x03000024] and its ally list +0x58 (the target pick's, tla_new_game.cpp),
// and the summon table 0x080C150C, 29 entries (its getter 0x080AFF7C;
// thor/notes/2026-12-28-battle-menu.md).
inline bool pregame_battle_menu(gsr::battle_menu::Sites* out) {
    if (!tla_rom::thor::measured()) return false;   // the fork's addresses, not measured here
    static const gsr::battle_menu::Sites s{0x03000024u, 0x58u, TLA_ROM(0x080C150Cu), 29};
    *out = s;
    return true;
}
// Our own shop counter (shared_game/counter_menu.h): the shop's list sites
// (tla_new_game.cpp's GridSites), its workspace [0x030000DC], and the
// carrier pick's ware at +0x4FC (the comparison window's caller 0x08108E36;
// thor/notes/2026-12-28-shop-compare.md).
inline bool pregame_counter_menu(gsr::counter_menu::Sites* out) {
    if (!tla_rom::thor::measured()) return false;   // the fork's addresses, not measured here
    static const gsr::counter_menu::Sites s{
        TLA_ROM(0x08108D2Au), TLA_ROM(0x08108F64u),
        {TLA_ROM(0x08109C70u), TLA_ROM(0x0810AE68u), 0u}, {"WHOSE ITEM?", "WHO?", nullptr},
        {TLA_ROM(0x08109F46u), 0u}, {"SELL WHICH ITEM?", nullptr}, {false, false},
        0x030000DCu, 0x4FCu, 0x030000E8u, TLA_TEXT(0x3Au),
        TLA_ROM(0x08109864u), 0x0Cu,    // Sell's quantity; the price of one at sp + 0xC
        // Sell and Repair share the item grid: Repair's call returns to
        // 0x0810A2D6 (its wrapper 0x0810A2D0), Sell's to 0x08109C0C; the
        // return is the word at sp + 0x38 of the grid's frame call.
        0x38u, TLA_ROM(0x0810A2D6u)};
    *out = s;
    return true;
}
inline const gsr::pregame::Game kPregame{113, 130, &pregame_paint_overlays,
                                         &pregame_menu_context_slot, &kPregameNewGame,
                                         &pregame_field_menu_open, &pregame_battle_active,
                                         &pregame_shop_open, &tla_save_files_list,
                                         &pregame_pause_cursor, &tla_qol_list, &pregame_use_sites,
                                         &pregame_battle_menu, &pregame_counter_menu};

inline const gsr::panel_frame::GameMap kGameMap{
    kMapW, kMapH, kScale, tla_flat_map::kRowBytes, tla_flat_map::kMapNumber,
    tla_flat_map::kFirstPlayableMap, true, &tla_flat_map::is_map_screen, &tla_flat_map::map_rows,
    &tla_flat_map::map_palette, &project_world, &tla_resting, &kPregame};

// The VBlank boundary (tla_gpu_field.cpp capture, through tla_rewind.cpp),
// before the card decides whether to stand down (pregame_panel.h at_capture).
inline void at_capture() { gsr::panel_frame::at_capture(kGameMap); }

// The member page's Status tab (party_items.h read_status): the characters'
// ROM data, 0xB4 bytes each (the getter 0x080AF79C), the base element levels
// at +0x92. A revision the fork has not measured gets none.
inline void install_status_game() {
    static const bool once = [] {
        if (tla_rom::thor::measured()) gsr::party_items::status_game() = {TLA_ROM(0x080C0F4Cu), 0xB4u, 0x92u};
        return true;
    }();
    (void)once;
}

// One frame's panel (panel_frame.h), once per presented frame from
// tla_rewind.cpp, the seam that runs whatever renderer is in use.
inline void publish_from_bus() {
    install_status_game();
    gsr::panel_frame::publish_from_bus(kGameMap);
}

}  // namespace tla_map_panel
