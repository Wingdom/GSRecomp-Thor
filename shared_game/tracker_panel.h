// The Trackers page on the bottom screen (map_panel.h Content::Trackers):
// upstream's Djinn and treasure trackers (djinn_tracker.h, treasure_tracker.h)
// drawn into the panel instead of an ImGui page. Nothing is counted here:
// what is found, what is taken, where the party is and every name come from
// the trackers' own once-a-frame sample (trackers.h), the pictures from the
// Djinn tracker's decode of the player's ROM. Opened by a tap on the resting
// panel's Djinn gems or the menu's Trackers tile (party_items.h); DJINN |
// TREASURE tabs; Back closes it. Read-only: no button, no guest write.
// Idea from GBA-DUO's tracker pages; no code or assets taken.
#pragma once
#include "game_options.h"
#include "map_panel.h"
#include "trackers.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace gsr::tracker_panel {

inline bool available() { return djinn_tracker::game != nullptr || treasure_tracker::game != nullptr; }

// What the page keeps between frames: the tab, the Djinni tapped, the place
// chosen (an index into the game's place list; -1 follows the party) and the
// page of places (-1: the one with the chosen place).
struct State {
    int tab = 0;
    int picked = -1;
    int chosen = -1;
    int page = -1;
    std::vector<int> listed;       // the page's place rows -> the game's place index
    std::string logged;
};

// The panel's font draws ASCII; anything else is left out.
template <std::size_t N>
inline void put(std::array<char, N>& out, const std::string& in) {
    std::size_t n = 0;
    for (const char c : in) {
        if (n + 1 >= N) break;
        const auto b = static_cast<unsigned char>(c);
        if (b < 0x20u || b >= 0x80u) continue;
        out[n++] = c;
    }
    out[n] = '\0';
}

inline void read(State& st, map_panel::Trackers* out) {
    *out = map_panel::Trackers{};
    out->tab = st.tab;
#ifdef GBARECOMP_HAVE_IMGUI
    if (const djinn_tracker::Game* g = djinn_tracker::game;
        g != nullptr && g->per_element > 0 && g->per_element <= map_panel::kTrackerDjinn) {
        const djinn_tracker::Found f = djinn_tracker::found_now(*g);
        out->per_element = g->per_element;
        out->columns = std::max(1, g->columns);
        for (int e = 0; e < map_panel::kElements; ++e) out->have[std::size_t(e)] = f.have[std::size_t(e)];
        for (int i = 0; i < map_panel::kElements * g->per_element; ++i)
            out->shows[std::size_t(i)] = std::int8_t(f.shows[std::size_t(i)] / g->per_element);
        out->show_all = gbarecomp::game_option_get(djinn_tracker::kShowAllKey, 0) != 0;
        if (djinn_tracker::pictures_ready.load(std::memory_order_acquire)) {
            out->pictures = true;
            for (int e = 0; e < map_panel::kElements; ++e) {
                const djinn_tracker::Picture& from = djinn_tracker::pictures[std::size_t(e)];
                map_panel::TrackerPicture& to = out->picture[std::size_t(e)];
                to.width = std::min(from.width, map_panel::kTrackerPicture);
                to.height = std::min(from.height, map_panel::kTrackerPicture);
                for (int y = 0; y < to.height; ++y)
                    for (int x = 0; x < to.width; ++x)
                        to.pixels[std::size_t(y) * map_panel::kTrackerPicture + x] =
                            from.pixels[std::size_t(y) * from.width + x];
            }
        }
        if (st.picked >= map_panel::kElements * g->per_element) st.picked = -1;
        out->picked = st.picked;
        if (st.picked >= 0) {
            const int e = st.picked / g->per_element, i = st.picked % g->per_element;
            const bool have = (f.have[std::size_t(e)] >> i) & 1u;
            const std::string name = out->show_all || have
                ? tracker_text::name(g->djinn[f.shows[std::size_t(st.picked)]].name) + (have ? "" : " (NOT FOUND YET)")
                : std::string("UNFOUND DJINNI");
            put(out->picked_name, name + ":");
            // The slot is the spot, so its place is the spot's own (as upstream).
            put(out->picked_where, tracker_text::route(g->djinn[std::size_t(st.picked)].location));
        }
    }
    if (const treasure_tracker::Game* g = treasure_tracker::game; g != nullptr) {
        namespace tt = treasure_tracker;
        out->chests_only = gbarecomp::game_option_get(tt::kChestsOnlyKey, 0) != 0;
        const bool contents = gbarecomp::game_option_get(tt::kContentsKey, 0) != 0;
        const std::size_t places = g->places.size();
        std::vector<int> count(places, 0), done(places, 0);
        for (std::size_t i = 0; i < tt::all.size(); ++i) {
            const tt::Treasure& t = tt::all[i];
            if (t.place >= places || (out->chests_only && !tt::is_chest(t.sub))) continue;
            ++count[t.place];
            ++out->total;
            if (tt::is_taken(i)) { ++done[t.place]; ++out->total_done; }
        }
        // Only places with something to find, in the game's order.
        st.listed.clear();
        const int here = tt::current_place.load(std::memory_order_relaxed);
        for (std::size_t p = 0; p < places && st.listed.size() < std::size_t(map_panel::kTrackerPlaces); ++p) {
            if (!count[p]) continue;
            map_panel::TrackerPlace& row = out->place[st.listed.size()];
            put(row.name, tracker_text::name(g->places[p]));
            row.count = std::int16_t(count[p]);
            row.done = std::int16_t(done[p]);
            if (int(p) == here) out->here = int(st.listed.size());
            if (int(p) == st.chosen) out->chosen = int(st.listed.size());
            st.listed.push_back(int(p));
        }
        out->places = int(st.listed.size());
        if (st.chosen < 0) out->chosen = out->here;
        // The page the caller passes back is clamped by the composer too.
        const int per_page = map_panel::trackers_layout(map_panel::panel_width(), map_panel::panel_height(),
                                                        out->per_element, out->columns).per_page;
        out->page = st.page >= 0 ? st.page : out->chosen >= 0 ? out->chosen / std::max(1, per_page) : 0;
        if (out->chosen >= 0) {
            const int p = st.listed[std::size_t(out->chosen)];
            for (std::size_t i = 0; i < tt::all.size() && out->treasures < map_panel::kTrackerTreasures; ++i) {
                const tt::Treasure& t = tt::all[i];
                if (int(t.place) != p || (out->chests_only && !tt::is_chest(t.sub))) continue;
                std::string what = tt::container(*g, t.sub);
                if (contents) {
                    const unsigned value = tt::rewards[i].load(std::memory_order_relaxed);
                    const unsigned reward = value ? value : t.reward;
                    what += ": ";
                    what += (reward & tt::kCoins) ? tracker_text::coins(reward & ~tt::kCoins)
                                                  : std::string(tracker_text::reward_name(reward, tt::is_summon(t.sub)));
                }
                map_panel::TrackerTreasure& row = out->treasure[std::size_t(out->treasures++)];
                put(row.what, what);
                row.got = tt::is_taken(i);
            }
        }
    }
#endif
    // One line whenever what the page shows changes.
    char now[160];
    std::snprintf(now, sizeof(now), "tab %d djinn %d/%d picked %d | places %d here %d chosen %d page %d: %d treasures, %d/%d taken",
                  out->tab, [&] { int n = 0; for (int e = 0; e < map_panel::kElements; ++e) n += __builtin_popcount(out->have[std::size_t(e)]); return n; }(),
                  out->per_element < 0 ? -1 : map_panel::kElements * out->per_element, out->picked, out->places,
                  out->here, out->chosen, out->page, out->treasures, out->total_done, out->total);
    if (st.logged != now) {
        st.logged = now;
        std::fprintf(stderr, "[trackers] %s\n", now);
        GSR_PANEL_LOG("trackers %s", now);
    }
}

// A tap on the page, against what it last showed. False: Back, close it.
inline bool tap(State& st, const map_panel::Trackers& shown, int x, int y, int pw, int ph) {
    const map_panel::TrackersLayout t = map_panel::trackers_layout(pw, ph, shown.per_element, shown.columns);
    if (t.l.on_back(x, y)) return false;
    if (const int tab = t.tab_at(x, y); tab >= 0) {
        st.tab = tab;
        std::fprintf(stderr, "[trackers] tab %s\n", map_panel::kTrackerTabNames[tab]);
        return true;
    }
    if (shown.tab == 0) {
        const int slot = t.djinni_at(x, y, shown.per_element, shown.columns);
        if (slot >= 0) st.picked = slot == st.picked ? -1 : slot;
        std::fprintf(stderr, "[trackers] tap %d,%d: djinni %d\n", x, y, slot);
        return true;
    }
    const int pages = std::max(1, (shown.places + t.per_page - 1) / t.per_page);
    if (const int step = t.arrow_at(x, y); step != 0) {
        st.page = std::clamp(int(shown.page) + step, 0, pages - 1);
        std::fprintf(stderr, "[trackers] page %d of %d\n", st.page + 1, pages);
        return true;
    }
    const int row = t.place_at(x, y, std::clamp(int(shown.page), 0, pages - 1), shown.places);
    if (row >= 0 && std::size_t(row) < st.listed.size()) {
        st.chosen = st.listed[std::size_t(row)];
        st.page = std::clamp(int(shown.page), 0, pages - 1);
    }
    std::fprintf(stderr, "[trackers] tap %d,%d: place row %d\n", x, y, row);
    return true;
}

}  // namespace gsr::tracker_panel
