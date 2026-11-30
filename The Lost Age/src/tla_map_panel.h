#pragma once

// The bottom-screen map panel, composed host-side.
//
// Step 1 of work/notes/2026-11-27-map-panel-design.md: prove the map
// extraction, palette conversion and viewport maths on the desktop, before
// any of it has to work on the Thor. The panel itself is always published;
// the optional PNG dump of it is off unless asked for, by GSR_MAP_PANEL (a
// directory) or by F1 > Game > "Save bottom panel frames" -- see Dump below.
//
// The point of the feature, and why it is worth doing at all: the flat world
// map is 512x384, but the console only ever shows a 256x192 window of it --
// the game scrolls by rewriting BG1's tile graphics, so video memory never
// holds more. A second screen can therefore show the WHOLE map at once,
// which the GBA physically cannot.
//
// Panel geometry: the snapshot is the map and NOTHING else -- 512x384 at
// integer 2x, so 1024x768, with no padding. It used to be padded out to the
// Thor's full 1240x1080 and centred there, which baked a black border into
// the picture and then had the Android side letterbox that again inside a
// caption's leftovers; the map ended up a good deal smaller than the screen
// it had to itself.
//
// Letting the panel scale the bare map to its own screen is better in every
// direction: 41% fewer pixels composed and pushed through JNI, the dumped
// PNG stays a clean integer 2x (which is what the panel-diffing workflow in
// 2026-11-29-map-palette.md wants), and the map fills the width.
//
// It cannot fill BOTH axes. The map is 4:3 and the bottom screen is
// 1240x1080, which is 1.148:1, so a uniform scale is limited by width:
// 1240/512 = 2.42, giving 1240x930 and 75 px of background above and below.
// The alternatives are to stretch (wrong aspect) or crop (losing map), and
// neither is worth 75 px.
//
// Integer scale and nearest sampling here; the final 1.21x to the screen is
// the panel's, also unfiltered, so the map stays blocky rather than blurred.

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
#include "tla_world_map.h"        // tla_world_map: the world-map map numbers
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
// The published picture is exactly the map at kScale, no border. The Thor's
// own screen is 1240x1080 and the panel scales this up to it.
// ThorPanelBridge.width()/height() must agree; they are checked, and a
// mismatch shows the panel's waiting state rather than a torn picture.
constexpr int kPanelW = kMapW * kScale, kPanelH = kMapH * kScale;   // 1024x768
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
// Where the party is, in map pixels: from its live world position, projected.
//
// There is no second source. The obvious candidate -- the thing the map
// screen draws on the map -- is NOT the party, and this cost a correction:
//
//   On the map screen the single 16x16 PRIORITY-1 sprite (tile 264, palette
//   0, usually OAM slot 8; every other priority-1 sprite there is 8x8) is
//   the CURSOR the player steers with the d-pad, not the party. Holding
//   RIGHT on that screen walks it to the map's right edge -- the sprite
//   moves, the scroll moves, and the word at EWRAM 0x0202A006 counts up to
//   511 -- while the party's world position below does not change at all.
//   It only looks like the party because it is INITIALISED on the party
//   when the screen opens, which is also what makes it a sound calibration
//   anchor (see below) and what made it read correctly on a desktop capture
//   taken the moment the map appeared.
//
//   Reading it live is wrong twice over: it answers "where is the cursor",
//   and on the Thor it duly reported the party 6 px from where it was after
//   a few d-pad presses. The 8x8 sprites beside it are fixed world icons:
//   their map position holds constant at 272 and 258 while the party walks
//   past them.
//
// So the marker comes from the party's own world position, EWRAM
// 0x02030D5E / 0x02030D66, which is live on every world-map frame -- which
// is what makes the marker move while the player walks, the whole point of
// the thing.
//
// The projection was measured from 28 anchors. Each is a frame captured
// shortly after the map screen opened, before any d-pad input could move the
// cursor, so the cursor still sat on the party and the exact map pixel is
// known from 0x0202A006/0x0202A00A; paired with the world position live in
// RAM at that same moment. They were gathered by walking out of five
// savestates under GBARECOMP_INPUT_REPLAY and reopening the map.
//
//   map x = (world x - 5192) / 19.15
//   map y = (world y - 2892) / 25.5333
//
// Worst residual 0.47 px in x and 0.40 px in y -- sub-pixel, so the
// projection is linear in both axes. The two scales are not independent:
// their ratio came out 1.337, and fixing it at exactly 4/3 fit BETTER than
// letting it float. 512 / 384 is 4/3, so the map is a 512x384 rendering of a
// SQUARE piece of world, and the implied span confirms it -- 9786 units
// across against 9779 down.
//
// A floor() model does not fit these anchors at all: one pair forces the
// scale below 18.1 and another above 18.6. The quantiser is a round.
//
// Honest limit: the anchors cover map x 255..290 and y 199..220, a few per
// cent of Weyard, because the party cannot walk far before a coast or a town
// stops it. The scale is measured locally and extrapolated, so a 1% error is
// about 5 px at the far side of the map.
struct Marker {
    bool valid = false;
    int x = 0, y = 0;      // map pixels
};

constexpr double kWorldToMapX = 19.15;
constexpr double kWorldToMapY = kWorldToMapX * 4.0 / 3.0;   // 512 / 384
constexpr int kWorldOriginX = 5192, kWorldOriginY = 2892;
constexpr std::size_t kWorldPosX = 0x30D5Eu, kWorldPosY = 0x30D66u;

// Off the world map the game reuses these words -- a town reads 0 there -- so
// the map number has to agree before they mean anything.
inline Marker project_world(const std::uint8_t* ewram, std::size_t ewram_bytes) {
    Marker out;
    if (ewram == nullptr || ewram_bytes < kWorldPosY + 2u) return out;
    auto u16 = [&](std::size_t at) {
        return int(unsigned(ewram[at]) | (unsigned(ewram[at + 1]) << 8));
    };
    if (!tla_world_map(unsigned(u16(0x428u)))) return out;
    const int wx = u16(kWorldPosX), wy = u16(kWorldPosY);
    if (wx == 0 && wy == 0) return out;
    out.x = int((double(wx - kWorldOriginX) / kWorldToMapX) + 0.5);
    out.y = int((double(wy - kWorldOriginY) / kWorldToMapY) + 0.5);
    out.valid = out.x >= 0 && out.y >= 0 && out.x < kMapW && out.y < kMapH;
    return out;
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

    // The map is the whole picture now, so it starts at the origin. Kept as
    // named offsets because the viewport rectangle and the marker below are
    // placed relative to them.
    constexpr int x0 = 0, y0 = 0;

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

    // The party's world position while it is on the world map, and otherwise
    // the last position we knew.
    //
    // Holding is deliberate. Inside a town, a dungeon or a battle the party is
    // still somewhere on Weyard, and that somewhere is exactly the town you
    // walked into, so dropping the marker there would throw away a true fact
    // and leave the panel saying less than it knows. A marker that vanishes
    // whenever you step indoors is the popup behaviour this panel exists to
    // avoid. It is held, never invented: before the first world-map frame of
    // a session there is no position and nothing is drawn.
    static Marker party;
    const Marker projected = project_world(ewram, kEwramBytes);
    if (projected.valid) party = projected;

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
