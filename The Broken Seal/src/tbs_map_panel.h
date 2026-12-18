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
#include "tbs_flat_map.h"
#include "../../shared_game/flag_bank.h"
#include "../../shared_game/map_panel.h"
#include "../../shared_game/party_status.h"
#include "../../shared_game/panel_chrome.h"
#include "../../shared_game/party_items.h"
#include "../../shared_game/pregame_panel.h"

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

using gsr::map_panel::kDumpOptionKey;
using gsr::map_panel::kDumpSwitchLabel;
using gsr::map_panel::kDumpSwitchCaption;
using gsr::map_panel::set_dump_enabled;
using gsr::map_panel::snapshot_generation;
using gsr::map_panel::Marker;
// The top-screen hold, while the game's own map is up (map_panel.h explains
// why the field cannot simply be revealed underneath). runner_main.cpp's
// golden_sun_present_override() reads hold_top_frame() a few lines after
// calling publish_from_bus(), which is what sets it.
using gsr::map_panel::kHoldOptionKey;
using gsr::map_panel::kHoldSwitchLabel;
using gsr::map_panel::kHoldSwitchCaption;
using gsr::map_panel::hold_top_frame;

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

inline Marker project_world(const std::uint8_t* ewram, std::size_t ewram_bytes) {
    Marker out;
    if (ewram == nullptr || ewram_bytes < kWorldPosY + 2u) return out;
    auto u16 = [&](std::size_t at) {
        return int(unsigned(ewram[at]) | (unsigned(ewram[at + 1]) << 8));
    };
    if (unsigned(u16(tbs_flat_map::kMapNumber)) != tbs_flat_map::kWorldMapNumber)
        return out;
    const int wx = u16(kWorldPosX), wy = u16(kWorldPosY);
    if (wx == 0 && wy == 0) return out;
    out.x = int((double(wx - kWorldOriginX) / kWorldToMapX) + 0.5);
    out.y = int((double(wy - kWorldOriginY) / kWorldToMapY) + 0.5);
    out.valid = out.x >= 0 && out.y >= 0 && out.x < kMapW && out.y < kMapH;
    return out;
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

// What rests on the panel: the active party, read through the tables both
// runners already install (shared_game/party_status.h -- no new address).
// Re-read once per presented frame, on the emulation thread, and composed
// there too, so the Android reader never sees half of it. A read that fails
// leaves every number -1 and the composer draws its placeholder.
inline const gsr::map_panel::Resting* tbs_resting(bool running, unsigned map_number) {
    gsr::portrait::install(kPortraitGame);
    static gsr::map_panel::Resting resting;
    gsr::party_status::read(&resting, running);
    // The status strip: the save-header builder (play time) and the file
    // picker's area-text load (place names), the two places the game's own
    // Continue screen takes them from (shared_game/panel_chrome.h).
    static const gsr::panel_chrome::Game chrome{GS_ROM(0x0801F818u), GS_ROM(0x08020244u) + 0x1F0u};
    gsr::panel_chrome::install(chrome);
    if (gba::GbaBus* bus = gbarecomp::active_bus(); bus != nullptr && resting.members > 0)
        gsr::panel_chrome::read(*bus, &resting, map_number);
    return &resting;
}

// One frame's panel, straight from the running machine. Called once per
// presented frame from golden_sun_present_override() in runner_main.cpp, which
// is the seam that runs whatever renderer is in use; it needs no screen of its
// own to be on.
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
inline bool tbs_pregame_field_menu_open(gba::GbaBus* bus, unsigned map) {
    if (bus == nullptr || map < tbs_flat_map::kFirstPlayableMap) return false;
    static const std::uint32_t slot = gs::ram(0x03001EBCu), work = gs::ram(0x03001F2Cu);
    if ((slot >> 24) != 3u || (slot & 0x7FFFu) > 0x8000u - 4u) return false;
    if ((work >> 24) != 3u || (work & 0x7FFFu) > 0x8000u - 4u) return false;
    const auto word = [bus](std::uint32_t at) {
        const std::uint8_t* p = bus->iwram_ptr() + (at & 0x7FFFu);
        return p[0] | (p[1] << 8) | (p[2] << 16) | (std::uint32_t(p[3]) << 24);
    };
    const std::uint32_t ctx = word(slot);
    if (ctx < 0x02000000u || ctx + 0x177u > 0x02040000u) return false;
    const std::uint8_t* f = bus->ewram_ptr() + (ctx - 0x02000000u);
    if (f[0x172u] == 1u || f[0x176u] == 1u) return true;
    return word(work) != 0u && gsr::read_flag(bus->ewram_ptr(), 0x152u) &&
           gsr::read_flag(bus->ewram_ptr(), 0x166u);
}
// Battle: the heap slot [0x03001F00] (battle_speed.h kBattleHeapSlot),
// non-zero only during battles and their blank fade frames.
inline bool tbs_pregame_battle_active(gba::GbaBus* bus) {
    if (bus == nullptr || bus->iwram_ptr() == nullptr) return false;
    static const std::uint32_t slot = gs::ram(0x03001F00u);
    if ((slot >> 24) != 3u || (slot & 0x7FFFu) > 0x8000u - 4u) return false;
    const std::uint8_t* iw = bus->iwram_ptr() + (slot & 0x7FFFu);
    return (iw[0] | iw[1] | iw[2] | iw[3]) != 0u;
}
// A shop: the menu workspace [0x03001F2C] (runner_ram_code.cpp's Djinn and
// field-item hooks read it) is set from the keeper's greeting to the
// farewell, and null on the field, in the main menu and in battle; the Item,
// Djinn and Save screens set it too, but the menu bytes claim those first
// (thor/notes/2026-12-08-shop-bottom.md). German moves the slot.
inline bool tbs_pregame_shop_open(gba::GbaBus* bus, unsigned map) {
    if (bus == nullptr || map < tbs_flat_map::kFirstPlayableMap) return false;
    static const std::uint32_t field = gs::ram(0x03001EBCu), work = gs::ram(0x03001F2Cu);
    const auto word = [bus](std::uint32_t at) -> std::uint32_t {
        if ((at >> 24) != 3u || (at & 0x7FFFu) > 0x8000u - 4u) return 0u;
        const std::uint8_t* p = bus->iwram_ptr() + (at & 0x7FFFu);
        return p[0] | (p[1] << 8) | (p[2] << 16) | (std::uint32_t(p[3]) << 24);
    };
    const std::uint32_t ctx = word(field);
    if (ctx < 0x02000000u || ctx + 0x177u > 0x02040000u) return false;   // null in battle
    const std::uint8_t* f = bus->ewram_ptr() + (ctx - 0x02000000u);
    return word(work) != 0u && f[0x172u] == 0u && f[0x176u] == 0u;
}
// The Pause menu's cursor: a byte of the field context, +0x6D30 (The Lost
// Age +0x8A70), 0..2 as Down moves it; read only while the Pause byte +0x176
// is set (thor/notes/2026-12-09-menu-touch.md). German moves the slot.
inline int tbs_pregame_pause_cursor(gba::GbaBus* bus) {
    if (bus == nullptr) return -1;
    static const std::uint32_t slot = gs::ram(0x03001EBCu);
    if ((slot >> 24) != 3u || (slot & 0x7FFFu) > 0x8000u - 4u) return -1;
    const std::uint8_t* iw = bus->iwram_ptr() + (slot & 0x7FFFu);
    const std::uint32_t ctx = iw[0] | (iw[1] << 8) | (iw[2] << 16) | (std::uint32_t(iw[3]) << 24);
    if (ctx < 0x02000000u || ctx + 0x6D31u > 0x02040000u) return -1;
    const std::uint8_t* f = bus->ewram_ptr() + (ctx - 0x02000000u);
    return f[0x176u] == 1u ? int(f[0x6D30u]) : -1;
}
// Tap-to-use (shared_game/member_use.h): the menu lists its walk goes
// through (runner_ram_code.cpp's list sites), and the item command grid's
// item word +0x178 and owner +0x21A in the menu workspace [0x03001F2C], as
// its builder 0x080A448C reads them; the equip index is the record's byte
// +0x128.
inline bool tbs_pregame_use_sites(gsr::member_use::Sites* out) {
    static const gsr::member_use::Sites s{GS_ROM(0x080A3762u), GS_ROM(0x080A624Au),
                                          GS_ROM(0x080A5962u), GS_ROM(0x080A6ED6u),
                                          GS_ROM(0x080A4350u), gs::ram(0x03001F2Cu), 0x178u, 0x21Au,
                                          0x128u, false, GS_ROM(0x080A7BC4u)};
    *out = s;
    return true;
}
inline const gsr::pregame::Game kPregame{0, 0, &tbs_pregame_paint_overlays,
                                         &tbs_pregame_menu_context_slot, &kPregameNewGame,
                                         &tbs_pregame_field_menu_open, &tbs_pregame_battle_active,
                                         &tbs_pregame_shop_open, &tbs_pregame_save_list,
                                         &tbs_pregame_pause_cursor, &tbs_pregame_qol_list,
                                         &tbs_pregame_use_sites};

// The VBlank boundary (runner_main.cpp gpu_field_capture_hook), before the
// card decides whether to stand down (pregame_panel.h at_capture).
inline void at_capture() {
    gba::GbaBus* bus = gbarecomp::active_bus();
    if (bus == nullptr || bus->ewram_ptr() == nullptr) return;
    gsr::pregame::at_capture(kPregame, bus, gbarecomp::active_ppu(),
                             gsr::map_panel::reg(bus->ewram_ptr(), tbs_flat_map::kMapNumber));
}

inline void publish_from_bus() {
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
    const unsigned map_number = gsr::map_panel::reg(ewram, tbs_flat_map::kMapNumber);
    const gsr::map_panel::PreGameView* pregame =
        gsr::pregame::update(kPregame, bus, gbarecomp::active_ppu(), map_number);

    // The map itself comes out of the CARTRIDGE, so it is there on every
    // screen -- a dungeon, a shop, a battle -- and on the first frame after a
    // cold boot, before the player has ever opened the map. A bottom screen
    // that is blank until you press a button is not a second screen; it is a
    // popup.
    const bool on_map =
        tbs_flat_map::is_map_screen(io, 0x400u, ewram, kEwramBytes);
    // Set here rather than at the end, because what follows can still return
    // early (an unreadable asset) and the top screen must not be held on the
    // strength of a frame the panel gave up on.
    gsr::map_panel::set_hold_top(on_map && gsr::map_panel::hold_enabled());

    // The party, and the item list a tap on one of its rows opens
    // (shared_game/party_items.h). Here, before the map can return early,
    // because every tap is taken or dropped there once a frame. A file is
    // loaded: the map number is 0 until one is (party_status.h says more), and
    // not while the title menu's screens are up, whatever the number says:
    // mid-Copy it reads 2, the chosen file's own map (pregame_panel.h).
    const gsr::map_panel::Resting* resting =
        tbs_resting(map_number >= tbs_flat_map::kFirstPlayableMap && !gsr::pregame::in_menu(),
                    map_number);
    const gsr::map_panel::Items* items =
        gsr::party_items::update(!on_map && pregame == nullptr, resting);

    std::uint32_t generation = 0;
    const std::vector<std::uint8_t>& rows =
        tbs_flat_map::map_rows(rom, bus->rom_size(), &generation);
    if (say) GSR_PANEL_LOG("on_map=%d rows=%zu rom=%zu", int(on_map),
                           rows.size(), bus->rom_size());
    // The resting panel does not need the map, so an unreadable asset costs
    // the map and not the bottom screen.
    if (rows.empty() && on_map) return;

    // The colours come out of the cartridge with the picture, for the same
    // reason The Lost Age's do: the live BG palette holds the map's colours
    // only while the map is on screen, so reading it would leave the panel
    // miscoloured until the player had visited the map once
    // (thor/notes/2026-11-29-map-palette.md). The live palette stays as the
    // fallback for a revision whose asset is shaped differently -- worse
    // colours beat no map.
    const std::vector<std::uint16_t>& rom_palette =
        tbs_flat_map::map_palette(rom, bus->rom_size());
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
    // the last position we knew. Holding is deliberate: inside a town, a
    // dungeon or a battle the party is still somewhere on Weyard, and that
    // somewhere is exactly the town you walked into. It is held, never
    // invented -- before the first world-map frame of a session there is no
    // position and nothing is drawn.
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

    gsr::map_panel::View view;
    view.rows = rows.data();
    view.row_stride = tbs_flat_map::kRowBytes;
    view.width = kMapW;
    view.height = kMapH;
    view.palette = palette;
    view.palette_entries = 256u;
    view.scale = kScale;
    // The console's window IS the whole map here: BG1 does not scroll and its
    // tilemap covers the picture exactly. So the composer draws no rectangle,
    // and this says why rather than leaving the defaults to imply it.
    view.view_x = 0;
    view.view_y = 0;
    view.view_w = kMapW;
    view.view_h = kMapH;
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

}  // namespace tbs_map_panel
