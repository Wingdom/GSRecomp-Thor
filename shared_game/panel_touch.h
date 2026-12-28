#pragma once

// Touch on the bottom screen, from the Thor's panel to the game. One copy for
// both games.
//
// This is the foundation the project's "full bottom-screen touch" is built
// on, one step at a time across sessions, so the layers are kept apart and
// each one says what it is for. thor/notes/2026-12-02-panel-touch.md is the
// design and the how-to for adding the next interaction; read it first.
//
//   1. RAW EVENTS. ThorPanel (Java, display 1) hands every touch to
//      nativeTouch(action, x, y) on the UI thread, in PANEL pixels -- the
//      composed snapshot's own coordinates, the same ones compose_*() draw
//      in, already mapped back through the ImageView's scaling. A touch on
//      the screen outside the picture arrives as (-1, -1). push() queues it
//      under a mutex; nothing else runs on the UI thread.
//   2. GESTURES. pump(), once per presented frame on the emulation thread
//      (each game's publish_from_bus calls it first), drains the queue and
//      recognises taps: down then up within kTapMs and kTapSlop panel px.
//      A tap waits at most kTapFreshMs to be taken; an untaken tap is
//      dropped, so a touch on a screen with no touch action never fires
//      later on one that has one. A touch that moved further than kTapSlop
//      is a DRAG instead: while the finger is down dragging() reports it
//      (the panel draws what is dragged under the finger), and on release
//      it becomes a Drop, taken and forgotten exactly as a tap is. A touch
//      that never moved that far is a tap or nothing, as before drags.
//   3. ACTIONS. The screen that owns the bottom panel decides what a tap
//      means, because only it knows what it drew where: pregame_panel.h's
//      title turns any tap into START, its title menu walks the cursor
//      to the tapped option and presses A, and New Game's name entry walks
//      the game's keyboard cursor the same way. An action that drives the game does it
//      by pressing the game's OWN buttons through press(): the game handles
//      them exactly as if the player had pressed them. No game state is
//      written and no game code is called.
//   4. THE BUTTONS. apply() is a keyinput filter, chained into each game's
//      RunOptions::keyinput_filter by install(). The run loop passes every
//      host input pump through that chain before the guest sees KEYINPUT and
//      before the input recorder logs it, so a synthesised press is
//      indistinguishable from a physical one to the game, to F12's capture
//      and to an input replay. It is applied before the host menus in the
//      chain, so a host menu that swallows keys (the Quality of Life page,
//      the cheat menu) swallows a touch's keys too. Only a page of ours that
//      takes the controller (6. below) comes before it.

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <mutex>
#include <vector>

#include "gba_ppu.h"
#include "runtime.h"
#include "runtime_bus_bridge.h"   // gbarecomp::active_ppu

namespace gsr::panel_touch {

// MotionEvent's masked actions, as Java sends them.
inline constexpr int kDown = 0, kUp = 1, kMove = 2, kCancel = 3;

// GBA KEYINPUT bits (pressed = 0 in the register; these are the masks).
inline constexpr std::uint16_t kA = 1u << 0, kB = 1u << 1, kSelect = 1u << 2,
                               kStart = 1u << 3, kRight = 1u << 4, kLeft = 1u << 5,
                               kUpKey = 1u << 6, kDownKey = 1u << 7, kR = 1u << 8,
                               kL = 1u << 9;

// A tap: down and up within this long, without moving further than this
// (panel pixels; the panel is ~1024-1200 px across a 1240 px screen, so this
// is about a fingertip).
inline constexpr long long kTapMs = 600;
inline constexpr int kTapSlop = 48;
// An untaken tap is forgotten after this long.
inline constexpr long long kTapFreshMs = 250;
// How long a synthesised press is held, in guest frames. The games poll the
// pad once a frame and act on the press edge; six frames is what the
// scripted traces used and is well under any auto-repeat.
inline constexpr int kPressFrames = 6;

inline long long now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct Event {
    int action = kCancel;
    int x = -1, y = -1;     // panel pixels; -1 off the picture
    long long ms = 0;
};
struct Tap {
    int x = -1, y = -1;     // where the finger went DOWN, panel pixels
    long long ms = 0;       // when it lifted
};
// A drag released: where it went down and where it lifted (-1, -1 off the
// picture), panel pixels.
struct Drop {
    int x0 = -1, y0 = -1, x = -1, y = -1;
    long long ms = 0;
};

struct State {
    std::mutex lock;                 // guards `queue` only
    std::vector<Event> queue;
    // Emulation thread only from here.
    bool down = false;
    Event first;                     // the down that started this touch
    bool moved_far = false;
    int last_x = -1, last_y = -1;    // the finger now, last point on the picture
    std::vector<Tap> taps;
    std::vector<Drop> drops;
    std::uint16_t pressed = 0;       // synthesised buttons
    std::uint64_t from_frame = 0;    // frame_count() when the press was made
    std::uint64_t until_frame = 0;   // held while frame_count() < this
    unsigned long long taps_seen = 0, presses = 0;
};
inline State& state() { static State s; return s; }

// Touch on or off for the whole run: a revision whose fork addresses are not
// measured (thor_rom.h) runs with it off, so buttons drive the game and the
// panel still draws. Set once at install, read on any thread.
inline std::atomic<bool>& enabled() { static std::atomic<bool> on{true}; return on; }

// 1. Any thread (JNI's nativeTouch). Cheap: one lock, one push.
inline void push(int action, int x, int y) {
    if (!enabled()) return;
    State& s = state();
    std::lock_guard<std::mutex> held(s.lock);
    // Moves between two frames: only the last one matters.
    if (action == kMove && !s.queue.empty() && s.queue.back().action == kMove) {
        s.queue.back() = Event{action, x, y, now_ms()};
        return;
    }
    if (s.queue.size() > 256) s.queue.erase(s.queue.begin());   // never grows unbounded
    s.queue.push_back(Event{action, x, y, now_ms()});
}

inline std::uint64_t frame_now() {
    const gba::GbaPpu* ppu = gbarecomp::active_ppu();
    return ppu ? ppu->frame_count() : 0;
}

inline void press(std::uint16_t buttons, int frames = kPressFrames);

// The desktop has no bottom screen to touch.
// GSR_PANEL_TAP_AT=<frame>[@<x>:<y>][,...] pushes a tap at panel pixel (x, y)
// -- the middle of a 1024x768 panel when no point is given -- when the guest
// reaches each frame, so the whole chain below the JNI call can be measured
// from a script.
inline void desktop_taps(std::uint64_t frame) {
#if !defined(__ANDROID__)
    struct At { std::uint64_t frame; int x, y; };
    static const std::vector<At> at = [] {
        std::vector<At> v;
        const char* e = std::getenv("GSR_PANEL_TAP_AT");
        for (const char* c = e; c && *c;) {
            char* end = nullptr;
            const unsigned long long f = std::strtoull(c, &end, 10);
            if (end == c) break;
            At a{f, 512, 384};
            if (*end == '@') {
                a.x = int(std::strtol(end + 1, &end, 10));
                if (*end == ':') a.y = int(std::strtol(end + 1, &end, 10));
            }
            v.push_back(a);
            c = *end == ',' ? end + 1 : end;
        }
        return v;
    }();
    // GSR_PANEL_PAD_AT=<frame>:<keys>[,...] (keys from A B S U D L R, E Select, l r shoulders) presses
    // those buttons through press(), the filter chain a real pad goes
    // through. GBARECOMP_INPUT_REPLAY writes KEYINPUT past that chain, so the
    // recomp's own screens that read keys in a filter (New Game's questions)
    // can only be driven by button from a script this way.
    struct Pad { std::uint64_t frame; std::uint16_t keys; };
    static const std::vector<Pad> pad = [] {
        std::vector<Pad> v;
        const char* e = std::getenv("GSR_PANEL_PAD_AT");
        for (const char* c = e; c && *c;) {
            char* end = nullptr;
            const unsigned long long f = std::strtoull(c, &end, 10);
            if (end == c || *end != ':') break;
            Pad p{f, 0};
            for (++end; *end && *end != ','; ++end) {
                switch (*end) {
                case 'A': p.keys |= kA; break;      case 'B': p.keys |= kB; break;
                case 'S': p.keys |= kStart; break;  case 'U': p.keys |= kUpKey; break;
                case 'D': p.keys |= kDownKey; break; case 'L': p.keys |= kLeft; break;
                case 'R': p.keys |= kRight; break;  case 'E': p.keys |= kSelect; break;
                case 'l': p.keys |= kL; break;      case 'r': p.keys |= kR; break;  default: break;
                }
            }
            v.push_back(p);
            c = *end == ',' ? end + 1 : end;
        }
        return v;
    }();
    static std::size_t next_pad = 0;
    while (next_pad < pad.size() && frame >= pad[next_pad].frame) {
        std::fprintf(stderr, "[touch] desktop pad 0x%03X at frame %llu\n", unsigned(pad[next_pad].keys),
                     static_cast<unsigned long long>(frame));
        press(pad[next_pad].keys);
        ++next_pad;
    }
    // GSR_PANEL_DRAG_AT=<frame>@<x0>:<y0>><x1>:<y1>[,...] pushes a drag:
    // down at (x0, y0) on that frame, a move a frame for kDragFrames frames
    // along the line, and up at (x1, y1) the frame after (panel pixels).
    struct DragAt { std::uint64_t frame; int x0, y0, x1, y1; };
    static const std::vector<DragAt> drags = [] {
        std::vector<DragAt> v;
        const char* e = std::getenv("GSR_PANEL_DRAG_AT");
        for (const char* c = e; c && *c;) {
            char* end = nullptr;
            DragAt d{std::strtoull(c, &end, 10), 0, 0, 0, 0};
            if (end == c || *end != '@') break;
            d.x0 = int(std::strtol(end + 1, &end, 10));
            if (*end != ':') break;
            d.y0 = int(std::strtol(end + 1, &end, 10));
            if (*end != '>') break;
            d.x1 = int(std::strtol(end + 1, &end, 10));
            if (*end != ':') break;
            d.y1 = int(std::strtol(end + 1, &end, 10));
            v.push_back(d);
            c = *end == ',' ? end + 1 : end;
        }
        return v;
    }();
    constexpr int kDragFrames = 12;
    for (const DragAt& d : drags) {
        if (frame < d.frame || frame > d.frame + kDragFrames + 1) continue;
        const int k = int(frame - d.frame);
        if (k == 0) {
            std::fprintf(stderr, "[touch] desktop drag at frame %llu, panel %d,%d -> %d,%d\n",
                         static_cast<unsigned long long>(frame), d.x0, d.y0, d.x1, d.y1);
            push(kDown, d.x0, d.y0);
        } else if (k <= kDragFrames) {
            push(kMove, d.x0 + (d.x1 - d.x0) * k / kDragFrames, d.y0 + (d.y1 - d.y0) * k / kDragFrames);
        } else {
            push(kUp, d.x1, d.y1);
        }
    }
    static std::size_t next = 0;
    while (next < at.size() && frame >= at[next].frame) {
        std::fprintf(stderr, "[touch] desktop tap at frame %llu, panel %d,%d\n",
                     static_cast<unsigned long long>(frame), at[next].x, at[next].y);
        push(kDown, at[next].x, at[next].y);
        push(kUp, at[next].x, at[next].y);
        ++next;
    }
#else
    (void)frame;
#endif
}

// 2. Emulation thread, once per presented frame, before anything asks for a
// tap. Drains the queue into gestures.
inline void pump() {
    State& s = state();
    desktop_taps(frame_now());
    std::vector<Event> events;
    {
        std::lock_guard<std::mutex> held(s.lock);
        events.swap(s.queue);
    }
    for (const Event& e : events) {
        switch (e.action) {
        case kDown:
            s.down = true;
            s.first = e;
            s.moved_far = false;
            s.last_x = e.x;
            s.last_y = e.y;
            break;
        case kMove:
            if (s.down && (std::abs(e.x - s.first.x) > kTapSlop ||
                           std::abs(e.y - s.first.y) > kTapSlop))
                s.moved_far = true;
            if (s.down && e.x >= 0 && e.y >= 0) {
                s.last_x = e.x;
                s.last_y = e.y;
            }
            break;
        case kUp:
            if (s.down && !s.moved_far && e.ms - s.first.ms <= kTapMs &&
                std::abs(e.x - s.first.x) <= kTapSlop &&
                std::abs(e.y - s.first.y) <= kTapSlop) {
                s.taps.push_back(Tap{s.first.x, s.first.y, e.ms});
                ++s.taps_seen;
            } else if (s.down && (s.moved_far || std::abs(e.x - s.first.x) > kTapSlop ||
                                  std::abs(e.y - s.first.y) > kTapSlop) &&
                       s.first.x >= 0 && s.first.y >= 0) {
                s.drops.push_back(Drop{s.first.x, s.first.y, e.x, e.y, e.ms});
            }
            s.down = false;
            break;
        default:
            s.down = false;
            break;
        }
    }
    const long long now = now_ms();
    s.taps.erase(std::remove_if(s.taps.begin(), s.taps.end(),
                                [&](const Tap& t) { return now - t.ms > kTapFreshMs; }),
                 s.taps.end());
    s.drops.erase(std::remove_if(s.drops.begin(), s.drops.end(),
                                 [&](const Drop& d) { return now - d.ms > kTapFreshMs; }),
                  s.drops.end());
}

// 3. The oldest waiting tap, if any. Taking it removes it.
inline bool take_tap(Tap* out) {
    State& s = state();
    if (s.taps.empty()) return false;
    if (out) *out = s.taps.front();
    s.taps.erase(s.taps.begin());
    return true;
}
// Every screen drops what it does not take, drags included: a drag no screen
// took is forgotten like a tap.
inline void drop_taps() {
    state().taps.clear();
    state().drops.clear();
}
// The oldest waiting drop, if any. Taking it removes it.
inline bool take_drop(Drop* out) {
    State& s = state();
    if (s.drops.empty()) return false;
    if (out) *out = s.drops.front();
    s.drops.erase(s.drops.begin());
    return true;
}
// A drag under way: the finger is down and has moved further than a tap's
// slop. (x0, y0) where it went down, (x, y) where it is now (its last point
// on the picture). False otherwise.
inline bool dragging(int* x0, int* y0, int* x, int* y) {
    const State& s = state();
    if (!s.down || !s.moved_far || s.first.x < 0 || s.first.y < 0) return false;
    *x0 = s.first.x;
    *y0 = s.first.y;
    *x = s.last_x;
    *y = s.last_y;
    return true;
}

// Press the game's own buttons for `frames` guest frames, starting with the
// next input pump. A press already held is extended, not doubled.
inline void press(std::uint16_t buttons, int frames) {
    State& s = state();
#if !defined(__ANDROID__)
    // Every press touch makes, for tap = buttons checks: replay them as
    // GSR_PANEL_PAD_AT at the same frames and compare memory.
    std::fprintf(stderr, "[touch] press %llu:0x%03X\n",
                 static_cast<unsigned long long>(frame_now()), unsigned(buttons));
#endif
    s.pressed = buttons;
    s.from_frame = frame_now();
    s.until_frame = s.from_frame + std::uint64_t(std::max(1, frames));
    ++s.presses;
}

// A sequence of presses ("Right, Right, A") is made one press at a time by
// the screen that wants it: it waits for idle() before the next press, so
// every press is released for kReleaseFrames and the game sees a separate
// edge for each. pregame_panel.h's title menu re-reads the game's cursor
// before each step, so a press the game ignored is simply made again.
inline constexpr int kReleaseFrames = 2;
// A savestate load or a rewind sets the frame counter back. A press made
// after the frame it went back to belongs to the timeline left behind:
// forget it, or idle() would wait for the counter to catch up (minutes)
// and every tap would be refused as not ready.
inline void forget_rewound_press(State& s) {
    if (s.until_frame != 0 && frame_now() < s.from_frame) {
        s.pressed = 0;
        s.from_frame = s.until_frame = 0;
    }
}
inline bool idle() {
    State& s = state();
    forget_rewound_press(s);
    return frame_now() >= s.until_frame + std::uint64_t(kReleaseFrames);
}

// 4. The keyinput filter body. KEYINPUT is active low: a pressed button's bit
// is 0. Never releases a button the player is holding.
inline std::uint16_t apply(std::uint16_t keyinput) {
    State& s = state();
    if (s.pressed == 0) return keyinput;
    forget_rewound_press(s);
    if (frame_now() >= s.until_frame) {
        s.pressed = 0;
        return keyinput;
    }
    return std::uint16_t(keyinput & ~s.pressed);
}

// 5. R closes the game's map. The game's own R map (world map, both games)
// opens on R and closes only on A or B: R there does nothing (measured with
// R held 2 to 60 frames, desktop and Thor). With the map on the bottom screen
// and the field held on top, a second R seemed to close it, and the next A
// went to closing the map instead of opening the menu. So while the bottom
// screen shows the game's map, an R press reaches the game as B, the game's
// own close; B itself is untouched. That R then stays released until it is
// let go, so the field never sees it held. Applied LAST in the chain: a host
// menu that swallows R is never turned into a close.
struct MapClose {
    bool shown = false;              // the bottom screen shows the game's map (publish_from_bus)
    bool r_was_down = false;         // R in the last pump, after the other filters
    bool swallowing = false;         // the closing R, kept released until let go
    std::uint64_t b_from = 0, b_until = 0;   // B held while b_from <= frame < b_until
};
inline MapClose& map_close() { static MapClose m; return m; }
inline void set_map_shown(bool on) { map_close().shown = on; }

inline std::uint16_t close_map_with_r(std::uint16_t keyinput) {
    MapClose& m = map_close();
    const bool r = (keyinput & kR) == 0;
    const std::uint64_t f = frame_now();
    if (r && !m.r_was_down && m.shown) {
        m.swallowing = true;
        m.b_from = f;
        m.b_until = f + std::uint64_t(kPressFrames);
    }
    m.r_was_down = r;
    if (m.swallowing) {
        if (r) keyinput = std::uint16_t(keyinput | kR);
        else m.swallowing = false;
    }
    if (m.b_until != 0) {
        // Done, or a savestate load / rewind went back past the press.
        if (f < m.b_from || f >= m.b_until) m.b_from = m.b_until = 0;
        else keyinput = std::uint16_t(keyinput & ~kB);
    }
    return keyinput;
}

// 6. A page of ours takes the controller (party_items.h: the member page).
// While a page wants it, a press of the D-pad, A, B, L or R goes to the page,
// and the game sees that button released from its press to its release. A
// press the game already had stays the game's until let go; a press the page
// took stays the page's until let go, even if the page closes on it (B). So a
// press goes to the page or to the game, never both, and closing the page
// gives the buttons back. START and Select always reach the game. Applied
// FIRST in the chain: the presses a page's own actions make through press()
// (tap-to-use's walk) still reach the game, and every later filter sees only
// what the game gets. The settings pages on the bottom screen take their keys
// the same way, but in Java, before the game's input sees them
// (GameActivity -> GameOverlay.onKey); this page is drawn here, so its keys
// are taken here, from the same buttons the game reads (the player's binds).
// A page may want only some of them: the room map takes R and B and leaves
// the D-pad and A to the game, so the party walks with the map open; the
// party panel takes R alone where R opens the room map (party_items.h).
inline constexpr std::uint16_t kPageKeys = kA | kB | kRight | kLeft | kUpKey | kDownKey | kR | kL;
// A direction held this many pumps repeats, then every kRepeatEvery.
inline constexpr int kRepeatDelay = 18, kRepeatEvery = 5;
struct PageKeys {
    std::uint16_t wanted = 0;         // the buttons a page takes (set each frame)
    std::uint16_t held = 0;           // the pad's buttons at the last pump
    std::uint16_t owned = 0;          // held buttons that are the page's
    std::uint16_t presses = 0;        // the page's presses (and repeats) not yet taken
    std::array<int, 4> hold{};        // pumps each owned direction has been held
};
inline PageKeys& page_keys() { static PageKeys p; return p; }
inline void set_page_wants_keys(std::uint16_t keys) { page_keys().wanted = std::uint16_t(keys & kPageKeys); }
// Set each frame by a page drawn before the party panel's update (the battle
// menu, battle_menu.h): the party panel then leaves the keys it wants alone.
inline bool& page_keys_elsewhere() { static bool b = false; return b; }
// The page's presses since the last call, as KEYINPUT masks (kA, kR...).
inline std::uint16_t take_page_presses() {
    PageKeys& p = page_keys();
    const std::uint16_t out = p.presses;
    p.presses = 0;
    return out;
}
inline std::uint16_t take_page_keys(std::uint16_t keyinput) {
    PageKeys& p = page_keys();
    const std::uint16_t held = std::uint16_t(~keyinput & 0x3FFu);
    const std::uint16_t down = std::uint16_t(held & ~p.held);
    p.held = held;
    p.owned &= held;                                  // let go: the game's again
    if (p.wanted) {
        const std::uint16_t take = std::uint16_t(down & p.wanted);
        p.owned |= take;
        p.presses |= take;
#if !defined(__ANDROID__)
        if (take) std::fprintf(stderr, "[touch] page key 0x%03X at frame %llu\n", unsigned(take),
                               static_cast<unsigned long long>(frame_now()));
#endif
    }
    static constexpr std::uint16_t kDirs[4] = {kUpKey, kDownKey, kLeft, kRight};
    for (int i = 0; i < 4; ++i) {
        const std::uint16_t d = kDirs[i];
        if (!(p.owned & d) || !(p.wanted & d)) { p.hold[std::size_t(i)] = 0; continue; }
        const int n = ++p.hold[std::size_t(i)];
        if (n > kRepeatDelay && (n - kRepeatDelay) % kRepeatEvery == 0) p.presses |= d;
    }
    return std::uint16_t(keyinput | p.owned);
}

#if !defined(__ANDROID__)
// GSR_PANEL_KEY_AT=<frame>:<keys>[/<frames>][,...] (keys as GSR_PANEL_PAD_AT's)
// holds those buttons as the pad would, for kPressFrames frames or the
// given number, from that frame: BEFORE the page takes its keys, where
// GSR_PANEL_PAD_AT's presses (touch's own) come after. The desktop's way to
// press a real button at a page of ours from a script.
inline std::uint16_t desktop_held_keys(std::uint64_t frame) {
    struct Key { std::uint64_t frame; std::uint16_t keys; int frames; };
    static const std::vector<Key> keys = [] {
        std::vector<Key> v;
        const char* e = std::getenv("GSR_PANEL_KEY_AT");
        for (const char* c = e; c && *c;) {
            char* end = nullptr;
            const unsigned long long f = std::strtoull(c, &end, 10);
            if (end == c || *end != ':') break;
            Key k{f, 0, kPressFrames};
            for (++end; *end && *end != ',' && *end != '/'; ++end) {
                switch (*end) {
                case 'A': k.keys |= kA; break;      case 'B': k.keys |= kB; break;
                case 'S': k.keys |= kStart; break;  case 'U': k.keys |= kUpKey; break;
                case 'D': k.keys |= kDownKey; break; case 'L': k.keys |= kLeft; break;
                case 'R': k.keys |= kRight; break;  case 'E': k.keys |= kSelect; break;
                case 'l': k.keys |= kL; break;      case 'r': k.keys |= kR; break;  default: break;
                }
            }
            if (*end == '/') k.frames = std::max(1, int(std::strtol(end + 1, &end, 10)));
            v.push_back(k);
            c = *end == ',' ? end + 1 : end;
        }
        return v;
    }();
    std::uint16_t held = 0;
    for (const Key& k : keys)
        if (frame >= k.frame && frame < k.frame + std::uint64_t(k.frames)) held |= k.keys;
    return held;
}
#endif

// Chained into a game's RunOptions. Call AFTER every other installer that
// sets keyinput_filter, so this runs first and the rest see its keys.
inline std::uint16_t (*&next_filter())(std::uint16_t) {
    static std::uint16_t (*next)(std::uint16_t) = nullptr;
    return next;
}
inline std::uint16_t filter(std::uint16_t keyinput) {
#if !defined(__ANDROID__)
    keyinput = std::uint16_t(keyinput & ~desktop_held_keys(frame_now()));
#endif
    keyinput = take_page_keys(keyinput);
    keyinput = apply(keyinput);
    if (next_filter()) keyinput = next_filter()(keyinput);
    return close_map_with_r(keyinput);
}
inline void install(gbarecomp::RunOptions& options) {
    next_filter() = options.keyinput_filter;
    options.keyinput_filter = filter;
}

}  // namespace gsr::panel_touch
