// The room map on the bottom screen (map_panel.h Content::Room): the whole
// town or dungeon room the party is in, drawn from the game's own room data
// at its current state, with the leader on it live. Opened by a tap on the
// resting panel's place name (party_items.h) wherever there is a room (not
// the world map, where R opens the game's own map); Back closes it.
// Read-only: no button, no guest write; nothing stored but this frame's
// picture of what the player's cartridge and RAM hold.
//
// No new address. The room comes from each game's field profile, the one
// the GPU field renderer reads (engine/src/field/field_game_profile.h): the
// room rectangle, the camera, and per layer (records BG3, BG2, BG1) its
// position, whose difference from the camera is the layer's region of the
// shared 128x128 metatile grid at id_grid_addr; each grid cell's low 12 bits
// pick an atlas entry (atlas_addr, four text-mode tile entries per id); the
// tiles and colours are the layer's character block in VRAM and BG palette
// RAM. The leader is upstream's field_character route: the actor context's
// slot for the native lead (actor +0x0A x, +0x0E z, +0x12 y, integer halves
// of 16.16). Measured 2026-12-22 (thor/notes/2026-12-22-duo-ds-ideas.md §6):
// grid + atlas = the hardware tilemap on every visible tile of every
// ratio-1 layer in 13 rooms of both games; the leader at screen (120,96) or
// its clamped place in all of them.
//
// Idea from GBA-DUO's Maps page; no code or assets taken.
#pragma once
#include "field_character.h"
#include "field_game_profile.h"
#include "gba_bus.h"
#include "map_panel.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace gsr::room_panel {

struct Layer {
    int bg = 0, prio = 0;
    std::uint32_t chars = 0, screen = 0;
    unsigned size = 0;
    bool bpp8 = false;
    int dx = 0, dy = 0;            // grid pixels = room pixels + (dx, dy)
};
struct Source {
    bool valid = false;
    int map = 0, min_x = 0, max_x = 0, min_y = 0, max_y = 0, cam_x = 0, cam_y = 0;
    int layers = 0;
    std::array<Layer, 3> layer{};
    bool leader = false;
    int lx = 0, ly = 0;            // room pixels, the leader's feet
};

inline unsigned rd16(const std::uint8_t* ew, std::uint32_t addr) {
    addr -= 0x02000000u;
    return addr + 1u < 0x40000u ? unsigned(ew[addr]) | (unsigned(ew[addr + 1u]) << 8) : 0u;
}
inline std::uint32_t rd32(const std::uint8_t* ew, std::uint32_t addr) {
    return rd16(ew, addr) | (std::uint32_t(rd16(ew, addr + 2u)) << 16);
}

inline Source read(gba::GbaBus& bus) {
    Source s;
    const FieldGameProfile& p = field_game_profile();
    const std::uint8_t* ew = bus.ewram_ptr();
    const std::uint8_t* io = bus.io().raw();
    if (ew == nullptr || io == nullptr || p.room_rect_addr == 0 || p.layer_record_addr == 0) return s;
    s.map = int(rd16(ew, p.map_id_addr));
    if (s.map == 0) return s;
    // As the field renderer reads it: the clamp's max words, and the integer
    // halves of its min where they leave a room.
    s.max_x = int(rd16(ew, p.room_rect_addr + 2u));
    s.max_y = int(rd16(ew, p.room_rect_addr + 6u));
    const int min_x = int(rd16(ew, p.clamp_min_x_addr)), min_y = int(rd16(ew, p.clamp_min_y_addr));
    s.min_x = min_x < s.max_x - 16 ? min_x : 0;
    s.min_y = min_y < s.max_y - 16 ? min_y : 0;
    if (s.max_x - s.min_x < 16 || s.max_y - s.min_y < 16 || s.max_x > 2048 || s.max_y > 2048) return s;
    s.cam_x = int(rd16(ew, p.camera_addr + 2u));
    s.cam_y = int(rd16(ew, p.camera_addr + 6u));
    const unsigned dispcnt = unsigned(io[0]) | (unsigned(io[1]) << 8);
    for (int k = 0; k < 3; ++k) {
        const int bg = 3 - k;
        const std::uint32_t at = p.layer_record_addr + p.layer_record_bytes * std::uint32_t(k);
        // Layers that move with the camera only: a sky at another speed or an
        // auto-scrolling sandstorm has no place on a still map.
        if (!((dispcnt >> (8 + bg)) & 1u) || rd32(ew, at + 0x10u) != 0x10000u ||
            rd32(ew, at + 0x14u) != 0x10000u || rd32(ew, at + 0x18u) != 0u || rd32(ew, at + 0x1Cu) != 0u)
            continue;
        const unsigned cnt = unsigned(io[8 + 2 * bg]) | (unsigned(io[9 + 2 * bg]) << 8);
        Layer& l = s.layer[std::size_t(s.layers++)];
        l.bg = bg;
        l.prio = int(cnt & 3u);
        l.chars = ((cnt >> 2) & 3u) * 0x4000u;
        l.screen = ((cnt >> 8) & 31u) * 0x800u;
        l.size = cnt >> 14;
        l.bpp8 = (cnt & 0x80u) != 0;
        l.dx = int(rd16(ew, at + 2u)) - s.cam_x;
        l.dy = int(rd16(ew, at + 6u)) - s.cam_y;
    }
    if (const field_character::Game* fc = field_character::game; fc != nullptr) {
        const std::uint32_t context = bus.read32(fc->actor_context);
        const std::uint32_t lead = bus.read32(fc->party_order - 4u);
        const std::uint32_t actor = lead < 8u && context >= 0x02000000u && context < 0x03008000u
            ? bus.read32(context + 0x14u + lead * 4u) : 0u;
        if (actor >= 0x02000000u && actor < 0x02040000u - 0x14u) {
            s.lx = int(bus.read16(actor + 0x0Au));
            s.ly = int(bus.read16(actor + 0x12u)) - int(std::int16_t(bus.read16(actor + 0x0Eu)));
            s.leader = true;
        }
    }
    // The world map's actor is far outside any room rectangle: no room there.
    s.valid = s.layers > 0 && s.leader && s.lx >= s.min_x - 16 && s.lx < s.max_x + 16 &&
              s.ly >= s.min_y - 32 && s.ly < s.max_y + 16;
    return s;
}

// One layer's colour index at grid pixel (gx, gy); 0 is clear.
inline unsigned sample(const std::uint8_t* ew, const std::uint8_t* vram, const FieldGameProfile& p,
                       const Layer& l, int gx, int gy) {
    const std::uint32_t cell = rd32(ew, p.id_grid_addr + std::uint32_t((((gy >> 4) & 127) * 128 + ((gx >> 4) & 127)) * 4)) & 0xFFFu;
    const unsigned q = unsigned((gx >> 3) & 1) + 2u * unsigned((gy >> 3) & 1);
    const unsigned e = rd16(ew, p.atlas_addr + cell * 8u + q * 2u);
    const unsigned tile = e & 0x3FFu;
    int px = gx & 7, py = gy & 7;
    if (e & 0x400u) px = 7 - px;
    if (e & 0x800u) py = 7 - py;
    if (l.bpp8) {
        const std::uint32_t a = l.chars + tile * 64u + unsigned(py * 8 + px);
        return a < 0x10000u ? vram[a] : 0u;
    }
    const std::uint32_t a = l.chars + tile * 32u + unsigned(py * 4 + px / 2);
    if (a >= 0x10000u) return 0u;
    const unsigned v = (px & 1) ? vram[a] >> 4 : vram[a] & 15u;
    return v ? (e >> 12) * 16u + v : 0u;
}

// The visible tiles of each layer, grid + atlas against the hardware tilemap
// the console shows: the measurement the page logs on every render.
inline void tile_check(const std::uint8_t* ew, const std::uint8_t* vram, const FieldGameProfile& p,
                       const Source& s, int* match, int* total) {
    *match = *total = 0;
    for (int k = 0; k < s.layers; ++k) {
        const Layer& l = s.layer[std::size_t(k)];
        const int mw = (l.size == 1 || l.size == 3) ? 512 : 256, mh = (l.size == 2 || l.size == 3) ? 512 : 256;
        const int px0 = (s.cam_x + l.dx) & ~7, py0 = (s.cam_y + l.dy) & ~7;
        for (int ty = 0; ty < 21; ++ty)
            for (int tx = 0; tx < 31; ++tx) {
                const int wx = px0 + tx * 8, wy = py0 + ty * 8;
                const std::uint32_t cell =
                    rd32(ew, p.id_grid_addr + std::uint32_t((((wy >> 4) & 127) * 128 + ((wx >> 4) & 127)) * 4)) & 0xFFFu;
                const unsigned want = rd16(ew, p.atlas_addr + cell * 8u + (unsigned((wx >> 3) & 1) + 2u * unsigned((wy >> 3) & 1)) * 2u);
                const int mx = (wx % mw) >> 3, my = (wy % mh) >> 3;
                const int block = (mx >> 5) + (my >> 5) * (mw == 512 ? 2 : 1);
                const std::uint32_t a = l.screen + std::uint32_t(block) * 0x800u + std::uint32_t(((my & 31) * 32 + (mx & 31)) * 2);
                const unsigned have = a + 1u < 0x18000u ? unsigned(vram[a]) | (unsigned(vram[a + 1u]) << 8) : 0u;
                ++*total;
                *match += want == have;
            }
    }
}

struct State {
    bool open = false;
    std::vector<std::uint8_t> rgb;
    int w = 0, h = 0;
    double scale = 1;
    int key[6] = {};
    long long rendered_at = -1000;
    map_panel::Room view;
};
inline State& state() { static State s; return s; }

// The room at the largest scale that fits (area_w x area_h): whole numbers
// when it is smaller, nearest-sampled when it must shrink. Layers back to
// front by priority, the lower BG on top at equal priority, as the console.
inline void render(gba::GbaBus& bus, const Source& s, int area_w, int area_h, State& st) {
    const FieldGameProfile& p = field_game_profile();
    const std::uint8_t* ew = bus.ewram_ptr();
    const std::uint8_t* vram = bus.vram_ptr();
    const std::uint8_t* pal = bus.pal_ptr();
    const int room_w = s.max_x - s.min_x, room_h = s.max_y - s.min_y;
    double sc = std::min(double(area_w) / room_w, double(area_h) / room_h);
    if (sc >= 1.0) sc = std::floor(sc);
    st.scale = sc;
    st.w = std::max(1, int(room_w * sc));
    st.h = std::max(1, int(room_h * sc));
    st.rgb.assign(std::size_t(st.w) * st.h * 3u, 0);
    std::array<Layer, 3> order = s.layer;
    std::sort(order.begin(), order.begin() + s.layers, [](const Layer& a, const Layer& b) {
        return a.prio != b.prio ? a.prio > b.prio : a.bg > b.bg;
    });
    auto colour = [&](unsigned i, std::uint8_t* out) {
        map_panel::unpack(std::uint16_t(pal[i * 2u] | (pal[i * 2u + 1u] << 8)), out);
    };
    std::uint8_t backdrop[3];
    colour(0, backdrop);
    std::vector<int> xs(std::size_t(st.w));
    for (int ox = 0; ox < st.w; ++ox) xs[std::size_t(ox)] = s.min_x + int((ox + 0.5) / sc);
    for (int oy = 0; oy < st.h; ++oy) {
        const int ry = s.min_y + int((oy + 0.5) / sc);
        std::uint8_t* row = st.rgb.data() + std::size_t(oy) * st.w * 3u;
        for (int ox = 0; ox < st.w; ++ox) {
            const int rx = xs[std::size_t(ox)];
            unsigned idx = 0;
            for (int k = 0; k < s.layers; ++k) {
                const Layer& l = order[std::size_t(k)];
                if (const unsigned i = sample(ew, vram, p, l, rx + l.dx, ry + l.dy)) idx = i;
            }
            if (idx) colour(idx, row + ox * 3);
            else { row[ox * 3] = backdrop[0]; row[ox * 3 + 1] = backdrop[1]; row[ox * 3 + 2] = backdrop[2]; }
        }
    }
    int match = 0, total = 0;
    tile_check(ew, vram, p, s, &match, &total);
    std::fprintf(stderr, "[room] map %d room %d..%d x %d..%d, %d layers, scale %.3f -> %dx%d; visible tiles %d/%d = tilemap\n",
                 s.map, s.min_x, s.max_x, s.min_y, s.max_y, s.layers, sc, st.w, st.h, match, total);
    GSR_PANEL_LOG("room map %d %dx%d scale %.3f layers %d tiles %d/%d", s.map, room_w, room_h, sc, s.layers, match, total);
}

// Once a frame while the page is open: a new picture when the room or its
// layers change and once a second (animated tiles, opened doors); the
// leader every frame. False: no room here now (the caller closes the page).
inline bool update(gba::GbaBus& bus, long long frame, const char* place) {
    State& st = state();
    const Source s = read(bus);
    if (!s.valid) return false;
    const map_panel::ItemsLayout l = map_panel::items_layout(map_panel::panel_width(), map_panel::panel_height());
    const int area_w = l.list_w, area_h = map_panel::panel_height() - 3 * l.unit - l.list_y;
    int key[6] = {s.map, s.min_x, s.max_x, s.min_y, s.max_y, s.layers};
    for (int k = 0; k < s.layers; ++k) key[5] = key[5] * 31 + s.layer[std::size_t(k)].dx * 7 + s.layer[std::size_t(k)].dy;
    if (!std::equal(key, key + 6, st.key) || frame - st.rendered_at >= 60 || frame < st.rendered_at) {
        render(bus, s, area_w, area_h, st);
        std::copy(key, key + 6, st.key);
        st.rendered_at = frame;
    }
    map_panel::Room& v = st.view;
    v.rgb = st.rgb.data();
    v.w = st.w;
    v.h = st.h;
    v.marker = true;
    v.mx = int((s.lx - s.min_x) * st.scale);
    v.my = int((s.ly - s.min_y) * st.scale);
    std::snprintf(v.name.data(), v.name.size(), "%s", place != nullptr ? place : "");
    return true;
}

}  // namespace gsr::room_panel
