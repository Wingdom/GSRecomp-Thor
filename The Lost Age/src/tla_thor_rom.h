#pragma once

// GSRecomp-Thor: the fork's own ROM addresses and text IDs for the romhacks
// (tla_thor_rom_addresses.inc), and the one per-revision gate for what they serve.
//
// tla_rom::address() and tla_rom::text() ask thor::rom() and thor::text()
// only when upstream's table has no row, so USA and everything upstream maps
// are unchanged. A revision whose fork column is not measured is not
// `measured()`: its runner leaves the sites
// that need these addresses alone and turns bottom-screen touch off, so the
// game plays with buttons and the panel still draws.

#include <cstdint>
#include <cstring>

#include "tla_rom_version.h"

namespace tla_rom::thor {

// The loaded revision's code ("en", "rl", ...), from the SHA-1 the game
// library was generated from.
inline const char* revision_code() {
    struct Revision { const char* code; const char* sha1; };
    static constexpr Revision kRevisions[] = {
#define GSR_ROM_REVISION(code, name, sha1, stamp_builder, stamp_allocator, language, romhack) {code, sha1},
#include "tla_rom_revisions.inc"
#undef GSR_ROM_REVISION
    };
    static const char* const code = [] {
        for (const Revision& r : kRevisions)
            if (std::strcmp(r.sha1, tla_rom::sha1()) == 0) return r.code;
        return "";
    }();
    return code;
}

// The loaded revision's name when it is a romhack ("Reloaded 1.83a"), else
// empty: what each savestate records as the version that made it
// (host_config_ui config_ui_set_savestate_version).
inline const char* romhack_name() {
    struct Revision { const char* name; const char* sha1; bool romhack; };
    static constexpr Revision kRevisions[] = {
#define GSR_ROM_REVISION(code, name, sha1, stamp_builder, stamp_allocator, language, romhack) {name, sha1, romhack},
#include "tla_rom_revisions.inc"
#undef GSR_ROM_REVISION
    };
    static const char* const name = [] {
        for (const Revision& r : kRevisions)
            if (std::strcmp(r.sha1, tla_rom::sha1()) == 0) return r.romhack ? r.name : "";
        return "";
    }();
    return name;
}

// The column of `code` in tla_thor_rom_addresses.inc; -1 for none.
inline int column(const char* code) {
    static constexpr const char* kColumns[] = {"rl", "mh", "ba"};
    for (int i = 0; i < 3; ++i)
        if (std::strcmp(kColumns[i], code) == 0) return i;
    return -1;
}

// `usa`'s counterpart in revision `code`; 0 when not listed or not measured.
inline std::uint32_t rom(const char* code, std::uint32_t usa) {
    struct Row { std::uint32_t usa, v[3]; };
    static constexpr Row kRows[] = {
#define TLA_THOR_REVISION(code)
#define TLA_THOR_ROM_ADDR(usa, rl, mh, ba) {usa, {rl, mh, ba}},
#define TLA_THOR_TEXT_ID(usa, rl, mh, ba)
#include "tla_thor_rom_addresses.inc"
#undef TLA_THOR_TEXT_ID
#undef TLA_THOR_ROM_ADDR
#undef TLA_THOR_REVISION
    };
    const int c = column(code);
    if (c < 0) return 0;
    for (const Row& row : kRows)
        if (row.usa == usa) return row.v[c];
    return 0;
}

// The same for a game text ID.
inline std::uint32_t text(const char* code, std::uint32_t usa) {
    struct Row { std::uint32_t usa, v[3]; };
    static constexpr Row kRows[] = {
#define TLA_THOR_REVISION(code)
#define TLA_THOR_ROM_ADDR(usa, rl, mh, ba)
#define TLA_THOR_TEXT_ID(usa, rl, mh, ba) {usa, {rl, mh, ba}},
#include "tla_thor_rom_addresses.inc"
#undef TLA_THOR_TEXT_ID
#undef TLA_THOR_ROM_ADDR
#undef TLA_THOR_REVISION
    };
    const int c = column(code);
    if (c < 0) return 0;
    for (const Row& row : kRows)
        if (row.usa == usa) return row.v[c];
    return 0;
}

// USA/Europe, or a romhack whose fork column is measured.
inline bool measured() {
    static const bool yes = [] {
        const char* code = revision_code();
        if (std::strcmp(code, "en") == 0) return true;
#define TLA_THOR_REVISION(c) if (std::strcmp(code, c) == 0) return true;
#define TLA_THOR_ROM_ADDR(usa, rl, mh, ba)
#define TLA_THOR_TEXT_ID(usa, rl, mh, ba)
#include "tla_thor_rom_addresses.inc"
#undef TLA_THOR_TEXT_ID
#undef TLA_THOR_ROM_ADDR
#undef TLA_THOR_REVISION
        return false;
    }();
    return yes;
}

}  // namespace tla_rom::thor
