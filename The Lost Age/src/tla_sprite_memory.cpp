// Golden Sun: The Lost Age -- a second sprite page for the people on the
// field in the expanded view (FACTS.md "OBJ tile allocator").
//
// How the game allocates sprite memory. It hands out its 32 KB of sprite
// memory through 0x080142D4 (owner r0, bytes r1):
//   - a first fit, 0x08014174,
//   - over a 0x200-byte block map at 0x02003410 (64 bytes a block, 0xFF free,
//     else the owner),
//   - with the grant kept in the owner table 0x020036E0 (96 x {u16 bytes,
//     u16 byte offset}).
// In the widened view the people in the margins take that memory too. Madra
// filled it to 506 of 512 blocks, and the menu icons and dialogue portrait
// asked next got nothing.
//
// What we do instead. The character builder's own request (0x08021FA2,
// returning to 0x08021FA5) is granted from the engine's second page
// (gba_bus.h set_obj_extra, byte offsets 0x8000..0xFFFF, tiles 0x400..0x7FF).
// Menus, portraits, spells and shadows therefore keep the console's 32 KB.
// The grant lives only in the owner table, as any other, so freeing, room
// changes and save states need nothing more.
// The builder copies the artwork to 0x06010000 + offset (0x08021FA4) and keeps
// the tile's low 10 bits in the sprite (`ands` 0x3FF, 0x08021FC4). The
// renderer gets bit 10 back from the sprite's record
// (tla_sprite_memory_tile).
//
// Inert in the console's 240x160 view, on the console compositor, and with
// the launcher's "Console sprite memory".
//
// Custom Battle Mode's crowded fights (in the Broken Seal, big monsters plus
// the party fill the 32 KB). A fighter request that the console cannot grant
// (0x080142D4 returns 0) is granted from the page instead, in any view, as The
// Broken Seal does (its battle_sprite_memory.h).
// Battles note no placements, so the builder's 8bpp record (attr0 copy at +4,
// tile at +8) carries the page in attr2 bit 15 (sprites::kPageMarker, unused
// palette bits for 8bpp). It is marked at the builder's scratch free
// 0x08013164, called from 0x08021FDC (record still in r7). The game copies it
// into OAM.

#include "tla_rom_version.h"
#include <cstdint>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "gba_bus.h"
#include "runtime.h"
#include "runtime_arm.h"
#include "runtime_bus_bridge.h"
#include "tla.h"
#include "../../shared_game/battle_sprite_memory.h"
#include "../../shared_game/custom_battle.h"

namespace {

constexpr std::uint32_t kOwnerTable = 0x020036E0u;
constexpr std::uint32_t kBlockMap = 0x02003410u;
constexpr std::uint32_t kMapNumber = 0x02000428u;
constexpr unsigned kOwners = 0x60, kBlocks = 0x200, kBlockBytes = 64;
// The page's byte offsets: after the console's 32 KB, up to the owner
// table's "none" value 0xFFFF.
constexpr std::uint32_t kPageStart = 0x8000u, kPageEnd = 0x10000u;
// 0x080142D4 after its first fit: `cmp r5, #-1; beq` returns 0 (no tile).
// r5 the offset or -1, r6 bytes, r7 the owner's table entry; the caller's
// return address is at sp + 16 (`push {r5-r7, lr}`, `push {r8}`).
const std::uint32_t kAllocResult = TLA_ROM(0x0801431Au);
const std::uint32_t kAllocEntry = TLA_ROM(0x080142D4u);
const std::uint32_t kBuilderReturn = TLA_ROM(0x08021FA5u);
const std::uint32_t kScratchFreePc = TLA_ROM(0x08013164u);
const std::uint32_t kBuilderFreeReturn = TLA_ROM(0x08021FE0u);
constexpr std::uint32_t kRecordAttr0 = 4u, kRecordAttr2 = 8u, kRecordOwner = 0x10u;
constexpr std::uint16_t k8bpp = 0x2000u;
namespace sprites = gsr::custom_battle::sprites;

bool g_on = false;        // granting from the page this frame
unsigned g_peak = 0;      // most page blocks in use at once this session
unsigned g_logged_map = 0xFFFFu;  // full-page / full-console notes, once a map

gba::GbaBus* bus() { return gbarecomp::active_bus(); }

bool trace_enabled() {
    static const bool on = [] {
        const char* e = std::getenv("TLA_SPRITE_MEMORY_TRACE");
        return e && e[0] && e[0] != '0';
    }();
    return on;
}

// Log allocator results after our branch hook has made its decision. This
// catches creation before an F12 history starts, without dumping artwork.
struct AllocationTrace {
    gba::GbaBus& b;
    unsigned owner;
    std::uint32_t bytes, caller;
    bool enabled = trace_enabled();
    ~AllocationTrace() {
        if (!enabled) return;
        std::fprintf(stderr,
            "[sprite-alloc] map=%u owner=%u bytes=%u caller=%08X "
            "previous=%u:%04X result=%08X source=%08X\n",
            static_cast<unsigned>(b.read16(kMapNumber)), owner, bytes, caller,
            static_cast<unsigned>(b.read16(kOwnerTable + owner * 4u)),
            static_cast<unsigned>(b.read16(kOwnerTable + owner * 4u + 2u)),
            g_cpu.R[5], g_cpu.R[8]);
    }
};

void trace_record(gba::GbaBus& b, unsigned owner, std::uint32_t record,
                  std::uint16_t attr2) {
    if (!trace_enabled() || owner >= kOwners) return;
    struct Seen {
        std::uint32_t record = 0, grant = 0;
        std::uint16_t attr2 = 0, map = 0;
    };
    static std::array<Seen, kOwners> seen{};
    const std::uint32_t grant = b.read32(kOwnerTable + owner * 4u);
    const std::uint16_t map = b.read16(kMapNumber);
    auto& last = seen[owner];
    if (last.record == record && last.grant == grant &&
        last.attr2 == attr2 && last.map == map) return;
    last = {record, grant, attr2, map};
    std::fprintf(stderr,
        "[sprite-tile] map=%u owner=%u record=%08X attr2=%04X "
        "grant=%u:%04X\n", static_cast<unsigned>(map), owner, record,
        static_cast<unsigned>(attr2), grant & 0xFFFFu, grant >> 16);
}

// TLA_PORTRAIT_TRACE=1: at the allocator's result, with the character
// builder as the caller, print every register the builder still owns. The
// builder copies the artwork to 0x06010000 + offset immediately after this
// call returns (0x08021FA4, this file's header), so whatever it copies FROM
// is live in one of them -- and 0x08021FA4 itself cannot be hooked, because
// the engine's observer fires at function entries and that address is in the
// middle of one.
//
// The allocator's prologue is `push {r5-r7, lr}` then `push {r8}`, which the
// branch hook already relies on (caller at sp+16, the builder's record at
// sp+12), so the builder's r5..r8 come off the stack and r4 and r9..r12 are
// still live. ROM pointers are flagged, since the asset is what we are after.
void portrait_trace(gba::GbaBus& b, unsigned owner, std::uint32_t bytes) {
    static const bool on = [] {
        const char* e = std::getenv("TLA_PORTRAIT_TRACE");
        return e && e[0] && e[0] != '0';
    }();
    if (!on) return;
    const std::uint32_t sp = g_cpu.R[13];
    const std::uint32_t saved[4] = {           // as the two pushes left them
        b.read32(sp + 0u),                     // builder r8
        b.read32(sp + 4u),                     // builder r5
        b.read32(sp + 8u),                     // builder r6
        b.read32(sp + 12u),                    // builder r7
    };
    std::fprintf(stderr, "[portrait] owner=%u bytes=%u offset=%08X\n",
                 owner, bytes, g_cpu.R[5]);
    const auto show = [&](const char* name, std::uint32_t v) {
        const char* where = "";
        if (v >= 0x08000000u && v < 0x0A000000u) where = "  <-- ROM";
        else if (v >= 0x02000000u && v < 0x02040000u) where = "  (ewram)";
        else if (v >= 0x03000000u && v < 0x03008000u) where = "  (iwram)";
        else if (v >= 0x06000000u && v < 0x06018000u) where = "  (vram)";
        std::fprintf(stderr, "[portrait]   %-10s %08X%s\n", name, v, where);
    };
    show("r4", g_cpu.R[4]);
    show("saved r5", saved[1]);
    show("saved r6", saved[2]);
    show("saved r7", saved[3]);
    show("saved r8", saved[0]);
    for (int i = 9; i <= 12; ++i) {
        char name[8];
        std::snprintf(name, sizeof(name), "r%d", i);
        show(name, g_cpu.R[i]);
    }
    // No register holds the artwork: the builder reaches it through the two
    // records it was given (r7 at a 0x38 stride, r6 at 0x18). Walk both for
    // words that point into the cartridge -- one of them is the asset.
    const auto words = [&](const char* what, std::uint32_t at, unsigned n) {
        if ((at >> 24) != 0x02u && (at >> 24) != 0x03u) return;
        std::fprintf(stderr, "[portrait]   %s %08X:", what, at);
        for (unsigned i = 0; i < n; ++i) {
            const std::uint32_t v = b.read32(at + i * 4u);
            if (v >= 0x08000000u && v < 0x0A000000u)
                std::fprintf(stderr, " [+%02X]=%08X*", i * 4u, v);
        }
        std::fprintf(stderr, "\n");
    };
    words("via r7", saved[3], 16);
    words("via r6", saved[2], 8);
}

// TLA_VRAM_WATCH=1: every CPU store into object video memory, reported once
// per distinct instruction PC with the first address it wrote. This is the
// instruction-level question the portrait hunt was left with -- what puts the
// face at tile 412, given that the sprite builder demonstrably does not
// (TLA_PORTRAIT_TRACE above, and thor/notes/2026-12-01-status-panel.md).
//
// g_runtime_mem_write_observer is the right hook because arm_codegen.cpp
// emits runtime_trace_event(RUNTIME_TRACE_MEM_WRITE, ...) **before every
// generated store**, unconditionally -- there is no per-site opt-in to miss.
// Nothing else in either game installs it. Silence therefore means the copy
// is not CPU stores at all but a DMA, which is itself the answer and sends
// the next step to the DMA registers.
//
// TLA_VRAM_WATCH=<hex>:<bytes> narrows it to one range; the default is the
// whole of object video memory, because a fresh run need not place the
// portrait at the same offset the measured savestate did.
void vram_watch(std::uint32_t pc, std::uint32_t addr, std::uint32_t value,
                std::uint32_t width) {
    struct Range { std::uint32_t from, to; };
    static const Range range = [] {
        const char* e = std::getenv("TLA_VRAM_WATCH");
        if (e && std::strchr(e, ':')) {
            const std::uint32_t from = std::strtoul(e, nullptr, 0);
            const std::uint32_t bytes = std::strtoul(std::strchr(e, ':') + 1, nullptr, 0);
            if (from >= 0x06000000u && bytes) return Range{from, from + bytes};
        }
        return Range{0x06010000u, 0x06018000u};   // object video memory
    }();
    // The DMA registers, because almost nothing reaches object video memory
    // as CPU stores: 300 frames of the menu with its selection moving gave
    // exactly two, both from an IWRAM routine clearing a field sprite. A
    // transfer whose destination lands in the watched range prints its source
    // as well, which is the asset.
    if (addr >= 0x040000B0u && addr < 0x040000E0u) {
        // A transfer INTO video memory is the one that matters, so it is
        // reported on its own terms: keyed on the destination rather than on
        // the instruction, because one routine serves many destinations and
        // keying on the PC hides every transfer after the first.
        if ((addr - 0x040000B0u) % 12u == 4u && value >= 0x06000000u &&
            value < 0x06018000u) {
            static std::array<std::uint64_t, 48> dst_seen{};
            static unsigned dst_n = 0;
            const std::uint64_t key = (std::uint64_t(pc) << 32) | value;
            for (unsigned i = 0; i < dst_n; ++i) if (dst_seen[i] == key) return;
            if (dst_n < dst_seen.size()) {
                dst_seen[dst_n++] = key;
                const std::uint32_t channel = (addr - 0x040000B0u) / 12u;
                const std::uint32_t src_reg = 0x040000B0u + channel * 12u;
                std::uint32_t src = 0;
                if (gba::GbaBus* b = bus()) src = b->read32(src_reg);
                char where[32];
                if (value >= 0x06010000u)
                    std::snprintf(where, sizeof(where), "obj tile %u",
                                  (value - 0x06010000u) / 32u);
                else
                    std::snprintf(where, sizeof(where), "bg +%05X",
                                  value - 0x06000000u);
                std::fprintf(stderr,
                    "[vram-write] DMA%u -> %08X (%s)  src=%08X%s  pc=%08X\n",
                    channel, value, where, src,
                    src >= 0x08000000u ? "  <-- ROM"
                                       : src >= 0x02000000u && src < 0x02040000u
                                             ? "  (ewram staging)" : "", pc);
            }
            return;
        }
        static std::array<std::uint64_t, 64> dma_seen{};
        static unsigned dma_n = 0;
        const std::uint64_t key = (std::uint64_t(pc) << 32) | addr;
        for (unsigned i = 0; i < dma_n; ++i) if (dma_seen[i] == key) return;
        if (dma_n >= dma_seen.size()) return;
        dma_seen[dma_n++] = key;
        const char* which = "?";
        switch ((addr - 0x040000B0u) / 12u) {
            case 0: which = "dma0"; break;
            case 1: which = "dma1"; break;
            case 2: which = "dma2"; break;
            default: which = "dma3"; break;
        }
        const unsigned field = (addr - 0x040000B0u) % 12u;
        const char* what = field == 0 ? "src" : field == 4 ? "dst"
                         : field == 8 ? "count/ctl" : "mid";
        std::fprintf(stderr, "[vram-write] %s %-9s pc=%08X addr=%08X value=%08X\n",
                     which, what, pc, addr, value);
        return;
    }
    if (addr < range.from || addr >= range.to) return;
    static std::array<std::uint32_t, 64> seen{};
    static unsigned n = 0;
    for (unsigned i = 0; i < n; ++i) if (seen[i] == pc) return;
    if (n >= seen.size()) return;
    seen[n++] = pc;
    std::fprintf(stderr,
        "[vram-write] pc=%08X addr=%08X width=%u value=%08X  (tile %u)\n",
        pc, addr, width, value, (addr - 0x06010000u) / 32u);
}

// Installed from both the branch hook and the restore, because the engine's
// function_entry_observer is gated on the ROM's SHA-1 and did not fire here;
// a one-shot from somewhere that demonstrably runs is what this needs.
void install_vram_watch() {
    static const bool done = [] {
        const char* e = std::getenv("TLA_VRAM_WATCH");
        // Only an exact "0" is off: the usual `e[0] == '0'` shorthand would
        // reject the hex range this variable is normally set to, which is
        // precisely the value that matters.
        if (!e || !e[0] || std::strcmp(e, "0") == 0) return false;
        g_runtime_mem_write_observer = vram_watch;
        std::fprintf(stderr, "[vram-write] watching\n");
        return true;
    }();
    (void)done;
}

std::uint32_t round_up(std::uint32_t bytes) {
    return (bytes + kBlockBytes - 1) / kBlockBytes * kBlockBytes;
}

// The page's live grants are the owner table's entries past the console's
// 32 KB (a released entry holds bytes <= 0x10 or offset 0xFFFF).
bool page_grant(gba::GbaBus& b, unsigned owner, std::uint32_t* from,
                std::uint32_t* to) {
    const std::uint32_t entry = kOwnerTable + owner * 4u;
    const std::uint32_t bytes = b.read16(entry), offset = b.read16(entry + 2u);
    if (bytes <= 0x10u || offset == 0xFFFFu || offset < kPageStart) return false;
    *from = offset;
    *to = offset + round_up(bytes);
    return true;
}

// Keep a shrinking field picture at its existing page address.
// The console allocator otherwise frees any differently-sized grant before its
// first fit (080142FA..08014312). Icon uploads can discard the returned tile,
// relying on that first fit reusing the address. With our page they instead
// land back in console memory. A measured case replaces 256 bytes at 8600 with
// the 128-byte apple at 2280, leaving its sprite pointing at tile 030.
// Resizing the live grant before the size comparison takes the game's existing
// equal-size reuse path. The smaller grant also releases its unused page
// blocks automatically.
void preserve_page_shrink(gba::GbaBus& b) {
    const unsigned owner = g_cpu.R[0];
    const std::uint32_t bytes = g_cpu.R[1];
    if (!b.obj_extra() || owner >= kOwners || bytes <= 0x10u || bytes > 0x2000u ||
        b.read16(kMapNumber) <= 1u || b.read32(kTlaBattleSlot) != 0u)
        return;
    const std::uint32_t entry = kOwnerTable + owner * 4u;
    std::uint32_t from = 0, to = 0;
    if (bytes < b.read16(entry) && page_grant(b, owner, &from, &to) &&
        to <= kPageEnd)
        b.write16(entry, static_cast<std::uint16_t>(bytes));
}

// A Custom Battle fight: battle running, the arena flag set and the switch
// on.
bool crowded_fight(gba::GbaBus& b) {
    return b.read32(kTlaBattleSlot) != 0u &&
           ((b.read8(gsr::custom_battle::kFlags + (gsr::custom_battle::kArenaFlag >> 3)) >>
             (gsr::custom_battle::kArenaFlag & 7u)) & 1u) &&
           gbarecomp::game_option_get(gsr::custom_battle::kOptionKey, gsr::custom_battle::kOptionDefault) != 0;
}

// First fit in the page, every other owner's grant excluded; -1 when full.
// `used` gets the page bytes already granted.
std::int32_t page_first_fit(gba::GbaBus& b, unsigned skip, std::uint32_t bytes,
                            std::uint32_t* used) {
    *used = 0;
    std::uint32_t from[kOwners], to[kOwners];
    unsigned n = 0;
    for (unsigned owner = 0; owner < kOwners; ++owner)
        if (owner != skip && page_grant(b, owner, &from[n], &to[n])) {
            *used += to[n] - from[n];
            ++n;
        }
    const std::uint32_t need = round_up(bytes);
    for (std::uint32_t at = kPageStart; at + need <= kPageEnd;) {
        std::uint32_t clash = 0;
        for (unsigned i = 0; i < n; ++i)
            if (at < to[i] && from[i] < at + need && to[i] > clash) clash = to[i];
        if (!clash) return static_cast<std::int32_t>(at);
        at = clash;
    }
    return -1;
}

void note_once(gba::GbaBus& b, const char* what, unsigned owner,
               std::uint32_t bytes, std::uint32_t caller) {
    const unsigned map = b.read16(kMapNumber);
    if (map == g_logged_map) return;
    g_logged_map = map;
    std::fprintf(stderr,
                 "[sprite-memory] map %u: %s (owner 0x%02X, %u bytes, "
                 "caller 0x%08X)\n",
                 map, what, owner, bytes, caller);
}

}  // namespace

int tla_sprite_memory_branch(std::uint32_t pc, std::uint32_t original,
                             std::uint32_t* out_decision) {
    install_vram_watch();
    if (pc != kAllocResult) return -1;
    gba::GbaBus* b = bus();
    if (!b) return 0;
    const std::uint32_t entry = g_cpu.R[7];
    const unsigned owner = (entry - kOwnerTable) / 4u;
    const std::uint32_t bytes = g_cpu.R[6];
    const std::uint32_t caller = b->read32(g_cpu.R[13] + 16u);
    if (entry < kOwnerTable || owner >= kOwners) return 0;
    const AllocationTrace allocation_trace{*b, owner, bytes, caller};
    if (caller == kBuilderReturn) portrait_trace(*b, owner, bytes);
    // Battles build their fighters with the same builder, but only field
    // sprites tell the renderers their page (measured: the party
    // and King Scorpion granted 0x8000..0xBFFF, drawn from the console's).
    const bool field = b->read16(kMapNumber) > 1u && b->read32(kTlaBattleSlot) == 0u;
    if (caller == kBuilderReturn && original && crowded_fight(*b)) {
        std::uint32_t used = 0;
        const std::int32_t at = page_first_fit(*b, owner, bytes, &used);
        if (at < 0) {
            note_once(*b, "second sprite page full in battle", owner, bytes, caller);
            return 0;
        }
        b->set_obj_extra(true);
        g_cpu.R[5] = static_cast<std::uint32_t>(at);
        *out_decision = 0u;
        return 1;
    }
    if (caller != kBuilderReturn || !g_on || !field) {
        // Measure whether the console's 32 KB still runs out.
        if (original && g_on) note_once(*b, "console sprite memory full", owner, bytes, caller);
        return 0;
    }
    // An equal-size grant the game reuses stays where it is: moving it every
    // pass left OAM pointing at the last frame's spot, which the next owner
    // had taken (seen with Felix in sand: the sand sprites hopped
    // round the page every frame).
    if (b->read16(entry) == bytes && b->read16(entry + 2u) == g_cpu.R[5])
        return 0;
    // A sprite object whose second sprite (record + 0x1C, attr2 at +0x24)
    // already shows the console tile this owner reserved stays in console
    // memory. That copy keeps only 10 bits and would read other art once the
    // first moved.
    // The routine 0x08022D40 reserves 0 bytes (return 0x08022D97) and sets
    // +0x24 to the shared shadow tile (0x08022E64). Growth's sparkles then
    // copy their own tile over it (0x080DDCC2) before the builder asks.
    // People keep the shadow tile.
    // Measured on a saved state (map 107): +0x24 = 0x0910 against reservation
    // 0x2200 for every sparkle. Drawn from the page, they showed orange
    // stripes.
    // The builder's record is its r7, pushed at sp + 12 (see kAllocResult).
    {
        const std::uint32_t record = b->read32(g_cpu.R[13] + 12u);
        const std::uint32_t reserved = b->read16(entry + 2u);
        if (((record >> 24) == 0x02u || (record >> 24) == 0x03u) &&
            reserved < kPageStart &&
            (b->read16(record + 0x24u) & 0x3FFu) == reserved / 32u)
            return 0;
    }
    std::uint32_t used = 0;
    const std::int32_t at = page_first_fit(*b, owner, bytes, &used);
    if (at < 0) {
        note_once(*b, "second sprite page full", owner, bytes, caller);
        return 0;  // the console's grant (or none), as before
    }
    // Hand back the console blocks the first fit just took for this owner;
    // its earlier grant was released before the first fit ran.
    if (!original)
        for (unsigned i = 0; i < kBlocks; ++i)
            if (b->read8(kBlockMap + i) == owner) b->write8(kBlockMap + i, 0xFFu);
    g_cpu.R[5] = static_cast<std::uint32_t>(at);
    const unsigned in_use = (used + round_up(bytes)) / kBlockBytes;
    if (in_use > g_peak) {
        g_peak = in_use;
        std::fprintf(stderr,
                     "[sprite-memory] map %u: second page peak %u of %u blocks "
                     "(%u tiles)\n",
                     static_cast<unsigned>(b->read16(kMapNumber)), in_use,
                     (kPageEnd - kPageStart) / kBlockBytes, in_use * 2u);
    }
    *out_decision = 0u;  // not taken: the grant is stored and returned
    return 1;
}

bool tla_sprite_memory_frame(bool expanded) {
    static const bool off = [] {
        const char* e = std::getenv("TLA_CONSOLE_SPRITE_MEMORY");
        return e && e[0] && e[0] != '0';
    }();
    gba::GbaBus* b = bus();
    if (!b) return false;
    g_on = expanded && !off;
    // Once on, the page stays mapped so earlier grants keep their artwork.
    // The renderers keep asking while the page is mapped, grants or not:
    // OAM shows the people for a frame after a menu opens or closes and
    // releases every grant (measured).
    if (g_on) b->set_obj_extra(true);
    return b->obj_extra();
}

int tla_sprite_memory_tile(std::uint32_t record, std::uint16_t attr2) {
    gba::GbaBus* b = bus();
    if (!b || ((record >> 24) != 0x02u && (record >> 24) != 0x03u)) return -1;
    const unsigned owner = b->read8(record + 0x10u);
    trace_record(*b, owner, record, attr2);
    std::uint32_t from = 0, to = 0;
    if (owner >= kOwners || !page_grant(*b, owner, &from, &to)) return -1;
    // The sprite's 10 bits must fall inside its owner's grant.
    const unsigned tile = 0x400u | (attr2 & 0x3FFu);
    return tile >= from / 32u && tile < to / 32u ? static_cast<int>(tile) : -1;
}

// Keep a shrinking field grant stable before allocation. At the fighter
// builder's scratch free, mark its 8bpp record with the granted page.
void tla_sprite_memory_on_entry(std::uint32_t pc) {
    install_vram_watch();
    if (pc == kAllocEntry) {
        if (gba::GbaBus* b = bus()) preserve_page_shrink(*b);
        return;
    }
    if (pc != kScratchFreePc || (g_cpu.R[14] & ~1u) != kBuilderFreeReturn) return;
    gba::GbaBus* b = bus();
    if (!b || b->read32(kTlaBattleSlot) == 0u) return;
    const std::uint32_t record = g_cpu.R[7];
    if ((record >> 24) != 0x02u && (record >> 24) != 0x03u) return;
    if (!(b->read16(record + kRecordAttr0) & k8bpp)) return;
    const unsigned owner = b->read8(record + kRecordOwner);
    std::uint32_t from = 0, to = 0;
    if (owner >= kOwners) return;
    const std::uint16_t attr2 = b->read16(record + kRecordAttr2);
    if (page_grant(*b, owner, &from, &to))
        b->write16(record + kRecordAttr2, attr2 | sprites::kPageMarker);
    else if (b->obj_extra())
        b->write16(record + kRecordAttr2, attr2 & ~sprites::kPageMarker);
}

int tla_sprite_memory_battle_tile(std::uint16_t attr0, std::uint16_t attr2) {
    gba::GbaBus* b = bus();
    return b && b->read32(kTlaBattleSlot) != 0u ? sprites::tile(attr0, attr2) : -1;
}

void tla_sprite_memory_restore() {
    install_vram_watch();
    // A state can hold page grants before this process has granted any.
    gba::GbaBus* b = bus();
    if (!b) return;
    std::uint32_t from = 0, to = 0;
    for (unsigned owner = 0; owner < kOwners; ++owner)
        if (page_grant(*b, owner, &from, &to)) {
            b->set_obj_extra(true);
            return;
        }
}
