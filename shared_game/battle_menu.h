// The bottom screen's own battle menu (Thor fork, 2026-12-28;
// thor/notes/2026-12-28-battle-menu.md; ideas from the unmerged upstream PR
// Shmargus/GSRecomp#52, no code).
//
// The game still decides everything. This page shows the step the game's
// battle menu is on -- the Fight row, a hero's commands, a picker (Psynergy,
// Djinn, Summon, Item), the target pick -- with the entries the game holds
// for it, read at the routine's own frame call (menu_lists.h), and sends
// every pick back as the game's own buttons: the walk in pregame_panel.h
// moves the game's cursor to the entry FOUND BY ITS ID and presses A. The top
// screen keeps the arena, the fighters and the game's target marker; the
// game's interface is hidden there as before (pregame_panel.h kBattleBgPrio0).
//
// The owner's answers (2026-12-28): stacked (a header with whose turn and
// Back, the step's buttons in the middle, every fighting hero as a card at
// the foot); the game's messages below, as before (the Wait step mirrors
// them); one tap picks a target, and with buttons A aims and a second A
// picks; this page on by default, the game's mirrored interface the fallback
// (F1 > "Battle menu of our own"). Steps this page does not model -- the
// game's own Status screen, anything unknown -- fall back to the mirror
// with its old touch for as long as they last.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "enemy_hp_bar.h"
#include "gba_bus.h"
#include "map_panel.h"
#include "menu_lists.h"
#include "panel_touch.h"
#include "party_items.h"
#include "radial_psynergy.h"

namespace gsr::battle_menu {

namespace mp = gsr::map_panel;
namespace ml = gsr::menu_lists;

// F1 > Game, under the battle switch: on by default (owner, 2026-12-28).
inline constexpr const char* kOptionKey = "BattleMenuOurs";
inline constexpr const char* kSwitchLabel = "Battle menu of our own";
inline constexpr const char* kSwitchCaption =
    "With the battle interface on the bottom screen, the bottom screen shows "
    "its own battle menu: big buttons for the commands, the Psynergy, Djinn, "
    "Summon and Item lists and the targets, with every fighting hero's HP and "
    "PP. Off: the game's own interface, mirrored.";

// What each game names (tbs_map_panel.h, tla_map_panel.h).
struct Sites {
    std::uint32_t context_slot = 0;   // IWRAM word: the battle's context
    std::uint16_t allies_off = 0;     // ... its ally list: u16 character ids, 0xFF ends
    std::uint32_t summons = 0;        // the summon table, 8 bytes an entry
    int summon_count = 0;
};

// Measured in both games (the note): stack words at the routines' frame calls.
inline constexpr std::uint32_t kTurnRecordSp = 0xA4u;   // icon row: the choosing member's record
inline constexpr std::uint32_t kCasterSp = 0x30u;       // Psynergy picker: the caster's record
inline constexpr std::uint32_t kStandbySp = 0x54u;      // Summon picker: a pointer to 4 standby counts
// The icon rows' ids (menu_lists.h kBattleIcons).
inline constexpr int kIconIds = 0x11;
inline constexpr std::uint16_t kStatusId = 0x07u;
inline const char* command_name(int id) {
    switch (id) {
    case 0x0E: return "FIGHT";   case 0x04: return "RUN";      case 0x07: return "STATUS";
    case 0x00: return "ATTACK";  case 0x01: return "PSYNERGY"; case 0x0F: return "DJINN";
    case 0x10: return "SUMMON";  case 0x02: return "ITEM";     case 0x03: return "DEFEND";
    default: return "?";
    }
}
// The icon rows' band (console rows 136-159).
inline constexpr int kIconY = 136;
// One list hands over to the next with 3-6 frames of neither (pregame_panel.h
// kBackLinger): the step shown is kept that long.
inline constexpr std::uint64_t kLinger = 8;
// A tap made before the game settles waits this long for it, on the same step.
inline constexpr std::uint64_t kPendingFrames = 120;
// The game's refusal (Game Ticket: "Using this will have no effect."): an A
// on a list's entry that leaves the game on the same list, its cursor where
// it was, this many frames on. A pick it takes moves to the target or the
// next member within 20 (measured, both games). The game writes the refusal
// into its description window (console rows 40-71, both games) and keeps it
// there until the cursor moves (measured 550 frames on); shown below over
// the cards for as long, until the list or the cursor changes.
inline constexpr std::uint64_t kRefuseAfter = 24;
// A swipe's least sideways travel, panel px (the menus' kSwipePx).
inline constexpr int kSwipe = 160;

// What a tap or a button asks of the game, done by pregame_panel.h.
struct Action {
    enum class Kind : std::uint8_t { None, Walk, Press };
    Kind kind = Kind::None;
    int entry = -1, id = -1;          // Walk: the entry's place in the game's list, and its id
    ml::End end = ml::End::A;         // Walk: A picks, None only aims (a target)
    std::uint16_t keys = 0;           // Press
};

struct Icon {
    bool ok = false;
    std::array<std::uint32_t, mp::kBattleIcon * mp::kBattleIcon> px{};
};

struct State {
    bool enabled = true;                     // F1's switch
    mp::BattleStep step = mp::BattleStep::Wait;
    bool ours = false;                       // this frame: the page is up (else the mirror)
    std::uint64_t list_frame = 0;            // the last frame a step's list was seen
    ml::View lv;                             // the step's list (kept through the linger)
    bool have = false;
    int hero = -1;                           // whose turn, as last read
    std::uint32_t sig = 0;                   // the step's signature: a new one resets the page
    int highlight = -1, page = 0;
    bool status = false;                     // our Status page over the step
    int status_hero = -1;
    std::uint32_t status_sig = 0;
    bool pending = false;                    // a tap waiting for the game to settle
    int pend_x = 0, pend_y = 0;
    std::uint32_t pend_sig = 0;
    std::uint64_t pend_frame = 0;
    std::array<Icon, kIconIds> icons{};
    unsigned icon_gen = 0;
    int icon_x0 = -1, icon_cursor = -1, icon_still = 0;
    std::uint32_t icon_site = 0;
    mp::Resting resting;                     // the party as the panel last read it (names, classes)
    bool resting_ok = false;
    mp::Battle model;                        // as last built: what a tap hits
    bool model_ok = false;
    // The last A the game was given (KEYINPUT, any source) and the list it
    // was on; `refused`: the game stayed there (kRefuseAfter).
    bool a_held = false, a_on_list = false, refused = false;
    std::uint64_t a_start = 0;
    mp::BattleStep a_step = mp::BattleStep::Wait;
    std::uint32_t a_sig = 0;
    int a_cursor = -1;
};
inline State& state() { static State s; return s; }

inline void refresh_enabled() {
    state().enabled = gbarecomp::game_option_get(kOptionKey, 1) != 0;
}
// From panel_frame.h, once a frame after the party is read.
inline void note_resting(const mp::Resting* r) {
    State& s = state();
    if (r == nullptr || r->members <= 0) return;   // the last party read stays
    s.resting = *r;
    s.resting_ok = true;
}

inline std::uint32_t fnv(const void* p, std::size_t n, std::uint32_t h) {
    const auto* b = static_cast<const std::uint8_t*>(p);
    for (std::size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 16777619u;
    return h;
}
template <class T> inline std::uint32_t fnv_of(const T& v, std::uint32_t h) { return fnv(&v, sizeof v, h); }

inline bool ram(std::uint32_t a) { return (a >> 24) == 2u || (a >> 24) == 3u; }

// The member whose record `rec` is, or -1.
inline int hero_of_record(std::uint32_t rec) {
    const challenge::Game* cg = challenge::game;
    if (cg == nullptr || cg->record_size == 0 || rec < cg->records) return -1;
    const std::uint32_t d = rec - cg->records;
    if (d % cg->record_size != 0u || d / cg->record_size >= std::uint32_t(challenge::kCharacters)) return -1;
    return int(d / cg->record_size);
}

// The fighting heroes, in the battle's order (its ally list, the HP box's
// columns): up to four.
inline int allies(gba::GbaBus& bus, const Sites& s, std::array<int, mp::kBattleHeroes>* out) {
    int n = 0;
    std::uint32_t ctx = 0;
    if (s.context_slot != 0u) ctx = bus.read32(s.context_slot);
    if (!ram(ctx)) return 0;
    for (int i = 0; i < mp::kBattleHeroes; ++i) {
        const std::uint16_t h = bus.read16(ctx + s.allies_off + 2u * std::uint32_t(i));
        if (h >= std::uint16_t(challenge::kCharacters)) break;   // 0xFF ends it
        (*out)[std::size_t(n++)] = int(h);
    }
    return n;
}

// The step the game's list is: Wait with none, -1 for one this page does not
// model (the mirror keeps it).
inline int step_of(const ml::View& v, bool have) {
    if (!have) return int(mp::BattleStep::Wait);
    if (v.kind == ml::Kind::Grid && v.has_ids && v.layout.y0 == ml::kBattleIcons.y0 &&
        v.layout.w == ml::kBattleIcons.w)
        return int(ml::entry_of(nullptr, v, ml::kBattleFight) >= 0 ? mp::BattleStep::Fight
                                                                   : mp::BattleStep::Commands);
    if (v.kind == ml::Kind::Paged && (v.count == 0 || v.npids == std::min(v.count, ml::kPickerIds))) {
        switch (v.picker) {
        case ml::Picker::Psynergy: return int(mp::BattleStep::Psynergy);
        case ml::Picker::Djinn: return int(mp::BattleStep::Djinn);
        case ml::Picker::Summon: return int(mp::BattleStep::Summon);
        case ml::Picker::Item: return int(mp::BattleStep::Item);
        default: return -1;
        }
    }
    if (v.kind == ml::Kind::Target) return int(mp::BattleStep::Target);
    return -1;
}

inline std::uint32_t signature(mp::BattleStep step, const ml::View& v, int hero) {
    std::uint32_t h = fnv_of(step, 2166136261u);
    if (step == mp::BattleStep::Wait) return h;
    h = fnv_of(v.site, h);
    h = fnv_of(v.count, h);
    h = fnv_of(hero, h);
    h = fnv_of(v.allies, h);
    if (step == mp::BattleStep::Target || step == mp::BattleStep::Fight || step == mp::BattleStep::Commands)
        h = fnv(v.ids, sizeof v.ids, h);
    else
        for (int i = 0; i < v.npids; ++i) h = fnv_of(ml::entry_id(nullptr, v, i), h);
    return h;
}

// Once a frame from pregame_panel.h while the battle interface is on the
// bottom screen: which step the game is on, and whether this page shows it.
// `have`/`lv`: the game's current list (current_list). False: the mirror.
inline bool picker(mp::BattleStep st) {
    return st == mp::BattleStep::Psynergy || st == mp::BattleStep::Djinn || st == mp::BattleStep::Summon ||
           st == mp::BattleStep::Item;
}

// `a_held`: A is held this frame (KEYINPUT: the pad, a touch's press, a replay).
inline bool begin(gba::GbaBus& bus, const ml::View& lv, bool have, std::uint64_t now, bool a_held = false) {
    State& s = state();
    s.ours = false;
    int step = step_of(lv, have);
    if (have && step >= 0) {
        s.lv = lv;
        s.have = true;
        s.list_frame = now;
    } else if (!have && s.have && now >= s.list_frame && now - s.list_frame <= kLinger) {
        step = int(s.step);                       // a hand-over between lists
    } else if (!have) {
        s.have = false;
    }
    if (step < 0) {
        s.status = false;
        s.pending = false;
        return false;
    }
    const auto st = mp::BattleStep(step);
    // Whose turn: the icon row's record, the Psynergy picker's caster, else
    // as last read. The Fight row is the whole party's.
    if (st == mp::BattleStep::Commands && s.lv.sp != 0u) {
        const int h = hero_of_record(bus.read32(s.lv.sp + kTurnRecordSp));
        if (h >= 0) s.hero = h;
    } else if (st == mp::BattleStep::Psynergy && s.lv.sp != 0u) {
        const int h = hero_of_record(bus.read32(s.lv.sp + kCasterSp));
        if (h >= 0) s.hero = h;
    }
    const std::uint32_t sig = signature(st, s.lv, st == mp::BattleStep::Fight ? -1 : s.hero);
    if (sig != s.sig || st != s.step) {
        s.sig = sig;
        s.highlight = -1;
        s.page = 0;
        s.pending = false;
        // The controller's highlight starts where the game's cursor is.
        if (st != mp::BattleStep::Wait && s.have) {
            const int c = s.lv.cursor;
            if (st == mp::BattleStep::Target && s.lv.allies) {
                s.highlight = -2;                 // on its card, once build() has the cards
            } else if (c >= 0) {
                s.highlight = c;
                s.page = c / mp::kBattlePerPage;
            }
        }
        if (s.status && s.status_sig != sig) s.status = false;   // the game moved on
    }
    s.step = st;
    s.ours = true;
    // An A begins: the list it lands on. The game refused it when, kRefuseAfter
    // on, it is still that list with the cursor on the same entry.
    if (a_held && !s.a_held) {
        s.a_start = now;
        s.a_on_list = picker(st) && s.have;
        s.a_step = st;
        s.a_sig = sig;
        s.a_cursor = s.lv.cursor;
    }
    s.a_held = a_held;
    const bool was = s.refused;
    s.refused = s.a_on_list && !s.status && st == s.a_step && sig == s.a_sig && s.have &&
                s.lv.cursor == s.a_cursor && now >= s.a_start + kRefuseAfter;
    if (s.refused && !was)
        std::fprintf(stderr, "[battle menu] the game refused entry %d at frame %llu (A at %llu)\n", s.a_cursor,
                     static_cast<unsigned long long>(now), static_cast<unsigned long long>(s.a_start));
    if (!s.refused && s.a_on_list && (st != s.a_step || sig != s.a_sig || s.lv.cursor != s.a_cursor)) s.a_on_list = false;
    return true;
}

// Not in battle, or the bottom screen not showing it: nothing of ours.
inline void stand_down() {
    State& s = state();
    s.ours = false;
    s.status = false;
    s.pending = false;
    s.model_ok = false;
    s.have = false;
    s.sig = 0;
    s.a_on_list = false;
    s.refused = false;
}

inline mp::BattleStep shown_step() {
    const State& s = state();
    return s.status ? mp::BattleStep::Status : s.step;
}
// The page takes the controller while it shows something to choose.
inline bool wants_keys() {
    const State& s = state();
    return s.ours && (s.status || s.step != mp::BattleStep::Wait);
}

inline void open_status(State& s, int hero, const char* why) {
    if (hero < 0 && s.model.heroes > 0) hero = s.model.card[0].hero;
    if (hero < 0) return;
    s.status = true;
    s.status_hero = hero;
    s.status_sig = s.sig;
    std::fprintf(stderr, "[battle menu] status of hero %d (%s)\n", hero, why);
}

// The target list's entry for hero card `card`, or -1.
inline int card_entry(const State& s, int card) {
    if (card < 0 || card >= s.model.heroes) return -1;
    return s.model.card[std::size_t(card)].entry;
}

// What activating model entry `e` (or card kBattleCardFocus + i) asks of the
// game. `tap`: one tap picks; a button's A on a target first aims.
inline Action activate(State& s, int e, bool tap) {
    Action a;
    const ml::View& v = s.lv;
    const mp::BattleStep st = s.step;
    if (st == mp::BattleStep::Wait) return a;
    if (st == mp::BattleStep::Fight || st == mp::BattleStep::Commands) {
        if (e < 0 || e >= s.model.entries) return a;
        const int id = s.model.entry[std::size_t(e)].id;
        if (id == kStatusId) {
            open_status(s, s.hero, tap ? "tap" : "key A");
            return a;
        }
        a.id = id;
        a.entry = ml::entry_of(nullptr, v, id);
        if (a.entry >= 0) a.kind = Action::Kind::Walk;
        return a;
    }
    if (st == mp::BattleStep::Target) {
        int t = e;
        if (e >= mp::kBattleCardFocus) t = card_entry(s, e - mp::kBattleCardFocus);
        if (t < 0 || t >= v.count || ((v.skip >> t) & 1u)) return a;
        if (v.whole_side || (!tap && t == v.cursor)) {
            a.kind = Action::Kind::Press;     // the marker is on it already
            a.keys = panel_touch::kA;
            return a;
        }
        a.kind = Action::Kind::Walk;
        a.entry = t;
        a.id = ml::entry_id(nullptr, v, t);
        a.end = tap ? ml::End::A : ml::End::None;
        return a;
    }
    // A picker. The highlight goes with the pick: the game's cursor ends
    // there, and stays there if the game refuses it.
    if (e < 0 || e >= v.count || e >= v.npids) return a;
    s.highlight = e;
    s.page = e / mp::kBattlePerPage;
    a.kind = Action::Kind::Walk;
    a.entry = e;
    a.id = ml::entry_id(nullptr, v, e);
    return a;
}

// Taps and the controller, once a frame while the page is up. `settled`:
// no walk under way, the last press released, no A or B just now (the game
// may still be drawing what it answered). Every tap is taken here.
inline Action touch(bool settled, std::uint64_t now) {
    State& s = state();
    namespace pt = panel_touch;
    Action act;
    const std::uint16_t keys = pt::take_page_presses();
    const mp::Battle& m = s.model;
    const bool model_ok = s.model_ok && m.step == shown_step();
    const mp::BattleLayout l = mp::battle_layout(mp::room_canvas_width(), mp::room_canvas_height(), m);
    const auto hit = [&](int x, int y, bool* back, int* card, bool* prev, bool* next) {
        *back = m.back && l.on_back(x, y);
        *card = l.card_at(x, y);
        *prev = mp::battle_picker(m.step) && l.pages > 1 && l.prev.in(x, y, l.gap / 2);
        *next = mp::battle_picker(m.step) && l.pages > 1 && l.next.in(x, y, l.gap / 2);
        return *back || *prev || *next ? -1 : l.entry_at(x, y);
    };
    // A tap: what it hits now.
    const auto do_tap = [&](int x, int y, const char* how) {
        bool back = false, prev = false, next = false;
        int card = -1;
        const int e = model_ok ? hit(x, y, &back, &card, &prev, &next) : -1;
        const mp::BattleStep st = shown_step();
        std::fprintf(stderr, "[battle menu] %s at %d,%d frame %llu on step %d: entry %d card %d%s%s%s\n", how, x,
                     y, static_cast<unsigned long long>(now), int(st), e, card, back ? " BACK" : "",
                     prev ? " PREV" : "", next ? " NEXT" : "");
        if (st == mp::BattleStep::Status) {
            if (back) s.status = false;
            else if (card >= 0) s.status_hero = m.card[std::size_t(card)].hero;
            return;
        }
        if (prev || next) {
            s.page = std::clamp(s.page + (next ? 1 : -1), 0, std::max(0, l.pages - 1));
            return;
        }
        if (back) {
            act.kind = Action::Kind::Press;
            act.keys = pt::kB;
            return;
        }
        if (card >= 0) {
            if (st == mp::BattleStep::Target && s.lv.allies) act = activate(s, mp::kBattleCardFocus + card, true);
            else if (st == mp::BattleStep::Fight || st == mp::BattleStep::Commands || st == mp::BattleStep::Wait)
                open_status(s, m.card[std::size_t(card)].hero, "tap on a card");
            return;
        }
        if (e >= 0) act = activate(s, e, true);
    };
    pt::Tap tap;
    while (act.kind == Action::Kind::None && pt::take_tap(&tap)) {
        const mp::BattleStep st = shown_step();
        if (st == mp::BattleStep::Wait) {
            // A round: only the cards answer (their Status).
            bool back = false, prev = false, next = false;
            int card = -1;
            if (model_ok) hit(tap.x, tap.y, &back, &card, &prev, &next);
            if (card >= 0) do_tap(tap.x, tap.y, "tap");
        } else if (st == mp::BattleStep::Status || settled) {
            do_tap(tap.x, tap.y, "tap");
        } else {
            s.pending = true;
            s.pend_x = tap.x;
            s.pend_y = tap.y;
            s.pend_sig = s.sig;
            s.pend_frame = now;
            std::fprintf(stderr, "[battle menu] tap at %d,%d frame %llu waits for the game\n", tap.x, tap.y,
                         static_cast<unsigned long long>(now));
        }
    }
    // A swipe, mostly sideways: right to left is the next page of a list (or
    // the next hero on the Status page), left to right the one before, as a
    // page is turned on a phone. Our page only; nothing goes to the game.
    pt::Drop d;
    while (act.kind == Action::Kind::None && pt::take_drop(&d)) {
        const int dx = d.x - d.x0, dy = d.y - d.y0;
        if (d.x < 0 || d.x0 < 0 || std::abs(dx) < kSwipe || std::abs(dx) <= 2 * std::abs(dy)) continue;
        const int dir = dx < 0 ? 1 : -1;
        const mp::BattleStep st = shown_step();
        std::fprintf(stderr, "[battle menu] swipe %d,%d -> %d,%d frame %llu on step %d\n", d.x0, d.y0, d.x, d.y,
                     static_cast<unsigned long long>(now), int(st));
        if (st == mp::BattleStep::Status && m.heroes > 0) {
            int at = 0;
            for (int i = 0; i < m.heroes; ++i)
                if (m.card[std::size_t(i)].hero == s.status_hero) at = i;
            s.status_hero = m.card[std::size_t((at + dir + m.heroes) % m.heroes)].hero;
        } else if (model_ok && mp::battle_picker(st) && l.pages > 1) {
            s.page = std::clamp(s.page + dir, 0, l.pages - 1);
        }
    }
    pt::drop_taps();
    if (s.pending && act.kind == Action::Kind::None) {
        if (s.pend_sig != s.sig || now < s.pend_frame || now - s.pend_frame > kPendingFrames) {
            std::fprintf(stderr, "[battle menu] waiting tap dropped (%s)\n",
                         s.pend_sig != s.sig ? "the step changed" : "too long");
            s.pending = false;
        } else if (settled) {
            s.pending = false;
            do_tap(s.pend_x, s.pend_y, "waiting tap");
        }
    }
    if (keys == 0 || act.kind != Action::Kind::None) return act;

    // The controller: the D-pad moves the highlight over what is drawn, L and
    // R turn a list's page (or the Status page's hero), A does what a tap on
    // the highlight would -- except on a target, where A aims first (the
    // game's marker moves there) and a second A picks; B is Back.
    const mp::BattleStep st = shown_step();
    std::fprintf(stderr, "[battle menu] keys 0x%03X frame %llu on step %d (highlight %d)\n", unsigned(keys),
                 static_cast<unsigned long long>(now), int(st), s.highlight);
    if (st == mp::BattleStep::Status) {
        int at = 0;
        for (int i = 0; i < m.heroes; ++i)
            if (m.card[std::size_t(i)].hero == s.status_hero) at = i;
        if (keys & pt::kB) s.status = false;
        else if (m.heroes > 0 && (keys & (pt::kRight | pt::kR)))
            s.status_hero = m.card[std::size_t((at + 1) % m.heroes)].hero;
        else if (m.heroes > 0 && (keys & (pt::kLeft | pt::kL)))
            s.status_hero = m.card[std::size_t((at + m.heroes - 1) % m.heroes)].hero;
        return act;
    }
    if (keys & pt::kB) {
        if (m.back) {
            act.kind = Action::Kind::Press;
            act.keys = pt::kB;
        }
        return act;
    }
    if (st == mp::BattleStep::Target && s.lv.allies) {
        // Over the cards that can be picked.
        int h = s.highlight >= mp::kBattleCardFocus ? s.highlight - mp::kBattleCardFocus : 0;
        const int dir = (keys & (pt::kRight | pt::kDownKey)) ? 1 : (keys & (pt::kLeft | pt::kUpKey)) ? -1 : 0;
        for (int k = 0; dir != 0 && m.heroes > 0 && k < m.heroes; ++k) {
            h = (h + dir + m.heroes) % m.heroes;
            if (card_entry(s, h) >= 0) break;
        }
        s.highlight = mp::kBattleCardFocus + h;
    } else if (m.entries > 0) {
        const int n = m.entries;
        int h = std::clamp(s.highlight, 0, n - 1);
        if (mp::battle_picker(st)) {
            const int per = mp::kBattlePerPage, rows = per / 2;
            int page = h / per;
            const int local = h % per;
            int col = local / rows, row = local % rows;
            if (keys & pt::kUpKey) row = std::max(0, row - 1);
            if (keys & pt::kDownKey) row = std::min(rows - 1, row + 1);
            if (keys & pt::kLeft) {
                if (col > 0) col = 0;
                else if (page > 0) { --page; col = 1; }
            }
            if (keys & pt::kRight) {
                if (col == 0) col = 1;
                else if ((page + 1) * per < n) { ++page; col = 0; }
            }
            if (keys & pt::kL) page = std::max(0, page - 1);
            if (keys & pt::kR) page = std::min((n - 1) / per, page + 1);
            h = std::clamp(page * per + col * rows + row, 0, n - 1);
            s.page = h / per;
        } else {
            const int cols = std::max(1, l.cols);
            if ((keys & pt::kLeft) && h > 0) --h;
            if ((keys & pt::kRight) && h + 1 < n) ++h;
            if ((keys & pt::kUpKey) && h - cols >= 0) h -= cols;
            if ((keys & pt::kDownKey) && h + cols < n) h += cols;
        }
        s.highlight = h;
    }
    if ((keys & pt::kA) && s.highlight >= 0) {
        if (!settled) {
            std::fprintf(stderr, "[battle menu] key A dropped: the game is not ready\n");
            return act;
        }
        act = activate(s, s.highlight, false);
    }
    return act;
}

// The command icons, as the game draws them on BG1's priority-0 rows:
// pregame_panel.h renders those rows alone (no sprites, so no highlight over
// the chosen one) while an icon row shows an id not yet kept, and hands the
// picture here. Kept once the row has stood still three frames.
inline bool wants_icons(const ml::View& v, int x0) {
    State& s = state();
    if (!s.ours || s.status || (s.step != mp::BattleStep::Fight && s.step != mp::BattleStep::Commands) || x0 < 0)
        return false;
    if (v.site != s.icon_site || x0 != s.icon_x0 || v.cursor != s.icon_cursor) {
        s.icon_site = v.site;
        s.icon_x0 = x0;
        s.icon_cursor = v.cursor;
        s.icon_still = 0;
        return false;
    }
    if (++s.icon_still < 3) return false;
    for (int i = 0; i < v.count && i < ml::kTargets; ++i)
        if (v.ids[i] < kIconIds && !s.icons[v.ids[i]].ok) return true;
    return false;
}
inline void take_icons(const ml::View& v, int x0, const std::uint8_t* rgb, int w, std::uint8_t gr,
                       std::uint8_t gg, std::uint8_t gb) {
    State& s = state();
    constexpr int k = mp::kBattleIcon;
    for (int i = 0; i < v.count && i < ml::kTargets; ++i) {
        const int id = v.ids[i];
        if (id >= kIconIds || s.icons[std::size_t(id)].ok) continue;
        Icon ic;
        int solid = 0;
        for (int y = 0; y < k; ++y)
            for (int x = 0; x < k; ++x) {
                const int cx = x0 + k * i + x, cy = kIconY + y;
                std::uint32_t c = 0;
                if (cx >= 0 && cx < w && cy < 160) {
                    const std::uint8_t* p = rgb + (std::size_t(cy) * w + cx) * 3u;
                    if (!(p[0] == gr && p[1] == gg && p[2] == gb)) {
                        c = 0xFF000000u | (std::uint32_t(p[0]) << 16) | (std::uint32_t(p[1]) << 8) | p[2];
                        ++solid;
                    }
                }
                ic.px[std::size_t(y) * k + x] = c;
            }
        if (solid < k * k / 8) continue;   // nothing drawn there (yet)
        ic.ok = true;
        s.icons[std::size_t(id)] = ic;
        ++s.icon_gen;
        std::fprintf(stderr, "[battle menu] icon %02X kept (%d px)\n", id, solid);
    }
}

template <std::size_t N>
inline void put(std::array<char, N>& out, const std::string& in) {
    out.fill('\0');
    std::size_t j = 0;
    for (std::size_t i = 0; i < in.size() && j + 1 < N; ++i) {
        const char c = in[i];
        out[j++] = c >= 'a' && c <= 'z' ? char(c - 32) : c;   // the 5x7 font's letters are capitals
    }
}
inline void put_icon16(mp::BattleEntry& e, bool has,
                       const std::array<std::uint32_t, mp::kIconSize * mp::kIconSize>& px) {
    if (!has) return;
    e.icon_size = mp::kIconSize;
    for (int y = 0; y < mp::kIconSize; ++y)
        for (int x = 0; x < mp::kIconSize; ++x)
            e.icon[std::size_t(y) * mp::kBattleIcon + x] = px[std::size_t(y) * mp::kIconSize + x];
}

// The page, from the game's list and RAM. `mirror`: the game's interface as
// the bottom screen would show it (the Wait step's middle), `mirror_hash` its
// rows' hash.
inline const mp::Battle* build(gba::GbaBus& bus, const Sites& sites, const std::uint8_t* mirror,
                               std::uint32_t mirror_hash) {
    State& s = state();
    if (!s.ours) {
        s.model_ok = false;
        return nullptr;
    }
    mp::Battle& m = s.model;
    m = mp::Battle{};
    const ml::View& v = s.lv;
    const mp::BattleStep st = s.step;
    m.step = shown_step();
    m.hero = st == mp::BattleStep::Fight || st == mp::BattleStep::Wait ? -1 : s.hero;
    // The cards.
    std::array<int, mp::kBattleHeroes> ids{};
    m.heroes = allies(bus, sites, &ids);
    if (m.heroes == 0 && s.resting_ok)
        for (int i = 0; i < s.resting.members && i < mp::kPartySlots && m.heroes < mp::kBattleHeroes; ++i)
            if (s.resting.party[std::size_t(i)].hero >= 0)
                ids[std::size_t(m.heroes++)] = s.resting.party[std::size_t(i)].hero;
    const auto rested = [&](int hero) -> const mp::RestingMember* {
        for (int k = 0; s.resting_ok && k < s.resting.members && k < mp::kPartySlots; ++k)
            if (s.resting.party[std::size_t(k)].hero == hero) return &s.resting.party[std::size_t(k)];
        return nullptr;
    };
    for (int i = 0; i < m.heroes; ++i) {
        mp::BattleHero& c = m.card[std::size_t(i)];
        c.hero = ids[std::size_t(i)];
        const std::uint32_t r = direct_use::record(unsigned(c.hero));
        c.hp = bus.read16(r + direct_use::kHp);
        c.max_hp = bus.read16(r + direct_use::kMaxHp);
        c.pp = bus.read16(r + direct_use::kPp);
        c.max_pp = bus.read16(r + direct_use::kMaxPp);
        const mp::RestingMember* rm = rested(c.hero);
        put(c.name, rm != nullptr && rm->name[0] != '\0' ? std::string(rm->name.data())
                                                         : party_items::member_name(bus, unsigned(c.hero)));
    }
    const auto title = [&](const char* t) { put(m.title, t); };
    int hero_pp = -1;
    for (int i = 0; i < m.heroes; ++i)
        if (m.card[std::size_t(i)].hero == s.hero) hero_pp = m.card[std::size_t(i)].pp;

    if (s.status) {
        m.back = 1;
        m.status_hero = s.status_hero;
        m.hero = s.status_hero;              // the header names whose page it is
        title("STATUS");
        mp::RestingMember mem;
        if (const mp::RestingMember* rm = rested(s.status_hero)) mem = *rm;
        // HP and PP as they are in battle, not as the party panel last read them.
        const std::uint32_t r = direct_use::record(unsigned(std::max(0, s.status_hero)));
        mem.hero = s.status_hero;
        mem.hp = bus.read16(r + direct_use::kHp);
        mem.max_hp = bus.read16(r + direct_use::kMaxHp);
        mem.pp = bus.read16(r + direct_use::kPp);
        mem.max_pp = bus.read16(r + direct_use::kMaxPp);
        if (s.status_hero >= 0) party_items::read_status(bus, unsigned(s.status_hero), mem, &m.status);
        for (int i = 0; i < m.heroes; ++i)
            m.card[std::size_t(i)].on = m.card[std::size_t(i)].hero == s.status_hero;
    } else if (st == mp::BattleStep::Wait) {
        m.mirror = mirror;
    } else if (st == mp::BattleStep::Fight || st == mp::BattleStep::Commands) {
        title(st == mp::BattleStep::Fight ? "BATTLE" : "COMMAND");
        m.back = st == mp::BattleStep::Commands;
        m.entries = std::min(v.count, ml::kTargets);
        bool all_icons = true;
        for (int i = 0; i < m.entries; ++i)
            all_icons = all_icons && v.ids[i] < kIconIds && s.icons[v.ids[i]].ok;
        for (int i = 0; i < m.entries; ++i) {
            mp::BattleEntry& e = m.entry[std::size_t(i)];
            e.id = v.ids[i];
            put(e.name, command_name(e.id));
            if (all_icons) {
                e.icon_size = mp::kBattleIcon;
                e.icon = s.icons[std::size_t(e.id)].px;
            }
        }
    } else if (st == mp::BattleStep::Target) {
        m.back = 1;
        m.allies = v.allies;
        title(v.allies ? "ON WHOM?" : v.whole_side ? "ALL ENEMIES" : "WHICH ENEMY?");
        if (v.allies) {
            for (int i = 0; i < m.heroes; ++i) {
                mp::BattleHero& c = m.card[std::size_t(i)];
                for (int t = 0; t < v.count; ++t)
                    if (v.ids[t] == c.hero && !((v.skip >> t) & 1u)) c.entry = t;
                c.on = c.entry >= 0 && (v.whole_side || c.entry == v.cursor);
            }
            if (s.highlight == -2) {
                s.highlight = -1;
                for (int i = 0; i < m.heroes; ++i)
                    if (m.card[std::size_t(i)].entry == v.cursor) s.highlight = mp::kBattleCardFocus + i;
            }
        } else {
            m.entries = std::min(v.count, ml::kTargets);
            for (int i = 0; i < m.entries; ++i) {
                mp::BattleEntry& e = m.entry[std::size_t(i)];
                e.id = v.ids[i];
                char name[40] = {};
                if (!gsr::enemy_hp_bar::enemy_name(v.ids[i], name, sizeof name))
                    std::snprintf(name, sizeof name, "ENEMY %d", i + 1);
                put(e.name, name);
                e.dim = int((v.skip >> i) & 1u);
                e.on = !e.dim && (v.whole_side || i == v.cursor);
            }
        }
    } else {
        // A picker.
        m.back = 1;
        const int n = std::min(v.count, ml::kPickerIds);
        m.entries = n;
        std::array<std::uint8_t, mp::kElements> standby{};
        bool standby_ok = false;
        if (st == mp::BattleStep::Summon && v.sp != 0u) {
            const std::uint32_t at = bus.read32(v.sp + kStandbySp);
            if (ram(at)) {
                standby_ok = true;
                for (int el = 0; el < mp::kElements; ++el)
                    standby[std::size_t(el)] = bus.read8(at + std::uint32_t(el));
            }
        }
        title(st == mp::BattleStep::Psynergy ? "PSYNERGY" : st == mp::BattleStep::Djinn ? "DJINN"
              : st == mp::BattleStep::Summon ? "SUMMON" : "ITEM");
        for (int i = 0; i < n; ++i) {
            mp::BattleEntry& e = m.entry[std::size_t(i)];
            const std::uint32_t pid = v.pids[i];
            e.id = ml::entry_id(nullptr, v, i);
            if (st == mp::BattleStep::Psynergy) {
                const party_items::PsyDecoded& d = party_items::psy_decoded(bus, pid);
                put(e.name, d.name);
                put_icon16(e, d.has_icon, d.icon);
                const radial_psynergy::Game* rg = radial_psynergy::game;
                if (rg != nullptr && pid < rg->ability_count) {
                    const int cost = bus.read8(radial_psynergy::ability(pid) + radial_psynergy::kCostOffset);
                    std::snprintf(e.value.data(), e.value.size(), "%d PP", cost);
                    e.dim = hero_pp >= 0 && hero_pp < cost;
                }
            } else if (st == mp::BattleStep::Item) {
                const party_items::Decoded& d = party_items::decoded(bus, pid & 0x1FFu);
                put(e.name, d.name);
                put_icon16(e, d.has_icon, d.icon);
                const int count = int(pid >> 11) + 1;
                if (pid & 0x200u) std::snprintf(e.value.data(), e.value.size(), "E");
                else if (count > 1) std::snprintf(e.value.data(), e.value.size(), "X%d", count);
                e.dim = (pid & 0x400u) != 0u;   // broken
            } else if (st == mp::BattleStep::Djinn) {
                const unsigned idx = pid & 0xFFu, el = (pid >> 8) & 0xFFu, state = pid >> 16;
                e.element = el < unsigned(mp::kElements) ? int(el) : -1;
                if (e.element >= 0) put(e.name, party_items::djinni_name(bus, el, idx));
                put(e.value, state == 0 ? "SET" : state == 1 ? "STANDBY" : "RECOVERY");
                e.dim = state >= 2;
            } else if (sites.summons != 0u && int(pid) < sites.summon_count) {
                // A summon: its ability's name and the Djinn it takes; usable
                // when that many are on standby (the game's own rule).
                const std::uint32_t at = sites.summons + 8u * pid;
                put(e.name, party_items::psy_decoded(bus, bus.read16(at)).name);
                bool ok = true;
                for (int el = 0; el < mp::kElements; ++el) {
                    const int need = bus.read8(at + 4u + std::uint32_t(el));
                    e.need[std::size_t(el)] = std::int8_t(need);
                    ok = ok && need <= standby[std::size_t(el)];
                }
                e.dim = standby_ok && !ok;
            } else {
                std::snprintf(e.name.data(), e.name.size(), "SUMMON %u", unsigned(pid));
            }
        }
    }
    m.highlight = s.highlight;
    m.page = s.page;
    // The game's refusal: its own description window, from the mirror.
    if (s.refused && !s.status && picker(st)) m.refusal = mirror;
    // The hash of what is drawn.
    std::uint32_t h = 2166136261u;
    h = fnv_of(m.step, h);
    h = fnv_of(m.hero, h);
    h = fnv(m.title.data(), m.title.size(), h);
    h = fnv_of(m.entries, h);
    for (int i = 0; i < m.entries; ++i) {
        const mp::BattleEntry& e = m.entry[std::size_t(i)];
        h = fnv_of(e.id, h);
        h = fnv(e.name.data(), e.name.size(), h);
        h = fnv(e.value.data(), e.value.size(), h);
        h = fnv_of(e.icon_size, h);
        h = fnv_of(e.element, h);
        h = fnv(e.need.data(), e.need.size(), h);
        h = fnv_of(e.dim, h);
        h = fnv_of(e.on, h);
    }
    h = fnv_of(m.page, h);
    h = fnv_of(m.highlight, h);
    h = fnv_of(m.heroes, h);
    for (int i = 0; i < m.heroes; ++i) {
        const mp::BattleHero& c = m.card[std::size_t(i)];
        h = fnv_of(c.hero, h);
        h = fnv(c.name.data(), c.name.size(), h);
        h = fnv_of(c.hp, h);
        h = fnv_of(c.max_hp, h);
        h = fnv_of(c.pp, h);
        h = fnv_of(c.max_pp, h);
        h = fnv_of(c.entry, h);
        h = fnv_of(c.on, h);
    }
    h = fnv_of(m.allies, h);
    h = fnv_of(m.back, h);
    h = fnv_of(m.status_hero, h);
    h = fnv_of(m.status.read, h);
    h = fnv_of(m.status.hp, h);
    h = fnv_of(m.status.pp, h);
    h = fnv_of(s.icon_gen, h);
    if (m.mirror != nullptr || m.refusal != nullptr) h = fnv_of(mirror_hash, h);
    h = fnv_of(m.refusal != nullptr, h);
    m.hash = h;
    s.model_ok = true;
    return &m;
}

}  // namespace gsr::battle_menu
