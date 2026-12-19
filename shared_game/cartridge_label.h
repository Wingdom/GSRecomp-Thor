// cartridge_label.h -- the picker cartridge's label, made from the player's
// own ROM. The APK ships only a blank shell (assets/cartridge_shell.png); the
// game writes this label next to its engine at startup and the launcher's
// picker lays it into the shell's label area (cartridge_art.h, kShellLabel).
//
// The picture is the title menu's logo on black: one asset of the cartridge's
// table holding 224 BGR555 colours (0x1C0 bytes) and, packed after them, the
// 600 8-bit tiles of a 240x160 screen in reading order (TLA asset 34, TBS
// asset 26; thor/notes/2026-12-18-cartridge-label.md). The palette matches
// the title menu's palette RAM colour for colour in both games.
//
// Nothing extracted is committed: the label exists only in the player's
// files, written from their ROM.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include "../engine/src/runtime/cartridge_art.h"
#include "../engine/src/runtime/runtime_bus_bridge.h"
#include "rom_unpack.h"

namespace gsr::cartridge_label {

struct Game {
    bool (*asset_offset)(const std::uint8_t* rom, std::size_t rom_bytes,
                         std::uint32_t n, std::size_t* off) = nullptr;
    std::uint32_t asset = 0;   // the title menu's picture
};

inline constexpr std::size_t kPaletteBytes = 0x1C0;
inline constexpr int kScreenW = 240, kScreenH = 160;

// The label as RGB, kShellLabel's size: the logo (the picture's first band of
// rows, the copyright notice below it left out) centred on the label fill.
// False on any revision whose asset is not laid out as measured.
inline bool make(const std::uint8_t* rom, std::size_t rom_bytes, const Game& game,
                 std::vector<std::uint8_t>* rgb) {
    namespace art = gbarecomp::cartridge_art;
    std::size_t at = 0;
    if (!game.asset_offset || !game.asset_offset(rom, rom_bytes, game.asset, &at) ||
        at + kPaletteBytes >= rom_bytes)
        return false;
    std::vector<std::uint8_t> tiles;
    if (!gsr::rom_unpack(rom + at + kPaletteBytes, rom_bytes - at - kPaletteBytes, &tiles,
                         kScreenW * kScreenH) ||
        tiles.size() != std::size_t(kScreenW) * kScreenH)
        return false;
    const auto index = [&](int x, int y) {
        return tiles[std::size_t((y / 8) * (kScreenW / 8) + x / 8) * 64 + (y % 8) * 8 + x % 8];
    };
    // The background is the commonest index; every index must be a colour.
    std::array<std::size_t, 256> count{};
    for (const std::uint8_t v : tiles) {
        if (v * 2u >= kPaletteBytes) return false;
        ++count[v];
    }
    int background = 0;
    for (int v = 1; v < 256; ++v) if (count[v] > count[background]) background = v;
    // The logo: rows with content from the first, up to a gap of 4+ empty rows.
    int top = -1, bottom = -1;
    for (int y = 0, gap = 0; y < kScreenH; ++y) {
        bool content = false;
        for (int x = 0; x < kScreenW && !content; ++x) content = index(x, y) != background;
        if (content) { if (top < 0) top = y; bottom = y; gap = 0; }
        else if (top >= 0 && ++gap > 3) break;
    }
    if (top < 0) return false;
    int left = kScreenW, right = -1;
    for (int y = top; y <= bottom; ++y)
        for (int x = 0; x < kScreenW; ++x)
            if (index(x, y) != background) { left = std::min(left, x); right = std::max(right, x); }
    const art::Rect label = art::kShellLabel;
    const int w = label.x1 - label.x0, h = label.y1 - label.y0;
    const int ox = (w - (right - left + 1)) / 2 - left, oy = (h - (bottom - top + 1)) / 2 - top;
    rgb->assign(std::size_t(w) * h * 3, 0);
    for (int i = 0; i < w * h; ++i) {
        (*rgb)[std::size_t(i) * 3] = art::kShellLabelFill[0];
        (*rgb)[std::size_t(i) * 3 + 1] = art::kShellLabelFill[1];
        (*rgb)[std::size_t(i) * 3 + 2] = art::kShellLabelFill[2];
    }
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            const int v = index(x, y), lx = x + ox, ly = y + oy;
            if (v == background || lx < 0 || ly < 0 || lx >= w || ly >= h) continue;
            const unsigned c = rom[at + v * 2u] | (rom[at + v * 2u + 1] << 8);
            std::uint8_t* p = &(*rgb)[(std::size_t(ly) * w + lx) * 3];
            for (int k = 0; k < 3; ++k) {
                const unsigned five = (c >> (5 * k)) & 31u;
                p[k] = std::uint8_t((five << 3) | (five >> 2));
            }
        }
    }
    return true;
}

// Writes the label as art::kLabelFile beside the program (`argv0`'s folder),
// where the launcher looks for it. Rewritten only when it changed, and
// renamed into place, so the picker never reads half a file.
inline void write(const std::vector<std::uint8_t>& rom, const Game& game, const char* argv0) {
    namespace fs = std::filesystem;
    if (!argv0 || !*argv0) return;
    std::vector<std::uint8_t> rgb;
    if (!make(rom.data(), rom.size(), game, &rgb)) {
        std::fprintf(stderr, "cartridge_label: this ROM's title logo is not as measured; "
                             "the picker keeps the blank shell\n");
        return;
    }
    const fs::path out = fs::path(argv0).parent_path() / gbarecomp::cartridge_art::kLabelFile;
    const fs::path temporary = fs::path(out).concat(".tmp");
    const auto& label = gbarecomp::cartridge_art::kShellLabel;
    if (!gbarecomp::write_png(temporary.string(), rgb.data(), label.x1 - label.x0,
                              label.y1 - label.y0))
        return;
    const auto bytes = [](const fs::path& p) {
        std::ifstream in(p, std::ios::binary);
        return std::vector<char>((std::istreambuf_iterator<char>(in)), {});
    };
    std::error_code ec;
    if (fs::exists(out, ec) && bytes(out) == bytes(temporary)) fs::remove(temporary, ec);
    else fs::rename(temporary, out, ec);
}

}  // namespace gsr::cartridge_label
