// GSRecomp-Thor's own ROM addresses: the ones the fork's features name that
// upstream's generated tla_rom_addresses.inc does not list (return addresses
// of the menu-list, naming and tap-to-use sites in tla_new_game.cpp and
// tla_map_panel.h). tla_rom::address() looks here when upstream's table has
// no row (tla_thor_rom.h), so feature code keeps calling TLA_ROM() with the
// USA value. Fork-owned: upstream never touches this file.
//
//   TLA_THOR_REVISION(code)  a romhack whose column below is measured. A
//                            revision not listed keeps these sites and all
//                            bottom-screen touch off (tla_rom::thor::measured()),
//                            never aborts.
//   TLA_THOR_ROM_ADDR(usa, rl, mh, ba)   0 = not measured.
//
// Measured 2026-12-21 (thor/notes/2026-12-21-romhacks.md): the 0x80 bytes
// around each address are identical in place in Reloaded 1.83 and Maheo Hack
// 2.0. Balance Age: dropped (owner, 2026-12-21), not measured.
// 2026-12-28: 0x080C0F4C, the characters' ROM data (the member page's Status
// tab, party_items.h), is a table, not a site: its getter 0x080AF79C names it
// and that getter, the element-level sum 0x080AFFAC and the table's element
// bytes are identical in place in both.
TLA_THOR_REVISION("rl")
TLA_THOR_REVISION("mh")
TLA_THOR_ROM_ADDR(0x0804476Au, 0x0804476Au, 0x0804476Au, 0)
TLA_THOR_ROM_ADDR(0x08045FF6u, 0x08045FF6u, 0x08045FF6u, 0)
TLA_THOR_ROM_ADDR(0x080485FEu, 0x080485FEu, 0x080485FEu, 0)
TLA_THOR_ROM_ADDR(0x080490BEu, 0x080490BEu, 0x080490BEu, 0)
TLA_THOR_ROM_ADDR(0x08049958u, 0x08049958u, 0x08049958u, 0)
TLA_THOR_ROM_ADDR(0x0804A0DEu, 0x0804A0DEu, 0x0804A0DEu, 0)
TLA_THOR_ROM_ADDR(0x0804A814u, 0x0804A814u, 0x0804A814u, 0)
TLA_THOR_ROM_ADDR(0x080C0F4Cu, 0x080C0F4Cu, 0x080C0F4Cu, 0)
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
TLA_THOR_ROM_ADDR(0x081025C6u, 0x081025C6u, 0x081025C6u, 0)
TLA_THOR_ROM_ADDR(0x0810448Eu, 0x0810448Eu, 0x0810448Eu, 0)
TLA_THOR_ROM_ADDR(0x08108D2Au, 0x08108D2Au, 0x08108D2Au, 0)
TLA_THOR_ROM_ADDR(0x08108F64u, 0x08108F64u, 0x08108F64u, 0)
TLA_THOR_ROM_ADDR(0x08109C70u, 0x08109C70u, 0x08109C70u, 0)
TLA_THOR_ROM_ADDR(0x08109F46u, 0x08109F46u, 0x08109F46u, 0)
TLA_THOR_ROM_ADDR(0x0810AE68u, 0x0810AE68u, 0x0810AE68u, 0)
