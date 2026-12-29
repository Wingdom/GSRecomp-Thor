// The bottom screen's own shop counter (Thor fork, 2026-12-28;
// thor/notes/2026-12-28-shop-compare.md; the idea from the unmerged upstream
// PR Shmargus/GSRecomp#52, no code).
//
// Shops, inns and the Sanctum. The keeper's portrait and line stay on the
// top screen (rows 0-39, gba_ppu.h g_panel_hide_first_row); the choices come
// here, remade, as battle_menu.h remakes battle's:
//  - Menu: the game's icon menu (Buy, Sell, Artifacts, Repair; Yes / No; the
//    Sanctum's services), read with its option ids (pregame_panel.h
//    read_menu), as big buttons;
//  - Wares: the shop's wares by their item ids (menu_lists.h GridSite
//    ws_ids) as rows, and every hero as a card with the game's own
//    comparison for the highlighted ware (shop_compare.h): can they equip it,
//    what it replaces, Attack, Defense and Agility before and after;
//  - Heads: a party pick (Sell: whose item?, the Sanctum: who?) as the cards;
//  - Items: the chosen hero's items (Sell, Repair);
//  - Talk: the keeper talking, nothing to pick: one NEXT button (A).
// The game still does everything: a pick walks the game's cursor to the
// entry FOUND BY ITS ID and presses A (pregame_panel.h's walks). One tap on a
// hero's card buys the highlighted ware for that hero: the ware is walked to
// and A pressed, then on the game's own "who carries it?" the hero is walked
// to and A pressed; the price, "equip it now?" and the bag's limit are the
// game's. With the controller (owner, 2026-12-28): the D-pad moves over the
// wares, A goes down to the cards, the first A on a card aims, B takes the
// aim back, a second A buys.
//
// A Yes/No asked on the field, outside shops (an NPC's question; pregame_panel.h
// Screen::Question): the same Menu step, YES / NO, while the speaker's window
// stays on the top screen and only the Yes/No's band goes (gba_ppu.h
// g_panel_hide_last_row; thor/notes/2026-12-28-field-yesno.md).
//
// Anything this page does not model falls back to the game's windows
// mirrored, whole, as before (F1 > "Shop counter of our own" off: always;
// a field question then stays on the top screen, as before).
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "direct_use.h"
#include "gba_bus.h"
#include "map_panel.h"
#include "menu_lists.h"
#include "panel_touch.h"
#include "party_items.h"
#include "radial_psynergy.h"
#include "save_editor.h"
#include "shop_compare.h"

namespace gsr::counter_menu {

namespace mp = gsr::map_panel;
namespace ml = gsr::menu_lists;

// F1 > Game, under the battle menu's switch: on by default (owner, 2026-12-28).
inline constexpr const char* kOptionKey = "CounterMenuOurs";
inline constexpr const char* kSwitchLabel = "Shop counter of our own";
inline constexpr const char* kSwitchCaption =
    "With a shop's windows on the bottom screen, the bottom screen shows its own counter: the keeper's line "
    "stays on top, and below are big buttons, the wares with every hero's comparison (can they equip it, "
    "what it replaces, Attack, Defense and Agility), and the heroes to tap. The same for inns, the "
    "Sanctum and the Yes/No questions asked on the field (the question stays on top). Off: the game's "
    "own windows, mirrored, and field questions on the top screen.";

// The keeper's portrait and line: console rows 0-39 (both games' window
// structs: portrait (0,0) 5x5 tiles, line (5,0) 15x5), kept on the top.
inline constexpr unsigned kKeeperRows = 40;

// What each game names (tbs_map_panel.h, tla_map_panel.h): its list sites
// (return addresses, as menu_lists.h's GridSites), and where the carrier
// pick's ware is.
inline constexpr int kHeadSites = 3, kItemSites = 2;
struct Sites {
    std::uint32_t wares = 0, carrier = 0;
    std::array<std::uint32_t, kHeadSites> heads{};     // Sell: whose?, the Sanctum: who?, ...
    std::array<const char*, kHeadSites> heads_title{};
    std::array<std::uint32_t, kItemSites> items{};     // Sell's and Repair's item grids
    std::array<const char*, kItemSites> items_title{};
    // Which item grids are Repair's: there an item is BROKEN by its word's
    // bit 0x400 and the shop takes it when its data's byte +0xC is 2 (TBS
    // 0x080B2374 / 0x080B2390); the rest are dimmed.
    std::array<bool, kItemSites> items_repair{};
    std::uint32_t ws_slot = 0;                         // IWRAM word: the shop workspace
    std::uint16_t chosen_off = 0;                      // the carrier pick's ware: a halfword at ws + this
    // The icon menu's labels, by the game's rule (TBS 0x08028580, TLA
    // 0x0804D190): text [ctx + 0x92] + the option's place when that halfword
    // is set, else text label_base + the option's id (TBS 0x1F, TLA 0x3A:
    // Buy 0x11 is text 0x30 / 0x4B).
    std::uint32_t menu_ctx_slot = 0;
    std::uint32_t label_base = 0;
    // Sell's quantity ("How many will you sell?"): its list site, and the
    // stack word its frame call keeps the price of one at.
    std::uint32_t quantity = 0;
    std::uint16_t unit_sp = 0;
    // A grid both share (TLA): Repair's when the word at sp + items_ret_sp of
    // its frame call (the grid routine's return) is repair_ret.
    std::uint16_t items_ret_sp = 0;
    std::uint32_t repair_ret = 0;
};

// The icon menus' option ids (pregame_panel.h kMenuIds), measured in both
// games: a shop's menu, Yes / No.
inline const char* option_name(int id) {
    switch (id) {
    case 0x11: return "BUY";       case 0x12: return "SELL";   case 0x13: return "ARTIFACTS";
    case 0x14: return "REPAIR";    case 0x05: return "YES";    case 0x06: return "NO";
    default: return nullptr;
    }
}

// One list hands over to the next, or to a menu, with a few frames of
// neither: the step shown is kept that long before the page says Talk.
inline constexpr std::uint64_t kLinger = 20;
inline constexpr std::uint64_t kPendingFrames = 120;
// A buy: from the A on the ware, the game's carrier pick comes within this.
inline constexpr std::uint64_t kPlanFrames = 240;
inline constexpr int kSwipe = 160;
inline constexpr int kMaxOptions = 8;

struct Menu {
    int n = 0, cursor = -1;
    std::array<std::uint8_t, kMaxOptions> id{};
};

struct Action {
    enum class Kind : std::uint8_t { None, Walk, Option, Press, Buy };
    Kind kind = Kind::None;
    int entry = -1, id = -1;          // Walk: the list's entry and its id; Option: the menu's option and id
    std::uint16_t keys = 0;           // Press
    int ware = -1, hero = -1;         // Buy: the item id, the character
};

struct State {
    bool enabled = true;                     // F1's switch
    bool ours = false;                       // this frame: the page is up (else the mirror)
    mp::CounterStep step = mp::CounterStep::Talk;
    int kind = -1;                           // Heads / Items: which site
    bool carrier = false;                    // Wares: the game is on its carrier pick
    ml::View lv;
    bool have_list = false;
    Menu menu;
    bool have_menu = false;
    std::uint64_t seen_frame = 0;            // the last frame a list or a menu was seen
    std::uint32_t sig = 0;
    int highlight = -1, page = 0;
    bool cards = false;                      // Wares: the controller is on the cards
    int aim = -1;                            // Wares: the card a first A aimed at
    int ware_id = -1;                        // Wares: the highlighted ware, by id
    int last_option = -1;                    // the shop menu's last pick (Buy / Artifacts)
    int heads_hero = -1;                     // Heads: the hero under the game's cursor, last seen
    int items_hero = -1;                     // Items: whose
    // A buy under way: the A on the ware is (being) given; on the carrier
    // pick, the hero is walked to.
    int plan_ware = -1, plan_hero = -1;
    std::uint64_t plan_frame = 0;
    bool pending = false;
    int pend_x = 0, pend_y = 0;
    std::uint32_t pend_sig = 0;
    std::uint64_t pend_frame = 0;
    std::array<int, mp::kCounterHeroes> party{};
    int nparty = 0;
    mp::Resting resting;
    bool resting_ok = false;
    mp::Counter model;
    bool model_ok = false;
};
inline State& state() { static State s; return s; }

inline void refresh_enabled() { state().enabled = gbarecomp::game_option_get(kOptionKey, 1) != 0; }
inline void note_resting(const mp::Resting* r) {
    State& s = state();
    if (r == nullptr || r->members <= 0) return;
    s.resting = *r;
    s.resting_ok = true;
}

inline std::uint32_t fnv(const void* p, std::size_t n, std::uint32_t h) {
    const auto* b = static_cast<const std::uint8_t*>(p);
    for (std::size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 16777619u;
    return h;
}
template <class T> inline std::uint32_t fnv_of(const T& v, std::uint32_t h) { return fnv(&v, sizeof v, h); }

inline int site_index(const std::uint32_t* sites, int n, std::uint32_t site) {
    for (int i = 0; i < n; ++i)
        if (sites[i] != 0u && sites[i] == site) return i;
    return -1;
}

inline std::uint32_t workspace(gba::GbaBus& bus, const Sites& s) {
    if (s.ws_slot == 0u) return 0;
    const std::uint32_t ws = bus.read32(s.ws_slot);
    return ((ws >> 24) == 2u || (ws >> 24) == 3u) ? ws : 0u;
}

// The ware the page's cards are for: on the carrier pick, the game's own
// (ws + chosen_off); else the highlighted one.
inline int chosen_ware(gba::GbaBus& bus, const Sites& sites, const State& s) {
    if (s.carrier) {
        const std::uint32_t ws = workspace(bus, sites);
        if (ws != 0u && sites.chosen_off != 0u) return bus.read16(ws + sites.chosen_off) & 0x1FF;
        return -1;
    }
    return s.ware_id;
}

// The heroes, in party order (radial_psynergy's party: the game's).
inline void read_party(gba::GbaBus& bus, State& s) {
    s.nparty = 0;
    if (radial_psynergy::game == nullptr) return;
    for (const unsigned h : radial_psynergy::party(bus))
        if (s.nparty < mp::kCounterHeroes) s.party[std::size_t(s.nparty++)] = int(h);
}

// The list's entry for hero `hero` on a party pick: by id where the pick
// holds ids, else the party's order.
inline int head_entry(const State& s, int hero) {
    if (s.lv.has_ids) return ml::entry_of(nullptr, s.lv, hero);
    for (int i = 0; i < s.nparty && i < s.lv.count; ++i)
        if (s.party[std::size_t(i)] == hero) return i;
    return -1;
}
inline int head_hero(const State& s, int entry) {
    if (entry < 0 || entry >= s.lv.count) return -1;
    if (s.lv.has_ids) return ml::entry_id(nullptr, s.lv, entry);
    return entry < s.nparty ? s.party[std::size_t(entry)] : -1;
}

// The card (party place) of `hero`, or 0.
inline int card_of(const State& s, int hero) {
    for (int i = 0; i < s.nparty; ++i)
        if (s.party[std::size_t(i)] == hero) return i;
    return 0;
}

inline std::uint32_t signature(const State& s, int step) {
    std::uint32_t h = fnv_of(step, 2166136261u);
    h = fnv_of(s.kind, h);
    h = fnv_of(s.carrier, h);
    if (step == int(mp::CounterStep::Menu)) {
        h = fnv_of(s.menu.n, h);
        h = fnv(s.menu.id.data(), s.menu.id.size(), h);
    } else if (step != int(mp::CounterStep::Talk)) {
        h = fnv_of(s.lv.site, h);
        h = fnv_of(s.lv.count, h);
        h = fnv(s.lv.ids, sizeof s.lv.ids, h);
    }
    return h;
}

// Once a frame from pregame_panel.h while a shop is up and its windows go to
// the bottom screen: which step the game is on, and whether this page shows
// it. False: the mirror.
inline bool begin(gba::GbaBus& bus, const Sites& sites, const ml::View& lv, bool have_list, const Menu& menu,
                  bool have_menu, std::uint64_t now) {
    State& s = state();
    s.ours = false;
    read_party(bus, s);
    int step = -1;
    int kind = -1;
    bool carrier = false;
    if (have_list) {
        if (lv.site == sites.wares) step = int(mp::CounterStep::Wares);
        else if (lv.site == sites.carrier) { step = int(mp::CounterStep::Wares); carrier = true; }
        else if ((kind = site_index(sites.heads.data(), kHeadSites, lv.site)) >= 0) step = int(mp::CounterStep::Heads);
        else if ((kind = site_index(sites.items.data(), kItemSites, lv.site)) >= 0) step = int(mp::CounterStep::Items);
        else if (sites.quantity != 0u && lv.site == sites.quantity) step = int(mp::CounterStep::Count);
        if (step < 0) {
            s.have_list = s.have_menu = false;
            return false;                    // a list this page does not model: the mirror
        }
        s.lv = lv;
        s.have_list = true;
        s.have_menu = false;
        s.seen_frame = now;
    } else if (have_menu) {
        step = int(mp::CounterStep::Menu);
        s.menu = menu;
        // The shop menu's option under the game's cursor: the list that
        // opens next is that option's (Buy and Artifacts share a routine),
        // whether a tap or the pad picked it.
        if (menu.cursor >= 0 && menu.cursor < menu.n && menu.id[std::size_t(menu.cursor)] >= 0x11 &&
            menu.id[std::size_t(menu.cursor)] <= 0x14)
            s.last_option = menu.id[std::size_t(menu.cursor)];
        s.have_menu = true;
        s.have_list = false;
        s.seen_frame = now;
    } else if ((s.have_list || s.have_menu) && now >= s.seen_frame && now - s.seen_frame <= kLinger) {
        step = int(s.step);                  // a hand-over: keep what was shown
        kind = s.kind;
        carrier = s.carrier;
    } else {
        s.have_list = s.have_menu = false;
        step = int(mp::CounterStep::Talk);
    }
    if (have_list || have_menu) {
        s.kind = kind;
        s.carrier = carrier;
    }
    const auto st = mp::CounterStep(step);
    // Items: whose, as the party pick before it last had the game's cursor.
    if (st == mp::CounterStep::Heads && s.have_list) s.heads_hero = head_hero(s, s.lv.cursor);
    const std::uint32_t sig = signature(s, step);
    if (sig != s.sig || st != s.step) {
        s.sig = sig;
        s.page = 0;
        s.pending = false;
        s.cards = false;
        s.aim = -1;
        s.highlight = -1;
        if (st == mp::CounterStep::Menu) {
            s.highlight = s.menu.cursor;
        } else if (st == mp::CounterStep::Wares) {
            // The ware highlighted before, by its id, where it still is;
            // else the game's cursor. On the carrier pick: the cards.
            int at = s.ware_id >= 0 ? ml::entry_of(nullptr, s.lv, s.ware_id) : -1;
            if (s.carrier) at = -1;
            if (at < 0 && !s.carrier) at = s.lv.cursor;
            if (at >= 0) {
                s.highlight = at;
                s.ware_id = ml::entry_id(nullptr, s.lv, at);
            }
            if (s.carrier) {
                s.cards = true;
                s.highlight = mp::kCounterCardFocus + card_of(s, head_hero(s, s.lv.cursor));
            }
        } else if (st == mp::CounterStep::Heads) {
            s.highlight = mp::kCounterCardFocus + card_of(s, head_hero(s, s.lv.cursor));
        } else if (st == mp::CounterStep::Items) {
            s.highlight = std::max(0, s.lv.cursor);
            s.items_hero = s.heads_hero;
        } else if (st == mp::CounterStep::Count) {
            s.highlight = std::max(0, s.lv.cursor);   // the quantity less one, as the game's
        } else {
            s.highlight = 0;
        }
        std::fprintf(stderr, "[counter] step %d kind %d%s at frame %llu (site 0x%08X count %d cursor %d)\n", step, s.kind,
                     s.carrier ? " carrier" : "", static_cast<unsigned long long>(now), s.lv.site, s.lv.count,
                     st == mp::CounterStep::Menu ? s.menu.cursor : s.lv.cursor);
    }
    s.step = st;
    s.ours = true;
    // A buy's plan ends when the game moves on to anything but its wares.
    if (s.plan_ware >= 0 && (now < s.plan_frame || now - s.plan_frame > kPlanFrames ||
                             st == mp::CounterStep::Menu || st == mp::CounterStep::Heads ||
                             st == mp::CounterStep::Items)) {
        std::fprintf(stderr, "[counter] buy plan (ware 0x%03X for hero %d) ended: %s\n", unsigned(s.plan_ware),
                     s.plan_hero, now - s.plan_frame > kPlanFrames ? "too long" : "the game moved on");
        s.plan_ware = s.plan_hero = -1;
    }
    return true;
}

inline void stand_down() {
    State& s = state();
    s.ours = false;
    s.pending = false;
    s.model_ok = false;
    s.have_list = s.have_menu = false;
    s.sig = 0;
    s.plan_ware = s.plan_hero = -1;
    s.ware_id = -1;
}

inline bool wants_keys() { return state().ours; }

// The keeper's rows stay on the top screen while this page is up.
inline unsigned keeper_rows() { return state().ours ? kKeeperRows : 0u; }

// A buy's next step, once a frame while the page is up and the game is
// settled: on the carrier pick for the planned ware, walk to the hero.
inline Action plan_step(gba::GbaBus& bus, const Sites& sites, bool settled) {
    State& s = state();
    Action a;
    if (s.plan_ware < 0 || !settled || s.step != mp::CounterStep::Wares || !s.carrier || !s.have_list) return a;
    const int ware = chosen_ware(bus, sites, s);
    if (ware != s.plan_ware) {
        std::fprintf(stderr, "[counter] carrier pick is for ware 0x%03X, not 0x%03X: plan dropped\n", unsigned(ware),
                     unsigned(s.plan_ware));
        s.plan_ware = s.plan_hero = -1;
        return a;
    }
    const int e = head_entry(s, s.plan_hero);
    if (e < 0) {
        std::fprintf(stderr, "[counter] hero %d is not on the carrier pick: plan dropped\n", s.plan_hero);
        s.plan_ware = s.plan_hero = -1;
        return a;
    }
    a.kind = Action::Kind::Walk;
    a.entry = e;
    a.id = s.lv.has_ids ? s.plan_hero : -1;
    std::fprintf(stderr, "[counter] buy: ware 0x%03X goes to hero %d (carrier entry %d)\n", unsigned(s.plan_ware),
                 s.plan_hero, e);
    s.plan_ware = s.plan_hero = -1;
    return a;
}

// What picking model entry `e` (or card kCounterCardFocus + i) asks.
inline Action activate(gba::GbaBus& bus, const Sites& sites, State& s, int e) {
    Action a;
    const mp::Counter& m = s.model;
    switch (s.step) {
    case mp::CounterStep::Talk:
        a.kind = Action::Kind::Press;
        a.keys = panel_touch::kA;
        return a;
    case mp::CounterStep::Count: {
        // OK: the game's quantity walked to ours, then its A.
        const int n = std::max(1, s.lv.count);
        if (e < 0 || e >= n) return a;
        a.kind = Action::Kind::Walk;
        a.entry = e;
        a.id = -1;
        return a;
    }
    case mp::CounterStep::Menu: {
        if (e < 0 || e >= s.menu.n) return a;
        a.kind = Action::Kind::Option;
        a.entry = e;
        a.id = s.menu.id[std::size_t(e)];
        s.last_option = a.id;
        return a;
    }
    case mp::CounterStep::Heads: {
        if (e < mp::kCounterCardFocus) return a;
        const int card = e - mp::kCounterCardFocus;
        if (card < 0 || card >= m.heroes || m.card[std::size_t(card)].entry < 0) return a;
        a.kind = Action::Kind::Walk;
        a.entry = m.card[std::size_t(card)].entry;
        a.id = s.lv.has_ids ? m.card[std::size_t(card)].hero : -1;
        return a;
    }
    case mp::CounterStep::Items: {
        if (e < 0 || e >= s.lv.count) return a;
        a.kind = Action::Kind::Walk;
        a.entry = e;
        return a;
    }
    case mp::CounterStep::Wares: {
        if (e < mp::kCounterCardFocus) return a;
        const int card = e - mp::kCounterCardFocus;
        if (card < 0 || card >= m.heroes) return a;
        const int hero = m.card[std::size_t(card)].hero;
        if (s.carrier) {
            // The game's own pick is up: straight to the hero.
            const int at = head_entry(s, hero);
            if (at < 0) return a;
            a.kind = Action::Kind::Walk;
            a.entry = at;
            a.id = s.lv.has_ids ? hero : -1;
            return a;
        }
        const int ware = chosen_ware(bus, sites, s);
        const int at = ware >= 0 ? ml::entry_of(nullptr, s.lv, ware) : -1;
        if (at < 0) return a;
        a.kind = Action::Kind::Buy;
        a.entry = at;
        a.id = ware;
        a.ware = ware;
        a.hero = hero;
        return a;
    }
    }
    return a;
}

// Taps and the controller, once a frame while the page is up (battle_menu's
// touch(), for the counter).
inline Action touch(gba::GbaBus& bus, const Sites& sites, bool settled, std::uint64_t now) {
    State& s = state();
    namespace pt = panel_touch;
    Action act;
    const std::uint16_t keys = pt::take_page_presses();
    const mp::Counter& m = s.model;
    const bool model_ok = s.model_ok && m.step == s.step;
    const mp::CounterLayout l = mp::counter_layout(mp::room_canvas_width(), mp::room_canvas_height(), m);
    const auto do_tap = [&](int x, int y, const char* how) {
        const bool back = m.back && l.on_back(x, y);
        const int card = back ? -1 : l.card_at(x, y);
        const bool pages = (s.step == mp::CounterStep::Wares || s.step == mp::CounterStep::Items) && l.pages > 1;
        const bool prev = !back && pages && l.prev.in(x, y, l.gap / 2), next = !back && pages && l.next.in(x, y, l.gap / 2);
        const int e = back || prev || next ? -1 : l.entry_at(x, y);
        std::fprintf(stderr, "[counter] %s at %d,%d frame %llu on step %d: entry %d card %d%s%s%s\n", how, x, y,
                     static_cast<unsigned long long>(now), int(s.step), e, card, back ? " BACK" : "",
                     prev ? " PREV" : "", next ? " NEXT" : "");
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
            if (s.step == mp::CounterStep::Wares || s.step == mp::CounterStep::Heads)
                act = activate(bus, sites, s, mp::kCounterCardFocus + card);
            return;
        }
        if (e < 0) return;
        if (s.step == mp::CounterStep::Count) {
            // - and + change our number (wrapping, as the game's); OK sends it.
            const int n = std::max(1, s.lv.count);
            if (e == 0) s.highlight = (s.highlight + n - 1) % n;
            else if (e == 1) s.highlight = (s.highlight + 1) % n;
            else act = activate(bus, sites, s, s.highlight);
            return;
        }
        if (s.step == mp::CounterStep::Wares) {
            // A ware: highlighted, the cards say what it does for each hero.
            if (s.carrier) return;            // the game's pick is for its own ware
            s.highlight = e;
            s.ware_id = ml::entry_id(nullptr, s.lv, e);
            s.cards = false;
            s.aim = -1;
            return;
        }
        if (s.step == mp::CounterStep::Items) s.highlight = e;
        act = activate(bus, sites, s, e);
    };
    pt::Tap tap;
    while (act.kind == Action::Kind::None && pt::take_tap(&tap)) {
        if (!model_ok) continue;
        if (settled) {
            do_tap(tap.x, tap.y, "tap");
        } else {
            s.pending = true;
            s.pend_x = tap.x;
            s.pend_y = tap.y;
            s.pend_sig = s.sig;
            s.pend_frame = now;
            std::fprintf(stderr, "[counter] tap at %d,%d frame %llu waits for the game\n", tap.x, tap.y,
                         static_cast<unsigned long long>(now));
        }
    }
    pt::Drop d;
    while (act.kind == Action::Kind::None && pt::take_drop(&d)) {
        const int dx = d.x - d.x0, dy = d.y - d.y0;
        if (d.x < 0 || d.x0 < 0 || std::abs(dx) < kSwipe || std::abs(dx) <= 2 * std::abs(dy)) continue;
        if (model_ok && l.pages > 1) s.page = std::clamp(s.page + (dx < 0 ? 1 : -1), 0, l.pages - 1);
    }
    pt::drop_taps();
    if (s.pending && act.kind == Action::Kind::None) {
        if (s.pend_sig != s.sig || now < s.pend_frame || now - s.pend_frame > kPendingFrames) {
            std::fprintf(stderr, "[counter] waiting tap dropped (%s)\n",
                         s.pend_sig != s.sig ? "the step changed" : "too long");
            s.pending = false;
        } else if (settled) {
            s.pending = false;
            do_tap(s.pend_x, s.pend_y, "waiting tap");
        }
    }
    if (keys == 0 || act.kind != Action::Kind::None || !model_ok) return act;

    std::fprintf(stderr, "[counter] keys 0x%03X frame %llu on step %d (highlight %d aim %d)\n", unsigned(keys),
                 static_cast<unsigned long long>(now), int(s.step), s.highlight, s.aim);
    const auto press = [&](std::uint16_t k) {
        act.kind = Action::Kind::Press;
        act.keys = k;
    };
    const auto move_cards = [&](int h, std::uint16_t k) {
        const int n = std::max(1, m.heroes), cols = std::max(1, l.card_cols);
        if ((k & pt::kRight) && h + 1 < n) ++h;
        if ((k & pt::kLeft) && h > 0) --h;
        if ((k & pt::kDownKey) && h + cols < n) h += cols;
        if ((k & pt::kUpKey) && h - cols >= 0) h -= cols;
        return h;
    };
    const auto move_rows = [&](int h, std::uint16_t k, int n) {
        const int per = std::max(1, l.rows);
        if (k & pt::kUpKey) h = std::max(0, h - 1);
        if (k & pt::kDownKey) h = std::min(n - 1, h + 1);
        if ((k & pt::kRight) && h + per < n) h += per;
        if ((k & pt::kLeft) && h - per >= 0) h -= per;
        if (k & pt::kR) h = std::min(n - 1, h + per * std::max(1, l.cols));
        if (k & pt::kL) h = std::max(0, h - per * std::max(1, l.cols));
        return h;
    };
    switch (s.step) {
    case mp::CounterStep::Talk:
        if (keys & pt::kA) press(pt::kA);
        else if (keys & pt::kB) press(pt::kB);
        return act;
    case mp::CounterStep::Count: {
        // Left/Down one fewer, Right/Up one more (wrapping), A sends it.
        const int n = std::max(1, s.lv.count);
        if (keys & (pt::kLeft | pt::kDownKey)) s.highlight = (s.highlight + n - 1) % n;
        if (keys & (pt::kRight | pt::kUpKey)) s.highlight = (s.highlight + 1) % n;
        if (keys & pt::kB) press(pt::kB);
        else if ((keys & pt::kA) && settled) act = activate(bus, sites, s, s.highlight);
        return act;
    }
    case mp::CounterStep::Menu: {
        const int n = s.menu.n, cols = std::max(1, l.cols);
        int h = std::clamp(s.highlight, 0, std::max(0, n - 1));
        if ((keys & pt::kRight) && h + 1 < n) ++h;
        if ((keys & pt::kLeft) && h > 0) --h;
        if ((keys & pt::kDownKey) && h + cols < n) h += cols;
        if ((keys & pt::kUpKey) && h - cols >= 0) h -= cols;
        s.highlight = h;
        if (keys & pt::kB) press(pt::kB);
        else if ((keys & pt::kA) && settled) act = activate(bus, sites, s, h);
        return act;
    }
    case mp::CounterStep::Heads: {
        int h = std::max(0, s.highlight - mp::kCounterCardFocus);
        h = move_cards(h, keys);
        s.highlight = mp::kCounterCardFocus + h;
        if (keys & pt::kB) press(pt::kB);
        else if ((keys & pt::kA) && settled) act = activate(bus, sites, s, s.highlight);
        return act;
    }
    case mp::CounterStep::Items: {
        const int n = std::max(1, m.entries);
        s.highlight = move_rows(std::clamp(s.highlight, 0, n - 1), keys, n);
        s.page = std::max(1, l.rows * l.cols) > 0 ? s.highlight / std::max(1, l.rows * l.cols) : 0;
        if (keys & pt::kB) press(pt::kB);
        else if ((keys & pt::kA) && settled) act = activate(bus, sites, s, s.highlight);
        return act;
    }
    case mp::CounterStep::Wares: {
        if (!s.cards) {
            // Over the wares; A goes down to the cards (the first that can
            // equip it, else the first).
            const int n = std::max(1, m.entries);
            const int h = move_rows(std::clamp(s.highlight, 0, n - 1), keys, n);
            if (h != s.highlight) {
                s.highlight = h;
                s.ware_id = ml::entry_id(nullptr, s.lv, h);
                s.page = h / std::max(1, l.rows * l.cols);
            }
            if (keys & pt::kB) press(pt::kB);
            else if ((keys & pt::kA) && m.heroes > 0) {
                int c = 0;
                for (int i = 0; i < m.heroes; ++i)
                    if (m.card[std::size_t(i)].verdict == 1) { c = i; break; }
                s.cards = true;
                s.aim = -1;
                s.highlight = mp::kCounterCardFocus + c;
            }
            return act;
        }
        int h = std::max(0, s.highlight - mp::kCounterCardFocus);
        const int moved = move_cards(h, keys);
        if (moved != h) s.aim = -1;
        h = moved;
        s.highlight = mp::kCounterCardFocus + h;
        if (keys & pt::kB) {
            if (s.aim >= 0) s.aim = -1;                      // the aim taken back
            else if (s.carrier) press(pt::kB);               // the game's pick: its own Back
            else {
                s.cards = false;                             // back up to the wares
                const int at = s.ware_id >= 0 ? ml::entry_of(nullptr, s.lv, s.ware_id) : -1;
                s.highlight = at >= 0 ? at : 0;
            }
        } else if (keys & pt::kA) {
            if (s.aim != h) s.aim = h;                       // the first A aims
            else if (settled) {
                act = activate(bus, sites, s, s.highlight);  // the second buys
                s.aim = -1;
            }
        }
        return act;
    }
    }
    return act;
}

// Card `c` from the hero's record and the party panel's last read.
inline void fill_card(gba::GbaBus& bus, const State& s, int hero, mp::CounterHero* c) {
    c->hero = hero;
    const std::uint32_t r = direct_use::record(unsigned(hero));
    c->hp = bus.read16(r + direct_use::kHp);
    c->max_hp = bus.read16(r + direct_use::kMaxHp);
    c->pp = bus.read16(r + direct_use::kPp);
    c->max_pp = bus.read16(r + direct_use::kMaxPp);
    std::string name;
    for (int k = 0; s.resting_ok && k < s.resting.members && k < mp::kPartySlots; ++k)
        if (s.resting.party[std::size_t(k)].hero == hero) name = s.resting.party[std::size_t(k)].name.data();
    if (name.empty()) name = party_items::member_name(bus, unsigned(hero));
    c->name.fill('\0');
    for (std::size_t i = 0, j = 0; i < name.size() && j + 1 < c->name.size(); ++i)
        c->name[j++] = name[i] >= 'a' && name[i] <= 'z' ? char(name[i] - 32) : name[i];
}

template <std::size_t N> inline void put(std::array<char, N>& out, const std::string& in) {
    out.fill('\0');
    std::size_t j = 0;
    for (std::size_t i = 0; i < in.size() && j + 1 < N; ++i) {
        const char c = in[i];
        out[j++] = c >= 'a' && c <= 'z' ? char(c - 32) : c;
    }
}

inline void put_item(gba::GbaBus& bus, int id, mp::CounterEntry* e) {
    const party_items::Decoded& d = party_items::decoded(bus, unsigned(id) & 0x1FFu);
    put(e->name, d.name);
    e->has_icon = d.has_icon;
    if (d.has_icon) e->icon = d.icon;
}

// The game's label for option `i` (id `id`) of the icon menu up now, as its
// own label box draws it; empty if it cannot be read.
inline std::string option_label(gba::GbaBus& bus, const Sites& sites, int i, int id) {
    if (sites.menu_ctx_slot == 0u || sites.label_base == 0u) return {};
    const std::uint32_t ctx = bus.read32(sites.menu_ctx_slot);
    if ((ctx >> 24) != 0x02u && (ctx >> 24) != 0x03u) return {};
    const auto custom = std::int16_t(bus.read16(ctx + 0x92u));
    const std::uint32_t text_id = custom != 0 ? std::uint32_t(custom + i) : sites.label_base + std::uint32_t(id);
    struct Cached { std::uint32_t id = 0xFFFFFFFFu; std::string name; };
    static std::array<Cached, 32> cache{};
    Cached& c = cache[text_id % cache.size()];
    if (c.id == text_id) return c.name;
    const run_sheet::Game* sg = run_sheet::state.game;
    const random_weapons::Game* eg = sg ? sg->equipment : nullptr;
    if (eg == nullptr || bus.rom_ptr() == nullptr) return {};
    mods::TextEncoder text({bus.rom_ptr(), bus.rom_size()}, eg->text_table, eg->tree_table);
    std::string raw;
    c.id = text_id;
    c.name = text.decode(text_id, &raw) ? party_items::printable_name(raw) : std::string();
    return c.name;
}

// The page, from the game's lists, menu and RAM.
inline const mp::Counter* build(gba::GbaBus& bus, const Sites& sites, std::uint64_t now) {
    State& s = state();
    if (!s.ours) {
        s.model_ok = false;
        return nullptr;
    }
    mp::Counter& m = s.model;
    m = mp::Counter{};
    m.step = s.step;
    const save_editor::Game* sg = save_editor::state.game;
    m.coins = sg != nullptr && sg->coins != 0u ? std::int32_t(bus.read32(sg->coins)) : -1;
    const auto title = [&](const char* t) { put(m.title, t != nullptr ? t : ""); };
    const auto hint = [&](const std::string& t) { put(m.hint, t); };
    m.heroes = s.nparty;
    for (int i = 0; i < m.heroes; ++i) fill_card(bus, s, s.party[std::size_t(i)], &m.card[std::size_t(i)]);
    const ml::View& v = s.lv;

    switch (s.step) {
    case mp::CounterStep::Talk:
        title("");
        break;
    case mp::CounterStep::Count: {
        // The game's own price for one: a stack word of its frame call.
        m.back = 1;
        title("HOW MANY?");
        m.qty_max = std::max(1, v.count);
        m.qty = std::clamp(s.highlight, 0, m.qty_max - 1) + 1;
        m.highlight = 2;   // OK: the controller's A sends the number
        if (sites.unit_sp != 0u && (v.sp >> 24) == 0x03u) m.unit = std::int32_t(bus.read32(v.sp + sites.unit_sp));
        for (int i = 0; i < m.heroes; ++i) m.card[std::size_t(i)].on = m.card[std::size_t(i)].hero == s.items_hero;
        break;
    }
    case mp::CounterStep::Menu: {
        m.back = 1;
        bool shop = false, yes_no = false;
        for (int i = 0; i < s.menu.n; ++i) {
            shop = shop || (s.menu.id[std::size_t(i)] >= 0x11 && s.menu.id[std::size_t(i)] <= 0x14);
            yes_no = yes_no || s.menu.id[std::size_t(i)] == 0x05;
        }
        title(shop ? "WHAT WILL YOU DO?" : yes_no ? "YES OR NO?" : "CHOOSE");
        m.entries = std::min(s.menu.n, mp::kCounterEntries);
        for (int i = 0; i < m.entries; ++i) {
            mp::CounterEntry& e = m.entry[std::size_t(i)];
            e.id = s.menu.id[std::size_t(i)];
            const std::string label = option_label(bus, sites, i, e.id);
            const char* n = option_name(e.id);
            if (!label.empty()) put(e.name, label);
            else if (n != nullptr) put(e.name, n);
            else std::snprintf(e.name.data(), e.name.size(), "OPTION %d", i + 1);
        }
        break;
    }
    case mp::CounterStep::Heads: {
        m.back = 1;
        m.cards_pick = 1;
        title(s.kind >= 0 && sites.heads_title[std::size_t(s.kind)] != nullptr ? sites.heads_title[std::size_t(s.kind)]
                                                                               : "WHO?");
        for (int i = 0; i < m.heroes; ++i) {
            mp::CounterHero& c = m.card[std::size_t(i)];
            c.entry = head_entry(s, c.hero);
            c.on = c.entry >= 0 && c.entry == v.cursor;
        }
        break;
    }
    case mp::CounterStep::Items: {
        m.back = 1;
        const bool repair = (s.kind >= 0 && sites.items_repair[std::size_t(s.kind)]) ||
                            (sites.repair_ret != 0u && (v.sp >> 24) == 0x03u &&
                             (bus.read32(v.sp + sites.items_ret_sp) & ~1u) == sites.repair_ret);
        title(repair ? "REPAIR WHICH ITEM?"
              : s.kind >= 0 && sites.items_title[std::size_t(s.kind)] != nullptr ? sites.items_title[std::size_t(s.kind)]
                                                                                 : "WHICH ITEM?");
        mp::Items items;
        if (s.items_hero >= 0 && party_items::read(bus, unsigned(s.items_hero), &items)) {
            m.entries = std::min({items.rows, v.count, mp::kCounterEntries});
            for (int i = 0; i < m.entries; ++i) {
                const mp::ItemRow& r = items.row[std::size_t(i)];
                mp::CounterEntry& e = m.entry[std::size_t(i)];
                e.id = r.id;
                put_item(bus, r.id, &e);
                if (r.equipped) std::snprintf(e.value.data(), e.value.size(), "E");
                else if (r.count > 1) std::snprintf(e.value.data(), e.value.size(), "X%d", r.count);
                if (repair) {
                    // The game's grid is the hero's slots in order (its
                    // repair reads slot = cursor).
                    const std::uint16_t word =
                        bus.read16(direct_use::record(unsigned(s.items_hero)) + 0xD8u + 2u * std::uint32_t(i));
                    const run_sheet::Game* rs = run_sheet::state.game;
                    const random_weapons::Game* eg = rs ? rs->equipment : nullptr;
                    const bool broken = (word & 0x400u) != 0u && (word & 0x1FFu) == unsigned(r.id);
                    const bool takes = eg != nullptr &&
                        bus.read8(eg->item_table + std::uint32_t(r.id) * random_weapons::kRecordSize + 0xCu) == 2u;
                    e.alert = broken ? 1 : 0;   // drawn red
                    e.dim = !(broken && takes);
                    if (broken) hint("BROKEN ITEMS ARE IN RED");
                }
            }
            for (int i = 0; i < m.heroes; ++i) m.card[std::size_t(i)].on = m.card[std::size_t(i)].hero == s.items_hero;
        }
        break;
    }
    case mp::CounterStep::Wares: {
        m.back = 1;
        m.cards_pick = 1;
        title(s.carrier ? "WHO WILL CARRY IT?" : s.last_option == 0x13 ? "ARTIFACTS" : "BUY");
        const int ware = chosen_ware(bus, sites, s);
        std::array<int, mp::kCounterEntries> wares{};
        if (s.carrier) {
            // The game's carrier pick lists the heroes; its ware is the one
            // the game holds (ws + chosen_off): that one row, the cards pick.
            m.entries = ware >= 0 ? 1 : 0;
            if (ware >= 0) {
                m.entry[0].id = ware;
                wares[0] = ware;
                put_item(bus, ware, &m.entry[0]);
            }
            m.chosen = ware >= 0 ? 0 : -1;
        } else {
            m.entries = std::min(v.count, mp::kCounterEntries);
            for (int i = 0; i < m.entries; ++i) {
                mp::CounterEntry& e = m.entry[std::size_t(i)];
                e.id = ml::entry_id(nullptr, v, i);
                wares[std::size_t(i)] = e.id;
                if (e.id >= 0) put_item(bus, e.id, &e);
            }
            m.chosen = ware >= 0 ? ml::entry_of(nullptr, v, ware) : -1;
        }
        shop_compare::ask(s.party.data(), s.nparty, wares.data(), m.entries, now);
        for (int i = 0; i < m.entries; ++i) {
            const shop_compare::Verdict* pv = s.nparty > 0 ? shop_compare::verdict(s.party[0], wares[std::size_t(i)])
                                                            : nullptr;
            if (pv == nullptr) continue;
            mp::CounterEntry& e = m.entry[std::size_t(i)];
            std::snprintf(e.value.data(), e.value.size(), "%d", pv->price);
            e.dim = m.coins >= 0 && pv->price > m.coins;   // more than the coins on hand
        }
        for (int i = 0; i < m.heroes; ++i) {
            mp::CounterHero& c = m.card[std::size_t(i)];
            if (s.carrier) {
                c.entry = head_entry(s, c.hero);
                c.on = c.entry >= 0 && c.entry == v.cursor;
            }
            if (ware < 0) continue;
            const shop_compare::Verdict* pv = shop_compare::verdict(c.hero, ware);
            if (pv == nullptr) {
                c.verdict = shop_compare::ready(bus) ? 4 : 0;
                continue;
            }
            c.bag = pv->bag;
            c.carried = pv->carried;
            if (!pv->equipment) { c.verdict = 3; continue; }
            if (!pv->can) { c.verdict = 2; continue; }
            c.verdict = 1;
            for (int k = 0; k < mp::kCounterStats; ++k) {
                c.before[std::size_t(k)] = pv->before[std::size_t(k)];
                c.after[std::size_t(k)] = pv->after[std::size_t(k)];
            }
            if (pv->replaced > 0) put(c.replaced, party_items::decoded(bus, unsigned(pv->replaced)).name);
        }
        if (s.aim >= 0 && s.aim < m.heroes)
            hint("A AGAIN: BUY FOR " + std::string(m.card[std::size_t(s.aim)].name.data()) + "  B: CANCEL");
        else if (ware >= 0 && !s.carrier)
            hint("TAP A HERO TO BUY FOR THEM");
        else if (ware >= 0)
            hint("TAP THE HERO WHO WILL CARRY IT");
        break;
    }
    }
    if (s.step != mp::CounterStep::Count) m.highlight = s.highlight;
    m.aim = s.aim;
    m.page = s.page;
    // The hash of what is drawn.
    std::uint32_t h = 2166136261u;
    h = fnv_of(m.step, h);
    h = fnv(m.title.data(), m.title.size(), h);
    h = fnv_of(m.coins, h);
    h = fnv_of(m.entries, h);
    for (int i = 0; i < m.entries; ++i) {
        const mp::CounterEntry& e = m.entry[std::size_t(i)];
        h = fnv_of(e.id, h);
        h = fnv(e.name.data(), e.name.size(), h);
        h = fnv(e.value.data(), e.value.size(), h);
        h = fnv_of(e.has_icon, h);
        h = fnv_of(e.dim, h);
        h = fnv_of(e.alert, h);
    }
    h = fnv_of(m.page, h);
    h = fnv_of(m.qty, h);
    h = fnv_of(m.qty_max, h);
    h = fnv_of(m.unit, h);
    h = fnv_of(m.highlight, h);
    h = fnv_of(m.chosen, h);
    h = fnv_of(m.aim, h);
    h = fnv_of(m.heroes, h);
    for (int i = 0; i < m.heroes; ++i) {
        const mp::CounterHero& c = m.card[std::size_t(i)];
        h = fnv_of(c.hero, h);
        h = fnv(c.name.data(), c.name.size(), h);
        h = fnv_of(c.hp, h);
        h = fnv_of(c.max_hp, h);
        h = fnv_of(c.pp, h);
        h = fnv_of(c.max_pp, h);
        h = fnv_of(c.verdict, h);
        h = fnv(c.before.data(), sizeof c.before, h);
        h = fnv(c.after.data(), sizeof c.after, h);
        h = fnv(c.replaced.data(), c.replaced.size(), h);
        h = fnv_of(c.carried, h);
        h = fnv_of(c.bag, h);
        h = fnv_of(c.entry, h);
        h = fnv_of(c.on, h);
    }
    h = fnv_of(m.cards_pick, h);
    h = fnv_of(m.back, h);
    h = fnv(m.hint.data(), m.hint.size(), h);
    m.hash = h;
    s.model_ok = true;
    return &m;
}

}  // namespace gsr::counter_menu
