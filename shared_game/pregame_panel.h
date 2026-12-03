#pragma once

// The pre-game screens on the bottom screen. One copy for both games.
//
// Phase 1, the title screen: PRESS START moves to the bottom screen, and the
// copyright notice stays on the top with the title art and logo (the owner's
// call: the notice is part of the title picture itself, so it cannot leave
// the top without cropping the art). thor/notes/2026-12-02-title-screens.md.
//
// HOW, measured rather than assumed:
//
//   * PRESS START is three priority-0 sprites, in both games, and nothing
//     else on the title is. So the top screen loses it through the engine's
//     own suppression (gba_ppu.h g_panel_hide_*), and the bottom screen gets
//     it back from the same frame, re-rendered with only that sprite priority
//     (GbaPpu::render_latched_scene_showing). Nothing here keeps time.
//   * The console's backdrop is replaced by the panel's ground for that
//     re-render. The game fades PRESS START with its own alpha blend against
//     the backdrop among other things, so it fades against the panel exactly
//     as it fades against the title.
//
// WHEN. The map number reads 0 through the intro, the attract loop, the
// title and New Game's name entry, so it cannot say this on its own. The
// title is recognised by its construction: map 0, DISPCNT 0x1540, BG0CNT
// 0x0400, BG2CNT 0x0681, and every sprite on screen priority 0 and in one
// short band in the lower half. The Camelot logo has the same registers and
// no sprites; the sprites leave OAM on the first frame of the fade into the
// attract loop and on START, in both games, so this ends exactly there.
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
    "PRESS START is shown on the bottom screen, and the top screen keeps the "
    "title. Off: it stays on the top screen as the game draws it.";

enum class Screen { None, Title };
inline const char* screen_name(Screen s) {
    return s == Screen::Title ? "title" : "none";
}

// What each screen moves, as layer bits (bit n = BG n) and OBJ priority bits.
inline constexpr unsigned kTitleBg = 0x0u, kTitleObj = 0x1u;   // PRESS START

// What differs between the two games. Nothing yet, on the title.
struct Game {};

constexpr int kW = gsr::map_panel::kViewW, kH = gsr::map_panel::kViewH;

struct State {
    bool enabled = true;          // F1's switch
    Screen screen = Screen::None; // decided this frame
    unsigned next_bg = 0, next_obj = 0;   // applied at the end of this present
    std::array<std::uint8_t, kW * kH * 3> mirror{};
    gsr::map_panel::PreGameView view;
    // Layout memory: PRESS START's box grows only while the title is up.
    int title_x0 = kW, title_y0 = kH, title_x1 = 0, title_y1 = 0;
    // Cost, for the note and the device log.
    double mirror_us = 0, frames = 0;
};
inline State& state() { static State s; return s; }

inline void refresh_enabled() {
    state().enabled = gbarecomp::game_option_get(kOptionKey, 1) != 0;
}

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

// The title's registers, measured in both games.
inline bool title_registers(const std::uint8_t* io) {
    return io16(io, 0x00) == 0x1540u && io16(io, 0x08) == 0x0400u &&
           io16(io, 0x0C) == 0x0681u;
}
inline Screen classify(const std::uint8_t* io, const std::uint8_t* oam, unsigned map) {
    const Census c = census(oam);
    const bool title = map == 0u && title_registers(io) && c.n > 0 && c.all_prio0 &&
                       c.y0 >= kH * 3 / 5 && c.y1 - c.y0 <= 16;
    return title ? Screen::Title : Screen::None;
}

inline std::uint32_t fnv(const std::uint8_t* p, std::size_t n, std::uint32_t h) {
    for (std::size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

// Once per presented frame, from each game's publish_from_bus(), BEFORE
// anything in it can return early. Returns the pre-game view to show, or null
// when there is nothing mirrored this frame.
inline const gsr::map_panel::PreGameView* update(const Game&, gba::GbaBus* bus,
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
    {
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
