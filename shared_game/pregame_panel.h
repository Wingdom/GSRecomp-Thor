#pragma once

// The pre-game screens on the bottom screen. One copy for both games.
//
// What moves, by the owner's design (thor/notes/2026-12-02-title-screens.md):
//
//   the title screen   PRESS START moves to the bottom screen. The copyright
//                      notice stays on the top, with the title art and logo.
//   the title menu     the menu (its icons, its highlight, its label box) and
//                      everything Continue, Copy and Erase open from it -- the
//                      save lists, their windows, the characters in them --
//                      move to the bottom. The top keeps the game's logo and
//                      nothing else. The Lost Age draws its copyright notice
//                      on this screen and The Broken Seal does not, so here it
//                      is painted out of the top and shown nowhere: the two
//                      games then match.
//
// HOW, measured rather than assumed (the note has every number):
//
//   * Every one of those elements is on a layer or a sprite priority, in both
//     games. PRESS START is three priority-0 sprites and nothing else is; the
//     menu and every save list are BG0 plus priority-0 sprites over BG2, and
//     BG2 is the picture the top keeps. So the top screen loses them through
//     the engine's own suppression (gba_ppu.h g_panel_hide_*), and the bottom
//     screen gets them back from the SAME recorded rows, re-rendered with
//     only those layers (GbaPpu::render_latched_scene_showing). The blink, the
//     cursor and every highlight are the game's own; nothing here keeps time.
//   * The console's backdrop is replaced by the panel's ground for that
//     re-render, so PRESS START, which the game fades with its own alpha
//     blend against the backdrop among other things, fades against the panel
//     exactly as it fades against the title.
//   * Two things are painted by the host after the console, not by it: the
//     nine-file save box's scrollbar and red Challenge rows (save_files_
//     picker.h). Each game hands its painter in through Game::paint_overlays,
//     and while the menu is on the bottom screen that painter draws into the
//     mirror instead of over the top screen's now-empty windows.
//
// WHEN. The map number cannot say it on its own -- it reads 0 through the
// intro, the attract loop, the title and New Game's name entry, 1 on the menu
// and the save lists, and **2 in the middle of Copy**, because the game reads
// the chosen file's header (measured, both games). So each screen is
// recognised by its construction, which never changes through the whole
// family and which nothing in play shares:
//
//   title   map 0, DISPCNT 0x1540, BG0CNT 0x0400, BG2CNT 0x0681, and every
//           sprite on screen priority 0 and in one short band in the lower
//           half. The Camelot logo has the same registers and no sprites; the
//           sprites leave OAM on the first frame of the fade into the attract
//           loop and on START, in both games, so this ends exactly there.
//   menu    a latch. Set by map 1 with the menu's construction (mode 0, no
//           BG1, BG3 or windows, BG0 and BG2 with exactly those registers,
//           every sprite priority 0, BG0 on). Held while that construction
//           holds, whatever the map number does. Dropped by anything else on
//           screen, and by map 0 (name entry, a reset), so a file that loads
//           into a field ends it on its first field frame.
//
// SAFETY, which is most of the code:
//
//   * Draw below before hiding above. A mask decided on a frame is applied
//     at the END of that frame's present (end_of_present), so it first acts
//     on the next frame's raster -- and the bottom screen mirrors everything
//     hidden on the frame being presented, including what a mask that is
//     about to be dropped still hid. The graphics card's stand-down follows
//     the same flags at the next VBlank, exactly as for F1 > Video > Layers.
//   * Nothing is hidden unless the bottom screen is up (map_panel.h
//     panel_up()), the view is the console's own 240x160, the mirror rendered
//     this frame, and F1's switch is on.
//   * The decision is cleared after every present and must be made again, so
//     a frame that cannot read the bus at all hides nothing on the next one.
//     A layer stuck hidden is a far worse bug than a missing feature.

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "env_flag.h"
#include "gba_ppu.h"
#include "game_options.h"
#include "map_panel.h"
#include "runtime_bus_bridge.h"

namespace gsr::pregame {

// F1 > Game. On by default: it is the design, not an experiment.
inline constexpr const char* kOptionKey = "PregameOnBottom";
inline constexpr const char* kSwitchLabel = "Title screens on the bottom screen";
inline constexpr const char* kSwitchCaption =
    "PRESS START, the title menu and the Continue, Copy and Erase screens are "
    "shown on the bottom screen, and the top screen keeps the logo. Off: they "
    "stay on the top screen as the game draws them.";

enum class Screen { None, Title, Menu };
inline const char* screen_name(Screen s) {
    return s == Screen::Title ? "title" : s == Screen::Menu ? "menu" : "none";
}

// What each screen moves, as layer bits (bit n = BG n) and OBJ priority bits.
inline constexpr unsigned kTitleBg = 0x0u, kTitleObj = 0x1u;   // PRESS START
inline constexpr unsigned kMenuBg = 0x1u, kMenuObj = 0x1u;     // BG0 + priority 0

// What differs between the two games.
struct Game {
    // Console rows [copyright_top, copyright_bottom) hold the copyright
    // notice on the title MENU, which is painted out of the top screen there.
    // 0, 0: the game draws none on that screen (The Broken Seal).
    int copyright_top = 0, copyright_bottom = 0;
    // The host painters that belong to the moved menu (the save box), drawn
    // into a 240x160 RGB picture. Null when there are none.
    bool (*paint_overlays)(std::uint8_t* rgb, int width, int height) = nullptr;
};

constexpr int kW = gsr::map_panel::kViewW, kH = gsr::map_panel::kViewH;

// The menu's strip: the main menu lives in the bottom rows, and showing it as
// a strip rather than a mostly-empty picture is what makes it read as a menu.
inline constexpr int kStripTop = 104;

struct State {
    bool enabled = true;          // F1's switch
    Screen screen = Screen::None; // decided this frame
    bool latched = false;         // the menu latch
    unsigned next_bg = 0, next_obj = 0;   // applied at the end of this present
    Screen applied_screen = Screen::None; // what the current masks were for
    std::array<std::uint8_t, kW * kH * 3> mirror{};
    gsr::map_panel::PreGameView view;
    // Layout memory: PRESS START's box grows only while the title is up, and
    // the menu keeps its last layout across a frame with nothing on it.
    int title_x0 = kW, title_y0 = kH, title_x1 = 0, title_y1 = 0;
    bool menu_strip = true;
    // Cost, for the note and the device log.
    double mirror_us = 0, frames = 0;
};
inline State& state() { static State s; return s; }

inline void refresh_enabled() {
    state().enabled = gbarecomp::game_option_get(kOptionKey, 1) != 0;
}

// The menu latch, for the party panel's gate: while it is set the game is on
// the title menu's screens whatever the map number says (2 mid-Copy).
inline bool in_menu() { return state().latched; }

inline std::uint16_t io16(const std::uint8_t* io, unsigned at) {
    return std::uint16_t(io[at] | (io[at + 1] << 8));
}

// The sprites actually on screen (the games park unused ones at 192,192).
struct Census {
    int n = 0;
    bool all_prio0 = true;
    int x0 = kW, y0 = kH, x1 = 0, y1 = 0;   // [x0,x1) x [y0,y1), clipped
};
inline Census census(const std::uint8_t* oam) {
    static constexpr int kWH[3][4][2] = {
        {{8, 8}, {16, 16}, {32, 32}, {64, 64}},
        {{16, 8}, {32, 8}, {32, 16}, {64, 32}},
        {{8, 16}, {8, 32}, {16, 32}, {32, 64}}};
    Census c;
    for (int i = 0; i < 128; ++i) {
        const std::uint8_t* e = oam + i * 8;
        const unsigned a0 = e[0] | (e[1] << 8), a1 = e[2] | (e[3] << 8),
                       a2 = e[4] | (e[5] << 8);
        if (!(a0 & 0x100u) && (a0 & 0x200u)) continue;       // disabled
        const unsigned shape = (a0 >> 14) & 3u;
        if (shape == 3u) continue;
        const int y = int(a0 & 0xFFu), x = int(a1 & 0x1FFu);
        if (y >= kH || x >= kW) continue;                     // parked
        const int w = kWH[shape][(a1 >> 14) & 3u][0];
        const int h = kWH[shape][(a1 >> 14) & 3u][1];
        ++c.n;
        if (((a2 >> 10) & 3u) != 0u) c.all_prio0 = false;
        c.x0 = std::min(c.x0, x); c.y0 = std::min(c.y0, y);
        c.x1 = std::max(c.x1, std::min(kW, x + w));
        c.y1 = std::max(c.y1, std::min(kH, y + h));
    }
    return c;
}

// The title's and the menu's registers, measured in both games.
inline bool title_registers(const std::uint8_t* io) {
    return io16(io, 0x00) == 0x1540u && io16(io, 0x08) == 0x0400u &&
           io16(io, 0x0C) == 0x0681u;
}
inline bool menu_construction(const std::uint8_t* io, const Census& c) {
    const unsigned dc = io16(io, 0x00);
    if ((dc & 7u) != 0u) return false;                // mode 0
    if (dc & (0x0200u | 0x0800u | 0xE000u)) return false;  // BG1, BG3, windows
    if ((dc & 0x0100u) && io16(io, 0x08) != 0x0400u) return false;
    if ((dc & 0x0400u) && io16(io, 0x0C) != 0x0681u) return false;
    return c.all_prio0;
}

inline Screen classify(const std::uint8_t* io, const std::uint8_t* oam, unsigned map) {
    State& st = state();
    const Census c = census(oam);
    const bool title = map == 0u && title_registers(io) && c.n > 0 && c.all_prio0 &&
                       c.y0 >= kH * 3 / 5 && c.y1 - c.y0 <= 16;
    if (title) { st.latched = false; return Screen::Title; }
    if (!menu_construction(io, c) || map == 0u) st.latched = false;
    else if (map == 1u && (io16(io, 0x00) & 0x0100u)) st.latched = true;
    return st.latched ? Screen::Menu : Screen::None;
}

inline std::uint32_t fnv(const std::uint8_t* p, std::size_t n, std::uint32_t h) {
    for (std::size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

// Once per presented frame, from each game's publish_from_bus(), BEFORE
// anything in it can return early. Returns the pre-game view to show, or null
// when there is nothing mirrored this frame.
inline const gsr::map_panel::PreGameView* update(const Game& g, gba::GbaBus* bus,
                                                 const gba::GbaPpu* ppu, unsigned map) {
    State& st = state();
    st.next_bg = st.next_obj = 0;
    // The frame the top screen is showing, as the VBlank latch captured it:
    // its first row's registers and its OAM. The live bus can already be
    // part-way into the next frame by the time this runs.
    if (bus == nullptr || ppu == nullptr || !ppu->has_latched_native_scene_state())
        return nullptr;
    const std::uint8_t* io = ppu->latched_native_line_io();
    const std::uint8_t* oam = ppu->latched_native_oam();
    const Screen before = st.screen;
    st.screen = classify(io, oam, map);

    static const bool trace = gbarecomp::env_flag("GSR_PREGAME_TRACE");
    if (trace)
        std::fprintf(stderr, "[pregame] frame=%llu map=%u screen=%s dc=0x%04X applied=%u/%u\n",
                     static_cast<unsigned long long>(ppu->frame_count()), map,
                     screen_name(st.screen), io16(io, 0), gba::g_panel_hide_bg,
                     gba::g_panel_hide_obj_prio);

    // What the frame being presented was rastered with, and what this frame
    // would hide on the next one.
    const unsigned applied_bg = gba::g_panel_hide_bg, applied_obj = gba::g_panel_hide_obj_prio;
    const bool allowed = st.enabled && gsr::map_panel::panel_up() &&
        !ppu->view_expanded() && int(ppu->render_width()) == kW &&
        int(ppu->render_height()) == kH;
    unsigned want_bg = 0, want_obj = 0;
    if (allowed && st.screen == Screen::Title) { want_bg = kTitleBg; want_obj = kTitleObj; }
    if (allowed && st.screen == Screen::Menu) { want_bg = kMenuBg; want_obj = kMenuObj; }
    const unsigned show_bg = want_bg | applied_bg, show_obj = want_obj | applied_obj;

    if (st.screen != before) {
        std::fprintf(stderr, "[pregame] %s -> %s (map %u, panel %s)\n", screen_name(before),
                     screen_name(st.screen), map, allowed ? "up" : "not up");
        GSR_PANEL_LOG("pregame %s map=%u allowed=%d mirror_us=%.0f", screen_name(st.screen),
                      map, int(allowed), st.frames > 0 ? st.mirror_us / st.frames : 0.0);
        if (st.screen != Screen::Title) {
            st.title_x0 = kW; st.title_y0 = kH; st.title_x1 = 0; st.title_y1 = 0;
        }
    }
    if (show_bg == 0u && show_obj == 0u) return nullptr;

    // The mirror: only what is (or is about to be) hidden on the top screen,
    // over the panel's own ground.
    const auto t0 = std::chrono::steady_clock::now();
    std::array<std::uint8_t, 0x400> pal{};
    std::memcpy(pal.data(), ppu->latched_native_pal(), pal.size());
    pal[0] = std::uint8_t(gsr::map_panel::kPreGroundBgr555 & 0xFFu);
    pal[1] = std::uint8_t(gsr::map_panel::kPreGroundBgr555 >> 8);
    const bool drawn =
        ppu->render_latched_scene_showing(st.mirror.data(), pal.data(), show_bg, show_obj);
    if (!drawn) {
        if (trace)
            std::fprintf(stderr, "[pregame] frame=%llu mirror refused (rows %s)\n",
                         static_cast<unsigned long long>(ppu->frame_count()),
                         ppu->view_expanded() ? "expanded" : "incomplete");
        // Nothing can be shown below, so nothing more is hidden above. What
        // the presented frame already hid is one frame, and it ends here.
        return nullptr;
    }
    if ((show_bg & kMenuBg) && g.paint_overlays != nullptr)
        g.paint_overlays(st.mirror.data(), kW, kH);
    st.mirror_us += std::chrono::duration<double, std::micro>(
        std::chrono::steady_clock::now() - t0).count();
    st.frames += 1;
    if (static_cast<unsigned long long>(st.frames) % 600ull == 0ull) {
        const auto& c = gsr::map_panel::pregame_compose_cost();
        std::fprintf(stderr, "[pregame] mirror cost: %.0f us a frame over %.0f frames; "
                     "compose %.0f us, %llu composes\n",
                     st.mirror_us / st.frames, st.frames, c.mean(), c.count);
        GSR_PANEL_LOG("pregame mirror %.0f us/frame over %.0f; compose %.0f us x%llu",
                      st.mirror_us / st.frames, st.frames, c.mean(), c.count);
    }
    st.next_bg = want_bg;
    st.next_obj = want_obj;

    // Layout.
    gsr::map_panel::PreGameView& v = st.view;
    v.mirror = st.mirror.data();
    const bool title_view = (show_bg & kMenuBg) == 0u;
    if (title_view) {
        const Census c = census(oam);
        if (c.n > 0 && c.all_prio0) {
            st.title_x0 = std::min(st.title_x0, c.x0); st.title_y0 = std::min(st.title_y0, c.y0);
            st.title_x1 = std::max(st.title_x1, c.x1); st.title_y1 = std::max(st.title_y1, c.y1);
        }
        if (st.title_x1 <= st.title_x0) return nullptr;    // nothing seen yet
        const int m = 4;
        v.crop_x = std::max(0, st.title_x0 - m);
        v.crop_y = std::max(0, st.title_y0 - m);
        v.crop_w = std::min(kW, st.title_x1 + m) - v.crop_x;
        v.crop_h = std::min(kH, st.title_y1 + m) - v.crop_y;
        v.boxed = false;
    } else {
        // Full picture as soon as anything is drawn above the strip; back to
        // the strip when nothing is. A frame with nothing at all keeps the
        // last layout, so a fade does not flip it.
        int top = kH;
        for (int y = 0; y < kH && top == kH; ++y) {
            const std::uint8_t* row = st.mirror.data() + std::size_t(y) * kW * 3u;
            for (int x = 0; x < kW; ++x) {
                const std::uint8_t* p = row + std::size_t(x) * 3u;
                if (p[0] != gsr::map_panel::kPreGroundR || p[1] != gsr::map_panel::kPreGroundG ||
                    p[2] != gsr::map_panel::kPreGroundB) { top = y; break; }
            }
        }
        if (top < kH) st.menu_strip = top >= kStripTop;
        v.crop_x = 0;
        v.crop_w = kW;
        v.crop_y = st.menu_strip ? kStripTop : 0;
        v.crop_h = kH - v.crop_y;
        v.boxed = true;
    }
    std::uint32_t h = 2166136261u;
    for (int y = v.crop_y; y < v.crop_y + v.crop_h; ++y)
        h = fnv(st.mirror.data() + (std::size_t(y) * kW + v.crop_x) * 3u,
                std::size_t(v.crop_w) * 3u, h);
    h = fnv(reinterpret_cast<const std::uint8_t*>(&v.crop_y), sizeof v.crop_y, h);
    h = fnv(reinterpret_cast<const std::uint8_t*>(&v.crop_x), sizeof v.crop_x, h);
    v.hash = h;
    return &v;
}

// Is the menu's BG0 hidden on the frame being presented? The host painters
// that belong to the menu stay off the top screen exactly then.
inline bool menu_hidden_on_top() { return (gba::g_panel_hide_bg & kMenuBg) != 0u; }

// The title menu's copyright notice, painted out of the top screen. Only
// while the menu really is hidden there (so the picture is the console's,
// not the card's, and the windows that would cover the logo are gone), and
// only when the rows bounding the notice are one flat colour: that colour is
// the backdrop the notice sits on, so filling with it is exact, and a screen
// whose picture is anything else -- a revision that moved its logo, a reset
// mid-menu -- fails the test and keeps its pixels.
inline void paint_top(const Game& g, std::uint8_t* rgb, int width, int height, bool direct) {
    if (g.copyright_bottom <= g.copyright_top || rgb == nullptr || direct) return;
    if (width != kW || height != kH || !menu_hidden_on_top() || state().screen != Screen::Menu)
        return;
    const int above = g.copyright_top - 1, below = g.copyright_bottom;
    if (above < 0 || below >= kH) return;
    const std::uint8_t* ref = rgb + std::size_t(above) * kW * 3u;
    auto flat = [&](int y) {
        const std::uint8_t* row = rgb + std::size_t(y) * kW * 3u;
        for (int x = 0; x < kW; ++x)
            if (!std::equal(ref, ref + 3, row + std::size_t(x) * 3u)) return false;
        return true;
    };
    if (!flat(above) || !flat(below)) return;
    for (int y = g.copyright_top; y < g.copyright_bottom; ++y)
        for (int x = 0; x < kW; ++x)
            std::memcpy(rgb + (std::size_t(y) * kW + x) * 3u, ref, 3);
}

// The end of every present: apply this frame's decision for the next frame,
// and forget it, so the next frame must decide again.
inline void end_of_present() {
    State& st = state();
    gba::g_panel_hide_bg = st.next_bg;
    gba::g_panel_hide_obj_prio = st.next_obj;
    st.next_bg = st.next_obj = 0;
}

// RAII for the present hooks, which return from more than one place.
struct ApplyAtEnd {
    ~ApplyAtEnd() { end_of_present(); }
};

}  // namespace gsr::pregame
