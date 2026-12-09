#pragma once

// The lists inside the menus, both games: where each one's cursor is, for
// the bottom screen's taps (pregame_panel.h). Read on the list routine's
// frame call (each game's hook on its frame routine, keyed by the return
// address), as name_entry.h reads the keyboard's.
//
// Two kinds, measured in both games (thor/notes/2026-12-09-list-touch.md):
//  - Grid: a fixed layout of cells, the cursor an index into them (row by
//    row): "Whose item?"-style party heads, four to a row at the top left,
//    24 px apart, one row shown; an item's commands, three by two.
//    Left/Right step one cell, Up/Down one row.
//  - List: a paged list of five rows, 16 px apart (Items, Psynergy, the
//    Status screen's Psynergy); its row and page are words on the routine's
//    stack, its length the list object's +0x14; Up/Down step one row
//    within the page.
// Both draw the game's hand (OAM tile 260, 16x16, priority 0) beside the
// cursor: a List's rows are placed from it.
//
// GSR_FRAME_CALL_TRACE=1 (research): every frame call prints its return
// address, sp, r4-r11 and the 16 words above sp, so a list's cursor can be
// found by moving it and diffing.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "gba_bus.h"
#include "gba_ppu.h"
#include "runtime_bus_bridge.h"

namespace gsr::menu_lists {

enum class Kind : std::uint8_t { None, Grid, List };

// A value at the frame call: a register (reg >= 0) or a word at sp + off.
struct Slot {
    std::int8_t reg = -1;
    std::uint8_t off = 0;
};

// A Grid's cells: `cols` x `rows` shown, each w x h from (x0, y0); taps up
// to `slack` px above or below them count for the nearest row.
struct Layout {
    std::int16_t x0 = 0, y0 = 0, w = 0, h = 0, cols = 1, rows = 1, slack = 0;
    // Rows of uneven height: their tops, rows + 1 of them (the last is the
    // bottom). Null: rows h px apart from y0.
    const std::int16_t* row_y = nullptr;
    // Reaching the entry presses A, unless false (then nothing).
    bool press_a = true;
    // A row with a value: a tap from value_x on is Left (before value_mid)
    // or Right (from it) once the cursor is there. -1: none.
    std::int16_t value_x = -1, value_mid = 0;
};

struct GridSite {
    std::uint32_t lr = 0;
    Slot cursor, count;
    std::int16_t fixed_count = 0;      // > 0: the count, not a slot
    Layout layout;
};

// Party heads, four to a row at the top left ("Whose item?").
inline constexpr Layout kHeads{4, 0, 24, 32, 4, 1, 0};
// An item's commands: Use Equip Details / Give Remove Drop.
inline constexpr Layout kItemCommands{108, 29, 40, 8, 3, 2, 3};
// A shop's wares: icons 32 px apart from x 8, y 104, price tags below.
inline constexpr Layout kShopRow{4, 98, 32, 36, 7, 1, 0};
// Quality of Life (quality_of_life_menu.h, painted from 16,24): six rows,
// 12 px apart, text from y 38; its title line above, its help line at 120.
inline constexpr Layout kQolRows{16, 36, 208, 12, 1, 6, 0};
inline constexpr int kQolTitleY0 = 22, kQolHelpY0 = 118;
// The game's settings (Pause > settings): Window color, Window brightness,
// Message speed (two lines), Speech, Difficulty; Up/Down wrap over the
// five, Left/Right change the value, A and B close the screen.
inline constexpr std::int16_t kSettingsRowY[] = {46, 62, 78, 104, 130, 154};
inline constexpr Layout kSettings{8, 46, 224, 0, 1, 5, 0, kSettingsRowY, false, 120, 176};

// What reaching the tapped entry presses.
enum class End : std::uint8_t { A, None, Left, Right };
inline End end_for(const Layout& l, int cx) {
    if (l.value_x >= 0 && cx >= l.value_x) return cx < l.value_mid ? End::Left : End::Right;
    return l.press_a ? End::A : End::None;
}

struct ListSite {
    std::uint32_t lr = 0;
    Slot object;                       // the list object; its +0x14 is the length
    std::uint8_t row_off = 0, page_off = 0;   // words at sp + off
};

inline constexpr int kRows = 5;        // every List site passes 5 to the paging helper
inline constexpr std::uint16_t kHandTile = 260;

struct Note {
    Kind kind = Kind::None;
    std::uint64_t frame = 0;
    int cursor = -1, count = 0;
    std::uint32_t row_addr = 0, page_addr = 0, site = 0;
    Layout layout;
};

inline Note& note() {
    static Note n;
    return n;
}

inline bool iwram_word(const gba::GbaBus* bus, std::uint32_t a, std::uint32_t* out) {
    if ((a >> 24) != 3u || (a & 0x7FFFu) + 4u > 0x8000u) return false;
    const std::uint8_t* p = const_cast<gba::GbaBus*>(bus)->iwram_ptr() + (a & 0x7FFFu);
    *out = p[0] | (p[1] << 8) | (p[2] << 16) | (std::uint32_t(p[3]) << 24);
    return true;
}

inline bool read_slot(const gba::GbaBus* bus, const std::uint32_t* r, Slot s, std::uint32_t* out) {
    if (s.reg >= 0) {
        *out = r[s.reg];
        return true;
    }
    return iwram_word(bus, r[13] + s.off, out);
}

inline void trace_frame_call(std::uint32_t lr, const std::uint32_t* r) {
    static const bool on = std::getenv("GSR_FRAME_CALL_TRACE") != nullptr;
    if (!on) return;
    gba::GbaBus* bus = gbarecomp::active_bus();
    const gba::GbaPpu* ppu = gbarecomp::active_ppu();
    if (bus == nullptr || ppu == nullptr) return;
    const std::uint32_t sp = r[13];
    std::fprintf(stderr, "[frame-call] f=%llu lr=%08X sp=%08X r4-11=%X,%X,%X,%X,%X,%X,%X,%X st=",
                 static_cast<unsigned long long>(ppu->frame_count()), lr, sp, r[4], r[5], r[6],
                 r[7], r[8], r[9], r[10], r[11]);
    for (int i = 0; i < 16; ++i) {
        std::uint32_t w = 0;
        iwram_word(bus, sp + 4u * std::uint32_t(i), &w);
        std::fprintf(stderr, "%s%X", i ? "," : "", w);
    }
    std::fprintf(stderr, "\n");
}

// From each game's frame-routine hook, every frame call. `lr` without its
// Thumb bit.
template <std::size_t NP, std::size_t NL>
inline void on_frame_call(std::uint32_t lr, const std::uint32_t* r, const GridSite (&grids)[NP],
                          const ListSite (&lists)[NL]) {
    trace_frame_call(lr, r);
    gba::GbaBus* bus = gbarecomp::active_bus();
    const gba::GbaPpu* ppu = gbarecomp::active_ppu();
    if (bus == nullptr || ppu == nullptr) return;
    for (const GridSite& s : grids) {
        if (s.lr != lr) continue;
        std::uint32_t cursor = 0, count = std::uint32_t(s.fixed_count);
        if (!read_slot(bus, r, s.cursor, &cursor)) return;
        if (s.fixed_count <= 0 && !read_slot(bus, r, s.count, &count)) return;
        if (count == 0 || count > 16 || cursor >= count) return;
        note() = Note{Kind::Grid, ppu->frame_count(), int(cursor), int(count), 0, 0, lr, s.layout};
        return;
    }
    for (const ListSite& s : lists) {
        if (s.lr != lr) continue;
        std::uint32_t object = 0;
        if (!read_slot(bus, r, s.object, &object)) return;
        if ((object >> 24) != 2u && (object >> 24) != 3u) return;
        const std::uint32_t count = bus->read32(object + 0x14u);
        if (count == 0 || count > 256) return;
        note() = Note{Kind::List, ppu->frame_count(), -1, int(count), r[13] + s.row_off,
                      r[13] + s.page_off, lr, Layout{}};
        return;
    }
}

struct View {
    Kind kind = Kind::None;
    int cursor = -1, count = 0;
    int first = 0;      // the entry in the first cell or row shown
    int row = 0;        // the cursor's row on screen
    std::uint32_t site = 0;
    Layout layout;
};

// The list whose routine made a frame call at most `age` frames ago (2: it
// is the one running; a list redrawing after a move makes its own frame
// calls elsewhere for a few frames).
inline bool view(const gba::GbaBus* bus, std::uint64_t now, View* out, std::uint64_t age = 2) {
    const Note& n = note();
    if (n.kind == Kind::None || now > n.frame + age) return false;
    View v;
    v.kind = n.kind;
    v.count = n.count;
    v.site = n.site;
    v.layout = n.layout;
    if (n.kind == Kind::Grid) {
        const int per_page = n.layout.cols * n.layout.rows;
        v.cursor = n.cursor;
        v.first = n.cursor / per_page * per_page;
        v.row = (n.cursor - v.first) / n.layout.cols;
    } else {
        std::uint32_t row = 0, page = 0;
        if (!iwram_word(bus, n.row_addr, &row) || !iwram_word(bus, n.page_addr, &page)) return false;
        if (row >= std::uint32_t(kRows) || page * kRows + row >= std::uint32_t(n.count)) return false;
        v.first = int(page) * kRows;
        v.row = int(row);
        v.cursor = v.first + v.row;
    }
    *out = v;
    return true;
}

// The game's hand on screen: its top-left, from the shown frame's OAM.
inline bool hand(const std::uint8_t* oam, int* x, int* y) {
    for (int i = 0; i < 128; ++i) {
        const std::uint8_t* e = oam + 8 * i;
        const std::uint16_t a0 = e[0] | (e[1] << 8), a1 = e[2] | (e[3] << 8), a2 = e[4] | (e[5] << 8);
        if ((a0 & 0x0300u) == 0x0200u) continue;                    // hidden
        if ((a0 & 0x0100u) != 0u) continue;                         // affine
        if ((a0 >> 14) != 0u || (a1 >> 14) != 1u) continue;        // 16x16
        if ((a2 & 0x03FFu) != kHandTile || ((a2 >> 10) & 3u) != 0u) continue;
        int hx = a1 & 0x1FF, hy = a0 & 0xFF;
        if (hx >= 256) hx -= 512;
        if (hy >= 160) hy -= 256;
        if (hx <= -16 || hx >= 240 || hy <= -16 || hy >= 160) continue;
        *x = hx;
        *y = hy;
        return true;
    }
    return false;
}

// The entry a tap at console (cx, cy) means, or -1.
//  Grid: the cell under the tap, on the page shown (the cursor's).
//  List: the rows are 16 px tall; the hand points at the cursor's, its top
//  10 px above the hand's. A tap counts right of the hand's left edge.
inline int hit(const View& v, int hx, int hy, int cx, int cy) {
    if (v.kind == Kind::Grid) {
        const Layout& l = v.layout;
        const int y1 = l.row_y != nullptr ? l.row_y[l.rows] : l.y0 + l.rows * l.h;
        if (cx < l.x0 || cx >= l.x0 + l.cols * l.w || cy < l.y0 - l.slack || cy >= y1 + l.slack)
            return -1;
        int row = 0;
        if (l.row_y != nullptr) {
            while (row + 1 < l.rows && cy >= l.row_y[row + 1]) ++row;
        } else {
            row = std::clamp((cy - l.y0 + l.h) / l.h - 1, 0, l.rows - 1);
        }
        const int t = v.first + row * l.cols + (cx - l.x0) / l.w;
        return t < v.count ? t : -1;
    }
    if (v.kind != Kind::List || cx < hx || cx >= 236) return -1;
    const int top = hy - 10;
    if (cy < top - 16 * v.row) return -1;
    const int r = v.row + (cy - top + 16 * kRows) / 16 - kRows;
    const int shown = std::min(kRows, v.count - v.first);
    return r >= 0 && r < shown ? v.first + r : -1;
}

}  // namespace gsr::menu_lists
