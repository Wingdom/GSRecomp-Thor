// GSRecomp-Thor's own ROM addresses: the ones the fork's features name that
// upstream's generated rom_addresses.inc does not list (return addresses of
// the menu-list, naming and tap-to-use sites in runner_ram_code.cpp and
// tbs_map_panel.h). gs::rom() looks here when upstream's table has no row
// (thor_rom.h), so feature code keeps calling GS_ROM() with the USA value.
// Fork-owned: upstream never touches this file.
//
//   THOR_REVISION(code)  a romhack whose column below is measured. A revision
//                        not listed keeps these sites and all bottom-screen
//                        touch off (gs::thor::measured()), never aborts.
//   THOR_ROM_ADDR(usa, rl, dc, dv, je)   0 = not measured.
//
// Measured 2026-12-21 (thor/notes/2026-12-21-romhacks.md): the 0x80 bytes
// around each address are identical in place in Reloaded 1.83a, Dawn of
// Djinn 2.0.5 Veteran and Jenna Edition 1.0.0 Modern. Dawn of Djinn Casual
// takes Veteran's values: the two differ only in tuning (owner, 2026-12-21).
// 2026-12-28: 0x080844EC, the characters' ROM data (the member page's Status
// tab, party_items.h), is a table, not a site: its getter 0x08078ED8 names it
// and that getter, the element-level sum 0x080797FC and the table's element
// bytes are identical in place in the three ROMs above (Casual takes Veteran's).
THOR_REVISION("rl")
THOR_REVISION("dc")
THOR_REVISION("dv")
THOR_REVISION("je")
THOR_ROM_ADDR(0x08020DCAu, 0x08020DCAu, 0x08020DCAu, 0x08020DCAu, 0x08020DCAu)
THOR_ROM_ADDR(0x0802260Au, 0x0802260Au, 0x0802260Au, 0x0802260Au, 0x0802260Au)
THOR_ROM_ADDR(0x08023DFCu, 0x08023DFCu, 0x08023DFCu, 0x08023DFCu, 0x08023DFCu)
THOR_ROM_ADDR(0x0802489Cu, 0x0802489Cu, 0x0802489Cu, 0x0802489Cu, 0x0802489Cu)
THOR_ROM_ADDR(0x08025104u, 0x08025104u, 0x08025104u, 0x08025104u, 0x08025104u)
THOR_ROM_ADDR(0x080258C6u, 0x080258C6u, 0x080258C6u, 0x080258C6u, 0x080258C6u)
THOR_ROM_ADDR(0x08026028u, 0x08026028u, 0x08026028u, 0x08026028u, 0x08026028u)
THOR_ROM_ADDR(0x080844ECu, 0x080844ECu, 0x080844ECu, 0x080844ECu, 0x080844ECu)
THOR_ROM_ADDR(0x080A3762u, 0x080A3762u, 0x080A3762u, 0x080A3762u, 0x080A3762u)
THOR_ROM_ADDR(0x080A3B22u, 0x080A3B22u, 0x080A3B22u, 0x080A3B22u, 0x080A3B22u)
THOR_ROM_ADDR(0x080A4350u, 0x080A4350u, 0x080A4350u, 0x080A4350u, 0x080A4350u)
THOR_ROM_ADDR(0x080A5962u, 0x080A5962u, 0x080A5962u, 0x080A5962u, 0x080A5962u)
THOR_ROM_ADDR(0x080A624Au, 0x080A624Au, 0x080A624Au, 0x080A624Au, 0x080A624Au)
THOR_ROM_ADDR(0x080A651Au, 0x080A651Au, 0x080A651Au, 0x080A651Au, 0x080A651Au)
THOR_ROM_ADDR(0x080A6ED6u, 0x080A6ED6u, 0x080A6ED6u, 0x080A6ED6u, 0x080A6ED6u)
THOR_ROM_ADDR(0x080A79AEu, 0x080A79AEu, 0x080A79AEu, 0x080A79AEu, 0x080A79AEu)
THOR_ROM_ADDR(0x080A7BC4u, 0x080A7BC4u, 0x080A7BC4u, 0x080A7BC4u, 0x080A7BC4u)
THOR_ROM_ADDR(0x080A91E0u, 0x080A91E0u, 0x080A91E0u, 0x080A91E0u, 0x080A91E0u)
THOR_ROM_ADDR(0x080ABCD2u, 0x080ABCD2u, 0x080ABCD2u, 0x080ABCD2u, 0x080ABCD2u)
THOR_ROM_ADDR(0x080AE214u, 0x080AE214u, 0x080AE214u, 0x080AE214u, 0x080AE214u)
THOR_ROM_ADDR(0x080B0C58u, 0x080B0C58u, 0x080B0C58u, 0x080B0C58u, 0x080B0C58u)
THOR_ROM_ADDR(0x080B0EA8u, 0x080B0EA8u, 0x080B0EA8u, 0x080B0EA8u, 0x080B0EA8u)
THOR_ROM_ADDR(0x080B1BBAu, 0x080B1BBAu, 0x080B1BBAu, 0x080B1BBAu, 0x080B1BBAu)
THOR_ROM_ADDR(0x080B1D80u, 0x080B1D80u, 0x080B1D80u, 0x080B1D80u, 0x080B1D80u)
THOR_ROM_ADDR(0x080B22CCu, 0x080B22CCu, 0x080B22CCu, 0x080B22CCu, 0x080B22CCu)
THOR_ROM_ADDR(0x080B2D58u, 0x080B2D58u, 0x080B2D58u, 0x080B2D58u, 0x080B2D58u)
