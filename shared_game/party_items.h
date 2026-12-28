#pragma once

// One party member's items on the bottom screen. A tap on a member's row of
// the resting panel opens that member's list; the drawn Back, or any tap off
// the list, closes it. Read-only: a tap here only changes what the panel
// shows. It never presses a button and never writes guest memory. One copy
// for both games; the composer is map_panel.h's compose_items().
//
// **No new ROM or RAM address.** Everything comes from tables both runners
// already install:
//
//   challenge::game          character records and their size (party_status.h)
//   random_weapons kItems    the record's 15 item slots, +0xD8, one halfword
//                            each: id | 0x200 equipped | (count - 1) << 11.
//                            save_editor.h reads and writes the same words.
//   run_sheet::state.game->equipment
//                            the item table (0x2C-byte records, icon halfword
//                            at +6), the item-name text line and the text
//                            tables, as random_weapons.h and save_editor.h
//                            already use them.
//   radial_psynergy::game    the Psynergy icon table and the icon palette.
//
// The item ICON table is the one thing not already in a table. It is found
// from the Psynergy one: both games answer "how many icons" with a five-
// instruction routine, (end - start) / 4, and the item one sits 0x14 bytes
// before the Psynergy one in both (The Lost Age 0x0803D4BC / 0x0803D4D0, The
// Broken Seal 0x08019EBC / 0x08019ED0). So the ROM is searched once for the
// Psynergy routine whose start literal is the Psynergy table the radial menu
// already maps, and the item routine's literals before it give the item
// table and its length. A revision where that shape does not hold gets rows
// with names and no icons, never a guessed table.
// thor/notes/2026-12-07-party-items.md has the measurements.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "challenge_mode.h"
#include "gba_bus.h"
#include "gs_text_encode.h"
#include "map_panel.h"
#include "member_use.h"
#include "panel_drag.h"
#include "panel_touch.h"
#include "party_status.h"
#include "radial_psynergy.h"
#include "random_weapons.h"
#include "run_sheet.h"
#include "runtime_bus_bridge.h"
#include "room_panel.h"
#include "save_editor.h"
#include "tracker_panel.h"

namespace gsr::party_items {

static_assert(map_panel::kItemSlots == int(random_weapons::kItemSlots));

// ---------------------------------------------------------------------------
// The item icon table, found once per ROM image.
struct IconTable {
    const std::uint8_t* rom = nullptr;
    std::size_t bytes = 0;
    bool searched = false;
    std::uint32_t table = 0;     // GBA address of icon 0's pointer
    unsigned count = 0;
    unsigned psy_count = 0;      // the Psynergy routine's own (end - start) / 4
};
inline IconTable& icon_table() { static IconTable t; return t; }

inline std::uint32_t le32(const std::uint8_t* p) {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) |
           (std::uint32_t(p[3]) << 24);
}

// ldr r0,[pc,#8]; ldr r3,[pc,#0xC]; sub r0,r0,r3; asr r0,r0,#2; bx lr; (pad);
// then the end and start literals.
inline bool count_routine(const std::uint8_t* rom, std::size_t bytes, std::size_t at,
                          std::uint32_t* start, std::uint32_t* end) {
    if (at + 0x14u > bytes) return false;
    const std::uint8_t* p = rom + at;
    if (le32(p) != 0x4B034802u || le32(p + 4) != 0x10801AC0u || (le32(p + 8) & 0xFFFFu) != 0x4770u)
        return false;
    *end = le32(p + 0xC);
    *start = le32(p + 0x10);
    return true;
}

inline const IconTable& find_icons(gba::GbaBus& bus) {
    IconTable& t = icon_table();
    const std::uint8_t* rom = bus.rom_ptr();
    if (t.rom == rom && t.bytes == bus.rom_size() && t.searched) return t;
    t = IconTable{rom, bus.rom_size(), true, 0, 0};
    const radial_psynergy::Game* rg = radial_psynergy::game;
    if (rom == nullptr || rg == nullptr || rg->icons == 0) return t;
    for (std::size_t at = 0x14u; at + 0x14u <= t.bytes; at += 4u) {
        std::uint32_t start = 0, end = 0;
        if (!count_routine(rom, t.bytes, at, &start, &end) || start != rg->icons) continue;
        if (end > start && (end - start) % 4u == 0u && (end - start) / 4u <= 1024u)
            t.psy_count = (end - start) / 4u;
        std::uint32_t istart = 0, iend = 0;
        if (!count_routine(rom, t.bytes, at - 0x14u, &istart, &iend)) break;
        const std::uint32_t base = 0x08000000u;
        if (istart < base || iend <= istart || iend - base > t.bytes || (iend - istart) % 4u) break;
        const unsigned n = (iend - istart) / 4u;
        if (n > 1024u) break;
        t.table = istart;
        t.count = n;
        std::fprintf(stderr, "[items] item icons: table 0x%08X, %u icons (Psynergy count at 0x%08zX)\n",
                     istart, n, at + base);
        break;
    }
    // Reloaded (The Lost Age) rewrote the Psynergy routine to return a
    // constant (ldr r0,=0xFFFF; nops; bx lr) and moved that table, so the
    // search above finds nothing. The radial maps where the routine is
    // (icon_count_routine): the item routine still sits 0x14 before it, and
    // the Psynergy count is the routine's own answer, its literal.
    if (t.count == 0 && rg->icon_count_routine > 0x08000014u) {
        const std::size_t at = rg->icon_count_routine - 0x08000000u;
        std::uint32_t istart = 0, iend = 0;
        const std::uint8_t* p = rom + at;
        if (at + 0x10u <= t.bytes && le32(p) == 0x00004802u && le32(p + 4) == 0u &&
            (le32(p + 8) & 0xFFFFu) == 0x4770u &&
            count_routine(rom, t.bytes, at - 0x14u, &istart, &iend) &&
            istart >= 0x08000000u && iend > istart && iend - 0x08000000u <= t.bytes &&
            (iend - istart) % 4u == 0u && (iend - istart) / 4u <= 1024u) {
            t.table = istart;
            t.count = (iend - istart) / 4u;
            t.psy_count = le32(p + 0xC);
            std::fprintf(stderr, "[items] item icons: table 0x%08X, %u icons (Psynergy count %u, constant)\n",
                         istart, t.count, t.psy_count);
        }
    }
    if (t.count == 0) std::fprintf(stderr, "[items] item icons: table not found; rows draw no icon\n");
    return t;
}

// ---------------------------------------------------------------------------
// Names and icons, decoded from the cartridge once per item id and kept.
struct Decoded {
    bool tried = false;
    std::string name;
    bool has_icon = false;
    std::array<std::uint32_t, map_panel::kIconSize * map_panel::kIconSize> icon{};
};
struct Cache {
    const std::uint8_t* rom = nullptr;
    std::size_t bytes = 0;
    std::vector<Decoded> items;
};
inline Cache& cache() { static Cache c; return c; }

// The game's text, with its control codes dropped (0x1D takes the next byte
// with it, as run_sheet::clean has it) and anything the panel's font cannot
// draw left out.
inline std::string printable_name(const std::string& raw) {
    std::string out;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const auto c = static_cast<unsigned char>(raw[i]);
        if (c == 0x1Du) { ++i; continue; }
        if (c < 0x20u) continue;
        out += c < 0x80u ? char(c) : ' ';
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

inline const Decoded& decoded(gba::GbaBus& bus, unsigned id) {
    static const Decoded none;
    Cache& c = cache();
    if (c.rom != bus.rom_ptr() || c.bytes != bus.rom_size()) {
        c.rom = bus.rom_ptr();
        c.bytes = bus.rom_size();
        c.items.assign(random_weapons::kItemMask + 1u, Decoded{});
    }
    if (id >= c.items.size()) return none;
    Decoded& d = c.items[id];
    if (d.tried) return d;
    d.tried = true;
    const run_sheet::Game* sg = run_sheet::state.game;
    const random_weapons::Game* eg = sg ? sg->equipment : nullptr;
    if (eg == nullptr || bus.rom_ptr() == nullptr) return d;

    mods::TextEncoder text({bus.rom_ptr(), bus.rom_size()}, eg->text_table, eg->tree_table);
    std::string raw;
    if (text.decode(eg->item_name_text + id, &raw)) d.name = printable_name(raw);

    const IconTable& t = find_icons(bus);
    const radial_psynergy::Game* rg = radial_psynergy::game;
    const std::uint32_t rec = eg->item_table + id * random_weapons::kRecordSize;
    if (t.count == 0 || rg == nullptr || rg->icon_palette == 0 ||
        rec + random_weapons::kRecordSize - 0x08000000u > bus.rom_size())
        return d;
    unsigned icon = bus.read16(rec + 6u);
    if (icon >= t.count) icon = 0;          // as the games' icon routines do
    std::array<std::uint8_t, 256> px{};
    if (!radial_psynergy::decode_icon(bus, bus.read32(t.table + icon * 4u), px)) return d;
    std::array<std::uint32_t, 16> pal{};
    for (unsigned i = 1; i < 16u; ++i) {
        std::uint8_t rgb[3];
        map_panel::unpack(bus.read16(rg->icon_palette + i * 2u), rgb);
        pal[i] = 0xFF000000u | (std::uint32_t(rgb[0]) << 16) | (std::uint32_t(rgb[1]) << 8) | rgb[2];
    }
    for (std::size_t i = 0; i < px.size(); ++i) d.icon[i] = pal[px[i] & 0xFu];  // 0 is clear
    d.has_icon = true;
    return d;
}

// ---------------------------------------------------------------------------
// One hero's items, in slot order. False leaves `out` as constructed (rows -1).
inline bool read(gba::GbaBus& bus, unsigned hero, map_panel::Items* out) {
    const challenge::Game* cg = challenge::game;
    if (cg == nullptr || cg->records == 0 || cg->record_size == 0 || int(hero) >= challenge::kCharacters)
        return false;
    const std::uint32_t record = cg->records + hero * cg->record_size;
    int n = 0;
    for (unsigned slot = 0; slot < random_weapons::kItemSlots; ++slot) {
        const std::uint16_t w = bus.read16(record + random_weapons::kItems + slot * 2u);
        const unsigned id = w & random_weapons::kItemMask;
        if (id == 0u) continue;             // an empty slot
        map_panel::ItemRow& r = out->row[std::size_t(n++)];
        r = map_panel::ItemRow{};
        r.id = int(id);
        r.count = int(w >> 11) + 1;
        r.equipped = (w & random_weapons::kEquipped) ? 1 : 0;
        const Decoded& d = decoded(bus, id);
        const std::size_t len = std::min(d.name.size(), r.name.size() - 1u);
        for (std::size_t i = 0; i < len; ++i) r.name[i] = d.name[i];
        r.has_icon = d.has_icon;
        if (d.has_icon) r.icon = d.icon;
    }
    out->rows = n;
    return true;
}

// ---------------------------------------------------------------------------
// The Equipment tab: what the game's own "View equipment" draws (The Lost Age
// 0x081004B8 / 0x08100540, The Broken Seal 0x080A9A7C / 0x080A9AEC, the same
// code in both). It walks the 15 slots in order and, for each equipped item,
// puts its name on a row by the item record's type byte (+2, kType in
// random_weapons_plan.h): 1 Weapon, 4 Head, 3 Shield, 2 Chest. Other types
// (The Lost Age's Mythril Bag is 11) are not shown. A later slot of the same
// type is drawn over an earlier one, so the last one is kept here.
//
// The stats are the record's built values, the ones the view and the Status
// screen print: Attack +0x3C, Defense +0x3E, Agility +0x40 (u16), Luck +0x42
// (u8); the base values sit 0x24 earlier (+0x18.., tla_hard_mode.cpp reads
// base Defense at +0x1A). Measured against the game's screen, not taken from
// any table: Felix in tla.state2 reads 44 / 17 / 28 / 2 at those offsets and
// the view shows Attack 44, Defense 17, Agility 28, Luck 2.
constexpr std::uint32_t kAttack = 0x3Cu, kDefense = 0x3Eu, kAgility = 0x40u, kLuck = 0x42u;
constexpr std::uint32_t kLevel = 0x0Fu;          // party_status.h kLevel
constexpr std::uint8_t kEquipTypes[map_panel::kEquipSlots] = {1, 4, 3, 2};

inline bool read_equipment(gba::GbaBus& bus, unsigned hero, map_panel::Equipment* out) {
    *out = map_panel::Equipment{};
    const challenge::Game* cg = challenge::game;
    const run_sheet::Game* sg = run_sheet::state.game;
    const random_weapons::Game* eg = sg ? sg->equipment : nullptr;
    if (cg == nullptr || eg == nullptr || cg->records == 0 || cg->record_size == 0 || int(hero) >= challenge::kCharacters)
        return false;
    const std::uint32_t record = cg->records + hero * cg->record_size;
    for (unsigned slot = 0; slot < random_weapons::kItemSlots; ++slot) {
        const std::uint16_t w = bus.read16(record + random_weapons::kItems + slot * 2u);
        const unsigned id = w & random_weapons::kItemMask;
        if (id == 0u || !(w & random_weapons::kEquipped)) continue;
        const std::uint32_t rec = eg->item_table + id * random_weapons::kRecordSize;
        if (rec + random_weapons::kRecordSize - 0x08000000u > bus.rom_size()) continue;
        const std::uint8_t type = bus.read8(rec + random_weapons::kType);
        for (int k = 0; k < map_panel::kEquipSlots; ++k) {
            if (kEquipTypes[k] != type) continue;
            map_panel::EquipRow& r = out->slot[std::size_t(k)];
            r = map_panel::EquipRow{};
            r.id = int(id);
            const Decoded& d = decoded(bus, id);
            const std::size_t len = std::min(d.name.size(), r.name.size() - 1u);
            for (std::size_t i = 0; i < len; ++i) r.name[i] = d.name[i];
            r.has_icon = d.has_icon;
            if (d.has_icon) r.icon = d.icon;
        }
    }
    out->level = bus.read8(record + kLevel);
    out->attack = bus.read16(record + kAttack);
    out->defense = bus.read16(record + kDefense);
    out->agility = bus.read16(record + kAgility);
    out->luck = bus.read8(record + kLuck);
    out->read = 1;
    return true;
}

// ---------------------------------------------------------------------------
// The Psynergy tab: the list the game's own Psynergy menu shows outside
// battle ("Whose Psynergy?" / "Which Psynergy?"). The Lost Age builds it with
// 0x080FD6F0(record, out, 2) from the menu at 0x080FCFD0: the record's 32
// ability words (+0x58, radial_psynergy kAbilities; id in the low 14 bits) in
// slot order, keeping an ability whose field-effect byte is set (+6 there,
// radial's kind_offset; +0xC in The Broken Seal) or whose flags byte (+1) has
// 0x40 (the heals: Cure is 0xC1, the battle-only Quake 0x85). The record's
// list is the one the game rebuilds from the class, the Djinn and the items,
// so whatever the current class and Djinn give is in it.
// Cost: ability +9 (radial kCostOffset); name: radial name_text + id; icon:
// the radial's table and decoder, its count from the same count routine the
// item icons are found by (no guest call).
constexpr std::uint32_t kAbilityFlags = 1u, kFieldHeal = 0x40u;

struct PsyDecoded {
    bool tried = false;
    std::string name;
    bool has_icon = false;
    std::array<std::uint32_t, map_panel::kIconSize * map_panel::kIconSize> icon{};
};
inline const PsyDecoded& psy_decoded(gba::GbaBus& bus, unsigned id) {
    static const PsyDecoded none;
    static const std::uint8_t* rom = nullptr;
    static std::vector<PsyDecoded> cache;
    const radial_psynergy::Game* rg = radial_psynergy::game;
    if (rg == nullptr || id >= rg->ability_count) return none;
    if (rom != bus.rom_ptr()) { rom = bus.rom_ptr(); cache.assign(rg->ability_count, PsyDecoded{}); }
    if (id >= cache.size()) return none;
    PsyDecoded& d = cache[id];
    if (d.tried) return d;
    d.tried = true;
    d.name = printable_name(radial_psynergy::name_of(bus, id));
    const IconTable& t = find_icons(bus);
    const unsigned count = t.psy_count ? t.psy_count : (rg->icon_count_routine ? 0u : rg->icon_count);
    if (count == 0 || rg->icons == 0 || rg->icon_palette == 0) return d;
    const std::uint32_t a = radial_psynergy::ability(id);
    unsigned icon = rg->icon_halfword ? bus.read16(a + radial_psynergy::kIconOffset)
                                      : bus.read8(a + radial_psynergy::kIconOffset);
    if (icon >= count) icon = 0;            // as the games' icon routines do
    std::array<std::uint8_t, 256> px{};
    if (!radial_psynergy::decode_icon(bus, bus.read32(rg->icons + icon * 4u), px)) return d;
    std::array<std::uint32_t, 16> pal{};
    for (unsigned i = 1; i < 16u; ++i) {
        std::uint8_t rgb[3];
        map_panel::unpack(bus.read16(rg->icon_palette + i * 2u), rgb);
        pal[i] = 0xFF000000u | (std::uint32_t(rgb[0]) << 16) | (std::uint32_t(rgb[1]) << 8) | rgb[2];
    }
    for (std::size_t i = 0; i < px.size(); ++i) d.icon[i] = pal[px[i] & 0xFu];
    d.has_icon = true;
    return d;
}

inline bool read_psynergy(gba::GbaBus& bus, unsigned hero, map_panel::Psynergy* out) {
    *out = map_panel::Psynergy{};
    const challenge::Game* cg = challenge::game;
    const radial_psynergy::Game* rg = radial_psynergy::game;
    if (cg == nullptr || rg == nullptr || cg->records == 0 || cg->record_size == 0 ||
        int(hero) >= challenge::kCharacters || rg->abilities == 0 || rg->kind_offset == 0)
        return false;
    const std::uint32_t record = cg->records + hero * cg->record_size;
    int n = 0;
    for (unsigned slot = 0; slot < radial_psynergy::kAbilitySlots; ++slot) {
        const std::uint16_t w = bus.read16(record + radial_psynergy::kAbilities + slot * 4u);
        if (w == 0u) continue;
        const unsigned id = w & radial_psynergy::kIdMask;
        if (id >= rg->ability_count) continue;
        const std::uint32_t a = radial_psynergy::ability(id);
        if (bus.read8(a + rg->kind_offset) == 0u && !(bus.read8(a + kAbilityFlags) & kFieldHeal)) continue;
        map_panel::PsyRow& r = out->row[std::size_t(n++)];
        r = map_panel::PsyRow{};
        r.id = int(id);
        r.cost = bus.read8(a + radial_psynergy::kCostOffset);
        const PsyDecoded& d = psy_decoded(bus, id);
        const std::size_t len = std::min(d.name.size(), r.name.size() - 1u);
        for (std::size_t i = 0; i < len; ++i) r.name[i] = d.name[i];
        r.has_icon = d.has_icon;
        if (d.has_icon) r.icon = d.icon;
    }
    out->rows = n;
    return true;
}

// ---------------------------------------------------------------------------
// The STATUS tab (map_panel::StatusPage): our own page of what the game's
// Status screen shows, from the member's record. Measured against that
// screen on 2026-12-28 (TBS Isaac Lv 1 and Lv 5 with a Djinni set, TLA Felix;
// thor/notes/2026-12-28-member-page-controller.md): every number equal.
//   - Class, Lv, HP, PP: the resting row's (party_status.h).
//   - Exp: u32 at the save editor's offset (+0x124, both games).
//   - Attack, Defense, Agility, Luck: as the Equipment tab reads them.
//   - Per element (Venus, Mercury, Mars, Jupiter): Djinn set / owned, the
//     count bytes +0x11C / +0x118 (the save editor's djinn_count, +4 for set);
//     Power and Resist, u16 at +0x48 / +0x4A + element * 4.
//   - The element's level is not in the record: the game sums it when it
//     needs it (TBS 0x080797FC, TLA 0x080AFFAC, from the class update): ten
//     per set Djinni plus the character's base, a byte of its ROM data
//     (getter TBS 0x08078ED8 / TLA 0x080AF79C: table + id * 0xB4, bytes
//     +0x92 + element), in tenths; the screen shows whole levels (Isaac's
//     base 54 3 1 2 reads 5 0 0 0, and 6 with one Venus Djinni set).
// Each game's map panel installs where its table is (status_game()); a
// revision without it gets "--" for the levels, never a guess.
struct StatusGame {
    std::uint32_t pc_data = 0;       // the characters' ROM data, 0: none here
    std::uint32_t pc_stride = 0;     // bytes per character
    std::uint32_t pc_elements = 0;   // the four base element levels (tenths)
};
inline StatusGame& status_game() { static StatusGame g; return g; }

constexpr std::uint32_t kPower = 0x48u, kResist = 0x4Au;   // u16, + element * 4
constexpr std::uint32_t kDjinnOwnedCount = 0x118u, kDjinnSetCount = 0x11Cu;   // u8 per element

inline bool read_status(gba::GbaBus& bus, unsigned hero, const map_panel::RestingMember& m,
                        map_panel::StatusPage* out) {
    *out = map_panel::StatusPage{};
    const challenge::Game* cg = challenge::game;
    if (cg == nullptr || cg->records == 0 || cg->record_size == 0 || int(hero) >= challenge::kCharacters)
        return false;
    const std::uint32_t record = cg->records + hero * cg->record_size;
    out->job = m.job;
    out->level = m.level;
    out->hp = m.hp;
    out->max_hp = m.max_hp;
    out->pp = m.pp;
    out->max_pp = m.max_pp;
    if (const save_editor::Game* eg = save_editor::state.game; eg != nullptr && eg->exp_offset != 0)
        out->exp = std::int32_t(bus.read32(record + eg->exp_offset));
    out->attack = bus.read16(record + kAttack);
    out->defense = bus.read16(record + kDefense);
    out->agility = bus.read16(record + kAgility);
    out->luck = bus.read8(record + kLuck);
    const StatusGame& sg = status_game();
    const std::uint32_t pc = sg.pc_data != 0 ? sg.pc_data + hero * sg.pc_stride + sg.pc_elements : 0u;
    const bool rom_ok = pc != 0u && pc + map_panel::kElements - 0x08000000u <= bus.rom_size();
    for (int e = 0; e < map_panel::kElements; ++e) {
        const std::size_t k = std::size_t(e);
        const std::uint32_t set = bus.read8(record + kDjinnSetCount + std::uint32_t(e));
        out->djinn_set[k] = std::int32_t(set);
        out->djinn_owned[k] = bus.read8(record + kDjinnOwnedCount + std::uint32_t(e));
        out->power[k] = bus.read16(record + kPower + 4u * std::uint32_t(e));
        out->resist[k] = bus.read16(record + kResist + 4u * std::uint32_t(e));
        if (rom_ok) out->elem_level[k] = std::int32_t((set * 10u + bus.read8(pc + std::uint32_t(e))) / 10u);
    }
    out->read = 1;
    return true;
}

// ---------------------------------------------------------------------------
// Which list is open, and the taps that open and close it.
struct State {
    int hero = -1;                 // the open member's character id; -1 closed
    map_panel::MemberTab tab = map_panel::MemberTab::Items;
    int cursor = -1;               // the controller's highlight (map_panel::Items::cursor)
    map_panel::Items items;
    std::string logged;
    // The Trackers page (tracker_panel.h): open instead of the resting panel.
    bool trackers = false;
    tracker_panel::State tracker;
    map_panel::Trackers tracker_view;
    // The room map (room_panel.h): open instead of the resting panel.
    bool room = false;
    // The resting panel's room map button this frame (map_panel::View).
    map_panel::RoomButton button = map_panel::RoomButton::None;
};
inline State& state() { static State s; return s; }

inline void close(State& s, const char* why) {
    if (s.room) {
        std::fprintf(stderr, "[room] closed (%s)\n", why);
        GSR_PANEL_LOG("room closed (%s)", why);
        s.room = false;
    }
    if (s.trackers) {
        std::fprintf(stderr, "[trackers] closed (%s)\n", why);
        GSR_PANEL_LOG("trackers closed (%s)", why);
        s.trackers = false;
        s.tracker.logged.clear();
    }
    if (s.hero < 0) return;
    std::fprintf(stderr, "[items] closed (%s)\n", why);
    GSR_PANEL_LOG("items closed (%s)", why);
    s.hero = -1;
    s.cursor = -1;
    s.logged.clear();
}

// The menu's Trackers tile while the bottom screen shows the party
// (host_config_ui.h config_ui_set_trackers_bottom): the page opens there at
// the next frame and the game resumes. Any thread; the frame takes it.
inline std::atomic<bool>& trackers_wanted() { static std::atomic<bool> v{false}; return v; }
inline std::atomic<bool>& resting_shown() { static std::atomic<bool> v{false}; return v; }
inline bool open_trackers_from_menu() {
    if (!map_panel::panel_up() || !resting_shown().load() || !tracker_panel::available()) return false;
    trackers_wanted().store(true);
    return true;
}
inline void open_trackers(State& s, const char* why) {
    s.hero = -1;
    s.room = false;
    s.logged.clear();
    s.trackers = true;
    std::fprintf(stderr, "[trackers] opened (%s)\n", why);
    GSR_PANEL_LOG("trackers opened (%s)", why);
}
// The page to show, or null: after update() each frame.
inline const map_panel::Trackers* trackers_page() {
    State& s = state();
    return s.trackers ? &s.tracker_view : nullptr;
}
// The room map to show, or null: after update() each frame.
inline const map_panel::Room* room_page() {
    return state().room ? &room_panel::state().view : nullptr;
}
// The resting panel's room map button: after update() each frame.
inline map_panel::RoomButton room_button() { return state().button; }
inline void open_room(State& s, const char* why) {
    s.hero = -1;
    s.trackers = false;
    s.logged.clear();
    s.room = true;
    room_panel::opened();
    std::fprintf(stderr, "[room] opened (%s)\n", why);
    GSR_PANEL_LOG("room opened (%s)", why);
}
// R is the game's here, or free: the field button poll reads R only for the
// R shortcut word, which it hands to the cast routine (radial_psynergy.h),
// and on the world map, where R opens the game's map (no room there). The
// Lost Age's poll gives every button one fixed action while the byte at
// field + 0xCAC is set (game->special), and the radial ring takes R while it
// is open. Measured 2026-12-28 (thor/notes/2026-12-28-room-map-button.md):
// with the word empty, R in 28 rooms of both games (Reloaded's Vale too)
// changed 1-2 bytes of input bookkeeping and nothing else; with Move set it
// cast (11 506-13 481 bytes).
inline bool r_free(gba::GbaBus& bus) {
    const radial_psynergy::Game* g = radial_psynergy::game;
    if (g == nullptr) return false;
    {
        std::lock_guard<std::mutex> guard(radial_psynergy::lock);
        if (radial_psynergy::open) return false;
    }
    if ((bus.read16(g->shortcut_r) & radial_psynergy::kWordId) != 0u) return false;
    const std::uint32_t field = bus.read32(g->field);
    return field == 0u || g->special == 0u || bus.read8(field + g->special) == 0u;
}
// The resting panel's place name (compose_resting's header, left half).
inline bool on_place(int pw, int x, int y) {
    const int u = std::max(1, pw / 256);
    return x >= 0 && x < pw / 2 && y >= 0 && y < 14 * u;
}
// The resting panel's map button (compose_resting's header, right; owner's
// touch area, 2026-12-28): from six units left of the "R: MAP" label's start
// to the panel's right edge, and from the top down to where the first row's
// HP bar begins (row top 14 units + 12), so it takes that row's top-right
// corner, never its bar. The label is drawn at its own size. 228x104 on both
// panels (BACK is 160x56).
inline bool on_map_button(int pw, int x, int y) {
    const int u = std::max(1, pw / 256);
    const int left = pw - 3 * u - map_panel::Paint::text_width("R: MAP", u) - 6 * u;
    return x >= left && x < pw && y >= 0 && y < 26 * u;
}
// The resting panel's Djinn gems (compose_resting's foot, left half).
inline bool on_gems(int pw, int ph, int x, int y) {
    const int u = std::max(1, pw / 256);
    return x >= 0 && x < pw / 2 && y >= ph - 12 * u && y < ph;
}

// The Psynergy tab's rows a column: eight while two columns hold them all,
// else sixteen (compose_psynergy).
inline int psy_per_column(int rows) {
    return rows <= 2 * map_panel::kItemsPerColumn ? map_panel::kItemsPerColumn : 2 * map_panel::kItemsPerColumn;
}

// Once per presented frame, from each game's publish_from_bus(), after
// pregame::update() has pumped the taps and before anything can return
// early. `party_shown`: the resting panel is what the bottom screen would
// show (not the map, not a pre-game screen). Every tap is taken or dropped
// here, so none outlives the frame. Returns the list to show, or null for
// the resting panel.
inline const map_panel::Items* update(bool party_shown, const map_panel::Resting* resting) {
    State& s = state();
    gba::GbaBus* bus = gbarecomp::active_bus();
    // The member page's buttons (panel_touch.h take_page_keys): taken every
    // frame, so none waits for a later page.
    const std::uint16_t keys = panel_touch::take_page_presses();
    const bool shown = party_shown && bus != nullptr && resting != nullptr &&
                       resting->members > 0 && map_panel::panel_up();
    resting_shown().store(shown);
    if (!shown) {
        close(s, "the party panel is not up");
        trackers_wanted().store(false);
        panel_touch::drop_taps();
        panel_touch::set_page_wants_keys(0);
        s.button = map_panel::RoomButton::None;
        return nullptr;
    }
    // The room map's button: where a room can be read, "R: MAP" if R is free
    // here, else "MAP" (the game has R: a shortcut is set).
    s.button = !room_panel::read(*bus).valid ? map_panel::RoomButton::None
             : r_free(*bus) ? map_panel::RoomButton::RMap : map_panel::RoomButton::Map;
    if (trackers_wanted().exchange(false) && tracker_panel::available()) open_trackers(s, "menu");
    int at = -1;                  // the open hero's place in the party
    for (int i = 0; i < resting->members && i < map_panel::kPartySlots; ++i)
        if (s.hero >= 0 && resting->party[std::size_t(i)].hero == s.hero) at = i;
    if (s.hero >= 0 && at < 0) close(s, "no longer in the party");

    // Hit-tested against what the panel last showed, at its own size.
    const int pw = map_panel::panel_width(), ph = map_panel::panel_height();
    // A member's row dragged onto another's (panel_drag.h): the game's own
    // reorder, walked by pregame_panel.h. The row it went down on must be
    // under the finger then; the row it lands on is the one at its height.
    // While under way the row follows the finger.
    if (s.hero < 0 && !s.trackers && !s.room && pw > 0 && ph > 0) {
        const int members = std::min(resting->members, map_panel::kPartySlots);
        const int gap = 2 * std::max(1, pw / 256);
        const auto row_at = [&](int x, int y, bool any_x) {
            for (int i = 0; i < members; ++i) {
                const map_panel::RestingRow r = map_panel::resting_row(pw, ph, i);
                if (y >= r.y && y < r.y + r.h + gap && (any_x || (x >= r.x && x < r.x + r.w))) return i;
            }
            return -1;
        };
        int x0 = 0, y0 = 0, x = 0, y = 0;
        const int from = panel_touch::dragging(&x0, &y0, &x, &y) ? row_at(x0, y0, false) : -1;
        if (from >= 0) {
            const map_panel::RestingRow r = map_panel::resting_row(pw, ph, from);
            map_panel::DragOverlay& d = map_panel::drag_overlay();
            d = map_panel::DragOverlay{};
            d.on = true;
            d.content = map_panel::Content::Resting;
            d.src_x = r.x; d.src_y = r.y; d.src_w = r.w; d.src_h = r.h;
            d.grab_x = x0; d.grab_y = y0; d.at_x = x; d.at_y = y;
            const int to = row_at(x, y, true);
            if (to >= 0 && to != from) {
                const map_panel::RestingRow t = map_panel::resting_row(pw, ph, to);
                d.tgt_x = t.x; d.tgt_y = t.y; d.tgt_w = t.w; d.tgt_h = t.h;
            }
        }
        panel_touch::Drop drop;
        while (panel_touch::take_drop(&drop)) {
            const int a = row_at(drop.x0, drop.y0, false);
            const int b = drop.x >= 0 && drop.y >= 0 ? row_at(drop.x, drop.y, true) : -1;
            std::fprintf(stderr, "[items] drag panel %d,%d -> %d,%d: row %d onto row %d%s\n", drop.x0, drop.y0,
                         drop.x, drop.y, a, b, a >= 0 && b >= 0 && a != b ? ", move asked" : ", nothing");
            GSR_PANEL_LOG("items drag row %d onto %d", a, b);
            if (a < 0 || b < 0 || a == b) continue;
            panel_drag::PartyMove& m = panel_drag::party_move();
            m = panel_drag::PartyMove{};
            m.pending = true;
            m.from = a;
            m.to = b;
            m.members = members;
            for (int i = 0; i < members; ++i) m.heroes[std::size_t(i)] = resting->party[std::size_t(i)].hero;
            m.frame = panel_touch::frame_now();
        }
    }
    // The member page's actions, for its taps, its swipes and its keys alike.
    const int members = std::min(resting->members, map_panel::kPartySlots);
    // The next (dir 1) or previous (dir -1) member in the game's party order
    // (the resting rows' order, party_status.h), wrapping, on the same tab.
    const auto step_member = [&](int dir, const char* how) {
        if (s.hero < 0 || at < 0 || members <= 1) return;
        at = (at + dir + members) % members;
        s.hero = resting->party[std::size_t(at)].hero;
        std::fprintf(stderr, "[items] %s: member %d (hero %d)\n", how, at, s.hero);
        GSR_PANEL_LOG("items %s: member %d hero %d", how, at, s.hero);
    };
    const auto set_tab = [&](int t, const char* how) {
        if (s.cursor >= 0) s.cursor = 0;
        s.tab = map_panel::MemberTab(t);
        std::fprintf(stderr, "[items] %s: tab %s\n", how, map_panel::kMemberTabNames[t]);
        GSR_PANEL_LOG("items tab %d (%s)", t, how);
    };
    // Items and Psynergy: row `row` of the list last shown asks the game to
    // use it, through its own menu (member_use.h; pregame_panel.h takes the
    // request next frame and decides whether the game would allow it). A tap
    // on the row and A on its highlight both come here.
    const auto use_row = [&](int row, const char* how) {
        int count = 0, id = -1;
        const bool item = s.tab == map_panel::MemberTab::Items;
        if (item && row >= 0 && row < s.items.rows) {
            count = s.items.rows;
            id = s.items.row[std::size_t(row)].id;
        } else if (s.tab == map_panel::MemberTab::Psynergy && row >= 0 && row < s.items.psy.rows) {
            count = s.items.psy.rows;
            id = s.items.psy.row[std::size_t(row)].id;
        }
        if (id < 0) return false;
        member_use::Request& q = member_use::request();
        q = member_use::Request{true, item ? member_use::Kind::Item : member_use::Kind::Psynergy,
                                at, s.hero, row, count, id, panel_touch::frame_now()};
        std::fprintf(stderr, "[items] %s on %s row %d (id %d): use asked\n", how,
                     map_panel::kMemberTabNames[int(s.tab)], row, id);
        GSR_PANEL_LOG("items use asked tab=%d row=%d id=%d (%s)", int(s.tab), row, id, how);
        return true;
    };

    // A swipe across the name: leftward the next member, rightward the one
    // before. Only a mostly sideways drag that went down on the name counts.
    if (s.hero >= 0 && pw > 0 && ph > 0) {
        const map_panel::MemberLayout m = map_panel::member_layout(pw, ph);
        panel_touch::Drop drop;
        while (panel_touch::take_drop(&drop)) {
            const int dx = drop.x - drop.x0, dy = drop.y - drop.y0;
            if (!m.on_name(drop.x0, drop.y0) || drop.x < 0 || std::abs(dx) < panel_touch::kTapSlop ||
                std::abs(dx) <= std::abs(dy)) {
                std::fprintf(stderr, "[items] drag %d,%d -> %d,%d: nothing\n", drop.x0, drop.y0, drop.x, drop.y);
                continue;
            }
            step_member(dx < 0 ? 1 : -1, dx < 0 ? "swipe left" : "swipe right");
        }
    }

    panel_touch::Tap tap;
    while (pw > 0 && ph > 0 && panel_touch::take_tap(&tap)) {
        if (s.trackers) {
            if (!tracker_panel::tap(s.tracker, s.tracker_view, tap.x, tap.y, pw, ph)) close(s, "Back");
            continue;
        }
        if (s.room) {
            const map_panel::RoomLayout rl = map_panel::room_layout(pw, ph);
            if (rl.on_back(tap.x, tap.y)) close(s, "Back");
            else if (rl.in_area(tap.x, tap.y)) {
                room_panel::toggle_zoom();
                std::fprintf(stderr, "[room] tap at %d,%d: %s\n", tap.x, tap.y,
                             room_panel::state().zoomed ? "zoom in" : "whole room");
            }
            continue;
        }
        // The place name and the map button: the room map, where there is one.
        // Elsewhere (the world map) a tap there is what it always was.
        const bool place = s.hero < 0 && on_place(pw, tap.x, tap.y);
        const bool button = s.hero < 0 && !place && on_map_button(pw, tap.x, tap.y);
        if (place || button) {
            const bool here = s.button != map_panel::RoomButton::None;
            std::fprintf(stderr, "[room] tap on the %s: %s\n", place ? "place name" : "map button",
                         here ? "opened" : "no room here");
            GSR_PANEL_LOG("room tap (%s): %s", place ? "place" : "button", here ? "opened" : "no room here");
            if (here) { open_room(s, place ? "place name" : "map button"); continue; }
        }
        if (s.hero < 0 && on_gems(pw, ph, tap.x, tap.y) && tracker_panel::available() &&
            resting->standby[0] >= 0) {
            open_trackers(s, "Djinn gems");
            continue;
        }
        if (s.hero >= 0) {
            const map_panel::MemberLayout m = map_panel::member_layout(pw, ph);
            const map_panel::ItemsLayout& l = m.l;
            if (m.on_back(tap.x, tap.y)) { close(s, "Back"); continue; }
            if (m.on_name(tap.x, tap.y)) { step_member(1, "name tap"); continue; }
            const int t = m.tab_at(tap.x, tap.y);
            if (t >= 0) { set_tab(t, "tap"); continue; }
            if (!l.in_list(tap.x, tap.y)) { close(s, "a tap off the list"); continue; }
            // Items and Psynergy: a row asks the game to use it (use_row).
            // The rows hit-tested are the ones last shown.
            int use_row_at = -1;
            if (s.tab == map_panel::MemberTab::Items && s.items.rows > 0) {
                use_row_at = l.row_at(tap.x, tap.y, s.items.rows, map_panel::kItemsPerColumn, l.row_h);
            } else if (s.tab == map_panel::MemberTab::Psynergy && s.items.psy.rows > 0) {
                const int per_col = psy_per_column(s.items.psy.rows);
                use_row_at = l.row_at(tap.x, tap.y, s.items.psy.rows, per_col, l.list_h / per_col);
            }
            char how[48];
            std::snprintf(how, sizeof(how), "tap at panel %d,%d", tap.x, tap.y);
            if (use_row_at >= 0 && use_row(use_row_at, how)) continue;
            std::fprintf(stderr, "[items] tap at panel %d,%d on the list: nothing\n", tap.x, tap.y);
            continue;
        }
        int row = -1;
        for (int i = 0; i < resting->members && i < map_panel::kPartySlots; ++i) {
            const map_panel::RestingRow r = map_panel::resting_row(pw, ph, i);
            if (tap.x >= r.x && tap.y >= r.y && tap.x < r.x + r.w && tap.y < r.y + r.h) row = i;
        }
        const int hero = row >= 0 ? resting->party[std::size_t(row)].hero : -1;
        std::fprintf(stderr, "[items] tap at panel %d,%d -> %s%d\n", tap.x, tap.y,
                     hero >= 0 ? "open row " : "nothing, row ", row);
        GSR_PANEL_LOG("items tap panel=%d,%d row=%d hero=%d", tap.x, tap.y, row, hero);
        if (hero >= 0) { s.hero = hero; at = row; s.tab = map_panel::MemberTab::Items; s.cursor = -1; }
    }
    panel_touch::drop_taps();

    // The controller on the member page (owner, 2026-12-28): L and R step the
    // tabs, wrapping; the D-pad moves a highlight through the list's rows
    // (shown by the first press, as on the settings pages); A does what a tap
    // on that row does; B closes the page. A tab whose rows do nothing
    // (Equipment, Status) has no highlight, as a tap there does nothing.
    if (s.hero >= 0 && keys != 0) {
        namespace pt = panel_touch;
        if (keys & pt::kL) set_tab((int(s.tab) + map_panel::kMemberTabs - 1) % map_panel::kMemberTabs, "key L");
        if (keys & pt::kR) set_tab((int(s.tab) + 1) % map_panel::kMemberTabs, "key R");
        int n = 0, per_col = map_panel::kItemsPerColumn;
        if (s.tab == map_panel::MemberTab::Items) n = std::max(0, s.items.rows);
        if (s.tab == map_panel::MemberTab::Psynergy) {
            n = std::max(0, s.items.psy.rows);
            per_col = psy_per_column(n);
        }
        // The tab or the member changed this frame: its rows are not read yet.
        if (s.items.tab != s.tab || s.items.hero != s.hero) n = 0;
        const std::uint16_t dirs = keys & (pt::kUpKey | pt::kDownKey | pt::kLeft | pt::kRight);
        if (n > 0 && (dirs != 0 || (keys & pt::kA))) {
            if (s.cursor < 0 || s.cursor >= n) {
                s.cursor = std::max(0, std::min(s.cursor, n - 1));
                std::fprintf(stderr, "[items] key: highlight on row %d\n", s.cursor);
            } else {
                int i = s.cursor;
                const int r = i % per_col, c = i / per_col, cols = (n + per_col - 1) / per_col;
                if ((keys & pt::kUpKey) && r > 0) i -= 1;
                else if ((keys & pt::kDownKey) && r + 1 < per_col && i + 1 < n) i += 1;
                else if ((keys & pt::kLeft) && c > 0) i -= per_col;
                else if ((keys & pt::kRight) && c + 1 < cols) i = std::min(i + per_col, n - 1);
                if (i != s.cursor) {
                    s.cursor = i;
                    std::fprintf(stderr, "[items] key: highlight on row %d\n", s.cursor);
                } else if (keys & pt::kA) {
                    use_row(s.cursor, "key A");
                }
            }
        }
        if (keys & pt::kB) close(s, "key B");
    }
    // R opens the room map where the game does nothing with R (r_free, the
    // "R: MAP" button), and closes it there; B closes it everywhere. A press
    // taken here never reaches the game (panel_touch.h §6), so the first A
    // after the map closes goes to the game, as the world map's R close
    // does (2026-12-22-rmap-first-a.md). The D-pad and A stay the game's:
    // the party walks with the map open.
    namespace pt = panel_touch;
    const bool r_opens = s.button == map_panel::RoomButton::RMap;
    if (s.room && keys != 0) {
        if (keys & pt::kB) close(s, "key B");
        else if ((keys & pt::kR) && r_opens) close(s, "key R");
    } else if (s.hero < 0 && !s.trackers && !s.room && (keys & pt::kR) && r_opens) {
        open_room(s, "key R");
    }
    std::uint16_t wanted = 0;
    if (s.hero >= 0 && !s.trackers && !s.room) wanted = pt::kPageKeys;
    else if (s.room) wanted = std::uint16_t(pt::kB | (r_opens ? pt::kR : 0));
    else if (!s.trackers && r_opens) wanted = pt::kR;
    pt::set_page_wants_keys(wanted);
    if (s.room) {
        if (!room_panel::update(*bus, static_cast<long long>(panel_touch::frame_now()), resting->location.data()))
            close(s, "no room here");
        return nullptr;
    }
    if (s.trackers) {
        tracker_panel::read(s.tracker, &s.tracker_view);
        return nullptr;
    }
    if (s.hero < 0) return nullptr;

    s.items = map_panel::Items{};
    s.items.hero = s.hero;
    s.items.name = resting->party[std::size_t(at)].name;
    read(*bus, unsigned(s.hero), &s.items);
    s.items.tab = s.tab;
    s.items.member_at = at;
    s.items.members = std::min(resting->members, map_panel::kPartySlots);
    if (s.tab == map_panel::MemberTab::Equipment) read_equipment(*bus, unsigned(s.hero), &s.items.equip);
    if (s.tab == map_panel::MemberTab::Psynergy) read_psynergy(*bus, unsigned(s.hero), &s.items.psy);
    if (s.tab == map_panel::MemberTab::Status)
        read_status(*bus, unsigned(s.hero), resting->party[std::size_t(at)], &s.items.status);
    // The highlight, on a row that is there (the list can shrink under it).
    {
        const int n = s.tab == map_panel::MemberTab::Items ? s.items.rows
                    : s.tab == map_panel::MemberTab::Psynergy ? s.items.psy.rows : 0;
        if (s.cursor >= 0 && n > 0) s.cursor = std::min(s.cursor, n - 1);
        s.items.cursor = s.cursor >= 0 && n > 0 ? s.cursor : -1;
    }

    // One line whenever the open list changes: what the panel shows, to be
    // put beside the game's own Item menu.
    std::string now = std::string(s.items.name.data()) + ":";
    for (int i = 0; i < s.items.rows; ++i) {
        const map_panel::ItemRow& r = s.items.row[std::size_t(i)];
        char one[64];
        std::snprintf(one, sizeof(one), " [%s%s x%d%s]", r.name.data(), r.has_icon ? "" : " (no icon)",
                      int(r.count), r.equipped == 1 ? " E" : "");
        now += one;
    }
    if (s.tab == map_panel::MemberTab::Equipment) {
        const map_panel::Equipment& e = s.items.equip;
        now += " | equipment:";
        for (int k = 0; k < map_panel::kEquipSlots; ++k) {
            const map_panel::EquipRow& r = e.slot[std::size_t(k)];
            now += std::string(" [") + (r.id < 0 ? "-" : r.name.data()) + (r.id >= 0 && !r.has_icon ? " (no icon)" : "") + "]";
        }
        char st[96];
        std::snprintf(st, sizeof(st), " lv%d atk%d def%d agi%d luck%d", int(e.level), int(e.attack),
                      int(e.defense), int(e.agility), int(e.luck));
        now += st;
    }
    if (s.tab == map_panel::MemberTab::Psynergy) {
        const map_panel::Psynergy& ps = s.items.psy;
        now += " | psynergy " + std::to_string(ps.rows) + ":";
        for (int i = 0; i < ps.rows; ++i) {
            const map_panel::PsyRow& r = ps.row[std::size_t(i)];
            char one[64];
            std::snprintf(one, sizeof(one), " [%s %d%s]", r.name.data(), int(r.cost), r.has_icon ? "" : " (no icon)");
            now += one;
        }
    }
    if (s.tab == map_panel::MemberTab::Status && s.items.status.read > 0) {
        const map_panel::StatusPage& st = s.items.status;
        char one[256];
        std::snprintf(one, sizeof(one), " | status %s lv%d exp%d hp%d/%d pp%d/%d atk%d def%d agi%d luck%d", st.job.data(),
                      int(st.level), int(st.exp), int(st.hp), int(st.max_hp), int(st.pp), int(st.max_pp),
                      int(st.attack), int(st.defense), int(st.agility), int(st.luck));
        now += one;
        for (int e = 0; e < map_panel::kElements; ++e) {
            const std::size_t k = std::size_t(e);
            std::snprintf(one, sizeof(one), " [%d/%d lv%d %d/%d]", int(st.djinn_set[k]), int(st.djinn_owned[k]),
                          int(st.elem_level[k]), int(st.power[k]), int(st.resist[k]));
            now += one;
        }
    }
    if (s.items.cursor >= 0) now += " | highlight " + std::to_string(s.items.cursor);
    if (now != s.logged) {
        s.logged = now;
        std::fprintf(stderr, "[items] %d: %s\n", s.items.rows, now.c_str());
        GSR_PANEL_LOG("items %d: %s", s.items.rows, now.c_str());
    }
    return &s.items;
}

}  // namespace gsr::party_items
