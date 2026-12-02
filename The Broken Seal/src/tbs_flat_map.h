#pragma once

// The map screen's picture, read from the cartridge. The Broken Seal's half of
// what tla_flat_map.h is for The Lost Age, and the two are NOT the same
// construction -- which is the whole reason this file exists rather than a
// shared reader.
//
// Measured 2026-12-01 (ROM SHA-1 5c4695205413df7db52b9a184815a07783999971,
// from work/states/tbs.state6 and a window readback of the same frame):
//
// - The screen is mode 0 with BG0, BG1 and objects (DISPCNT 0x1340), BG1CNT
//   0x0682: 256 colours, screen base block 6, character base 0, and screen
//   size 0 -- a 256x256 map, not The Lost Age's 256x512. BG1HOFS and BG1VOFS
//   are both 0 and EWRAM+0x408 == 2. BG1 owns 98.60% of the frame, which is
//   The Lost Age's R-map to the decimal (thor/notes/2026-12-01-tbs-layers.md).
//
// - BG1's tilemap is a contiguous 30x20 block: row r is tiles 0x1A8 + 30r
//   .. 0x1A8 + 30r + 29, and row 19 ends at exactly tile 0x3FF. 600 tiles,
//   240x160 pixels -- the whole screen, and nothing beyond it. **The picture
//   is the whole map and the console shows all of it.** There is no scroll and
//   nothing for the game to rewrite, so the margins The Lost Age's panel
//   exists to fill do not exist here; what the panel adds instead is the map
//   on every OTHER screen, with the party on it.
//
// - The picture is staged at EWRAM 0x02010000: 0x780 bytes per row of tiles
//   (30 tiles of 64 bytes), 20 rows, 0x9600 bytes, in ordinary GBA 8x8 tile
//   order. Rows 1..19 of a map-screen savestate equal BG1's tile graphics in
//   video memory byte for byte; row 0's first 826 bytes have been reused by
//   the time the frame is captured, which is exactly why the panel reads the
//   cartridge and not this buffer.
//
// - In the cartridge it is asset 27 of the table at 0x08320000 -- the asset
//   table custom_battle_tbs.cpp already names, so this needs NO new ROM
//   address. The asset is:
//       0x000 .. 0x1C0   224 BGR555 colours
//       0x1C0 ..         the packed picture, gsr::rom_unpack's bit-stream
//                        format (type byte 0), unpacking to exactly 0x9600
//   and it reproduces the savestate's buffer byte for byte outside row 0's
//   reused head. Against a window readback of the live frame every one of the
//   38 399 pixels agrees, give or take the one-unit difference between this
//   BGR555 conversion and the host renderer's.
//
// - Those 224 colours equal live BG palette entries 0..223 byte for byte,
//   with one exception: entry 0. A 256-colour BG treats index 0 as
//   transparent and the game leaves palette entry 0 at 0, so the one pixel of
//   the picture that uses index 0 shows the black backdrop. map_palette()
//   therefore forces entry 0 to 0 rather than using the cartridge's own
//   colour for it, so the panel shows what the screen shows.
//
// The 0x1C0 is validated rather than trusted: find_stream() accepts it only
// if it unpacks to exactly 0x9600 bytes, and otherwise looks for the offset
// that does. So a revision that moved the colours still works.
//
// What that check does NOT do, measured rather than assumed: "0x1C0 of
// colours, then a packed picture" is this game's ORDINARY container for a
// full-screen 8-bit picture, not a signature of the map. Assets 24, 26 and 66
// have exactly that shape too, and each is 100% different from the map and
// from each other -- they are other pictures, not alternate maps. (The Lost
// Age's second map file, 0x23, has no counterpart here: none of the four is a
// variant of another.) So the map's identity rests on the asset NUMBER, as
// The Lost Age's rests on file 0x24, and a revision that renumbered assets
// would show a different picture rather than none. find_stream() only ever
// looks inside asset 27, so it cannot wander to another asset on its own.
//
// The picture uses 76 distinct palette indices and none above 75, so the
// 224-colour block covers it several times over.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "rom_version.h"
#include "../../shared_game/rom_unpack.h"

namespace tbs_flat_map {

constexpr unsigned kAsset = 27u;
constexpr int kRows = 20;                           // rows of 8x8 tiles
constexpr int kTilesPerRow = 30;
constexpr int kWidth = kTilesPerRow * 8;            // 240
constexpr int kHeight = kRows * 8;                  // 160
constexpr std::size_t kRowBytes = std::size_t(kTilesPerRow) * 64u;   // 0x780
constexpr std::size_t kPictureBytes = std::size_t(kRows) * kRowBytes;  // 0x9600
constexpr std::size_t kStage = 0x10000u;            // EWRAM 0x02010000
// The colours measured in this ROM: 0x1C0 bytes of them, so 224 entries,
// which is exactly enough to colour palette indices 0..223.
constexpr std::size_t kColourBytes = 0x1C0u;
constexpr std::size_t kMapNumber = 0x408u;          // EWRAM 0x02000408
constexpr unsigned kWorldMapNumber = 2u;

// The lowest map number that is a real location, and the party panel's test
// for "a file is actually in play" (party_status.h explains why the panel
// needs one).
//
// **Non-zero is NOT that test, and shipping it as one was a bug.** Measured
// 2026-12-02, on the owner's Thor and on the desktop:
//
//   0  no map at all -- the title screen and New Game name entry
//   1  the game's own title menu: the New Game / Continue screen. The
//      records there still hold the party the game builds behind its own
//      title (The Lost Age: Felix and Jenna, HP 78/78 and PP 44/44), so a
//      non-zero test publishes a party nobody has loaded. Caught on the
//      device, where the bottom screen showed those two with portraits while
//      the top screen was still offering Continue.
//   >=2  a real location. 2 is the world map in BOTH games, 3 is The Lost
//      Age's credits flyover, and every other location measured is higher.
//
// Evidence for the threshold: 13 savestates across the two games -- field,
// in-game menu, shop, battle, world map, overworld map, town and the status
// screen -- read 2, 5, 7 and 11, never 0 and never 1; the three pre-game
// screens read 0, 0 and 1. See thor/notes/2026-12-02-portrait-codec.md.
constexpr unsigned kFirstPlayableMap = 2u;

// Little-endian word at cartridge address `addr`; false past the ROM.
inline bool word(const std::uint8_t* rom, std::size_t rom_bytes, std::uint32_t addr,
                 std::uint32_t* v) {
    const std::uint32_t off = addr - 0x08000000u;
    if ((addr >> 24) < 0x08u || std::size_t(off) + 4 > rom_bytes) return false;
    *v = rom[off] | (rom[off + 1] << 8) | (rom[off + 2] << 16) |
         (std::uint32_t(rom[off + 3]) << 24);
    return true;
}

// ROM offset of asset `n`, from the table custom_battle_tbs.cpp names.
inline bool asset_offset(const std::uint8_t* rom, std::size_t rom_bytes, std::uint32_t n,
                         std::size_t* off) {
    std::uint32_t p = 0;
    if (!rom || !word(rom, rom_bytes, GS_ROM(0x08320000u) + 4u * n, &p) ||
        (p >> 24) < 0x08u || p - 0x08000000u >= rom_bytes)
        return false;
    *off = p - 0x08000000u;
    return true;
}

// Where inside asset 27 the packed picture starts, and the picture itself.
// 0x1C0 in this ROM; tried first, then every other even offset, and accepted
// only when it unpacks to exactly one screen. Nothing here is written down as
// a fact about the cartridge that is not checked against the cartridge.
inline bool find_stream(const std::uint8_t* rom, std::size_t rom_bytes, std::size_t at,
                        std::size_t* out_offset, std::vector<std::uint8_t>* out_picture) {
    const auto try_at = [&](std::size_t off) {
        if (at + off >= rom_bytes) return false;
        return gsr::rom_unpack(rom + at + off, rom_bytes - at - off, out_picture,
                               kPictureBytes) &&
               out_picture->size() == kPictureBytes;
    };
    if (try_at(kColourBytes)) { *out_offset = kColourBytes; return true; }
    // A revision that moved the colours. Nothing below 0x1C0 is considered:
    // 0..223 is what the block holds and what The Lost Age's guard asks for,
    // and this is the one place that decides whether the map is shown at all,
    // so a shorter block would be guesswork rather than a worse map.
    for (std::size_t off = kColourBytes + 2u; off <= 0x800u; off += 2u)
        if (try_at(off)) { *out_offset = off; return true; }
    out_picture->clear();
    return false;
}

// The whole 240x160 picture and the offset its stream was found at,
// unpacked once per ROM. Empty rows when the asset is not this shape.
struct Unpacked {
    std::vector<std::uint8_t> rows;
    std::size_t stream_at = 0;
    std::uint32_t generation = 0;
};

inline const Unpacked& unpacked(const std::uint8_t* rom, std::size_t rom_bytes) {
    static const std::uint8_t* for_rom = nullptr;
    static std::size_t for_bytes = 0;
    static Unpacked out;
    static std::uint32_t generation = 0;
    if (rom == for_rom && rom_bytes == for_bytes) return out;
    for_rom = rom;
    for_bytes = rom_bytes;
    out.rows.clear();
    out.stream_at = 0;
    out.generation = 0;
    std::size_t at = 0, stream_at = 0;
    std::vector<std::uint8_t> picture;
    if (rom && asset_offset(rom, rom_bytes, kAsset, &at) &&
        find_stream(rom, rom_bytes, at, &stream_at, &picture)) {
        out.rows = std::move(picture);
        out.stream_at = stream_at;
        out.generation = ++generation;
    }
    return out;
}

inline const std::vector<std::uint8_t>& map_rows(const std::uint8_t* rom,
                                                 std::size_t rom_bytes,
                                                 std::uint32_t* out_generation = nullptr) {
    const Unpacked& u = unpacked(rom, rom_bytes);
    if (out_generation) *out_generation = u.generation;
    return u.rows;
}

// The map's own colours, carried by the same asset, ahead of the picture. 256
// entries so the panel can index them with any byte; everything the colour
// block does not reach is 0.
//
// Entry 0 is forced to 0 rather than taken from the cartridge (which holds
// 0x42DD there). On a 256-colour background index 0 is transparent, BG2 and
// BG3 are off on this screen, and the game leaves palette entry 0 at 0, so
// what the console shows for index 0 is black. One pixel of the measured map
// uses it.
inline const std::vector<std::uint16_t>& map_palette(const std::uint8_t* rom,
                                                     std::size_t rom_bytes) {
    static const std::uint8_t* for_rom = nullptr;
    static std::size_t for_bytes = 0;
    static std::vector<std::uint16_t> colours;
    if (rom == for_rom && rom_bytes == for_bytes) return colours;
    for_rom = rom;
    for_bytes = rom_bytes;
    colours.clear();
    // The picture decides where the colours end: whatever offset its stream
    // was found at is how many halfwords precede it.
    const Unpacked& u = unpacked(rom, rom_bytes);
    std::size_t at = 0;
    if (u.rows.empty() || !asset_offset(rom, rom_bytes, kAsset, &at)) return colours;
    const std::size_t count = std::min<std::size_t>(u.stream_at / 2u, 256u);
    if (count < 224u) return colours;
    colours.assign(256, 0u);
    for (std::size_t c = 1; c < count; ++c) {
        const std::uint8_t* p = rom + at + c * 2u;
        colours[c] = std::uint16_t(p[0] | (p[1] << 8));
    }
    return colours;
}

inline unsigned reg16(const std::uint8_t* io, unsigned at) {
    return unsigned(io[at]) | (unsigned(io[at + 1]) << 8);
}

// The map screen's registers: mode 0, BG1 on in 256 colours, BG2 and BG3 off,
// no window, on the world map (EWRAM+0x408 == 2). The menu opened on the
// world map is DISPCNT 0x1F40, which has BG2 and BG3 on, so it is excluded --
// the same discriminator tla_flat_map.h uses.
inline bool is_map_screen(const std::uint8_t* io, std::size_t io_bytes,
                          const std::uint8_t* ewram, std::size_t ewram_bytes) {
    if (!io || !ewram || io_bytes < 0x58u || ewram_bytes < 0x40000u) return false;
    if (reg16(ewram, kMapNumber) != kWorldMapNumber) return false;
    const unsigned dispcnt = reg16(io, 0);
    return (dispcnt & 7u) == 0u && (dispcnt & 0x0200u) && !(dispcnt & 0x0C00u) &&
           !(dispcnt & 0xE000u) && (reg16(io, 0x0Au) & 0x80u);
}

}  // namespace tbs_flat_map
