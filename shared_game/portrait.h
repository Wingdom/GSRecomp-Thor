// Character portraits, both games: the 32x32 face the status screen draws,
// decoded from the player's own ROM in memory at run time. One copy for both
// games -- the codec, the container and the character order are the same in
// each -- and nothing is ever stored or committed, as with the Djinn pictures
// (djinn_tracker.h).
//
// **No new ROM address.** The only cartridge address this needs is each
// game's asset table, which both already resolve for their map art:
// tbs_flat_map::asset_offset (GS_ROM(0x08320000)) and tla_rom::asset_offset
// (TLA_ROM(0x08680000)). Each game installs its own resolver and the asset
// NUMBER of its portrait container, the same way tbs_flat_map.h rests the
// map's identity on asset 27 rather than on an address.
//
// ---------------------------------------------------------------------------
// The format, read out of The Broken Seal's ROM with capstone and verified
// against a dumped staging buffer. thor/notes/2026-12-02-portrait-codec.md has
// the derivation; the short version:
//
//   container asset  a table of u16 offsets from the asset's own base, one per
//                    character id, 0 where there is no portrait. Entries 0..7
//                    are Isaac, Garet, Ivan, Mia, Felix, Jenna, Sheba, Piers
//                    in BOTH games -- the canonical order the party records
//                    and challenge_mode.h already use.
//   each entry       <16 BGR555 colours (32 bytes)><packed stream>
//                    the same <palette><packed picture> shape as The Lost
//                    Age's map file 0x24 and The Broken Seal's map asset 27.
//   the stream       The Broken Seal's 0x08015AFC: ARM code (the rest of the
//                    game is Thumb), a bit-granular MTF nibble coder. Bits
//                    come LSB-first out of 32-bit little-endian words through
//                    a sentinel bit buffer. A 16-entry recency list starts as
//                    the identity 0..15 -- the two literal-pool constants
//                    0x76543210 (positions 0..7) and 0xFEDCBA98 (8..15), so
//                    **no table is built in RAM** and nothing has to be
//                    chased into IWRAM. Each symbol is
//                      - one bit: 0 = the list's front entry again (k = 0),
//                        1 = a prefix-coded position k in 1..15, or the
//                        end-of-stream code; k is moved to the front;
//                      - then a unary run length, 1 + the number of 0 bits
//                        before a terminating 1, pixels of that value.
//                    The output is one 4-bit pixel per byte, row-major. A
//                    portrait self-terminates at exactly 1024 of them (32x32),
//                    which is this decoder's validity test.
//
// The game then packs those 1024 bytes into 16 8x8 4bpp tiles (0x08015D74,
// whose merge-with-destination path is why pixel 0 means "leave what is
// there") and DMAs the 512 bytes to object video memory. The panel skips that
// step: it wants pixels, not tiles. Pixel 0 is treated as clear for the same
// reason the game does, although no portrait in either cartridge uses it --
// all 17 are fully opaque over indices 1..15.
//
// Verified: the decoder's 1024 pixels, packed to tiles, are **byte-identical**
// to the 512 bytes The Broken Seal staged at IWRAM 0x030042EC and DMA'd to
// object tile 264 on its status screen (work/states/tbs.state7, Isaac). Every
// one of the 26 entries in The Broken Seal's container and all 9 of The Lost
// Age's then decode to exactly 1024 pixels and render as the faces they should
// be, which is 35 independent confirmations of the format.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace gsr::portrait {

inline constexpr int kSize = 32;                     // 32x32
inline constexpr std::size_t kPixels = 1024u;        // and nothing else
inline constexpr int kColours = 16;
inline constexpr std::uint32_t kPaletteBytes = 32u;  // before the stream
// The eight characters both games key their portraits by, which is the order
// the party records and challenge_mode.h already use. The containers reserve
// sixteen slots and leave 8..15 at zero; The Lost Age has a ninth entry past
// them that is not a party member, so it is not read.
inline constexpr int kHeroes = 8;

// Each game's own asset table, through the resolver it already has, plus the
// asset number its portraits live in. Installed once by the runner.
struct Game {
    bool (*asset_offset)(const std::uint8_t* rom, std::size_t rom_bytes,
                         std::uint32_t n, std::size_t* off) = nullptr;
    std::uint32_t container = 0;   // the asset holding the offset table
    int heroes = 0;                // how many ids the table is read for
};

struct Picture {
    bool valid = false;
    // 0xAARRGGBB, row-major; alpha 0 where the pixel is clear.
    std::array<std::uint32_t, kPixels> pixels{};
};

inline const Game* game = nullptr;
inline void install(const Game& g) { game = &g; }

// ---------------------------------------------------------------------------
// 0x08015AFC. `bit_at` is the ROM offset of the stream; its low two bits are a
// byte offset within the word, which the entry preamble turns into a bit
// position (every portrait is word-aligned, so that path is for faithfulness
// rather than for portraits). False on anything that does not end cleanly at
// `want` pixels -- a short stream, a runaway, or a read past the cartridge.
inline bool decode_stream(const std::uint8_t* rom, std::size_t rom_bytes,
                          std::size_t bit_at, std::size_t want,
                          std::uint8_t* out) {
    if (rom == nullptr || bit_at >= rom_bytes) return false;
    std::size_t at = bit_at & ~std::size_t(3);
    bool overran = false;
    const auto take = [&]() -> std::uint32_t {
        if (at + 4u > rom_bytes) { overran = true; return 0u; }
        const std::uint32_t w = std::uint32_t(rom[at]) | (std::uint32_t(rom[at + 1]) << 8) |
                                (std::uint32_t(rom[at + 2]) << 16) |
                                (std::uint32_t(rom[at + 3]) << 24);
        at += 4u;
        return w;
    };
    // The sentinel bit buffer: a 1 above the data, so the word is spent when
    // the buffer reaches 0. `rrxs` is what puts the sentinel back on reload.
    std::uint32_t buffer = 1u;
    if (const unsigned byte = unsigned(bit_at & 3u); byte != 0u)
        buffer = (0x80000000u | (take() >> 1)) >> (byte * 8u - 1u);
    const auto bit = [&]() -> unsigned {
        unsigned c = buffer & 1u;
        buffer >>= 1;
        if (buffer == 0u) {
            const std::uint32_t w = take();
            c = unsigned(w & 1u);
            buffer = 0x80000000u | (w >> 1);
        }
        return c;
    };
    // The prefix code for the position, exactly the branch tree at
    // 0x08015B68. -1 is the end-of-stream code.
    constexpr int kEnd = -1;
    const auto position = [&]() -> int {
        if (!bit()) {                                  // 0
            if (!bit()) return 1;                      // 00
            return bit() ? 3 : 2;                      // 010 011
        }
        if (!bit()) return bit() ? 5 : 4;              // 100 101
        if (!bit()) return 6;                          // 110
        if (!bit()) return bit() ? 8 : 7;              // 11100 11101
        if (!bit()) return 9;                          // 11110
        if (!bit()) return bit() ? 11 : 10;            // 1111100 1111101
        if (!bit()) return 12;                         // 1111110
        if (!bit()) return bit() ? 14 : 13;            // 111111100 111111101
        return bit() ? kEnd : 15;                      // 111111111 111111110
    };

    std::array<std::uint8_t, 16> list{};
    for (int i = 0; i < 16; ++i) list[std::size_t(i)] = std::uint8_t(i);
    std::size_t n = 0;
    // The entry lands on the k == 0 test (0x08015B54), which is also where a
    // run returns to, so the first symbol may be the front entry itself.
    bool first = true;
    for (;;) {
        if (!first || bit()) {
            const int k = position();
            if (k == kEnd) break;
            const std::uint8_t v = list[std::size_t(k)];
            for (int i = k; i > 0; --i) list[std::size_t(i)] = list[std::size_t(i - 1)];
            list[0] = v;
        }
        first = false;
        std::size_t run = 1;
        while (!bit()) {
            if (++run > want) return false;
            if (overran) return false;
        }
        if (overran || n + run > want) return false;
        for (std::size_t i = 0; i < run; ++i) out[n++] = list[0];
    }
    return !overran && n == want;
}

// ---------------------------------------------------------------------------
// The whole container, decoded once per session and kept. The reader calls
// this (party_status.h, which has the bus) and the composer reads the cache,
// so the composer stays as free of the machine as the rest of map_panel.h.
//
// Not latched until the cartridge is readable: the panel is asked before the
// bus has a ROM, and latching there would leave the party faceless for the
// whole session.
inline std::vector<Picture>& cache() { static std::vector<Picture> c; return c; }

inline void prime(const std::uint8_t* rom, std::size_t rom_bytes) {
    static bool done = false;
    const Game* g = game;
    if (done || rom == nullptr || g == nullptr || g->asset_offset == nullptr || g->heroes <= 0)
        return;
    std::size_t base = 0;
    if (!g->asset_offset(rom, rom_bytes, g->container, &base)) return;
    done = true;
    std::vector<Picture>& out = cache();
    out.assign(std::size_t(g->heroes), Picture{});
    std::array<std::uint8_t, kPixels> indices{};
    for (int i = 0; i < g->heroes; ++i) {
        const std::size_t slot = base + std::size_t(i) * 2u;
        if (slot + 2u > rom_bytes) break;
        const std::uint32_t off = std::uint32_t(rom[slot]) | (std::uint32_t(rom[slot + 1]) << 8);
        if (off == 0u) continue;                       // no portrait for this id
        const std::size_t entry = base + off;
        if (entry + kPaletteBytes >= rom_bytes) continue;
        if (!decode_stream(rom, rom_bytes, entry + kPaletteBytes, kPixels, indices.data()))
            continue;
        std::array<std::uint32_t, kColours> colours{};
        for (int c = 0; c < kColours; ++c) {
            const std::size_t at = entry + std::size_t(c) * 2u;
            const unsigned v = (unsigned(rom[at]) | (unsigned(rom[at + 1]) << 8)) & 0x7FFFu;
            const unsigned r = v & 31u, gr = (v >> 5) & 31u, bl = (v >> 10) & 31u;
            colours[std::size_t(c)] = 0xFF000000u | (((r << 3) | (r >> 2)) << 16) |
                                      (((gr << 3) | (gr >> 2)) << 8) | ((bl << 3) | (bl >> 2));
        }
        colours[0] = 0u;   // pixel 0 is clear, as the game's tile blitter has it
        Picture& pic = out[std::size_t(i)];
        for (std::size_t px = 0; px < kPixels; ++px)
            pic.pixels[px] = colours[std::size_t(indices[px] & 15u)];
        pic.valid = true;
    }
}

// Character `hero`'s portrait, or null when this cartridge does not yield one
// -- a revision whose container was renumbered, a character with no entry, or
// any stream that does not end at exactly 1024 pixels. The caller draws the
// row without a portrait then; it never substitutes another character's face,
// by the -1 rule the rest of the panel follows.
inline const Picture* of(int hero) {
    if (hero < 0) return nullptr;
    const std::vector<Picture>& c = cache();
    if (std::size_t(hero) >= c.size()) return nullptr;
    return c[std::size_t(hero)].valid ? &c[std::size_t(hero)] : nullptr;
}

}  // namespace gsr::portrait
