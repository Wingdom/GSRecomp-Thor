// The member page's direct use, The Lost Age (shared_game/direct_use.h).
// GSRecomp-Thor's own: upstream installs field_use for the English ROM alone
// (tla_new_game.cpp install_second_screen); this installs the same routines,
// by TLA_ROM(), for the romhacks the fork measured
// (tla_thor_rom_addresses.inc, 2026-12-28), and the Djinn screen's calls for
// both. Measured in the USA ROM (thor/notes/2026-12-28-direct-field-use.md):
// the Djinn executor's veneers 0x080AD158 set, 0x080AD160 unset, 0x080AD168
// leave, 0x080AD170 join, 0x080AD178 move, 0x080AD008 stats; the Give rule
// 0x0810498C; the Djinn list's count word 0x02000374 (list 0x0200024C + 0x128).
#pragma once
#include "../../shared_game/direct_use.h"
#include "../../shared_game/shop_compare.h"
#include "tla_rom_version.h"
#include "tla_thor_rom.h"

namespace gsr::direct_use::tla {

// After install_second_screen(), whose field_use table stays the one used on
// the English ROM.
inline void install(const random_weapons::Game& items) {
    // Other languages move this code; an unmeasured romhack keeps the walk.
    const bool english = tla_rom::version() == tla_rom::Version::English && !tla_rom::romhack();
    if (!english && !(tla_rom::romhack() && tla_rom::thor::measured())) return;
    static const field_use::Signature kUseSignatures[] = {
        {TLA_ROM(0x081007F8u), {0x465FB5E0u, 0x464D4656u}},
        {TLA_ROM(0x08100808u), {0x93029103u, 0x23C09004u}},
        {TLA_ROM(0x08100810u), {0x33DC049Bu, 0x4692681Bu}},
        {TLA_ROM(0x08100738u), {0x465FB5E0u, 0x464D4656u}},
        {TLA_ROM(0x08100748u), {0x1C384683u, 0x4691B081u}},
        {TLA_ROM(0x08100750u), {0xFAA8F716u, 0x049B23C0u}},
        {TLA_ROM(0x080AD0C8u), {0x47204C00u, 0x080AEBD1u}},
        {TLA_ROM(0x080AD008u), {0x47204C00u, 0x080AD3F9u}},
        {TLA_ROM(0x08100D58u), {0xF7ACB500u, 0x7843F98Du}},
        {TLA_ROM(0x081C0010u), {0x47204C00u, 0x081C0CB1u}},
        {TLA_ROM(0x08014D78u), {0x21C0B500u, 0x1CC30489u}},
        {TLA_ROM(0x08013164u), {0x06242403u, 0x0D822104u}},
    };
    static const field_use::Game kUse{
        0x030000DCu, 0x204u, 0x215u, 0x25Eu, TLA_ROM(0x08014D78u), TLA_ROM(0x08013164u),
        TLA_ROM(0x081007F8u), TLA_ROM(0x08100738u), TLA_ROM(0x080AD0C8u), TLA_ROM(0x080AD008u),
        TLA_ROM(0x08100D58u), TLA_ROM(0x081C0010u), &items, kUseSignatures,
    };
    if (field_use::game == nullptr) field_use::install(kUse);   // a romhack: upstream left it off
    static const field_use::Signature kDjinnSignatures[] = {
        {TLA_ROM(0x080AD158u), {0x47204C00u, 0x080B0C9Du}},
        {TLA_ROM(0x080AD160u), {0x47204C00u, 0x080B0D05u}},
        {TLA_ROM(0x080AD168u), {0x47204C00u, 0x080B0D59u}},
        {TLA_ROM(0x080AD170u), {0x47204C00u, 0x080B0E05u}},
        {TLA_ROM(0x080AD178u), {0x47204C00u, 0x080B0E41u}},
        {TLA_ROM(0x080B0C9Cu), {0x4657B5E0u, 0xB4C04646u}},
        {TLA_ROM(0x080B0D04u), {0x4657B5E0u, 0xB4C04646u}},
        {TLA_ROM(0x080B0D58u), {0x4657B5E0u, 0x4645464Eu}},
        {TLA_ROM(0x080B0E04u), {0x1C05B5E0u, 0x1C171C0Eu}},
        {TLA_ROM(0x080B0E40u), {0x465FB5E0u, 0x464D4656u}},
        {TLA_ROM(0x0810498Cu), {0x4646B560u, 0xB084B440u}},
    };
    static const DjinnGame kDjinn{
        TLA_ROM(0x080AD158u), TLA_ROM(0x080AD160u), TLA_ROM(0x080AD168u), TLA_ROM(0x080AD170u),
        TLA_ROM(0x080AD178u), TLA_ROM(0x080AD008u), TLA_ROM(0x0810498Cu), 0x02000374u, true, kDjinnSignatures,
    };
    direct_use::install(kDjinn);
    // A shop's comparison for every hero (shop_compare.h): the veneers the
    // carrier pick's two windows call (0x081093A4, 0x081095B0).
    static const field_use::Signature kShopSignatures[] = {
        {TLA_ROM(0x080AD008u), {0x47204C00u, 0x080AD3F9u}},
        {TLA_ROM(0x080AD010u), {0x47204C00u, 0x080AEC05u}},
        {TLA_ROM(0x080AD030u), {0x47204C00u, 0x080AEE99u}},
        {TLA_ROM(0x080AD1C0u), {0x47204C00u, 0x080AEC1Du}},
        {TLA_ROM(0x080AD1D0u), {0x47204C00u, 0x080AF009u}},
        {TLA_ROM(0x080AD1E0u), {0x47204C00u, 0x080AEC69u}},
    };
    static const shop_compare::Game kShop{
        TLA_ROM(0x080AD1E0u), TLA_ROM(0x080AD010u), TLA_ROM(0x080AD1C0u), TLA_ROM(0x080AD1D0u),
        TLA_ROM(0x080AD030u), TLA_ROM(0x080AD008u), kShopSignatures,
    };
    shop_compare::install(kShop);
}

}  // namespace gsr::direct_use::tla
