#pragma once

// The Broken Seal's half of the bottom-screen map panel: where the map comes
// from, where the party is on it, and the one call the present hook makes.
// The composer, the published snapshot and the JNI entry point are shared with
// The Lost Age in shared_game/map_panel.h -- read that first for the panel
// geometry and why its size is a runtime value.
//
// The map itself is tbs_flat_map.h's reading of cartridge asset 27: a whole
// 240x160 8-bit picture in 0x780-byte rows of 8x8 tiles, with the asset's own
// 224 colours. Read that header for how it was measured and for the one way
// this game differs from The Lost Age that matters to the panel: **the console
// shows the WHOLE map**. There is no scroll, so there are no margins to fill
// and no viewport rectangle worth drawing (the composer skips it by itself
// when the window is the whole map). What the panel adds here is the map on
// every other screen -- a town, a dungeon, a battle, a menu -- with the party
// on it, which is still something the GBA cannot do.
//
// The scale comes out at 5 against The Lost Age's 2, from the same shared
// rule (gsr::map_panel::panel_scale): neither game writes a number down, they
// both ask for the largest whole scale that fits the bottom screen.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "gba_bus.h"
#include "rom_version.h"
#include "thor_rom.h"
#include "tbs_flat_map.h"
#include "../../shared_game/panel_frame.h"

// The nine-file save box's own painter, drawn into a 240x160 picture: the
// bottom screen's mirror while the title menu or the START menu is down
// there; and the START menu's Quality of Life window. Defined in
// runner_main.cpp, beside the painters it shares with the top screen.
bool tbs_pregame_paint_overlays(std::uint8_t* rgb, int width, int height);
// The file box as a tap sees it (pregame_panel.h's save-list taps), also in
// runner_main.cpp.
bool tbs_pregame_save_list(gsr::save_files::ListView* out);
bool tbs_pregame_qol_list(int* cursor, int* count, int* first);
// New Game's questions on the bottom screen, from runner_cheats.cpp.
bool tbs_new_game_view(gsr::new_game::View* out);
void tbs_new_game_paint_bottom(std::uint8_t* rgb, int width, int height);
bool tbs_new_game_tap(std::uint16_t down, int at);

namespace tbs_map_panel {

constexpr int kMapW = tbs_flat_map::kWidth;    // 240
constexpr int kMapH = tbs_flat_map::kHeight;   // 160
// The same shared rule The Lost Age uses: 5 here, so 1200x800 of 1240x1080.
constexpr int kScale = gsr::map_panel::panel_scale(kMapW, kMapH);
constexpr int kPanelW = kMapW * kScale, kPanelH = kMapH * kScale;
static_assert(kScale == 5 && kPanelW == 1200 && kPanelH == 800,
              "The Broken Seal's panel has changed size; ThorPanelBridge reads "
              "it from the engine, but the dumps this was verified against are "
              "5x.");

// ---------------------------------------------------------------------------
// Where the party is, in map pixels: from its live world position, projected.
//
// Measured 2026-12-01, the same way The Lost Age's was and with the same trap
// avoided. The 16x16 priority-1 sprite on the map screen is **tile 264** --
// the same tile number as The Lost Age's -- and it is the CURSOR the player
// steers, not the party. It only looks like the party because it is
// INITIALISED on the party when the screen opens, which is what makes it a
// sound calibration anchor and a wrong thing to read live. The two 8x8
// priority-1 sprites beside it are fixed world icons. See
// thor/notes/2026-11-29-player-marker.md for how that cost a correction once
// already.
//
// So the marker comes from the party's own world position:
//
//   world x   EWRAM 0x02030CDA     copies at 0x02030DAE, 0x020322AE,
//   world y   EWRAM 0x02030CE2     IWRAM 0x030020E6/EA
//
// Found by differential search, not by guessing: dump all of EWRAM and IWRAM
// at four frames while holding one direction and keep the halfwords that move
// monotonically. Holding RIGHT moves both words, holding DOWN moves y while x
// stands still, holding LEFT moves x back until it hits a coast, and holding
// nothing moves neither -- which is what tells a coordinate from a timer.
// (RIGHT moving both is this game, not a mistake: its overworld is an affine
// scene the camera turns in, so screen-right is not world +x.)
//
// Off the world map the game reuses these words -- a town reads 0 -- so the
// map number at EWRAM 0x408 has to agree first. These are game-structure RAM
// offsets, not feature slots, so they are not put through gs::ram(): that maps
// slots for the German revision and ABORTS on an address it does not list, so
// wrapping them would turn "the marker is missing" into "the game stops". The
// projection's own bounds check is the graceful failure instead -- a revision
// that moved these words reads nonsense, the nonsense falls outside 240x160,
// and no marker is drawn.
//
// The projection was measured from **152 anchors** (121 distinct world x, 31
// distinct world y), covering map x 8..215 and y 25..154 -- nearly the whole
// map, where The Lost Age's 28 anchors covered a few per cent of Weyard. The
// coverage comes from a rig The Lost Age did not have: the party cannot walk
// far in this save, so the position was written into a COPY of a savestate
// (all three EWRAM copies above, the savestate is uncompressed and EWRAM
// starts at byte 0xFC) and the map screen opened with R under
// GBARECOMP_INPUT_REPLAY. 37 of the anchors are ordinary walking, with nothing
// patched, and they agree with the rest.
//
//   map x = round((world x - 4258) / (256 / 15))
//   map y = round((world y + 218) / (256 / 10))
//
// Worst residual **0.508 px in both axes** over all 152 -- so this is a round,
// and the residual is the witness's own precision rather than a model error:
// exactly 2 of the 37 walking anchors disagree with the cursor by one pixel,
// and both sit on a rounding boundary.
//
// The two scales are not independent, as in The Lost Age. Fitting them freely
// gave a ratio of 1.5045; pinning it at exactly **3/2** drove the x scale to
// exactly 256/15 and cost 0.0009 px of worst residual. 240/160 is 3/2, so the
// map is a 240x160 rendering of a SQUARE piece of world -- the same fact The
// Lost Age's 4/3 says about its 512x384.
//
// One thing the rig taught, worth keeping: the game CLAMPS a written position
// to the world's own extent (x to 8208, y up from 120 to 136), and 25 of the
// 169 grid samples came back clamped. Including them put the worst residual at
// 0.84 px and made both a round and a floor model infeasible; dropping the
// samples whose position the game had changed under us brought it straight to
// 0.508. Check that a patched position survived before trusting the anchor.
constexpr double kWorldToMapX = 256.0 / 15.0;               // 17.0666...
constexpr double kWorldToMapY = kWorldToMapX * 3.0 / 2.0;   // 25.6, 240 / 160
constexpr int kWorldOriginX = 4258, kWorldOriginY = -218;
constexpr std::size_t kWorldPosX = 0x30CDAu, kWorldPosY = 0x30CE2u;

inline gsr::map_panel::Marker project_world(const std::uint8_t* ewram, std::size_t ewram_bytes) {
    static constexpr gsr::panel_frame::Projection kProjection{
        kWorldPosX, kWorldPosY, kWorldOriginX, kWorldOriginY, kWorldToMapX, kWorldToMapY, kMapW, kMapH};
    const bool world = ewram != nullptr && ewram_bytes >= kWorldPosY + 2u &&
                       gsr::map_panel::reg(ewram, tbs_flat_map::kMapNumber) == tbs_flat_map::kWorldMapNumber;
    return gsr::panel_frame::project(ewram, ewram_bytes, kProjection, world);
}

// The party's portraits, from the cartridge's own asset table -- the same
// table and the same resolver this game's map already uses, so no new ROM
// address. The container is identified by its asset NUMBER, as tbs_flat_map.h
// rests the map's identity on asset 27; entries 0..7 are the eight characters
// in the canonical party order. A revision that renumbered assets decodes
// nothing and the rows simply draw no face
// (shared_game/portrait.h, thor/notes/2026-12-02-portrait-codec.md).
inline constexpr std::uint32_t kPortraitAsset = 240u;
inline const gsr::portrait::Game kPortraitGame{&tbs_flat_map::asset_offset, kPortraitAsset,
                                               gsr::portrait::kHeroes};

// What rests on the panel (panel_frame.h resting). The status strip: the
// save-header builder (play time) and the file picker's area-text load
// (place names), the two places the game's own Continue screen takes them
// from (shared_game/panel_chrome.h).
inline const gsr::panel_chrome::Game& tbs_chrome() {
    static const gsr::panel_chrome::Game chrome{GS_ROM(0x0801F818u), GS_ROM(0x08020244u) + 0x1F0u};
    return chrome;
}
inline const gsr::map_panel::Resting* tbs_resting(bool running, unsigned map_number) {
    return gsr::panel_frame::resting(kPortraitGame, &tbs_chrome, running, map_number);
}

// The Broken Seal draws no copyright notice on its title menu (measured;
// thor/notes/2026-12-02-title-screens.md), so there is none to paint out.
// The menu context slot is the one custom_battle_tbs.cpp's Yes/No uses; the
// title menu is the same generic menu (cursor +0x8C, measured). German moves
// the slot, so it goes through gs::ram().
inline std::uint32_t tbs_pregame_menu_context_slot() {
    static const std::uint32_t slot = gs::ram(0x03001F38u);
    return slot;
}
inline const gsr::pregame::NewGame kPregameNewGame{&tbs_new_game_view, &tbs_new_game_paint_bottom,
                                                   &tbs_new_game_tap};
// The menus in play. Byte +0x172 of the field context (the pointer at
// [0x03001EBC], Reveal's S in battle_speed.h) is 1 from the moment the main
// menu (A) opens until it closes, through every screen it opens; byte +0x176
// is the same for the START menu (Save, Quality of Life, settings). Both 0 on
// the field and in a shop; the pointer is null in battle
// (thor/notes/2026-12-08-main-menu-bottom.md). German moves the slot.
// A full-screen menu screen an event opens (the Djinn tutorial's Djinn
// screens, Flint) raises neither byte, but it still sets the menu workspace
// [0x03001F2C] and story flags 0x152 and 0x166, as every full-screen screen
// does (Item, Djinn; town and world map) and no shop, inn, Sanctum, main menu
// or map screen does (thor/notes/2026-12-18-djinn-tutorial.md).
inline const gsr::panel_frame::FieldMenus& tbs_field_menus() {
    static const gsr::panel_frame::FieldMenus m{gs::ram(0x03001EBCu), gs::ram(0x03001F2Cu), 0x172u,
                                                0x176u, 0x6D30u, tbs_flat_map::kFirstPlayableMap};
    return m;
}
inline bool tbs_pregame_field_menu_open(gba::GbaBus* bus, unsigned map) {
    return gsr::panel_frame::field_menu_open(bus, map, tbs_field_menus());
}
// Battle: the heap slot [0x03001F00] (battle_speed.h kBattleHeapSlot),
// non-zero only during battles and their blank fade frames.
inline bool tbs_pregame_battle_active(gba::GbaBus* bus) {
    static const std::uint32_t slot = gs::ram(0x03001F00u);
    return gsr::panel_frame::slot_set(bus, slot);
}
// A shop: the menu workspace [0x03001F2C] (runner_ram_code.cpp's Djinn and
// field-item hooks read it) is set from the keeper's greeting to the
// farewell, and null on the field, in the main menu and in battle; the Item,
// Djinn and Save screens set it too, but the menu bytes claim those first
// (thor/notes/2026-12-08-shop-bottom.md). German moves the slot.
inline bool tbs_pregame_shop_open(gba::GbaBus* bus, unsigned map) {
    return gsr::panel_frame::shop_open(bus, map, tbs_field_menus());
}
// The Pause menu's cursor: a byte of the field context, +0x6D30 (The Lost
// Age +0x8A70), 0..2 as Down moves it; read only while the Pause byte +0x176
// is set (thor/notes/2026-12-09-menu-touch.md). German moves the slot.
inline int tbs_pregame_pause_cursor(gba::GbaBus* bus) {
    return gsr::panel_frame::pause_cursor(bus, tbs_field_menus());
}
// Tap-to-use (shared_game/member_use.h): the menu lists its walk goes
// through (runner_ram_code.cpp's list sites), and the item command grid's
// item word +0x178 and owner +0x21A in the menu workspace [0x03001F2C], as
// its builder 0x080A448C reads them; the equip index is the record's byte
// +0x128.
inline bool tbs_pregame_use_sites(gsr::member_use::Sites* out) {
    if (!gs::thor::measured()) return false;   // the fork's addresses, not measured here
    static const gsr::member_use::Sites s{GS_ROM(0x080A3762u), GS_ROM(0x080A624Au),
                                          GS_ROM(0x080A5962u), GS_ROM(0x080A6ED6u),
                                          GS_ROM(0x080A4350u), gs::ram(0x03001F2Cu), 0x178u, 0x21Au,
                                          0x128u, false, GS_ROM(0x080A7BC4u), 0x1C8u};
    *out = s;
    return true;
}
// Our own battle menu (shared_game/battle_menu.h): the battle's context
// [0x03001E74] and its ally list +0x58 (the target pick's, runner_ram_code.cpp),
// and the summon table 0x08084A9C, 16 entries (its getter 0x080797D4;
// thor/notes/2026-12-28-battle-menu.md).
inline bool tbs_pregame_battle_menu(gsr::battle_menu::Sites* out) {
    if (!gs::thor::measured()) return false;   // the fork's addresses, not measured here
    static const gsr::battle_menu::Sites s{gs::ram(0x03001E74u), 0x58u, GS_ROM(0x08084A9Cu), 16};
    *out = s;
    return true;
}
// Our own shop counter (shared_game/counter_menu.h): the shop's list sites
// (runner_ram_code.cpp's GridSites), its workspace [0x03001F2C], and the
// carrier pick's ware at +0x39E (the comparison window's caller 0x080B0D46;
// thor/notes/2026-12-28-shop-compare.md).
inline bool tbs_pregame_counter_menu(gsr::counter_menu::Sites* out) {
    if (!gs::thor::measured()) return false;   // the fork's addresses, not measured here
    static const gsr::counter_menu::Sites s{
        GS_ROM(0x080B0C58u), GS_ROM(0x080B0EA8u),
        {GS_ROM(0x080B1BBAu), GS_ROM(0x080B2D58u), 0u}, {"WHOSE ITEM?", "WHO?", nullptr},
        {GS_ROM(0x080B1D80u), GS_ROM(0x080B22CCu)}, {"SELL WHICH ITEM?", "REPAIR WHICH ITEM?"}, {false, true},
        gs::ram(0x03001F2Cu), 0x39Eu, gs::ram(0x03001F38u), gs::text(0x1Fu),
        GS_ROM(0x080B1776u), 0x0Cu};   // Sell's quantity; the price of one at sp + 0xC
    *out = s;
    return true;
}
inline const gsr::pregame::Game kPregame{0, 0, &tbs_pregame_paint_overlays,
                                         &tbs_pregame_menu_context_slot, &kPregameNewGame,
                                         &tbs_pregame_field_menu_open, &tbs_pregame_battle_active,
                                         &tbs_pregame_shop_open, &tbs_pregame_save_list,
                                         &tbs_pregame_pause_cursor, &tbs_pregame_qol_list,
                                         &tbs_pregame_use_sites, &tbs_pregame_battle_menu,
                                         &tbs_pregame_counter_menu};

// The console's window IS the whole map here: BG1 does not scroll and its
// tilemap covers the picture exactly, so the composer draws no rectangle
// (scrolls = false).
inline const gsr::panel_frame::GameMap kGameMap{
    kMapW, kMapH, kScale, tbs_flat_map::kRowBytes, tbs_flat_map::kMapNumber,
    tbs_flat_map::kFirstPlayableMap, false, &tbs_flat_map::is_map_screen, &tbs_flat_map::map_rows,
    &tbs_flat_map::map_palette, &project_world, &tbs_resting, &kPregame};

// The VBlank boundary (runner_main.cpp gpu_field_capture_hook), before the
// card decides whether to stand down (pregame_panel.h at_capture).
inline void at_capture() { gsr::panel_frame::at_capture(kGameMap); }

// The member page's Status tab (party_items.h read_status): the characters'
// ROM data, 0xB4 bytes each (the getter 0x08078ED8), the base element levels
// at +0x92. A revision the fork has not measured gets none.
inline void install_status_game() {
    static const bool once = [] {
        if (gs::thor::measured()) gsr::party_items::status_game() = {GS_ROM(0x080844ECu), 0xB4u, 0x92u};
        return true;
    }();
    (void)once;
}

// One frame's panel (panel_frame.h), once per presented frame from
// golden_sun_present_override() in runner_main.cpp.
inline void publish_from_bus() {
    install_status_game();
    gsr::panel_frame::publish_from_bus(kGameMap);
}

}  // namespace tbs_map_panel
