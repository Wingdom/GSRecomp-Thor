#pragma once

// The bottom-screen map panel, composed host-side.
//
// Step 1 of work/notes/2026-11-27-map-panel-design.md: prove the map
// extraction, palette conversion and viewport maths on the desktop, before
// any of it has to work on the Thor. Gated by GSR_MAP_PANEL (a directory);
// silent and zero-cost when unset.
//
// The point of the feature, and why it is worth doing at all: the flat world
// map is 512x384, but the console only ever shows a 256x192 window of it --
// the game scrolls by rewriting BG1's tile graphics, so video memory never
// holds more. A second screen can therefore show the WHOLE map at once,
// which the GBA physically cannot.
//
// Panel geometry: 512x384 at integer 2x is 1024x768, centred on the Thor's
// 1240x1080 bottom panel. Integer scale and nearest sampling only: this is
// pixel art and must not be filtered.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <system_error>
#if defined(__ANDROID__)
#include <android/log.h>
#define TLA_PANEL_LOG(...) __android_log_print(ANDROID_LOG_INFO, "GSR_THOR_PANEL", __VA_ARGS__)
#else
#define TLA_PANEL_LOG(...) ((void)0)
#endif
#include <string>
#include <vector>

#include "gba_bus.h"
#include "game_options.h"         // the PNG dump switch, game_options.ini
#include "tla_flat_map.h"
#include "runtime_bus_bridge.h"   // write_png

namespace tla_map_panel {

#if defined(__ANDROID__) && defined(TLA_MAP_PANEL_JNI)
inline void register_bridge();
#endif

// ---------------------------------------------------------------------------
// The optional PNG dump of what the panel is showing. It was reachable only
// through GSR_MAP_PANEL, and an Android app launched from the home screen can
// never be given an environment variable, so on the one device this feature
// exists for it could not be turned on at all. It is now also a switch on
// F1's Game page, persisted in game_options.ini like the rest of that page.
//
// GSR_MAP_PANEL keeps precedence and keeps its old meaning -- a directory,
// and setting it turns dumping on -- so a scripted desktop run is unaffected
// by whatever the menu last said. Without it, frames go to logs/, the house
// convention for everything else a session writes (F12 rewind, the VRAM
// traces), and the switch decides.
inline constexpr const char* kDumpOptionKey = "MapPanelFrames";
inline constexpr const char* kDumpSwitchLabel = "Save bottom panel frames";
inline constexpr const char* kDumpSwitchCaption =
    "Writes what the bottom screen is showing to a PNG in logs/, a few times "
    "a second. For looking into panel problems; it fills the folder quickly.";

struct Dump {
    std::string dir = "logs";
    bool env_locked = false;   // GSR_MAP_PANEL set: the menu cannot change it
    bool enabled = false;
};
inline Dump& dump() {
    static Dump d = [] {
        Dump out;
        const char* env = std::getenv("GSR_MAP_PANEL");
        if (env != nullptr && env[0] != '\0') {
            out.dir = env;
            out.env_locked = true;
            out.enabled = true;
        }
        return out;
    }();
    return d;
}
// The switch's current position. Ignored while GSR_MAP_PANEL is set.
inline void set_dump_enabled(bool on) {
    Dump& d = dump();
    if (!d.env_locked) d.enabled = on;
}

constexpr int kMapW = tla_flat_map::kWidth;    // 512
constexpr int kMapH = tla_flat_map::kHeight;   // 384
constexpr int kScale = 2;
constexpr int kPanelW = 1240, kPanelH = 1080;  // the Thor's bottom panel
constexpr int kViewW = 240, kViewH = 160;      // what the console shows

// BGR555 -> RGB888 exactly as the graphics card does it (tla_flat_map.h).
inline void unpack(std::uint16_t c, std::uint8_t* out) {
    auto to8 = [](unsigned v) {
        return std::uint8_t((v * 255u + 15u) / 31u);  // round(v * 255 / 31)
    };
    out[0] = to8(c & 31u);
    out[1] = to8((c >> 5) & 31u);
    out[2] = to8((c >> 10) & 31u);
}

// One map pixel. Row r holds 64 tiles of 64 bytes; see tla_flat_map.h.
inline std::uint8_t map_pixel(const std::uint8_t* rows, int x, int y) {
    return rows[std::size_t(y / 8) * tla_flat_map::kRowBytes
              + std::size_t(x / 8) * 64u
              + std::size_t(y % 8) * 8u + std::size_t(x % 8)];
}

inline unsigned reg(const std::uint8_t* io, unsigned at) {
    return unsigned(io[at]) | (unsigned(io[at + 1]) << 8);
}

// ---------------------------------------------------------------------------
// The party's position on the map, in map pixels, read from OAM.
//
// Measured 2026-11-28 (thor/notes/2026-11-27-layer-registers.md, "Shop and map
// screens"): on the map view the party marker is the PRIORITY-1 sprites and
// nothing else is ever at that priority there. 2026-11-29, on the map
// savestate: three of them, pixel bounding box x[103..127) y[74..97), BG1
// scroll (153, 135). The box's centre is map pixel (268, 220), five pixels
// from the centre of the 240x160 window the console is showing -- which is
// where the party has to be while the scroll is away from its clamps, and is
// the check that this reads the right sprites.
//
// Taking the box rather than one entry is deliberate: which OAM slot holds
// which piece of the marker is not measured, and the box's centre is stable
// whatever order the game assigns them in.
struct Marker {
    bool valid = false;
    int x = 0, y = 0;      // map pixels
};

inline Marker read_marker(const std::uint8_t* oam, const std::uint8_t* io) {
    // Sprite pixel size: attr0 bits 14..15 are the shape, attr1 bits 14..15
    // the size. Shape 3 is forbidden.
    static const int kW[3][4] = {{8, 16, 32, 64}, {16, 32, 32, 64}, {8, 8, 16, 32}};
    static const int kH[3][4] = {{8, 16, 32, 64}, {8, 8, 16, 32}, {16, 32, 32, 64}};
    Marker out;
    if (oam == nullptr || io == nullptr) return out;
    int x0 = 1 << 20, x1 = -(1 << 20), y0 = 1 << 20, y1 = -(1 << 20);
    for (unsigned i = 0; i < 128; ++i) {
        const std::uint8_t* e = oam + i * 8;
        const unsigned a0 = unsigned(e[0]) | (unsigned(e[1]) << 8);
        const unsigned a1 = unsigned(e[2]) | (unsigned(e[3]) << 8);
        const unsigned a2 = unsigned(e[4]) | (unsigned(e[5]) << 8);
        if (((a0 >> 8) & 3u) == 2u) continue;            // disabled
        if (((a2 >> 10) & 3u) != 1u) continue;           // not the marker
        const unsigned shape = (a0 >> 14) & 3u;
        if (shape == 3u) continue;                       // forbidden
        const int x = int(a1 & 0x1FFu), y = int(a0 & 0xFFu);
        // The game parks unused sprites off-screen rather than disabling
        // them, so an enabled entry says nothing: count only what lands on
        // the 240x160 screen (the engine's own OAM census does the same).
        if (x >= kViewW || y >= kViewH) continue;
        const int w = kW[shape][(a1 >> 14) & 3u], h = kH[shape][(a1 >> 14) & 3u];
        x0 = std::min(x0, x); x1 = std::max(x1, x + w);
        y0 = std::min(y0, y); y1 = std::max(y1, y + h);
    }
    if (x1 < x0 || y1 < y0) return out;
    // Map pixel (X, Y) shows at console (X - BG1HOFS, Y - BG1VOFS).
    out.x = (x0 + x1) / 2 + int(reg(io, 0x14) & 0x1FFu);
    out.y = (y0 + y1) / 2 + int(reg(io, 0x16) & 0x1FFu);
    out.valid = out.x >= 0 && out.y >= 0 && out.x < kMapW && out.y < kMapH;
    return out;
}


// ---------------------------------------------------------------------------
// TEMPORARY probe (GSR_POS_PROBE): find a live party position in RAM.
// Removed once the address is measured.
inline void probe_scan(const std::uint8_t* ewram, const std::uint8_t* iwram,
                       int mx, int my) {
    struct Region { const char* name; const std::uint8_t* p; std::size_t n; std::uint32_t base; };
    const Region regions[2] = {
        {"ewram", ewram, 0x40000u, 0x02000000u},
        {"iwram", iwram, 0x08000u, 0x03000000u},
    };
    std::fprintf(stderr, "[probe] marker map pixel %d,%d\n", mx, my);
    for (const Region& r : regions) {
        if (r.p == nullptr) continue;
        for (int k = 0; k <= 5; ++k) {
            for (int d = 2; d <= 4; d += 2) {
                for (std::size_t a = 0; a + 4 + std::size_t(d) <= r.n; a += 2) {
                    const unsigned vx = unsigned(r.p[a]) | (unsigned(r.p[a + 1]) << 8);
                    const unsigned vy = unsigned(r.p[a + d]) | (unsigned(r.p[a + d + 1]) << 8);
                    if (int(vx >> k) != mx || int(vy >> k) != my) continue;
                    std::fprintf(stderr, "[probe] %s+0x%05zx (0x%08x) k=%d d=%d  x=%u y=%u\n",
                                 r.name, a, unsigned(r.base + a), k, d, vx, vy);
                }
            }
        }
    }
    // The world-map state struct, for context: [0x03000020].
    if (iwram) {
        const std::uint32_t sp = std::uint32_t(iwram[0x20]) | (std::uint32_t(iwram[0x21]) << 8)
                               | (std::uint32_t(iwram[0x22]) << 16) | (std::uint32_t(iwram[0x23]) << 24);
        std::fprintf(stderr, "[probe] world state pointer = 0x%08x\n", sp);
    }
}

// TEMPORARY probe (GSR_POS_WATCH=<hex guest address>): dump a few halfwords
// there every 30 frames, so walking shows which ones move.
inline void probe_watch(const std::uint8_t* ewram, const std::uint8_t* iwram) {
    const char* env = std::getenv("GSR_POS_WATCH");
    if (env == nullptr || env[0] == '\0') return;
    static unsigned long long n = 0;
    if ((n++ % 30ull) != 0ull) return;
    const std::uint32_t at = std::uint32_t(std::strtoul(env, nullptr, 16));
    const std::uint8_t* p = nullptr;
    std::size_t avail = 0;
    if (at >= 0x02000000u && at < 0x02040000u) { p = ewram + (at - 0x02000000u); avail = 0x02040000u - at; }
    else if (at >= 0x03000000u && at < 0x03008000u) { p = iwram + (at - 0x03000000u); avail = 0x03008000u - at; }
    if (p == nullptr) return;
    std::fprintf(stderr, "[watch] 0x%08x:", at);
    for (std::size_t i = 0; i < 16 && (i + 1) * 2 <= avail; ++i)
        std::fprintf(stderr, " %5u", unsigned(p[i * 2]) | (unsigned(p[i * 2 + 1]) << 8));
    std::fprintf(stderr, "\n");
}
// TEMPORARY probe (GSR_POS_TRACK): sample every RAM halfword while the party
// walks, then report the ones that move like a coordinate. Removed once the
// address is measured.
inline void probe_track(const std::uint8_t* ewram, const std::uint8_t* iwram) {
    if (std::getenv("GSR_POS_TRACK") == nullptr) return;
    constexpr std::size_t kIw = 0x08000u, kEw = 0x40000u;
    constexpr std::size_t kHalf = (kIw + kEw) / 2u;
    constexpr int kSamples = 40, kEvery = 20;
    static std::vector<std::uint16_t> log;
    static int taken = 0;
    static unsigned long long frame = 0;
    if (taken >= kSamples) return;
    if ((frame++ % unsigned(kEvery)) != 0ull) return;
    if (log.empty()) log.resize(kHalf * kSamples);
    for (std::size_t i = 0; i < kIw / 2u; ++i)
        log[std::size_t(taken) * kHalf + i] =
            std::uint16_t(iwram[i * 2] | (unsigned(iwram[i * 2 + 1]) << 8));
    for (std::size_t i = 0; i < kEw / 2u; ++i)
        log[std::size_t(taken) * kHalf + kIw / 2u + i] =
            std::uint16_t(ewram[i * 2] | (unsigned(ewram[i * 2 + 1]) << 8));
    if (++taken < kSamples) return;

    std::fprintf(stderr, "[track] %d samples every %d frames\n", kSamples, kEvery);
    int printed = 0;
    for (std::size_t i = 0; i < kHalf; ++i) {
        int changes = 0, up = 0, down = 0, biggest = 0, lo = 1 << 20, hi = -(1 << 20);
        for (int t = 0; t < kSamples; ++t) {
            const int v = int(log[std::size_t(t) * kHalf + i]);
            lo = std::min(lo, v); hi = std::max(hi, v);
            if (t == 0) continue;
            const int d = v - int(log[std::size_t(t - 1) * kHalf + i]);
            if (d != 0) ++changes;
            if (d > 0) ++up;
            if (d < 0) ++down;
            biggest = std::max(biggest, d < 0 ? -d : d);
        }
        // A coordinate moves often, by small steps, over a bounded range, and
        // REVERSES when the walker reverses -- which is what rules out the
        // frame timers (monotone throughout) and the noise (huge jumps).
        if (changes < 10 || biggest > 48 || hi - lo > 8192 || up == 0 || down == 0)
            continue;
        if (++printed > 48) break;
        const bool is_iw = i < kIw / 2u;
        std::fprintf(stderr, "[track] %s0x%08x up=%d down=%d max|d|=%d range=%d..%d :",
                     is_iw ? "iwram " : "ewram ",
                     unsigned((is_iw ? 0x03000000u + i * 2u
                                     : 0x02000000u + (i - kIw / 2u) * 2u)),
                     up, down, biggest, lo, hi);
        for (int t = 0; t < kSamples; t += 2)
            std::fprintf(stderr, " %d", int(log[std::size_t(t) * kHalf + i]));
        std::fprintf(stderr, "\n");
    }
    std::fprintf(stderr, "[track] %d candidates printed\n", printed);
}

// ---------------------------------------------------------------------------
// The published snapshot. The guest thread writes it at a frame boundary; the
// Android UI thread copies it. One mutex, no partial frames.
inline std::mutex& snapshot_lock() { static std::mutex m; return m; }
inline std::vector<std::uint32_t>& snapshot_pixels() {
    static std::vector<std::uint32_t> p; return p;
}
inline unsigned& snapshot_generation() { static unsigned g = 0; return g; }

inline void publish_snapshot(const std::vector<std::uint8_t>& rgb) {
    std::lock_guard<std::mutex> held(snapshot_lock());
    std::vector<std::uint32_t>& out = snapshot_pixels();
    out.resize(std::size_t(kPanelW) * kPanelH);
    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i] = 0xFF000000u | (std::uint32_t(rgb[i * 3 + 0]) << 16)
                             | (std::uint32_t(rgb[i * 3 + 1]) << 8)
                             |  std::uint32_t(rgb[i * 3 + 2]);
    }
    ++snapshot_generation();
}

// Compose one panel and publish it. `rows` is tla_flat_map::map_rows(),
// `palette` the map's 256 BGR555 colours, `io` the 0x400 register file.
// `on_map` says whether the game is showing the map view this frame, which is
// the only thing the viewport rectangle depends on.
inline void publish(const std::uint8_t* rows,
                    const std::uint16_t* palette, std::size_t palette_entries,
                    const std::uint8_t* io, Marker marker, bool on_map) {
    if (rows == nullptr || palette == nullptr || io == nullptr) return;
    if (palette_entries < 256) return;

    // Throttle: composing and PNG-encoding 1240x1080 every frame is wasteful
    // and this is a preview, not a renderer.
    // The panel refreshes a few times a second: the map changes slowly and
    // composing 1240x1080 is not free.
    static unsigned long long calls = 0;
    if ((calls++ % 10ull) != 0ull) return;

    // BG1's scroll is the window's origin in map pixels: map (X, Y) shows at
    // console (X - BG1HOFS, Y - BG1VOFS). Registers are 9-bit.
    const int hofs = int(reg(io, 0x14) & 0x1FFu);
    const int vofs = int(reg(io, 0x16) & 0x1FFu);

    std::vector<std::uint8_t> panel(std::size_t(kPanelW) * kPanelH * 3u, 0);
    auto put = [&](int px, int py, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        if (px < 0 || py < 0 || px >= kPanelW || py >= kPanelH) return;
        std::uint8_t* p = panel.data() + (std::size_t(py) * kPanelW + px) * 3u;
        p[0] = r; p[1] = g; p[2] = b;
    };

    const int x0 = (kPanelW - kMapW * kScale) / 2;   // 108
    const int y0 = (kPanelH - kMapH * kScale) / 2;   // 156

    for (int y = 0; y < kMapH; ++y) {
        for (int x = 0; x < kMapW; ++x) {
            std::uint8_t rgb[3];
            unpack(palette[map_pixel(rows, x, y)], rgb);
            for (int dy = 0; dy < kScale; ++dy)
                for (int dx = 0; dx < kScale; ++dx)
                    put(x0 + x * kScale + dx, y0 + y * kScale + dy,
                        rgb[0], rgb[1], rgb[2]);
        }
    }

    // The console's current window, outlined on the whole map -- the panel's
    // one claim about the top screen, and the reason the whole map is worth
    // showing: you can see at a glance how little of Weyard the GBA fits.
    //
    // BG1HOFS/BG1VOFS only mean "the map window" while the map view is up, so
    // off the map screen the rectangle is skipped -- but the panel is still
    // composed and published, or the bottom screen would go blank everywhere
    // except the map, which would make it a popup rather than a second screen.
    const std::uint8_t mr = 255, mg = 214, mb = 102;
    if (on_map) {
        const int vx = x0 + hofs * kScale, vy = y0 + vofs * kScale;
        const int vw = kViewW * kScale, vh = kViewH * kScale;
        for (int t = 0; t < 2; ++t) {
            for (int x = -t; x < vw + t; ++x) {
                put(vx + x, vy - t, mr, mg, mb);
                put(vx + x, vy + vh + t, mr, mg, mb);
            }
            for (int y = -t; y < vh + t; ++y) {
                put(vx - t, vy + y, mr, mg, mb);
                put(vx + vw + t, vy + y, mr, mg, mb);
            }
        }
    }

    // The party, on the whole map. A disc with a dark rim so it reads against
    // sea, forest and snow alike; drawn in panel pixels, not map pixels, so
    // it keeps its size whatever the scale is.
    if (marker.valid) {
        const int cx = x0 + marker.x * kScale + kScale / 2;
        const int cy = y0 + marker.y * kScale + kScale / 2;
        constexpr int kFill = 5, kRim = 8;      // radii, panel pixels
        for (int dy = -kRim; dy <= kRim; ++dy)
            for (int dx = -kRim; dx <= kRim; ++dx) {
                const int d2 = dx * dx + dy * dy;
                if (d2 <= kFill * kFill) put(cx + dx, cy + dy, 255, 60, 60);
                else if (d2 <= kRim * kRim) put(cx + dx, cy + dy, 24, 16, 16);
            }
    }

    // Publish the composed panel for the Android bottom screen. Kept as
    // ARGB_8888 so Java can hand it straight to Bitmap.setPixels.
    publish_snapshot(panel);

    const Dump& d = dump();
    if (!d.enabled || d.dir.empty()) return;
    // logs/ is created on demand: F12's own writer makes it, but a session
    // that never pressed F12 has no folder to write into.
    std::error_code ec;
    std::filesystem::create_directories(d.dir, ec);
    char path[1024];
    std::snprintf(path, sizeof(path), "%s/panel_%06llu.png", d.dir.c_str(),
                  static_cast<unsigned long long>(calls / 60ull));
    if (gbarecomp::write_png(path, panel.data(), kPanelW, kPanelH)) {
        std::fprintf(stderr,
            "[map-panel] %s  map %dx%d at %dx  window %d,%d %dx%d  "
            "party %d,%d (valid=%d)  on_map=%d\n",
            path, kMapW, kMapH, kScale, hofs, vofs, kViewW, kViewH,
            marker.x, marker.y, int(marker.valid), int(on_map));
    }
}

// One frame's panel, straight from the running machine. Called once per
// presented frame from tla_rewind.cpp, which is the seam that runs whatever
// renderer is in use; it needs no screen of its own to be on.
inline void publish_from_bus() {
    static unsigned long long seen = 0;
    const bool say = (seen++ % 60ull) == 0ull;   // ~1 Hz
    // The F1 switch's position, read at the same ~1 Hz as the log line. The
    // dump is a diagnostic, so a second's delay in noticing a toggle costs
    // nothing and the file read stays off the per-frame path.
    if (say) set_dump_enabled(
        gbarecomp::game_option_get(kDumpOptionKey, 0) != 0);
#if defined(__ANDROID__) && defined(TLA_MAP_PANEL_JNI)
    register_bridge();
#endif
    gba::GbaBus* bus = gbarecomp::active_bus();
    if (bus == nullptr) { if (say) TLA_PANEL_LOG("no active bus"); return; }
    const std::uint8_t* rom = bus->rom_ptr();
    const std::uint8_t* ewram = bus->ewram_ptr();
    const std::uint8_t* io = bus->io().raw();
    if (rom == nullptr || ewram == nullptr || io == nullptr) {
        if (say) TLA_PANEL_LOG("bus has no rom/ewram/io");
        return;
    }
    constexpr std::size_t kEwramBytes = 0x40000u;

    // The map itself is unpacked from the CARTRIDGE, so it is available on
    // every screen -- a dungeon, a shop, a battle. Only two things need the
    // map screen: the live palette, and the viewport rectangle. So the panel
    // always shows Weyard, and gains the window marker when the game is
    // actually showing the map. A bottom screen that is blank until you press
    // a button is not a second screen; it is a popup.
    const bool on_map =
        tla_flat_map::is_map_screen(io, 0x400u, ewram, kEwramBytes);

    std::uint32_t generation = 0;
    const std::vector<std::uint8_t>& rows =
        tla_flat_map::map_rows(rom, bus->rom_size(), &generation);
    if (say) TLA_PANEL_LOG("on_map=%d rows=%zu rom=%zu", int(on_map),
                           rows.size(), bus->rom_size());
    if (rows.empty()) return;

    // The map's colours come out of the CARTRIDGE, with the map rows
    // themselves (tla_flat_map::map_palette). The live BG palette is only the
    // map's own while the map is on screen, so reading it meant the panel was
    // miscoloured until the player had visited the map once. The ROM copy is
    // right on the first frame after boot and needs no calibration visit.
    // The live palette stays as the fallback for a revision whose map file is
    // shaped differently: worse colours beat no map.
    const std::vector<std::uint16_t>& rom_palette =
        tla_flat_map::map_palette(rom, bus->rom_size());
    static std::vector<std::uint16_t> live_palette;
    const std::uint16_t* palette = nullptr;
    if (rom_palette.size() >= 256u) {
        palette = rom_palette.data();
    } else {
        const std::uint16_t* live =
            reinterpret_cast<const std::uint16_t*>(bus->pal_ptr());
        if (on_map || live_palette.empty()) live_palette.assign(live, live + 256);
        palette = live_palette.data();
    }

    // The party marker exists in OAM only while the game is drawing the map,
    // so hold the last position: the panel then still says where the party is
    // in a dungeon or a shop, instead of losing the marker the moment the map
    // view closes.
    static Marker party;
    if (on_map) {
        const Marker now = read_marker(bus->oam_ptr(), io);
        if (now.valid) party = now;
    }

    probe_watch(ewram, bus->iwram_ptr());
    probe_track(ewram, bus->iwram_ptr());
    if (on_map && std::getenv("GSR_POS_PROBE") != nullptr) {
        static bool once = false;
        const Marker now = read_marker(bus->oam_ptr(), io);
        if (!once && now.valid) { once = true; probe_scan(ewram, bus->iwram_ptr(), now.x, now.y); }
    }

    publish(rows.data(), palette, 256u, io, party, on_map);
    if (say) TLA_PANEL_LOG("published generation=%u rom_palette=%d party=%d,%d(%d)",
                           snapshot_generation(), int(rom_palette.size() >= 256u),
                           party.x, party.y, int(party.valid));
}

}  // namespace tla_map_panel

// The JNI entry point is a single exported symbol, so exactly one
// translation unit may emit it: the one that defines TLA_MAP_PANEL_JNI
// before including this header (tla_rewind.cpp). Including this header
// elsewhere stays header-only.
#if defined(__ANDROID__) && defined(TLA_MAP_PANEL_JNI)
#include <jni.h>
#include <SDL.h>

// Java binds a `native` method by searching libraries loaded with
// System.loadLibrary. This engine is a PLUG-IN that the game process
// dlopen()s by path, so Java can never find our symbol that way -- it throws
// UnsatisfiedLinkError forever while the native side happily publishes.
// So register the method explicitly instead. SDL already owns the JNIEnv.
extern "C" JNIEXPORT jint JNICALL
Java_io_github_shmargus_gsrecomp_ThorPanelBridge_nativeFetch(
        JNIEnv* env, jclass, jintArray out) {
    using namespace tla_map_panel;
    std::lock_guard<std::mutex> held(snapshot_lock());
    const std::vector<std::uint32_t>& pixels = snapshot_pixels();
    if (pixels.empty()) return 0;
    if (env->GetArrayLength(out) < jsize(pixels.size())) return 0;
    env->SetIntArrayRegion(out, 0, jsize(pixels.size()),
                           reinterpret_cast<const jint*>(pixels.data()));
    return jint(snapshot_generation());
}

namespace tla_map_panel {

// Once, as soon as there is a VM to talk to.
inline void register_bridge() {
    static bool done = false;
    if (done) return;
    JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    if (env == nullptr) return;
    jclass cls = env->FindClass("io/github/shmargus/gsrecomp/ThorPanelBridge");
    if (cls == nullptr) { env->ExceptionClear(); return; }
    const JNINativeMethod method = {
        const_cast<char*>("nativeFetch"), const_cast<char*>("([I)I"),
        reinterpret_cast<void*>(
            Java_io_github_shmargus_gsrecomp_ThorPanelBridge_nativeFetch)
    };
    const jint rc = env->RegisterNatives(cls, &method, 1);
    env->DeleteLocalRef(cls);
    if (rc != JNI_OK) { env->ExceptionClear(); return; }
    done = true;
    TLA_PANEL_LOG("JNI bridge registered");
}

}  // namespace tla_map_panel
#endif
