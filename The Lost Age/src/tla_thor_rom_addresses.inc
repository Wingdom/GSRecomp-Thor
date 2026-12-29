// GSRecomp-Thor's own ROM addresses and text IDs: the ones the fork's
// features name that upstream's generated tla_rom_addresses.inc does not list
// (return addresses of the menu-list, naming and tap-to-use sites in
// tla_new_game.cpp and tla_map_panel.h). tla_rom::address() and text() look
// here when upstream's table has no row (tla_thor_rom.h), so feature code
// keeps calling TLA_ROM() and TLA_TEXT() with the USA value. Fork-owned: upstream never touches this file.
//
//   TLA_THOR_REVISION(code)  a romhack whose column below is measured. A
//                            revision not listed keeps these sites and all
//                            bottom-screen touch off (tla_rom::thor::measured()),
//                            never aborts.
//   TLA_THOR_ROM_ADDR(usa, rl, mh, ba)   0 = not measured.
//   TLA_THOR_TEXT_ID(usa, rl, mh, ba)    the same for a game text ID
//                            (tla_rom::text()); 0 = not measured.
// A lookup with a row in neither table aborts every romhack, never USA:
// scripts/check_romhack_rows.py lists them, and the APK build runs it.
//
// Measured 2026-12-21 (thor/notes/2026-12-21-romhacks.md): the 0x80 bytes
// around each address are identical in place in Reloaded 1.83 and Maheo Hack
// 2.0. Balance Age: dropped (owner, 2026-12-21), not measured.
// 2026-12-28: 0x080C0F4C, the characters' ROM data (the member page's Status
// tab, party_items.h), is a table, not a site: its getter 0x080AF79C names it
// and that getter, the element-level sum 0x080AFFAC and the table's element
// bytes are identical in place in both.
// 2026-12-28: the member page's direct use (direct_use.h, field_use.h):
// the Items menu's use 0x08100738 (and +0x10, +0x18), the effect routine's
// +0x10 and +0x18, the veneers 0x080AD008 (stats), 0x080AD0C8 (PP change),
// 0x080AD158-0x080AD178 (Djinni set, unset, leave, join, move), the move
// routine 0x080B0E40, the effect sound 0x08100D58 and the heap's allocator
// 0x08014D78: each identical in place from the address on for at least
// 0x1E0 bytes in both ROMs (Maheo changed bytes just before the veneer
// 0x080AD008, not the veneer). Both changed the stat routine itself
// (0x080AD3F8 + 0x1C): the veneer calls each hack's own.
// 2026-12-28: 0x080C150C, the summon table (the battle menu's Summon list,
// battle_menu.h): its getter 0x080AFF7C and builder 0x080AFF28 are identical
// in place in both and the getter's literal names it; both retune the Djinn
// three summons need (entries 26-28), which the menu reads live.
// 2026-12-28: a shop's comparison for every hero (shop_compare.h): the
// veneers 0x080AD010 (item data), 0x080AD030 (slot of an item), 0x080AD1C0
// (can equip), 0x080AD1D0 (slot of a type) and 0x080AD1E0 (equipment test)
// are identical in place (-0x40..+0x140) in both, and so is the comparison
// window 0x081093A4.
// 2026-12-28: the shop's quantity ("How many will you sell?") 0x081097A0 and
// its frame call's return 0x08109864, and the icon menu's label 0x0804D190,
// identical in place (-0x40..+0x140) in both; so is Repair's item-grid call
// 0x0810A2D0 (its return 0x0810A2D6) and its check 0x0810A2E0.
// 2026-12-29: text 0x3A, the icon menus' labels (base + option id; the shop
// counter, counter_menu.h). The label routine 0x0804D170-0x0804D28F and its
// literal [0x0804D284] = 0x3A are identical in place in both, and lines
// 0x3A-0x56 (Attack .. Buy 0x4B .. Remove Curse) decode to the same words
// as USA's.
TLA_THOR_REVISION("rl")
TLA_THOR_REVISION("mh")
TLA_THOR_ROM_ADDR(0x08014D78u, 0x08014D78u, 0x08014D78u, 0)
TLA_THOR_ROM_ADDR(0x0804476Au, 0x0804476Au, 0x0804476Au, 0)
TLA_THOR_ROM_ADDR(0x08045FF6u, 0x08045FF6u, 0x08045FF6u, 0)
TLA_THOR_ROM_ADDR(0x080485FEu, 0x080485FEu, 0x080485FEu, 0)
TLA_THOR_ROM_ADDR(0x080490BEu, 0x080490BEu, 0x080490BEu, 0)
TLA_THOR_ROM_ADDR(0x08049958u, 0x08049958u, 0x08049958u, 0)
TLA_THOR_ROM_ADDR(0x0804A0DEu, 0x0804A0DEu, 0x0804A0DEu, 0)
TLA_THOR_ROM_ADDR(0x0804A814u, 0x0804A814u, 0x0804A814u, 0)
TLA_THOR_ROM_ADDR(0x080AD008u, 0x080AD008u, 0x080AD008u, 0)
TLA_THOR_ROM_ADDR(0x080AD010u, 0x080AD010u, 0x080AD010u, 0)
TLA_THOR_ROM_ADDR(0x080AD030u, 0x080AD030u, 0x080AD030u, 0)
TLA_THOR_ROM_ADDR(0x080AD0C8u, 0x080AD0C8u, 0x080AD0C8u, 0)
TLA_THOR_ROM_ADDR(0x080AD158u, 0x080AD158u, 0x080AD158u, 0)
TLA_THOR_ROM_ADDR(0x080AD160u, 0x080AD160u, 0x080AD160u, 0)
TLA_THOR_ROM_ADDR(0x080AD168u, 0x080AD168u, 0x080AD168u, 0)
TLA_THOR_ROM_ADDR(0x080AD170u, 0x080AD170u, 0x080AD170u, 0)
TLA_THOR_ROM_ADDR(0x080AD178u, 0x080AD178u, 0x080AD178u, 0)
TLA_THOR_ROM_ADDR(0x080AD1C0u, 0x080AD1C0u, 0x080AD1C0u, 0)
TLA_THOR_ROM_ADDR(0x080AD1D0u, 0x080AD1D0u, 0x080AD1D0u, 0)
TLA_THOR_ROM_ADDR(0x080AD1E0u, 0x080AD1E0u, 0x080AD1E0u, 0)
TLA_THOR_ROM_ADDR(0x080B0E40u, 0x080B0E40u, 0x080B0E40u, 0)
TLA_THOR_ROM_ADDR(0x080C0F4Cu, 0x080C0F4Cu, 0x080C0F4Cu, 0)
TLA_THOR_ROM_ADDR(0x080C150Cu, 0x080C150Cu, 0x080C150Cu, 0)
TLA_THOR_ROM_ADDR(0x080FA726u, 0x080FA726u, 0x080FA726u, 0)
TLA_THOR_ROM_ADDR(0x080FAAD8u, 0x080FAAD8u, 0x080FAAD8u, 0)
TLA_THOR_ROM_ADDR(0x080FB2EAu, 0x080FB2EAu, 0x080FB2EAu, 0)
TLA_THOR_ROM_ADDR(0x080FC886u, 0x080FC886u, 0x080FC886u, 0)
TLA_THOR_ROM_ADDR(0x080FD174u, 0x080FD174u, 0x080FD174u, 0)
TLA_THOR_ROM_ADDR(0x080FD454u, 0x080FD454u, 0x080FD454u, 0)
TLA_THOR_ROM_ADDR(0x080FDCECu, 0x080FDCECu, 0x080FDCECu, 0)
TLA_THOR_ROM_ADDR(0x080FE7D2u, 0x080FE7D2u, 0x080FE7D2u, 0)
TLA_THOR_ROM_ADDR(0x080FEA16u, 0x080FEA16u, 0x080FEA16u, 0)
TLA_THOR_ROM_ADDR(0x080FFDC0u, 0x080FFDC0u, 0x080FFDC0u, 0)
TLA_THOR_ROM_ADDR(0x08100738u, 0x08100738u, 0x08100738u, 0)
TLA_THOR_ROM_ADDR(0x08100748u, 0x08100748u, 0x08100748u, 0)
TLA_THOR_ROM_ADDR(0x08100750u, 0x08100750u, 0x08100750u, 0)
TLA_THOR_ROM_ADDR(0x08100808u, 0x08100808u, 0x08100808u, 0)
TLA_THOR_ROM_ADDR(0x08100810u, 0x08100810u, 0x08100810u, 0)
TLA_THOR_ROM_ADDR(0x08100D58u, 0x08100D58u, 0x08100D58u, 0)
TLA_THOR_ROM_ADDR(0x081025C6u, 0x081025C6u, 0x081025C6u, 0)
TLA_THOR_ROM_ADDR(0x0810448Eu, 0x0810448Eu, 0x0810448Eu, 0)
TLA_THOR_ROM_ADDR(0x08108D2Au, 0x08108D2Au, 0x08108D2Au, 0)
TLA_THOR_ROM_ADDR(0x08108F64u, 0x08108F64u, 0x08108F64u, 0)
TLA_THOR_ROM_ADDR(0x08109864u, 0x08109864u, 0x08109864u, 0)
TLA_THOR_ROM_ADDR(0x0810A2D6u, 0x0810A2D6u, 0x0810A2D6u, 0)
TLA_THOR_ROM_ADDR(0x08109C70u, 0x08109C70u, 0x08109C70u, 0)
TLA_THOR_ROM_ADDR(0x08109F46u, 0x08109F46u, 0x08109F46u, 0)
TLA_THOR_ROM_ADDR(0x0810AE68u, 0x0810AE68u, 0x0810AE68u, 0)
TLA_THOR_TEXT_ID(0x3Au, 0x3Au, 0x3Au, 0)
