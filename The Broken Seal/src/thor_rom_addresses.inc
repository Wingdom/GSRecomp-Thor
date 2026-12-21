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
// around each address are identical in place in Reloaded 1.83a and Dawn of
// Djinn 2.0.5 Veteran. Casual and Jenna Edition: no ROM yet.
THOR_REVISION("rl")
THOR_REVISION("dv")
THOR_ROM_ADDR(0x08020DCAu, 0x08020DCAu, 0, 0x08020DCAu, 0)
THOR_ROM_ADDR(0x0802260Au, 0x0802260Au, 0, 0x0802260Au, 0)
THOR_ROM_ADDR(0x08023DFCu, 0x08023DFCu, 0, 0x08023DFCu, 0)
THOR_ROM_ADDR(0x0802489Cu, 0x0802489Cu, 0, 0x0802489Cu, 0)
THOR_ROM_ADDR(0x08025104u, 0x08025104u, 0, 0x08025104u, 0)
THOR_ROM_ADDR(0x080258C6u, 0x080258C6u, 0, 0x080258C6u, 0)
THOR_ROM_ADDR(0x08026028u, 0x08026028u, 0, 0x08026028u, 0)
THOR_ROM_ADDR(0x080A3762u, 0x080A3762u, 0, 0x080A3762u, 0)
THOR_ROM_ADDR(0x080A3B22u, 0x080A3B22u, 0, 0x080A3B22u, 0)
THOR_ROM_ADDR(0x080A4350u, 0x080A4350u, 0, 0x080A4350u, 0)
THOR_ROM_ADDR(0x080A5962u, 0x080A5962u, 0, 0x080A5962u, 0)
THOR_ROM_ADDR(0x080A624Au, 0x080A624Au, 0, 0x080A624Au, 0)
THOR_ROM_ADDR(0x080A651Au, 0x080A651Au, 0, 0x080A651Au, 0)
THOR_ROM_ADDR(0x080A6ED6u, 0x080A6ED6u, 0, 0x080A6ED6u, 0)
THOR_ROM_ADDR(0x080A79AEu, 0x080A79AEu, 0, 0x080A79AEu, 0)
THOR_ROM_ADDR(0x080A7BC4u, 0x080A7BC4u, 0, 0x080A7BC4u, 0)
THOR_ROM_ADDR(0x080A91E0u, 0x080A91E0u, 0, 0x080A91E0u, 0)
THOR_ROM_ADDR(0x080ABCD2u, 0x080ABCD2u, 0, 0x080ABCD2u, 0)
THOR_ROM_ADDR(0x080AE214u, 0x080AE214u, 0, 0x080AE214u, 0)
THOR_ROM_ADDR(0x080B0C58u, 0x080B0C58u, 0, 0x080B0C58u, 0)
THOR_ROM_ADDR(0x080B0EA8u, 0x080B0EA8u, 0, 0x080B0EA8u, 0)
THOR_ROM_ADDR(0x080B1BBAu, 0x080B1BBAu, 0, 0x080B1BBAu, 0)
THOR_ROM_ADDR(0x080B1D80u, 0x080B1D80u, 0, 0x080B1D80u, 0)
THOR_ROM_ADDR(0x080B22CCu, 0x080B22CCu, 0, 0x080B22CCu, 0)
THOR_ROM_ADDR(0x080B2D58u, 0x080B2D58u, 0, 0x080B2D58u, 0)
