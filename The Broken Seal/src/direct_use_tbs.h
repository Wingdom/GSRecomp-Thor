// The member page's direct use, The Broken Seal (shared_game/direct_use.h).
// GSRecomp-Thor's own: upstream installs field_use for the USA ROM alone
// (companion_screen_tbs.h); this installs the same routines, by GS_ROM(), for
// the romhacks the fork measured (thor_rom_addresses.inc, 2026-12-28), and the
// Djinn screen's calls for both. Measured in the USA ROM
// (thor/notes/2026-12-28-direct-field-use.md): the Djinn executor's veneers
// 0x080771B0 set, 0x080771B8 unset, 0x080771C0 leave, 0x080771C8 join,
// 0x080771D0 move, 0x08077010 stats; the Give rule 0x080AE778; the Djinn list's
// count word 0x02000354 (list 0x0200024C + 0x108).
#pragma once
#include "../../shared_game/direct_use.h"
#include "../../shared_game/shop_compare.h"
#include "random_weapons_tbs.h"
#include "rom_version.h"
#include "thor_rom.h"

namespace gsr::direct_use::tbs {

// After companion_screen::tbs::install(), whose field_use table stays the
// one used on the USA ROM.
inline void install() {
    // Other languages move this code; an unmeasured romhack keeps the walk.
    const bool usa = gs::rom_version() == gs::RomVersion::Usa && !gs::romhack();
    if (!usa && !(gs::romhack() && gs::thor::measured())) return;
    static const field_use::Signature kUseSignatures[] = {
        {GS_ROM(0x080A9F10u), {0x465FB5E0u, 0x464D4656u}},
        {GS_ROM(0x080A9F20u), {0x46929103u, 0x90049302u}},
        {GS_ROM(0x080A9F28u), {0xF8AAF7CDu, 0x681B4BD8u}},
        {GS_ROM(0x080A9E48u), {0x465FB5E0u, 0x464D4656u}},
        {GS_ROM(0x080A9E58u), {0x1C384683u, 0x4691B081u}},
        {GS_ROM(0x080A9E60u), {0xF8D2F7CDu, 0x681B4B26u}},
        {GS_ROM(0x08077120u), {0x47204C00u, 0x080783DDu}},
        {GS_ROM(0x08077010u), {0x47204C00u, 0x08077429u}},
        {GS_ROM(0x080AA460u), {0xF7CCB500u, 0x7843FE0Du}},
        {GS_ROM(0x080F9010u), {0x47204C00u, 0x080F9081u}},
        {GS_ROM(0x08004938u), {0x490BB500u, 0x089B1CC3u}},
        {GS_ROM(0x08002DF0u), {0x21044C02u, 0x400A0D82u}},
    };
    static const field_use::Game kUse{
        gs::ram(0x03001F2Cu), 0x208u, 0x219u, 0x25Au, GS_ROM(0x08004938u), GS_ROM(0x08002DF0u),
        GS_ROM(0x080A9F10u), GS_ROM(0x080A9E48u), GS_ROM(0x08077120u), GS_ROM(0x08077010u),
        GS_ROM(0x080AA460u), GS_ROM(0x080F9010u), &random_weapons::tbs::game(), kUseSignatures,
    };
    if (field_use::game == nullptr) field_use::install(kUse);   // a romhack: upstream left it off
    static const field_use::Signature kDjinnSignatures[] = {
        {GS_ROM(0x080771B0u), {0x47204C00u, 0x0807A2E5u}},
        {GS_ROM(0x080771B8u), {0x47204C00u, 0x0807A351u}},
        {GS_ROM(0x080771C0u), {0x47204C00u, 0x0807A3A9u}},
        {GS_ROM(0x080771C8u), {0x47204C00u, 0x0807A459u}},
        {GS_ROM(0x080771D0u), {0x47204C00u, 0x0807A499u}},
        {GS_ROM(0x0807A2E4u), {0x4657B5E0u, 0xB4C04646u}},
        {GS_ROM(0x0807A350u), {0x4657B5E0u, 0xB4C04646u}},
        {GS_ROM(0x0807A3A8u), {0x4657B5E0u, 0x4645464Eu}},
        {GS_ROM(0x0807A458u), {0x1C05B5E0u, 0x1C171C0Eu}},
        {GS_ROM(0x0807A498u), {0x465FB5E0u, 0x464D4656u}},
        {GS_ROM(0x080AE778u), {0x4657B5E0u, 0xB4C04646u}},
    };
    static const DjinnGame kDjinn{
        GS_ROM(0x080771B0u), GS_ROM(0x080771B8u), GS_ROM(0x080771C0u), GS_ROM(0x080771C8u),
        GS_ROM(0x080771D0u), GS_ROM(0x08077010u), GS_ROM(0x080AE778u), 0x02000354u, false, kDjinnSignatures,
    };
    direct_use::install(kDjinn);
    // A shop's comparison for every hero (shop_compare.h): the veneers the
    // carrier pick's two windows call (0x080B1260, 0x080B1470).
    static const field_use::Signature kShopSignatures[] = {
        {GS_ROM(0x08077010u), {0x47204C00u, 0x08077429u}},
        {GS_ROM(0x08077018u), {0x47204C00u, 0x08078415u}},
        {GS_ROM(0x08077038u), {0x47204C00u, 0x08078665u}},
        {GS_ROM(0x08077218u), {0x47204C00u, 0x0807842Du}},
        {GS_ROM(0x08077228u), {0x47204C00u, 0x080787DDu}},
        {GS_ROM(0x08077238u), {0x47204C00u, 0x08078481u}},
    };
    static const shop_compare::Game kShop{
        GS_ROM(0x08077238u), GS_ROM(0x08077018u), GS_ROM(0x08077218u), GS_ROM(0x08077228u),
        GS_ROM(0x08077038u), GS_ROM(0x08077010u), kShopSignatures,
    };
    shop_compare::install(kShop);
}

}  // namespace gsr::direct_use::tbs
