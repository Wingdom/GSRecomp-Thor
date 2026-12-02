#pragma once

// The bottom-screen map panel, composed host-side. One composer, both games.
//
// Step 1 of work/notes/2026-11-27-map-panel-design.md: prove the map
// extraction, palette conversion and viewport maths on the desktop, before
// any of it has to work on the Thor. The panel itself is always published;
// the optional PNG dump of it is off unless asked for, by GSR_MAP_PANEL (a
// directory) or by F1 > Game > "Save bottom panel frames" -- see Dump below.
//
// The point of the feature, and why it is worth doing at all: the console only
// ever shows its own 240x160 window. The Lost Age's flat world map is 512x384
// and the game scrolls it by rewriting BG1's tile graphics, so video memory
// never holds more than that window -- a second screen can show the WHOLE map
// at once, which the GBA physically cannot. The Broken Seal's map is 240x160
// and the console does show all of it, so there what the panel adds is that it
// shows the map on EVERY screen, with the party on it, instead of only while
// the map screen is up. Either way the bottom screen is never blank.
//
// Nothing here knows either game's dimensions. The map's size, its row stride,
// the palette, the integer scale and the console's own window all arrive in a
// View, and the published snapshot is sized from them. That is what lets one
// composer serve two maps that are not the same size, and it is why the
// panel's size is a runtime value rather than a constant (see panel_width()).
//
// Panel geometry: the snapshot is the map and NOTHING else -- the map at an
// integer scale, no padding. It used to be padded out to the Thor's full
// 1240x1080 and centred there, which baked a black border into the picture and
// then had the Android side letterbox that again inside a caption's leftovers;
// the map ended up a good deal smaller than the screen it had to itself.
//
// Letting the panel scale the bare map to its own screen is better in every
// direction: fewer pixels composed and pushed through JNI, the dumped PNG
// stays a clean integer scale (which is what the panel-diffing workflow in
// 2026-11-29-map-palette.md wants), and the map fills the width.
//
// It cannot fill BOTH axes. The Lost Age's map is 4:3 and the bottom screen is
// 1240x1080, which is 1.148:1, so a uniform scale is limited by width:
// 1240/512 = 2.42, giving 1240x930 and 75 px of background above and below.
// The alternatives are to stretch (wrong aspect) or crop (losing map), and
// neither is worth 75 px.
//
// Integer scale and nearest sampling here; the final scale to the screen is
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
#define GSR_PANEL_LOG(...) __android_log_print(ANDROID_LOG_INFO, "GSR_THOR_PANEL", __VA_ARGS__)
#else
#define GSR_PANEL_LOG(...) ((void)0)
#endif
#include <string>
#include <vector>

#include "game_options.h"         // the PNG dump switch, game_options.ini
#include "runtime_bus_bridge.h"   // write_png

namespace gsr::map_panel {

#if defined(__ANDROID__) && defined(GSR_MAP_PANEL_JNI)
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

constexpr int kViewW = 240, kViewH = 160;      // what the console shows

// The Thor's bottom screen, and the one rule that sizes a panel for it.
//
// The panel is magnified here by a WHOLE number and sampled nearest, because
// this is pixel art; the Android side then does the small remainder, also
// unfiltered. So the scale each game wants is the largest integer whose panel
// still fits the screen, and that is a rule rather than a number:
//
//   The Lost Age     512x384 -> 2 -> 1024x768   (3 would be 1536 wide)
//   The Broken Seal  240x160 -> 5 -> 1200x800   (6 would be 1440 wide)
//
// Both games ask for it here rather than writing their own constant down, so
// the two panels differ only because their maps do.
constexpr int kScreenW = 1240, kScreenH = 1080;

constexpr int panel_scale(int map_w, int map_h) {
    int scale = 1;
    while (map_w * (scale + 1) <= kScreenW && map_h * (scale + 1) <= kScreenH)
        ++scale;
    return scale;
}

// BGR555 -> RGB888 exactly as the graphics card does it (tla_flat_map.h).
inline void unpack(std::uint16_t c, std::uint8_t* out) {
    auto to8 = [](unsigned v) {
        return std::uint8_t((v * 255u + 15u) / 31u);  // round(v * 255 / 31)
    };
    out[0] = to8(c & 31u);
    out[1] = to8((c >> 5) & 31u);
    out[2] = to8((c >> 10) & 31u);
}

// Where the party is, in map pixels. Each game measures its own projection
// from its own world position; see each game's map panel header, and
// thor/notes/2026-11-29-player-marker.md for the method and the one trap
// (the sprite on the map screen is the CURSOR, not the party).
struct Marker {
    bool valid = false;
    int x = 0, y = 0;      // map pixels
};

// One map, and what the console is doing with it this frame.
struct View {
    const std::uint8_t* rows = nullptr;      // 8bpp, GBA 8x8 tile order
    std::size_t row_stride = 0;              // bytes per row of 8x8 tiles
    int width = 0, height = 0;               // map pixels
    const std::uint16_t* palette = nullptr;  // 256 BGR555 entries
    std::size_t palette_entries = 0;
    int scale = 1;                           // integer panel scale
    // The console's window on the map, in map pixels. Meaningful only while
    // on_map; the rectangle is drawn only when the window is smaller than the
    // map, because outlining the whole map says nothing.
    int view_x = 0, view_y = 0;
    int view_w = kViewW, view_h = kViewH;
    bool on_map = false;
    Marker marker;
};

// One map pixel. A row of tiles is `row_stride` bytes of 8x8 tiles.
inline std::uint8_t map_pixel(const View& v, int x, int y) {
    return v.rows[std::size_t(y / 8) * v.row_stride
                + std::size_t(x / 8) * 64u
                + std::size_t(y % 8) * 8u + std::size_t(x % 8)];
}

// ---------------------------------------------------------------------------
// The published snapshot. The guest thread writes it at a frame boundary; the
// Android UI thread copies it. One mutex, no partial frames.
//
// Its size is published with it: the two games' panels are not the same size,
// and ThorPanelBridge sizes the array it hands to nativeFetch from this.
inline std::mutex& snapshot_lock() { static std::mutex m; return m; }
inline std::vector<std::uint32_t>& snapshot_pixels() {
    static std::vector<std::uint32_t> p; return p;
}
inline unsigned& snapshot_generation() { static unsigned g = 0; return g; }
inline int& snapshot_width() { static int w = 0; return w; }
inline int& snapshot_height() { static int h = 0; return h; }

// The composed panel's size, or 0x0 before the first frame. Read under the
// snapshot lock by the JNI entry point.
inline int panel_width() { return snapshot_width(); }
inline int panel_height() { return snapshot_height(); }

inline void publish_snapshot(const std::vector<std::uint8_t>& rgb, int w, int h) {
    std::lock_guard<std::mutex> held(snapshot_lock());
    std::vector<std::uint32_t>& out = snapshot_pixels();
    out.resize(std::size_t(w) * h);
    snapshot_width() = w;
    snapshot_height() = h;
    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i] = 0xFF000000u | (std::uint32_t(rgb[i * 3 + 0]) << 16)
                             | (std::uint32_t(rgb[i * 3 + 1]) << 8)
                             |  std::uint32_t(rgb[i * 3 + 2]);
    }
    ++snapshot_generation();
}

// Compose one panel and publish it.
inline void publish(const View& v) {
    if (v.rows == nullptr || v.palette == nullptr) return;
    if (v.palette_entries < 256) return;
    if (v.width <= 0 || v.height <= 0 || v.scale <= 0 || v.row_stride == 0) return;

    // Throttle: composing and PNG-encoding the whole panel every frame is
    // wasteful and this is a preview, not a renderer.
    // The panel refreshes a few times a second: the map changes slowly and
    // composing it is not free.
    static unsigned long long calls = 0;
    if ((calls++ % 10ull) != 0ull) return;

    const int panel_w = v.width * v.scale, panel_h = v.height * v.scale;
    std::vector<std::uint8_t> panel(std::size_t(panel_w) * panel_h * 3u, 0);
    auto put = [&](int px, int py, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        if (px < 0 || py < 0 || px >= panel_w || py >= panel_h) return;
        std::uint8_t* p = panel.data() + (std::size_t(py) * panel_w + px) * 3u;
        p[0] = r; p[1] = g; p[2] = b;
    };

    // The map is the whole picture now, so it starts at the origin. Kept as
    // named offsets because the viewport rectangle and the marker below are
    // placed relative to them.
    constexpr int x0 = 0, y0 = 0;

    for (int y = 0; y < v.height; ++y) {
        for (int x = 0; x < v.width; ++x) {
            std::uint8_t rgb[3];
            unpack(v.palette[map_pixel(v, x, y)], rgb);
            for (int dy = 0; dy < v.scale; ++dy)
                for (int dx = 0; dx < v.scale; ++dx)
                    put(x0 + x * v.scale + dx, y0 + y * v.scale + dy,
                        rgb[0], rgb[1], rgb[2]);
        }
    }

    // The console's current window, outlined on the whole map -- the panel's
    // one claim about the top screen, and the reason the whole map is worth
    // showing: you can see at a glance how little of Weyard the GBA fits.
    //
    // The scroll registers only mean "the map window" while the map view is
    // up, so off the map screen the rectangle is skipped -- but the panel is
    // still composed and published, or the bottom screen would go blank
    // everywhere except the map, which would make it a popup rather than a
    // second screen.
    //
    // It is also skipped when the console's window IS the whole map, as it is
    // in The Broken Seal: a rectangle around the entire panel is a border, not
    // information.
    const std::uint8_t mr = 255, mg = 214, mb = 102;
    if (v.on_map && (v.view_w < v.width || v.view_h < v.height)) {
        const int vx = x0 + v.view_x * v.scale, vy = y0 + v.view_y * v.scale;
        const int vw = v.view_w * v.scale, vh = v.view_h * v.scale;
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
    if (v.marker.valid) {
        const int cx = x0 + v.marker.x * v.scale + v.scale / 2;
        const int cy = y0 + v.marker.y * v.scale + v.scale / 2;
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
    publish_snapshot(panel, panel_w, panel_h);

    const Dump& d = dump();
    if (!d.enabled || d.dir.empty()) return;
    // logs/ is created on demand: F12's own writer makes it, but a session
    // that never pressed F12 has no folder to write into.
    std::error_code ec;
    std::filesystem::create_directories(d.dir, ec);
    char path[1024];
    std::snprintf(path, sizeof(path), "%s/panel_%06llu.png", d.dir.c_str(),
                  static_cast<unsigned long long>(calls / 60ull));
    if (gbarecomp::write_png(path, panel.data(), panel_w, panel_h)) {
        std::fprintf(stderr,
            "[map-panel] %s  map %dx%d at %dx  window %d,%d %dx%d  "
            "party %d,%d (valid=%d)  on_map=%d\n",
            path, v.width, v.height, v.scale, v.view_x, v.view_y,
            v.view_w, v.view_h, v.marker.x, v.marker.y,
            int(v.marker.valid), int(v.on_map));
    }
}

inline unsigned reg(const std::uint8_t* io, unsigned at) {
    return unsigned(io[at]) | (unsigned(io[at + 1]) << 8);
}

}  // namespace gsr::map_panel

// The JNI entry point is a single exported symbol, so exactly one
// translation unit per engine may emit it: the one that defines
// GSR_MAP_PANEL_JNI before including this header (The Lost Age's
// tla_rewind.cpp, The Broken Seal's runner_main.cpp). Including this header
// elsewhere stays header-only.
#if defined(__ANDROID__) && defined(GSR_MAP_PANEL_JNI)
#include <jni.h>
#include <SDL.h>

// Java binds a `native` method by searching libraries loaded with
// System.loadLibrary. This engine is a PLUG-IN that the game process
// dlopen()s by path, so Java can never find our symbol that way -- it throws
// UnsatisfiedLinkError forever while the native side happily publishes.
// So register the methods explicitly instead. SDL already owns the JNIEnv.
extern "C" JNIEXPORT jint JNICALL
Java_io_github_shmargus_gsrecomp_ThorPanelBridge_nativeFetch(
        JNIEnv* env, jclass, jintArray out) {
    using namespace gsr::map_panel;
    std::lock_guard<std::mutex> held(snapshot_lock());
    const std::vector<std::uint32_t>& pixels = snapshot_pixels();
    if (pixels.empty()) return 0;
    if (env->GetArrayLength(out) < jsize(pixels.size())) return 0;
    env->SetIntArrayRegion(out, 0, jsize(pixels.size()),
                           reinterpret_cast<const jint*>(pixels.data()));
    return jint(snapshot_generation());
}

// The composed panel's size, (width << 16) | height, or 0 before the first
// frame. The two games' panels are not the same size, so Java cannot have it
// as a constant any more; it falls back to The Lost Age's 1024x768 if this
// symbol is missing, which is what an older engine .so would do.
//
// nativeFetch's name and signature are deliberately untouched: ThorPanelBridge
// binds it by name and that binding is fragile (thor/README.md 2.3).
extern "C" JNIEXPORT jint JNICALL
Java_io_github_shmargus_gsrecomp_ThorPanelBridge_nativeSize(
        JNIEnv*, jclass) {
    using namespace gsr::map_panel;
    std::lock_guard<std::mutex> held(snapshot_lock());
    if (panel_width() <= 0 || panel_height() <= 0) return 0;
    return jint((panel_width() << 16) | panel_height());
}

namespace gsr::map_panel {

// Once, as soon as there is a VM to talk to.
inline void register_bridge() {
    static bool done = false;
    if (done) return;
    JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    if (env == nullptr) return;
    jclass cls = env->FindClass("io/github/shmargus/gsrecomp/ThorPanelBridge");
    if (cls == nullptr) { env->ExceptionClear(); return; }
    const JNINativeMethod methods[] = {
        { const_cast<char*>("nativeFetch"), const_cast<char*>("([I)I"),
          reinterpret_cast<void*>(
              Java_io_github_shmargus_gsrecomp_ThorPanelBridge_nativeFetch) },
        { const_cast<char*>("nativeSize"), const_cast<char*>("()I"),
          reinterpret_cast<void*>(
              Java_io_github_shmargus_gsrecomp_ThorPanelBridge_nativeSize) },
    };
    const jint rc = env->RegisterNatives(cls, methods, 2);
    env->DeleteLocalRef(cls);
    if (rc != JNI_OK) { env->ExceptionClear(); return; }
    done = true;
    GSR_PANEL_LOG("JNI bridge registered");
}

}  // namespace gsr::map_panel
#endif
