// GSRecomp-Thor's own ROM addresses and text IDs: the ones the fork's
// features name that upstream's generated rom_addresses.inc does not list
// (return addresses of the menu-list, naming and tap-to-use sites in
// runner_ram_code.cpp and tbs_map_panel.h). gs::rom() and gs::text() look here
// when upstream's table has no row (thor_rom.h), so feature code keeps calling
// GS_ROM() and gs::text() with the USA value.
// Fork-owned: upstream never touches this file.
//
//   THOR_REVISION(code)  a romhack whose column below is measured. A revision
//                        not listed keeps these sites and all bottom-screen
//                        touch off (gs::thor::measured()), never aborts.
//   THOR_ROM_ADDR(usa, rl, dc, dv, je)   0 = not measured.
//   THOR_TEXT_ID(usa, rl, dc, dv, je)    the same for a game text ID
//                        (gs::text()); 0 = not measured.
// A lookup with a row in neither table aborts every romhack, never USA:
// scripts/check_romhack_rows.py lists them, and the APK build runs it.
//
// Measured 2026-12-21 (thor/notes/2026-12-21-romhacks.md): the 0x80 bytes
// around each address are identical in place in Reloaded 1.83a, Dawn of
// Djinn 2.0.5 Veteran and Jenna Edition 1.0.0 Modern. Dawn of Djinn Casual
// takes Veteran's values: the two differ only in tuning (owner, 2026-12-21).
// 2026-12-28: 0x080844EC, the characters' ROM data (the member page's Status
// tab, party_items.h), is a table, not a site: its getter 0x08078ED8 names it
// and that getter, the element-level sum 0x080797FC and the table's element
// bytes are identical in place in the three ROMs above (Casual takes Veteran's).
// 2026-12-28: the member page's direct use (direct_use.h, field_use.h):
// the Items menu's use 0x080A9E48 (and +0x10, +0x18), the effect routine's
// +0x10 and +0x18, the veneers 0x08077010 (stats), 0x08077120 (PP change),
// 0x080771B0-0x080771D0 (Djinni set, unset, leave, join, move), the effect
// sound 0x080AA460 and the heap's allocator 0x08004938: each identical in
// place from the address on for at least 0x171 bytes in the three ROMs, and
// the 0x80 bytes around it too (Casual takes Veteran's). Reloaded changed the
// stat routine itself (0x08077428 + 0x1C): the veneer calls Reloaded's own.
// 2026-12-28: 0x08084A9C, the summon table (the battle menu's Summon list,
// battle_menu.h): its getter 0x080797D4 and builder 0x0807977C are identical
// in place (±0x40), the getter's literal names it, and its 16 entries are the
// same bytes in the three ROMs (Casual takes Veteran's).
// 2026-12-28: a shop's comparison for every hero (shop_compare.h): the
// veneers 0x08077018 (item data), 0x08077038 (slot of an item), 0x08077218
// (can equip), 0x08077228 (slot of a type) and 0x08077238 (equipment test)
// are identical in place (-0x40..+0x140) in Dawn of Djinn and Jenna Edition;
// in Reloaded the veneers' own 8 bytes are, and 0x08077218 / 0x08077238's
// neighbours differ (Casual takes Veteran's). The comparison window
// 0x080B1260 is identical in place in all three.
// 2026-12-28: the shop's quantity ("How many will you sell?") 0x080B16B8 and
// its frame call's return 0x080B1776, and the icon menu's label 0x08028580,
// identical in place (-0x40..+0x140) in all three (Casual takes Veteran's).
// 2026-12-29: text 0x1F, the icon menus' labels (base + option id; the shop
// counter, counter_menu.h). The label routine 0x08028574-0x0802869F and its
// literal [0x08028694] = 0x1F are identical in place in the three ROMs, and
// lines 0x1F-0x3B (Attack .. Buy 0x30 .. Remove Curse) decode to the same
// words as USA's (Casual takes Veteran's).
THOR_REVISION("rl")
THOR_REVISION("dc")
THOR_REVISION("dv")
THOR_REVISION("je")
THOR_ROM_ADDR(0x08004938u, 0x08004938u, 0x08004938u, 0x08004938u, 0x08004938u)
THOR_ROM_ADDR(0x08020DCAu, 0x08020DCAu, 0x08020DCAu, 0x08020DCAu, 0x08020DCAu)
THOR_ROM_ADDR(0x0802260Au, 0x0802260Au, 0x0802260Au, 0x0802260Au, 0x0802260Au)
THOR_ROM_ADDR(0x08023DFCu, 0x08023DFCu, 0x08023DFCu, 0x08023DFCu, 0x08023DFCu)
THOR_ROM_ADDR(0x0802489Cu, 0x0802489Cu, 0x0802489Cu, 0x0802489Cu, 0x0802489Cu)
THOR_ROM_ADDR(0x08025104u, 0x08025104u, 0x08025104u, 0x08025104u, 0x08025104u)
THOR_ROM_ADDR(0x080258C6u, 0x080258C6u, 0x080258C6u, 0x080258C6u, 0x080258C6u)
THOR_ROM_ADDR(0x08026028u, 0x08026028u, 0x08026028u, 0x08026028u, 0x08026028u)
THOR_ROM_ADDR(0x08077010u, 0x08077010u, 0x08077010u, 0x08077010u, 0x08077010u)
THOR_ROM_ADDR(0x08077018u, 0x08077018u, 0x08077018u, 0x08077018u, 0x08077018u)
THOR_ROM_ADDR(0x08077038u, 0x08077038u, 0x08077038u, 0x08077038u, 0x08077038u)
THOR_ROM_ADDR(0x08077218u, 0x08077218u, 0x08077218u, 0x08077218u, 0x08077218u)
THOR_ROM_ADDR(0x08077228u, 0x08077228u, 0x08077228u, 0x08077228u, 0x08077228u)
THOR_ROM_ADDR(0x08077238u, 0x08077238u, 0x08077238u, 0x08077238u, 0x08077238u)
THOR_ROM_ADDR(0x08077120u, 0x08077120u, 0x08077120u, 0x08077120u, 0x08077120u)
THOR_ROM_ADDR(0x080771B0u, 0x080771B0u, 0x080771B0u, 0x080771B0u, 0x080771B0u)
THOR_ROM_ADDR(0x080771B8u, 0x080771B8u, 0x080771B8u, 0x080771B8u, 0x080771B8u)
THOR_ROM_ADDR(0x080771C0u, 0x080771C0u, 0x080771C0u, 0x080771C0u, 0x080771C0u)
THOR_ROM_ADDR(0x080771C8u, 0x080771C8u, 0x080771C8u, 0x080771C8u, 0x080771C8u)
THOR_ROM_ADDR(0x080771D0u, 0x080771D0u, 0x080771D0u, 0x080771D0u, 0x080771D0u)
THOR_ROM_ADDR(0x080844ECu, 0x080844ECu, 0x080844ECu, 0x080844ECu, 0x080844ECu)
THOR_ROM_ADDR(0x08084A9Cu, 0x08084A9Cu, 0x08084A9Cu, 0x08084A9Cu, 0x08084A9Cu)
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
THOR_ROM_ADDR(0x080A9E48u, 0x080A9E48u, 0x080A9E48u, 0x080A9E48u, 0x080A9E48u)
THOR_ROM_ADDR(0x080A9E58u, 0x080A9E58u, 0x080A9E58u, 0x080A9E58u, 0x080A9E58u)
THOR_ROM_ADDR(0x080A9E60u, 0x080A9E60u, 0x080A9E60u, 0x080A9E60u, 0x080A9E60u)
THOR_ROM_ADDR(0x080A9F20u, 0x080A9F20u, 0x080A9F20u, 0x080A9F20u, 0x080A9F20u)
THOR_ROM_ADDR(0x080A9F28u, 0x080A9F28u, 0x080A9F28u, 0x080A9F28u, 0x080A9F28u)
THOR_ROM_ADDR(0x080AA460u, 0x080AA460u, 0x080AA460u, 0x080AA460u, 0x080AA460u)
THOR_ROM_ADDR(0x080ABCD2u, 0x080ABCD2u, 0x080ABCD2u, 0x080ABCD2u, 0x080ABCD2u)
THOR_ROM_ADDR(0x080AE214u, 0x080AE214u, 0x080AE214u, 0x080AE214u, 0x080AE214u)
THOR_ROM_ADDR(0x080B0C58u, 0x080B0C58u, 0x080B0C58u, 0x080B0C58u, 0x080B0C58u)
THOR_ROM_ADDR(0x080B0EA8u, 0x080B0EA8u, 0x080B0EA8u, 0x080B0EA8u, 0x080B0EA8u)
THOR_ROM_ADDR(0x080B1BBAu, 0x080B1BBAu, 0x080B1BBAu, 0x080B1BBAu, 0x080B1BBAu)
THOR_ROM_ADDR(0x080B1776u, 0x080B1776u, 0x080B1776u, 0x080B1776u, 0x080B1776u)
THOR_ROM_ADDR(0x080B1D80u, 0x080B1D80u, 0x080B1D80u, 0x080B1D80u, 0x080B1D80u)
THOR_ROM_ADDR(0x080B22CCu, 0x080B22CCu, 0x080B22CCu, 0x080B22CCu, 0x080B22CCu)
THOR_ROM_ADDR(0x080B2D58u, 0x080B2D58u, 0x080B2D58u, 0x080B2D58u, 0x080B2D58u)
THOR_TEXT_ID(0x1Fu, 0x1Fu, 0x1Fu, 0x1Fu, 0x1Fu)
