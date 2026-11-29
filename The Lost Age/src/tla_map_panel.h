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

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

#include "gba_bus.h"
#include "tla_flat_map.h"
#include "runtime_bus_bridge.h"   // write_png

namespace tla_map_panel {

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

// Compose and write one panel PNG. `rows` is tla_flat_map::map_rows(),
// `palette` the live BG palette, `io` the 0x400 register file.
inline void publish(const std::uint8_t* rows,
                    const std::uint16_t* palette, std::size_t palette_entries,
                    const std::uint8_t* io, bool trusted) {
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

    // The console's current window, outlined on the whole map. Red when the
    // map disagrees with what the game is showing (tla_flat_map::is_trusted),
    // so an untrustworthy frame is visible rather than silently wrong.
    const std::uint8_t mr = trusted ? 255 : 255;
    const std::uint8_t mg = trusted ? 214 : 64;
    const std::uint8_t mb = trusted ? 102 : 64;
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

    // Publish the composed panel for the Android bottom screen. Kept as
    // ARGB_8888 so Java can hand it straight to Bitmap.setPixels.
    publish_snapshot(panel);

    const char* dir = std::getenv("GSR_MAP_PANEL");
    if (dir == nullptr || dir[0] == '\0') return;
    char path[1024];
    std::snprintf(path, sizeof(path), "%s/panel_%06llu.png", dir,
                  static_cast<unsigned long long>(calls / 60ull));
    if (gbarecomp::write_png(path, panel.data(), kPanelW, kPanelH)) {
        std::fprintf(stderr,
            "[map-panel] %s  map %dx%d at %dx  window %d,%d %dx%d  trusted=%d\n",
            path, kMapW, kMapH, kScale, hofs, vofs, kViewW, kViewH, int(trusted));
    }
}

// One frame's panel, straight from the running machine. Safe to call every
// frame: it does nothing unless the flat map is on screen.
inline void publish_from_bus() {
    gba::GbaBus* bus = gbarecomp::active_bus();
    if (bus == nullptr) return;
    const std::uint8_t* rom = bus->rom_ptr();
    const std::uint8_t* ewram = bus->ewram_ptr();
    const std::uint8_t* io = bus->io().raw();
    if (rom == nullptr || ewram == nullptr || io == nullptr) return;
    constexpr std::size_t kEwramBytes = 0x40000u;
    if (!tla_flat_map::is_map_screen(io, 0x400u, ewram, kEwramBytes)) return;
    std::uint32_t generation = 0;
    const std::vector<std::uint8_t>& rows =
        tla_flat_map::map_rows(rom, bus->rom_size(), &generation);
    if (rows.empty()) return;
    publish(rows.data(),
            reinterpret_cast<const std::uint16_t*>(bus->pal_ptr()), 256,
            io, true);
}

}  // namespace tla_map_panel

// The JNI entry point is a single exported symbol, so exactly one
// translation unit may emit it: the one that defines TLA_MAP_PANEL_JNI
// before including this header (tla_rewind.cpp). Including this header
// elsewhere stays header-only.
#if defined(__ANDROID__) && defined(TLA_MAP_PANEL_JNI)
#include <jni.h>
// ThorPanelBridge.nativeFetch: copy the newest panel into a Java int[].
// Returns the snapshot generation, or 0 when nothing has been published.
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
#endif
