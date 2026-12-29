#pragma once

// The bottom-screen map panel, composed host-side. One composer, both games.
//
// Step 1 of work/notes/2026-11-27-map-panel-design.md: prove the map
// extraction, palette conversion and viewport maths on the desktop, before
// any of it has to work on the Thor. The panel itself is always published;
// the optional PNG dump of it is off unless asked for, by GSR_MAP_PANEL (a
// directory) or by F1 > Game > "Save bottom panel frames" -- see Dump below.
//
// The point of the feature, and why it is worth doing at all: the console only
// ever shows its own 240x160 window. The Lost Age's flat world map is 512x384
// and the game scrolls it by rewriting BG1's tile graphics, so video memory
// never holds more than that window -- a second screen can show the WHOLE map
// at once, which the GBA physically cannot. The Broken Seal's map is 240x160
// and the console does show all of it, so there what the panel adds is that it
// shows the map on EVERY screen, with the party on it, instead of only while
// the map screen is up. Either way the bottom screen is never blank.
//
// Nothing here knows either game's dimensions. The map's size, its row stride,
// the palette, the integer scale and the console's own window all arrive in a
// View, and the published snapshot is sized from them. That is what lets one
// composer serve two maps that are not the same size, and it is why the
// panel's size is a runtime value rather than a constant (see panel_width()).
//
// Panel geometry: the snapshot is the map and NOTHING else -- the map at an
// integer scale, no padding. It used to be padded out to the Thor's full
// 1240x1080 and centred there, which baked a black border into the picture and
// then had the Android side letterbox that again inside a caption's leftovers;
// the map ended up a good deal smaller than the screen it had to itself.
//
// Letting the panel scale the bare map to its own screen is better in every
// direction: fewer pixels composed and pushed through JNI, the dumped PNG
// stays a clean integer scale (which is what the panel-diffing workflow in
// 2026-11-29-map-palette.md wants), and the map fills the width.
//
// It cannot fill BOTH axes. The Lost Age's map is 4:3 and the bottom screen is
// 1240x1080, which is 1.148:1, so a uniform scale is limited by width:
// 1240/512 = 2.42, giving 1240x930 and 75 px of background above and below.
// The alternatives are to stretch (wrong aspect) or crop (losing map), and
// neither is worth 75 px.
//
// Integer scale and nearest sampling here; the final scale to the screen is
// the panel's, also unfiltered, so the map stays blocky rather than blurred.

#include <algorithm>
#include <cmath>
#include <array>
#include <atomic>
#include <cstring>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <system_error>
#if defined(__ANDROID__)
#include <android/log.h>
#define GSR_PANEL_LOG(...) __android_log_print(ANDROID_LOG_INFO, "GSR_THOR_PANEL", __VA_ARGS__)
#else
#define GSR_PANEL_LOG(...) ((void)0)
#endif
#include <string>
#include <vector>

#include "env_flag.h"            // gbarecomp::env_flag
#include "gba_bus.h"             // video memory, for the hold's own render
#include "gba_ppu.h"             // the console's latched picture, for the hold
#include "game_options.h"         // the PNG dump switch, game_options.ini
#include "host_overlay.h"        // overlay_glyph: the engine's 5x7 font
#include "portrait.h"             // the party's faces, from the player's ROM
#include "runtime_bus_bridge.h"   // write_png

namespace gsr::map_panel {

#if defined(__ANDROID__) && defined(GSR_MAP_PANEL_JNI)
inline void register_bridge();
#endif

// ---------------------------------------------------------------------------
// The optional PNG dump of what the panel is showing. It was reachable only
// through GSR_MAP_PANEL, and an Android app launched from the home screen can
// never be given an environment variable, so on the one device this feature
// exists for it could not be turned on at all. It is now also a switch on
// F1's Game page, persisted in game_options.ini like the rest of that page.
//
// GSR_MAP_PANEL keeps precedence and keeps its old meaning -- a directory,
// and setting it turns dumping on -- so a scripted desktop run is unaffected
// by whatever the menu last said. Without it, frames go to logs/, the house
// convention for everything else a session writes (F12 rewind, the VRAM
// traces), and the switch decides.
inline constexpr const char* kDumpOptionKey = "MapPanelFrames";
inline constexpr const char* kDumpSwitchLabel = "Save bottom panel frames";
inline constexpr const char* kDumpSwitchCaption =
    "Writes what the bottom screen is showing to a PNG in logs/, a few times "
    "a second. For looking into panel problems; it fills the folder quickly.";

struct Dump {
    std::string dir = "logs";
    bool env_locked = false;   // GSR_MAP_PANEL set: the menu cannot change it
    bool enabled = false;
};
inline Dump& dump() {
    static Dump d = [] {
        Dump out;
        const char* env = std::getenv("GSR_MAP_PANEL");
        if (env != nullptr && env[0] != '\0') {
            out.dir = env;
            out.env_locked = true;
            out.enabled = true;
        }
        return out;
    }();
    return d;
}
// The switch's current position. Ignored while GSR_MAP_PANEL is set.
inline void set_dump_enabled(bool on) {
    Dump& d = dump();
    if (!d.env_locked) d.enabled = on;
}

// ---------------------------------------------------------------------------
// Is the bottom screen actually up?
//
// Anything that HIDES part of the top screen because the bottom screen shows
// it may only do so while somebody is showing the bottom screen. On Android
// that is the panel's own poll: ThorPanel asks for the snapshot many times a
// second while its Presentation is on display 1, and stops the moment it is
// not -- another process holding the display during the launcher handoff,
// the activity on the wrong screen, the app in the background. So every ask
// is stamped here and the panel counts as up for half a second after the
// last one.
//
// The desktop has no bottom screen. There it counts as up only while the
// panel is being written out as PNGs (GSR_MAP_PANEL, or F1's switch), which
// is the one way to look at it; an ordinary desktop run hides nothing.
inline std::atomic<long long>& last_poll_ms() {
    static std::atomic<long long> t{-1000000};
    return t;
}
inline long long now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}
inline void note_poll() { last_poll_ms().store(now_ms()); }
inline bool panel_up() {
#if defined(__ANDROID__)
    return now_ms() - last_poll_ms().load() < 500;
#else
    return dump().enabled;
#endif
}

// ---------------------------------------------------------------------------
// Holding the top screen while the game's own map is up.
//
// The bottom screen rests on party status and the map is summoned with R --
// the same button the game itself uses, so the game keeps handling its own
// input (the one exception: R while the map is up reaches the game as B, its
// own close; panel_touch.h close_map_with_r). What that leaves
// is the top screen, and the plan for it did not survive measurement:
// suppressing the game's map overlay does NOT reveal the field underneath.
// There is nothing underneath. The game leaves mode 2, turns BG2/BG3 off in
// DISPCNT and builds a mode-0 screen out of BG1 alone, so hiding BG1 leaves
// 38 400 of 38 400 pixels of backdrop in both games, and the field's own
// video memory is overwritten by the map's tiles besides (2-3% of the field's
// tilemap region survives, against 76% between two genuine field scenes).
// thor/notes/2026-12-01-status-panel.md has both measurements.
//
// So the top screen keeps the LAST FIELD PICTURE instead, held for as long as
// the map is up. That is not a new mechanism: each game's present hook already
// re-shows the previous picture for a torn battle-spell frame, and The Lost
// Age already does exactly this for Retreat, whose Psynergy opens the game's
// own native map screen -- "the native map runs unseen: show the last world
// view again" (tla.h). This is a third condition on the same path.
//
// What it costs is animation, not the picture: water, NPC walk cycles and the
// party's idle bob stop until the map closes. The player cannot walk during
// that time anyway, because the d-pad is steering the game's map cursor.
//
// An F1 > Game switch, so it can be felt both ways in one sitting. On by
// default: it is the chosen design, not an experiment.
inline constexpr const char* kHoldOptionKey = "MapHoldsTopScreen";
inline constexpr const char* kHoldSwitchLabel = "Keep the field on the top screen";
inline constexpr const char* kHoldSwitchCaption =
    "While the game's own map is open, the top screen keeps showing the last "
    "picture of the field instead of the map, and the map goes to the bottom "
    "screen. The field stops animating until the map closes. Off: the game's "
    "map covers the top screen as it always has.";

// Set once per presented frame by each game's publish_from_bus(), read a few
// lines later by that game's present hook. **Cleared first, and only a
// positive map detection turns it back on**, so a frame that cannot read the
// bus at all releases the hold rather than wedging the top screen on one
// picture -- which is the worse failure of the two by a wide margin.
inline bool& hold_top_state() { static bool v = false; return v; }
inline void set_hold_top(bool on) { hold_top_state() = on; }

// One line per transition and nothing in between, in the shape of the three
// diagnostics the layer work kept (2026-11-29-layers-settings.md): a stuck
// hold is the failure that matters here, and this is the line that would
// show it on the device, where nothing else can.
//
// It is reported from the READ and not from set_hold_top, because the setter
// is called twice a frame by design -- released first, then put back only if
// the map is up -- so logging there reports the clear as a transition and
// prints two lines a frame while the map is open. What the hook acted on is
// the value at the read, and this is read exactly once per presented frame.
// ---------------------------------------------------------------------------
// The kept picture of the field, which is what the hold actually shows.
//
// Finding the right source for it cost two wrong cuts, both worth writing
// down because each looked obviously correct.
//
// **Not the frame history.** In a launcher session the graphics card draws
// every frame, so nothing is copied back and the ring records no picture at
// all (`record(nullptr, ...)`). The one frame it does record around the
// transition is the field renderer's own REFUSAL -- the map screen is not a
// field scene, so `tla_gpu_field_present` reports "nothing was captured this
// frame" and paints a flat frame -- so a hold built on the ring re-showed
// that flat frame for as long as the map was open. Measured: a black top
// screen, 340 390 of 345 600 pixels, frozen and perfectly faithful.
//
// **Nor the present override's own buffer.** `rgb` is an OUTPUT the override
// is expected to fill, not the picture: the engine pre-fills it only while
// `native_raster_enabled()`, which `GSR_GPU_FIELD_ONLY` switches off for
// every launcher session. Measured on the same frame: `rgb` read back a mean
// of **0** while the console's own latch read **140**.
//
// **The console's latched framebuffer is the picture**, and it is there in
// both rendering modes -- 140 with the card drawing, 122 without -- because
// the per-scanline rasteriser keeps building it either way (which is also
// what makes it scanline-accurate; see thor/README.md's affine fix). So the
// hold keeps a copy of that and costs no GPU readback whatsoever: one 115 KB
// memcpy, every tenth frame, and only while the party is on the WORLD MAP,
// the one place R opens the map. A town, a dungeon and a battle pay nothing.
//
// A kept picture up to a sixth of a second old is not visibly stale: the
// field has already stopped animating by the time the map screen appears
// (measured: four consecutive presents byte-identical across the press).
struct TopKeep {
    std::vector<std::uint8_t> rgb;
    int width = 0, height = 0;
    bool wanted = false;        // the party is somewhere R can open the map
    // Why copies were refused, for hold_ready()'s one line.
    unsigned due = 0, no_latch = 0, bad_size = 0, blank = 0, kept = 0;
    unsigned whole = 0;         // drawn by render(), rows not recorded
    unsigned edge = 0;          // refused: an edge row black (R's close-in)
};
inline TopKeep& top_keep() { static TopKeep k; return k; }

// Each game's publish_from_bus() says whether a picture is worth keeping at
// all: on the world map, off the map screen, with the switch on.
inline void set_keep_wanted(bool on) { top_keep().wanted = on; }

// True on the frames a copy-back should be asked for.
inline bool keep_top_due() {
    if (!top_keep().wanted) return false;
    static unsigned long long frames = 0;
    return (frames++ % 10ull) == 0ull;
}

// Keep the console's own picture of this frame. Called from each game's
// publish_from_bus(), which already runs once per presented frame and
// already knows whether the map screen is up.
inline void remember_top_from_console() {
    if (!keep_top_due()) return;
    TopKeep& k = top_keep();
    ++k.due;
    const gba::GbaPpu* ppu = gbarecomp::active_ppu();
    if (ppu == nullptr) { ++k.no_latch; return; }
    const int w = int(ppu->render_width()), h = int(ppu->render_height());
    const std::size_t bytes = ppu->render_bytes();
    if (w <= 0 || h <= 0 || bytes != std::size_t(w) * h * 3u) { ++k.bad_size; return; }
    const std::uint8_t* fb = ppu->has_latched_framebuffer() ? ppu->latched_framebuffer() : nullptr;
    const auto blank = [bytes](const std::uint8_t* p) {
        unsigned long long sum = 0;
        for (std::size_t i = 0; i < bytes; ++i) sum += p[i];
        return sum == 0;
    };
    // On the Thor the card draws the field and the console's rasteriser is
    // off (a host renderer disables native_raster_enabled()), so the latch is
    // never drawn: measured 31 of 31 copies blank. Then draw the console's
    // picture of this frame from video memory here -- one CPU frame every
    // tenth frame, on the world map only. render() is const.
    static std::vector<std::uint8_t> drawn;
    // GSR_KEEP_RENDER=1 (research): take this path on the desktop too.
    static const bool force_render = gbarecomp::env_flag("GSR_KEEP_RENDER");
    // Also while the card draws on the desktop: the console stops rastering
    // then, so the latch keeps whatever it last drew (a savestate's, a
    // close-in's) -- measured: the held top 71 of 160 rows black, TBS file 9.
    if (fb == nullptr || blank(fb) || !ppu->native_raster_enabled() || force_render) {
        gba::GbaBus* bus = gbarecomp::active_bus();
        if (bus == nullptr) { ++k.no_latch; return; }
        drawn.resize(bytes);
        // Row by row, from the registers each row was drawn with: the world
        // map changes them mid-frame, and render()'s end-of-frame snapshot
        // drew its lower half as noise on the Thor ("cut in half"; 32 544 of
        // 38 400 px differed from the latch, TBS file 9). The VBlank capture
        // the card draws from has every row (at present time the live rows
        // are not all recorded: render_current_lines refused 16 of 16).
        // render() only when neither has the rows.
        bool rows = ppu->has_latched_native_scene_state();
        for (int y = 0; rows && y < 160; ++y)   // the console's rows
            rows = ppu->latched_native_line_io_valid()[y] && ppu->latched_native_affine_line_ref_valid()[y];
        if (rows && !ppu->view_expanded()) {
            ppu->render_captured_scene(drawn.data(), ppu->latched_native_line_io(),
                                       ppu->latched_native_affine_line_refs(), ppu->latched_native_vram(),
                                       ppu->latched_native_oam(), ppu->latched_native_pal());
        } else if (!ppu->render_current_lines(drawn.data(), bus->vram_ptr(), bus->oam_ptr(), bus->pal_ptr())) {
            ++k.whole;
            ppu->render(drawn.data(), bus->io().read16(0x000), bus->io().raw(), bus->vram_ptr(),
                        bus->oam_ptr(), bus->pal_ptr());
        }
        fb = drawn.data();
    }
    // **A blank frame is never kept.** The size matching is not enough on its
    // own: a latch can be flat black -- a fade, or a bare run where it had
    // not been drawn yet (measured: kept_mean=0 on a GSR_GPU_FIELD=0 run) --
    // and keeping one would hand the hold a black picture of exactly the
    // right size, which have_top_keep() would then happily accept. That is
    // the blank top screen this whole feature exists to avoid, so it is
    // refused here rather than guarded against downstream. The previous keep
    // stays, and until there is one the hold simply does not engage.
    if (blank(fb)) { ++k.blank; return; }
    // **Nor a frame of the map's close-in.** R first closes the field in from
    // the top and bottom edges (black rows 27, 53 ... 160 over 6 frames, TBS
    // file 9) and only then shows the map, still on the world map, so a copy
    // due then kept a band: the Thor's top showed rows 54-106 of 160
    // (kept_mean 48; trip note 2026-12-17). The world map never draws a whole
    // black edge row, so one refuses the copy and the last whole field stays.
    const auto black_row = [w, fb](int y) {
        const std::uint8_t* row = fb + std::size_t(y) * std::size_t(w) * 3u;
        for (int i = 0; i < w * 3; ++i)
            if (row[i] != 0) return false;
        return true;
    };
    if (black_row(0) || black_row(h - 1)) { ++k.edge; return; }
    ++k.kept;
    k.rgb.assign(fb, fb + bytes);
    k.width = w;
    k.height = h;
}

// Is there a kept picture of this frame's size? The hold engages only when
// there is, so the failure mode is the game's own map on the top screen --
// what it has always done -- and never a blank one.
inline bool have_top_keep(int width, int height) {
    const TopKeep& k = top_keep();
    return k.width == width && k.height == height &&
           k.rgb.size() == std::size_t(width) * height * 3u;
}

// have_top_keep() for a frame the hold wants. When the hold is on and there is
// no picture of this size, one line per process says why (the device cannot
// be asked any other way).
inline bool hold_ready(int width, int height) {
    if (have_top_keep(width, height)) return true;
    static bool said = false;
    if (!said) {
        said = true;
        const TopKeep& k = top_keep();
        std::fprintf(stderr, "[map-hold] no picture: present %dx%d keep %dx%d due=%u "
                     "no_latch=%u bad_size=%u blank=%u edge=%u kept=%u\n", width, height, k.width,
                     k.height, k.due, k.no_latch, k.bad_size, k.blank, k.edge, k.kept);
        GSR_PANEL_LOG("map-hold no picture: present %dx%d keep %dx%d due=%u no_latch=%u "
                      "bad_size=%u blank=%u edge=%u kept=%u", width, height, k.width, k.height, k.due,
                      k.no_latch, k.bad_size, k.blank, k.edge, k.kept);
    }
    return false;
}

// Show it. False means there was nothing to show and the caller must leave
// the frame alone.
// The kept picture's mean channel value, for the diagnostic below: a real
// field picture is nowhere near 0, and a flat refused frame is.
inline int top_keep_mean() {
    const TopKeep& k = top_keep();
    if (k.rgb.empty()) return -1;
    unsigned long long sum = 0;
    for (std::uint8_t v : k.rgb) sum += v;
    return int(sum / k.rgb.size());
}

inline bool paint_top(std::uint8_t* rgb, int width, int height) {
    if (rgb == nullptr || !have_top_keep(width, height)) return false;
    const TopKeep& k = top_keep();
    std::copy(k.rgb.begin(), k.rgb.end(), rgb);
    return true;
}

inline bool hold_top_frame() {
    static bool said = false;
    const bool on = hold_top_state();
    if (on != said) {
        said = on;
        std::fprintf(stderr, "[map-hold] %s\n",
                     on ? "on: the top screen keeps the field"
                        : "off: the game's own picture again");
        GSR_PANEL_LOG("map-hold %d", int(on));
    }
    return on;
}

// The F1 switch's position. Read at the panel's own ~1 Hz, like the dump
// switch, so the file read stays off the per-frame path.
inline bool& hold_enabled_state() { static bool v = true; return v; }
inline void refresh_hold_enabled() {
    hold_enabled_state() = gbarecomp::game_option_get(kHoldOptionKey, 1) != 0;
}
inline bool hold_enabled() { return hold_enabled_state(); }

// What the bottom screen is showing. The map is summoned, not permanent:
// Resting is where the panel sits, and the game's own map screen is the only
// thing that swaps it. The snapshot keeps the SAME SIZE either way; the one
// exception is the touch Back's taller canvas (back_canvas_height), which
// Java follows by asking nativeSize() each tick.
//
// PreGame is the title screen's PRESS START and the title menu with its save
// lists, mirrored from the console (shared_game/pregame_panel.h); it is shown
// only while the game is on one of those screens.
//
// Items is one party member's item list, opened by a tap on that member's
// row of the resting panel and closed by Back or a tap off the list
// (shared_game/party_items.h). It is the resting panel's, so it is only ever
// up where the resting panel would be.
// Trackers is the Djinn and treasure page (shared_game/tracker_panel.h),
// opened by a tap on the resting panel's Djinn gems or the menu's Trackers
// tile; like Items it is only ever up where the resting panel would be.
// Room is the town or dungeon room the party is in (shared_game/room_panel.h),
// opened by a tap on the resting panel's place name.
enum class Content { Resting, Map, PreGame, Items, Trackers, Room };
// The party panel's room map button: none, "R: MAP" (R opens it) or "MAP".
enum class RoomButton { None, RMap, Map };

constexpr int kViewW = 240, kViewH = 160;      // what the console shows

// The Thor's bottom screen, and the one rule that sizes a panel for it.
//
// The panel is magnified here by a WHOLE number and sampled nearest, because
// this is pixel art; the Android side then does the small remainder, also
// unfiltered. So the scale each game wants is the largest integer whose panel
// still fits the screen, and that is a rule rather than a number:
//
//   The Lost Age     512x384 -> 2 -> 1024x768   (3 would be 1536 wide)
//   The Broken Seal  240x160 -> 5 -> 1200x800   (6 would be 1440 wide)
//
// Both games ask for it here rather than writing their own constant down, so
// the two panels differ only because their maps do.
constexpr int kScreenW = 1240, kScreenH = 1080;

constexpr int panel_scale(int map_w, int map_h) {
    int scale = 1;
    while (map_w * (scale + 1) <= kScreenW && map_h * (scale + 1) <= kScreenH)
        ++scale;
    return scale;
}

// BGR555 -> RGB888 exactly as the graphics card does it (tla_flat_map.h).
inline void unpack(std::uint16_t c, std::uint8_t* out) {
    auto to8 = [](unsigned v) {
        return std::uint8_t((v * 255u + 15u) / 31u);  // round(v * 255 / 31)
    };
    out[0] = to8(c & 31u);
    out[1] = to8((c >> 5) & 31u);
    out[2] = to8((c >> 10) & 31u);
}

// Where the party is, in map pixels. Each game measures its own projection
// from its own world position; see each game's map panel header, and
// thor/notes/2026-11-29-player-marker.md for the method and the one trap
// (the sprite on the map screen is the CURSOR, not the party).
struct Marker {
    bool valid = false;
    int x = 0, y = 0;      // map pixels
};

// ---------------------------------------------------------------------------
// The resting panel's contents: the active party.
//
// A frozen ABI, by the rule in thor/notes/2026-11-27-map-panel-design.md:
// fixed-size arrays of scalars, a generation counter, and **an unavailable
// value stays -1, never invented**. Filled on the emulation thread at the
// guest frame boundary and composed there too, so nothing races.
//
// Names and class names arrive already decoded, because the two games keep
// their text in different blocks behind different revision mappings
// (TLA_TEXT(0xB63) and gs::text(0x741) for the classes) and this composer
// knows nothing about either game. An empty name means "not read".
inline constexpr int kPartySlots = 4;    // the four who fight, in party order
inline constexpr int kElements = 4;      // Venus, Mercury, Mars, Jupiter
inline constexpr int kNameChars = 16;

struct RestingMember {
    std::array<char, kNameChars> name{};    // NUL-terminated; empty = unknown
    std::array<char, kNameChars> job{};     // the class name
    std::int32_t level = -1;
    std::int32_t hp = -1, max_hp = -1;
    std::int32_t pp = -1, max_pp = -1;
    // Which character this is, in the games' own canonical order (0 Isaac ..
    // 7 Piers). It is the index the portrait container is keyed by
    // (portrait.h), and -1 where the reader could not name one -- in which
    // case the row keeps its reserved portrait slot and draws no face.
    std::int32_t hero = -1;
};

struct Resting {
    std::int32_t members = -1;              // -1: the party has not been read
    std::array<RestingMember, kPartySlots> party{};
    // Djinn on standby per element, Dark Dawn's corner idiom, summed over the
    // joined party (shared_game/party_status.h). -1 each when not read, and
    // the panel then omits the row rather than drawing four zeroes.
    std::array<std::int32_t, kElements> standby{{-1, -1, -1, -1}};
    // The status strip (shared_game/panel_chrome.h): the current place's
    // name as the game's Continue screen names it, the coins, and the play
    // time in frames. Empty / -1 when not read.
    std::array<char, 2 * kNameChars> location{};
    std::int32_t coins = -1;
    std::int32_t play_frames = -1;
};

// Where compose_resting() puts member row `i` (its filled rectangle), so a
// tap can be hit-tested against exactly what was drawn.
struct RestingRow { int x = 0, y = 0, w = 0, h = 0; };
inline RestingRow resting_row(int pw, int ph, int i) {
    const int unit = std::max(1, pw / 256);
    const int top = 14 * unit;
    const int row_h = (ph - top - 16 * unit) / kPartySlots;
    return RestingRow{3 * unit, top + i * row_h, pw - 6 * unit, row_h - 2 * unit};
}

// ---------------------------------------------------------------------------
// One member's item list (Content::Items), the same frozen-ABI rules as
// Resting: fixed arrays, -1 for anything not read. Filled by
// shared_game/party_items.h from the record's item slots, the cartridge's
// item names and its item icons.
inline constexpr int kItemSlots = 15;     // random_weapons::kItemSlots
inline constexpr int kItemChars = 24;
inline constexpr int kIconSize = 16;

struct ItemRow {
    std::int32_t id = -1;
    std::int32_t count = -1;
    std::int32_t equipped = -1;              // 1 / 0; -1 not read
    std::array<char, kItemChars> name{};     // empty = not decoded
    bool has_icon = false;
    std::array<std::uint32_t, kIconSize * kIconSize> icon{};  // ARGB, alpha 0 = clear
};

// The member's equipment as the game's own "View equipment" shows it (hold R
// on the Item menu's "Whose item?"): four rows, Weapon / Head / Shield /
// Chest, each the equipped item of that type, and the member's level and four
// stats. Filled by party_items.h; -1 / empty for anything not read.
inline constexpr int kEquipSlots = 4;
struct EquipRow {
    std::int32_t id = -1;                    // -1: nothing equipped there (or not read)
    std::array<char, kItemChars> name{};
    bool has_icon = false;
    std::array<std::uint32_t, kIconSize * kIconSize> icon{};
};
struct Equipment {
    std::int32_t read = -1;                  // 1: read; -1: not
    std::array<EquipRow, kEquipSlots> slot{};
    std::int32_t level = -1, attack = -1, defense = -1, agility = -1, luck = -1;
};

// The member's Psynergy as the game's own Psynergy menu lists it outside
// battle, in its order: icon, name, PP cost (party_items.h read_psynergy()).
inline constexpr int kPsySlots = 32;         // radial_psynergy::kAbilitySlots
struct PsyRow {
    std::int32_t id = -1;
    std::int32_t cost = -1;
    std::array<char, kItemChars> name{};
    bool has_icon = false;
    std::array<std::uint32_t, kIconSize * kIconSize> icon{};
};
struct Psynergy {
    std::int32_t rows = -1;                  // -1: not read
    std::array<PsyRow, kPsySlots> row{};
};

// The STATUS tab: our own page of what the game's Status screen shows, read
// from the same record (party_items.h read_status; owner, 2026-12-28: "don't
// show the game's status screen here"). -1 where not read.
struct StatusPage {
    std::int32_t read = -1;                  // 1: read; -1: not
    std::array<char, kNameChars> job{};      // the class name
    std::int32_t level = -1, exp = -1;
    std::int32_t hp = -1, max_hp = -1, pp = -1, max_pp = -1;
    std::int32_t attack = -1, defense = -1, agility = -1, luck = -1;
    // Venus, Mercury, Mars, Jupiter, as the game's screen lists them.
    std::array<std::int32_t, kElements> djinn_set{{-1, -1, -1, -1}}, djinn_owned{{-1, -1, -1, -1}};
    std::array<std::int32_t, kElements> elem_level{{-1, -1, -1, -1}};
    std::array<std::int32_t, kElements> power{{-1, -1, -1, -1}}, resist{{-1, -1, -1, -1}};
};

// The DJINN tab (Thor fork, 2026-12-28; party_items.h read_djinn): the
// member's Djinn in the game's order (Venus, Mercury, Mars, Jupiter, then the
// index), each Set, on Standby or Recovering. A tap opens the Djinni's pick
// (Pick below); the game's own routines do the rest (direct_use.h).
inline constexpr int kDjinnTiles = 32;
struct DjinniTile {
    std::int32_t element = -1, index = -1;
    std::int32_t state = -1;                 // 0 Set, 1 Standby, 2 Recovering; -1 not read
    std::array<char, kItemChars> name{};
};
struct DjinnPage {
    std::int32_t rows = -1;                  // -1: not read
    std::array<DjinniTile, kDjinnTiles> tile{};
};
// Rows a column: eight while two columns hold them all, else sixteen (each
// still as tall as Back on both panels), as the Psynergy tab.
inline int djinn_per_column(int rows) { return rows <= 16 ? 8 : 16; }

// What the member page asks over its list (Thor fork, 2026-12-28): whom an
// item or a heal is for, what a Djinni does (Set or Standby, or Give or Trade
// to a member, with the game's own preview of the class and stats), or which
// of the receiver's Djinn a Trade takes. Filled by party_items.h.
enum class PickKind : std::int32_t { None = 0, Target = 1, Djinni = 2, Trade = 3 };
inline constexpr int kPickMembers = 8, kPreviewLines = 8, kPreviewChars = 48;
struct PickMember {
    std::int32_t hero = -1;
    std::array<char, kNameChars> name{};
    std::int32_t hp = -1, max_hp = -1, pp = -1, max_pp = -1;
    std::int32_t on = 0;                     // 1: the receiver chosen
};
// The DJINN tab's right column: the party's other members, where a Djinni
// dragged from the left is given or traded (Thor fork, 2026-12-28).
struct DjinnTargets {
    std::int32_t members = 0;
    std::array<PickMember, kPickMembers> member{};
};
struct Pick {
    PickKind kind = PickKind::None;
    std::array<char, kPreviewChars> title{};
    std::int32_t members = 0;
    std::array<PickMember, kPickMembers> member{};
    std::int32_t lines = 0;
    std::array<std::array<char, kPreviewChars>, kPreviewLines> line{};
    std::array<char, kNameChars> confirm{};  // the Djinni's action ("SET" ...); empty: none
    std::array<char, kNameChars> alt{};      // a second one beside it (The Lost Age: "TRADE" by GIVE)
    DjinnPage tiles;                         // Trade: the receiver's Djinn
    std::int32_t cursor = -1;                // the controller's highlight: a pick_layout button
};

// The member page's tabs. Items is the default (and the page as it was
// before tabs, below the header). L and R step through them, wrapping.
enum class MemberTab : std::int32_t { Items = 0, Equipment = 1, Psynergy = 2, Djinn = 3, Status = 4 };
inline constexpr int kMemberTabs = 5;
inline constexpr const char* kMemberTabNames[kMemberTabs] = {"ITEMS", "EQUIPMENT", "PSYNERGY", "DJINN", "STATUS"};

struct Items {
    std::int32_t hero = -1;
    std::array<char, kNameChars> name{};
    std::int32_t rows = -1;                  // -1: not read
    std::array<ItemRow, kItemSlots> row{};
    MemberTab tab = MemberTab::Items;
    Equipment equip;
    Psynergy psy;
    StatusPage status;
    // The controller's highlight: a row of the tab's list, -1 none (until
    // the first D-pad or A, as the settings pages; never on a tab whose rows
    // do nothing).
    std::int32_t cursor = -1;
    // The member's place in the party (the game's order) and the party's
    // size, for the name box's "2/3".
    std::int32_t member_at = -1, members = 0;
    // Thor fork (direct use, 2026-12-28): the DJINN tab, the pick over the
    // list, and the last result line ("Herb on Garet: +30 HP"), empty: none.
    DjinnPage djinn;
    DjinnTargets djinn_targets;
    Pick pick;
    std::array<char, 2 * kPreviewChars> result{};
    std::int32_t result_ok = -1;
};

// The item list's geometry, for the composer and the hit-test alike. Two
// columns of eight, filled down the first column and then the second, so
// the game's slot order reads top to bottom.
inline constexpr int kItemColumns = 2, kItemsPerColumn = 8;
struct ItemsLayout {
    int unit = 1;
    int back_x = 0, back_y = 0, back_w = 0, back_h = 0;   // the drawn Back
    int list_x = 0, list_y = 0, list_w = 0, list_h = 0;   // every cell
    int col_w = 0, row_h = 0, gap = 0;
    void cell(int slot, int* x, int* y) const {
        *x = list_x + (slot / kItemsPerColumn) * (col_w + gap);
        *y = list_y + (slot % kItemsPerColumn) * row_h;
    }
    bool in_list(int x, int y) const {
        return x >= list_x && y >= list_y && x < list_x + list_w && y < list_y + list_h;
    }
    bool on_back(int x, int y) const {
        return x >= back_x && y >= back_y && x < back_x + back_w && y < back_y + back_h;
    }
    // The row of `rows` under (x, y), `per_col` to a column of `rh` px, as
    // compose_items / compose_psynergy fill them (each cell col_w wide, its
    // last 2 units the gap below); -1 between or past them.
    int row_at(int x, int y, int rows, int per_col, int rh) const {
        if (!in_list(x, y) || per_col <= 0 || rh <= 0) return -1;
        const int c = (x - list_x) / (col_w + gap), r = (y - list_y) / rh;
        if ((x - list_x) % (col_w + gap) >= col_w || (y - list_y) % rh >= rh - 2 * unit || r >= per_col) return -1;
        const int i = c * per_col + r;
        return i < rows ? i : -1;
    }
};
inline ItemsLayout items_layout(int pw, int ph) {
    ItemsLayout l;
    const int u = l.unit = std::max(1, pw / 256);
    l.back_h = 14 * u;
    l.back_w = 40 * u;
    l.back_x = pw - 3 * u - l.back_w;
    l.back_y = 3 * u;
    l.gap = 2 * u;
    l.list_x = 3 * u;
    l.list_y = l.back_y + l.back_h + 3 * u;
    l.list_w = pw - 6 * u;
    l.col_w = (l.list_w - l.gap) / kItemColumns;
    l.row_h = (ph - 3 * u - l.list_y) / kItemsPerColumn;
    l.list_h = l.row_h * kItemsPerColumn;
    return l;
}

// The member page (owner's layout, 2026-12-28): row 1 the member's name in a
// box as wide as Back leaves it, then Back; row 2 the four tabs sharing the
// width; both rows Back's height, so every box is at least Back's size; then
// the lists, below. A tap on the name goes to the next member, a swipe on it
// to the next (leftward) or the one before (rightward). The touch areas meet
// halfway across the gaps and run to the panel's edges, so no tap in the
// header falls between two controls. One function for the composer and the
// hit-test, so a tap lands on what was drawn.
struct MemberLayout {
    ItemsLayout l;                   // Back as everywhere; the list below the tabs
    int name_x = 0, name_y = 0, name_w = 0, name_h = 0;
    int tab_y = 0, tab_h = 0;
    std::array<int, kMemberTabs> tab_x{}, tab_w{};
    int label_scale = 1;
    // Where row 1's touch ends (halfway down the gap to row 2), where the
    // name's touch ends (halfway across the gap to Back).
    int row1_end = 0, name_end = 0;
    bool on_name(int x, int y) const { return x >= 0 && x < name_end && y >= 0 && y < row1_end; }
    bool on_back(int x, int y) const { return x >= name_end && y >= 0 && y < row1_end; }
    // The tab under (x, y), -1 off row 2 (which runs down to the list).
    int tab_at(int x, int y) const {
        if (y < row1_end || y >= l.list_y || x < 0) return -1;
        for (int i = 0; i < kMemberTabs; ++i) {
            const std::size_t k = std::size_t(i);
            const int end = i + 1 < kMemberTabs ? (tab_x[k] + tab_w[k] + tab_x[k + 1]) / 2 : 1 << 30;
            if (x < end) return i;
        }
        return -1;
    }
};
inline MemberLayout member_layout(int pw, int ph) {
    MemberLayout m;
    m.l = items_layout(pw, ph);
    ItemsLayout& l = m.l;
    const int u = l.unit;
    m.name_x = 3 * u;
    m.name_y = l.back_y;
    m.name_w = l.back_x - 2 * u - m.name_x;
    m.name_h = l.back_h;
    m.tab_y = l.back_y + l.back_h + 2 * u;
    m.tab_h = l.back_h;
    const int tw = (pw - 6 * u - (kMemberTabs - 1) * u) / kMemberTabs;
    for (int i = 0; i < kMemberTabs; ++i) {
        m.tab_x[std::size_t(i)] = 3 * u + i * (tw + u);
        m.tab_w[std::size_t(i)] = tw;
    }
    // The labels as large as the longest leaves room for (scale 3 on both
    // games' panels), one scale for all four.
    int longest = 0;
    for (int i = 0; i < kMemberTabs; ++i) {
        int n = 0;
        while (kMemberTabNames[i][n]) ++n;
        longest = std::max(longest, n);
    }
    m.label_scale = std::max(1, u);   // 8 px cells, the last 3 of the last blank
    while (m.label_scale > 1 && longest * 8 * m.label_scale - 3 * m.label_scale + 4 * u > tw) --m.label_scale;
    m.row1_end = l.back_y + l.back_h + u;
    m.name_end = (m.name_x + m.name_w + l.back_x) / 2;
    // The lists start under the tabs; their rows share what is left.
    l.list_y = m.tab_y + m.tab_h + 2 * u;
    l.row_h = (ph - 3 * u - l.list_y) / kItemsPerColumn;
    l.list_h = l.row_h * kItemsPerColumn;
    return m;
}

// The pick's boxes (Pick; Thor fork, 2026-12-28), for the composer and the
// hit-test alike. Over the list area: a title row; the members (Target: two
// columns; Djinni: a column on the right, beside the preview's lines; Trade:
// the receiver's Djinn as the DJINN tab lays them out); along the bottom
// CANCEL, drawn as Back is, and the action to its left. Every box is at
// least Back's size on both panels (owner's rule, touch-target-min-size).
enum class PickHit : int { None, Member, Tile, Confirm, Cancel, Alt };
struct PickBox {
    int x = 0, y = 0, w = 0, h = 0;
    PickHit hit = PickHit::None;
    int index = -1;                           // the member or the tile
};
struct PickLayout {
    int x = 0, y = 0, w = 0, h = 0;           // the whole pick: the list area
    int title_h = 0;
    int text_x = 0, text_y = 0, text_w = 0, text_h = 0;   // the preview's lines
    int boxes = 0;
    std::array<PickBox, kPickMembers + kDjinnTiles + 2> box{};
    int at(int px, int py) const {
        for (int i = 0; i < boxes; ++i) {
            const PickBox& b = box[std::size_t(i)];
            if (px >= b.x && py >= b.y && px < b.x + b.w && py < b.y + b.h) return i;
        }
        return -1;
    }
};
inline PickLayout pick_layout(int pw, int ph, const Pick& pk) {
    const MemberLayout m = member_layout(pw, ph);
    const ItemsLayout& l = m.l;
    const int u = l.unit;
    PickLayout k;
    k.x = l.list_x; k.y = l.list_y; k.w = l.list_w; k.h = l.list_h;
    k.title_h = l.back_h;
    const auto add = [&](int x, int y, int w, int h, PickHit hit, int index) {
        if (k.boxes < int(k.box.size())) k.box[std::size_t(k.boxes++)] = PickBox{x, y, w, h, hit, index};
    };
    const int by = k.y + k.h - l.back_h - 2 * u;
    const int cancel_w = std::max(l.back_w, 6 * 8 * u + 3 * u);   // "CANCEL" at Back's scale
    const int cancel_x = k.x + k.w - 2 * u - cancel_w;
    const int top = k.y + k.title_h + 2 * u, bottom = by - 2 * u;
    const int ix = k.x + 2 * u, iw = k.w - 4 * u;
    const int n = std::max(0, std::min<int>(pk.members, kPickMembers));
    if (pk.kind == PickKind::Target && n > 0) {
        const int rows = (n + 1) / 2, bw = (iw - 2 * u) / 2;
        const int bh = std::min((bottom - top) / rows - 2 * u, 2 * l.back_h);
        for (int i = 0; i < n; ++i)
            add(ix + (i % 2) * (bw + 2 * u), top + (i / 2) * (bh + 2 * u), bw, bh, PickHit::Member, i);
    } else if (pk.kind == PickKind::Djinni) {
        const int cw = iw * 2 / 5;
        k.text_x = ix; k.text_y = top; k.text_w = iw - cw - 4 * u; k.text_h = bottom - top;
        if (n > 0) {
            const int bh = std::min((bottom - top) / n - 2 * u, 2 * l.back_h);
            for (int i = 0; i < n; ++i) add(ix + iw - cw, top + i * (bh + 2 * u), cw, bh, PickHit::Member, i);
        }
    } else if (pk.kind == PickKind::Trade && pk.tiles.rows > 0) {
        const int t = std::min<int>(pk.tiles.rows, kDjinnTiles), per_col = djinn_per_column(t);
        const int cw = (iw - 2 * u) / 2, rh = (bottom - top) / per_col;
        for (int i = 0; i < t; ++i)
            add(ix + (i / per_col) * (cw + 2 * u), top + (i % per_col) * rh, cw, rh - 2 * u, PickHit::Tile, i);
    }
    // Buttons right to left from Cancel: the action, then the second one.
    int right = cancel_x;
    const auto button = [&](const std::array<char, kNameChars>& label, PickHit hit) {
        if (label[0] == '\0') return;
        int chars = 0;
        while (label[std::size_t(chars)] != '\0') ++chars;
        const int cw = std::max(l.back_w, chars * 8 * u + 6 * u);
        right -= 2 * u + cw;
        add(right, by, cw, l.back_h, hit, -1);
    };
    button(pk.confirm, PickHit::Confirm);
    button(pk.alt, PickHit::Alt);
    add(cancel_x, by, cancel_w, l.back_h, PickHit::Cancel, -1);
    return k;
}

// The result line (Thor fork, 2026-12-28): a bar across the bottom of the
// list, as tall as Back. A tap on it puts it away.
struct ResultLayout {
    int x = 0, y = 0, w = 0, h = 0;
    bool on(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};
inline ResultLayout result_layout(int pw, int ph) {
    const MemberLayout m = member_layout(pw, ph);
    const ItemsLayout& l = m.l;
    return ResultLayout{l.list_x, l.list_y + l.list_h - l.back_h - 2 * l.unit, l.list_w, l.back_h + 2 * l.unit};
}

// The DJINN tab (Thor fork, 2026-12-28): the member's Djinn on the left three
// fifths (one column up to eight, else two), filled down; the other members on the right, one
// box each, where a dragged Djinni is dropped. Every box at least Back's size.
struct DjinnLayout {
    int x = 0, y = 0, col_w = 0, gap = 0, per_col = 8, row_h = 0, rows = 0;
    int mem_x = 0, mem_w = 0, mem_h = 0, members = 0;
    void tile(int i, int* tx, int* ty) const {
        *tx = x + (i / per_col) * (col_w + gap);
        *ty = y + (i % per_col) * row_h;
    }
    int tile_at(int px, int py) const {
        for (int i = 0; i < rows; ++i) {
            int tx = 0, ty = 0;
            tile(i, &tx, &ty);
            if (px >= tx && py >= ty && px < tx + col_w && py < ty + row_h - gap) return i;
        }
        return -1;
    }
    int member_y(int i) const { return y + i * (mem_h + gap); }
    int member_at(int px, int py) const {
        for (int i = 0; i < members; ++i)
            if (px >= mem_x && px < mem_x + mem_w && py >= member_y(i) && py < member_y(i) + mem_h) return i;
        return -1;
    }
};
inline DjinnLayout djinn_layout(int pw, int ph, int rows, int members) {
    const MemberLayout m = member_layout(pw, ph);
    const ItemsLayout& l = m.l;
    const int u = l.unit;
    DjinnLayout d;
    d.x = l.list_x;
    d.y = l.list_y;
    d.gap = 2 * u;
    d.rows = std::max(0, std::min(rows, kDjinnTiles));
    d.per_col = djinn_per_column(d.rows);
    d.row_h = l.list_h / d.per_col;
    const int left = l.list_w * 3 / 5;
    // One column while eight fit, so the names stay large; else two.
    d.col_w = d.rows <= 8 ? left : (left - d.gap) / 2;
    d.mem_x = l.list_x + left + 2 * d.gap;
    d.mem_w = l.list_x + l.list_w - d.mem_x;
    d.members = std::max(0, std::min(members, kPickMembers));
    // Room for the column's label above the boxes (as tall as Back).
    if (d.members > 0)
        d.mem_h = std::min((l.list_h - l.back_h) / d.members - d.gap, 2 * l.back_h);
    return d;
}

// ---------------------------------------------------------------------------
// The Trackers page (Content::Trackers): upstream's Djinn and treasure
// trackers (djinn_tracker.h, treasure_tracker.h) as the panel draws them,
// filled by shared_game/tracker_panel.h from the trackers' own per-frame
// sample. Frozen-ABI rules as Resting: fixed arrays, -1 for not read.
// Idea from GBA-DUO's tracker pages; no code or assets taken.
inline constexpr int kTrackerTabs = 2;
inline constexpr const char* kTrackerTabNames[kTrackerTabs] = {"DJINN", "TREASURE"};
inline constexpr int kTrackerDjinn = 20;        // per element, at most (TLA 18)
inline constexpr int kTrackerPicture = 32;      // a Djinni's field picture, at most
inline constexpr int kTrackerPlaces = 72;       // TBS 44, TLA 61
inline constexpr int kTrackerTreasures = 48;    // in one place (TBS 37)
inline constexpr int kTrackerText = 96;
struct TrackerPicture {
    int width = 0, height = 0;
    std::array<std::uint32_t, kTrackerPicture * kTrackerPicture> pixels{};  // 0xAARRGGBB, 0 clear
};
struct TrackerPlace {
    std::array<char, 2 * kNameChars> name{};
    std::int16_t done = 0, count = 0;
};
struct TrackerTreasure {
    std::array<char, 2 * kNameChars> what{};
    bool got = false;
};
struct Trackers {
    std::int32_t tab = 0;                       // kTrackerTabNames
    // DJINN: every Djinni by element; a found one shows its element's
    // picture (shows: the element whose picture, Random Djinn moves them),
    // the rest a question mark, or dimmed with upstream's "show all".
    std::int32_t per_element = -1, columns = 1;
    std::array<std::uint32_t, kElements> have{};
    std::array<std::int8_t, kElements * kTrackerDjinn> shows{};
    std::array<TrackerPicture, kElements> picture{};
    bool pictures = false, show_all = false;
    std::int32_t picked = -1;                   // the slot tapped: its name and place below
    std::array<char, kTrackerText> picked_name{}, picked_where{};
    // TREASURE: the places, a page of them at a time, and the chosen one's
    // treasures (here, the party's place, until another is tapped).
    std::int32_t places = -1, here = -1, chosen = -1, page = 0;
    std::int32_t total = 0, total_done = 0;
    bool chests_only = false;
    std::array<TrackerPlace, kTrackerPlaces> place{};
    std::int32_t treasures = 0;
    std::array<TrackerTreasure, kTrackerTreasures> treasure{};
};

// The room map (Content::Room): room_panel.h's picture of the whole room at
// 1x, the whole number it is drawn at, the window of it the page shows (a
// room bigger than the page, or zoomed, shows the part around the leader),
// and the leader on it. The picture belongs to room_panel.h and lives until
// its next render.
struct Room {
    const std::uint8_t* rgb = nullptr;      // w x h RGB888, room pixels
    int w = 0, h = 0;
    int scale = 1;                          // page pixels per room pixel
    int vx = 0, vy = 0;                     // the window's origin, page pixels into the scaled room
    bool marker = false;
    int mx = 0, my = 0;                     // the leader's feet, room pixels
    std::array<char, 2 * kNameChars + 1> name{};
};

// ---------------------------------------------------------------------------
// Our own battle menu (Thor fork, 2026-12-28; shared_game/battle_menu.h,
// thor/notes/2026-12-28-battle-menu.md; ideas from the unmerged upstream PR
// Shmargus/GSRecomp#52, no code). The game decides everything: this page
// shows the step the game's battle menu is on -- the Fight row, a hero's
// commands, a picker, the target pick -- with the entries the game holds for
// it, read by id, and every tap goes back to the game as its own buttons
// (battle_menu.h). The owner's layout (2026-12-28): a header (whose turn,
// the step, Back), the step's buttons or rows in the middle, every fighting
// hero as a card along the foot. While a round plays out the middle shows
// the game's own interface, mirrored (its messages), as before.
enum class BattleStep : std::int32_t {
    Wait = 0, Fight, Commands, Psynergy, Djinn, Summon, Item, Target, Status
};
inline constexpr int kBattleEntries = 32, kBattleHeroes = 4, kBattlePerPage = 12;
inline constexpr int kBattleIcon = 24;        // the game's command icons; item/Psynergy icons are 16
// Controller highlight on a hero card (allies' target pick, Status): this + card.
inline constexpr int kBattleCardFocus = 100;
struct BattleEntry {
    std::int32_t id = -1;                    // the game's id for it (icon, ability, item word, Djinni, unit)
    std::array<char, kItemChars> name{};
    std::int32_t icon_size = 0;              // 0 none, 16 or kBattleIcon
    std::array<std::uint32_t, kBattleIcon * kBattleIcon> icon{};   // ARGB, alpha 0 = clear
    std::array<char, 12> value{};            // "4 PP", "x3", "SET", ...
    std::int32_t element = -1;               // Djinn: the gem's element
    std::array<std::int8_t, kElements> need{{0, 0, 0, 0}};   // Summon: Djinn on standby it takes
    std::int32_t dim = 0;                    // 1: the game's own rule says it cannot be used now
    std::int32_t on = 0;                     // Target: under the game's marker (whole side: every one)
};
struct BattleHero {
    std::int32_t hero = -1;
    std::array<char, kNameChars> name{};
    std::int32_t hp = -1, max_hp = -1, pp = -1, max_pp = -1;
    std::int32_t entry = -1;                 // the allies' target pick: its entry there; -1 none
    std::int32_t on = 0;                     // ... under the game's marker
};
struct Battle {
    BattleStep step = BattleStep::Wait;
    std::int32_t hero = -1;                  // whose turn; -1 none (the Fight row, a round)
    std::array<char, 2 * kItemChars> title{};
    std::int32_t entries = 0;
    std::array<BattleEntry, kBattleEntries> entry{};
    std::int32_t page = 0;                   // the list's page shown (kBattlePerPage a page)
    std::int32_t highlight = -1;             // the controller's: an entry, kBattleCardFocus + card, -1 none
    std::int32_t heroes = 0;
    std::array<BattleHero, kBattleHeroes> card{};
    std::int32_t allies = 0;                 // Target: the cards are the targets
    std::int32_t back = 0;                   // Back drawn: B does something here
    std::int32_t status_hero = -1;           // Status: whose page
    StatusPage status;
    // Wait: the game's interface below its HP box (the HP box is the cards),
    // 240x160 RGB, rows kBattleMirrorTop..159 shown.
    const std::uint8_t* mirror = nullptr;
    // A list whose pick the game refused: the same mirror, of which the
    // game's description window (rows kBattleRefusalTop.., where the game
    // writes why) is drawn over the cards.
    const std::uint8_t* refusal = nullptr;
    std::uint32_t hash = 0;                  // of what is drawn; recompose on change
};
inline constexpr int kBattleMirrorTop = 28;
inline constexpr int kBattleRefusalTop = 40, kBattleRefusalRows = 32;

// One geometry for the composer and the hit-test: the tabs on Back's row,
// each one as wide as the widest label needs and never narrower than Back
// (the owner's floor for a tap target, 2026-12-28), then the tab's own grid
// or lists. A tab's touch area runs from the panel's top to the list, from
// the panel's left edge (first tab), meeting its neighbour halfway across the
// gap, and halfway into the gap before the count (last tab): never onto Back.
struct TrackersLayout {
    ItemsLayout l;
    int label_scale = 1;
    std::array<int, kTrackerTabs> tab_x{}, tab_w{};
    int tab_y = 0, tab_h = 0;
    int tab_gap = 0, count_x = 0;           // between the tabs; the count beside them
    // DJINN
    int cell = 0, grid_x = 0, head_h = 0, head_scale = 1, rows = 1, section_h = 0;
    int detail_y = 0, detail_scale = 1;
    // TREASURE
    int text_scale = 1, place_row_h = 0, place_w = 0, per_page = 1;
    int arrows_y = 0, arrows_h = 0;
    int list2_x = 0, list2_w = 0, treasure_row_h = 0;
    int tab_at(int x, int y) const {
        if (y < 0 || y >= l.list_y || x < 0) return -1;
        for (int i = 0; i < kTrackerTabs; ++i) {
            const std::size_t k = std::size_t(i);
            const int end = i + 1 < kTrackerTabs ? (tab_x[k] + tab_w[k] + tab_x[k + 1]) / 2
                                                 : (tab_x[k] + tab_w[k] + count_x) / 2;
            if (x < end) return i;
        }
        return -1;
    }
    int section_y(int e) const { return l.list_y + e * section_h; }
    // The Djinni slot under (x, y), -1 off the cells.
    int djinni_at(int x, int y, int per_element, int columns) const {
        if (per_element <= 0 || columns <= 0 || cell <= 0) return -1;
        for (int e = 0; e < kElements; ++e) {
            const int top = section_y(e) + head_h;
            if (y < top || y >= top + rows * cell || x < grid_x || x >= grid_x + columns * cell) continue;
            const int i = (y - top) / cell * columns + (x - grid_x) / cell;
            return i < per_element ? e * per_element + i : -1;
        }
        return -1;
    }
    // The place row under (x, y) on `page`, -1 off them.
    int place_at(int x, int y, int page, int places) const {
        if (x < l.list_x || x >= l.list_x + place_w || y < l.list_y || place_row_h <= 0) return -1;
        const int r = (y - l.list_y) / place_row_h;
        if (r >= per_page) return -1;
        const int i = page * per_page + r;
        return i < places ? i : -1;
    }
    // The page arrows under the places: -1 back, +1 on, 0 neither.
    int arrow_at(int x, int y) const {
        if (y < arrows_y || y >= arrows_y + arrows_h || x < l.list_x || x >= l.list_x + place_w) return 0;
        return x < l.list_x + place_w / 2 ? -1 : 1;
    }
};
inline TrackersLayout trackers_layout(int pw, int ph, int per_element, int columns) {
    TrackersLayout t;
    t.l = items_layout(pw, ph);
    const ItemsLayout& l = t.l;
    const int u = l.unit;
    t.label_scale = std::max(1, 3 * u / 4);
    t.tab_y = l.back_y;
    t.tab_h = l.back_h;
    t.tab_gap = u;
    int w = l.back_w;
    for (int i = 0; i < kTrackerTabs; ++i) {
        int n = 0;
        while (kTrackerTabNames[i][n]) ++n;
        w = std::max(w, n * 8 * t.label_scale - 3 * t.label_scale + 4 * u);
    }
    int x = 3 * u;
    for (int i = 0; i < kTrackerTabs; ++i) {
        t.tab_x[std::size_t(i)] = x;
        t.tab_w[std::size_t(i)] = w;
        x += w + t.tab_gap;
    }
    t.count_x = x - t.tab_gap + 3 * u;
    const int bottom = ph - 3 * u;
    // DJINN: four sections down the page, each a header line over its rows;
    // the cells as large as both directions allow; two lines below for the
    // tapped Djinni.
    t.detail_scale = std::max(1, u / 2);
    t.detail_y = bottom - 2 * 9 * t.detail_scale - u;
    t.head_scale = std::max(1, u / 2);
    t.head_h = 9 * t.head_scale + u;
    columns = std::max(1, columns);
    t.rows = per_element > 0 ? (per_element + columns - 1) / columns : 1;
    const int avail = t.detail_y - u - l.list_y - kElements * t.head_h;
    t.cell = std::max(8, std::min(l.list_w / columns, avail / (kElements * t.rows)));
    t.section_h = t.head_h + t.rows * t.cell;
    t.grid_x = l.list_x + (l.list_w - columns * t.cell) / 2;
    // TREASURE: the places down the left half, a page at a time, arrows under
    // them; the chosen place's treasures on the right. Each place row (drawn
    // one unit short of its pitch) and the arrows' bar are at least Back's
    // height, the owner's floor for a tap target; the rows share out what is
    // left over, so the last one ends at the arrows.
    t.text_scale = std::max(1, u / 2);
    t.place_w = (l.list_w - 3 * u) / 2;
    t.arrows_h = std::max(l.back_h, 12 * u);
    t.arrows_y = bottom - t.arrows_h;
    const int rows_h = t.arrows_y - u - l.list_y;
    t.per_page = std::max(1, rows_h / (l.back_h + u));
    t.place_row_h = std::max(l.back_h + u, rows_h / t.per_page);
    t.list2_x = l.list_x + t.place_w + 3 * u;
    t.list2_w = l.list_x + l.list_w - t.list2_x;
    t.treasure_row_h = 10 * t.text_scale;
    return t;
}

// ---------------------------------------------------------------------------
// The pre-game panel's contents: part of the console's own picture, drawn
// again with only the layers and sprites the top screen is hiding.
//
// The mirror is 240x160 RGB888 with the console's backdrop replaced by the
// panel's ground colour (kPreGroundBgr555 below), so a sprite the game fades
// with its own alpha blend fades against the panel exactly as it fades
// against the title on the console -- the blink comes from the game, never
// from a timer here. `crop` is the part worth showing.
struct Counter;   // our own shop counter (below)
struct PreGameView {
    const std::uint8_t* mirror = nullptr;   // null: an empty frame
    int crop_x = 0, crop_y = 0, crop_w = 0, crop_h = 0;
    // Scaled up to fill the frame: the largest scale, whole or not, at which
    // the crop fits inside the frame's inner rule, and the console's ground
    // left out so the frame's ornaments show through. Every pre-game screen
    // but PRESS START (the menu, the save lists, New Game's questions and
    // name entry). Off: the whole-number scale of a full 240x160 picture.
    bool fit = false;
    // A Back button below the frame (the menus, shops and battle screens
    // in play where B does something; pregame_panel.h decides). The canvas
    // then grows to the Thor screen's own aspect, back_canvas_height(), and
    // the frame and the picture are drawn into its middle exactly as without
    // it: on the screen they land where they always do. A tap on it is B.
    bool back = false;
    // Battle, picking an enemy: every candidate's name over the game's label
    // window (one name: the targeted one), in equal slots left to right,
    // console x 8-231, y 104-119 (menu_lists.h enemy_names_slot); the
    // picked one in gold. count 0: nothing drawn. bg is the window's colour.
    static constexpr int kNameSlots = 8, kNameBytes = 16;
    struct Names {
        int count = 0, current = -1;
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        std::uint8_t bg[3] = {};
        char text[kNameSlots][kNameBytes] = {};
    } names;
    // Battle with our own menu (Thor fork, 2026-12-28): this page instead of
    // the mirror, on the screen's own canvas (battle_layout). Null: the mirror.
    const Battle* battle = nullptr;
    // A shop, an inn or the Sanctum with our own counter (Thor fork,
    // 2026-12-28): this page instead of the mirror (counter_layout). Null:
    // the mirror.
    const Counter* counter = nullptr;
    std::uint32_t hash = 0;                 // of what is drawn; recompose on change
};

// The pre-game ground: navy, and exactly representable as a GBA colour, so
// the mirror's substituted backdrop (BGR555 2,2,3) comes out as precisely
// this and the mirrored rectangle has no edge. "Comes out" through the
// PPU's own 5-to-8-bit expansion, (v << 3) | (v >> 2), which is NOT this
// file's unpack(): blue 3 is 24 there and 25 here. The first cut used 25,
// so every pixel of the mirror's background differed from the ground by one
// level -- invisible, but it made the menu's strip test see content on
// every row and the title menu never showed as a strip (caught on the Thor).
inline constexpr std::uint16_t kPreGroundBgr555 = 2u | (2u << 5) | (3u << 10);
inline constexpr std::uint8_t kPreGroundR = 16, kPreGroundG = 16, kPreGroundB = 24;

// Back's canvas. The panel is narrower than the Thor's 1240x1080 screen in
// aspect (TLA 1024x768, TBS 1200x800), so the screen fits it by width and
// shows its own navy (ThorPanel's background, this colour) above and below:
// a full-screen menu fills the gold frame and leaves no room inside it
// (TBS: none at all). This canvas is the panel's width and as tall as that
// width allows on the screen without the fit turning height-limited (TLA
// 891, TBS 1045), so the screen's scale is unchanged, the frame sits in
// its middle within a screen pixel of where it was, and the band below it
// is where the letterbox was.
//
// The screen is the one the panel is really shown on, as Android lays it out
// (ThorPanel's view, after any system-bar padding), reported through
// nativeScreen(); the Thor's 1240x1080 until then and on desktop. Only this
// canvas follows it: the whole-number scale above stays a design constant,
// and Android scales the panel to whatever screen it lands on.
inline constexpr std::uint8_t kLetterboxR = 8, kLetterboxG = 14, kLetterboxB = 32;
inline std::atomic<int>& screen_width() { static std::atomic<int> v{kScreenW}; return v; }
inline std::atomic<int>& screen_height() { static std::atomic<int> v{kScreenH}; return v; }
inline void set_screen(int w, int h) {
    if (w <= 0 || h <= 0) return;
    screen_width() = w;
    screen_height() = h;
}
inline int back_canvas_height(int pw, int ph) {
    return std::max(ph, pw * screen_height().load() / screen_width().load());
}

// The room map's canvas (Content::Room) is the screen itself, so Android
// shows it 1:1 and a room drawn at a whole number stays whole on the glass:
// the other pages are the panel's size, which the Thor's 1240x1080 scales by
// 1.033 (TBS 1200x800) or 1.211 (TLA 1024x768), so a room pixel there is
// one or two screen pixels by turns. Its header keeps the other pages' size
// on the screen: their unit (panel width / 256) times that scale, rounded
// (Thor: TBS 4, TLA 5; Back 160x56 / 200x70 against the other pages'
// 165x58 / 194x68 on the glass). The panel's own size is kept by publish().
inline std::atomic<int>& base_width() { static std::atomic<int> v{0}; return v; }
inline std::atomic<int>& base_height() { static std::atomic<int> v{0}; return v; }
inline int room_canvas_width() { return screen_width().load(); }
inline int room_canvas_height() { return screen_height().load(); }
inline int room_unit(int cw, int ch) {
    const int bw = base_width().load(), bh = base_height().load();
    if (bw <= 0 || bh <= 0 || cw <= 0 || ch <= 0) return std::max(1, cw / 256);
    const double fit = std::min(double(cw) / bw, double(ch) / bh);
    return std::max(1, int(std::max(1, bw / 256) * fit + 0.5));
}
// The room page: the place name and Back as the other pages' header, the
// room below them to the frame. One function for the composer and the
// hit-test.
struct RoomLayout {
    int unit = 1;
    int back_x = 0, back_y = 0, back_w = 0, back_h = 0;
    int area_x = 0, area_y = 0, area_w = 0, area_h = 0;   // where the room is drawn
    bool on_back(int x, int y) const {
        return x >= back_x && y >= back_y && x < back_x + back_w && y < back_y + back_h;
    }
    bool in_area(int x, int y) const {
        return x >= area_x && y >= area_y && x < area_x + area_w && y < area_y + area_h;
    }
};
inline RoomLayout room_layout(int cw, int ch) {
    RoomLayout l;
    const int u = l.unit = room_unit(cw, ch);
    l.back_h = 14 * u;
    l.back_w = 40 * u;
    l.back_x = cw - 3 * u - l.back_w;
    l.back_y = 3 * u;
    l.area_x = 3 * u;
    l.area_y = l.back_y + l.back_h + 3 * u;
    l.area_w = std::max(1, cw - 6 * u);
    l.area_h = std::max(1, ch - 3 * u - l.area_y);
    return l;
}

// One map, and what the console is doing with it this frame.
struct View {
    const std::uint8_t* rows = nullptr;      // 8bpp, GBA 8x8 tile order
    std::size_t row_stride = 0;              // bytes per row of 8x8 tiles
    int width = 0, height = 0;               // map pixels
    const std::uint16_t* palette = nullptr;  // 256 BGR555 entries
    std::size_t palette_entries = 0;
    int scale = 1;                           // integer panel scale
    // The console's window on the map, in map pixels. Meaningful only while
    // on_map; the rectangle is drawn only when the window is smaller than the
    // map, because outlining the whole map says nothing.
    int view_x = 0, view_y = 0;
    int view_w = kViewW, view_h = kViewH;
    bool on_map = false;
    Marker marker;
    // Which picture the bottom screen gets. Resting is the party panel; Map
    // is the whole map, summoned by the game's own map screen. The panel's
    // size is the map's either way (see Content).
    Content content = Content::Map;
    // The party, for Content::Resting. Null draws the placeholder instead,
    // which is what the R-toggle was proven with before there was a party
    // panel to show.
    const Resting* resting = nullptr;
    // R opens the game's map from here: the party is on the world map (each
    // game's publish_from_bus, the projection it keeps the top picture by).
    // Off, the resting panel leaves out its "R: MAP" (towns, dungeons).
    bool map_ready = false;
    // In a town or dungeon: the room map's button in the same place
    // (party_items.h room_button()): "R: MAP" where R opens it, "MAP" where
    // the game has R, none where no room can be read.
    RoomButton room_button = RoomButton::None;
    // For Content::PreGame.
    const PreGameView* pregame = nullptr;
    // For Content::Items.
    const Items* items = nullptr;
    // For Content::Trackers.
    const Trackers* trackers = nullptr;
    // For Content::Room.
    const Room* room = nullptr;
};

// ---------------------------------------------------------------------------
// Drawing into the panel. The panel is a packed RGB888 buffer `pw` x `ph`;
// every primitive clips, so a caller never has to.
//
// The engine's 5x7 font (host_overlay.h) is the one font every on-screen
// notice in both games draws with, and it is the only one available here: the
// games' own menu font lives in cartridge graphics that are not resident
// outside a menu. At the panel's size a 1x glyph is invisible, so these take
// an integer scale and magnify it, nearest-sampled like the map.
struct Paint {
    std::uint8_t* rgb;
    int pw, ph;

    void dot(int x, int y, std::uint8_t r, std::uint8_t g, std::uint8_t b) const {
        if (x < 0 || y < 0 || x >= pw || y >= ph) return;
        std::uint8_t* p = rgb + (std::size_t(y) * pw + x) * 3u;
        p[0] = r; p[1] = g; p[2] = b;
    }
    void fill(int x, int y, int w, int h,
              std::uint8_t r, std::uint8_t g, std::uint8_t b) const {
        for (int dy = 0; dy < h; ++dy)
            for (int dx = 0; dx < w; ++dx) dot(x + dx, y + dy, r, g, b);
    }
    void frame(int x, int y, int w, int h, int t,
               std::uint8_t r, std::uint8_t g, std::uint8_t b) const {
        fill(x, y, w, t, r, g, b);
        fill(x, y + h - t, w, t, r, g, b);
        fill(x, y, t, h, r, g, b);
        fill(x + w - t, y, t, h, r, g, b);
    }
    // 8 px per character cell at scale 1, as overlay_text spaces it.
    static int text_width(const char* s, int scale) {
        int n = 0;
        for (const char* c = s; *c; ++c) ++n;
        return n * 8 * scale;
    }
    void text(int x, int y, const char* s, int scale,
              std::uint8_t r, std::uint8_t g, std::uint8_t b) const {
        for (int i = 0; s[i]; ++i) {
            const std::uint8_t* rows = gbarecomp::overlay_glyph(s[i]);
            if (rows == nullptr) continue;
            for (int gy = 0; gy < 8; ++gy)
                for (int gx = 0; gx < 5; ++gx) {
                    if (!(rows[gy] & (0x80 >> gx))) continue;
                    fill(x + i * 8 * scale + gx * scale, y + gy * scale,
                         scale, scale, r, g, b);
                }
        }
    }
};

// One map pixel. A row of tiles is `row_stride` bytes of 8x8 tiles.
inline std::uint8_t map_pixel(const View& v, int x, int y) {
    return v.rows[std::size_t(y / 8) * v.row_stride
                + std::size_t(x / 8) * 64u
                + std::size_t(y % 8) * 8u + std::size_t(x % 8)];
}

// ---------------------------------------------------------------------------
// The published snapshot. The guest thread writes it at a frame boundary; the
// Android UI thread copies it. One mutex, no partial frames.
//
// Its size is published with it: the two games' panels are not the same size,
// and ThorPanelBridge sizes the array it hands to nativeFetch from this.
inline std::mutex& snapshot_lock() { static std::mutex m; return m; }
inline std::vector<std::uint32_t>& snapshot_pixels() {
    static std::vector<std::uint32_t> p; return p;
}
inline unsigned& snapshot_generation() { static unsigned g = 0; return g; }
inline int& snapshot_width() { static int w = 0; return w; }
inline int& snapshot_height() { static int h = 0; return h; }

// The composed panel's size, or 0x0 before the first frame. Read under the
// snapshot lock by the JNI entry point.
inline int panel_width() { return snapshot_width(); }
inline int panel_height() { return snapshot_height(); }

// A panel the same as the last one is not published again: no ARGB pass and no
// new generation, so the UI thread copies and uploads nothing. The resting
// panel composes every tenth frame and its clock reads minutes, so nearly
// every one of those repeats the last picture.
inline void publish_snapshot(const std::vector<std::uint8_t>& rgb, int w, int h) {
    static std::vector<std::uint8_t> last;
    static int last_w = 0, last_h = 0;
    if (w == last_w && h == last_h && rgb == last) return;
    last = rgb;
    last_w = w;
    last_h = h;
    std::lock_guard<std::mutex> held(snapshot_lock());
    std::vector<std::uint32_t>& out = snapshot_pixels();
    out.resize(std::size_t(w) * h);
    snapshot_width() = w;
    snapshot_height() = h;
    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i] = 0xFF000000u | (std::uint32_t(rgb[i * 3 + 0]) << 16)
                             | (std::uint32_t(rgb[i * 3 + 1]) << 8)
                             |  std::uint32_t(rgb[i * 3 + 2]);
    }
    ++snapshot_generation();
}

// ---------------------------------------------------------------------------
// The pre-game frame: the bottom screen before a file is loaded.
//
// Ours and procedural, in the party panel's vocabulary -- the navy ground and
// the marker's gold -- taken one step further so it reads as designed: a gold
// outer rule, a darker inner rule three units inside it, and a small gold
// diamond on each of the inner rule's corners. One frame for the title, the
// title menu, the save lists and the screens between them, in both games.
inline void compose_pregame_frame(const Paint& p) {
    constexpr std::uint8_t kGoldR = 255, kGoldG = 214, kGoldB = 102;   // the marker's gold
    constexpr std::uint8_t kDeepR = 150, kDeepG = 116, kDeepB = 52;     // the same, in shadow
    const int unit = std::max(1, p.pw / 256);
    p.fill(0, 0, p.pw, p.ph, kPreGroundR, kPreGroundG, kPreGroundB);
    p.frame(0, 0, p.pw, p.ph, unit, kGoldR, kGoldG, kGoldB);
    const int in = 3 * unit;
    const int thin = std::max(1, unit / 2);
    p.frame(in, in, p.pw - 2 * in, p.ph - 2 * in, thin, kDeepR, kDeepG, kDeepB);
    // A diamond centred on each inner corner and on the middle of each
    // edge: rows of odd width, widest in the middle, so it stays crisp at
    // any unit, with a deep-gold core.
    auto diamond = [&](int cx, int cy, int r) {
        for (int dy = -r; dy <= r; ++dy) {
            const int half = r - std::abs(dy);
            p.fill(cx - half, cy + dy, 2 * half + 1, 1, kGoldR, kGoldG, kGoldB);
        }
        const int core = std::max(1, r / 3);
        for (int dy = -core; dy <= core; ++dy) {
            const int half = core - std::abs(dy);
            p.fill(cx - half, cy + dy, 2 * half + 1, 1, kDeepR, kDeepG, kDeepB);
        }
    };
    // Brackets: a short gold L inside each corner, a unit in from the inner
    // rule, so the corners read heavier than the edges.
    const int arm = 16 * unit, b = in + 2 * unit;
    auto bracket = [&](int x, int y, int dx, int dy) {
        p.fill(dx > 0 ? x : x - arm + 1, y, arm, thin, kGoldR, kGoldG, kGoldB);
        p.fill(x, dy > 0 ? y : y - arm + 1, thin, arm, kGoldR, kGoldG, kGoldB);
    };
    bracket(b, b, 1, 1);
    bracket(p.pw - 1 - b, b, -1, 1);
    bracket(b, p.ph - 1 - b, 1, -1);
    bracket(p.pw - 1 - b, p.ph - 1 - b, -1, -1);
    const int r = 3 * unit;
    diamond(in, in, r);
    diamond(p.pw - 1 - in, in, r);
    diamond(in, p.ph - 1 - in, r);
    diamond(p.pw - 1 - in, p.ph - 1 - in, r);
    diamond(p.pw / 2, in, 2 * unit);
    diamond(p.pw / 2, p.ph - 1 - in, 2 * unit);
    diamond(in, p.ph / 2, 2 * unit);
    diamond(p.pw - 1 - in, p.ph / 2, 2 * unit);
}

// Where compose_pregame() last put the console's picture on the panel, so a
// touch in panel pixels can be taken back to the console pixel it landed on
// (shared_game/panel_touch.h, thor/notes/2026-12-02-panel-touch.md §4).
// Invalid whenever the panel shows anything else.
struct MirrorGeometry {
    bool valid = false;
    int x0 = 0, y0 = 0;                          // panel pixel of crop (0,0)
    double scale = 1;                            // panel px per console px
    int crop_x = 0, crop_y = 0, crop_w = 0, crop_h = 0;   // console pixels
    // Console pixel i of the crop starts edge(i) panel pixels in: the one
    // rule the composer draws with and touches are mapped back by.
    int edge(int i) const { return int(std::floor(i * scale + 1e-9)); }
    // The Back button (PreGameView::back), panel pixels: as drawn, and the
    // larger corner a tap on it counts in -- from a little left of it to the
    // panel's right edge, from the picture's bottom edge down -- none of it
    // the console's picture. back_w 0: no Back.
    int back_x = 0, back_y = 0, back_w = 0, back_h = 0;
    int back_hit_x = 0, back_hit_y = 0;
    bool on_back(int px, int py) const {
        return valid && back_w > 0 && px >= back_hit_x && py >= back_hit_y;
    }
};
inline MirrorGeometry& mirror_geometry_state() { static MirrorGeometry g; return g; }
inline const MirrorGeometry& mirror_geometry() { return mirror_geometry_state(); }
// Panel pixel -> console pixel. False off the mirrored rectangle.
inline bool panel_to_console(int px, int py, int* cx, int* cy) {
    const MirrorGeometry& g = mirror_geometry();
    if (!g.valid || px < g.x0 || py < g.y0) return false;
    // The console pixel whose span [edge(i), edge(i+1)) holds d.
    const auto back = [&](int d) {
        int i = int(d / g.scale);
        while (i > 0 && g.edge(i) > d) --i;
        while (g.edge(i + 1) <= d) ++i;
        return i;
    };
    const int x = back(px - g.x0), y = back(py - g.y0);
    if (x >= g.crop_w || y >= g.crop_h) return false;
    if (cx) *cx = g.crop_x + x;
    if (cy) *cy = g.crop_y + y;
    return true;
}

// Console pixel -> panel pixel, where compose_pregame() last put it.
inline bool console_to_panel(int cx, int cy, int* px, int* py) {
    const MirrorGeometry& g = mirror_geometry();
    if (!g.valid) return false;
    *px = g.x0 + g.edge(cx - g.crop_x);
    *py = g.y0 + g.edge(cy - g.crop_y);
    return true;
}

// ---------------------------------------------------------------------------
// A drag under way on the panel (panel_touch.h dragging()): what is dragged
// is lifted out of the picture just composed, its place dimmed, and drawn
// again under the finger with a gold rule; where it would land is outlined.
// The screen that owns the drag sets this every frame it is under way
// (party_items.h on the party panel's rows, pregame_panel.h on the Djinn
// screen) and pregame::update() clears it first thing each frame. Off,
// nothing is drawn and the panel is exactly what it always was.
struct DragOverlay {
    bool on = false;
    Content content = Content::Resting;   // the picture it is drawn over
    bool console = false;                 // rectangles in console pixels (the mirror), else panel
    int src_x = 0, src_y = 0, src_w = 0, src_h = 0;   // what is lifted
    int tgt_x = 0, tgt_y = 0, tgt_w = 0, tgt_h = 0;   // where it would land; tgt_w 0: nowhere
    int grab_x = 0, grab_y = 0;           // panel pixels: where the finger went down
    int at_x = 0, at_y = 0;               // ... and where it is now
};
inline DragOverlay& drag_overlay() { static DragOverlay d; return d; }
// Changes whenever what draw_drag() would draw does; 0 when off.
inline std::uint32_t drag_hash(const DragOverlay& d) {
    if (!d.on) return 0u;
    const int f[] = {int(d.content), int(d.console), d.src_x, d.src_y, d.src_w, d.src_h, d.tgt_x,
                     d.tgt_y,        d.tgt_w,        d.tgt_h, d.grab_x, d.grab_y, d.at_x, d.at_y};
    std::uint32_t h = 2166136261u;
    for (int v : f) h = (h ^ std::uint32_t(v)) * 16777619u;
    return h | 1u;
}

// Draws the overlay into a composed panel (RGB888, pw x ph), if it is on
// and belongs to `content`.
inline void draw_drag(std::vector<std::uint8_t>& rgb, int pw, int ph, Content content) {
    const DragOverlay& d = drag_overlay();
    if (!d.on || d.content != content) return;
    const auto rect = [&](int x, int y, int w, int h, int* ox, int* oy, int* ow, int* oh) {
        if (!d.console) { *ox = x; *oy = y; *ow = w; *oh = h; return w > 0 && h > 0; }
        int x1 = 0, y1 = 0;
        if (!console_to_panel(x, y, ox, oy) || !console_to_panel(x + w, y + h, &x1, &y1)) return false;
        *ow = x1 - *ox;
        *oh = y1 - *oy;
        return *ow > 0 && *oh > 0;
    };
    int sx = 0, sy = 0, sw = 0, sh = 0;
    if (!rect(d.src_x, d.src_y, d.src_w, d.src_h, &sx, &sy, &sw, &sh)) return;
    const Paint p{rgb.data(), pw, ph};
    const int unit = std::max(1, pw / 256), rule = std::max(1, unit / 2);
    constexpr std::uint8_t kGoldR = 255, kGoldG = 214, kGoldB = 102;
    // Lift: copy, then dim its place halfway to the navy ground.
    std::vector<std::uint8_t> lifted(std::size_t(sw) * sh * 3u, 0);
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x) {
            const int px = sx + x, py = sy + y;
            if (px < 0 || py < 0 || px >= pw || py >= ph) continue;
            std::uint8_t* c = rgb.data() + (std::size_t(py) * pw + px) * 3u;
            std::copy(c, c + 3, lifted.data() + (std::size_t(y) * sw + x) * 3u);
            c[0] = std::uint8_t((c[0] + kPreGroundR) / 2);
            c[1] = std::uint8_t((c[1] + kPreGroundG) / 2);
            c[2] = std::uint8_t((c[2] + kPreGroundB) / 2);
        }
    int tx = 0, ty = 0, tw = 0, th = 0;
    if (d.tgt_w > 0 && rect(d.tgt_x, d.tgt_y, d.tgt_w, d.tgt_h, &tx, &ty, &tw, &th))
        p.frame(tx - rule, ty - rule, tw + 2 * rule, th + 2 * rule, 2 * rule, kGoldR, kGoldG, kGoldB);
    // Under the finger, held where it was grabbed.
    const int ox = sx + d.at_x - d.grab_x, oy = sy + d.at_y - d.grab_y;
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x) {
            const std::uint8_t* c = lifted.data() + (std::size_t(y) * sw + x) * 3u;
            p.dot(ox + x, oy + y, c[0], c[1], c[2]);
        }
    p.frame(ox - 2 * rule, oy - 2 * rule, sw + 4 * rule, sh + 4 * rule, 2 * rule, kGoldR, kGoldG, kGoldB);
}

// The frame, and the mirrored part of the console's picture centred in it.
//
// Nearest-sampled like everything else here. PRESS START is magnified by
// the largest whole number that fits a full 240x160 picture inside the frame
// (4 on both games' panels). Every other screen is fitted (PreGameView::fit):
// as large as its crop allows, whole or not -- the panel reaches the Thor's
// screen at 1.21x (TLA) and 1.03x (TBS), unfiltered, so a whole number here
// was never a whole number there.
inline void compose_pregame(const Paint& whole, const PreGameView* v, int inner_h = 0) {
    // With Back the canvas is taller than the frame (back_canvas_height):
    // the frame and everything in it go in its middle, as a Paint of their
    // own, and the bands are the screen's letterbox colour.
    if (inner_h <= 0 || inner_h > whole.ph) inner_h = whole.ph;
    const int top = (whole.ph - inner_h) / 2;
    if (inner_h < whole.ph)
        whole.fill(0, 0, whole.pw, whole.ph, kLetterboxR, kLetterboxG, kLetterboxB);
    const Paint p{whole.rgb + std::size_t(top) * whole.pw * 3u, whole.pw, inner_h};
    // The frame never changes and the mirror does, sometimes every frame
    // (PRESS START's fade), so the frame is drawn once per panel size and
    // copied: measured 1.6 ms a compose drawing it each time on the desktop.
    static std::vector<std::uint8_t> frame;
    static int frame_w = 0, frame_h = 0;
    const std::size_t bytes = std::size_t(p.pw) * p.ph * 3u;
    if (frame_w != p.pw || frame_h != p.ph || frame.size() != bytes) {
        frame.assign(bytes, 0);
        compose_pregame_frame(Paint{frame.data(), p.pw, p.ph});
        frame_w = p.pw;
        frame_h = p.ph;
    }
    std::copy(frame.begin(), frame.end(), p.rgb);
    mirror_geometry_state().valid = false;
    if (v == nullptr || v->mirror == nullptr || v->crop_w <= 0 || v->crop_h <= 0) return;
    const int unit = std::max(1, p.pw / 256);
    const int pad = 8 * unit;
    // Inside the inner rule: its offset (3 units) and its width.
    const int rule = 3 * unit + std::max(1, unit / 2);
    const double scale = v->fit
        ? std::max(1.0, std::min(double(p.pw - 2 * rule) / v->crop_w,
                                 double(p.ph - 2 * rule) / v->crop_h))
        : double(std::max(1, std::min((p.pw - 2 * pad) / kViewW, (p.ph - 2 * pad) / kViewH)));
    MirrorGeometry g{true, 0, 0, scale, v->crop_x, v->crop_y, v->crop_w, v->crop_h};
    const int w = g.edge(v->crop_w), h = g.edge(v->crop_h);
    g.x0 = (p.pw - w) / 2;
    g.y0 = (p.ph - h) / 2;
    const int x0 = g.x0, y0 = g.y0;   // in the frame's Paint
    g.y0 += top;                      // touches arrive in the canvas's
    if (v->back && whole.ph - top - inner_h > 0) {
        // Back, bottom right in the band below the frame, nearest the
        // Thor's face buttons. Drawn as the party page's BACK
        // (compose_items): the same box, rule and word, at the same unit.
        const int band_y = top + inner_h, band_h = whole.ph - band_y;
        g.back_w = 40 * unit;
        g.back_h = std::max(1, std::min(14 * unit, band_h - 2 * unit));
        g.back_x = whole.pw - 3 * unit - g.back_w;
        g.back_y = band_y + (band_h - g.back_h) / 2;
        g.back_hit_x = g.back_x - 8 * unit;
        g.back_hit_y = g.y0 + h;
        constexpr std::uint8_t kGoldR = 255, kGoldG = 214, kGoldB = 102;   // the frame's gold
        whole.fill(g.back_x, g.back_y, g.back_w, g.back_h, 24, 27, 38);
        whole.frame(g.back_x, g.back_y, g.back_w, g.back_h, std::max(1, unit / 2), kGoldR, kGoldG, kGoldB);
        whole.text(g.back_x + (g.back_w - Paint::text_width("BACK", unit) + 3 * unit) / 2,
                   g.back_y + (g.back_h - 7 * unit) / 2, "BACK", unit, kGoldR, kGoldG, kGoldB);
    }
    mirror_geometry_state() = g;
    // The crop may run past the console's picture (the menu strip's margin
    // does, where the game draws its menu against the right edge); the
    // frame's ground is already there, so only the overlap is drawn.
    const int cx0 = std::max(0, -v->crop_x);
    const int cx1 = std::min(v->crop_w, kViewW - v->crop_x);
    for (int y = 0; y < v->crop_h; ++y) {
        const int my = v->crop_y + y;
        if (my < 0 || my >= kViewH || cx1 <= cx0) continue;
        const std::uint8_t* line = v->mirror + std::size_t(my) * kViewW * 3u;
        auto at = [&](int x) { return line + std::size_t(v->crop_x + x) * 3u; };
        for (int x = cx0; x < cx1;) {
            // Runs of one colour as single fills, as the portraits are drawn.
            const std::uint8_t* c = at(x);
            int end = x + 1;
            while (end < cx1 && std::equal(c, c + 3, at(end))) ++end;
            const bool ground = c[0] == kPreGroundR && c[1] == kPreGroundG && c[2] == kPreGroundB;
            if (!(v->fit && ground))
                p.fill(x0 + g.edge(x), y0 + g.edge(y), g.edge(end) - g.edge(x),
                       g.edge(y + 1) - g.edge(y), c[0], c[1], c[2]);
            x = end;
        }
    }
    // Every enemy's name, at the panel's resolution, where the game draws
    // the targeted one: the window's ground first, then one slot a name.
    const PreGameView::Names& nm = v->names;
    if (nm.count > 0 && nm.x1 > nm.x0 && nm.y1 > nm.y0) {
        const int px0 = x0 + g.edge(nm.x0 - v->crop_x), px1 = x0 + g.edge(nm.x1 - v->crop_x);
        const int py0 = y0 + g.edge(nm.y0 - v->crop_y), py1 = y0 + g.edge(nm.y1 - v->crop_y);
        p.fill(px0, py0, px1 - px0, py1 - py0, nm.bg[0], nm.bg[1], nm.bg[2]);
        const int size = std::max(1, unit * 3 / 4);   // 3 at the Thor's TBS panel
        const int slot = (px1 - px0) / nm.count;
        for (int i = 0; i < nm.count && i < PreGameView::kNameSlots; ++i) {
            char t[PreGameView::kNameBytes];
            std::snprintf(t, sizeof t, "%.*s", std::max(0, std::min(PreGameView::kNameBytes - 1,
                                                                    (slot - 2 * size) / (8 * size))),
                          nm.text[i]);
            const bool on = i == nm.current;
            p.text(px0 + i * slot + (slot - Paint::text_width(t, size) + size) / 2,
                   (py0 + py1 - 7 * size) / 2, t, size, on ? 255 : 236, on ? 214 : 238, on ? 102 : 245);
        }
    }
}

// ---------------------------------------------------------------------------
// The resting panel: the active party.
//
// Dark Dawn's bottom screen rests on party status and summons its map with Y;
// we rest on the same thing and summon with R, the button the game already
// uses. So this is what the bottom screen shows almost all of the time, and
// the map is the interruption.
//
// `r` null, or a party it has not read yet, draws a clearly-marked
// placeholder instead of empty rows -- which is how the R-toggle itself was
// proven before there was a party to show, and is also what a revision whose
// records moved would fall back to. It never invents a number.
// `button`: the header's right-hand label, or null: "R: MAP" on the world map,
// where R opens the game's map; in towns and dungeons "R: MAP" or "MAP" for
// the room map (View::room_button).
inline void compose_resting(const Paint& p, const Resting* r, const char* button = "R: MAP") {
    // The panel's own colours: not the game's, deliberately. This is ours.
    constexpr std::uint8_t kBgR = 16, kBgG = 18, kBgB = 26;
    constexpr std::uint8_t kEdgeR = 255, kEdgeG = 214, kEdgeB = 102;  // the marker's gold
    constexpr std::uint8_t kDimR = 128, kDimG = 134, kDimB = 150;
    constexpr std::uint8_t kTextR = 236, kTextG = 238, kTextB = 245;

    const int unit = std::max(1, p.pw / 256);   // 4 at 1024 wide, 4 at 1200
    p.fill(0, 0, p.pw, p.ph, kBgR, kBgG, kBgB);
    p.frame(0, 0, p.pw, p.ph, unit, kEdgeR, kEdgeG, kEdgeB);

    const bool have = r != nullptr && r->members > 0;
    if (!have) {
        // No party to show. In practice that means no file is loaded yet --
        // the intro, the attract loop, New Game's name entry -- so the panel
        // wears the same designed frame as the title screens around it
        // rather than a message. It used to say "PARTY STATUS / WAITING FOR
        // A SAVED GAME / PRESS R FOR THE MAP", and the last of those was
        // wrong on every screen it appeared on: no file is loaded, so R does
        // nothing there. compose_pregame_frame() is the frame.
        compose_pregame_frame(p);
        return;
    }

    // The header: where the party is (the game's own name for it), and the
    // map button. "PARTY" only when the place could not be read.
    char place[2 * kNameChars + 1] = "PARTY";
    if (r->location[0] != '\0') {
        // Clipped short of the button rather than drawn under it.
        const int room = (p.pw - 10 * unit - (button != nullptr ? Paint::text_width(button, unit) : 0)) / (8 * unit);
        std::snprintf(place, sizeof(place), "%.*s", std::max(0, room), r->location.data());
    }
    p.text(3 * unit, 3 * unit, place, unit,
           r->location[0] != '\0' ? kTextR : kDimR, r->location[0] != '\0' ? kTextG : kDimG,
           r->location[0] != '\0' ? kTextB : kDimB);
    // Only where there is a map to open: the world map's (R), a room's (R
    // or a tap). Its touch area is larger than the label (party_items.h
    // on_map_button), so nothing is drawn around it.
    if (button != nullptr)
        p.text(p.pw - 3 * unit - Paint::text_width(button, unit), 3 * unit,
               button, unit, kEdgeR, kEdgeG, kEdgeB);

    // The foot, right-aligned: coins and play time, as the Continue screen
    // shows them (H:MM, frames / 3600 minutes). Unread: left out, not 0.
    {
        char strip[64] = "";
        char coins[24] = "", time[24] = "";
        if (r->coins >= 0) std::snprintf(coins, sizeof(coins), "%d COINS", int(r->coins));
        if (r->play_frames >= 0)
            std::snprintf(time, sizeof(time), "%d:%02d", int(r->play_frames / 216000),
                          int(r->play_frames / 3600 % 60));
        std::snprintf(strip, sizeof(strip), "%s%s%s", coins, coins[0] && time[0] ? "   " : "", time);
        if (strip[0] != '\0')
            p.text(p.pw - 3 * unit - Paint::text_width(strip, unit), p.ph - 10 * unit, strip, unit,
                   kTextR, kTextG, kTextB);
    }

    // One row per member, filling the panel's height. Four rows of equal
    // height whatever the panel's size, so both games lay out the same.
    const int top = 14 * unit;
    const int rows = kPartySlots;
    // The Djinn-standby row's height is reserved whether or not it is drawn,
    // so the party rows do not move when that roadmap item lands.
    const int row_h = (p.ph - top - 16 * unit) / rows;
    const int slots = std::min<int>(r->members, kPartySlots);

    // The portrait slot at the left of every row, reserved whether or not a
    // face can be decoded, so a cartridge revision whose container moved gets
    // rows that still line up instead of two different layouts. Scaled to the
    // row, which comes out at 4x (a 128 px face) on both games' panels.
    const int face = portrait::kSize;
    const int pscale = std::max(1, (row_h - 6 * unit) / face);
    const int face_px = face * pscale;

    for (int i = 0; i < slots; ++i) {
        const RestingMember& m = r->party[std::size_t(i)];
        const int y = top + i * row_h;
        p.fill(3 * unit, y, p.pw - 6 * unit, row_h - 2 * unit, 24, 27, 38);

        // The face, from the player's own cartridge. Rows of one colour are
        // merged into single fills, as the Djinn tracker draws its pictures.
        const int fx = 6 * unit;
        const int fy = y + (row_h - 2 * unit - face_px) / 2;
        p.frame(fx - unit, fy - unit, face_px + 2 * unit, face_px + 2 * unit, unit,
                44, 48, 62);
        if (const portrait::Picture* pic = portrait::of(m.hero)) {
            for (int py = 0; py < face; ++py)
                for (int px = 0; px < face;) {
                    const std::uint32_t c = pic->pixels[std::size_t(py) * face + px];
                    int end = px + 1;
                    while (end < face && pic->pixels[std::size_t(py) * face + end] == c) ++end;
                    if ((c >> 24) != 0u)
                        p.fill(fx + px * pscale, fy + py * pscale, (end - px) * pscale, pscale,
                               std::uint8_t((c >> 16) & 255u), std::uint8_t((c >> 8) & 255u),
                               std::uint8_t(c & 255u));
                    px = end;
                }
        }

        const int tx = fx + face_px + 4 * unit;
        // Name, then class under it. An unread name leaves the row's text
        // blank rather than printing a placeholder over real numbers.
        if (m.name[0] != '\0')
            p.text(tx, y + 3 * unit, m.name.data(), 2 * unit, kTextR, kTextG, kTextB);
        // HP and PP bars from the middle (below).
        const int bar_x = p.pw / 2;
        if (m.job[0] != '\0') {
            // A romhack's class can outrun the cartridge's longest (Maheo
            // Hack's "DRAGOON ANGEL"): letters that would reach the bars'
            // column are left off.
            const int fit = (bar_x - unit - tx - 5 * unit) / (8 * unit) + 1;
            char job[kNameChars];
            std::snprintf(job, sizeof(job), "%.*s", std::max(0, fit), m.job.data());
            p.text(tx, y + 22 * unit, job, unit, kDimR, kDimG, kDimB);
        }

        char line[48];
        if (m.level >= 0) {
            std::snprintf(line, sizeof(line), "LV %d", int(m.level));
            p.text(tx, y + 32 * unit, line, unit, kDimR, kDimG, kDimB);
        }

        // HP and PP bars. A bar is drawn only when BOTH its numbers are
        // known: a bar with an invented maximum is a lie with a picture.
        const int bar_w = p.pw / 2 - 8 * unit;
        const int bar_h = 5 * unit;
        auto gauge = [&](int by, std::int32_t now, std::int32_t most,
                         const char* tag, std::uint8_t fr, std::uint8_t fg,
                         std::uint8_t fb) {
            if (now < 0 || most <= 0) {
                std::snprintf(line, sizeof(line), "%s --", tag);
                p.text(bar_x, by, line, unit, kDimR, kDimG, kDimB);
                return;
            }
            std::snprintf(line, sizeof(line), "%s %d/%d", tag, int(now), int(most));
            p.text(bar_x, by, line, unit, kTextR, kTextG, kTextB);
            const int gy = by + 9 * unit;
            p.fill(bar_x, gy, bar_w, bar_h, 44, 48, 62);
            const int filled = int(std::int64_t(bar_w) * std::min(now, most) / most);
            p.fill(bar_x, gy, filled, bar_h, fr, fg, fb);
        };
        gauge(y + 3 * unit, m.hp, m.max_hp, "HP", 104, 212, 120);
        gauge(y + 20 * unit, m.pp, m.max_pp, "PP", 96, 164, 240);
    }

    // Djinn on standby, Dark Dawn's four corner counts at the left of the
    // foot: an element-coloured gem, then the count in that colour. Omitted
    // entirely when not read, rather than shown as four zeroes.
    bool standby_known = false;
    for (int e = 0; e < kElements; ++e) standby_known |= r->standby[std::size_t(e)] >= 0;
    if (standby_known) {
        // Venus, Mercury, Mars, Jupiter, as the game's own Djinn screen
        // colours its element gems.
        static const std::uint8_t kGem[kElements][3] = {
            {240, 168, 48}, {72, 144, 248}, {232, 64, 48}, {176, 104, 232}};
        const int y = p.ph - 10 * unit;
        int x = 3 * unit;
        for (int e = 0; e < kElements; ++e) {
            const std::uint8_t* c = kGem[e];
            // A 7-unit gem, corners clipped so it reads as round at 1x.
            p.fill(x + unit, y, 5 * unit, 7 * unit, c[0], c[1], c[2]);
            p.fill(x, y + unit, 7 * unit, 5 * unit, c[0], c[1], c[2]);
            char tag[16];
            const std::int32_t n = r->standby[std::size_t(e)];
            if (n < 0) std::snprintf(tag, sizeof(tag), "--");
            else std::snprintf(tag, sizeof(tag), "%d", int(n));
            p.text(x + 9 * unit, y, tag, unit, c[0], c[1], c[2]);
            x += 9 * unit + Paint::text_width(tag, unit) + 5 * unit;
        }
    }
}

// A 16x16 ARGB icon at `scale`, rows of one colour merged into single fills.
inline void draw_icon(const Paint& p, const std::array<std::uint32_t, kIconSize * kIconSize>& icon,
                      int x, int y, int scale) {
    for (int py = 0; py < kIconSize; ++py)
        for (int px = 0; px < kIconSize;) {
            const std::uint32_t c = icon[std::size_t(py) * kIconSize + px];
            int end = px + 1;
            while (end < kIconSize && icon[std::size_t(py) * kIconSize + end] == c) ++end;
            if ((c >> 24) != 0u)
                p.fill(x + px * scale, y + py * scale, (end - px) * scale, scale,
                       std::uint8_t((c >> 16) & 255u), std::uint8_t((c >> 8) & 255u), std::uint8_t(c & 255u));
            px = end;
        }
}

// The controller's highlight on a list cell: a lighter fill inside the gold
// rule the selected tab and Back wear.
inline void highlight_cell(const Paint& p, int x, int y, int w, int h, int u) {
    p.fill(x, y, w, h, 36, 40, 56);
    p.frame(x, y, w, h, std::max(1, u / 2), 255, 214, 102);
}

// The Equipment tab: the game's "View equipment" -- Weapon, Head, Shield,
// Chest, each with the equipped item's icon and name (blank when nothing of
// that kind is equipped, as the game leaves it) -- and beside it the stats
// the game shows there: Lv, Attack, Defense, Agility, Luck.
inline void compose_equipment(const Paint& p, const ItemsLayout& l, const Equipment& e) {
    constexpr std::uint8_t kDimR = 128, kDimG = 134, kDimB = 150;
    constexpr std::uint8_t kTextR = 236, kTextG = 238, kTextB = 245;
    if (e.read < 0) return;                          // not read: nothing invented
    const int u = l.unit;
    static const char* kSlots[kEquipSlots] = {"WEAPON", "HEAD", "SHIELD", "CHEST"};
    const int cell_h = l.list_h / kEquipSlots;
    const int iscale = std::max(1, (l.row_h - 4 * u) / kIconSize);
    const int icon_px = kIconSize * iscale;
    const int qscale = std::max(1, 3 * u / 4);
    for (int i = 0; i < kEquipSlots; ++i) {
        const EquipRow& r = e.slot[std::size_t(i)];
        const int x = l.list_x, y = l.list_y + i * cell_h;
        p.fill(x, y, l.col_w, cell_h - 2 * u, 24, 27, 38);
        p.text(x + 3 * u, y + 3 * u, kSlots[i], u, kDimR, kDimG, kDimB);
        if (r.id < 0) continue;
        const int ix = x + 3 * u, iy = y + 13 * u + (cell_h - 15 * u - icon_px) / 2;
        if (r.has_icon) draw_icon(p, r.icon, ix, iy, iscale);
        if (r.name[0] != '\0') {
            const int nx = ix + icon_px + 3 * u;
            const int room = x + l.col_w - 3 * u - nx;
            int ns = qscale;
            while (ns > 1 && Paint::text_width(r.name.data(), ns) - 3 * ns > room) --ns;
            p.text(nx, iy + (icon_px - 7 * ns) / 2, r.name.data(), ns, kTextR, kTextG, kTextB);
        }
    }
    const char* kStats[5] = {"LV", "ATTACK", "DEFENSE", "AGILITY", "LUCK"};
    const std::int32_t values[5] = {e.level, e.attack, e.defense, e.agility, e.luck};
    const int sx = l.list_x + l.col_w + l.gap, stat_h = l.list_h / 5;
    for (int i = 0; i < 5; ++i) {
        const int y = l.list_y + i * stat_h;
        p.fill(sx, y, l.col_w, stat_h - 2 * u, 24, 27, 38);
        p.text(sx + 4 * u, y + (stat_h - 2 * u - 7 * u) / 2, kStats[i], u, kDimR, kDimG, kDimB);
        if (values[i] < 0) continue;
        char v[16];
        std::snprintf(v, sizeof(v), "%d", int(values[i]));
        p.text(sx + l.col_w - 4 * u - (Paint::text_width(v, 2 * u) - 6 * u), y + (stat_h - 2 * u - 14 * u) / 2, v,
               2 * u, kTextR, kTextG, kTextB);
    }
}

// The Psynergy tab: the game's field Psynergy list in its order, two columns
// filled down like the item list (sixteen rows a column past sixteen), each
// cell the icon, the name and the PP cost on the right.
inline void compose_psynergy(const Paint& p, const ItemsLayout& l, const Psynergy& ps, int cursor) {
    constexpr std::uint8_t kDimR = 128, kDimG = 134, kDimB = 150;
    constexpr std::uint8_t kTextR = 236, kTextG = 238, kTextB = 245;
    if (ps.rows < 0) return;                         // not read: nothing invented
    const int u = l.unit;
    if (ps.rows == 0) {
        p.text(l.list_x + 4 * u, l.list_y + 4 * u, "NO USABLE PSYNERGY", 2 * u, kDimR, kDimG, kDimB);
        return;
    }
    const int per_col = ps.rows <= 2 * kItemsPerColumn ? kItemsPerColumn : 2 * kItemsPerColumn;
    const int row_h = l.list_h / per_col;
    const int iscale = std::max(1, (row_h - 4 * u) / kIconSize);
    const int icon_px = kIconSize * iscale;
    const int qscale = std::max(1, 3 * u / 4);
    for (int i = 0; i < std::min<int>(ps.rows, kPsySlots); ++i) {
        const PsyRow& r = ps.row[std::size_t(i)];
        const int x = l.list_x + (i / per_col) * (l.col_w + l.gap), y = l.list_y + (i % per_col) * row_h;
        if (i == cursor) highlight_cell(p, x, y, l.col_w, row_h - 2 * u, u);
        else p.fill(x, y, l.col_w, row_h - 2 * u, 24, 27, 38);
        const int ix = x + 3 * u, iy = y + (row_h - 2 * u - icon_px) / 2;
        if (r.has_icon) draw_icon(p, r.icon, ix, iy, iscale);
        char pp[16] = "";
        if (r.cost >= 0) std::snprintf(pp, sizeof(pp), "%d", int(r.cost));
        const int pw = Paint::text_width(pp, qscale) - 3 * qscale;
        const int ty = y + (row_h - 2 * u - 7 * qscale) / 2;
        const int px = x + l.col_w - 3 * u - pw;
        if (pp[0] != '\0') {
            p.text(px, ty, pp, qscale, kTextR, kTextG, kTextB);
            p.text(px - Paint::text_width("PP", qscale) - qscale, ty, "PP", qscale, kDimR, kDimG, kDimB);
        }
        if (r.name[0] != '\0') {
            const int nx = ix + icon_px + 3 * u;
            const int room = px - Paint::text_width("PP", qscale) - 3 * u - nx;
            int ns = qscale;
            while (ns > 1 && Paint::text_width(r.name.data(), ns) - 3 * ns > room) --ns;
            p.text(nx, y + (row_h - 2 * u - 7 * ns) / 2, r.name.data(), ns, kTextR, kTextG, kTextB);
        }
    }
}

// The STATUS tab: what the game's Status screen shows, in the panel's own
// cells. Top left the face, the class, Lv and Exp, then HP and PP as the
// party panel draws them; top right Attack, Defense, Agility, Luck as the
// Equipment tab does; below, per element (Venus, Mercury, Mars, Jupiter,
// the game's order and gem colours) the Djinn set/owned, the element's
// level, Power and Resist. Read-only: no row does anything.
inline void compose_status(const Paint& p, const ItemsLayout& l, const StatusPage& st, int hero) {
    constexpr std::uint8_t kDimR = 128, kDimG = 134, kDimB = 150;
    constexpr std::uint8_t kTextR = 236, kTextG = 238, kTextB = 245;
    static const std::uint8_t kGem[kElements][3] = {
        {240, 168, 48}, {72, 144, 248}, {232, 64, 48}, {176, 104, 232}};
    if (st.read < 0) return;                         // not read: nothing invented
    const int u = l.unit;
    char v[32];
    const auto num = [&](std::int32_t n) {
        if (n < 0) std::snprintf(v, sizeof(v), "--");
        else std::snprintf(v, sizeof(v), "%d", int(n));
        return v;
    };
    const auto right = [&](int x_end, int y, const char* t, int sc, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        p.text(x_end - (Paint::text_width(t, sc) - 3 * sc), y, t, sc, r, g, b);
    };
    const int rh = l.row_h;
    const int x0 = l.list_x, x1 = l.list_x + l.col_w + l.gap;

    // The face, the class, Lv, Exp: two rows' height.
    {
        const int h = 2 * rh - 2 * u;
        p.fill(x0, l.list_y, l.col_w, h, 24, 27, 38);
        const int face = portrait::kSize;
        const int pscale = std::max(1, (h - 8 * u) / face);
        const int face_px = face * pscale;
        const int fx = x0 + 4 * u, fy = l.list_y + (h - face_px) / 2;
        p.frame(fx - u, fy - u, face_px + 2 * u, face_px + 2 * u, u, 44, 48, 62);
        if (const portrait::Picture* pic = portrait::of(hero)) {
            for (int py = 0; py < face; ++py)
                for (int px = 0; px < face;) {
                    const std::uint32_t c = pic->pixels[std::size_t(py) * face + px];
                    int end = px + 1;
                    while (end < face && pic->pixels[std::size_t(py) * face + end] == c) ++end;
                    if ((c >> 24) != 0u)
                        p.fill(fx + px * pscale, fy + py * pscale, (end - px) * pscale, pscale,
                               std::uint8_t((c >> 16) & 255u), std::uint8_t((c >> 8) & 255u), std::uint8_t(c & 255u));
                    px = end;
                }
        }
        const int tx = fx + face_px + 5 * u, room = x0 + l.col_w - 3 * u - tx;
        int cs = 2 * u;
        while (cs > 1 && Paint::text_width(st.job.data(), cs) - 3 * cs > room) --cs;
        const int gap = std::max(u, (h - 7 * cs - 14 * u) / 4);
        int ty = l.list_y + gap;
        if (st.job[0] != '\0') p.text(tx, ty, st.job.data(), cs, kTextR, kTextG, kTextB);
        ty += 7 * cs + gap;
        p.text(tx, ty, "LV", u, kDimR, kDimG, kDimB);
        right(x0 + l.col_w - 4 * u, ty, num(st.level), u, kTextR, kTextG, kTextB);
        ty += 7 * u + gap;
        p.text(tx, ty, "EXP", u, kDimR, kDimG, kDimB);
        right(x0 + l.col_w - 4 * u, ty, num(st.exp), u, kTextR, kTextG, kTextB);
    }
    // HP and PP, the party panel's gauges.
    const auto gauge = [&](int y, std::int32_t now, std::int32_t most, const char* tag, std::uint8_t fr,
                           std::uint8_t fg, std::uint8_t fb) {
        const int h = rh - 2 * u;
        p.fill(x0, y, l.col_w, h, 24, 27, 38);
        const int ty = y + (h - 14 * u) / 2;
        p.text(x0 + 4 * u, ty, tag, u, kDimR, kDimG, kDimB);
        if (now < 0 || most <= 0) { right(x0 + l.col_w - 4 * u, ty, "--", u, kDimR, kDimG, kDimB); return; }
        std::snprintf(v, sizeof(v), "%d/%d", int(now), int(most));
        right(x0 + l.col_w - 4 * u, ty, v, u, kTextR, kTextG, kTextB);
        const int bw = l.col_w - 8 * u, gy = ty + 9 * u;
        p.fill(x0 + 4 * u, gy, bw, 5 * u, 44, 48, 62);
        p.fill(x0 + 4 * u, gy, int(std::int64_t(bw) * std::min(now, most) / most), 5 * u, fr, fg, fb);
    };
    gauge(l.list_y + 2 * rh, st.hp, st.max_hp, "HP", 104, 212, 120);
    gauge(l.list_y + 3 * rh, st.pp, st.max_pp, "PP", 96, 164, 240);
    // Attack, Defense, Agility, Luck.
    {
        const char* kStats[4] = {"ATTACK", "DEFENSE", "AGILITY", "LUCK"};
        const std::int32_t values[4] = {st.attack, st.defense, st.agility, st.luck};
        const int vs = std::max(1, std::min(2 * u, (rh - 6 * u) / 7));
        for (int i = 0; i < 4; ++i) {
            const int y = l.list_y + i * rh, h = rh - 2 * u;
            p.fill(x1, y, l.col_w, h, 24, 27, 38);
            p.text(x1 + 4 * u, y + (h - 7 * u) / 2, kStats[i], u, kDimR, kDimG, kDimB);
            right(x1 + l.col_w - 4 * u, y + (h - 7 * vs) / 2, num(values[i]), vs, kTextR, kTextG, kTextB);
        }
    }
    // The elements: a header row of gems and names, then four rows.
    {
        const int top = l.list_y + 4 * rh, h = l.list_y + l.list_h - top;
        const int rows = 5, th = h / rows;
        const int lw = Paint::text_width("RESIST", u) - 3 * u + 8 * u;
        const int ew = (l.list_w - lw) / kElements;
        const char* kElem[kElements] = {"VENUS", "MERCURY", "MARS", "JUPITER"};
        const char* kRows[4] = {"DJINN", "LV", "POWER", "RESIST"};
        int ns = u;
        while (ns > 1 && Paint::text_width("MERCURY", ns) - 3 * ns + 9 * u > ew - 4 * u) --ns;
        const int vs = std::max(1, std::min(2 * u, (th - 6 * u) / 7));
        for (int r = 0; r < rows; ++r) {
            const int y = top + r * th, ch = th - 2 * u;
            p.fill(x0, y, l.list_w, ch, 24, 27, 38);
            if (r > 0) p.text(x0 + 4 * u, y + (ch - 7 * u) / 2, kRows[r - 1], u, kDimR, kDimG, kDimB);
            for (int e = 0; e < kElements; ++e) {
                const std::size_t k = std::size_t(e);
                const int ex = x0 + lw + e * ew, xr = ex + ew - 4 * u;
                const std::uint8_t* c = kGem[e];
                if (r == 0) {
                    // A 7-unit gem, corners clipped, as the party panel's foot.
                    const int gx = xr - (Paint::text_width(kElem[e], ns) - 3 * ns) - 9 * u, gy = y + (ch - 7 * u) / 2;
                    p.fill(gx + u, gy, 5 * u, 7 * u, c[0], c[1], c[2]);
                    p.fill(gx, gy + u, 7 * u, 5 * u, c[0], c[1], c[2]);
                    right(xr, y + (ch - 7 * ns) / 2, kElem[e], ns, c[0], c[1], c[2]);
                    continue;
                }
                const char* t = v;
                if (r == 1) {
                    if (st.djinn_set[k] < 0 || st.djinn_owned[k] < 0) std::snprintf(v, sizeof(v), "--");
                    else std::snprintf(v, sizeof(v), "%d/%d", int(st.djinn_set[k]), int(st.djinn_owned[k]));
                } else {
                    t = num(r == 2 ? st.elem_level[k] : r == 3 ? st.power[k] : st.resist[k]);
                }
                right(xr, y + (ch - 7 * vs) / 2, t, vs, kTextR, kTextG, kTextB);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// One member's page, opened from the resting panel. The resting panel's
// colours and frame; the header (member_layout: the name, Back, the tabs);
// then the open tab. Items: every carried item in slot order, the
// cartridge's icon, its name, how many, and a gold E on an equipped one.
// Drawing only: what a tap or a key does is party_items.h's.
// Text as large as fits `room` px across (at most `scale`), from `x`, centred
// in a box `h` high from `y`.
inline void fit_text(const Paint& p, int x, int y, int h, int room, const char* s, int scale,
                     std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    int ns = std::max(1, scale);
    while (ns > 1 && Paint::text_width(s, ns) - 3 * ns > room) --ns;
    p.text(x, y + (h - 7 * ns) / 2, s, ns, r, g, b);
}

// Thor fork (2026-12-28): one Djinni, as the DJINN tab and the Trade pick
// draw it: its element's gem (the game's colours, dim while recovering), its
// name, and on the right Set / Standby / Recovery.
inline void draw_djinni(const Paint& p, int x, int y, int w, int h, const DjinniTile& t, int u) {
    static const std::uint8_t kGem[kElements][3] = {
        {240, 168, 48}, {72, 144, 248}, {232, 64, 48}, {176, 104, 232}};
    if (t.element < 0 || t.element >= kElements) return;
    const std::uint8_t* g = kGem[t.element];
    const bool resting = t.state == 2;
    const int gs = std::max(2 * u, std::min(h - 4 * u, 8 * u));
    const int gx = x + 3 * u, gy = y + (h - gs) / 2;
    p.fill(gx, gy, gs, gs, std::uint8_t(resting ? g[0] / 2 : g[0]), std::uint8_t(resting ? g[1] / 2 : g[1]),
           std::uint8_t(resting ? g[2] / 2 : g[2]));
    const char* label = t.state == 0 ? "SET" : t.state == 1 ? "STANDBY" : t.state == 2 ? "RECOVERY" : "";
    const int qs = std::max(1, 3 * u / 4);
    const int lw = Paint::text_width(label, qs) - 3 * qs;
    const int lx = x + w - 3 * u - lw, ty = y + (h - 7 * qs) / 2;
    if (t.state == 0) p.text(lx, ty, label, qs, 255, 214, 102);
    else p.text(lx, ty, label, qs, 128, 134, 150);
    if (t.name[0] != '\0') {
        const int nx = gx + gs + 3 * u, room = lx - 3 * u - nx;
        int ns = qs;
        while (ns > 1 && Paint::text_width(t.name.data(), ns) - 3 * ns > room) --ns;
        const std::uint8_t c = resting ? 160 : 236;
        p.text(nx, y + (h - 7 * ns) / 2, t.name.data(), ns, c, std::uint8_t(resting ? 164 : 238),
               std::uint8_t(resting ? 176 : 245));
    }
}

// The DJINN tab (djinn_layout): the member's Djinn, and the other members a
// Djinni is dragged to.
inline void compose_djinn(const Paint& p, const ItemsLayout& l, const DjinnPage& dj, const DjinnTargets& to,
                          int cursor) {
    if (dj.rows < 0) return;                         // not read: nothing invented
    const int u = l.unit;
    if (dj.rows == 0) {
        p.text(l.list_x + 4 * u, l.list_y + 4 * u, "NO DJINN", 2 * u, 128, 134, 150);
        return;
    }
    const DjinnLayout d = djinn_layout(p.pw, p.ph, dj.rows, to.members);
    for (int i = 0; i < d.rows; ++i) {
        int x = 0, y = 0;
        d.tile(i, &x, &y);
        if (i == cursor) highlight_cell(p, x, y, d.col_w, d.row_h - d.gap, u);
        else p.fill(x, y, d.col_w, d.row_h - d.gap, 24, 27, 38);
        draw_djinni(p, x, y, d.col_w, d.row_h - d.gap, dj.tile[std::size_t(i)], u);
    }
    if (d.members <= 0) return;
    const int ly = l.list_y + l.list_h - l.back_h;
    fit_text(p, d.mem_x + 2 * u, ly, l.back_h, d.mem_w - 4 * u, "DRAG HERE TO GIVE", 3 * u / 4, 128, 134, 150);
    for (int i = 0; i < d.members; ++i) {
        const PickMember& mm = to.member[std::size_t(i)];
        const int y = d.member_y(i);
        p.fill(d.mem_x, y, d.mem_w, d.mem_h, 24, 27, 38);
        p.frame(d.mem_x, y, d.mem_w, d.mem_h, std::max(1, u / 2), 44, 48, 62);
        fit_text(p, d.mem_x + 4 * u, y, d.mem_h, d.mem_w - 8 * u, mm.name.data(), 3 * u / 2, 236, 238, 245);
    }
}

// The pick over the list (Pick, pick_layout).
inline void compose_pick(const Paint& p, const Pick& pk) {
    if (pk.kind == PickKind::None) return;
    const PickLayout k = pick_layout(p.pw, p.ph, pk);
    const int u = std::max(1, p.pw / 256), rule = std::max(1, u / 2);
    p.fill(k.x, k.y, k.w, k.h, 16, 18, 26);
    p.frame(k.x, k.y, k.w, k.h, rule, 255, 214, 102);
    fit_text(p, k.x + 4 * u, k.y + u, k.title_h, k.w - 8 * u, pk.title.data(), 3 * u / 2, 255, 214, 102);
    if (pk.kind == PickKind::Djinni && pk.lines > 0) {
        // A line is a head (a member and class) or an indented detail whose
        // parts stand two spaces apart ("  HP 77>86  PP 27>30"). A detail
        // too wide breaks between parts, the rest indented the same, so the
        // text keeps the largest scale whose lines fit (Set's stats line is
        // 25 characters: at one scale it did not fit and went to the smallest).
        const int lines = std::min<int>(pk.lines, kPreviewLines);
        struct Piece { int line, from, len, indent; };
        std::array<Piece, 4 * kPreviewLines> piece{};
        int pieces = 0;
        const auto wrap = [&](int ls) {
            pieces = 0;
            bool fit = true;
            const auto wide = [&](int chars) { return chars * 8 * ls - 3 * ls > k.text_w; };
            const auto add = [&](int line, int from, int len, int indent) {
                if (pieces < int(piece.size())) piece[std::size_t(pieces++)] = Piece{line, from, len, indent};
                if (wide(indent + len)) fit = false;
            };
            for (int i = 0; i < lines; ++i) {
                const char* t = pk.line[std::size_t(i)].data();
                int n = 0;
                while (t[n] != '\0') ++n;
                int indent = 0;
                while (indent < n && t[indent] == ' ') ++indent;
                if (indent == 0 || !wide(n)) { add(i, indent, n - indent, indent); continue; }
                int from = indent, end = indent;      // the piece so far: [from, end)
                for (int at = indent; at <= n;) {
                    int next = at;                     // this part: [at, next)
                    while (next < n && !(t[next] == ' ' && next + 1 < n && t[next + 1] == ' ')) ++next;
                    if (end > from && wide(indent + next - from)) { add(i, from, end - from, indent); from = at; }
                    end = next;
                    at = next + 2;
                }
                if (end > from) add(i, from, end - from, indent);
            }
            return fit && pieces * 10 * ls <= k.text_h;
        };
        int ls = std::max(1, u);
        while (ls > 1 && !wrap(ls)) --ls;
        if (ls == 1) wrap(1);
        for (int i = 0; i < pieces; ++i) {
            const Piece& pc = piece[std::size_t(i)];
            char buf[kPreviewChars + 1] = {};
            int o = 0;
            for (int c = 0; c < pc.indent && o < kPreviewChars; ++c) buf[o++] = ' ';
            for (int c = 0; c < pc.len && o < kPreviewChars; ++c) buf[o++] = pk.line[std::size_t(pc.line)][std::size_t(pc.from + c)];
            const bool head = pc.indent == 0;
            p.text(k.text_x + 2 * u, k.text_y + i * 10 * ls, buf, ls, std::uint8_t(head ? 236 : 170),
                   std::uint8_t(head ? 238 : 176), std::uint8_t(head ? 245 : 190));
        }
    }
    for (int i = 0; i < k.boxes; ++i) {
        const PickBox& b = k.box[std::size_t(i)];
        if (b.hit == PickHit::Tile) {
            if (i == pk.cursor) highlight_cell(p, b.x, b.y, b.w, b.h, u);
            else p.fill(b.x, b.y, b.w, b.h, 24, 27, 38);
            draw_djinni(p, b.x, b.y, b.w, b.h, pk.tiles.tile[std::size_t(b.index)], u);
            continue;
        }
        const bool gold = b.hit == PickHit::Confirm || b.hit == PickHit::Cancel || b.hit == PickHit::Alt ||
                          (b.hit == PickHit::Member && pk.member[std::size_t(b.index)].on);
        if (i == pk.cursor) highlight_cell(p, b.x, b.y, b.w, b.h, u);
        else p.fill(b.x, b.y, b.w, b.h, 24, 27, 38);
        p.frame(b.x, b.y, b.w, b.h, rule, gold ? 255 : 44, gold ? 214 : 48, gold ? 102 : 62);
        if (b.hit == PickHit::Member) {
            const PickMember& mm = pk.member[std::size_t(b.index)];
            const bool two = b.h >= 20 * u && mm.max_hp > 0;
            const int nh = two ? b.h / 2 : b.h;
            fit_text(p, b.x + 4 * u, b.y + (two ? u : 0), nh, b.w - 8 * u, mm.name.data(), 3 * u / 2, 236, 238, 245);
            if (two) {
                char st[48];
                std::snprintf(st, sizeof(st), "HP %d/%d  PP %d/%d", int(mm.hp), int(mm.max_hp), int(mm.pp),
                              int(mm.max_pp));
                fit_text(p, b.x + 4 * u, b.y + nh - u, b.h - nh, b.w - 8 * u, st, 3 * u / 4,
                         mm.hp == 0 ? 232 : 128, mm.hp == 0 ? 96 : 134, mm.hp == 0 ? 96 : 150);
            }
        } else {
            const char* t = b.hit == PickHit::Confirm ? pk.confirm.data()
                          : b.hit == PickHit::Alt   ? pk.alt.data()
                                                    : "CANCEL";
            p.text(b.x + (b.w - Paint::text_width(t, u) + 3 * u) / 2, b.y + (b.h - 7 * u) / 2, t, u, 255, 214, 102);
        }
    }
}

// The result line (result_layout), while there is one.
inline void compose_result(const Paint& p, const Items& it) {
    if (it.result[0] == '\0' || it.pick.kind != PickKind::None) return;
    const ResultLayout r = result_layout(p.pw, p.ph);
    const int u = std::max(1, p.pw / 256);
    const bool ok = it.result_ok == 1;
    p.fill(r.x, r.y, r.w, r.h, std::uint8_t(ok ? 22 : 52), std::uint8_t(ok ? 46 : 24), std::uint8_t(ok ? 32 : 28));
    p.frame(r.x, r.y, r.w, r.h, std::max(1, u / 2), 255, 214, 102);
    fit_text(p, r.x + 4 * u, r.y, r.h, r.w - 8 * u, it.result.data(), 3 * u / 2, 236, 238, 245);
}

inline void compose_items_page(const Paint& p, const Items* it);
// The member page, then (Thor fork) the pick over it and the result line.
inline void compose_items(const Paint& p, const Items* it) {
    compose_items_page(p, it);
    if (it == nullptr) return;
    compose_pick(p, it->pick);
    compose_result(p, *it);
}

inline void compose_items_page(const Paint& p, const Items* it) {
    constexpr std::uint8_t kBgR = 16, kBgG = 18, kBgB = 26;
    constexpr std::uint8_t kEdgeR = 255, kEdgeG = 214, kEdgeB = 102;
    constexpr std::uint8_t kDimR = 128, kDimG = 134, kDimB = 150;
    constexpr std::uint8_t kTextR = 236, kTextG = 238, kTextB = 245;
    const MemberLayout m = member_layout(p.pw, p.ph);
    const ItemsLayout& l = m.l;
    const int u = l.unit;
    p.fill(0, 0, p.pw, p.ph, kBgR, kBgG, kBgB);
    p.frame(0, 0, p.pw, p.ph, u, kEdgeR, kEdgeG, kEdgeB);

    // Row 1: the member's name in its box, and Back.
    const char* who = it != nullptr ? it->name.data() : "";
    p.fill(m.name_x, m.name_y, m.name_w, m.name_h, 24, 27, 38);
    p.frame(m.name_x, m.name_y, m.name_w, m.name_h, std::max(1, u / 2), 44, 48, 62);
    int name_room = m.name_w - 8 * u;
    if (it != nullptr && it->members > 1 && it->member_at >= 0) {
        // Where the member is in the party, between the swipe's two arrows.
        char at[16];
        std::snprintf(at, sizeof(at), "%d/%d", int(it->member_at) + 1, int(it->members));
        const int aw = Paint::text_width(at, u) - 3 * u;
        const int ah = 7 * u, cy = m.name_y + m.name_h / 2;
        const int right = m.name_x + m.name_w - 4 * u;
        const int tri = 4 * u;
        const auto arrow = [&](int x0, bool point_right) {
            for (int dx = 0; dx < tri; ++dx) {
                const int half = (ah / 2) * (point_right ? tri - dx : dx + 1) / tri;
                p.fill(x0 + dx, cy - half, 1, 2 * half + 1, kDimR, kDimG, kDimB);
            }
        };
        arrow(right - tri, true);
        const int ax = right - tri - 2 * u - aw;
        p.text(ax, cy - ah / 2, at, u, kDimR, kDimG, kDimB);
        arrow(ax - 2 * u - tri, false);
        name_room = ax - 2 * u - tri - 4 * u - (m.name_x + 4 * u);
    }
    if (who[0] != '\0') {
        int ns = std::max(1, std::min(3 * u / 2, (m.name_h - 2 * u) / 7));
        while (ns > 1 && Paint::text_width(who, ns) - 3 * ns > name_room) --ns;
        p.text(m.name_x + 4 * u, m.name_y + (m.name_h - 7 * ns) / 2, who, ns, kTextR, kTextG, kTextB);
    }
    p.fill(l.back_x, l.back_y, l.back_w, l.back_h, 24, 27, 38);
    p.frame(l.back_x, l.back_y, l.back_w, l.back_h, std::max(1, u / 2), kEdgeR, kEdgeG, kEdgeB);
    p.text(l.back_x + (l.back_w - Paint::text_width("BACK", u) + 3 * u) / 2,
           l.back_y + (l.back_h - 7 * u) / 2, "BACK", u, kEdgeR, kEdgeG, kEdgeB);

    // Row 2: the tabs, the open one gold.
    const MemberTab tab = it != nullptr ? it->tab : MemberTab::Items;
    for (int i = 0; i < kMemberTabs; ++i) {
        const bool on = int(tab) == i;
        const int tx = m.tab_x[std::size_t(i)], tw = m.tab_w[std::size_t(i)];
        const int ls = m.label_scale;
        p.fill(tx, m.tab_y, tw, m.tab_h, 24, 27, 38);
        p.frame(tx, m.tab_y, tw, m.tab_h, std::max(1, u / 2), on ? kEdgeR : 44, on ? kEdgeG : 48, on ? kEdgeB : 62);
        p.text(tx + (tw - Paint::text_width(kMemberTabNames[i], ls) + 3 * ls) / 2, m.tab_y + (m.tab_h - 7 * ls) / 2,
               kMemberTabNames[i], ls, on ? kEdgeR : kDimR, on ? kEdgeG : kDimG, on ? kEdgeB : kDimB);
    }

    if (it == nullptr) return;
    if (tab == MemberTab::Equipment) { compose_equipment(p, l, it->equip); return; }
    if (tab == MemberTab::Psynergy) { compose_psynergy(p, l, it->psy, it->cursor); return; }
    if (tab == MemberTab::Status) { compose_status(p, l, it->status, it->hero); return; }
    if (tab == MemberTab::Djinn) { compose_djinn(p, l, it->djinn, it->djinn_targets, it->cursor); return; }
    if (it == nullptr || it->rows < 0) return;      // not read: nothing invented
    if (it->rows == 0) {
        p.text(l.list_x + 4 * u, l.list_y + 4 * u, "NO ITEMS", 2 * u, kDimR, kDimG, kDimB);
        return;
    }
    const int iscale = std::max(1, (l.row_h - 4 * u) / kIconSize);
    const int icon_px = kIconSize * iscale;
    for (int i = 0; i < std::min<int>(it->rows, kItemSlots); ++i) {
        const ItemRow& r = it->row[std::size_t(i)];
        int x = 0, y = 0;
        l.cell(i, &x, &y);
        if (i == it->cursor) highlight_cell(p, x, y, l.col_w, l.row_h - 2 * u, u);
        else p.fill(x, y, l.col_w, l.row_h - 2 * u, 24, 27, 38);
        const int ix = x + 3 * u, iy = y + (l.row_h - 2 * u - icon_px) / 2;
        if (r.has_icon) {
            for (int py = 0; py < kIconSize; ++py)
                for (int px = 0; px < kIconSize;) {
                    const std::uint32_t c = r.icon[std::size_t(py) * kIconSize + px];
                    int end = px + 1;
                    while (end < kIconSize && r.icon[std::size_t(py) * kIconSize + end] == c) ++end;
                    if ((c >> 24) != 0u)
                        p.fill(ix + px * iscale, iy + py * iscale, (end - px) * iscale, iscale,
                               std::uint8_t((c >> 16) & 255u), std::uint8_t((c >> 8) & 255u),
                               std::uint8_t(c & 255u));
                    px = end;
                }
        }
        if (r.equipped == 1) {
            // The game's own mark: an E on the icon's lower right.
            const int es = std::max(1, iscale - 1);
            const int ex = ix + icon_px - 7 * es, ey = iy + icon_px - 9 * es;
            p.fill(ex, ey, 7 * es, 9 * es, 24, 16, 16);
            p.text(ex + es, ey + es, "E", es, kEdgeR, kEdgeG, kEdgeB);
        }
        // How many, right-aligned, where the game carries more than one.
        char qty[16] = "";
        if (r.count > 1) std::snprintf(qty, sizeof(qty), "%d", int(r.count));
        const int qscale = 3 * u / 4 > 0 ? 3 * u / 4 : 1;
        const int qw = Paint::text_width(qty, qscale);
        const int ty = y + (l.row_h - 2 * u - 7 * qscale) / 2;
        if (qty[0] != '\0')
            p.text(x + l.col_w - 3 * u - qw, ty, qty, qscale, kTextR, kTextG, kTextB);
        // The name, as large as fits beside the icon and the count.
        if (r.name[0] != '\0') {
            const int nx = ix + icon_px + 3 * u;
            const int room = x + l.col_w - 3 * u - (qw ? qw + 3 * u : 0) - nx;
            int ns = qscale;
            while (ns > 1 && Paint::text_width(r.name.data(), ns) - 3 * ns > room) --ns;
            p.text(nx, y + (l.row_h - 2 * u - 7 * ns) / 2, r.name.data(), ns,
                   kTextR, kTextG, kTextB);
        }
    }
}

// The Trackers page (Content::Trackers): tabs and Back as the member page
// has them, then the Djinn by element or the treasure lists.
inline void compose_trackers(const Paint& p, const Trackers* tr) {
    constexpr std::uint8_t kBgR = 16, kBgG = 18, kBgB = 26;
    constexpr std::uint8_t kEdgeR = 255, kEdgeG = 214, kEdgeB = 102;
    constexpr std::uint8_t kDimR = 128, kDimG = 134, kDimB = 150;
    constexpr std::uint8_t kTextR = 236, kTextG = 238, kTextB = 245;
    // The resting panel's gem colours: Venus, Mercury, Mars, Jupiter.
    static const std::uint8_t kGem[kElements][3] = {
        {240, 168, 48}, {72, 144, 248}, {232, 64, 48}, {176, 104, 232}};
    static const char* const kElementName[kElements] = {"VENUS", "MERCURY", "MARS", "JUPITER"};
    const int per = tr != nullptr ? tr->per_element : -1;
    const TrackersLayout t = trackers_layout(p.pw, p.ph, per, tr != nullptr ? tr->columns : 1);
    const ItemsLayout& l = t.l;
    const int u = l.unit;
    p.fill(0, 0, p.pw, p.ph, kBgR, kBgG, kBgB);
    p.frame(0, 0, p.pw, p.ph, u, kEdgeR, kEdgeG, kEdgeB);
    const int tab = tr != nullptr ? tr->tab : 0;
    for (int i = 0; i < kTrackerTabs; ++i) {
        const bool on = tab == i;
        const int tx = t.tab_x[std::size_t(i)], tw = t.tab_w[std::size_t(i)];
        if (on) p.fill(tx, t.tab_y, tw, t.tab_h, 24, 27, 38);
        p.frame(tx, t.tab_y, tw, t.tab_h, std::max(1, u / 2), on ? kEdgeR : 44, on ? kEdgeG : 48, on ? kEdgeB : 62);
        const int lx = tx + (tw - Paint::text_width(kTrackerTabNames[i], t.label_scale) + 3 * t.label_scale) / 2;
        p.text(lx, t.tab_y + (t.tab_h - 7 * t.label_scale) / 2, kTrackerTabNames[i], t.label_scale,
               on ? kEdgeR : kDimR, on ? kEdgeG : kDimG, on ? kEdgeB : kDimB);
    }
    p.fill(l.back_x, l.back_y, l.back_w, l.back_h, 24, 27, 38);
    p.frame(l.back_x, l.back_y, l.back_w, l.back_h, std::max(1, u / 2), kEdgeR, kEdgeG, kEdgeB);
    p.text(l.back_x + (l.back_w - Paint::text_width("BACK", u) + 3 * u) / 2,
           l.back_y + (l.back_h - 7 * u) / 2, "BACK", u, kEdgeR, kEdgeG, kEdgeB);
    if (tr == nullptr) return;
    char line[160];

    if (tab == 0) {
        if (per <= 0) return;                            // not read: nothing invented
        // The count beside the tabs.
        int found = 0;
        for (int e = 0; e < kElements; ++e)
            for (int i = 0; i < per; ++i) found += int((tr->have[std::size_t(e)] >> i) & 1u);
        std::snprintf(line, sizeof(line), "%d/%d", found, kElements * per);
        p.text(t.count_x, t.tab_y + (t.tab_h - 7 * t.label_scale) / 2, line, t.label_scale, kTextR, kTextG, kTextB);
        for (int e = 0; e < kElements; ++e) {
            const std::uint8_t* c = kGem[e];
            const int y0 = t.section_y(e);
            int n = 0;
            for (int i = 0; i < per; ++i) n += int((tr->have[std::size_t(e)] >> i) & 1u);
            std::snprintf(line, sizeof(line), "%s %d/%d", kElementName[e], n, per);
            p.text(t.grid_x, y0 + (t.head_h - 7 * t.head_scale) / 2, line, t.head_scale, c[0], c[1], c[2]);
            for (int i = 0; i < per; ++i) {
                const int slot = e * per + i;
                const int cx = t.grid_x + (i % std::max(1, tr->columns)) * t.cell;
                const int cy = y0 + t.head_h + (i / std::max(1, tr->columns)) * t.cell;
                const bool bright = (tr->have[std::size_t(e)] >> i) & 1u;
                const int inset = std::max(1, u / 2);
                if (slot == tr->picked)
                    p.frame(cx, cy, t.cell, t.cell, std::max(1, u / 2), kEdgeR, kEdgeG, kEdgeB);
                const int shown = tr->shows[std::size_t(slot)];
                const bool picture = tr->pictures && shown >= 0 && shown < kElements &&
                                     tr->picture[std::size_t(shown)].width > 0 && (bright || tr->show_all);
                if (!picture) {
                    p.frame(cx + 2 * inset, cy + 2 * inset, t.cell - 4 * inset, t.cell - 4 * inset,
                            std::max(1, u / 4), 44, 48, 62);
                    const int qs = std::max(1, t.cell / 24);
                    p.text(cx + (t.cell - 5 * qs) / 2, cy + (t.cell - 7 * qs) / 2, bright ? "*" : "?", qs,
                           bright ? c[0] : kDimR, bright ? c[1] : kDimG, bright ? c[2] : kDimB);
                    continue;
                }
                const TrackerPicture& pic = tr->picture[std::size_t(shown)];
                const int scale = std::max(1, (t.cell - 2 * inset) / std::max(pic.width, pic.height));
                const int px0 = cx + (t.cell - pic.width * scale) / 2, py0 = cy + (t.cell - pic.height * scale) / 2;
                for (int py = 0; py < pic.height; ++py)
                    for (int px = 0; px < pic.width;) {
                        const std::uint32_t col = pic.pixels[std::size_t(py) * kTrackerPicture + px];
                        int end = px + 1;
                        while (end < pic.width && pic.pixels[std::size_t(py) * kTrackerPicture + end] == col) ++end;
                        if (col) {
                            unsigned r = (col >> 16) & 255u, g = (col >> 8) & 255u, b = col & 255u;
                            if (!bright) { r = r * 3 / 10; g = g * 3 / 10; b = b * 3 / 10; }
                            p.fill(px0 + px * scale, py0 + py * scale, (end - px) * scale, scale,
                                   std::uint8_t(r), std::uint8_t(g), std::uint8_t(b));
                        }
                        px = end;
                    }
            }
        }
        // The tapped Djinni: its name, then where it is found, wrapped.
        const int ds = t.detail_scale, chars = std::max(1, (l.list_w) / (8 * ds));
        if (tr->picked >= 0) {
            p.text(l.list_x, t.detail_y, tr->picked_name.data(), ds, kEdgeR, kEdgeG, kEdgeB);
            const int nw = Paint::text_width(tr->picked_name.data(), ds) + 8 * ds;
            const char* w = tr->picked_where.data();
            int len = 0;
            while (w[len]) ++len;
            // First line after the name, the rest below, broken at spaces.
            int first = std::max(0, (l.list_w - nw) / (8 * ds));
            int cut = std::min(len, first);
            if (cut < len) { int k = cut; while (k > 0 && w[k] != ' ') --k; if (k > 0) cut = k; else cut = 0; }
            std::snprintf(line, sizeof(line), "%.*s", cut, w);
            p.text(l.list_x + nw, t.detail_y, line, ds, kTextR, kTextG, kTextB);
            while (cut < len && w[cut] == ' ') ++cut;
            std::snprintf(line, sizeof(line), "%.*s", std::min(len - cut, chars), w + cut);
            p.text(l.list_x, t.detail_y + 9 * ds, line, ds, kTextR, kTextG, kTextB);
        } else {
            p.text(l.list_x, t.detail_y, "TAP A DJINNI FOR ITS NAME AND WHERE IT IS FOUND", ds, kDimR, kDimG, kDimB);
        }
        return;
    }

    // TREASURE.
    if (tr->places < 0) return;
    const int ts = t.text_scale;
    std::snprintf(line, sizeof(line), "%s %d/%d", tr->chests_only ? "CHESTS" : "", tr->total_done, tr->total);
    p.text(t.count_x, t.tab_y + (t.tab_h - 7 * t.label_scale) / 2, line[0] == ' ' ? line + 1 : line, t.label_scale,
           kTextR, kTextG, kTextB);
    const int pages = std::max(1, (tr->places + t.per_page - 1) / t.per_page);
    const int page = std::clamp(int(tr->page), 0, pages - 1);
    for (int r = 0; r < t.per_page; ++r) {
        const int i = page * t.per_page + r;
        if (i >= tr->places) break;
        const TrackerPlace& pl = tr->place[std::size_t(i)];
        const int y = l.list_y + r * t.place_row_h;
        const bool chosen = i == tr->chosen, here = i == tr->here;
        const bool all = pl.count > 0 && pl.done >= pl.count;
        p.fill(l.list_x, y, t.place_w, t.place_row_h - u, chosen ? 40 : 24, chosen ? 44 : 27, chosen ? 60 : 38);
        if (chosen) p.frame(l.list_x, y, t.place_w, t.place_row_h - u, std::max(1, u / 2), kEdgeR, kEdgeG, kEdgeB);
        std::snprintf(line, sizeof(line), "%d/%d", int(pl.done), int(pl.count));
        const int cw = Paint::text_width(line, ts);
        const int ty = y + (t.place_row_h - u - 7 * ts) / 2;
        p.text(l.list_x + t.place_w - 2 * u - cw, ty, line, ts, all ? kDimR : kTextR, all ? kDimG : kTextG,
               all ? kDimB : kTextB);
        const int room = std::max(0, (t.place_w - 5 * u - cw) / (8 * ts));
        char name[2 * kNameChars + 1];
        std::snprintf(name, sizeof(name), "%.*s", room, pl.name.data());
        p.text(l.list_x + 2 * u, ty, name, ts, here ? kEdgeR : all ? kDimR : kTextR,
               here ? kEdgeG : all ? kDimG : kTextG, here ? kEdgeB : all ? kDimB : kTextB);
    }
    // Arrows: < page/pages >, each half a tap target.
    p.fill(l.list_x, t.arrows_y, t.place_w, t.arrows_h, 24, 27, 38);
    std::snprintf(line, sizeof(line), "%d/%d", page + 1, pages);
    const int ay = t.arrows_y + (t.arrows_h - 7 * ts) / 2;
    p.text(l.list_x + (t.place_w - Paint::text_width(line, ts)) / 2, ay, line, ts, kTextR, kTextG, kTextB);
    p.text(l.list_x + 3 * u, ay, "<", ts, page > 0 ? kEdgeR : 64, page > 0 ? kEdgeG : 68, page > 0 ? kEdgeB : 84);
    p.text(l.list_x + t.place_w - 3 * u - 5 * ts, ay, ">", ts, page + 1 < pages ? kEdgeR : 64,
           page + 1 < pages ? kEdgeG : 68, page + 1 < pages ? kEdgeB : 84);
    // The chosen place's treasures: taken ones dim with an x.
    if (tr->chosen < 0 || tr->chosen >= tr->places) {
        p.text(t.list2_x, l.list_y, "TAP A PLACE", ts, kDimR, kDimG, kDimB);
        return;
    }
    const TrackerPlace& pl = tr->place[std::size_t(tr->chosen)];
    std::snprintf(line, sizeof(line), "%s %d/%d", pl.name.data(), int(pl.done), int(pl.count));
    p.text(t.list2_x, l.list_y + (t.place_row_h - u - 7 * ts) / 2, line, ts, kEdgeR, kEdgeG, kEdgeB);
    const int top = l.list_y + t.place_row_h;
    const int fit = std::max(1, (p.ph - 3 * u - top) / t.treasure_row_h);
    const int cols = tr->treasures > fit ? 2 : 1;
    const int col_w = (t.list2_w - (cols - 1) * 2 * u) / cols;
    for (int i = 0; i < tr->treasures && i < cols * fit; ++i) {
        const TrackerTreasure& tt = tr->treasure[std::size_t(i)];
        const int x = t.list2_x + (i / fit) * (col_w + 2 * u), y = top + (i % fit) * t.treasure_row_h;
        std::snprintf(line, sizeof(line), "%s %.*s", tt.got ? "X" : "-", std::max(0, col_w / (8 * ts) - 2),
                      tt.what.data());
        p.text(x, y, line, ts, tt.got ? kDimR : kTextR, tt.got ? kDimG : kTextG, tt.got ? kDimB : kTextB);
    }
}

// The room map page (room_layout): the place name and Back as the other
// pages' header, the room below at its whole number, centred where all of it
// fits and otherwise the window room_panel.h chose around the leader, and
// the leader as the world map's marker. Every room pixel is `scale` page
// pixels square, and the page is the screen's own size, so it stays square
// on the glass.
inline void compose_room(const Paint& p, const Room* r) {
    constexpr std::uint8_t kBgR = 16, kBgG = 18, kBgB = 26;
    constexpr std::uint8_t kEdgeR = 255, kEdgeG = 214, kEdgeB = 102;
    constexpr std::uint8_t kTextR = 236, kTextG = 238, kTextB = 245;
    const RoomLayout l = room_layout(p.pw, p.ph);
    const int u = l.unit;
    p.fill(0, 0, p.pw, p.ph, kBgR, kBgG, kBgB);
    p.frame(0, 0, p.pw, p.ph, u, kEdgeR, kEdgeG, kEdgeB);
    if (r != nullptr && r->name[0] != '\0') {
        char place[2 * kNameChars + 1];
        std::snprintf(place, sizeof(place), "%.*s", std::max(0, (l.back_x - 6 * u) / (8 * u)), r->name.data());
        p.text(3 * u, l.back_y + (l.back_h - 7 * u) / 2, place, u, kTextR, kTextG, kTextB);
    }
    p.fill(l.back_x, l.back_y, l.back_w, l.back_h, 24, 27, 38);
    p.frame(l.back_x, l.back_y, l.back_w, l.back_h, std::max(1, u / 2), kEdgeR, kEdgeG, kEdgeB);
    p.text(l.back_x + (l.back_w - Paint::text_width("BACK", u) + 3 * u) / 2,
           l.back_y + (l.back_h - 7 * u) / 2, "BACK", u, kEdgeR, kEdgeG, kEdgeB);
    if (r == nullptr || r->rgb == nullptr || r->w <= 0 || r->h <= 0) return;
    const int k = std::max(1, r->scale);
    const int ww = std::min(r->w * k, l.area_w), wh = std::min(r->h * k, l.area_h);
    const int x0 = l.area_x + (l.area_w - ww) / 2, y0 = l.area_y + (l.area_h - wh) / 2;
    for (int y = 0; y < wh; ++y) {
        std::uint8_t* out = p.rgb + (std::size_t(y0 + y) * p.pw + x0) * 3u;
        // A scaled room row repeats the one above it k - 1 times in k.
        if (y > 0 && (r->vy + y) / k == (r->vy + y - 1) / k) {
            std::memcpy(out, out - std::size_t(p.pw) * 3u, std::size_t(ww) * 3u);
            continue;
        }
        const std::uint8_t* src = r->rgb + std::size_t(std::min(r->h - 1, (r->vy + y) / k)) * r->w * 3u;
        for (int x = 0; x < ww; ++x) {
            const std::uint8_t* c = src + std::size_t(std::min(r->w - 1, (r->vx + x) / k)) * 3u;
            out[x * 3] = c[0];
            out[x * 3 + 1] = c[1];
            out[x * 3 + 2] = c[2];
        }
    }
    if (r->marker) {
        // The feet's room pixel, at the middle of its scaled square.
        const int cx = x0 + r->mx * k + k / 2 - r->vx, cy = y0 + r->my * k + k / 2 - r->vy - 2 * u;
        const int fill = std::max(5, 3 * u / 2), rim = fill + std::max(3, u / 2);
        for (int dy = -rim; dy <= rim; ++dy)
            for (int dx = -rim; dx <= rim; ++dx) {
                const int px = cx + dx, py = cy + dy, d2 = dx * dx + dy * dy;
                if (px < x0 || py < y0 || px >= x0 + ww || py >= y0 + wh) continue;   // the room's window only
                if (d2 <= fill * fill) p.dot(px, py, 255, 60, 60);
                else if (d2 <= rim * rim) p.dot(px, py, 24, 16, 16);
            }
    }
}

// ---------------------------------------------------------------------------
// The battle page (Battle above). One geometry for the composer and the
// hit-test (battle_menu.h), on the screen's own canvas as the room page is:
// on the Thor 1240x1080, unit 5, Back 200x70 (as big as Back is on any page),
// every button, row and card at least that tall (owner's floor, 2026-12-28).
// A box's touch area reaches halfway across the gap to its neighbour.
struct BattleBox {
    int x = 0, y = 0, w = 0, h = 0;
    bool in(int px, int py, int slack = 0) const {
        return px >= x - slack && py >= y - slack && px < x + w + slack && py < y + h + slack;
    }
};
inline bool battle_picker(BattleStep s) {
    return s == BattleStep::Psynergy || s == BattleStep::Djinn || s == BattleStep::Summon || s == BattleStep::Item;
}
struct BattleLayout {
    int unit = 1, gap = 1;
    BattleBox back, head, area;
    int cols = 1, rows = 1;                  // the middle's buttons or rows on a page
    std::array<BattleBox, kBattlePerPage> cell{};
    int cells = 0, first = 0, pages = 1, page = 0;
    BattleBox prev, next;                    // a picker's page arrows (pages > 1)
    std::array<BattleBox, kBattleHeroes> card{};
    int cards = 0;
    int mirror_scale = 1;
    BattleBox mirror;                        // Wait: the game's interface
    int entry_at(int x, int y) const {
        for (int i = 0; i < cells; ++i)
            if (cell[std::size_t(i)].in(x, y, gap / 2)) return first + i;
        return -1;
    }
    int card_at(int x, int y) const {
        for (int i = 0; i < cards; ++i)
            if (card[std::size_t(i)].in(x, y, gap / 2)) return i;
        return -1;
    }
    bool on_back(int x, int y) const { return back.in(x, y, gap / 2) || (x >= back.x && y < back.y); }
};
inline BattleLayout battle_layout(int cw, int ch, const Battle& b) {
    BattleLayout l;
    const int u = l.unit = std::max(1, cw / 248);
    const int m = 3 * u, gap = l.gap = 3 * u;
    l.back = {cw - m - 40 * u, m, 40 * u, 14 * u};
    l.head = {m, m, l.back.x - gap - m, 14 * u};
    const int card_h = 56 * u, card_y = ch - m - card_h;
    l.cards = std::clamp<int>(b.heroes, 0, kBattleHeroes);
    if (l.cards > 0) {
        const int w = (cw - 2 * m - (l.cards - 1) * gap) / l.cards;
        for (int i = 0; i < l.cards; ++i) l.card[std::size_t(i)] = {m + i * (w + gap), card_y, w, card_h};
    }
    const int top = l.head.y + l.head.h + gap;
    l.area = {m, top, cw - 2 * m, card_y - gap - top};
    const int n = std::clamp<int>(b.entries, 0, kBattleEntries);
    const BattleStep s = b.step;
    if (s == BattleStep::Fight || s == BattleStep::Commands || (s == BattleStep::Target && !b.allies)) {
        // Buttons: three across (the Fight row, a hero's six commands); the
        // enemies four across.
        l.cols = s == BattleStep::Target ? std::clamp(n, 1, 4) : 3;
        l.rows = std::clamp((n + l.cols - 1) / l.cols, 1, kBattlePerPage / l.cols);
        const int bh = std::min(s == BattleStep::Target ? 30 * u : 40 * u,
                                (l.area.h - (l.rows - 1) * gap) / l.rows);
        const int bw = (l.area.w - (l.cols - 1) * gap) / l.cols;
        const int y0 = l.area.y + (l.area.h - (l.rows * bh + (l.rows - 1) * gap)) / 2;
        l.cells = std::min(n, l.cols * l.rows);
        for (int i = 0; i < l.cells; ++i)
            l.cell[std::size_t(i)] = {l.area.x + (i % l.cols) * (bw + gap), y0 + (i / l.cols) * (bh + gap), bw, bh};
    } else if (battle_picker(s)) {
        // Rows: two columns of six, down each column first as the game lists
        // them; page arrows along the foot when there is more than a page.
        l.cols = 2;
        l.rows = kBattlePerPage / 2;
        l.pages = std::max(1, (n + kBattlePerPage - 1) / kBattlePerPage);
        l.page = std::clamp<int>(b.page, 0, l.pages - 1);
        l.first = l.page * kBattlePerPage;
        l.cells = std::clamp(n - l.first, 0, kBattlePerPage);
        const int arrows = 14 * u;
        const int rh = (l.area.h - arrows - gap - (l.rows - 1) * gap) / l.rows;
        const int cw2 = (l.area.w - gap) / 2;
        for (int i = 0; i < l.cells; ++i)
            l.cell[std::size_t(i)] = {l.area.x + (i / l.rows) * (cw2 + gap), l.area.y + (i % l.rows) * (rh + gap),
                                      cw2, rh};
        const int ay = l.area.y + l.area.h - arrows;
        l.prev = {l.area.x, ay, 40 * u, arrows};
        l.next = {l.area.x + l.area.w - 40 * u, ay, 40 * u, arrows};
    }
    if (s == BattleStep::Wait) {
        const int rows = kViewH - kBattleMirrorTop;
        l.mirror_scale = std::max(1, std::min(l.area.w / kViewW, l.area.h / rows));
        const int w = kViewW * l.mirror_scale, h = rows * l.mirror_scale;
        l.mirror = {l.area.x + (l.area.w - w) / 2, l.area.y + (l.area.h - h) / 2, w, h};
    }
    return l;
}

// A 16x16 or 24x24 ARGB icon, rows of one colour merged into single fills.
inline void draw_battle_icon(const Paint& p, const BattleEntry& e, int x, int y, int scale) {
    const int n = e.icon_size;
    for (int py = 0; py < n; ++py)
        for (int px = 0; px < n;) {
            const std::uint32_t c = e.icon[std::size_t(py) * kBattleIcon + px];
            int end = px + 1;
            while (end < n && e.icon[std::size_t(py) * kBattleIcon + end] == c) ++end;
            if ((c >> 24) != 0u)
                p.fill(x + px * scale, y + py * scale, (end - px) * scale, scale, std::uint8_t((c >> 16) & 255u),
                       std::uint8_t((c >> 8) & 255u), std::uint8_t(c & 255u));
            px = end;
        }
}

inline void compose_battle(const Paint& p, const Battle* b) {
    constexpr std::uint8_t kBgR = 16, kBgG = 18, kBgB = 26;
    constexpr std::uint8_t kEdgeR = 255, kEdgeG = 214, kEdgeB = 102;
    constexpr std::uint8_t kTextR = 236, kTextG = 238, kTextB = 245;
    constexpr std::uint8_t kDimR = 128, kDimG = 134, kDimB = 150;
    constexpr std::uint8_t kCellR = 24, kCellG = 27, kCellB = 38;
    static const std::uint8_t kGem[kElements][3] = {
        {240, 168, 48}, {72, 144, 248}, {232, 64, 48}, {176, 104, 232}};
    p.fill(0, 0, p.pw, p.ph, kBgR, kBgG, kBgB);
    if (b == nullptr) return;
    const BattleLayout l = battle_layout(p.pw, p.ph, *b);
    const int u = l.unit;
    p.frame(0, 0, p.pw, p.ph, u, kEdgeR, kEdgeG, kEdgeB);
    const auto face = [&](int hero, int x, int y, int scale) {
        const int fs = portrait::kSize;
        p.frame(x - u, y - u, fs * scale + 2 * u, fs * scale + 2 * u, u, 44, 48, 62);
        const portrait::Picture* pic = portrait::of(hero);
        if (pic == nullptr || !pic->valid) return;
        for (int py = 0; py < fs; ++py)
            for (int px = 0; px < fs;) {
                const std::uint32_t c = pic->pixels[std::size_t(py) * fs + px];
                int end = px + 1;
                while (end < fs && pic->pixels[std::size_t(py) * fs + end] == c) ++end;
                if ((c >> 24) != 0u)
                    p.fill(x + px * scale, y + py * scale, (end - px) * scale, scale, std::uint8_t((c >> 16) & 255u),
                           std::uint8_t((c >> 8) & 255u), std::uint8_t(c & 255u));
                px = end;
            }
    };
    const auto box = [&](const BattleBox& c, bool hl, bool dim) {
        if (hl) highlight_cell(p, c.x, c.y, c.w, c.h, u);
        else {
            p.fill(c.x, c.y, c.w, c.h, kCellR, kCellG, kCellB);
            p.frame(c.x, c.y, c.w, c.h, std::max(1, u / 2), dim ? 36 : 52, dim ? 40 : 58, dim ? 52 : 76);
        }
    };
    const auto gem = [&](int x, int y, int e, int s) {
        if (e < 0 || e >= kElements) return;
        const std::uint8_t* c = kGem[e];
        p.fill(x + s, y, 5 * s, 7 * s, c[0], c[1], c[2]);
        p.fill(x, y + s, 7 * s, 5 * s, c[0], c[1], c[2]);
    };

    // The header: whose turn (gold) and the step, on one line; Back.
    {
        const BattleHero* turn = nullptr;
        for (int i = 0; i < b->heroes && i < kBattleHeroes; ++i)
            if (b->card[std::size_t(i)].hero == b->hero && b->hero >= 0) turn = &b->card[std::size_t(i)];
        const int big = u, small = std::max(1, 4 * u / 5);
        int tx = l.head.x + u;
        const int room = l.head.x + l.head.w - tx;
        if (turn != nullptr && turn->name[0] != '\0') {
            const int w = Paint::text_width(turn->name.data(), big) - 3 * big;
            p.text(tx, l.head.y + (l.head.h - 7 * big) / 2, turn->name.data(), big, kEdgeR, kEdgeG, kEdgeB);
            tx += w + 6 * u;
        }
        fit_text(p, tx, l.head.y + (7 * big - 7 * small) / 2, l.head.h, l.head.x + l.head.w - tx,
                 b->title.data(), small, kTextR, kTextG, kTextB);
        (void)room;
    }
    if (b->back) {
        p.fill(l.back.x, l.back.y, l.back.w, l.back.h, kCellR, kCellG, kCellB);
        p.frame(l.back.x, l.back.y, l.back.w, l.back.h, std::max(1, u / 2), kEdgeR, kEdgeG, kEdgeB);
        p.text(l.back.x + (l.back.w - Paint::text_width("BACK", u) + 3 * u) / 2,
               l.back.y + (l.back.h - 7 * u) / 2, "BACK", u, kEdgeR, kEdgeG, kEdgeB);
    }

    // The middle.
    const BattleStep s = b->step;
    if (s == BattleStep::Wait && b->mirror != nullptr) {
        const int k = l.mirror_scale;
        for (int y = 0; y < l.mirror.h; ++y) {
            std::uint8_t* out = p.rgb + (std::size_t(l.mirror.y + y) * p.pw + l.mirror.x) * 3u;
            if (y % k != 0) {
                std::memcpy(out, out - std::size_t(p.pw) * 3u, std::size_t(l.mirror.w) * 3u);
                continue;
            }
            const std::uint8_t* src = b->mirror + std::size_t(kBattleMirrorTop + y / k) * kViewW * 3u;
            for (int x = 0; x < l.mirror.w; ++x) {
                const std::uint8_t* c = src + std::size_t(x / k) * 3u;
                out[x * 3] = c[0]; out[x * 3 + 1] = c[1]; out[x * 3 + 2] = c[2];
            }
        }
    } else if (s == BattleStep::Status) {
        ItemsLayout il;
        il.unit = u;
        il.gap = 2 * u;
        il.list_x = l.area.x;
        il.list_y = l.area.y;
        il.list_w = l.area.w;
        il.col_w = (l.area.w - il.gap) / 2;
        il.row_h = l.area.h / 8;
        il.list_h = il.row_h * 8;
        compose_status(p, il, b->status, b->status_hero);
    } else if (s == BattleStep::Target && b->allies) {
        const char* say = "CHOOSE A HERO BELOW";
        p.text(l.area.x + (l.area.w - Paint::text_width(say, 4 * u / 5 + 1)) / 2,
               l.area.y + l.area.h / 2 - 3 * u, say, 4 * u / 5 + 1, kDimR, kDimG, kDimB);
    }
    // One label size for the step's cells: the largest every label fits at.
    const bool big = s == BattleStep::Fight || s == BattleStep::Commands;
    const int isc = std::max(1, 4 * u / 5);
    int label = big || s == BattleStep::Target ? 4 * u / 5 + 1 : 3 * u / 5 + 1;
    for (int i = 0; i < l.cells; ++i) {
        const BattleEntry& e = b->entry[std::size_t(l.first + i)];
        const BattleBox& c = l.cell[std::size_t(i)];
        const int lead = e.icon_size > 0 ? e.icon_size * isc + 4 * u : s == BattleStep::Djinn ? 11 * u : 0;
        const int vw = e.value[0] != '\0' ? Paint::text_width(e.value.data(), 3 * u / 5 + 1) + 3 * u
                     : s == BattleStep::Summon ? 4 * (14 * u) : 0;
        const int room = c.w - 8 * u - lead - vw;
        while (label > 1 && Paint::text_width(e.name.data(), label) - 3 * label > room) --label;
    }
    for (int i = 0; i < l.cells; ++i) {
        const int k = l.first + i;
        const BattleEntry& e = b->entry[std::size_t(k)];
        const BattleBox& c = l.cell[std::size_t(i)];
        box(c, b->highlight == k, e.dim != 0);
        int tx = c.x + 4 * u;
        if (e.icon_size > 0) {
            const int sz = e.icon_size * isc;
            draw_battle_icon(p, e, tx, c.y + (c.h - sz) / 2, isc);
            tx += sz + 4 * u;
        } else if (s == BattleStep::Djinn) {
            gem(tx, c.y + (c.h - 7 * u) / 2, e.element, u);
            tx += 11 * u;
        }
        const std::uint8_t tr = e.dim ? kDimR : (e.on ? kEdgeR : kTextR), tg = e.dim ? kDimG : (e.on ? kEdgeG : kTextG),
                           tb = e.dim ? kDimB : (e.on ? kEdgeB : kTextB);
        // The value on the right: PP, a count, a Djinni's state; a summon's
        // Djinn as gems and counts.
        int vx = c.x + c.w - 4 * u;
        const int vs = 3 * u / 5 + 1;
        if (s == BattleStep::Summon) {
            for (int el = kElements - 1; el >= 0; --el) {
                const int n = e.need[std::size_t(el)];
                if (n <= 0) continue;
                char t[4];
                std::snprintf(t, sizeof(t), "%d", n);
                vx -= Paint::text_width(t, vs) - 3 * vs;
                p.text(vx, c.y + (c.h - 7 * vs) / 2, t, vs, kGem[el][0], kGem[el][1], kGem[el][2]);
                vx -= 8 * vs + u;
                gem(vx, c.y + (c.h - 7 * vs) / 2, el, vs);
                vx -= 3 * u;
            }
        } else if (e.value[0] != '\0') {
            vx -= Paint::text_width(e.value.data(), vs) - 3 * vs;
            p.text(vx, c.y + (c.h - 7 * vs) / 2, e.value.data(), vs, e.dim ? kDimR : kTextR, e.dim ? kDimG : kTextG,
                   e.dim ? kDimB : kTextB);
            vx -= 3 * u;
        }
        fit_text(p, tx, c.y, c.h, vx - tx, e.name.data(), label, tr, tg, tb);
    }
    if (battle_picker(s) && l.pages > 1) {
        for (const BattleBox* a : {&l.prev, &l.next}) {
            p.fill(a->x, a->y, a->w, a->h, kCellR, kCellG, kCellB);
            p.frame(a->x, a->y, a->w, a->h, std::max(1, u / 2), kEdgeR, kEdgeG, kEdgeB);
            const char* t = a == &l.prev ? "<" : ">";
            p.text(a->x + (a->w - Paint::text_width(t, u) + 3 * u) / 2, a->y + (a->h - 7 * u) / 2, t, u,
                   kEdgeR, kEdgeG, kEdgeB);
        }
        char t[24];
        std::snprintf(t, sizeof(t), "PAGE %d/%d", l.page + 1, l.pages);
        p.text(l.area.x + (l.area.w - Paint::text_width(t, u) + 3 * u) / 2, l.prev.y + (l.prev.h - 7 * u) / 2, t, u,
               kTextR, kTextG, kTextB);
    }

    // The heroes: face, name, HP and PP with the party panel's gauges. Gold
    // round the one whose turn it is; the controller's highlight, or the
    // allies' target pick's marker, as on any cell.
    for (int i = 0; i < l.cards; ++i) {
        const BattleHero& h = b->card[std::size_t(i)];
        const BattleBox& c = l.card[std::size_t(i)];
        const bool hl = b->highlight == kBattleCardFocus + i;
        const bool pick = s == BattleStep::Target && b->allies && h.entry >= 0;
        if (hl) highlight_cell(p, c.x, c.y, c.w, c.h, u);
        else p.fill(c.x, c.y, c.w, c.h, pick ? 30 : kCellR, pick ? 34 : kCellG, pick ? 48 : kCellB);
        if (h.hero == b->hero && b->hero >= 0) p.frame(c.x, c.y, c.w, c.h, u, kEdgeR, kEdgeG, kEdgeB);
        else if (h.on) p.frame(c.x, c.y, c.w, c.h, std::max(1, u / 2), kEdgeR, kEdgeG, kEdgeB);
        if (h.hero < 0) continue;
        const int fscale = std::max(1, std::min((c.h / 2 - 4 * u) / portrait::kSize, (c.w / 3) / portrait::kSize));
        const int fx = c.x + 3 * u, fy = c.y + 3 * u;
        face(h.hero, fx, fy, fscale);
        const int nx = fx + portrait::kSize * fscale + 3 * u;
        fit_text(p, nx, fy, portrait::kSize * fscale, c.x + c.w - 3 * u - nx, h.name.data(), 3 * u / 5 + 1,
                 h.hero == b->hero ? kEdgeR : kTextR, h.hero == b->hero ? kEdgeG : kTextG,
                 h.hero == b->hero ? kEdgeB : kTextB);
        const int vs = 3 * u / 5 + 1;
        const auto gauge = [&](int y, std::int32_t now, std::int32_t most, const char* tag, std::uint8_t fr,
                               std::uint8_t fg, std::uint8_t fb) {
            char t[24];
            if (now < 0 || most <= 0) std::snprintf(t, sizeof(t), "%s --", tag);
            else std::snprintf(t, sizeof(t), "%s %d/%d", tag, int(now), int(most));
            fit_text(p, c.x + 3 * u, y, 7 * vs, c.w - 6 * u, t, vs, kTextR, kTextG, kTextB);
            if (now < 0 || most <= 0) return;
            const int bw = c.w - 6 * u, gy = y + 7 * vs + u;
            p.fill(c.x + 3 * u, gy, bw, 3 * u, 44, 48, 62);
            p.fill(c.x + 3 * u, gy, int(std::int64_t(bw) * std::min(now, most) / most), 3 * u, fr, fg, fb);
        };
        const int gy = fy + portrait::kSize * fscale + 3 * u;
        const int step = (c.y + c.h - 2 * u - gy) / 2;
        gauge(gy, h.hp, h.max_hp, "HP", 104, 212, 120);
        gauge(gy + step, h.pp, h.max_pp, "PP", 96, 164, 240);
    }

    // The game's refusal, its own window, over the cards (the list stays
    // whole to tap): the largest whole scale that fits their band.
    if (b->refusal != nullptr && l.cards > 0) {
        const BattleBox& c0 = l.card[0];
        const BattleBox& cn = l.card[std::size_t(l.cards - 1)];
        const int bx = c0.x, bw = cn.x + cn.w - c0.x;
        const int k = std::max(1, std::min(bw / kViewW, c0.h / kBattleRefusalRows));
        const int w = kViewW * k, h = kBattleRefusalRows * k;
        const int x0 = bx + (bw - w) / 2, y0 = c0.y + (c0.h - h) / 2;
        p.fill(bx, c0.y, bw, c0.h, kBgR, kBgG, kBgB);
        for (int y = 0; y < h; ++y) {
            if (y0 + y < 0 || y0 + y >= p.ph) continue;
            std::uint8_t* out = p.rgb + (std::size_t(y0 + y) * p.pw + x0) * 3u;
            const std::uint8_t* src = b->refusal + std::size_t(kBattleRefusalTop + y / k) * kViewW * 3u;
            for (int x = 0; x < w; ++x) {
                const std::uint8_t* q = src + std::size_t(x / k) * 3u;
                out[x * 3] = q[0]; out[x * 3 + 1] = q[1]; out[x * 3 + 2] = q[2];
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Our own shop counter (Thor fork, 2026-12-28; shared_game/counter_menu.h,
// thor/notes/2026-12-28-shop-compare.md; the idea from the unmerged upstream
// PR Shmargus/GSRecomp#52, no code). Shops, inns and the Sanctum: the
// keeper's portrait and line stay on the top screen (gba_ppu.h
// g_panel_hide_first_row), the choices come here as this page, and every
// pick goes back to the game as its own buttons. The owner's layout
// (2026-12-28): stacked, the step's rows or buttons in the middle, every
// hero as a card along the foot; on a ware, each card says whether that hero
// can equip it, what it replaces and how Attack, Defense and Agility change
// (the game's own comparison, run for each hero: shop_compare.h).
enum class CounterStep : std::int32_t { Talk = 0, Menu, Wares, Heads, Items, Count };
inline constexpr int kCounterEntries = 16, kCounterHeroes = 8, kCounterStats = 3;
// Controller highlight on a hero card: this + card (as kBattleCardFocus).
inline constexpr int kCounterCardFocus = 100;
struct CounterEntry {
    std::int32_t id = -1;                    // the game's id (menu option, item)
    std::array<char, kItemChars> name{};
    std::int32_t has_icon = 0;
    std::array<std::uint32_t, kIconSize * kIconSize> icon{};   // ARGB, alpha 0 = clear
    std::array<char, 12> value{};            // a price, a count, "E"
    std::int32_t dim = 0;                    // broken, or the hero cannot carry more
    std::int32_t alert = 0;                  // the name in red (Repair: broken)
};
// A hero's card. On a ware (verdict != 0): the game's comparison for it.
struct CounterHero {
    std::int32_t hero = -1;
    std::array<char, kNameChars> name{};
    std::int32_t hp = -1, max_hp = -1, pp = -1, max_pp = -1;
    std::int32_t verdict = 0;                // 0 none, 1 equips it, 2 cannot, 3 not equipment, 4 not read yet
    std::array<std::int32_t, kCounterStats> before{}, after{};
    std::array<char, kItemChars> replaced{}; // 1: what it takes the place of ("" none)
    std::int32_t carried = 0, bag = 0;       // 3: how many the hero has; slots used of 15
    std::int32_t entry = -1;                 // its place in the game's pick; -1 none
    std::int32_t on = 0;                     // under the game's cursor (a pick)
};
struct Counter {
    CounterStep step = CounterStep::Talk;
    std::array<char, 2 * kItemChars> title{};
    std::int32_t coins = -1;
    std::int32_t entries = 0;
    std::array<CounterEntry, kCounterEntries> entry{};
    std::int32_t page = 0;
    std::int32_t highlight = -1;             // an entry, kCounterCardFocus + card, -1 none
    std::int32_t chosen = -1;                // Wares: the ware the cards are for
    std::int32_t aim = -1;                   // Wares: the card a first A aimed at (a second buys)
    std::int32_t heroes = 0;
    std::array<CounterHero, kCounterHeroes> card{};
    std::int32_t cards_pick = 0;             // the cards are what a tap picks (Wares, Heads)
    std::int32_t back = 0;
    std::array<char, 2 * kItemChars> hint{}; // a line over the cards
    // Count: the quantity picked here (1..qty_max) and the game's price for
    // one (-1: not read).
    std::int32_t qty = 0, qty_max = 0, unit = -1;
    std::uint32_t hash = 0;
};

struct CounterLayout {
    int unit = 1, gap = 1;
    BattleBox back, head, area;
    int cols = 1, rows = 1;
    std::array<BattleBox, kCounterEntries> cell{};
    int cells = 0, first = 0, pages = 1, page = 0;
    BattleBox prev, next;
    std::array<BattleBox, kCounterHeroes> card{};
    int cards = 0, card_cols = 1;
    BattleBox hint;
    int entry_at(int x, int y) const {
        for (int i = 0; i < cells; ++i)
            if (cell[std::size_t(i)].in(x, y, gap / 2)) return first + i;
        return -1;
    }
    int card_at(int x, int y) const {
        for (int i = 0; i < cards; ++i)
            if (card[std::size_t(i)].in(x, y, gap / 2)) return i;
        return -1;
    }
    bool on_back(int x, int y) const { return back.in(x, y, gap / 2) || (x >= back.x && y < back.y); }
};
// On the Thor's 1240x1080, unit 5: Back 200x70, every row, button and card at
// least that tall (the owner's floor, 2026-12-28).
inline CounterLayout counter_layout(int cw, int ch, const Counter& c) {
    CounterLayout l;
    const int u = l.unit = std::max(1, cw / 248);
    const int m = 3 * u, gap = l.gap = 3 * u;
    l.back = {cw - m - 40 * u, m, 40 * u, 14 * u};
    l.head = {m, m, l.back.x - gap - m, 14 * u};
    l.cards = std::clamp<int>(c.heroes, 0, kCounterHeroes);
    const int card_rows = l.cards > 4 ? 2 : 1;
    l.card_cols = std::max(1, (l.cards + card_rows - 1) / card_rows);
    const bool verdicts = c.step == CounterStep::Wares;
    const int card_h = card_rows == 1 ? (verdicts ? 64 * u : 52 * u) : (verdicts ? 46 * u : 36 * u);
    const int cards_top = ch - m - card_rows * card_h - (card_rows - 1) * gap;
    if (l.cards > 0) {
        const int w = (cw - 2 * m - (l.card_cols - 1) * gap) / l.card_cols;
        for (int i = 0; i < l.cards; ++i)
            l.card[std::size_t(i)] = {m + (i % l.card_cols) * (w + gap), cards_top + (i / l.card_cols) * (card_h + gap),
                                      w, card_h};
    }
    const int hint_h = c.hint[0] != '\0' ? 10 * u : 0;
    const int foot = l.cards > 0 ? cards_top : ch - m;
    l.hint = {m, foot - gap - hint_h, cw - 2 * m, hint_h};
    const int top = l.head.y + l.head.h + gap;
    l.area = {m, top, cw - 2 * m, (hint_h > 0 ? l.hint.y : foot) - gap - top};
    const int n = std::clamp<int>(c.entries, 0, kCounterEntries);
    if (c.step == CounterStep::Menu) {
        l.cols = n == 4 ? 2 : std::clamp(n, 1, 3);   // four: 2 x 2, wider buttons, bigger names
        l.rows = std::clamp((n + l.cols - 1) / l.cols, 1, kCounterEntries / l.cols);
        const int bh = std::min(40 * u, (l.area.h - (l.rows - 1) * gap) / l.rows);
        const int bw = std::min(l.cols == 2 ? 110 * u : 80 * u, (l.area.w - (l.cols - 1) * gap) / l.cols);
        const int x0 = l.area.x + (l.area.w - (l.cols * bw + (l.cols - 1) * gap)) / 2;
        const int y0 = l.area.y + (l.area.h - (l.rows * bh + (l.rows - 1) * gap)) / 2;
        l.cells = std::min(n, l.cols * l.rows);
        for (int i = 0; i < l.cells; ++i)
            l.cell[std::size_t(i)] = {x0 + (i % l.cols) * (bw + gap), y0 + (i / l.cols) * (bh + gap), bw, bh};
    } else if (c.step == CounterStep::Count) {
        // - [number] +, the total under them, OK below: cells 0 (-), 1 (+),
        // 2 (OK).
        const int bw = 44 * u, bh = 32 * u, mid = 64 * u, ow = 80 * u, oh = 24 * u;
        const int total = bh + 14 * u + oh;
        const int cx = l.area.x + l.area.w / 2, y0 = l.area.y + std::max(0, (l.area.h - total) / 2);
        l.cells = 3;
        l.cell[0] = {cx - mid / 2 - gap - bw, y0, bw, bh};
        l.cell[1] = {cx + mid / 2 + gap, y0, bw, bh};
        l.cell[2] = {cx - ow / 2, y0 + bh + 14 * u, ow, oh};
    } else if (c.step == CounterStep::Talk) {
        // One button: the game's A (its line goes on).
        const int bw = 80 * u, bh = 24 * u;
        l.cells = 1;
        l.cell[0] = {l.area.x + (l.area.w - bw) / 2, l.area.y + (l.area.h - bh) / 2, bw, bh};
    } else if (c.step == CounterStep::Wares || c.step == CounterStep::Items) {
        // Rows down a column, a second column when they do not fit, pages
        // after that (arrows along the foot of the middle).
        const int rgap = u, min_h = 14 * u;
        int per_col = std::max(1, (l.area.h + rgap) / (min_h + rgap));
        l.cols = n > per_col ? 2 : 1;
        int per_page = per_col * l.cols;
        int arrows = 0;
        if (n > per_page) {
            arrows = 14 * u;
            per_col = std::max(1, (l.area.h - arrows - gap + rgap) / (min_h + rgap));
            per_page = per_col * l.cols;
        }
        // Two columns on one page: split evenly, each cell two lines (the
        // name, then the price), so the names keep the cards' text size.
        if (l.cols == 2 && arrows == 0) per_col = std::max(1, (n + 1) / 2);
        const int cap = (c.step == CounterStep::Wares && l.cols == 2 ? 24 : 18) * u;
        l.rows = per_col;
        l.pages = std::max(1, (n + per_page - 1) / per_page);
        l.page = std::clamp<int>(c.page, 0, l.pages - 1);
        l.first = l.page * per_page;
        l.cells = std::clamp(n - l.first, 0, per_page);
        const int avail = l.area.h - (arrows > 0 ? arrows + gap : 0);
        const int shown = std::min(per_col, std::max(1, n));
        const int rh = std::min(cap, (avail - (shown - 1) * rgap) / shown);
        const int cw2 = (l.area.w - (l.cols - 1) * gap) / l.cols;
        for (int i = 0; i < l.cells; ++i)
            l.cell[std::size_t(i)] = {l.area.x + (i / per_col) * (cw2 + gap), l.area.y + (i % per_col) * (rh + rgap),
                                      cw2, rh};
        if (arrows > 0) {
            const int ay = l.area.y + l.area.h - arrows;
            l.prev = {l.area.x, ay, 40 * u, arrows};
            l.next = {l.area.x + l.area.w - 40 * u, ay, 40 * u, arrows};
        }
    }
    return l;
}

inline void draw_counter_icon(const Paint& p, const std::array<std::uint32_t, kIconSize * kIconSize>& px, int x, int y,
                              int scale) {
    for (int py = 0; py < kIconSize; ++py)
        for (int qx = 0; qx < kIconSize;) {
            const std::uint32_t c = px[std::size_t(py) * kIconSize + qx];
            int end = qx + 1;
            while (end < kIconSize && px[std::size_t(py) * kIconSize + end] == c) ++end;
            if ((c >> 24) != 0u)
                p.fill(x + qx * scale, y + py * scale, (end - qx) * scale, scale, std::uint8_t((c >> 16) & 255u),
                       std::uint8_t((c >> 8) & 255u), std::uint8_t(c & 255u));
            qx = end;
        }
}

inline void compose_counter(const Paint& p, const Counter* c) {
    constexpr std::uint8_t kBgR = 16, kBgG = 18, kBgB = 26;
    constexpr std::uint8_t kEdgeR = 255, kEdgeG = 214, kEdgeB = 102;
    constexpr std::uint8_t kTextR = 236, kTextG = 238, kTextB = 245;
    constexpr std::uint8_t kDimR = 128, kDimG = 134, kDimB = 150;
    constexpr std::uint8_t kCellR = 24, kCellG = 27, kCellB = 38;
    constexpr std::uint8_t kUpR = 104, kUpG = 212, kUpB = 120, kDownR = 236, kDownG = 96, kDownB = 88;
    p.fill(0, 0, p.pw, p.ph, kBgR, kBgG, kBgB);
    if (c == nullptr) return;
    const CounterLayout l = counter_layout(p.pw, p.ph, *c);
    const int u = l.unit;
    p.frame(0, 0, p.pw, p.ph, u, kEdgeR, kEdgeG, kEdgeB);
    const auto box = [&](const BattleBox& b, bool hl, bool dim) {
        if (hl) highlight_cell(p, b.x, b.y, b.w, b.h, u);
        else {
            p.fill(b.x, b.y, b.w, b.h, kCellR, kCellG, kCellB);
            p.frame(b.x, b.y, b.w, b.h, std::max(1, u / 2), dim ? 36 : 52, dim ? 40 : 58, dim ? 52 : 76);
        }
    };
    const auto face = [&](int hero, int x, int y, int scale) {
        const int fs = portrait::kSize;
        p.frame(x - u, y - u, fs * scale + 2 * u, fs * scale + 2 * u, u, 44, 48, 62);
        const portrait::Picture* pic = portrait::of(hero);
        if (pic == nullptr || !pic->valid) return;
        for (int py = 0; py < fs; ++py)
            for (int px = 0; px < fs;) {
                const std::uint32_t q = pic->pixels[std::size_t(py) * fs + px];
                int end = px + 1;
                while (end < fs && pic->pixels[std::size_t(py) * fs + end] == q) ++end;
                if ((q >> 24) != 0u)
                    p.fill(x + px * scale, y + py * scale, (end - px) * scale, scale, std::uint8_t((q >> 16) & 255u),
                           std::uint8_t((q >> 8) & 255u), std::uint8_t(q & 255u));
                px = end;
            }
    };
    // An arrow, up or down, s px a side.
    const auto arrow = [&](int x, int y, int s, bool up, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        for (int i = 0; i < s; ++i) {
            const int half = (up ? i : s - 1 - i) / 2;
            p.fill(x + s / 2 - half, y + i, 2 * half + 1, 1, r, g, b);
        }
    };

    // The header: the step, the party's coins; Back.
    {
        const int big = u, small = std::max(1, 4 * u / 5);
        int tx = l.head.x + u;
        if (c->coins >= 0) {
            char t[24];
            std::snprintf(t, sizeof(t), "%d COINS", int(c->coins));
            const int w = Paint::text_width(t, small) - 3 * small;
            p.text(l.head.x + l.head.w - w - u, l.head.y + (l.head.h - 7 * small) / 2, t, small, kEdgeR, kEdgeG,
                   kEdgeB);
            fit_text(p, tx, l.head.y, l.head.h, l.head.w - w - 6 * u, c->title.data(), big, kTextR, kTextG, kTextB);
        } else {
            fit_text(p, tx, l.head.y, l.head.h, l.head.w - 2 * u, c->title.data(), big, kTextR, kTextG, kTextB);
        }
    }
    if (c->back) {
        p.fill(l.back.x, l.back.y, l.back.w, l.back.h, kCellR, kCellG, kCellB);
        p.frame(l.back.x, l.back.y, l.back.w, l.back.h, std::max(1, u / 2), kEdgeR, kEdgeG, kEdgeB);
        p.text(l.back.x + (l.back.w - Paint::text_width("BACK", u) + 3 * u) / 2, l.back.y + (l.back.h - 7 * u) / 2,
               "BACK", u, kEdgeR, kEdgeG, kEdgeB);
    }

    // The middle.
    const CounterStep s = c->step;
    if (s == CounterStep::Talk) {
        const BattleBox& b = l.cell[0];
        box(b, c->highlight == 0, false);
        const char* t = "NEXT";
        p.text(b.x + (b.w - Paint::text_width(t, u) + 3 * u) / 2, b.y + (b.h - 7 * u) / 2, t, u, kEdgeR, kEdgeG,
               kEdgeB);
    } else if (s == CounterStep::Count) {
        static const char* const kLabel[3] = {"-", "+", "OK"};
        for (int i = 0; i < 3; ++i) {
            const BattleBox& b = l.cell[std::size_t(i)];
            box(b, c->highlight == i, false);
            const int sc = i < 2 ? 2 * u : u;
            p.text(b.x + (b.w - Paint::text_width(kLabel[i], sc) + 3 * sc) / 2, b.y + (b.h - 7 * sc) / 2, kLabel[i],
                   sc, kEdgeR, kEdgeG, kEdgeB);
        }
        char t[32];
        std::snprintf(t, sizeof(t), "%d", int(c->qty));
        const BattleBox& m0 = l.cell[0];
        const int nx = m0.x + m0.w, nw = l.cell[1].x - nx;
        p.text(nx + (nw - Paint::text_width(t, 2 * u) + 6 * u) / 2, m0.y + (m0.h - 14 * u) / 2, t, 2 * u, kTextR,
               kTextG, kTextB);
        if (c->unit >= 0) std::snprintf(t, sizeof(t), "OF %d  = %d COINS", int(c->qty_max), int(c->qty * c->unit));
        else std::snprintf(t, sizeof(t), "OF %d", int(c->qty_max));
        const int sv = 4 * u / 5 + 1;
        p.text(l.area.x + (l.area.w - Paint::text_width(t, sv) + 3 * sv) / 2, m0.y + m0.h + (14 * u - 7 * sv) / 2, t,
               sv, kEdgeR, kEdgeG, kEdgeB);
    } else if (s == CounterStep::Heads) {
        const char* say = "CHOOSE A HERO BELOW";
        p.text(l.area.x + (l.area.w - Paint::text_width(say, 4 * u / 5 + 1)) / 2, l.area.y + l.area.h / 2 - 3 * u,
               say, 4 * u / 5 + 1, kDimR, kDimG, kDimB);
    }
    const bool rows = s == CounterStep::Wares || s == CounterStep::Items;
    // Wares in two columns: two-line cells (the name, then the price), so a
    // long name next to a five-digit price keeps a readable size.
    const bool two = s == CounterStep::Wares && l.cols == 2;
    const int isc = std::max(1, 3 * u / 5 + 1);
    int label = rows ? 4 * u / 5 + 1 : u;
    if (s != CounterStep::Talk && s != CounterStep::Count && !two)
        for (int i = 0; i < l.cells; ++i) {
            const CounterEntry& e = c->entry[std::size_t(l.first + i)];
            const BattleBox& b = l.cell[std::size_t(i)];
            const int lead = rows ? kIconSize * isc + 4 * u : 0;
            const int vw = e.value[0] != '\0' ? Paint::text_width(e.value.data(), 4 * u / 5 + 1) + 3 * u : 0;
            const int room = b.w - 8 * u - lead - vw;
            while (label > 1 && Paint::text_width(e.name.data(), label) - 3 * label > room) --label;
        }
    for (int i = 0; s != CounterStep::Talk && s != CounterStep::Count && i < l.cells; ++i) {
        const int k = l.first + i;
        const CounterEntry& e = c->entry[std::size_t(k)];
        const BattleBox& b = l.cell[std::size_t(i)];
        const bool chosen = s == CounterStep::Wares && k == c->chosen;
        box(b, c->highlight == k || (chosen && c->highlight >= kCounterCardFocus), e.dim != 0);
        if (chosen && c->highlight != k) p.frame(b.x, b.y, b.w, b.h, u, kEdgeR, kEdgeG, kEdgeB);
        int tx = b.x + 4 * u;
        if (rows) {
            const int sz = kIconSize * isc;
            if (e.has_icon) draw_counter_icon(p, e.icon, tx, b.y + (b.h - sz) / 2, isc);
            tx += sz + 4 * u;
        }
        int vx = b.x + b.w - 4 * u;
        const int vs = 4 * u / 5 + 1;
        const std::uint8_t tr = e.alert ? kDownR : e.dim ? kDimR : kTextR,
                           tg = e.alert ? kDownG : e.dim ? kDimG : kTextG,
                           tb = e.alert ? kDownB : e.dim ? kDimB : kTextB;
        if (two) {
            const int ns = 3 * u / 5 + 1;
            const int y1 = b.y + (b.h - (7 * ns + 2 * u + 7 * vs)) / 2, y2 = y1 + 7 * ns + 2 * u;
            fit_text(p, tx, y1, 7 * ns, vx - tx, e.name.data(), ns, tr, tg, tb);
            if (e.value[0] != '\0')
                p.text(vx - Paint::text_width(e.value.data(), vs) + 3 * vs, y2, e.value.data(), vs,
                       e.dim ? kDimR : kEdgeR, e.dim ? kDimG : kEdgeG, e.dim ? kDimB : kEdgeB);
            continue;
        }
        if (e.value[0] != '\0') {
            vx -= Paint::text_width(e.value.data(), vs) - 3 * vs;
            p.text(vx, b.y + (b.h - 7 * vs) / 2, e.value.data(), vs, e.dim ? kDimR : kEdgeR, e.dim ? kDimG : kEdgeG,
                   e.dim ? kDimB : kEdgeB);
            vx -= 3 * u;
        }
        if (rows) fit_text(p, tx, b.y, b.h, vx - tx, e.name.data(), label, tr, tg, tb);
        else
            p.text(b.x + (b.w - Paint::text_width(e.name.data(), label) + 3 * label) / 2, b.y + (b.h - 7 * label) / 2,
                   e.name.data(), label, tr, tg, tb);
    }
    if (rows && l.pages > 1) {
        for (const BattleBox* a : {&l.prev, &l.next}) {
            p.fill(a->x, a->y, a->w, a->h, kCellR, kCellG, kCellB);
            p.frame(a->x, a->y, a->w, a->h, std::max(1, u / 2), kEdgeR, kEdgeG, kEdgeB);
            const char* t = a == &l.prev ? "<" : ">";
            p.text(a->x + (a->w - Paint::text_width(t, u) + 3 * u) / 2, a->y + (a->h - 7 * u) / 2, t, u, kEdgeR,
                   kEdgeG, kEdgeB);
        }
        char t[24];
        std::snprintf(t, sizeof(t), "PAGE %d/%d", l.page + 1, l.pages);
        p.text(l.area.x + (l.area.w - Paint::text_width(t, u) + 3 * u) / 2, l.prev.y + (l.prev.h - 7 * u) / 2, t, u,
               kTextR, kTextG, kTextB);
    }
    if (c->hint[0] != '\0')
        fit_text(p, l.hint.x + (l.hint.w - std::min(l.hint.w, Paint::text_width(c->hint.data(), 4 * u / 5 + 1))) / 2,
                 l.hint.y, l.hint.h, l.hint.w, c->hint.data(), 4 * u / 5 + 1, kEdgeR, kEdgeG, kEdgeB);

    // The heroes. On a ware: whether each can equip it, what it replaces and
    // the three stats, old and (where it differs) new with an arrow; on
    // anything else the ware is not equipment: how many the hero has.
    for (int i = 0; i < l.cards; ++i) {
        const CounterHero& h = c->card[std::size_t(i)];
        const BattleBox& b = l.card[std::size_t(i)];
        const bool hl = c->highlight == kCounterCardFocus + i;
        const bool aimed = c->aim == i;
        const bool cannot = h.verdict == 2;
        if (hl) highlight_cell(p, b.x, b.y, b.w, b.h, u);
        else p.fill(b.x, b.y, b.w, b.h, c->cards_pick ? 30 : kCellR, c->cards_pick ? 34 : kCellG,
                    c->cards_pick ? 48 : kCellB);
        if (aimed) p.frame(b.x, b.y, b.w, b.h, u, kEdgeR, kEdgeG, kEdgeB);
        else if (h.on) p.frame(b.x, b.y, b.w, b.h, std::max(1, u / 2), kEdgeR, kEdgeG, kEdgeB);
        else if (!hl) p.frame(b.x, b.y, b.w, b.h, std::max(1, u / 2), 52, 58, 76);
        if (h.hero < 0) continue;
        const int vs = 3 * u / 5 + 1;
        const int line = 7 * vs + 2 * u;
        const int fscale = std::max(1, std::min((b.h / 3) / portrait::kSize, (b.w / 3) / portrait::kSize));
        const int fx = b.x + 3 * u, fy = b.y + 3 * u;
        face(h.hero, fx, fy, fscale);
        const int nx = fx + portrait::kSize * fscale + 3 * u;
        const std::uint8_t nr = cannot ? kDimR : kTextR, ng = cannot ? kDimG : kTextG, nb = cannot ? kDimB : kTextB;
        fit_text(p, nx, fy, 7 * vs + 2 * u, b.x + b.w - 3 * u - nx, h.name.data(), vs, nr, ng, nb);
        int y = fy + portrait::kSize * fscale + 3 * u;
        const int lx = b.x + 3 * u, lw = b.w - 6 * u;
        if (h.verdict == 0) {
            // HP and PP, as the battle page's cards.
            const auto gauge = [&](std::int32_t now, std::int32_t most, const char* tag, std::uint8_t fr,
                                   std::uint8_t fg, std::uint8_t fb) {
                char t[24];
                if (now < 0 || most <= 0) std::snprintf(t, sizeof(t), "%s --", tag);
                else std::snprintf(t, sizeof(t), "%s %d/%d", tag, int(now), int(most));
                fit_text(p, lx, y, 7 * vs, lw, t, vs, kTextR, kTextG, kTextB);
                if (now > 0 && most > 0) {
                    const int gy = y + 7 * vs + u;
                    p.fill(lx, gy, lw, 2 * u, 44, 48, 62);
                    p.fill(lx, gy, int(std::int64_t(lw) * std::min(now, most) / most), 2 * u, fr, fg, fb);
                }
                y += line + 2 * u;
            };
            gauge(h.hp, h.max_hp, "HP", 104, 212, 120);
            gauge(h.pp, h.max_pp, "PP", 96, 164, 240);
            continue;
        }
        if (h.verdict == 4) {
            fit_text(p, lx, y, 7 * vs, lw, "...", vs, kDimR, kDimG, kDimB);
            continue;
        }
        // A hero who carries 15 items: the game will not hand them one more
        // (its sale says so); the card says it first.
        const bool full = h.bag >= 15;
        if (h.verdict == 2) {
            fit_text(p, lx, y, 7 * vs, lw, "CAN'T EQUIP", vs, kDimR, kDimG, kDimB);
            if (full) fit_text(p, lx, y + line, 7 * vs, lw, "BAG FULL", vs, kDownR, kDownG, kDownB);
            continue;
        }
        if (h.verdict == 3) {
            char t[32];
            if (h.carried > 0) std::snprintf(t, sizeof(t), "HAS %d", int(h.carried));
            else std::snprintf(t, sizeof(t), "HAS NONE");
            fit_text(p, lx, y, 7 * vs, lw, t, vs, kTextR, kTextG, kTextB);
            y += line;
            std::snprintf(t, sizeof(t), "ITEMS %d/15", int(h.bag));
            fit_text(p, lx, y, 7 * vs, lw, t, vs, h.bag >= 15 ? kDownR : kTextR, h.bag >= 15 ? kDownG : kTextG,
                     h.bag >= 15 ? kDownB : kTextB);
            continue;
        }
        static const char* const kStat[kCounterStats] = {"ATK", "DEF", "AGL"};
        for (int k = 0; k < kCounterStats; ++k) {
            const int a = h.before[std::size_t(k)], n = h.after[std::size_t(k)];
            char t[16];
            std::snprintf(t, sizeof(t), "%s %d", kStat[k], a);
            p.text(lx, y, t, vs, kTextR, kTextG, kTextB);
            if (n != a) {
                const int ax = lx + Paint::text_width(t, vs) + vs;
                const bool up = n > a;
                arrow(ax, y, 7 * vs, up, up ? kUpR : kDownR, up ? kUpG : kDownG, up ? kUpB : kDownB);
                std::snprintf(t, sizeof(t), "%d", n);
                p.text(ax + 7 * vs + 2 * vs, y, t, vs, up ? kUpR : kDownR, up ? kUpG : kDownG, up ? kUpB : kDownB);
            }
            y += line;
        }
        if (full) fit_text(p, lx, y, 7 * vs, lw, "BAG FULL", vs, kDownR, kDownG, kDownB);
        else fit_text(p, lx, y, 7 * vs, lw, h.replaced[0] != '\0' ? h.replaced.data() : "-", vs, kDimR, kDimG, kDimB);
    }
}

// The optional PNG of what the panel is showing. Both the map and the
// resting panel go through here, so a dump session records the swap.
inline void dump_panel(const std::vector<std::uint8_t>& panel, int panel_w,
                       int panel_h, const View& v, unsigned long long calls) {
    const Dump& d = dump();
    if (!d.enabled || d.dir.empty()) return;
    // logs/ is created on demand: F12's own writer makes it, but a session
    // that never pressed F12 has no folder to write into.
    std::error_code ec;
    std::filesystem::create_directories(d.dir, ec);
    char path[1024];
    // GSR_MAP_PANEL_EVERY_FRAME: one file per composed panel, named by the
    // guest frame, so a panel can be put beside the top screen's framedump
    // of the same frame. A measurement switch; off, the old rolling name.
    static const bool every = gbarecomp::env_flag("GSR_MAP_PANEL_EVERY_FRAME");
    const gba::GbaPpu* ppu = every ? gbarecomp::active_ppu() : nullptr;
    if (ppu != nullptr)
        std::snprintf(path, sizeof(path), "%s/panel_f%06llu.png", d.dir.c_str(),
                      static_cast<unsigned long long>(ppu->frame_count()));
    else
        std::snprintf(path, sizeof(path), "%s/panel_%06llu.png", d.dir.c_str(),
                      static_cast<unsigned long long>(calls / 60ull));
    if (gbarecomp::write_png(path, panel.data(), panel_w, panel_h)) {
        std::fprintf(stderr,
            "[map-panel] %s  %s  map %dx%d at %dx  window %d,%d %dx%d  "
            "party %d,%d (valid=%d)  on_map=%d\n",
            path, v.content == Content::Map ? "map"
                  : v.content == Content::PreGame ? "pregame"
                  : v.content == Content::Items ? "items"
                  : v.content == Content::Trackers ? "trackers"
                  : v.content == Content::Room ? "room" : "resting",
            v.width, v.height, v.scale, v.view_x, v.view_y,
            v.view_w, v.view_h, v.marker.x, v.marker.y,
            int(v.marker.valid), int(v.on_map));
    }
}

// What composing and publishing a pre-game panel costs, for the device log
// (pregame_panel.h prints it beside the mirror's cost). Composes happen only
// when what is mirrored changed, so `count` is also how often that is.
struct ComposeCost {
    double us = 0;
    unsigned long long count = 0;
    void record(double v) { us += v; ++count; }
    double mean() const { return count ? us / double(count) : 0.0; }
};
inline ComposeCost& pregame_compose_cost() { static ComposeCost c; return c; }

// Compose one panel and publish it.
inline void publish(const View& v) {
    // The panel's size is the map's at its scale, whichever picture is going
    // on it, so these two are needed either way.
    if (v.width <= 0 || v.height <= 0 || v.scale <= 0) return;
    // Only the map needs a map. The resting panel is ours, drawn out of the
    // Resting snapshot alone, so a cartridge whose map cannot be read still
    // gets a bottom screen -- which is the whole point of resting there.
    if (v.content == Content::Map) {
        if (v.rows == nullptr || v.palette == nullptr) return;
        if (v.palette_entries < 256) return;
        if (v.row_stride == 0) return;
    }

    // Throttle: composing and PNG-encoding the whole panel every frame is
    // wasteful and this is a preview, not a renderer.
    // The panel refreshes a few times a second: the map changes slowly and
    // composing it is not free.
    //
    // A SWAP is the exception and composes at once. The throttle is nine
    // frames of latency, which is nothing for a map scrolling under a cursor
    // and far too much for the answer to a button press: pressing R would
    // leave the party panel up for a sixth of a second after the game had
    // already changed screens. `calls` still counts every call, because the
    // PNG dump's index is keyed on it.
    static unsigned long long calls = 0;
    static Content composed = Content::Resting;
    const bool swapped = v.content != composed;
    const bool due = (calls++ % 10ull) == 0ull;
    // The pre-game panel also composes whenever what it mirrors changed: a
    // cursor step or a step of PRESS START's fade is an answer to the game,
    // and nine frames of latency on it would be visible. Unchanged frames --
    // most of them -- cost nothing.
    static std::uint32_t pregame_hash = 0;
    const bool pregame_changed = v.content == Content::PreGame &&
        v.pregame != nullptr && v.pregame->hash != pregame_hash;
    // A drag (DragOverlay) composes every frame it moves, and once more when
    // it ends.
    static std::uint32_t drag_seen = 0;
    const std::uint32_t drag_now =
        drag_overlay().content == v.content ? drag_hash(drag_overlay()) : 0u;
    const bool drag_changed = drag_now != drag_seen;
    drag_seen = drag_now;
    // The room page composes whenever its window or the leader moved, so a
    // zoomed room scrolls with the party rather than in steps of ten frames.
    static std::uint32_t room_seen = 0;
    std::uint32_t room_now = 0;
    if (v.content == Content::Room && v.room != nullptr) {
        const int f[] = {v.room->scale, v.room->vx, v.room->vy, v.room->mx, v.room->my, v.room->w, v.room->h};
        room_now = 2166136261u;
        for (const int x : f) room_now = (room_now ^ std::uint32_t(x)) * 16777619u;
    }
    const bool room_changed = room_now != room_seen;
    room_seen = room_now;
    if (!due && !swapped && !pregame_changed && !drag_changed && !room_changed) return;
    composed = v.content;
    if (v.content == Content::PreGame && v.pregame != nullptr) pregame_hash = v.pregame->hash;

    const int frame_w = v.width * v.scale;
    const int frame_h = v.height * v.scale;
    base_width() = frame_w;                  // the room page's header follows these
    base_height() = frame_h;
    const bool back = v.content == Content::PreGame && v.pregame != nullptr && v.pregame->back;
    // The room page is the screen's own size (room_layout); every other
    // picture the panel's, the touch Back's canvas taller.
    // So is our battle page (Battle, Thor fork 2026-12-28): its buttons are
    // laid out for the glass.
    const bool battle_page = v.content == Content::PreGame && v.pregame != nullptr && v.pregame->battle != nullptr;
    const bool counter_page = v.content == Content::PreGame && v.pregame != nullptr && v.pregame->counter != nullptr;
    const bool room_page = v.content == Content::Room || battle_page || counter_page;
    const int panel_w = room_page ? room_canvas_width() : frame_w;
    const int panel_h = room_page ? room_canvas_height() : back ? back_canvas_height(panel_w, frame_h) : frame_h;
    static std::vector<std::uint8_t> panel;  // reused: no 3 MB allocation per compose
    panel.assign(std::size_t(panel_w) * panel_h * 3u, 0);
    auto put = [&](int px, int py, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        if (px < 0 || py < 0 || px >= panel_w || py >= panel_h) return;
        std::uint8_t* p = panel.data() + (std::size_t(py) * panel_w + px) * 3u;
        p[0] = r; p[1] = g; p[2] = b;
    };

    // The map is summoned, not permanent: at rest the panel is the party.
    // Same canvas, same size, so the snapshot's size never changes and the
    // Android side never re-makes its bitmap over a swap.
    if (battle_page || counter_page) {
        const auto t0 = std::chrono::steady_clock::now();
        mirror_geometry_state().valid = false;
        if (counter_page) compose_counter(Paint{panel.data(), panel_w, panel_h}, v.pregame->counter);
        else compose_battle(Paint{panel.data(), panel_w, panel_h}, v.pregame->battle);
        publish_snapshot(panel, panel_w, panel_h);
        pregame_compose_cost().record(std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - t0).count());
        dump_panel(panel, panel_w, panel_h, v, calls);
        return;
    }
    if (v.content == Content::PreGame) {
        const auto t0 = std::chrono::steady_clock::now();
        compose_pregame(Paint{panel.data(), panel_w, panel_h}, v.pregame, frame_h);
        draw_drag(panel, panel_w, panel_h, Content::PreGame);
        publish_snapshot(panel, panel_w, panel_h);
        pregame_compose_cost().record(std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - t0).count());
        dump_panel(panel, panel_w, panel_h, v, calls);
        return;
    }
    if (v.content != Content::PreGame) mirror_geometry_state().valid = false;
    if (v.content == Content::Room) {
        compose_room(Paint{panel.data(), panel_w, panel_h}, v.room);
        publish_snapshot(panel, panel_w, panel_h);
        dump_panel(panel, panel_w, panel_h, v, calls);
        return;
    }
    if (v.content == Content::Trackers) {
        compose_trackers(Paint{panel.data(), panel_w, panel_h}, v.trackers);
        publish_snapshot(panel, panel_w, panel_h);
        dump_panel(panel, panel_w, panel_h, v, calls);
        return;
    }
    if (v.content == Content::Items) {
        compose_items(Paint{panel.data(), panel_w, panel_h}, v.items);
        draw_drag(panel, panel_w, panel_h, Content::Items);   // a Djinni dragged (Thor fork)
        publish_snapshot(panel, panel_w, panel_h);
        dump_panel(panel, panel_w, panel_h, v, calls);
        return;
    }
    if (v.content == Content::Resting) {
        compose_resting(Paint{panel.data(), panel_w, panel_h}, v.resting,
                        v.map_ready || v.room_button == RoomButton::RMap ? "R: MAP"
                        : v.room_button == RoomButton::Map ? "MAP" : nullptr);
        draw_drag(panel, panel_w, panel_h, Content::Resting);
        publish_snapshot(panel, panel_w, panel_h);
        dump_panel(panel, panel_w, panel_h, v, calls);
        return;
    }

    // The map is the whole picture now, so it starts at the origin. Kept as
    // named offsets because the viewport rectangle and the marker below are
    // placed relative to them.
    constexpr int x0 = 0, y0 = 0;

    for (int y = 0; y < v.height; ++y) {
        for (int x = 0; x < v.width; ++x) {
            std::uint8_t rgb[3];
            unpack(v.palette[map_pixel(v, x, y)], rgb);
            for (int dy = 0; dy < v.scale; ++dy)
                for (int dx = 0; dx < v.scale; ++dx)
                    put(x0 + x * v.scale + dx, y0 + y * v.scale + dy,
                        rgb[0], rgb[1], rgb[2]);
        }
    }

    // The console's current window, outlined on the whole map -- the panel's
    // one claim about the top screen, and the reason the whole map is worth
    // showing: you can see at a glance how little of Weyard the GBA fits.
    //
    // The scroll registers only mean "the map window" while the map view is
    // up, so off the map screen the rectangle is skipped -- but the panel is
    // still composed and published, or the bottom screen would go blank
    // everywhere except the map, which would make it a popup rather than a
    // second screen.
    //
    // It is also skipped when the console's window IS the whole map, as it is
    // in The Broken Seal: a rectangle around the entire panel is a border, not
    // information.
    const std::uint8_t mr = 255, mg = 214, mb = 102;
    if (v.on_map && (v.view_w < v.width || v.view_h < v.height)) {
        const int vx = x0 + v.view_x * v.scale, vy = y0 + v.view_y * v.scale;
        const int vw = v.view_w * v.scale, vh = v.view_h * v.scale;
        for (int t = 0; t < 2; ++t) {
            for (int x = -t; x < vw + t; ++x) {
                put(vx + x, vy - t, mr, mg, mb);
                put(vx + x, vy + vh + t, mr, mg, mb);
            }
            for (int y = -t; y < vh + t; ++y) {
                put(vx - t, vy + y, mr, mg, mb);
                put(vx + vw + t, vy + y, mr, mg, mb);
            }
        }
    }

    // The party, on the whole map. A disc with a dark rim so it reads against
    // sea, forest and snow alike; drawn in panel pixels, not map pixels, so
    // it keeps its size whatever the scale is.
    if (v.marker.valid) {
        const int cx = x0 + v.marker.x * v.scale + v.scale / 2;
        const int cy = y0 + v.marker.y * v.scale + v.scale / 2;
        constexpr int kFill = 5, kRim = 8;      // radii, panel pixels
        for (int dy = -kRim; dy <= kRim; ++dy)
            for (int dx = -kRim; dx <= kRim; ++dx) {
                const int d2 = dx * dx + dy * dy;
                if (d2 <= kFill * kFill) put(cx + dx, cy + dy, 255, 60, 60);
                else if (d2 <= kRim * kRim) put(cx + dx, cy + dy, 24, 16, 16);
            }
    }

    // Publish the composed panel for the Android bottom screen. Kept as
    // ARGB_8888 so Java can hand it straight to Bitmap.setPixels.
    publish_snapshot(panel, panel_w, panel_h);
    dump_panel(panel, panel_w, panel_h, v, calls);
}

inline unsigned reg(const std::uint8_t* io, unsigned at) {
    return unsigned(io[at]) | (unsigned(io[at + 1]) << 8);
}

}  // namespace gsr::map_panel

// The JNI entry point is a single exported symbol, so exactly one
// translation unit per engine may emit it: the one that defines
// GSR_MAP_PANEL_JNI before including this header (The Lost Age's
// tla_rewind.cpp, The Broken Seal's runner_main.cpp). Including this header
// elsewhere stays header-only.
#if defined(__ANDROID__) && defined(GSR_MAP_PANEL_JNI)
#include <jni.h>
#include <SDL.h>
#include "panel_touch.h"

// Java binds a `native` method by searching libraries loaded with
// System.loadLibrary. This engine is a PLUG-IN that the game process
// dlopen()s by path, so Java can never find our symbol that way -- it throws
// UnsatisfiedLinkError forever while the native side happily publishes.
// So register the methods explicitly instead. SDL already owns the JNIEnv.
extern "C" JNIEXPORT jint JNICALL
Java_io_github_shmargus_gsrecomp_ThorPanelBridge_nativeFetch(
        JNIEnv* env, jclass, jintArray out) {
    using namespace gsr::map_panel;
    note_poll();
    std::lock_guard<std::mutex> held(snapshot_lock());
    const std::vector<std::uint32_t>& pixels = snapshot_pixels();
    if (pixels.empty()) return 0;
    if (env->GetArrayLength(out) < jsize(pixels.size())) return 0;
    env->SetIntArrayRegion(out, 0, jsize(pixels.size()),
                           reinterpret_cast<const jint*>(pixels.data()));
    return jint(snapshot_generation());
}

// The composed panel's size, (width << 16) | height, or 0 before the first
// frame. The two games' panels are not the same size, so Java cannot have it
// as a constant any more; it falls back to The Lost Age's 1024x768 if this
// symbol is missing, which is what an older engine .so would do.
//
// nativeFetch's name and signature are deliberately untouched: ThorPanelBridge
// binds it by name and that binding is fragile (thor/README.md 2.3).
extern "C" JNIEXPORT jint JNICALL
Java_io_github_shmargus_gsrecomp_ThorPanelBridge_nativeSize(
        JNIEnv*, jclass) {
    using namespace gsr::map_panel;
    std::lock_guard<std::mutex> held(snapshot_lock());
    if (panel_width() <= 0 || panel_height() <= 0) return 0;
    return jint((panel_width() << 16) | panel_height());
}

// The generation of the current snapshot, or 0 before the first. The panel
// asks this every display frame and fetches the pixels only when it moved,
// which is what lets it follow a menu cursor without copying a megabyte of
// unchanged panel sixty times a second. Each ask also says the panel is up
// (map_panel.h panel_up()).
extern "C" JNIEXPORT jint JNICALL
Java_io_github_shmargus_gsrecomp_ThorPanelBridge_nativeGeneration(
        JNIEnv*, jclass) {
    using namespace gsr::map_panel;
    note_poll();
    std::lock_guard<std::mutex> held(snapshot_lock());
    return snapshot_pixels().empty() ? 0 : jint(snapshot_generation());
}

// A touch on the bottom screen: MotionEvent's masked action and the point in
// PANEL pixels, (-1, -1) off the picture. Called on the UI thread; it only
// queues (shared_game/panel_touch.h, which is the design).
extern "C" JNIEXPORT void JNICALL
Java_io_github_shmargus_gsrecomp_ThorPanelBridge_nativeTouch(
        JNIEnv*, jclass, jint action, jint x, jint y) {
    gsr::map_panel::note_poll();
    gsr::panel_touch::push(int(action), int(x), int(y));
}

namespace gsr::map_panel {

// The size of the view the panel is shown in, in screen pixels, whenever
// Android lays it out. Only the touch Back's canvas follows it
// (back_canvas_height); the composed panel is otherwise the same everywhere.
extern "C" JNIEXPORT void JNICALL
Java_io_github_shmargus_gsrecomp_ThorPanelBridge_nativeScreen(
        JNIEnv*, jclass, jint w, jint h) {
    gsr::map_panel::set_screen(int(w), int(h));
}

// Once, as soon as there is a VM to talk to.
inline void register_bridge() {
    static bool done = false;
    if (done) return;
    JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    if (env == nullptr) return;
    jclass cls = env->FindClass("io/github/shmargus/gsrecomp/ThorPanelBridge");
    if (cls == nullptr) { env->ExceptionClear(); return; }
    const JNINativeMethod methods[] = {
        { const_cast<char*>("nativeFetch"), const_cast<char*>("([I)I"),
          reinterpret_cast<void*>(
              Java_io_github_shmargus_gsrecomp_ThorPanelBridge_nativeFetch) },
        { const_cast<char*>("nativeSize"), const_cast<char*>("()I"),
          reinterpret_cast<void*>(
              Java_io_github_shmargus_gsrecomp_ThorPanelBridge_nativeSize) },
        { const_cast<char*>("nativeGeneration"), const_cast<char*>("()I"),
          reinterpret_cast<void*>(
              Java_io_github_shmargus_gsrecomp_ThorPanelBridge_nativeGeneration) },
        { const_cast<char*>("nativeTouch"), const_cast<char*>("(III)V"),
          reinterpret_cast<void*>(
              Java_io_github_shmargus_gsrecomp_ThorPanelBridge_nativeTouch) },
        { const_cast<char*>("nativeScreen"), const_cast<char*>("(II)V"),
          reinterpret_cast<void*>(
              Java_io_github_shmargus_gsrecomp_ThorPanelBridge_nativeScreen) },
    };
    const jint rc = env->RegisterNatives(cls, methods, 5);
    env->DeleteLocalRef(cls);
    if (rc != JNI_OK) { env->ExceptionClear(); return; }
    done = true;
    GSR_PANEL_LOG("JNI bridge registered");
}

}  // namespace gsr::map_panel
#endif
