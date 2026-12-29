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
// GSR_FRAME_CALL_TRACE=<n> (research): every frame call prints its return
// address, sp, r4-r11 and the n (16..64) words above sp, so a list's cursor can be
// found by moving it and diffing.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "gba_bus.h"
#include "gba_ppu.h"
#include "runtime_bus_bridge.h"
#include "runtime_arm.h"

namespace gsr::menu_lists {

enum class Kind : std::uint8_t { None, Grid, List, Djinn, Confirm, Pages, Paged, Target };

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
    // A single row that wraps at both ends (a shop's quantity): a walk goes
    // the shorter way round.
    bool wrap = false;
};

struct GridSite {
    std::uint32_t lr = 0;
    Slot cursor, count;
    std::int16_t fixed_count = 0;      // > 0: the count, not a slot
    Layout layout;
    // >= 0: the count is the signed byte this far past the `count` slot's
    // value (a pointer), not the value itself.
    std::int16_t count_byte = -1;
    // The cursor and count slots hold pointers to the words (battle's icon
    // rows).
    bool deref = false;
    // With deref, >= 0: each entry's id, a word each from this far past the
    // cursor's word, -1 ending them (battle's icon rows: 8).
    std::int16_t ids_off = -1;
    // Thor fork (2026-12-28, thor/notes/2026-12-28-shop-compare.md): the
    // entries' ids in a workspace the game holds, halfwords from `ws_ids`
    // past the pointer in the IWRAM word `ws_slot` (a shop's wares, its
    // party picks). 0: none.
    std::uint32_t ws_slot = 0;
    std::uint16_t ws_ids = 0;
};

// Party heads, four to a row at the top left ("Whose item?").
inline constexpr Layout kHeads{4, 0, 24, 32, 4, 1, 0};
// An item's commands: Use Equip Details / Give Remove Drop.
inline constexpr Layout kItemCommands{108, 29, 40, 8, 3, 2, 3};
// A shop's wares: icons 32 px apart from x 8, y 104, price tags below.
inline constexpr Layout kShopRow{4, 98, 32, 36, 7, 1, 0};
// A shop's quantity ("How many will you sell?", Thor fork 2026-12-28): the
// cursor is the quantity less one, Left/Right step it and wrap, the count is
// how many the hero has (TBS 0x080B16B8, TLA 0x081097A0).
inline constexpr Layout kShopQuantity{0, 0, 0, 0, 99, 1, 0, nullptr, true, -1, 0, true};
// A shop's party heads (Sell: whose item; Buy: who carries it): 32x32
// sprites 24 px apart from x 0, y 98.
inline constexpr Layout kShopHeads{4, 98, 24, 32, 4, 1, 0};
// A member's items to sell: 16 px icons, five to a row from (144, 104),
// three rows.
inline constexpr Layout kSellItems{144, 104, 16, 16, 5, 3, 0};
// Quality of Life (quality_of_life_menu.h, painted from 16,24): six rows,
// 12 px apart, text from y 38; its title line above, its help line at 120.
inline constexpr Layout kQolRows{16, 36, 208, 12, 1, 6, 0};
inline constexpr int kQolTitleY0 = 22, kQolHelpY0 = 118;
// The game's settings (Pause > settings): Window color, Window brightness,
// Message speed (two lines), Speech, Difficulty; Up/Down wrap over the
// five, Left/Right change the value, A and B close the screen.
inline constexpr std::int16_t kSettingsRowY[] = {46, 62, 78, 104, 130, 154};
inline constexpr Layout kSettings{8, 46, 224, 0, 1, 5, 0, kSettingsRowY, false, 120, 176};

// Battle's icon rows (Fight / Run / Status, and each member's commands):
// 24 px icons on the bottom band, rows 136-159. Their left edge comes from
// the highlight sprite (x0 -1 here; menu_lists::icon_row_x0), one icon per
// entry (cols = the count, set when noted). Each icon's id is a word 8 bytes
// past the cursor's (GridSite::ids_off): Fight 0E Run 04 Status 07; Attack
// 00 Psynergy 01 Djinn 0F Summon 10 Item 02 Defend 03 (both games,
// thor/notes/2026-12-27-pick-by-id.md).
inline constexpr Layout kBattleIcons{-1, 128, 24, 32, 1, 1, 0};
inline constexpr std::uint16_t kBattleFight = 0x0Eu;
inline constexpr std::int16_t kBattleIconIds = 8;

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

// Battle's pickers (Psynergy, Djinn, Summon, Item): a page of `rows` rows,
// 16 px apart; the row, the page's first entry and the count are a register
// or a stack word each at the frame call. Up/Down step within the page,
// Left/Right turn it. The hand is OAM tile 4 (16x16, priority 0), its top
// 8 px below its row's (it bobs a pixel). A page marker ("1/2" and arrows)
// sits on the box's top edge at the right when there is more than one page.
// Thor fork (2026-12-28): which picker it is and where its entries are, for
// the bottom screen's own battle menu (battle_menu.h), measured in both games
// (thor/notes/2026-12-28-battle-menu.md): Psynergy u16 ability ids at [sp+48],
// Item u16 item words at [sp+4C] (the battle's order, not the record's), Djinn
// u32 at [sp+38] (index, element << 8, state << 16: 0 Set, 1 Standby), Summon
// bytes at sp+F0 itself (summon table ids, usable ones first; `inline_list`).
enum class Picker : std::uint8_t { None, Psynergy, Djinn, Summon, Item };
struct PagedSite {
    std::uint32_t lr = 0;
    Slot row, first, count;
    std::int8_t rows = 5;
    Picker picker = Picker::None;
    Slot list;                         // a pointer to the entries, or (inline_list) sp + list.off
    bool inline_list = false;
};
inline constexpr int kPickerIds = 32;  // the longest list: 32 Psynergy slots
inline constexpr std::uint16_t kBattleHandTile = 4;
inline constexpr int kBattleHandDy = 8, kPageMarkX0 = 204;

// Battle's target pick: the cursor and count are stack words, the targets a
// list of halfword ids (0xFE: skipped; 0x80 and up: enemies). Left/Right
// step through it, wrapping. Allies: entry i is the bottom screen's party
// HP box column i (measured, both games); the box sits at the top right,
// one 48 px column a member, rows 0-25. Enemies: only the targeted one's
// name shows below, so a tap on it (anything but the HP box, the ground or
// the band) is A.
// `range` is the ability's range (1 one target, 2 three, 6 a summon's...);
// 0xFF takes the whole side and the game ignores Left/Right there (Vine,
// Granite; measured, both games, sp+0x54), so every name or column is A.
// `context_slot`: the IWRAM word holding the battle's context, whose
// `allies_off` is its ally list, halfword character ids in battle order
// (0xFF ends it). A column of the HP box is that member, found in the
// target list by id (measured, both games: the list's ids are the target
// pick's allies in column order, 3 and 4 members). 0: column i is entry i.
struct TargetSite {
    std::uint32_t lr = 0;
    Slot cursor, count, list, range;
    std::uint32_t context_slot = 0;
    std::uint16_t allies_off = 0;
};
inline constexpr std::uint32_t kRangeWholeSide = 0xFFu;
inline constexpr int kTargets = 8;
// A Grid's ids (GridSite ids_off, ws_ids): up to a Grid's 16 entries.
inline constexpr int kIds = 16;
inline constexpr int kHpCols = 4;      // the battle's allies, one HP box column each
inline constexpr int kHpBoxY1 = 26, kHpColW = 48, kBattleBandY = 136;

// The Djinn screen: a column per party member (heads at the top), that
// member's Djinn in 8 px rows below. Left/Right move along the columns,
// Up/Down along the column's Djinn. Read at its frame call: the column, the
// row, the party count (a byte at `party_off` past the pointer in `party`)
// and each column's Djinn count (bytes at `rows_off` past `rows`).
struct DjinnSite {
    std::uint32_t lr = 0;
    Slot col, row, party;
    std::uint16_t party_off = 0;
    Slot rows;
    std::uint16_t rows_off = 0;
    // A on a Djinni asks what to do with it, one option per column, at the
    // same frame call. TBS (Set/Standby, Trade, Give): the row slot then
    // holds no row, and these hold the option and a nonzero while it is up. TLA (Set, Trade, Give per
    // member): the column is the option, and `mode` is nonzero.
    bool has_choice = false;
    Slot choice, choices;
    bool has_mode = false;
    Slot mode;
    // Who and what each place is: the columns' members, halfword character
    // ids `members_off` into the `party` block; each column's Djinn,
    // `djinn_stride` bytes a column from `rows`, a halfword each whose low
    // byte is the Djinni (element * 0x20 + index; the high byte its owner).
    // Measured both games (thor/notes/2026-12-27-pick-by-id.md). 0: none.
    std::uint16_t members_off = 0;
    std::uint16_t djinn_stride = 0;
};
inline constexpr int kDjinnCols = 8;   // the most party members
inline constexpr int kDjinnAnyRow = 15;  // an entry's row when only the column counts
// Columns are 56 px apart; the hand sits at a column's left (x 0, 56, 112,
// 168), its names from 8 px right of it. Rows: 8 px on the 8 px grid, the
// cursor's top 3 px above the hand's (which bobs a pixel); heads above y 64,
// the help box from y 120. On the top
// line, the left box's "L: Char. Status" is L, the right box ("R: Set") R.
inline constexpr std::uint16_t kDjinnHandTile = 268;
inline constexpr int kDjinnColW = 56, kDjinnHeadY0 = 28, kDjinnRowsY0 = 64, kDjinnRowsY1 = 120;
inline constexpr int kDjinnLineY0 = 22, kDjinnLineY1 = 34, kDjinnRightX0 = 104;

// The Djinn screen's "Is this OK?" after Set, Trade or Give: A or B, and R
// (each member's Psynergy in turn) for Trade and Give. `pair` reads 0 for
// Set, 2 for Trade / Give, 1 once R has turned their page. The question is in the top box
// (to y 34); Trade and Give show "R: <name>'s Psy" on its third line.
struct ConfirmSite {
    std::uint32_t lr = 0;
    Slot pair;
};
inline constexpr int kConfirmTopY1 = 34, kConfirmRY0 = 18, kConfirmRX0 = 112;

// A screen with no cursor: Status pick > Select's "Current Djinn". Left /
// Right turn its page (two in TLA, one in TBS); A, B and Select close it.
// Its "SE: Return" box is top right (x 104 on, above y 34).
//
// Battle's Status screen (Fight row, third icon) is one too: L / R switch
// the member, B closes it, and it fills the screen. `members`: its help box
// ("Use the L & R Buttons...", from y 118) is L on its left half, and any
// other tap is R (the next member).
struct PagesSite {
    std::uint32_t lr = 0;
    bool members = false;
};
inline constexpr int kPagesReturnX0 = 104, kPagesReturnY1 = 34;
inline constexpr int kStatusHelpY0 = 118;

struct Note {
    Kind kind = Kind::None;
    std::uint64_t frame = 0;
    int cursor = -1, count = 0;
    std::uint32_t row_addr = 0, page_addr = 0, site = 0;
    Layout layout;
    int cols = 0;                        // Djinn: party members, and each one's Djinn
    std::int8_t col_rows[kDjinnCols] = {};
    bool choice = false;                 // Djinn: the choice after A (cols = options)
    // Djinn, The Lost Age's choice (DjinnSite::has_mode): the hand moves over
    // the whole screen, the column is the member and this the row (the
    // other member's Djinni a Trade takes); -1 otherwise.
    int choice_row = -1;
    bool choice_grid = false;            // this screen's choice is that one (The Lost Age's)
    int first = 0, rows = 0;             // Paged: the page's first entry, rows a page
    bool allies = false;                 // Target: allies (else enemies)
    unsigned skip = 0;                   // Target: entries that cannot be chosen (bits)
    std::uint16_t ids[kIds] = {};        // Target: the candidates' unit ids (0x80+ enemies);
                                         // Grid with has_ids: each entry's id
    bool has_ids = false;                // Grid: ids holds the entries' ids
    bool whole_side = false;             // Target: range 0xFF, the cursor cannot move
    std::uint32_t sp = 0;                // Grid: sp at the frame call (the routine's locals)
    std::uint16_t hp_cols[kHpCols] = {}; // Target: the HP box columns' members (TargetSite)
    int hp_n = 0;                        // ... how many; 0: not read
    std::uint32_t members_at = 0, djinn_at = 0, djinn_stride = 0;   // Djinn: as DjinnSite
    // Paged (Thor fork, 2026-12-28): the picker and its entries' ids, as
    // PagedSite reads them (Psynergy: the ability id; Item: the item word;
    // Djinn: the u32 entry; Summon: the summon id); npids 0: not read.
    Picker picker = Picker::None;
    int npids = 0;
    std::uint32_t pids[kPickerIds] = {};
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

// A halfword of EWRAM or IWRAM straight from the arrays (no bus side
// effects), or 0xFFFF anywhere else.
inline std::uint16_t ram16(const gba::GbaBus* bus, std::uint32_t a) {
    gba::GbaBus* b = const_cast<gba::GbaBus*>(bus);
    const std::uint32_t o = a & 0xFFFFFFu;
    const std::uint8_t* p = (a >> 24) == 2u && o + 2u <= 0x40000u ? b->ewram_ptr() + o
                            : (a >> 24) == 3u && o + 2u <= 0x8000u ? b->iwram_ptr() + o
                                                                   : nullptr;
    return p == nullptr ? 0xFFFFu : std::uint16_t(p[0] | (p[1] << 8));
}

inline bool read_slot(const gba::GbaBus* bus, const std::uint32_t* r, Slot s, std::uint32_t* out) {
    if (s.reg >= 0) {
        *out = r[s.reg];
        return true;
    }
    return iwram_word(bus, r[13] + s.off, out);
}

inline void trace_frame_call(std::uint32_t lr, const std::uint32_t* r) {
    // The value is the stack words to print: 16 at least (=1 gives 16), 64 at most.
    static const int words = [] {
        const char* e = std::getenv("GSR_FRAME_CALL_TRACE");
        return e == nullptr ? 0 : std::clamp(std::atoi(e), 16, 64);
    }();
    if (words == 0) return;
    gba::GbaBus* bus = gbarecomp::active_bus();
    const gba::GbaPpu* ppu = gbarecomp::active_ppu();
    if (bus == nullptr || ppu == nullptr) return;
    const std::uint32_t sp = r[13];
    std::fprintf(stderr, "[frame-call] f=%llu lr=%08X sp=%08X r4-11=%X,%X,%X,%X,%X,%X,%X,%X st=",
                 static_cast<unsigned long long>(ppu->frame_count()), lr, sp, r[4], r[5], r[6],
                 r[7], r[8], r[9], r[10], r[11]);
    for (int i = 0; i < words; ++i) {
        std::uint32_t w = 0;
        iwram_word(bus, sp + 4u * std::uint32_t(i), &w);
        std::fprintf(stderr, "%s%X", i ? "," : "", w);
    }
    std::fprintf(stderr, "\n");
}

// GSR_ENTRY_TRACE=<lo>-<hi>[,<lo>-<hi>...] (research, hex): every entry to a
// guest routine in [lo, hi) prints its pc, return address and frame. From
// each game's entry observer, before its ROM filter. Found the battle
// pickers' waits; up to four ranges (a shop's comparison window and the
// number and text draws it calls, thor/notes/2026-12-28-shop-compare.md).
inline void trace_entry(std::uint32_t pc, std::uint32_t lr) {
    struct Range { std::uint32_t lo = 0, hi = 0; };
    static const std::array<Range, 4> ranges = [] {
        std::array<Range, 4> r{};
        const char* e = std::getenv("GSR_ENTRY_TRACE");
        for (std::size_t i = 0; e != nullptr && *e != '\0' && i < r.size(); ++i) {
            char* end = nullptr;
            r[i].lo = std::uint32_t(std::strtoul(e, &end, 16));
            if (end == e) break;
            r[i].hi = *end == '-' ? std::uint32_t(std::strtoul(end + 1, &end, 16)) : r[i].lo + 1u;
            e = *end == ',' ? end + 1 : end;
        }
        return r;
    }();
    bool in = false;
    for (const Range& r : ranges) in = in || (r.hi != 0u && pc >= r.lo && pc < r.hi);
    if (!in) return;
    // GSR_ENTRY_TRACE_FRAMES=<lo>-<hi> (decimal): only those frames.
    static const std::uint64_t frames = [] {
        const char* e = std::getenv("GSR_ENTRY_TRACE_FRAMES");
        if (e == nullptr) return std::uint64_t(0);
        char* end = nullptr;
        const std::uint64_t lo = std::strtoull(e, &end, 10);
        const std::uint64_t hi = *end == '-' ? std::strtoull(end + 1, nullptr, 10) : lo + 1;
        return lo << 32 | hi;
    }();
    const gba::GbaPpu* ppu = gbarecomp::active_ppu();
    const std::uint64_t f = ppu ? ppu->frame_count() : 0;
    if (frames != 0u && (f < (frames >> 32) || f >= (frames & 0xFFFFFFFFu))) return;
    std::fprintf(stderr, "[entry] f=%llu pc=%08X lr=%08X r0-3=%X,%X,%X,%X\n", static_cast<unsigned long long>(f), pc,
                 lr, g_cpu.R[0], g_cpu.R[1], g_cpu.R[2], g_cpu.R[3]);
}

// GSR_RAM_POKE=<frame>@<hex addr>=<hex byte>[,...] (research): writes the
// bytes on the first frame call at or after <frame>, once each. Used to give
// a test party more Djinn (thor/notes/2026-12-09-djinn-touch.md).
inline void research_poke(gba::GbaBus* bus, std::uint64_t frame) {
    struct Poke { std::uint64_t frame; std::uint32_t addr; std::uint8_t value; bool done; };
    static std::vector<Poke> pokes = [] {
        std::vector<Poke> v;
        const char* env = std::getenv("GSR_RAM_POKE");
        for (const char* c = env; c != nullptr && *c != '\0';) {
            char* end = nullptr;
            Poke p{std::strtoull(c, &end, 10), 0, 0, false};
            if (*end != '@') break;
            p.addr = std::uint32_t(std::strtoul(end + 1, &end, 16));
            if (*end != '=') break;
            p.value = std::uint8_t(std::strtoul(end + 1, &end, 16));
            v.push_back(p);
            c = *end == ',' ? end + 1 : end;
        }
        return v;
    }();
    for (Poke& p : pokes)
        if (!p.done && frame >= p.frame) {
            bus->write8(p.addr, p.value);
            p.done = true;
        }
}

// From each game's frame-routine hook, every frame call. `lr` without its
// Thumb bit.
template <std::size_t NP, std::size_t NL, std::size_t ND, std::size_t NC, std::size_t NG>
inline void on_frame_call(std::uint32_t lr, const std::uint32_t* r, const GridSite (&grids)[NP],
                          const ListSite (&lists)[NL], const DjinnSite (&djinn)[ND],
                          const ConfirmSite (&confirms)[NC], const PagesSite (&pages)[NG]) {
    trace_frame_call(lr, r);
    gba::GbaBus* bus = gbarecomp::active_bus();
    const gba::GbaPpu* ppu = gbarecomp::active_ppu();
    if (bus == nullptr || ppu == nullptr) return;
    research_poke(bus, ppu->frame_count());
    for (const GridSite& s : grids) {
        if (s.lr != lr) continue;
        std::uint32_t cursor = 0, count = std::uint32_t(s.fixed_count), ids_at = 0;
        if (!read_slot(bus, r, s.cursor, &cursor)) return;
        if (s.fixed_count <= 0 && !read_slot(bus, r, s.count, &count)) return;
        if (s.deref) {
            const auto ram = [](std::uint32_t a) { return (a >> 24) == 2u || (a >> 24) == 3u; };
            if (!ram(cursor) || !ram(count)) return;
            if (s.ids_off >= 0) ids_at = cursor + std::uint32_t(s.ids_off);
            cursor = bus->read32(cursor);
            count = bus->read32(count);
        }
        if (s.count_byte >= 0) {
            if ((count >> 24) != 2u && (count >> 24) != 3u) return;
            count = std::uint32_t(std::int8_t(bus->read8(count + std::uint32_t(s.count_byte))));
        }
        // A quantity row (kShopQuantity) counts up to a stack: 30 and more.
        if (count == 0 || count > (s.layout.wrap ? 99u : 16u) || cursor >= count) return;
        note() = Note{Kind::Grid, ppu->frame_count(), int(cursor), int(count), 0, 0, lr, s.layout};
        note().sp = r[13];
        if (s.layout.x0 < 0) note().layout.cols = std::int16_t(count);
        if (ids_at != 0u && count <= std::uint32_t(kTargets)) {
            for (std::uint32_t i = 0; i < count; ++i)
                note().ids[i] = std::uint16_t(bus->read32(ids_at + 4u * i));
            note().has_ids = true;
        }
        std::uint32_t ws = 0;
        if (s.ws_slot != 0u && iwram_word(bus, s.ws_slot, &ws) && ((ws >> 24) == 2u || (ws >> 24) == 3u) &&
            count <= std::uint32_t(kIds)) {
            for (std::uint32_t i = 0; i < count; ++i) note().ids[i] = ram16(bus, ws + s.ws_ids + 2u * i);
            note().has_ids = true;
        }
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
    for (const DjinnSite& s : djinn) {
        if (s.lr != lr) continue;
        std::uint32_t col = 0, row = 0, party = 0, rows = 0;
        if (!read_slot(bus, r, s.col, &col) || !read_slot(bus, r, s.row, &row) ||
            !read_slot(bus, r, s.party, &party) || !read_slot(bus, r, s.rows, &rows))
            return;
        const auto ram = [](std::uint32_t a) { return (a >> 24) == 2u || (a >> 24) == 3u; };
        if (!ram(party) || !ram(rows)) return;
        Note n{Kind::Djinn, ppu->frame_count(), 0, 0, 0, 0, lr, Layout{}};
        n.choice_grid = s.has_mode;
        n.cols = bus->read8(party + s.party_off);
        if (n.cols <= 0 || n.cols > kDjinnCols || col >= std::uint32_t(n.cols)) return;
        for (int c = 0; c < n.cols; ++c) n.col_rows[c] = std::int8_t(bus->read8(rows + s.rows_off + c));
        if (s.members_off != 0u && s.djinn_stride != 0u) {
            n.members_at = party + s.members_off;
            n.djinn_at = rows;
            n.djinn_stride = s.djinn_stride;
        }
        std::uint32_t mode = 0;
        // The Broken Seal's choice: one option per member. `choices` is
        // nonzero exactly while it is up (0 on the screen itself; 2 in the
        // choice with two members and with three, measured: not the option
        // count). The row slot usually holds a pointer then, but 0 with Give
        // on the second member's Djinni (measured), so `choices` decides.
        std::uint32_t choice = 0, choices = 0;
        const bool counted = s.has_choice && read_slot(bus, r, s.choice, &choice) &&
                             read_slot(bus, r, s.choices, &choices) && choices != 0;
        if (s.has_mode && read_slot(bus, r, s.mode, &mode) && mode != 0) {
            n.choice = true;
            n.choice_row = row < std::uint32_t(kDjinnAnyRow) ? int(row) : -1;
            row = kDjinnAnyRow;
        } else if (counted || row >= std::uint32_t(kDjinnAnyRow)) {
            if (!counted || choices > 4 || choice >= std::uint32_t(n.cols))
                return;
            n.choice = true;
            col = choice;
            row = kDjinnAnyRow;
        }
        n.cursor = int(col) * 16 + int(row);
        n.count = n.cols * 16;
        note() = n;
        return;
    }
    for (const ConfirmSite& s : confirms) {
        if (s.lr != lr) continue;
        std::uint32_t pair = 0;
        if (!read_slot(bus, r, s.pair, &pair) || pair > 2) return;
        Note n{Kind::Confirm, ppu->frame_count(), 0, 1, 0, 0, lr, Layout{}};
        n.cols = int(pair);
        note() = n;
        return;
    }
    for (const PagesSite& s : pages) {
        if (s.lr != lr) continue;
        note() = Note{Kind::Pages, ppu->frame_count(), 0, 1, 0, 0, lr, Layout{}};
        note().cols = s.members ? 1 : 0;
        return;
    }
}

// Battle's pickers and target pick, from the same frame-routine hook, every
// frame call (after on_frame_call).
template <std::size_t NP, std::size_t NT>
inline void on_battle_frame_call(std::uint32_t lr, const std::uint32_t* r,
                                 const PagedSite (&paged)[NP], const TargetSite (&targets)[NT]) {
    gba::GbaBus* bus = gbarecomp::active_bus();
    const gba::GbaPpu* ppu = gbarecomp::active_ppu();
    if (bus == nullptr || ppu == nullptr) return;
    for (const PagedSite& s : paged) {
        if (s.lr != lr) continue;
        std::uint32_t row = 0, first = 0, count = 0;
        if (!read_slot(bus, r, s.row, &row) || !read_slot(bus, r, s.first, &first) ||
            !read_slot(bus, r, s.count, &count))
            return;
        // An empty picker ("You have no Djinn.") may leave its count slot
        // unwritten: a note of no rows, for the ground (B) only.
        if (count == 0 || count > 256 || row >= std::uint32_t(s.rows) || first % std::uint32_t(s.rows) != 0u ||
            first + row >= count)
            row = first = count = 0;
        Note n{Kind::Paged, ppu->frame_count(), int(first + row), int(count), 0, 0, lr, Layout{}};
        n.first = int(first);
        n.rows = s.rows;
        n.sp = r[13];
        n.picker = s.picker;
        std::uint32_t at = 0;
        const bool have = s.picker != Picker::None && count > 0 &&
                          (s.inline_list ? (at = r[13] + s.list.off, true) : read_slot(bus, r, s.list, &at)) &&
                          ((at >> 24) == 2u || (at >> 24) == 3u);
        if (have) {
            n.npids = int(std::min<std::uint32_t>(count, std::uint32_t(kPickerIds)));
            for (int i = 0; i < n.npids; ++i) {
                const std::uint32_t e = at + std::uint32_t(i) * (s.picker == Picker::Djinn ? 4u :
                                                                 s.picker == Picker::Summon ? 1u : 2u);
                n.pids[i] = s.picker == Picker::Djinn  ? bus->read32(e)
                          : s.picker == Picker::Summon ? bus->read8(e)
                          : s.picker == Picker::Psynergy ? (bus->read16(e) & 0x3FFFu) : bus->read16(e);
            }
        }
        note() = n;
        return;
    }
    for (const TargetSite& s : targets) {
        if (s.lr != lr) continue;
        std::uint32_t cursor = 0, count = 0, list = 0;
        if (!read_slot(bus, r, s.cursor, &cursor) || !read_slot(bus, r, s.count, &count) ||
            !read_slot(bus, r, s.list, &list))
            return;
        if ((list >> 24) != 2u && (list >> 24) != 3u) return;
        if (count == 0 || count > std::uint32_t(kTargets) || cursor >= count) return;
        Note n{Kind::Target, ppu->frame_count(), int(cursor), int(count), 0, 0, lr, Layout{}};
        n.sp = r[13];
        bool enemy = false;
        for (std::uint32_t i = 0; i < count; ++i) {
            const std::uint16_t id = bus->read16(list + 2u * i);
            n.ids[i] = id;
            if (id == 0xFEu) n.skip |= 1u << i;
            else if (id >= 0x80u) enemy = true;
        }
        n.allies = !enemy;
        std::uint32_t ctx = 0;
        if (s.context_slot != 0u && iwram_word(bus, s.context_slot, &ctx))
            for (int i = 0; i < kHpCols; ++i) {
                const std::uint16_t h = ram16(bus, ctx + s.allies_off + 2u * std::uint32_t(i));
                if (h >= 0x80u) break;   // 0xFF ends it (0xFFFF: not RAM)
                n.hp_cols[n.hp_n++] = h;
            }
        std::uint32_t range = 0;
        n.whole_side = s.range.reg >= 0 || s.range.off != 0 ?
            read_slot(bus, r, s.range, &range) && (range & 0xFFu) == kRangeWholeSide : false;
        note() = n;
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
    int cols = 0;                        // Djinn: as in Note
    std::int8_t col_rows[kDjinnCols] = {};
    bool choice = false;
    int choice_row = -1;                 // Djinn: as in Note
    bool choice_grid = false;
    int rows = kRows;                    // Paged: rows a page
    bool allies = false;                 // Target: as in Note
    unsigned skip = 0;
    std::uint16_t ids[kIds] = {};        // Target, and Grid with has_ids: as in Note
    bool has_ids = false;
    bool whole_side = false;             // Target: as in Note
    std::uint32_t sp = 0;                // Grid: as in Note
    std::uint16_t hp_cols[kHpCols] = {}; // Target: as in Note
    int hp_n = 0;
    std::uint32_t members_at = 0, djinn_at = 0, djinn_stride = 0;   // Djinn: as in Note
    Picker picker = Picker::None;        // Paged: as in Note
    int npids = 0;
    std::uint32_t pids[kPickerIds] = {};
};

// The list whose routine made a frame call at most `age` frames ago (2: it
// is the one running; a list redrawing after a move makes its own frame
// calls elsewhere for a few frames).
inline bool view(const gba::GbaBus* bus, std::uint64_t now, View* out, std::uint64_t age = 2) {
    const Note& n = note();
    // A note from a later frame than now is stale too: a savestate load or a
    // rewind moved the frame counter back (Thor: the Flint lesson's Djinn list
    // took an inn tap after the inn state was loaded over it).
    if (n.kind == Kind::None || now > n.frame + age || now < n.frame) return false;
    View v;
    v.kind = n.kind;
    v.count = n.count;
    v.site = n.site;
    v.layout = n.layout;
    v.cols = n.cols;
    v.choice = n.choice;
    v.choice_row = n.choice_row;
    v.choice_grid = n.choice_grid;
    v.sp = n.sp;
    v.has_ids = n.has_ids;
    v.members_at = n.members_at;
    v.djinn_at = n.djinn_at;
    v.djinn_stride = n.djinn_stride;
    std::copy(std::begin(n.col_rows), std::end(n.col_rows), std::begin(v.col_rows));
    std::copy(std::begin(n.ids), std::end(n.ids), std::begin(v.ids));
    if (n.kind == Kind::Djinn || n.kind == Kind::Confirm || n.kind == Kind::Pages) {
        v.cursor = n.cursor;
    } else if (n.kind == Kind::Target) {
        v.cursor = n.cursor;
        v.allies = n.allies;
        v.skip = n.skip;
        v.whole_side = n.whole_side;
        v.hp_n = n.hp_n;
        std::copy(std::begin(n.hp_cols), std::end(n.hp_cols), std::begin(v.hp_cols));
    } else if (n.kind == Kind::Paged) {
        v.cursor = n.cursor;
        v.first = n.first;
        v.rows = n.rows;
        v.row = n.cursor - n.first;
        v.picker = n.picker;
        v.npids = n.npids;
        std::copy(std::begin(n.pids), std::end(n.pids), std::begin(v.pids));
    } else if (n.kind == Kind::Grid) {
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
// `normal`: a plain sprite only (battle has a blended one on tile 4 too).
inline bool hand(const std::uint8_t* oam, int* x, int* y, std::uint16_t tile = kHandTile,
                 bool normal = false) {
    for (int i = 0; i < 128; ++i) {
        const std::uint8_t* e = oam + 8 * i;
        const std::uint16_t a0 = e[0] | (e[1] << 8), a1 = e[2] | (e[3] << 8), a2 = e[4] | (e[5] << 8);
        if ((a0 & 0x0300u) == 0x0200u) continue;                    // hidden
        if ((a0 & 0x0100u) != 0u) continue;                         // affine
        if ((a0 >> 14) != 0u || (a1 >> 14) != 1u) continue;        // 16x16
        if ((a2 & 0x03FFu) != tile || ((a2 >> 10) & 3u) != 0u) continue;
        if (normal && ((a0 >> 10) & 3u) != 0u) continue;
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
    if ((v.kind != Kind::List && v.kind != Kind::Paged) || cx < hx || cx >= 236) return -1;
    const int rows = v.kind == Kind::Paged ? v.rows : kRows;
    const int top = hy - (v.kind == Kind::Paged ? kBattleHandDy : 10);
    if (cy < top - 16 * v.row) return -1;
    const int r = v.row + (cy - top + 16 * rows) / 16 - rows;
    const int shown = std::min(rows, v.count - v.first);
    return r >= 0 && r < shown ? v.first + r : -1;
}

// A battle picker's page marker (top edge, right), when it has more than
// one page: the next page, as Right turns it.
inline bool page_tap(const View& v, int hy, int cx, int cy) {
    if (v.kind != Kind::Paged || v.count <= v.rows) return false;
    const int top0 = hy - kBattleHandDy - 16 * v.row;
    return cx >= kPageMarkX0 && cx < 240 && cy >= top0 - 8 && cy < top0 + 3;
}

// Battle's icon rows: the left edge of icon 0, from the highlight (an affine
// 32x32 priority-0 sprite over the band, 15 px left of its icon); -1 if
// none shows.
inline int icon_row_x0(const std::uint8_t* oam, int cursor) {
    for (int i = 0; i < 128; ++i) {
        const std::uint8_t* e = oam + 8 * i;
        const std::uint16_t a0 = e[0] | (e[1] << 8), a1 = e[2] | (e[3] << 8), a2 = e[4] | (e[5] << 8);
        if ((a0 & 0x0100u) == 0u || (a0 >> 14) != 0u || (a1 >> 14) != 2u) continue;   // affine 32x32
        if (((a2 >> 10) & 3u) != 0u) continue;
        const int y = a0 & 0xFF;
        if (y < 104 || y > 128) continue;
        int x = a1 & 0x1FF;
        if (x >= 256) x -= 512;
        return x + 15 - 24 * cursor;
    }
    return -1;
}

// The game's target label window, inside its border: 0x080162D4(0, 12, 30, 4)
// (TBS) / 0x08039260 (TLA) open it at tile (0, 12), so x 8-231, y 104-119
// (enemy_hp_bar.h). While an enemy is picked the panel draws every
// candidate's name there (two or more; one keeps the game's), `count` equal
// slots left to right in candidate
// order (the game's own order: Right steps to the next, measured with two
// Creepers at x 73 and 121). The slot under (cx, cy), or -1; the window's
// border rows count, for a fingertip's slack.
inline constexpr int kNamesX0 = 8, kNamesX1 = 232, kNamesY0 = 104, kNamesY1 = 120, kNamesSlack = 8;
inline int enemy_names_slot(int count, int cx, int cy) {
    if (count <= 0 || cx < kNamesX0 || cx >= kNamesX1 || cy < kNamesY0 - kNamesSlack ||
        cy >= kNamesY1 + kNamesSlack)
        return -1;
    return std::min(count - 1, (cx - kNamesX0) * count / (kNamesX1 - kNamesX0));
}

// A tap on a target pick: an ally's column in the party HP box (that
// entry), or, picking an enemy, another enemy's name below (that entry) or
// the one already picked (A, `a`); anywhere on the
// command band, where the chosen command's icon bobs, is A too (allies and
// enemies: it confirms the target the pointer is on). -1 and no A otherwise.
// The caller has ruled out the ground, which never covers the band here.
inline int target_tap(const View& v, int cx, int cy, bool* a) {
    *a = false;
    if (v.kind != Kind::Target || cx < 0 || cy < 0) return -1;
    if (cy < kHpBoxY1) {
        const int cols = v.hp_n > 0 ? v.hp_n : v.count;
        const int x0 = 240 - kHpColW * cols;
        if (!v.allies || cx < x0) return -1;
        const int c = std::min((cx - x0) / kHpColW, cols - 1);
        if (v.whole_side) {
            *a = true;
            return -1;
        }
        // The column's member, and the entry with that member's id.
        int e = v.hp_n > 0 ? -1 : c;
        for (int i = 0; v.hp_n > 0 && i < v.count; ++i)
            if (v.ids[i] == v.hp_cols[c]) e = i;
        return e < 0 || (v.skip >> e) & 1u ? -1 : e;
    }
    if (cy >= kBattleBandY) {
        *a = true;
        return -1;
    }
    // Picking an enemy, the label window shows every candidate's name, one
    // slot each (enemy_names_slot): a tap on one walks to it, then A.
    if (!v.allies && v.count >= 2 && !v.whole_side) {
        const int c = enemy_names_slot(v.count, cx, cy);
        if (c >= 0 && c != v.cursor) return (v.skip >> c) & 1u ? -1 : c;
    }
    *a = !v.allies;
    return -1;
}

// The Djinn screen: column c's member (a character id), and the Djinni at
// row r of it (element * 0x20 + index); -1 when the screen's lists are not
// known (DjinnSite::members_off) or there is none.
inline int djinn_member(const gba::GbaBus* bus, const View& v, int c) {
    if (v.kind != Kind::Djinn || v.members_at == 0u || c < 0 || c >= v.cols) return -1;
    const std::uint16_t h = ram16(bus, v.members_at + 2u * std::uint32_t(c));
    return h < 0x80u ? int(h) : -1;
}
inline int djinn_id(const gba::GbaBus* bus, const View& v, int c, int r) {
    if (v.kind != Kind::Djinn || v.djinn_at == 0u || c < 0 || c >= v.cols || r < 0 || r >= v.col_rows[c])
        return -1;
    return ram16(bus, v.djinn_at + v.djinn_stride * std::uint32_t(c) + 2u * std::uint32_t(r)) & 0xFFu;
}

// What entry `e` of the list shown is, by the game's own ids, or -1 when it
// holds none (then a walk goes by place): a battle target's unit id, a
// battle icon's id, or on the Djinn screen its column's member (and, unless
// only the column counts, the Djinni: member << 8 | Djinni; a column alone
// is member << 8 | 0xFF).
inline int entry_id(const gba::GbaBus* bus, const View& v, int e) {
    if (e < 0) return -1;
    if (v.kind == Kind::Target || (v.kind == Kind::Grid && v.has_ids))
        return e < v.count && e < kIds ? int(v.ids[e]) : -1;
    // A battle picker's entry (Thor fork, 2026-12-28): its id as the note
    // read it; a Djinn entry without its state (Set / Standby changes it).
    if (v.kind == Kind::Paged)
        return e < v.npids ? int(v.picker == Picker::Djinn ? v.pids[e] & 0xFFFFu : v.pids[e]) : -1;
    if (v.kind != Kind::Djinn) return -1;
    const int m = djinn_member(bus, v, e / 16);
    if (m < 0) return -1;
    if (e % 16 == kDjinnAnyRow) return m << 8 | 0xFF;
    const int d = djinn_id(bus, v, e / 16, e % 16);
    return d < 0 ? -1 : m << 8 | d;
}
// The entry with that id in the list shown now, or -1 if it is gone.
inline int entry_of(const gba::GbaBus* bus, const View& v, int id) {
    if (id < 0) return -1;
    if (v.kind == Kind::Target || (v.kind == Kind::Grid && v.has_ids)) {
        for (int i = 0; i < v.count && i < kIds; ++i)
            if (int(v.ids[i]) == id) return i;
        return -1;
    }
    if (v.kind == Kind::Paged) {
        for (int i = 0; i < v.npids; ++i)
            if (entry_id(bus, v, i) == id) return i;
        return -1;
    }
    if (v.kind != Kind::Djinn) return -1;
    for (int c = 0; c < v.cols; ++c) {
        if (djinn_member(bus, v, c) != id >> 8) continue;
        if ((id & 0xFF) == 0xFF) return c * 16 + kDjinnAnyRow;
        for (int r = 0; r < v.col_rows[c] && r < kDjinnAnyRow; ++r)
            if (djinn_id(bus, v, c, r) == (id & 0xFF)) return c * 16 + r;
        return -1;
    }
    return -1;
}

// A tap on the Djinn screen: the entry (column * 16 + row; row kDjinnAnyRow
// for a head, which only moves to the column), or a button (L or R line),
// from the hand at (hx, hy). Columns and rows count from the hand's.
struct DjinnTap {
    int entry = -1;
    End end = End::A;
    char button = 0;                     // 'L' or 'R'
};
inline DjinnTap djinn_tap(const View& v, int hx, int hy, int cx, int cy) {
    DjinnTap t;
    if (v.kind != Kind::Djinn) return t;
    if (v.choice) {
        // The choice after A: TBS's hand stays on the Djinni, so the
        // columns count from x 8 (four members at most shown); a tap on a
        // column, head to help box, picks its option, with A.
        const int c = (cx - 8) / kDjinnColW;
        if (cx >= 8 && c < v.cols && cy >= kDjinnHeadY0 && cy < kDjinnRowsY1)
            t.entry = c * 16 + kDjinnAnyRow;
        return t;
    }
    if (cy >= kDjinnLineY0 && cy < kDjinnLineY1) {
        t.button = cx < kDjinnRightX0 ? 'L' : 'R';
        return t;
    }
    if (cy < kDjinnLineY1 && cx >= kDjinnRightX0) {
        t.button = 'R';
        return t;
    }
    if (cy < kDjinnHeadY0 || cy >= kDjinnRowsY1) return t;
    const int col = v.cursor / 16, row = v.cursor % 16;
    const int shown = (hx + kDjinnColW / 2) / kDjinnColW;      // the hand's column on screen
    const int c = col + (cx - 8 + kDjinnColW) / kDjinnColW - 1 - shown;
    // A member with no Djinn: the cursor does not go there (TLA, measured).
    if (cx < 8 || c < 0 || c >= v.cols || v.col_rows[c] <= 0) return t;
    if (cy < kDjinnRowsY0) {
        t.entry = c * 16 + kDjinnAnyRow;
        t.end = End::None;
        return t;
    }
    const int r = row + (cy - ((hy + 1) & ~7) + 8 * 16) / 8 - 16;
    if (r < 0 || r >= v.col_rows[c] || r >= kDjinnAnyRow) return t;
    t.entry = c * 16 + r;
    return t;
}

// Where a drag on the Djinn screen went down or lifted (panel_drag.h): the
// column (party member) under the point, counted from the hand's as
// djinn_tap counts, and the Djinni's row there, or -1 on its head or below
// its last Djinni. False off the columns (above the heads, the help box,
// past the party). `cell`: the console rectangle of that name, x from 8 past
// the column's left, 48 wide, 8 tall.
struct DjinnCell {
    int col = -1, row = -1;
    int x = 0, y = 0, w = 0, h = 0;
};
inline bool djinn_cell(const View& v, int hx, int hy, int cx, int cy, DjinnCell* out) {
    if (v.kind != Kind::Djinn || v.choice || cx < 8 || cy < kDjinnHeadY0 || cy >= kDjinnRowsY1)
        return false;
    const int col = v.cursor / 16, row = v.cursor % 16;
    const int shown = (hx + kDjinnColW / 2) / kDjinnColW;
    const int on = (cx - 8) / kDjinnColW;                  // the column on screen
    const int c = col + on - shown;
    if (c < 0 || c >= v.cols) return false;
    DjinnCell d;
    d.col = c;
    d.x = 8 + on * kDjinnColW;
    d.w = kDjinnColW - 8;
    if (cy >= kDjinnRowsY0 && row < kDjinnAnyRow) {
        // The hand's row's top, on the 8 px grid; rows from there.
        const int top = ((hy + 1) & ~7) - 8 * row;
        const int r = (cy - top) / 8;
        if (cy >= top && r < v.col_rows[c] && r < kDjinnAnyRow) {
            d.row = r;
            d.y = top + 8 * r;
            d.h = 8;
        }
    }
    *out = d;
    return true;
}

// A tap on "Is this OK?": the top box is A (its R line, for Trade and Give,
// is R), anything below it B. On a Pages screen: "SE: Return" B, anything
// else 'r' (Right, the next page); battle's Status (cols 1): the help box's
// left half 'L', anything else 'R'. 0 off the picture.
inline char confirm_tap(const View& v, int cx, int cy) {
    if (v.kind == Kind::Pages && v.cols == 1 && cx >= 0 && cy >= 0)
        return cy >= kStatusHelpY0 && cx < 120 ? 'L' : 'R';
    if (v.kind == Kind::Pages && cx >= 0 && cy >= 0)
        return cx >= kPagesReturnX0 && cy < kPagesReturnY1 ? 'B' : 'r';
    if (v.kind != Kind::Confirm || cx < 0 || cy < 0) return 0;
    if (cy >= kConfirmTopY1) return 'B';
    if (v.cols != 0 && cy >= kConfirmRY0 && cx >= kConfirmRX0) return 'R';
    return 'A';
}

}  // namespace gsr::menu_lists
