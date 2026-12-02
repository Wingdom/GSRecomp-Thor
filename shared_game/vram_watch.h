#pragma once

// GSR_VRAM_WATCH: a research switch that reports how graphics reach video
// memory. One copy for both games.
//
// Why it exists. The bottom screen's party panel wants the menu portraits,
// and they are the one part of it that is genuinely reverse engineering: the
// picture in video memory is not a byte-copy of anything in the cartridge, in
// any of five codecs or eight needle forms
// (thor/notes/2026-12-01-status-panel.md section 3b). So the question moved
// from "where is the asset" to "what writes it", and this answers that.
//
// What it already established, on The Lost Age:
//   - g_runtime_mem_write_observer fires for EVERY CPU store, because
//     arm_codegen.cpp emits runtime_trace_event(RUNTIME_TRACE_MEM_WRITE, ...)
//     ahead of every generated store with no per-site opt-in. Proven, not
//     assumed: it catches stores made by code running from IWRAM.
//   - Almost nothing reaches object video memory as a store -- two in 300
//     frames, an IWRAM routine clearing a field sprite.
//   - Graphics arrive by DMA3 from EWRAM staging buffers, so the chain is
//     ROM -> unpack -> EWRAM -> DMA -> VRAM and a DMA's source names a
//     staging buffer rather than the cartridge.
//
// Values: "0" or unset is off; "1" watches all of object video memory;
// "<hex>:<bytes>" narrows it to one range. **Only an exact "0" is off** -- the
// usual `value[0] == '0'` shorthand would reject the hex range this variable
// normally takes, which cost a pair of runs that silently watched nothing.
//
// Both games install it from their present hook, which is the one place that
// certainly runs every frame; the engine's own function_entry_observer is
// gated on the ROM's SHA-1 and did not fire.

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "gba_bus.h"
#include "runtime.h"
#include "runtime_arm.h"
#include "runtime_bus_bridge.h"

namespace gsr::vram_watch {

constexpr std::uint32_t kObjFrom = 0x06010000u, kObjTo = 0x06018000u;
constexpr std::uint32_t kDmaFrom = 0x040000B0u, kDmaTo = 0x040000E0u;

struct Range { std::uint32_t from, to; };

inline Range& range() {
    static Range r = [] {
        const char* e = std::getenv("GSR_VRAM_WATCH");
        if (e != nullptr && std::strchr(e, ':') != nullptr) {
            const std::uint32_t from = std::strtoul(e, nullptr, 0);
            const std::uint32_t bytes =
                std::strtoul(std::strchr(e, ':') + 1, nullptr, 0);
            if (from >= 0x06000000u && bytes != 0u) return Range{from, from + bytes};
        }
        return Range{kObjFrom, kObjTo};
    }();
    return r;
}

// A transfer INTO video memory, reported on the destination rather than on
// the instruction: one routine serves many destinations, and keying on the PC
// hides every transfer after its first.
//
// Triggered on the COUNT/CONTROL word, not the destination. The registers are
// written source, destination, then control, so the control write is the
// first moment all three are set -- at the destination write the count still
// belongs to the previous transfer. That matters because the count is what
// says how much to keep.
//
// With GSR_VRAM_DUMP=<dir> each transfer into object video memory also has
// its SOURCE bytes written out, which is the staged form the cartridge
// actually packs -- the thing every needle so far has missed, because they
// were all taken from video memory after the transfer.
inline void dump_source(std::uint32_t src, std::uint32_t dst, std::uint32_t bytes) {
    static const char* dir = std::getenv("GSR_VRAM_DUMP");
    if (dir == nullptr || dir[0] == '\0' || bytes == 0u || bytes > 0x4000u) return;
    gba::GbaBus* b = gbarecomp::active_bus();
    if (b == nullptr) return;
    char path[512];
    std::snprintf(path, sizeof(path), "%s/dma_%08X_from_%08X.bin", dir, dst, src);
    std::FILE* f = std::fopen(path, "wb");
    if (f == nullptr) return;
    for (std::uint32_t i = 0; i < bytes; ++i) {
        const std::uint8_t byte = b->read8(src + i);
        std::fwrite(&byte, 1, 1, f);
    }
    std::fclose(f);
    std::fprintf(stderr, "[vram-write]   wrote %u bytes of source to %s\n", bytes, path);
}

inline void note_dma(std::uint32_t pc, std::uint32_t addr, std::uint32_t value) {
    // **Triggered on the DESTINATION write**, which is the only field every
    // routine here writes as a plain 32-bit store. Two other triggers were
    // tried and both reported nothing: the count/control word (some routines
    // arm the channel with a 16-bit write to its high halfword instead) and
    // the control word with an enable-bit check (an immediate transfer runs
    // as soon as it is armed and the engine clears the bit again, so it has
    // always gone by the time this observer reads it back). The destination
    // write catches them all, at the cost of not knowing the length -- which
    // is why the dump takes a fixed slot rather than the real count.
    if ((addr - kDmaFrom) % 12u != 4u) return;
    if (value < 0x06000000u || value >= kObjTo) return;
    const std::uint32_t dst = value;
    const std::uint32_t channel = (addr - kDmaFrom) / 12u;
    gba::GbaBus* bus = gbarecomp::active_bus();
    if (bus == nullptr) return;
    const std::uint32_t src = bus->read32(kDmaFrom + channel * 12u);
    constexpr std::uint32_t bytes = 1024u;   // one sprite slot, not the count
    // Keyed on all three of pc, source and destination, and capped high:
    // a narrower key and a 64-entry cap between them hid the transfers that
    // matter, which arrive after a long run of fills and background uploads.
    static std::array<std::uint64_t, 512> seen{};
    static unsigned n = 0;
    const std::uint64_t key =
        (std::uint64_t(pc) << 40) ^ (std::uint64_t(src) << 8) ^ dst;
    for (unsigned i = 0; i < n; ++i) if (seen[i] == key) return;
    if (n >= seen.size()) return;
    seen[n++] = key;
    char where[32];
    if (dst >= kObjFrom)
        std::snprintf(where, sizeof(where), "obj tile %u", (dst - kObjFrom) / 32u);
    else
        std::snprintf(where, sizeof(where), "bg +%05X", dst - 0x06000000u);
    std::fprintf(stderr,
                 "[vram-write] DMA%u -> %08X (%s)  src=%08X%s  pc=%08X\n",
                 channel, dst, where, src,
                 src >= 0x08000000u ? "  <-- ROM"
                 : src >= 0x02000000u && src < 0x02040000u ? "  (ewram staging)"
                                                           : "", pc);
    // Who asked for it. pc is a generic copier shared by everything, so the
    // useful address is its CALLER: the link register, plus the first few
    // saved words of the stack, which is where a routine's own return address
    // sits once the copier has pushed. Naming that routine is what would let
    // the panel CALL it rather than hunt for an asset -- the pattern
    // retreat_travel.cpp already uses to drive the game's own code.
    if (dst >= kObjFrom) {
        std::fprintf(stderr, "[vram-write]   lr=%08X  sp=%08X  stack:",
                     g_cpu.R[14], g_cpu.R[13]);
        for (unsigned i = 0; i < 8u; ++i) {
            const std::uint32_t w = bus->read32(g_cpu.R[13] + i * 4u);
            if (w >= 0x08000000u && w < 0x0A000000u)
                std::fprintf(stderr, " [+%02X]=%08X", i * 4u, w);
        }
        std::fprintf(stderr, "\n");
    }
    if (dst >= kObjFrom) dump_source(src, dst, bytes);
}

inline void observe(std::uint32_t pc, std::uint32_t addr, std::uint32_t value,
                    std::uint32_t width) {
    if (addr >= kDmaFrom && addr < kDmaTo) { note_dma(pc, addr, value); return; }
    const Range r = range();
    if (addr < r.from || addr >= r.to) return;
    static std::array<std::uint32_t, 64> seen{};
    static unsigned n = 0;
    for (unsigned i = 0; i < n; ++i) if (seen[i] == pc) return;
    if (n >= seen.size()) return;
    seen[n++] = pc;
    std::fprintf(stderr,
                 "[vram-write] store pc=%08X addr=%08X width=%u value=%08X"
                 "  (obj tile %u)\n",
                 pc, addr, width, value,
                 addr >= kObjFrom ? (addr - kObjFrom) / 32u : 0u);
}

// GSR_PC_WATCH=<hex>[,<hex>...]: report the first entry to each of these
// guest routines, with its arguments. The engine's function_entry_observer is
// gated on the ROM's SHA-1 and The Broken Seal installs one
// (golden_sun_function_entry_observer), so for that game this is how a
// routine's inputs are read -- which is what the portrait work needs next:
// the codec pointer at [0x03001F14] and the asset pointer at [arg0 + 0x604].
inline void on_entry(std::uint32_t pc) {
    static const std::array<std::uint32_t, 8> wanted = [] {
        std::array<std::uint32_t, 8> out{};
        const char* e = std::getenv("GSR_PC_WATCH");
        if (e == nullptr) return out;
        unsigned n = 0;
        for (const char* p = e; *p != '\0' && n < out.size();) {
            out[n++] = std::uint32_t(std::strtoul(p, nullptr, 0));
            const char* comma = std::strchr(p, ',');
            if (comma == nullptr) break;
            p = comma + 1;
        }
        return out;
    }();
    if (wanted[0] == 0u) return;
    bool match = false;
    for (std::uint32_t a : wanted) if (a != 0u && a == pc) { match = true; break; }
    if (!match) return;
    static std::array<std::uint32_t, 8> said{};
    static unsigned n = 0;
    for (unsigned i = 0; i < n; ++i) if (said[i] == pc) return;
    if (n >= said.size()) return;
    said[n++] = pc;
    gba::GbaBus* b = gbarecomp::active_bus();
    std::fprintf(stderr,
                 "[pc-watch] %08X  r0=%08X r1=%08X r2=%08X r3=%08X\n",
                 pc, g_cpu.R[0], g_cpu.R[1], g_cpu.R[2], g_cpu.R[3]);
    if (b == nullptr) return;
    // The two the portrait work wants: the codec function pointer, and the
    // asset pointer the worker reads out of its context at +0x604.
    std::fprintf(stderr, "[pc-watch]   [0x03001F14]=%08X", b->read32(0x03001F14u));
    const std::uint32_t ctx = g_cpu.R[0];
    if ((ctx >> 24) == 0x02u || (ctx >> 24) == 0x03u)
        std::fprintf(stderr, "  [r0+0x604]=%08X", b->read32(ctx + 0x604u));
    std::fprintf(stderr, "\n");
}

inline void install() {
    static const bool done = [] {
        const char* e = std::getenv("GSR_VRAM_WATCH");
        if (e == nullptr || e[0] == '\0' || std::strcmp(e, "0") == 0) return false;
        g_runtime_mem_write_observer = observe;
        const Range r = range();
        std::fprintf(stderr, "[vram-write] watching %08X..%08X and the DMA registers\n",
                     r.from, r.to);
        return true;
    }();
    (void)done;
}

}  // namespace gsr::vram_watch
