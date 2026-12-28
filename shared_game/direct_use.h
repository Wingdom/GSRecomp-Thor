#pragma once

// Thor fork. The member page's items, heals, field Psynergy and Djinn, done
// at once by the games' own routines, with no game menu on screen (owner,
// 2026-12-28: "Stop auto-navigating the menu, and just use items when we tap
// on them, use djinn when we tap on them"). The page (party_items.h) asks
// here; the request runs at the next entry to the game's frame routine (each
// game's frame hook, after companion_screen::frame()), where guest calls are
// safe, and only while the player could walk around.
//
//  - Items and healing Psynergy: field_use.h, upstream's run of the games'
//    field-menu routines (PR 47), with the page's member as the user or the
//    caster and the target picked on the page.
//  - Field Psynergy (Move, Catch ...): the game's own shortcut cast, as L/R
//    cast it, with the page's member as the caster
//    (radial_psynergy::request_external_word).
//  - Djinn: the Djinn screen's own calls after "Is this OK?" (The Broken Seal
//    0x080AA9BE-0x080AAC4C, The Lost Age 0x081012D6-0x08101596; measured
//    with an entry trace, thor/notes/2026-12-28-direct-field-use.md):
//      Set      sound 0x8B; set(who, e, i); leave(who, e, i); stats(who)
//      Standby  sound 0xAF; unset(who, e, i); join(who, e, i); stats(who)
//      Give     sound 0x7E; move(giver, e, i, receiver); stats(giver); stats(receiver)
//      Trade    sound 0x7E; move(giver, e, i, receiver);
//               move(receiver, e2, i2, giver); stats(giver); stats(receiver)
//    Give or Trade is the game's own rule (The Broken Seal 0x080AE778, The
//    Lost Age 0x0810498C: (giver's place, receiver's place) in the menu
//    workspace's party, nonzero = Give), run in field_use's stand-in
//    workspace. The Broken Seal trades with the receiver's first Djinni; The
//    Lost Age with the one the hand is on (2026-12-10-drag.md).
//    A Djinni is ready (not recovering) by the game's own test (0x0807A1F8 /
//    0x080B0BB8): not on the party's Djinn list (0x0200024C, entries of four
//    bytes from +8: element, index, -, timer), or there with a timer at or
//    below 0 and not -2.
//  - The preview: the same calls without the sound, then all of EWRAM and
//    IWRAM put back as they were, as the game's own "Is this OK?" preview
//    tries the change on the record and copies the record back.
//
// A ROM whose routines' first bytes differ from USA's (the signature check,
// as field_use's) keeps today's menu walk (member_use.h, pregame_panel.h).

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <span>
#include <vector>

#include "field_use.h"
#include "gba_bus.h"
#include "member_use.h"
#include "radial_psynergy.h"
#include "random_weapons.h"
#include "runtime.h"
#include "runtime_bus_bridge.h"
#include "save_editor.h"

namespace gsr::direct_use {

namespace rp = radial_psynergy;
namespace fu = field_use;

// Per game, measured in the USA ROMs: the Djinn screen's calls (the veneers
// its executor calls), the Give rule and the Djinn list's count word.
struct DjinnGame {
    std::uint32_t set, unset, leave, join, move, stats;
    std::uint32_t give_rule;       // (giver place, receiver place) with the workspace: nonzero = Give
    std::uint32_t list_count;      // u32: entries on the party's Djinn list
    bool trade_any;                // The Lost Age: the receiver's Djinni is chosen; The Broken Seal: their first
    std::span<const fu::Signature> signatures;
};

constexpr std::uint32_t kDjinnList = 0x0200024Cu, kListEntries = 8u;   // both games
constexpr std::uint32_t kOwned = 0xF8u, kSet = 0x108u, kOwnedCount = 0x118u, kSetCount = 0x11Cu;
constexpr std::uint32_t kClass = 0x129u, kMaxHp = 0x34u, kMaxPp = 0x36u, kHp = 0x38u, kPp = 0x3Au;
constexpr std::uint32_t kAttack = 0x3Cu, kDefense = 0x3Eu, kAgility = 0x40u, kLuck = 0x42u;
constexpr unsigned kDjinnPerElement = 20u;
constexpr unsigned kSetSound = 0x8Bu, kStandbySound = 0xAFu, kMoveSound = 0x7Eu;
// A request waits at most this many frames for the frame hook (it runs the
// next frame; a chosen bound, as member_use's).
constexpr std::uint64_t kRequestLife = 3u;

inline const DjinnGame* djinn_game = nullptr;
inline bool djinn_checked = false, djinn_usable = false;
inline void install(const DjinnGame& g) { djinn_game = &g; djinn_checked = false; }

// Items and heals: field_use is installed and matched (USA, or a romhack the
// fork measured and installs it for).
inline bool items_ready(gba::GbaBus& b) { return fu::ready(b); }
// Djinn: field_use too (the workspace, the sound), and the Djinn calls match.
inline bool djinn_ready(gba::GbaBus& b) {
    if (!djinn_game || !items_ready(b)) return false;
    if (!djinn_checked && b.rom_ptr()) {
        djinn_checked = true;
        djinn_usable = std::all_of(djinn_game->signatures.begin(), djinn_game->signatures.end(),
                                   [&](const fu::Signature& s) {
                                       return b.read32(s.address) == s.first_words[0] &&
                                              b.read32(s.address + 4u) == s.first_words[1];
                                   });
        if (!djinn_usable) std::fprintf(stderr, "[direct] not the USA ROM's Djinn code; Djinn by the menu\n");
    }
    return djinn_usable;
}

// --- what the page asks ------------------------------------------------------
enum class Op : std::uint8_t { None, Item, Heal, Cast, Set, Standby, Give, Trade };
inline const char* op_name(Op op) {
    switch (op) {
    case Op::Item: return "item";
    case Op::Heal: return "heal";
    case Op::Cast: return "cast";
    case Op::Set: return "Set";
    case Op::Standby: return "Standby";
    case Op::Give: return "Give";
    case Op::Trade: return "Trade";
    default: return "none";
    }
}

struct Request {
    Op op = Op::None;
    int hero = -1;                        // the page's member: user, caster or giver
    int slot = -1;                        // Item: the record's slot
    int id = -1;                          // the item or ability as the page showed it
    int target = -1;                      // a hero, or fu::kAllTargets
    int element = -1, index = -1;         // the Djinni
    int receiver = -1, element2 = -1, index2 = -1;   // Give and Trade
    std::uint64_t frame = 0;              // panel_touch::frame_now() when asked
};

// Why nothing was done: field_use's Reason (2, 4, 7, the game's), or ours.
enum Why : int {
    kDone = 0,
    kWait = 100,       // the player could not walk around
    kStale,            // waited too long
    kNoPp,             // the caster's PP is below the cost
    kGone,             // the item, the ability or the Djinni is not where the page saw it
    kNoUse,            // the game has no Use for it outside battle
    kRecovering,       // the Djinni is recovering
    kNotMember,        // the target or receiver is not in the party
    kNoCode,           // the routines are not this ROM's
    kTradePick,        // Trade: the receiver's Djinni is still to be chosen
    kFailed,           // a routine did not return
};

struct Result {
    bool fresh = false;      // not yet taken by the page
    Request asked;
    bool ok = false;
    int why = kDone;
    int hp = 0, pp = 0;      // the one target's gain
    bool revived = false;
    std::uint64_t frame = 0;
};

// One member's numbers before and after, for the Djinn preview.
constexpr int kAbilityChanges = 4;
struct Stats {
    int hero = -1, job = -1;
    int max_hp = 0, max_pp = 0, attack = 0, defense = 0, agility = 0, luck = 0;
};
struct Change {
    Stats before, after;
    std::array<int, kAbilityChanges> gained{{-1, -1, -1, -1}}, lost{{-1, -1, -1, -1}};
};
struct Preview {
    bool ready = false;      // computed for `asked`
    Request asked;           // Give and Trade come back as the game's rule chose
    int why = kDone;         // kDone: this is what Confirm does
    std::array<Change, 2> member{};
    int members = 0;
};

struct State {
    Request pending, preview_asked;
    Result result;
    Preview preview;
};
inline State& state() { static State s; return s; }

inline void ask(const Request& r) { state().pending = r; }
inline void ask_preview(const Request& r) {
    state().preview_asked = r;
    state().preview.ready = false;
}
inline bool take_result(Result* out) {
    Result& r = state().result;
    if (!r.fresh) return false;
    r.fresh = false;
    *out = r;
    return true;
}

// --- reading -------------------------------------------------------------
inline std::uint32_t record(unsigned hero) { return rp::record(hero); }
inline bool in_party(gba::GbaBus& b, int hero) {
    const std::vector<unsigned> p = rp::party(b);
    return hero >= 0 && std::find(p.begin(), p.end(), unsigned(hero)) != p.end();
}
inline bool owns(gba::GbaBus& b, unsigned hero, unsigned e, unsigned i) {
    return e < 4u && i < kDjinnPerElement && ((b.read32(record(hero) + kOwned + e * 4u) >> i) & 1u);
}
inline bool is_set(gba::GbaBus& b, unsigned hero, unsigned e, unsigned i) {
    return e < 4u && i < kDjinnPerElement && ((b.read32(record(hero) + kSet + e * 4u) >> i) & 1u);
}
// The game's test for a Djinni not set (above): on the list with a timer
// above 0, or -2, is recovering.
inline bool recovering(gba::GbaBus& b, unsigned e, unsigned i) {
    if (!djinn_game) return false;
    const std::uint32_t n = std::min<std::uint32_t>(b.read32(djinn_game->list_count), 0x48u);
    for (std::uint32_t k = 0; k < n; ++k) {
        const std::uint32_t at = kDjinnList + kListEntries + k * 4u;
        if (b.read8(at) != e || b.read8(at + 1u) != i) continue;
        const auto timer = static_cast<std::int8_t>(b.read8(at + 3u));
        return timer > 0 || timer == -2;
    }
    return false;
}
// The receiver's first Djinni (element order, then index), as The Broken
// Seal's Djinn screen trades with.
inline bool first_djinni(gba::GbaBus& b, unsigned hero, int* e, int* i) {
    for (unsigned el = 0; el < 4u; ++el)
        for (unsigned k = 0; k < kDjinnPerElement; ++k)
            if (owns(b, hero, el, k)) { *e = int(el); *i = int(k); return true; }
    return false;
}

inline Stats stats_of(gba::GbaBus& b, unsigned hero) {
    const std::uint32_t r = record(hero);
    Stats s;
    s.hero = int(hero);
    s.job = b.read8(r + kClass);
    s.max_hp = b.read16(r + kMaxHp);
    s.max_pp = b.read16(r + kMaxPp);
    s.attack = b.read16(r + kAttack);
    s.defense = b.read16(r + kDefense);
    s.agility = b.read16(r + kAgility);
    s.luck = b.read8(r + kLuck);
    return s;
}
inline std::array<unsigned, rp::kAbilitySlots> abilities_of(gba::GbaBus& b, unsigned hero) {
    std::array<unsigned, rp::kAbilitySlots> a{};
    for (unsigned k = 0; k < rp::kAbilitySlots; ++k)
        a[k] = b.read16(record(hero) + rp::kAbilities + k * 4u) & rp::kIdMask;
    return a;
}
inline void ability_changes(const std::array<unsigned, rp::kAbilitySlots>& before,
                            const std::array<unsigned, rp::kAbilitySlots>& after, Change* c) {
    int g = 0, l = 0;
    for (const unsigned id : after)
        if (id && g < kAbilityChanges && std::find(before.begin(), before.end(), id) == before.end())
            c->gained[std::size_t(g++)] = int(id);
    for (const unsigned id : before)
        if (id && l < kAbilityChanges && std::find(after.begin(), after.end(), id) == after.end())
            c->lost[std::size_t(l++)] = int(id);
}

// --- the calls -------------------------------------------------------------
inline bool call(std::uint32_t pc, std::uint32_t r0 = 0, std::uint32_t r1 = 0, std::uint32_t r2 = 0,
                 std::uint32_t r3 = 0) {
    std::uint32_t ignored = 0;
    const bool ran = gbarecomp::guest_call(pc | 1u, r0, r1, r2, r3, &ignored);
    if (!ran) std::fprintf(stderr, "[direct] 0x%08X(%u, %u, %u, %u) did not return\n", pc, r0, r1, r2, r3);
    return ran;
}
inline void sound(unsigned id) { call(fu::game->sound, id); }

// Runs `act` and then puts all of EWRAM and IWRAM back as they were: the
// preview, and the Give rule's workspace, leave nothing behind.
template <class Act>
void trial(gba::GbaBus& b, Act act) {
    static std::vector<std::uint8_t> ewram(0x40000u), iwram(0x8000u);
    std::memcpy(ewram.data(), b.ewram_ptr(), ewram.size());
    std::memcpy(iwram.data(), b.iwram_ptr(), iwram.size());
    act();
    std::memcpy(b.ewram_ptr(), ewram.data(), ewram.size());
    std::memcpy(b.iwram_ptr(), iwram.data(), iwram.size());
}

// The game's rule for a drag of one member's Djinni onto another's: Give
// (true) or Trade.
inline bool gives(gba::GbaBus& b, unsigned giver, unsigned receiver) {
    const std::vector<unsigned> party = rp::party(b);
    const auto place = [&](unsigned h) { return unsigned(std::find(party.begin(), party.end(), h) - party.begin()); };
    bool give = false;
    trial(b, [&] {
        const fu::Outcome o = fu::with_workspace(b, party, djinn_game->give_rule, place(giver), place(receiver), 0, 0);
        give = o.ran && o.value != 0u;
    });
    return give;
}

// The Djinn screen's calls for `r` (above), without the sound.
inline bool djinn_calls(const Request& r) {
    const DjinnGame& g = *djinn_game;
    const auto who = std::uint32_t(r.hero), e = std::uint32_t(r.element), i = std::uint32_t(r.index);
    switch (r.op) {
    case Op::Set: return call(g.set, who, e, i) && call(g.leave, who, e, i) && call(g.stats, who);
    case Op::Standby: return call(g.unset, who, e, i) && call(g.join, who, e, i) && call(g.stats, who);
    case Op::Give:
        return call(g.move, who, e, i, std::uint32_t(r.receiver)) && call(g.stats, who) &&
               call(g.stats, std::uint32_t(r.receiver));
    case Op::Trade:
        return call(g.move, who, e, i, std::uint32_t(r.receiver)) &&
               call(g.move, std::uint32_t(r.receiver), std::uint32_t(r.element2), std::uint32_t(r.index2), who) &&
               call(g.stats, who) && call(g.stats, std::uint32_t(r.receiver));
    default: return false;
    }
}

// What the game would let happen to `r` now (Set or Standby by the Djinni's
// state; Give or Trade by the rule, and the Broken Seal's Trade partner),
// kDone, or why not. `r` comes back as the game would do it.
inline int check_djinn(gba::GbaBus& b, Request* r) {
    if (!djinn_ready(b)) return kNoCode;
    if (!in_party(b, r->hero)) return kNotMember;
    const auto who = unsigned(r->hero), e = unsigned(r->element), i = unsigned(r->index);
    if (!owns(b, who, e, i)) return kGone;
    const bool set = is_set(b, who, e, i);
    if (!set && recovering(b, e, i)) return kRecovering;
    if (r->op == Op::Set || r->op == Op::Standby) {
        r->op = set ? Op::Standby : Op::Set;
        return kDone;
    }
    if (r->op != Op::Give && r->op != Op::Trade) return kGone;
    if (!in_party(b, r->receiver) || r->receiver == r->hero) return kNotMember;
    const auto to = unsigned(r->receiver);
    if (!djinn_game->trade_any) {
        // The Broken Seal: one option per member, the game's: Give where its
        // rule allows it, else Trade with the receiver's first Djinni.
        if (gives(b, who, to)) {
            r->op = Op::Give;
            r->element2 = r->index2 = -1;
            return kDone;
        }
        r->op = Op::Trade;
        if (!first_djinni(b, to, &r->element2, &r->index2)) return kGone;
        if (!is_set(b, to, unsigned(r->element2), unsigned(r->index2)) &&
            recovering(b, unsigned(r->element2), unsigned(r->index2)))
            return kRecovering;
        return kDone;
    }
    // The Lost Age: the hand chooses. On one of the receiver's Djinn it is a
    // Trade with that one, whatever the rule; on the receiver's head, Give
    // where the rule allows it (measured: 3/2 allows Give, the hand on a
    // Djinni still trades), else the page asks which to trade for.
    if (r->op != Op::Trade || r->element2 < 0) {
        if (gives(b, who, to)) {
            r->op = Op::Give;
            r->element2 = r->index2 = -1;
            return kDone;
        }
        r->op = Op::Trade;
        r->element2 = r->index2 = -1;
        return kTradePick;
    }
    if (!owns(b, to, unsigned(r->element2), unsigned(r->index2))) return kGone;
    // A recovering partner: not measured in the game's menu, so not offered.
    if (!is_set(b, to, unsigned(r->element2), unsigned(r->index2)) &&
        recovering(b, unsigned(r->element2), unsigned(r->index2)))
        return kRecovering;
    return kDone;
}

// --- the frame hook ----------------------------------------------------------
inline std::uint64_t now_frame() {
    const gba::GbaPpu* ppu = gbarecomp::active_ppu();
    return ppu ? ppu->frame_count() : 0;
}

inline void finish(const Request& r, bool ok, int why, int hp = 0, int pp = 0, bool revived = false) {
    Result& out = state().result;
    out = Result{true, r, ok, why, hp, pp, revived, now_frame()};
    std::fprintf(stderr, "[direct] %s hero %d id %d target %d djinni %d/%d receiver %d (%d/%d): %s (why %d",
                 op_name(r.op), r.hero, r.id, r.target, r.element, r.index, r.receiver, r.element2, r.index2,
                 ok ? "done" : "not done", why);
    if (hp || pp || revived) std::fprintf(stderr, ", hp %+d pp %+d%s", hp, pp, revived ? ", revived" : "");
    std::fprintf(stderr, ") at frame %llu\n", static_cast<unsigned long long>(out.frame));
}

// Items and heals through field_use, reporting the one target's gain.
template <class Act>
void run_field_use(gba::GbaBus& b, const Request& r, Act act) {
    const bool all = r.target == int(fu::kAllTargets);
    const std::uint32_t t = all ? 0u : record(unsigned(r.target));
    const int hp = all ? 0 : b.read16(t + kHp), pp = all ? 0 : b.read16(t + kPp);
    const fu::Outcome o = act();
    if (!o.ran) return finish(r, false, kFailed);
    if (!o.did) return finish(r, false, int(o.reason));
    const int hp_gain = all ? 0 : b.read16(t + kHp) - hp, pp_gain = all ? 0 : b.read16(t + kPp) - pp;
    finish(r, true, kDone, hp_gain, pp_gain, !all && hp == 0 && hp_gain > 0);
}

inline void run(gba::GbaBus& b, Request r) {
    const std::vector<unsigned> party = rp::party(b);
    const auto member = [&](int h) { return h >= 0 && std::find(party.begin(), party.end(), unsigned(h)) != party.end(); };
    if (!member(r.hero)) return finish(r, false, kNotMember);
    const auto who = unsigned(r.hero);
    switch (r.op) {
    case Op::Item: {
        if (!items_ready(b)) return finish(r, false, kNoCode);
        const std::uint16_t word = r.slot >= 0 && r.slot < int(random_weapons::kItemSlots)
                                       ? b.read16(record(who) + random_weapons::kItems + unsigned(r.slot) * 2u)
                                       : std::uint16_t(0);
        if ((word & random_weapons::kItemMask) != unsigned(r.id)) return finish(r, false, kGone);
        const unsigned ability = fu::item_use(b, unsigned(r.id));
        if (!ability || !member_use::sites_read() || !member_use::item_usable(b, member_use::sites(), who, word))
            return finish(r, false, kNoUse);
        if (fu::whole_party(b, ability)) r.target = int(fu::kAllTargets);
        else if (!member(r.target)) return finish(r, false, kNotMember);
        return run_field_use(b, r, [&] {
            const fu::Outcome o = fu::use(b, party, unsigned(r.slot), who, unsigned(r.target), ability);
            // The Items menu then refreshes the user's and the target's stats
            // (TBS 0x080A3322, TLA 0x080FA34E). A whole-party item leaves the
            // menu's target byte at 0, so hero 0 is refreshed (measured: TLA
            // Mist Potion; a no-op unless that record's stats are stale).
            if (o.did) {
                call(fu::game->refresh, who);
                call(fu::game->refresh, r.target == int(fu::kAllTargets) ? 0u : unsigned(r.target));
            }
            return o;
        });
    }
    case Op::Heal: {
        if (!items_ready(b)) return finish(r, false, kNoCode);
        const auto id = unsigned(r.id);
        if (!fu::field_heal(b, id) || !rp::knows(b, who, id)) return finish(r, false, kGone);
        // A downed caster casts too: the Psynergy menu lets them (measured,
        // TLA: Felix at 0 HP cures Jenna); only PP limits.
        if (b.read16(record(who) + kPp) < fu::cost(b, id)) return finish(r, false, kNoPp);
        if (fu::whole_party(b, id)) r.target = int(fu::kAllTargets);
        else if (!member(r.target)) return finish(r, false, kNotMember);
        return run_field_use(b, r, [&] {
            const fu::Outcome o = fu::cast(b, party, id, who, unsigned(r.target));
            // The Psynergy menu refreshes the caster after a cast that did
            // nothing too (TBS 0x080A5EE4, TLA 0x080FCE20); fu::cast does it only after one
            // that did.
            if (o.ran && !o.did) call(fu::game->refresh, who);
            return o;
        });
    }
    case Op::Cast: {
        const auto id = unsigned(r.id);
        if (!rp::field_psynergy(b, id) || !rp::knows(b, who, id)) return finish(r, false, kGone);
        if (b.read16(record(who) + kPp) < fu::cost(b, id)) return finish(r, false, kNoPp);
        // Cast at the field poll, as L/R cast (radial_psynergy.h on_entry).
        rp::request_external_word((id & rp::kWordId) | (who << 10));
        return finish(r, true, kDone);
    }
    case Op::Set: case Op::Standby: case Op::Give: case Op::Trade: {
        const Request asked = r;
        const int why = check_djinn(b, &r);
        if (why != kDone) return finish(r, false, why);
        // Only what the page showed: a Djinni set or stood by meanwhile, or
        // Give turned Trade, makes its preview old.
        if (r.op != asked.op || r.element2 != asked.element2 || r.index2 != asked.index2)
            return finish(r, false, kGone);
        sound(r.op == Op::Set ? kSetSound : r.op == Op::Standby ? kStandbySound : kMoveSound);
        return finish(r, djinn_calls(r), kDone);
    }
    default: return;
    }
}

inline void preview(gba::GbaBus& b, Request r) {
    Preview& p = state().preview;
    p = Preview{};
    p.why = check_djinn(b, &r);
    p.asked = r;
    p.ready = true;
    if (p.why != kDone) return;
    p.members = (r.op == Op::Give || r.op == Op::Trade) ? 2 : 1;
    const unsigned heroes[2] = {unsigned(r.hero), unsigned(std::max(0, r.receiver))};
    std::array<std::array<unsigned, rp::kAbilitySlots>, 2> before{};
    for (int k = 0; k < p.members; ++k) {
        p.member[std::size_t(k)].before = stats_of(b, heroes[k]);
        before[std::size_t(k)] = abilities_of(b, heroes[k]);
    }
    bool ran = false;
    trial(b, [&] {
        ran = djinn_calls(r);
        for (int k = 0; k < p.members; ++k) {
            Change& c = p.member[std::size_t(k)];
            c.after = stats_of(b, heroes[k]);
            ability_changes(before[std::size_t(k)], abilities_of(b, heroes[k]), &c);
        }
    });
    if (!ran) p.why = kFailed;
    std::fprintf(stderr, "[direct] preview %s hero %d djinni %d/%d receiver %d (%d/%d): class %d -> %d%s\n",
                 op_name(r.op), r.hero, r.element, r.index, r.receiver, r.element2, r.index2,
                 p.member[0].before.job, p.member[0].after.job, ran ? "" : ", a call did not return");
}

// The page's member may act now: the field poll is fresh and pregame_panel's
// test of the player's control passed this frame (member_use::walk_ready).
inline bool field_free() { return rp::game && rp::field_ready() && member_use::walk_ready(); }

// Research (tests only): GSR_GIVE_DJINNI_AT=<frame>:<hero>:<element>:<index>[,...]
// hands that Djinni over at that frame through the save editor's GiveDjinni
// (the game's own give, join and stats), so a test state can hold Djinn on
// two members for a Trade.
inline void research_give(std::uint64_t now) {
    struct Give { std::uint64_t frame; unsigned hero, e, i; };
    static const std::vector<Give> gives = [] {
        std::vector<Give> v;
        const char* c = std::getenv("GSR_GIVE_DJINNI_AT");
        while (c && *c) {
            unsigned long long f = 0;
            unsigned h = 0, e = 0, i = 0;
            int n = 0;
            if (std::sscanf(c, "%llu:%u:%u:%u%n", &f, &h, &e, &i, &n) != 4) break;
            v.push_back(Give{f, h, e, i});
            c += n;
            if (*c == ',') ++c;
        }
        return v;
    }();
    for (const Give& g : gives) {
        if (g.frame != now) continue;
        std::lock_guard<std::mutex> hold(save_editor::state.lock);
        save_editor::state.requests.push_back(
            save_editor::Request{save_editor::Op::GiveDjinni, g.hero, g.e * 32u + g.i});
        std::fprintf(stderr, "[direct] research: Djinni %u/%u to hero %u at frame %llu\n", g.e, g.i, g.hero,
                     static_cast<unsigned long long>(now));
    }
}

// Each game's frame hook, after companion_screen::frame().
inline void frame() {
    State& s = state();
    research_give(now_frame());
    if (s.pending.op == Op::None && s.preview_asked.op == Op::None) return;
    gba::GbaBus* bus = gbarecomp::active_bus();
    if (!bus || !bus->rom_ptr() || !rp::game) return;
    const std::uint64_t now = now_frame();
    if (s.preview_asked.op != Op::None) {
        const Request r = s.preview_asked;
        s.preview_asked = Request{};
        if (!field_free()) { s.preview = Preview{true, r, kWait, {}, 0}; }
        else preview(*bus, r);
    }
    if (s.pending.op != Op::None) {
        const Request r = s.pending;
        s.pending = Request{};
        if (now < r.frame || now - r.frame > kRequestLife) return finish(r, false, kStale);
        if (!field_free()) return finish(r, false, kWait);
        run(*bus, r);
    }
}

}  // namespace gsr::direct_use
