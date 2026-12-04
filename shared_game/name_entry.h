#pragma once

// New Game's name entry, both games: where the game's keyboard cursor is.
//
// Both games run the same naming routine (The Broken Seal 0x08020BD8, The
// Lost Age 0x08044558 behind its veneer at 0x080382F8; measured by reading
// both, thor/notes/2026-12-04-name-entry-touch.md). It keeps the cursor in
// registers, never in memory: the column in r6 (TBS) / r7 (TLA), the row in
// r7 / r8, and the keyboard's window in r8 / r10, whose halfwords +0xC/+0xE
// are its tile position. Once a frame the routine calls the frame routine
// with all three live, so each game notes them on that call (its own entry
// hook, keyed on the call's return address) and the bottom screen reads the
// last note. Nothing here writes the game.
//
// The grid, from the routine's own Left/Right/Up/Down code:
//   rows 0..5, columns 0..16 with 5, 11 and 17 skipped (three groups of
//   five), and column 18 holding DEL (row 4) and END (row 5) only.
//   Up/Down wrap over the six rows; on column 18 they swap DEL and END.
//   Left/Right step over the row's valid columns and wrap; column 18 is
//   valid only on rows 4 and 5.
//   START puts the cursor on END; A types, deletes or confirms; B deletes.
// The hand sprite sits at ((win.x + col) * 8 - 7, (win.y + row) * 8 + 15),
// and the glyph's 8x8 cell at ((win.x + col + 1) * 8, (win.y + row + 1) * 8).

#include <cstdint>

#include "gba_bus.h"
#include "gba_ppu.h"
#include "runtime_bus_bridge.h"

namespace gsr::name_entry {

inline constexpr int kRows = 6, kActionColumn = 18, kDelRow = 4, kEndRow = 5;

// The routine has started (each game's hook on it, only on the paths where
// it really runs, not where it is held or skipped): the frame, and who is
// told. The bottom screen hides the keyboard's layers from that moment, so
// the frame it is first drawn on never reaches the top screen (The Lost Age
// draws it before its first frame call).
struct Started {
    bool seen = false;
    std::uint64_t frame = 0;
    void (*listener)() = nullptr;
};
inline Started& started() { static Started s; return s; }
inline void note_start() {
    const gba::GbaPpu* ppu = gbarecomp::active_ppu();
    if (ppu == nullptr) return;
    Started& s = started();
    s.seen = true;
    s.frame = ppu->frame_count();
    if (s.listener != nullptr) s.listener();
}

struct Cursor {
    bool seen = false;
    int col = 0, row = 0;          // the routine's own numbers (see above)
    int win_x = 0, win_y = 0;      // the keyboard window's tile position
    std::uint64_t frame = 0;       // the PPU frame it was noted on
};
inline Cursor& last() { static Cursor c; return c; }

// From the game's hook on the naming routine's frame call: the routine's
// column, row and window pointer registers.
inline void note(std::uint32_t col, std::uint32_t row, std::uint32_t window) {
    gba::GbaBus* bus = gbarecomp::active_bus();
    const gba::GbaPpu* ppu = gbarecomp::active_ppu();
    if (bus == nullptr || ppu == nullptr) return;
    // Straight from the arrays: no bus side effects.
    const std::uint8_t* p = nullptr;
    if ((window >> 24) == 2u && (window & 0x3FFFFu) + 0x10u <= 0x40000u)
        p = bus->ewram_ptr() + (window & 0x3FFFFu);
    else if ((window >> 24) == 3u && (window & 0x7FFFu) + 0x10u <= 0x8000u)
        p = bus->iwram_ptr() + (window & 0x7FFFu);
    if (p == nullptr || col > std::uint32_t(kActionColumn) || row >= std::uint32_t(kRows)) {
        last().seen = false;
        return;
    }
    Cursor& c = last();
    c.seen = true;
    c.col = int(col);
    c.row = int(row);
    c.win_x = p[0xC] | (p[0xD] << 8);
    c.win_y = p[0xE] | (p[0xF] << 8);
    c.frame = ppu->frame_count();
}

// Is column `col` on row `row` somewhere the cursor can be?
inline bool valid(int col, int row) {
    if (row < 0 || row >= kRows) return false;
    if (col == kActionColumn) return row == kDelRow || row == kEndRow;
    return col >= 0 && col <= 16 && col != 5 && col != 11;
}

}  // namespace gsr::name_entry
