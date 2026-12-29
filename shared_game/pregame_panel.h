#pragma once

// The pre-game screens on the bottom screen. One copy for both games.
//
// What moves, by the owner's design (thor/notes/2026-12-02-title-screens.md):
//
//   the title screen   PRESS START moves to the bottom screen. The copyright
//                      notice stays on the top, with the title art and logo.
//   the title menu     the menu (its icons, its highlight, its label box) and
//                      everything Continue, Copy and Erase open from it -- the
//                      save lists, their windows, the characters in them --
//                      move to the bottom. The top keeps the game's logo and
//                      nothing else. The Lost Age draws its copyright notice
//                      on this screen and The Broken Seal does not, so here it
//                      is painted out of the top and shown nowhere: the two
//                      games then match.
//   the menus in play  A's and START's, with the screens they open:
//                      the same BG0 + priority-0 move, decided from RAM by
//                      each game (Game::field_menu_open), shown whole.
//   battle             its interface -- messages, the HP/PP boxes, the
//                      command menus, the Djinn/Psynergy/Item pickers and
//                      their cursors: BG0, BG1 on its priority-0 rows (the
//                      command icons) and the priority-0 sprites; the arena, battlers and effects
//                      stay on the top. Decided from RAM (Game::
//                      battle_active) and the battle's construction, shown
//                      whole (thor/notes/2026-12-08-battle-bottom.md).
//   shops              their windows, item icons, price tags, the portrait
//                      and the hand: BG0 + priority-0 sprites, as the menus;
//                      the shop's room, its keeper and the party stay on the
//                      top. Decided from RAM (Game::shop_open), shown whole
//                      (thor/notes/2026-12-08-shop-bottom.md).
//
// HOW, measured rather than assumed (the note has every number):
//
//   * Every one of those elements is on a layer or a sprite priority, in both
//     games. PRESS START is three priority-0 sprites and nothing else is; the
//     menu and every save list are BG0 plus priority-0 sprites over BG2, and
//     BG2 is the picture the top keeps. So the top screen loses them through
//     the engine's own suppression (gba_ppu.h g_panel_hide_*), and the bottom
//     screen gets them back from the SAME recorded rows, re-rendered with
//     only those layers (GbaPpu::render_latched_scene_showing). The blink, the
//     cursor and every highlight are the game's own; nothing here keeps time.
//   * The console's backdrop is replaced by the panel's ground for that
//     re-render, so PRESS START, which the game fades with its own alpha
//     blend against the backdrop among other things, fades against the panel
//     exactly as it fades against the title.
//   * Two things are painted by the host after the console, not by it: the
//     nine-file save box's scrollbar and red Challenge rows (save_files_
//     picker.h). Each game hands its painter in through Game::paint_overlays,
//     and while the menu is on the bottom screen that painter draws into the
//     mirror instead of over the top screen's now-empty windows.
//
// WHEN. The map number cannot say it on its own -- it reads 0 through the
// intro, the attract loop, the title and New Game's name entry, 1 on the menu
// and the save lists, and **2 in the middle of Copy**, because the game reads
// the chosen file's header (measured, both games). So each screen is
// recognised by its construction, which never changes through the whole
// family and which nothing in play shares:
//
//   title   map 0, DISPCNT 0x1540, BG0CNT 0x0400, BG2CNT 0x0681, and every
//           sprite on screen priority 0 and in one short band in the lower
//           half. The Camelot logo has the same registers and no sprites; the
//           sprites leave OAM on the first frame of the fade into the attract
//           loop and on START, in both games, so this ends exactly there.
//   menu    a latch. Set by map 1 with the menu's construction (mode 0, no
//           BG1, BG3 or windows, BG0 and BG2 with exactly those registers,
//           every sprite priority 0, BG0 on), or at map 0 -- backing out of
//           name entry leaves it 0 -- by that construction with the menu's
//           RAM and icons agreeing (read_menu). Held while the construction
//           holds, whatever the map number does. Dropped by anything else on
//           screen, by name entry, and at map 0 by a dark screen (a reset),
//           so a file that loads into a field ends it on its first field
//           frame.
//   name    New Game's name entry: map 0, the menu's construction with BG0
//   entry   on, and the naming routine's cursor noted within the last few
//           frames (name_entry.h). The keyboard, its windows and the
//           portrait are BG0 plus priority-0 sprites, as the menu is, so it
//           moves the same way; the top keeps BG2 (The Lost Age's copyright).
//
// SAFETY, which is most of the code:
//
//   * Draw below before hiding above. A mask decided on a frame is applied
//     at the END of that frame's present (end_of_present), so it first acts
//     on the next frame's raster -- and the bottom screen mirrors everything
//     hidden on the frame being presented, including what a mask that is
//     about to be dropped still hid. The graphics card's stand-down follows
//     the same flags at the next VBlank, exactly as for F1 > Video > Layers.
//   * Nothing is hidden unless the bottom screen is up (map_panel.h
//     panel_up()), the view is the console's own 240x160, the mirror rendered
//     this frame, and F1's switch is on.
//   * The decision is cleared after every present and must be made again, so
//     a frame that cannot read the bus at all hides nothing on the next one.
//     A layer stuck hidden is a far worse bug than a missing feature.

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "battle_menu.h"
#include "counter_menu.h"
#include "custom_battle.h"
#include "battle_view.h"
#include "enemy_hp_bar.h"
#include "env_flag.h"
#include "gba_ppu.h"
#include "game_options.h"
#include "autosave.h"
#include "map_panel.h"
#include "member_use.h"
#include "menu_lists.h"
#include "name_entry.h"
#include "new_game_flow.h"
#include "panel_drag.h"
#include "panel_touch.h"
#include "save_files.h"
#include "runtime_bus_bridge.h"

namespace gsr::pregame {

// F1 > Game. On by default: it is the design, not an experiment.
inline constexpr const char* kOptionKey = "PregameOnBottom";
inline constexpr const char* kSwitchLabel = "Title screens on the bottom screen";
inline constexpr const char* kSwitchCaption =
    "PRESS START, the title menu and the Continue, Copy and Erase screens are "
    "shown on the bottom screen, and the top screen keeps the logo. Off: they "
    "stay on the top screen as the game draws them.";

// The game's two menus in play -- the main menu (A or Select on the field)
// with Psynergy, Djinn, Item and Status, and the START menu with Save,
// Quality of Life and the settings -- by the same mechanism: BG0 plus
// priority-0 sprites, and hiding them leaves the live field (measured, both
// games, thor/notes/2026-12-08-main-menu-bottom.md). The host painters that
// belong to them (the save box, Quality of Life) go with them through
// Game::paint_overlays. Their own F1 switch.
inline constexpr const char* kFieldMenuOptionKey = "MainMenuOnBottom";
inline constexpr const char* kFieldMenuSwitchLabel = "Menus on the bottom screen";
inline constexpr const char* kFieldMenuSwitchCaption =
    "The menus A and START open on the field, and every screen they open, are "
    "shown on the bottom screen while the top screen keeps the field; so are "
    "the shops' windows. Off: they stay on the top screen as the game draws "
    "them.";

// Battle's interface, by the same mechanism plus one mask: hiding BG0 and
// the priority-0 sprites leaves the command icons, which are BG1 on the rows
// the game sets to BG priority 0 (136-159); BG1's other rows are the arena or
// a spell effect, at priority 1-3, and a spell's BG2 can be priority 0 too,
// so only BG1 is hidden by priority. Measured in both games,
// thor/notes/2026-12-08-battle-bottom.md. Its own F1 switch.
inline constexpr const char* kBattleOptionKey = "BattleOnBottom";
inline constexpr const char* kBattleSwitchLabel = "Battle interface on the bottom screen";
inline constexpr const char* kBattleSwitchCaption =
    "In battle, the messages, the HP and PP boxes, the command menus and the "
    "Djinn, Psynergy and Item lists are shown on the bottom screen, and the "
    "top screen keeps the battle itself. Off: they stay on the top screen.";

// Question: a Yes/No asked on the field, outside the menus and shops (Thor
// fork 2026-12-28, thor/notes/2026-12-28-field-yesno.md).
enum class Screen { None, Title, Menu, NameEntry, FieldMenu, Battle, Shop, Question };
inline const char* screen_name(Screen s) {
    return s == Screen::Title ? "title" : s == Screen::Menu ? "menu" :
           s == Screen::NameEntry ? "name entry" : s == Screen::FieldMenu ? "field menu" :
           s == Screen::Battle ? "battle" : s == Screen::Shop ? "shop" :
           s == Screen::Question ? "question" : "none";
}

// What each screen moves, as layer bits (bit n = BG n) and OBJ priority bits.
inline constexpr unsigned kTitleBg = 0x0u, kTitleObj = 0x1u;   // PRESS START
inline constexpr unsigned kMenuBg = 0x1u, kMenuObj = 0x1u;     // BG0 + priority 0
inline constexpr int kMenuTail = 2;  // field menu: frames kept after its flag drops
inline constexpr unsigned kBattleBgPrio0 = 0x2u;                // + BG1's priority-0 rows

// New Game's questions (new_game_flow.h). They are the recomp's, not the
// game's: each game paints the flow's View after the console, so on the
// bottom screen its painter draws into the mirror, as the save box's does,
// and the top screen leaves it out (flow_hidden_on_top()). A tap goes into
// the flow through the game's own key handler, the one its buttons reach:
// A on the tapped row, or B on the drawn Back. The letter grid (CodeEntry,
// "Type a seed") is the same: a tap on a symbol or an action is A there,
// hit-tested with the grid's own geometry (run_code::Entry::cell_at).
struct NewGame {
    // The flow's View while it is open; false when it is not.
    bool (*view)(gsr::new_game::View* out) = nullptr;
    // Its painter, with the bottom screen's Back, into a 240x160 picture.
    void (*paint)(std::uint8_t* rgb, int width, int height) = nullptr;
    // Hands the game's key handler `down` (A or B) with the tapped row or
    // grid cell (-1 none, Flow::kTapBack the Back) for its next turn. False
    // while one is still waiting.
    bool (*press)(std::uint16_t down, int at) = nullptr;
    // The question window's inner box, console pixels (View::row_y is below
    // its top).
    int inner_x = 16, inner_y = 32, inner_w = 208;
};

// What differs between the two games.
struct Game {
    // Console rows [copyright_top, copyright_bottom) hold the copyright
    // notice on the title MENU, which is painted out of the top screen there.
    // 0, 0: the game draws none on that screen (The Broken Seal).
    int copyright_top = 0, copyright_bottom = 0;
    // The host painters that belong to the moved menu (the save box), drawn
    // into a 240x160 RGB picture. Null when there are none.
    bool (*paint_overlays)(std::uint8_t* rgb, int width, int height) = nullptr;
    // The IWRAM slot that points at the game's menu context: the title menu
    // is the game's generic menu, the same context the custom battle's Yes/No
    // uses (tla_custom_battle.cpp, custom_battle_tbs.cpp). A function, so a
    // revision's mapping (gs::ram) is asked when it is first needed. Null: no
    // title-menu taps.
    std::uint32_t (*menu_context_slot)() = nullptr;
    // New Game's questions. Null: they stay on the top screen.
    const NewGame* new_game = nullptr;
    // Is a menu (A's or START's, or a screen it opened) up in play? Read
    // from the game's RAM, never the screen. Null: it stays on the top screen.
    bool (*field_menu_open)(gba::GbaBus* bus, unsigned map) = nullptr;
    // Is a battle on (the game's battle slot, RAM)? The screen must also be
    // built as a battle (mode 1, an arena layer on), which the slot's entry
    // and exit fades are not. Null: battle stays on the top screen.
    bool (*battle_active)(gba::GbaBus* bus) = nullptr;
    // Is a shop open (its windows on screen, from its greeting to its
    // farewell)? Read from the game's RAM. Null: shops stay on the top.
    bool (*shop_open)(gba::GbaBus* bus, unsigned map) = nullptr;
    // The save list's file box (save_files_picker.h list_view): its rows,
    // the cursor's row and the window over the nine files. False while no
    // file box is up. Null: no save-list taps.
    bool (*save_list)(gsr::save_files::ListView* out) = nullptr;
    // The Pause menu's cursor (0 Save, 1 Quality of Life, 2 settings) while
    // it is open, from the game's RAM; -1 otherwise. Null: no Pause taps.
    int (*pause_cursor)(gba::GbaBus* bus) = nullptr;
    // The Quality of Life menu (quality_of_life_menu.h) while it shows: its
    // cursor, row count and first row shown. Null: no taps there.
    bool (*qol_list)(int* cursor, int* count, int* first) = nullptr;
    // The party panel's tap-to-use (member_use.h): the list sites its walk
    // goes through. Null or false: the member page's rows stay view-only.
    bool (*use_sites)(gsr::member_use::Sites* out) = nullptr;
    // Our own battle menu (battle_menu.h, Thor fork 2026-12-28): the battle's
    // places it reads. Null or false: the game's interface, mirrored.
    bool (*battle_menu)(gsr::battle_menu::Sites* out) = nullptr;
    // Our own shop counter (counter_menu.h, Thor fork 2026-12-28): the
    // shop's list sites and workspace. Null or false: the game's windows,
    // mirrored.
    bool (*counter_menu)(gsr::counter_menu::Sites* out) = nullptr;
};

// Inside that context, measured on the title menu in both games
// (thor/notes/2026-12-03-title-menu-touch.md): the cursor and the option count
// as halfwords. Left and Right move the cursor and wrap at both ends.
inline constexpr std::uint32_t kMenuCursor = 0x8Cu, kMenuCount = 0x8Eu;
inline constexpr int kMaxOptions = 8;
// The options' ids, a byte each from +0x84 (the main menu's are
// member_use.h's kMain*; measured both games, 2026-12-27).
inline constexpr std::uint32_t kMenuIds = 0x84u;
// A Yes/No's tile row, a halfword (custom_battle.h kMenuRowOffset, measured
// there; and on the field, both games: 17 at the bottom, 0 at the top,
// thor/notes/2026-12-28-field-yesno.md).
inline constexpr std::uint32_t kMenuRow = 0x94u;
// The Yes/No menu's option ids (counter_menu.h option_name).
inline constexpr std::uint8_t kOptionYes = 0x05u, kOptionNo = 0x06u;
// A question is looked for from this map on: both games' first playable map
// (tbs_flat_map.h / tla_flat_map.h kFirstPlayableMap); below it the title
// menu's own Yes/No questions.
inline constexpr unsigned kQuestionFirstMap = 2u;
// Frames a question stays recognised while its Yes/No is not read (the
// highlight between two icons as the cursor moves).
inline constexpr std::uint64_t kQuestionLinger = 6;
// The band hidden on the top screen around a Yes/No at tile row r: the
// icons' row r*8..r*8+31 and the highlight's double-size box 16 px over and
// under it; the label window (3 tiles) beside the icons is inside. The
// speaker's window is on the other side (custom_battle.h; measured, both
// games: text rows 0-54 over a Yes/No at row 17, 107-153 under one at row 0).
inline constexpr int kQuestionAbove = 16, kQuestionBelow = 48;
// The game sets the menu slot's context, Yes and No in it, one frame before
// its icons reach the screen, and clears the slot the frame it closes (TBS
// lobby: slot set by frame 6631, icons in OAM from 6632; after an A, slot 0
// at 6721, icons gone at 6722). For this many frames from the slot's first
// sighting the question is taken from RAM alone, so the band goes up before
// any of it is drawn (thor/notes/2026-12-28-field-yesno.md).
inline constexpr std::uint64_t kQuestionRamOnly = 2;
// And at the other end the icons outlast the slot: after an A the game
// draws them 2 more frames (TBS lobby: 19071 px each, card and console
// alike). The question stays recognised this many frames after it goes, as
// the field menu does (kMenuTail): the band stays up, nothing is tappable.
inline constexpr int kQuestionTail = 3;
// After any A (the pad's, a replay's or a tap's), taps on the menu wait this
// many frames: the game takes up to 3 frames to clear the icons after an A,
// and a tap then must not become a second A.
// A page swipe's least sideways travel, panel px (about a third of a
// 1200 px panel's width is a deliberate flick; a tap's slop is 48).
inline constexpr int kSwipePx = 160;
inline constexpr int kMenuAfterA = 30;
// A walk to a tapped option that has not reached it in this many frames is
// abandoned without an A (each step is 8 frames; the longest walk is 3).
inline constexpr int kWalkFrames = 120;
// A list whose routine has made no frame call for this long is gone
// (a move's redraw takes a few frames).
inline constexpr std::uint64_t kListGone = 30;
// The save list's walk: one file per Up/Down (the box steps through all nine
// and scrolls at its edges, save_files_picker.h), so at most kFiles moves;
// abandoned without its A after this many frames.
inline constexpr int kListFrames = 200;
// Console pixels added either side of the save box's scrollbar column for a
// tap (about a quarter of a fingertip on the panel).
inline constexpr int kListBarSlack = 4;

// Name entry (name_entry.h). A cursor note older than this many frames is
// not the routine's: it notes one every frame while it runs.
inline constexpr std::uint64_t kNameFresh = 3;
// The walk to a tapped key: each press held this many frames (the routine
// reads its keys once a frame and moves on the press), at most this many
// moves to one key (the farthest is 8 across, 3 down and 8 back), and this
// many frames before a walk is given up without its A.
inline constexpr int kNameHold = 3, kNameMaxSteps = 24, kNameKeyFrames = 240;
// Keys tapped while a walk is on its way wait in turn, up to this many.
inline constexpr std::size_t kNameQueue = 16;
// From the routine's start (name_entry::note_start) to its first cursor
// note: measured 0 frames in both games; this many is the most allowed.
inline constexpr std::uint64_t kNameStartFrames = 30;
// The keyboard is drawn a frame before the portrait (both games), so its box
// is shown only once it has held this many frames: until then the bottom
// shows the empty frame, and the keyboard appears whole and never shifts.
inline constexpr int kNameSettle = 1;

constexpr int kW = gsr::map_panel::kViewW, kH = gsr::map_panel::kViewH;

// The menu's strip: the main menu lives in the bottom rows, and showing it as
// a strip rather than a mostly-empty picture is what makes it read as a menu.
inline constexpr int kStripTop = 104;
// The strip's margin round the menu, console pixels: wider than the
// highlight's 5 px overhang and the icons' 2 px bob (see update()).
inline constexpr int kStripMarginX = 8, kStripMarginY = 4;
// Frames the menu's width must hold before the strip's box is fixed: the
// menu draws in over a few frames, and fixing the box on the first of them
// (tried) fixed it round a fragment.
inline constexpr int kStripSettle = 8;

// Tap-to-use's walk through the game's menu (member_use.h), one step each.
enum class UsePhase : std::uint8_t { Idle, Main, Who, Which, Commands, Back };
inline const char* use_phase_name(UsePhase p) {
    switch (p) {
    case UsePhase::Main: return "main menu";
    case UsePhase::Who: return "whose";
    case UsePhase::Which: return "which";
    case UsePhase::Commands: return "commands";
    case UsePhase::Back: return "backing out";
    default: return "idle";
    }
}
// Each step's screen must come within this many frames of the last step
// (the main menu draws ~15 frames after Select, a list ~10 after A); else
// the walk backs out. Backing out: a B at most this often, this many, until
// the player has control again.
inline constexpr std::uint64_t kUseStepFrames = 90, kUseBackEvery = 24;
inline constexpr int kUseMaxBacks = 8, kUseMaxSteps = 24;
// The main menu must have read the same this many frames before a press
// (it draws in over a few).
inline constexpr int kUseMenuSettle = 4;
// The field poll must have run this recently: the player has control.
inline constexpr std::uint64_t kUsePollFresh = 2;

// Drag (panel_drag.h). A party-panel row dropped on another: the main
// menu, Status's "whose?" with the member moved by R / L, then B back to
// the field. A Djinni dropped on another member's column: A on it, the
// game's choice, A, and A on "Is this OK?"; B back to the Djinn screen if a
// step goes wrong. Each step's screen must come within kUseStepFrames of
// the last press, as tap-to-use's.
enum class PartyPhase : std::uint8_t { Idle, Main, Who, Back };
enum class DjinnPhase : std::uint8_t { Idle, Pick, Choose, Confirm, Back };
inline const char* party_phase_name(PartyPhase p) {
    return p == PartyPhase::Main ? "main menu" : p == PartyPhase::Who ? "whose status"
         : p == PartyPhase::Back ? "backing out" : "idle";
}
inline const char* djinn_phase_name(DjinnPhase p) {
    return p == DjinnPhase::Pick ? "pick" : p == DjinnPhase::Choose ? "choice"
         : p == DjinnPhase::Confirm ? "is this OK" : p == DjinnPhase::Back ? "backing out" : "idle";
}
// The Broken Seal's choice after A: an option per member, Set/Standby on
// the Djinni's own, Trade or Give on another's; no receiver asked (measured
// with two members and with three). The drag needs two.
inline constexpr int kTbsDjinnMembers = 2;
// The Djinn walk backs out at most this many B (choice and question each
// take one).
inline constexpr int kDjinnMaxBacks = 4;

struct State {
    bool enabled = true;          // F1's switch
    bool field_menu_enabled = true;   // F1's main-menu switch
    bool battle_enabled = true;       // F1's battle switch
    Screen screen = Screen::None; // decided this frame
    bool latched = false;         // the menu latch
    // The intro and the attract loop: everything before the first title, and
    // again after a title that ended WITHOUT a START press (it timed out).
    // Never the menu, New Game's name entry or the game. See update().
    bool intro = true;
    std::uint64_t last_start_frame = 0;   // KEYINPUT's START last seen held
    bool start_seen = false;
    std::uint64_t last_a_frame = 0;       // KEYINPUT's A last seen held
    bool a_seen = false;
    // The title menu's walk to a tapped option: Left/Right, one press at a
    // time with the cursor re-read before each, then A. -1: no walk.
    int walk_target = -1, walk_steps = 0;
    std::uint8_t walk_id = 0;             // the option's id (MenuRow::id); 0: by place (Pause)
    std::uint64_t walk_since = 0;
    Screen walk_screen = Screen::None;    // the screen the walk was tapped on
    bool walk_strip = false;              // ... and the title menu's strip then
    std::uint64_t last_b_frame = 0;       // KEYINPUT's B last seen held
    bool b_seen = false;
    // The save list's walk to a tapped file (0..8, as the box numbers them):
    // Up/Down one file at a time, then A if a row was tapped (a tap on the
    // scrollbar only scrolls). -1: no walk.
    int list_target = -1, list_steps = 0;
    bool list_a = false;
    Screen list_screen = Screen::None;
    std::uint64_t list_since = 0;
    // A walk in a menu's list (menu_lists.h): the entry tapped, on which
    // list (its routine's return address) and page.
    int menu_target = -1, menu_steps = 0, menu_first = 0;
    int menu_id = -1;                     // the entry's id (menu_lists entry_id); -1: by place
    std::uint32_t menu_site = 0;
    gsr::menu_lists::End menu_end = gsr::menu_lists::End::A;
    Screen menu_screen = Screen::None;
    std::uint64_t menu_since = 0;
    // Name entry's walks: the keys tapped, oldest first, each {column, row}
    // in the routine's numbers; the front one is being walked to.
    std::array<std::array<int, 2>, kNameQueue> name_keys{};
    std::size_t name_n = 0;
    int name_steps = 0;
    std::uint64_t name_since = 0;
    // Name entry's crop: everything it has drawn, and the hand's whole
    // reach, grown only while it lasts, so the picture never shifts.
    int name_x0 = kW, name_y0 = kH, name_x1 = 0, name_y1 = 0;
    int name_still = 0;   // frames in a row it has not grown
    // Whether the bottom screen could show anything last frame: the
    // routine's start hides the keyboard's layers at once only then.
    bool allowed_last = false;
    unsigned next_bg = 0, next_obj = 0;   // applied at the end of this present
    unsigned next_bg_prio = 0;            // gba::g_panel_hide_bg_prio0, likewise
    unsigned next_first_row = 0;          // gba::g_panel_hide_first_row, likewise
    unsigned next_last_row = 0;           // gba::g_panel_hide_last_row, likewise
    // A question on the field (Screen::Question): the last frame its Yes/No
    // was read, and that Yes/No's tile row (MenuRow::tile_row).
    std::uint64_t question_seen = 0;
    int question_row = -1;
    // The frame the slot first held a Yes/No, this time (0: not now).
    std::uint64_t question_ram_since = 0;
    // Frames the question stays recognised after it goes (kQuestionTail).
    int question_tail = 0;
    // The slot held a Yes/No at the last VBlank (at_capture): the band goes
    // up there only on the first, so a present that does not take the
    // question drops it for good.
    bool cap_question = false;
    unsigned next_keep_n = 0;             // gba::g_panel_keep_obj, likewise
    std::array<std::uint32_t, gba::kPanelKeepObjMax> next_keep{};
    bool next_hold = false;               // gba::g_panel_hold_objects, likewise
    bool next_hold_bg = false;            // gba::g_panel_hold_bg, likewise
    // Held backgrounds: a copy is held, the copy is frozen (the field's
    // sprites dropped), and the sprite count of the frame staged last (-1
    // with nothing staged).
    bool bg_held = false, bg_frozen = false;
    int staged_sprites = -1;
    // The field's last two frames (gba_ppu.h field_copy_push), kept while the
    // field or a shop is up, for a full-screen screen an event opens with no
    // main menu before it: their field sprite counts, -1 with no copy.
    int field_copy_sprites = -1, field_copy_older = -1;
    // New Game's questions: shown below this frame (next), and left out of
    // the top screen on the frame being presented (applied).
    bool next_flow = false, flow_applied = false, flow_said = false;
    Screen applied_screen = Screen::None; // what the current masks were for
    std::array<std::uint8_t, kW * kH * 3> mirror{};
    // The last menu picture drawn in play, for the frames the menu's flag is
    // up with nothing drawn (menu_held_ok: whether it is this menu's).
    std::array<std::uint8_t, kW * kH * 3> menu_held{};
    bool menu_held_ok = false;
    // Frames the field menu stays recognised after its flag drops (kMenuTail).
    int menu_tail = 0;
    // The menu's opening, decided at VBlank (at_capture): the flag as the
    // last VBlank saw it, and whether the card keeps its previous capture.
    bool cap_menu = false, card_first = false;
    // Menu-open trace (menu_trace_on): the flag at VBlank and at this
    // present, frames left to log, and the lines kept from before a change.
    bool tr_cap_flag = false, tr_pres_flag = false, tr_last_cap = false, tr_last_pres = false;
    Screen tr_last_screen = Screen::None;   // a screen change starts a trace too
    std::uint64_t tr_cap_frame = 0, tr_last_frame = 0;
    unsigned tr_cap_dispcnt = 0, tr_cap_bg0 = 0;
    bool tr_cap_hide = false, tr_cap_raster = false;
    int tr_left = 0;
    std::array<std::array<char, 220>, 4> tr_ring{};
    unsigned tr_ring_n = 0;
    gsr::map_panel::PreGameView view;
    // Layout memory: PRESS START's box grows only while the title is up, and
    // the menu keeps its last layout across a frame with nothing on it.
    int title_x0 = kW, title_y0 = kH, title_x1 = 0, title_y1 = 0;
    bool menu_strip = true;
    // The strip's content box, grown only while it stays a strip: what is
    // centred on the panel (the games draw their menu right of centre).
    int strip_x0 = kW, strip_y0 = kH, strip_x1 = 0, strip_y1 = 0;
    // Until the box is fixed: the menu's width as last seen, how many frames
    // in a row it has held, and the highest row reached meanwhile.
    int seen_x0 = -1, seen_x1 = -1, seen_y0 = kH, seen_y1 = 0, seen_frames = 0;
    // Cost, for the note and the device log.
    double mirror_us = 0, frames = 0;
    bool back_said = false;               // Back below the frame, as last logged
    std::uint64_t back_list_frame = 0;    // battle: the last frame a list wanted Back
    // Tap-to-use (member_use.h): the request being walked, its step, and
    // since when; the main menu's frames in a row; the B presses backing out.
    UsePhase use_phase = UsePhase::Idle;
    gsr::member_use::Request use;
    std::uint64_t use_since = 0, use_back_at = 0;
    int use_steps = 0, use_menu_frames = 0, use_backs = 0;
    // Drag (panel_drag.h): the party move being walked and the Djinn drag.
    PartyPhase party_phase = PartyPhase::Idle;
    gsr::panel_drag::PartyMove party;
    bool party_moved = false;             // backing out after the move, not from a failure
    std::uint64_t party_since = 0, party_back_at = 0;
    int party_steps = 0, party_menu_frames = 0, party_backs = 0;
    DjinnPhase dj_phase = DjinnPhase::Idle;
    int dj_col = -1, dj_row = -1, dj_to_col = -1, dj_to_row = -1;
    // The same by the game's ids (menu_lists entry_id): the Djinni, what it
    // was dropped on, and that column's member; -1: by place.
    int dj_id = -1, dj_to_id = -1, dj_to_member = -1;
    std::uint32_t dj_site = 0;
    std::uint64_t dj_since = 0, dj_back_at = 0;
    int dj_steps = 0, dj_backs = 0;
};
inline State& state() { static State s; return s; }

// The menu-open trace (thor/notes/2026-12-17-menu-open.md): GSR_MENU_TRACE=1,
// or MenuOpenTrace=1 in game_options.ini (Android cannot be given an
// environment variable). Off by default; read with the other switches.
inline constexpr const char* kMenuTraceOptionKey = "MenuOpenTrace";
inline bool& menu_trace_on() { static bool on = gbarecomp::env_flag("GSR_MENU_TRACE"); return on; }

inline void refresh_enabled() {
    if (!gbarecomp::env_flag("GSR_MENU_TRACE"))
        menu_trace_on() = gbarecomp::game_option_get(kMenuTraceOptionKey, 0) != 0;
    state().enabled = gbarecomp::game_option_get(kOptionKey, 1) != 0;
    state().field_menu_enabled = gbarecomp::game_option_get(kFieldMenuOptionKey, 1) != 0;
    state().battle_enabled = gbarecomp::game_option_get(kBattleOptionKey, 1) != 0;
    gsr::battle_menu::refresh_enabled();
    gsr::counter_menu::refresh_enabled();
}

// The menu latch, for the party panel's gate: while it is set the game is on
// the title menu's screens whatever the map number says (2 mid-Copy).
inline bool in_menu() { return state().latched; }

inline std::uint16_t io16(const std::uint8_t* io, unsigned at) {
    return std::uint16_t(io[at] | (io[at + 1] << 8));
}

// A sprite's width and height in pixels, by OAM shape and size.
inline constexpr int kWH[3][4][2] = {{{8, 8}, {16, 16}, {32, 32}, {64, 64}},
                                     {{16, 8}, {32, 8}, {32, 16}, {64, 32}},
                                     {{8, 16}, {8, 32}, {16, 32}, {32, 64}}};

// The sprites actually on screen (the games park unused ones at 192,192).
struct Census {
    int n = 0;
    bool all_prio0 = true;
    int x0 = kW, y0 = kH, x1 = 0, y1 = 0;   // [x0,x1) x [y0,y1), clipped
};
inline Census census(const std::uint8_t* oam) {
    Census c;
    for (int i = 0; i < 128; ++i) {
        const std::uint8_t* e = oam + i * 8;
        const unsigned a0 = e[0] | (e[1] << 8), a1 = e[2] | (e[3] << 8),
                       a2 = e[4] | (e[5] << 8);
        if (!(a0 & 0x100u) && (a0 & 0x200u)) continue;       // disabled
        const unsigned shape = (a0 >> 14) & 3u;
        if (shape == 3u) continue;
        const int y = int(a0 & 0xFFu), x = int(a1 & 0x1FFu);
        if (y >= kH || x >= kW) continue;                     // parked
        const int w = kWH[shape][(a1 >> 14) & 3u][0];
        const int h = kWH[shape][(a1 >> 14) & 3u][1];
        ++c.n;
        if (((a2 >> 10) & 3u) != 0u) c.all_prio0 = false;
        c.x0 = std::min(c.x0, x); c.y0 = std::min(c.y0, y);
        c.x1 = std::max(c.x1, std::min(kW, x + w));
        c.y1 = std::max(c.y1, std::min(kH, y + h));
    }
    return c;
}

// The title's and the menu's registers, measured in both games.
// Sprites the field shows: on screen, not disabled, not priority 0 (the
// menus' own). Held backgrounds watch this drop.
inline int field_sprites(const std::uint8_t* oam) {
    int n = 0;
    for (int i = 0; i < 128; ++i) {
        const std::uint8_t* e = oam + i * 8;
        const unsigned a0 = e[0] | (e[1] << 8), a1 = e[2] | (e[3] << 8), a2 = e[4] | (e[5] << 8);
        if (((a0 >> 8) & 3u) == 2u || ((a2 >> 10) & 3u) == 0u) continue;
        const unsigned y = a0 & 255u, x = a1 & 511u;
        if (y >= 160u && y < 224u) continue;
        if (x >= 240u && x < 448u) continue;
        ++n;
    }
    return n;
}

// Battle's target pointer (thor/notes/2026-12-08-battle-bottom.md §6). The
// spinning crystal over the battler being targeted is a priority-0 sprite,
// but it points at the battlefield, so it stays on the top screen; the bottom
// gets a copy over the target's label (its name, or its HP or the Djinn
// line). Recognised by construction, in every phase measured in both games:
// it is the only priority-0 sprite that is opaque (object mode 0), wholly
// above the battle's bottom band and mostly over no BG0 window. The message
// arrow and the command highlights reach into the band; the list hands and
// the list icons sit inside BG0 windows; the portrait and the bar's icons are
// semi-transparent. "Mostly": an ally's pointer in front can touch the edge
// of that ally's HP box (TBS, Cure on Garet).
inline constexpr int kBattleBand = 136;   // the bottom band's first row
struct Obj { int idx = -1, x = 0, y = 0, w = 0, h = 0; std::uint16_t attr2 = 0; };
inline bool obj_at(const std::uint8_t* oam, int i, Obj* o) {
    const std::uint8_t* e = oam + i * 8;
    const unsigned a0 = e[0] | (e[1] << 8), a1 = e[2] | (e[3] << 8), a2 = e[4] | (e[5] << 8);
    if (a0 & 0x0300u) return false;                 // affine, or disabled
    const unsigned shape = (a0 >> 14) & 3u, size = (a1 >> 14) & 3u;
    if (shape == 3u) return false;
    o->idx = i;
    o->w = kWH[shape][size][0]; o->h = kWH[shape][size][1];
    o->x = int(a1 & 511u); if (o->x >= 240) o->x -= 512;
    o->y = int(a0 & 255u); if (o->y >= 160) o->y -= 256;
    o->attr2 = std::uint16_t(a2);
    return o->x + o->w > 0 && o->x < kW && o->y + o->h > 0 && o->y < kH;
}
// BG0's opaque 8x8 cells on screen, from the latched frame (row 0's
// registers; battle does not scroll BG0).
using Cells = std::array<std::array<bool, kW / 8>, kH / 8>;
inline void bg0_cells(const std::uint8_t* io, const std::uint8_t* vram, Cells* out) {
    for (auto& row : *out) row.fill(false);
    if (vram == nullptr || (io16(io, 0) & 0x0100u) == 0u) return;
    const unsigned cnt = io16(io, 0x08);
    const unsigned hofs = io16(io, 0x10) & 511u, vofs = io16(io, 0x12) & 511u;
    const unsigned char_base = ((cnt >> 2) & 3u) * 0x4000u, screen_base = ((cnt >> 8) & 31u) * 0x800u;
    const bool c256 = (cnt & 0x80u) != 0u;
    const unsigned mw = (cnt & 0x4000u) ? 64u : 32u, mh = (cnt & 0x8000u) ? 64u : 32u;
    for (int cy = 0; cy < kH / 8; ++cy)
        for (int cx = 0; cx < kW / 8; ++cx) {
            const unsigned tx = ((cx * 8u + hofs) / 8u) % mw, ty = ((cy * 8u + vofs) / 8u) % mh;
            const unsigned block = (tx >> 5) + (ty >> 5) * (mw >> 5);
            const unsigned at = screen_base + block * 0x800u + ((ty & 31u) * 32u + (tx & 31u)) * 2u;
            if (at + 1u >= 0x10000u) continue;
            const unsigned tile = (vram[at] | (vram[at + 1] << 8)) & 0x3FFu;
            const unsigned bytes = c256 ? 64u : 32u, src = char_base + tile * bytes;
            if (src + bytes > 0x10000u) continue;
            bool opaque = false;
            for (unsigned b = 0; b < bytes && !opaque; ++b) opaque = vram[src + b] != 0u;
            (*out)[cy][cx] = opaque;
        }
}
// The target pointers on the latched frame, at most kPanelKeepObjMax: only
// while the game is in its target pick (`target`, from the frame-call note),
// and then every priority-0, mode-0 sprite above the band, whatever it
// covers. A rule by BG0 coverage hid the pointer as it slid out of the
// command box (half over it) and showed a list's hand and icon on top on
// the frame the list opened, before its box drew
// (thor/notes/2026-12-10-battle-pointer.md).
inline unsigned battle_pointers(const std::uint8_t* oam,
                                std::array<Obj, gba::kPanelKeepObjMax>* out, bool target) {
    static const bool trace = std::getenv("GSR_PREGAME_TRACE") != nullptr;
    unsigned n = 0;
    if (!target) return 0;
    // A range target's side pointers are smaller: affine and blended (mode
    // 1) sprites, so they are read here with their affine box too
    // (thor/notes/2026-12-10-range-pointers.md). Only mode-0 plain ones are
    // drawn below, over a label; the side ones stay on top only.
    for (int i = 0; i < 128 && n < gba::kPanelKeepObjMax; ++i) {
        const std::uint8_t* e = oam + i * 8;
        const unsigned a0 = e[0] | (e[1] << 8), a1 = e[2] | (e[3] << 8), a2 = e[4] | (e[5] << 8);
        const bool affine = (a0 & 0x0100u) != 0u, dbl = affine && (a0 & 0x0200u) != 0u;
        if (!affine && (a0 & 0x0200u) != 0u) continue;                       // disabled
        const unsigned shape = (a0 >> 14) & 3u, size = (a1 >> 14) & 3u, mode = (a0 >> 10) & 3u;
        if (shape == 3u || mode > 1u || ((a2 >> 10) & 3u) != 0u) continue;   // prio 0, mode 0 / 1
        Obj o;
        o.idx = i;
        o.w = kWH[shape][size][0] << (dbl ? 1 : 0);
        o.h = kWH[shape][size][1] << (dbl ? 1 : 0);
        o.x = int(a1 & 511u); if (o.x >= 240) o.x -= 512;
        o.y = int(a0 & 255u); if (o.y >= 160) o.y -= 256;
        o.attr2 = std::uint16_t(a2);
        if (o.x + o.w <= 0 || o.x >= kW || o.y + o.h <= 0 || o.y >= kH) continue;
        if (o.y + o.h > kBattleBand) continue;
        if (trace)
            std::fprintf(stderr, "[pointer] idx=%d tile=%u at %d,%d %dx%d mode=%u aff=%d\n", i,
                         o.attr2 & 0x3FFu, o.x, o.y, o.w, o.h, mode, int(affine));
        (*out)[n++] = o;
    }
    return n;
}
// The kept pointer's pixels, decoded from the latched OAM, VRAM and palette
// (the mirror is drawn without it). Mode 0, not affine: flips, 4 or 8 bpp,
// 1D or 2D tile mapping; and the BLDCNT brightness of its own rows, which the
// target flash uses (BLDCNT 0x3F90: every opaque sprite brightened, pointer
// included), as the engine does it (gba_ppu.cpp brighten_gba555). Battle
// turns the hardware windows off while a target is chosen (note §2).
inline unsigned obj_brightness(unsigned c, unsigned effect, unsigned evy) {
    if (evy > 16u) evy = 16u;
    unsigned r = c & 31u, g6 = ((c >> 4) & 62u) | (c >> 15), b = (c >> 10) & 31u;
    if (effect == 2u) {
        r += ((31u - r) * evy + 8u) >> 4; g6 += ((63u - g6) * evy + 8u) >> 4;
        b += ((31u - b) * evy + 8u) >> 4;
    } else {
        r -= (r * evy + 7u) >> 4; g6 -= (g6 * evy + 7u) >> 4; b -= (b * evy + 7u) >> 4;
    }
    return (b << 10) | ((g6 >> 1) << 5) | r;
}
inline void draw_obj(std::uint8_t* rgb, const Obj& o, int at_x, int at_y, const std::uint8_t* oam,
                     const std::uint8_t* vram, const std::uint8_t* pal, const std::uint8_t* rows) {
    const unsigned dispcnt = io16(rows, 0);
    const std::uint8_t* e = oam + o.idx * 8;
    const unsigned a0 = e[0] | (e[1] << 8), a1 = e[2] | (e[3] << 8);
    const bool c256 = (a0 & 0x2000u) != 0u, hflip = (a1 & 0x1000u) != 0u, vflip = (a1 & 0x2000u) != 0u;
    const unsigned tile = o.attr2 & 0x3FFu, bank = (o.attr2 >> 12) & 15u;
    const unsigned step = c256 ? 2u : 1u, row_tiles = (dispcnt & 0x40u) ? unsigned(o.w / 8) * step : 32u;
    for (int y = 0; y < o.h; ++y)
        for (int x = 0; x < o.w; ++x) {
            const int dx = at_x + x, dy = at_y + y;
            if (dx < 0 || dx >= kW || dy < 0 || dy >= kH) continue;
            const int sx = hflip ? o.w - 1 - x : x, sy = vflip ? o.h - 1 - y : y;
            const unsigned t = (tile + unsigned(sy / 8) * row_tiles + unsigned(sx / 8) * step) & 0x3FFu;
            const unsigned base = 0x10000u + t * 32u;
            unsigned ci;
            if (c256) {
                ci = vram[(base + unsigned(sy % 8) * 8u + unsigned(sx % 8)) % 0x18000u];
            } else {
                const unsigned byte = vram[(base + unsigned(sy % 8) * 4u + unsigned(sx % 8) / 2u) % 0x18000u];
                ci = (sx & 1) ? byte >> 4 : byte & 15u;
                if (ci != 0u) ci += bank * 16u;
            }
            if (ci == 0u) continue;
            unsigned c = pal[0x200u + ci * 2u] | (pal[0x200u + ci * 2u + 1u] << 8);
            const int src_row = o.y + y;
            if (src_row >= 0 && src_row < kH) {
                const std::uint8_t* row = rows + std::size_t(src_row) * gba::GbaPpu::kLineIoBytes;
                const unsigned bldcnt = io16(row, 0x50), effect = (bldcnt >> 6) & 3u,
                               evy = row[0x54] & 31u;
                if ((effect == 2u || effect == 3u) && evy != 0u && (bldcnt & 0x10u))
                    c = obj_brightness(c, effect, evy);
            }
            std::uint8_t* q = rgb + (std::size_t(dy) * kW + dx) * 3u;
            const unsigned r = c & 31u, g = (c >> 5) & 31u, b = (c >> 10) & 31u;
            q[0] = std::uint8_t((r << 3) | (r >> 2));
            q[1] = std::uint8_t((g << 3) | (g >> 2));
            q[2] = std::uint8_t((b << 3) | (b >> 2));
        }
}
// Where the bottom screen's copy goes: centred over the nearest BG0 box
// between the HP box and the band -- the target's label. With no such box,
// where the game drew it.
inline void pointer_place(const Obj& o, const Cells& cells, int* px, int* py) {
    *px = o.x; *py = o.y;
    // The label: 4-connected BG0 cells touching neither row 0 (the HP box)
    // nor the band, nearest the pointer's tip.
    long best_d = -1;
    std::array<std::array<bool, kW / 8>, kH / 8> seen{};
    const int band = kBattleBand / 8;
    std::array<std::array<int, 2>, (kW / 8) * (kH / 8)> stack{};
    for (int sy = 1; sy < band; ++sy)
        for (int sx = 0; sx < kW / 8; ++sx) {
            if (!cells[sy][sx] || seen[sy][sx]) continue;
            int x0 = sx, y0 = sy, x1 = sx, y1 = sy, top = 0;
            bool edge = false;
            stack[top++] = {sx, sy};
            seen[sy][sx] = true;
            while (top > 0) {
                const auto c = stack[--top];
                x0 = std::min(x0, c[0]); x1 = std::max(x1, c[0]);
                y0 = std::min(y0, c[1]); y1 = std::max(y1, c[1]);
                static constexpr int d[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (const auto& k : d) {
                    const int nx = c[0] + k[0], ny = c[1] + k[1];
                    if (nx < 0 || nx >= kW / 8 || ny < 0 || ny >= kH / 8 || !cells[ny][nx]) continue;
                    if (ny == 0 || ny >= band) { edge = true; continue; }
                    if (seen[ny][nx]) continue;
                    seen[ny][nx] = true;
                    stack[top++] = {nx, ny};
                }
            }
            if (edge) continue;
            const int tx = o.x + o.w / 2, ty = o.y + o.h;
            const int dx = tx < x0 * 8 ? x0 * 8 - tx : tx > x1 * 8 + 8 ? tx - x1 * 8 - 8 : 0;
            const int dy = ty < y0 * 8 ? y0 * 8 - ty : ty > y1 * 8 + 8 ? ty - y1 * 8 - 8 : 0;
            const long dist = long(dx) * dx + long(dy) * dy;
            if (best_d < 0 || dist < best_d) {
                best_d = dist;
                *px = (x0 * 8 + x1 * 8 + 8) / 2 - o.w / 2;
                *py = std::max(0, y0 * 8 - o.h);
            }
        }
}

inline bool title_registers(const std::uint8_t* io) {
    return io16(io, 0x00) == 0x1540u && io16(io, 0x08) == 0x0400u &&
           io16(io, 0x0C) == 0x0681u;
}
inline bool menu_construction(const std::uint8_t* io, const Census& c) {
    const unsigned dc = io16(io, 0x00);
    if ((dc & 7u) != 0u) return false;                // mode 0
    if (dc & (0x0200u | 0x0800u | 0xE000u)) return false;  // BG1, BG3, windows
    if ((dc & 0x0100u) && io16(io, 0x08) != 0x0400u) return false;
    if ((dc & 0x0400u) && io16(io, 0x0C) != 0x0681u) return false;
    return c.all_prio0;
}

// The naming routine's cursor, if it noted one within kNameFresh frames.
inline bool name_cursor(std::uint64_t frame, gsr::name_entry::Cursor* out) {
    const gsr::name_entry::Cursor& c = gsr::name_entry::last();
    if (!c.seen || frame < c.frame || frame - c.frame > kNameFresh) return false;
    if (out) *out = c;
    return true;
}

// The naming routine has started and has not yet noted its cursor.
inline bool name_starting(std::uint64_t frame) {
    const gsr::name_entry::Started& s = gsr::name_entry::started();
    const gsr::name_entry::Cursor& c = gsr::name_entry::last();
    return s.seen && frame >= s.frame && frame - s.frame <= kNameStartFrames &&
           !(c.seen && c.frame >= s.frame);
}

// The routine's start: hide the keyboard's layers now, mid-frame, before it
// draws anything, rather than at the end of this present. Only where the
// bottom screen showed last frame; update() then keeps or drops the masks.
inline void on_name_start() {
    if (!state().allowed_last) return;
    gba::g_panel_hide_bg |= kMenuBg;
    gba::g_panel_hide_obj_prio |= kMenuObj;
}

// `menu_at_0`: map 0 and read_menu() agrees on the title menu this frame.
inline Screen classify(const std::uint8_t* io, const std::uint8_t* oam, unsigned map,
                       std::uint64_t frame, bool menu_at_0) {
    State& st = state();
    const Census c = census(oam);
    const bool title = map == 0u && title_registers(io) && c.n > 0 && c.all_prio0 &&
                       c.y0 >= kH * 3 / 5 && c.y1 - c.y0 <= 16;
    if (title) { st.latched = false; return Screen::Title; }
    if (map == 0u && menu_construction(io, c) &&
        (((io16(io, 0x00) & 0x0100u) && name_cursor(frame, nullptr)) || name_starting(frame))) {
        st.latched = false;
        return Screen::NameEntry;
    }
    // At map 0 the menu is the one New Game's name entry backs out to with B:
    // the map number stays 0 from New Game until a file loads, through the
    // menu and its save lists (measured, TLA). So map 0 sets the latch only
    // with the menu's own RAM and icons agreeing, and drops it only on a dark
    // screen -- neither BG0 nor BG2 on, as on the first frames of a boot
    // (measured, both games) and so of a reset, which the menu session never
    // shows (DISPCNT 0x1540 throughout).
    const bool dark = (io16(io, 0x00) & 0x0500u) == 0u;
    if (!menu_construction(io, c) || (map == 0u && dark)) st.latched = false;
    else if ((io16(io, 0x00) & 0x0100u) && (map == 1u || menu_at_0)) st.latched = true;
    return st.latched ? Screen::Menu : Screen::None;
}

// The game's icon menus as it has them this frame. The generic menu: the
// title menu and its Yes/No questions, and in play the main menu, a shop's
// menu and the Yes/No questions (all measured: the same context slot, cursor
// +0x8C and count +0x8E). The Pause menu is not the generic menu (its slot is
// null then): its cursor is the game's own byte (Game::pause_cursor) and its
// three icons stand in a column. The highlighted icon is an affine sprite at
// double size, the others plain 32x32 (measured, both games).
//
// On the title menu's strip (in_play false) every sprite on screen must be
// an icon, as it always has been there. Elsewhere the field's sprites, the
// keeper's portrait and the questions' text sprites are on screen too, so
// the icons are
// the priority-0 32x32 sprites in line with the highlighted one. False unless
// RAM and screen agree on all of it: the count is the number of icons, and
// the one highlighted icon is the cursor's. That also rejects a context
// pointer left over from another menu.
struct MenuRow {
    int n = 0, cursor = -1;
    bool column = false;                      // icons top to bottom (Pause)
    int x[kMaxOptions]{}, y[kMaxOptions]{};   // icon centres, console pixels
    int half = 16;                            // half the icons' spacing
    std::uint8_t id[kMaxOptions]{};           // option ids (kMenuIds); 0 = not read
    int tile_row = -1;                        // the context's halfword +0x94 (kMenuRow); -1 = not read
};
inline bool read_menu(const Game& g, gba::GbaBus* bus, const std::uint8_t* oam, MenuRow* out,
                      bool in_play = false, bool pause = false) {
    if (bus == nullptr) return false;
    int cursor = -1, n = -1;   // n -1: as many as the icons (Pause)
    bool column = false;
    std::uint8_t ids[kMaxOptions]{};
    std::uint32_t ctx = 0;
    int tile_row = -1;
    if (g.menu_context_slot != nullptr) {
        const std::uint32_t slot = g.menu_context_slot();
        if ((slot >> 24) != 3u || (slot & 0x7FFFu) > 0x8000u - 4u) return false;
        // Straight from the arrays: no bus side effects.
        const std::uint8_t* iw = bus->iwram_ptr() + (slot & 0x7FFFu);
        ctx = iw[0] | (iw[1] << 8) | (iw[2] << 16) | (std::uint32_t(iw[3]) << 24);
    }
    if (ctx >= 0x02000000u && ctx + kMenuCount + 2u <= 0x02040000u) {
        const std::uint8_t* ew = bus->ewram_ptr() + (ctx - 0x02000000u);
        cursor = ew[kMenuCursor] | (ew[kMenuCursor + 1] << 8);
        n = ew[kMenuCount] | (ew[kMenuCount + 1] << 8);
        if (n < 1 || n > kMaxOptions || cursor >= n) return false;
        for (int i = 0; i < n; ++i) ids[i] = ew[kMenuIds + std::uint32_t(i)];
        tile_row = ew[kMenuRow] | (ew[kMenuRow + 1] << 8);
    } else if (pause && ctx == 0u && g.pause_cursor != nullptr) {
        cursor = g.pause_cursor(bus);
        if (cursor < 0 || cursor >= kMaxOptions) return false;
        column = true;
    } else {
        return false;
    }

    struct Icon { int x, y; bool lit, twice; };
    std::array<Icon, 128> seen{};
    int k = 0, lit_at = -1;
    for (int i = 0; i < 128; ++i) {
        const std::uint8_t* e = oam + i * 8;
        const unsigned a0 = e[0] | (e[1] << 8), a1 = e[2] | (e[3] << 8), a2 = e[4] | (e[5] << 8);
        if (!(a0 & 0x100u) && (a0 & 0x200u)) continue;       // disabled
        const unsigned shape = (a0 >> 14) & 3u;
        if (shape == 3u) continue;
        int y = int(a0 & 0xFFu);
        const int x = int(a1 & 0x1FFu);
        const bool twice = (a0 & 0x300u) == 0x300u;           // affine, double size
        const int w0 = kWH[shape][(a1 >> 14) & 3u][0], h0 = kWH[shape][(a1 >> 14) & 3u][1];
        // In play, a sprite whose y is past the screen's foot comes in from
        // the top (GBATEK: y wraps at 256): a Yes/No at tile row 0 has its
        // highlight, double size, at y -11 (thor/notes/2026-12-28-field-yesno.md).
        if (in_play && y >= kH && y + h0 * (twice ? 2 : 1) > 256) y -= 256;
        if (y >= kH || x >= kW) continue;                     // parked
        if (in_play && (((a2 >> 10) & 3u) != 0u || w0 != 32 || h0 != 32)) continue;
        const int w = w0 * (twice ? 2 : 1), h = h0 * (twice ? 2 : 1);
        seen[std::size_t(k++)] = Icon{x + w / 2, y + h / 2, (a0 & 0x100u) != 0u, twice};
    }
    // The highlight is the affine icon. A Sanctum's Yes/No leaves the
    // service icons below it, two of them affine at plain size (measured,
    // TBS): when exactly one icon is affine at double size, it is the one.
    int twice_n = 0;
    for (int i = 0; i < k; ++i) twice_n += seen[std::size_t(i)].twice ? 1 : 0;
    for (int i = 0; i < k; ++i) {
        Icon& c = seen[std::size_t(i)];
        if (twice_n == 1) c.lit = c.twice;
        if (c.lit) {
            if (lit_at >= 0) return false;                    // two highlights
            lit_at = i;
        }
    }
    if (lit_at < 0) return false;
    Icon icon[kMaxOptions];
    int m = 0;
    const Icon lit_icon = seen[std::size_t(lit_at)];
    for (int i = 0; i < k; ++i) {
        // In play, only the icons in line with the highlighted one (8 px:
        // the highlight bobs a pixel or two about its row).
        if (in_play && std::abs(column ? seen[std::size_t(i)].x - lit_icon.x
                                       : seen[std::size_t(i)].y - lit_icon.y) > 8)
            continue;
        if (m == kMaxOptions) return false;
        icon[m++] = seen[std::size_t(i)];
    }
    if (!in_play && m != k) return false;
    if (n < 0) n = m;
    if (m != n || (in_play && n < 2)) return false;
    std::sort(icon, icon + n, [&](const Icon& a, const Icon& b) {
        return column ? a.y < b.y : a.x < b.x;
    });
    int lit = -1;
    for (int i = 0; i < n; ++i)
        if (icon[i].lit) lit = i;
    if (lit != cursor) return false;
    MenuRow r;
    r.n = n;
    r.cursor = cursor;
    r.column = column;
    r.tile_row = tile_row;
    for (int i = 0; i < n; ++i) {
        r.x[i] = icon[i].x;
        r.y[i] = icon[i].y;
        r.id[i] = ids[i];
        if (i > 0)
            r.half = std::min(r.half, column ? (icon[i].y - icon[i - 1].y) / 2
                                             : (icon[i].x - icon[i - 1].x) / 2);
    }
    if (r.half < 4) return false;
    *out = r;
    return true;
}

// A Yes/No in the menu slot, from RAM alone, no icons: its tile row and the
// game's cursor. The game clears the slot the frame the menu closes, so a
// context left behind is never read (kQuestionRamOnly).
inline bool read_yes_no_ram(const Game& g, gba::GbaBus* bus, int* row, int* cursor) {
    if (bus == nullptr || g.menu_context_slot == nullptr) return false;
    const std::uint32_t slot = g.menu_context_slot();
    if ((slot >> 24) != 3u || (slot & 0x7FFFu) > 0x8000u - 4u) return false;
    const std::uint8_t* iw = bus->iwram_ptr() + (slot & 0x7FFFu);
    const std::uint32_t ctx = iw[0] | (iw[1] << 8) | (iw[2] << 16) | (std::uint32_t(iw[3]) << 24);
    if (ctx < 0x02000000u || ctx + kMenuRow + 2u > 0x02040000u) return false;
    const std::uint8_t* ew = bus->ewram_ptr() + (ctx - 0x02000000u);
    const int n = ew[kMenuCount] | (ew[kMenuCount + 1] << 8);
    const int c = ew[kMenuCursor] | (ew[kMenuCursor + 1] << 8);
    const int r = ew[kMenuRow] | (ew[kMenuRow + 1] << 8);
    if (n != 2 || c < 0 || c >= 2 || ew[kMenuIds] != kOptionYes || ew[kMenuIds + 1] != kOptionNo || r < 0 ||
        r >= 20)
        return false;
    *row = r;
    *cursor = c;
    return true;
}

// Where a question on the field may be ours: the menus' switch, a playable
// map, the counter's switch and sites, no Custom Battle panel over it.
inline bool question_may_show(const Game& g, unsigned map) {
    if (!state().field_menu_enabled || map < kQuestionFirstMap || !gsr::counter_menu::state().enabled ||
        g.counter_menu == nullptr || gsr::custom_battle::panel_view().open)
        return false;
    gsr::counter_menu::Sites cs;
    return g.counter_menu(&cs);
}

// The band hidden on the top screen for a Yes/No at tile row `row`.
inline void question_band(int row, unsigned* first, unsigned* last) {
    *first = unsigned(std::max(0, row * 8 - kQuestionAbove));
    *last = unsigned(std::min(kH, row * 8 + kQuestionBelow));
}

// Where the main menu holds option `id` (member_use.h kMain*), or -1 when the
// row is not the main menu (an option it never has) or lacks that one. Not a
// fixed place: before the first Djinni the menu has no Djinn, 01 02 07, and
// Item and Status sit one place to the left (TBS prologue, stock and
// Reloaded, 2026-12-27).
inline int main_menu_place(const MenuRow& row, std::uint8_t id) {
    namespace mu = gsr::member_use;
    int at = -1;
    for (int i = 0; i < row.n; ++i) {
        const std::uint8_t o = row.id[i];
        if (o != mu::kMainPsynergy && o != mu::kMainDjinn && o != mu::kMainItem && o != mu::kMainStatus)
            return -1;
        if (o == id) at = i;
    }
    return at;
}

// A tapped option's id, when the menu has ids and no other option shares
// it; 0 otherwise (the Pause menu has none: its walks go by place). And
// where the row holds that id now, or -1.
inline std::uint8_t option_id(const MenuRow& row, int option) {
    const std::uint8_t id = row.id[option];
    for (int i = 0; i < row.n; ++i)
        if (i != option && row.id[i] == id) return 0;
    return id;
}
inline int option_place(const MenuRow& row, std::uint8_t id) {
    for (int i = 0; i < row.n; ++i)
        if (row.id[i] == id) return i;
    return -1;
}

// The option under console pixel (cx, cy): its icon's column (a row, for a
// menu standing in a column), split halfway to each neighbour, and 20 px
// either side of the icon's centre across (the highlighted icon is drawn
// larger and bobs). -1 between or beside them, which includes the label box.
inline int hit_option(const MenuRow& r, int cx, int cy) {
    for (int i = 0; i < r.n; ++i) {
        const int along = r.column ? cy - r.y[i] : cx - r.x[i];
        const int across = r.column ? cx - r.x[i] : cy - r.y[i];
        if (along >= -r.half && along < r.half && std::abs(across) <= 20) return i;
    }
    return -1;
}

// Is the bottom screen's picture empty ground all round console pixel
// (cx, cy) -- no window, icon or text within kGroundSlack pixels? That is a
// tap outside every window. Read from the mirror the panel was last given.
inline constexpr int kGroundSlack = 4;
inline bool ground_around(int cx, int cy) {
    const State& st = state();
    for (int y = std::max(0, cy - kGroundSlack); y <= std::min(kH - 1, cy + kGroundSlack); ++y)
        for (int x = std::max(0, cx - kGroundSlack); x <= std::min(kW - 1, cx + kGroundSlack); ++x) {
            const std::uint8_t* p = st.mirror.data() + (std::size_t(y) * kW + x) * 3u;
            if (p[0] != gsr::map_panel::kPreGroundR || p[1] != gsr::map_panel::kPreGroundG ||
                p[2] != gsr::map_panel::kPreGroundB)
                return false;
        }
    return true;
}

// Name entry. Is the hand sprite where the cursor says? RAM and screen must
// agree before a walk takes a step: the routine moves the hand on the frame
// after it moves the cursor.
inline bool name_hand_at(const std::uint8_t* oam, const gsr::name_entry::Cursor& c) {
    const int hx = (c.win_x + c.col) * 8 - 7, hy = (c.win_y + c.row) * 8 + 15;
    for (int i = 0; i < 128; ++i) {
        const std::uint8_t* e = oam + i * 8;
        const unsigned a0 = e[0] | (e[1] << 8), a1 = e[2] | (e[3] << 8);
        if (!(a0 & 0x100u) && (a0 & 0x200u)) continue;               // disabled
        if (((a0 >> 14) & 3u) != 0u || ((a1 >> 14) & 3u) != 1u) continue;   // 16x16
        if (int(a0 & 0xFFu) == hy && int(a1 & 0x1FFu) == hx) return true;
    }
    return false;
}

// The key under console pixel (cx, cy): {column, row} in the routine's
// numbers, from the window the cursor note gives. A key is its glyph's 8x8
// cell; a tap in the gap between two groups goes to the nearer key, and DEL
// and END reach across their three letters. Anything else is a miss.
inline bool hit_name_key(const gsr::name_entry::Cursor& c, int cx, int cy, int* col, int* row) {
    using namespace gsr::name_entry;
    const int gx = cx - (c.win_x + 1) * 8, gy = cy - (c.win_y + 1) * 8;
    if (gx < 0 || gy < 0 || gy >= kRows * 8) return false;
    const int r = gy / 8, sub = gx % 8;
    const bool actions = r == kDelRow || r == kEndRow;
    int k = gx / 8;
    if (k == 5 || k == 11) k += sub < 4 ? -1 : 1;
    else if (k == 17) k = sub >= 4 && actions ? kActionColumn : 16;
    else if (k >= kActionColumn && k < kActionColumn + 3) k = kActionColumn;
    if (!valid(k, r)) return false;
    *col = k;
    *row = r;
    return true;
}

// The shorter way round a row of n that wraps at both ends, from `cursor`
// to `target`: Right (true) or Left.
inline bool wrap_right(int cursor, int target, int n) {
    const int right = (target - cursor + n) % n;
    return right <= n - right;
}

// The one press that takes the cursor closer to {tc, tr}, by the routine's
// own rules (name_entry.h): off the action column sideways first; then to
// the row (on the action column Up swaps DEL and END); then along it, the
// shorter way round. Left and Right step over the row's valid columns.
inline std::uint16_t name_step(int c, int r, int tc, int tr) {
    using namespace gsr::name_entry;
    namespace pt = gsr::panel_touch;
    const auto along = [&](int row) -> std::uint16_t {
        int list[19], n = 0, ic = 0, it = 0;
        for (int k = 0; k <= kActionColumn; ++k)
            if (valid(k, row)) {
                if (k == c) ic = n;
                if (k == tc) it = n;
                list[n++] = k;
            }
        return wrap_right(ic, it, n) ? pt::kRight : pt::kLeft;
    };
    if (c == kActionColumn && tc != kActionColumn) return along(r);
    if (r != tr) {
        if (c == kActionColumn) return pt::kUpKey;
        const int down = (tr - r + kRows) % kRows;
        return down <= kRows - down ? pt::kDownKey : pt::kUpKey;
    }
    return along(r);
}

// New Game's questions: the row under console pixel (cx, cy), from the
// View's own row geometry (View::row_y, what both painters draw with); a
// row's band is its pitch, from 2 px above its text. On the letter grid, the
// cell (run_code::Entry::cell_at). kFlowBack: the Back the bottom screen
// draws at the left of the title line (kFlowBackW wide).
inline constexpr int kFlowMiss = -1, kFlowBack = -2, kFlowBackW = 56;
inline int hit_flow(const NewGame& ng, const gsr::new_game::View& v, int cx, int cy) {
    const int x = cx - ng.inner_x, y = cy - ng.inner_y;
    if (x < 0 || x >= ng.inner_w) return kFlowMiss;
    const int t = gsr::new_game::View::kTitleY;
    if (v.back && x < kFlowBackW && y >= t - 2 && y < t - 2 + gsr::new_game::View::kRowPitch)
        return kFlowBack;
    if (v.entry != nullptr) {
        const int cell = gsr::run_code::Entry::cell_at(x, y);
        return cell >= 0 ? cell : kFlowMiss;
    }
    for (int i = 0; i < int(v.rows.size()); ++i) {
        const int top = v.row_y(i) - 2;
        if (y >= top && y < top + gsr::new_game::View::kRowPitch) return i;
    }
    return kFlowMiss;
}

inline std::uint32_t fnv(const std::uint8_t* p, std::size_t n, std::uint32_t h) {
    for (std::size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

// The list the bottom screen's taps would act on (menu_lists.h): the
// Quality of Life menu while it shows, else the game's list whose routine
// made a frame call at most `age` frames ago.
inline constexpr std::uint32_t kQolSite = 1u;
inline bool current_list(const Game& g, const gba::GbaBus* bus, std::uint64_t now,
                         gsr::menu_lists::View* out, std::uint64_t age = 2) {
    int cursor = 0, count = 0, first = 0;
    if (g.qol_list != nullptr && g.qol_list(&cursor, &count, &first)) {
        if (count <= 0 || cursor < first || cursor >= count) return false;
        gsr::menu_lists::View v;
        v.kind = gsr::menu_lists::Kind::Grid;
        v.cursor = cursor;
        v.count = count;
        v.first = first;
        v.row = cursor - first;
        v.site = kQolSite;
        v.layout = gsr::menu_lists::kQolRows;
        *out = v;
        return true;
    }
    return gsr::menu_lists::view(bus, now, out, age);
}

// The Back button below the frame (map_panel.h PreGameView::back): the
// full-screen screens (Djinn, Quality of Life, Status...) leave no ground to
// tap for B, so B gets a button of its own. Shown while a menu or a shop in
// play is on the bottom screen -- B backs out of every one of their screens
// -- and in battle while one of its lists is up (command rows, pickers,
// targets, Status), not over the messages and the action, where B does
// nothing. Measured in thor/notes/2026-12-10-touch-back.md.
// Battle: one list hands over to the next with 3-6 frames of neither
// (command row -> target pick, measured); Back stays up through that many.
inline constexpr std::uint64_t kBackLinger = 8;
inline bool want_back(const Game& g, const gba::GbaBus* bus, std::uint64_t now, bool allowed) {
    State& st = state();
    bool want = false;
    if (allowed && (st.screen == Screen::FieldMenu || st.screen == Screen::Shop)) {
        want = true;
    } else if (allowed && st.screen == Screen::Battle) {
        // Fight / Run / Status, the battle's first row, is the battle icons'
        // row that holds Fight: B only redraws it (measured, both games).
        gsr::menu_lists::View lv;
        namespace ml = gsr::menu_lists;
        const bool list = current_list(g, bus, now, &lv) &&
               !(lv.kind == ml::Kind::Grid && lv.layout.x0 == ml::kBattleIcons.x0 &&
                 lv.layout.y0 == ml::kBattleIcons.y0 && ml::entry_of(bus, lv, ml::kBattleFight) >= 0);
        if (list) st.back_list_frame = now;
        want = list || (st.back_said && now - st.back_list_frame <= kBackLinger);
    }
    if (want != st.back_said) {
        st.back_said = want;
        std::fprintf(stderr, "[back] %s at frame %llu (%s)\n", want ? "shown" : "hidden",
                     static_cast<unsigned long long>(now), screen_name(st.screen));
        GSR_PANEL_LOG("back %s (%s)", want ? "shown" : "hidden", screen_name(st.screen));
    }
    return want;
}

// Does the player have control on the field? The game's field button poll
// ran within the last kUsePollFresh frames (autosave.h notes it: it runs only
// then, never during a menu, a shop's talk, dialogue or battle; measured),
// with the poll in its ordinary mode (radial_psynergy's `special` byte), the
// Psynergy ring shut, and no menu, shop or battle up by RAM.
inline bool player_has_control(const Game& g, gba::GbaBus* bus, unsigned map, std::uint64_t now) {
    namespace as = gsr::autosave;
    if (!as::poll_seen || now < as::poll_frame || now - as::poll_frame > kUsePollFresh) return false;
    const gsr::radial_psynergy::Game* rg = gsr::radial_psynergy::game;
    if (rg == nullptr) return false;
    const std::uint32_t field = bus->read32(rg->field);
    if (field == 0u || (rg->special != 0u && bus->read8(field + rg->special) != 0u)) return false;
    {
        std::lock_guard<std::mutex> held(gsr::radial_psynergy::lock);
        if (gsr::radial_psynergy::open) return false;
    }
    if (g.field_menu_open != nullptr && g.field_menu_open(bus, map)) return false;
    if (g.shop_open != nullptr && g.shop_open(bus, map)) return false;
    if (g.battle_active != nullptr && g.battle_active(bus)) return false;
    return true;
}

// Backing out of the game's menu after a walk failed or finished: a B at most
// every kUseBackEvery frames, at most kUseMaxBacks of them, until the player
// has control again. Never B into a battle.
enum class BackOut { Waiting, Pressed, Control, Battle, GaveUp };
inline BackOut back_out(const Game& g, gba::GbaBus* bus, unsigned map, std::uint64_t now, int* backs,
                        std::uint64_t* back_at) {
    if (player_has_control(g, bus, map, now)) return BackOut::Control;
    if (g.battle_active != nullptr && g.battle_active(bus)) return BackOut::Battle;
    if (*backs >= kUseMaxBacks) return BackOut::GaveUp;
    if (!gsr::panel_touch::idle() || now < *back_at + kUseBackEvery) return BackOut::Waiting;
    gsr::panel_touch::press(gsr::panel_touch::kB);
    ++*backs;
    *back_at = now;
    return BackOut::Pressed;
}

// Busy with any walk that presses buttons? A new one waits for none.
inline bool any_walk(const State& st) {
    return st.walk_target >= 0 || st.menu_target >= 0 || st.list_target >= 0 ||
           st.use_phase != UsePhase::Idle || st.party_phase != PartyPhase::Idle ||
           st.dj_phase != DjinnPhase::Idle || !gsr::panel_touch::idle();
}

// The party order as the game has it: the first `n` ids, or false.
inline bool read_order(gba::GbaBus* bus, int n, std::array<int, 8>* out) {
    const gsr::challenge::Game* cg = gsr::challenge::game;
    if (cg == nullptr || cg->order == 0u || n <= 0 || n > 8) return false;
    for (int i = 0; i < n; ++i) (*out)[std::size_t(i)] = bus->read8(cg->order + std::uint32_t(i));
    return true;
}
// Where character `hero` stands in the game's order (its first `n`), or -1.
inline int order_place(gba::GbaBus* bus, int n, int hero) {
    std::array<int, 8> order{};
    if (!read_order(bus, n, &order)) return -1;
    for (int i = 0; i < n; ++i)
        if (order[std::size_t(i)] == hero) return i;
    return -1;
}

// Tap-to-use (member_use.h): the party panel's request, checked here and
// walked through the game's own menu one press at a time, each chosen from
// the cursor the game has NOW (as the menu taps' walks): Select; the main
// menu's Item or Psynergy, A; the member's head, A; the row (Left/Right for
// its page, Up/Down for the row), A; for an item, Use, A. Then the game's
// screens take over. A step whose screen does not come in time, or whose
// list is not the one the tab showed, backs out with B until the player
// has control again, and stops.
inline void use_walk(const Game& g, gba::GbaBus* bus, const gba::GbaPpu* ppu, const std::uint8_t* oam,
                     unsigned map) {
    State& st = state();
    namespace mu = gsr::member_use;
    namespace ml = gsr::menu_lists;
    namespace pt = gsr::panel_touch;
    const std::uint64_t now = ppu->frame_count();
    mu::Request& q = mu::request();
    // Nothing asked and nothing under way: the sites are not even read (their
    // addresses are mapped for USA only, as every list site's).
    if (!q.pending && st.use_phase == UsePhase::Idle) return;
    mu::Sites sites;
    const bool have_sites = g.use_sites != nullptr && g.use_sites(&sites);
    const bool item = st.use.kind == mu::Kind::Item;
    const bool status = st.use.kind == mu::Kind::Status;
    const char* kind_name = item ? "item" : status ? "Status" : "Psynergy";

    if (q.pending) {
        q.pending = false;
        const mu::Request r = q;
        const bool ritem = r.kind == mu::Kind::Item;
        const bool rstatus = r.kind == mu::Kind::Status;
        const char* why = nullptr;
        std::uint16_t word = 0;
        if (st.use_phase != UsePhase::Idle) why = "a walk is under way";
        else if (!have_sites) why = "no menu sites for this game";
        else if (rstatus && sites.status_who == 0u) why = "no Status site for this game";
        else if (now < r.frame || now - r.frame > 3u) why = "stale";
        else if (!player_has_control(g, bus, map, now)) why = "the player does not have control";
        else if (st.walk_target >= 0 || st.menu_target >= 0 || st.list_target >= 0 || !pt::idle())
            why = "another walk is under way";
        else if (ritem && ((word = mu::item_slot_word(*bus, unsigned(r.hero), r.row)) & 0x1FFu) != unsigned(r.id))
            why = "the item is not there";
        else if (ritem && !mu::item_usable(*bus, sites, unsigned(r.hero), word))
            why = "the game has no Use for it";
        else if (rstatus && order_place(bus, r.count, r.hero) < 0)
            why = "the member is not in the game's party";
        else if (!ritem && !rstatus && !mu::psy_usable(*bus, unsigned(r.hero), unsigned(r.id)))
            why = "not enough PP";
        std::fprintf(stderr, "[use] %s row %d (id %d, member %d) at frame %llu: %s%s\n",
                     ritem ? "item" : rstatus ? "Status" : "Psynergy", r.row, r.id, r.member,
                     static_cast<unsigned long long>(now), why ? "ignored, " : "Select", why ? why : "");
        GSR_PANEL_LOG("use %s row=%d id=%d member=%d: %s", ritem ? "item" : rstatus ? "status" : "psy", r.row,
                      r.id, r.member, why ? why : "start");
        if (why != nullptr) return;
        st.use = r;
        st.use_phase = UsePhase::Main;
        st.use_since = now;
        st.use_steps = st.use_menu_frames = st.use_backs = 0;
        pt::press(pt::kSelect);
        return;
    }
    if (st.use_phase == UsePhase::Idle) return;
    pt::drop_taps();   // taps during the walk are dropped, as during every walk

    if (st.use_phase == UsePhase::Back) {
        switch (back_out(g, bus, map, now, &st.use_backs, &st.use_back_at)) {
        case BackOut::Control:
            std::fprintf(stderr, "[use] backed out at frame %llu (%d B)\n", static_cast<unsigned long long>(now),
                         st.use_backs);
            GSR_PANEL_LOG("use backed out (%d B)", st.use_backs);
            st.use_phase = UsePhase::Idle;
            break;
        case BackOut::Battle: st.use_phase = UsePhase::Idle; break;
        case BackOut::GaveUp:
            std::fprintf(stderr, "[use] stopped backing out at frame %llu (%d B, no control yet)\n",
                         static_cast<unsigned long long>(now), st.use_backs);
            GSR_PANEL_LOG("use stopped backing out");
            st.use_phase = UsePhase::Idle;
            break;
        case BackOut::Pressed:
            std::fprintf(stderr, "[use] backing out: B at frame %llu\n", static_cast<unsigned long long>(now));
            break;
        case BackOut::Waiting: break;
        }
        return;
    }

    // The main menu, counted every frame: it must read the same a few
    // frames running before a press.
    MenuRow row;
    int target = -1;   // the option's place in the main menu
    if (st.use_phase == UsePhase::Main && read_menu(g, bus, oam, &row, true, false))
        target = main_menu_place(row, item ? mu::kMainItem : status ? mu::kMainStatus : mu::kMainPsynergy);
    const bool menu = target >= 0;
    st.use_menu_frames = menu ? st.use_menu_frames + 1 : 0;

    const auto step = [&](std::uint16_t key, const char* name, int at, int to) {
        pt::press(key);
        ++st.use_steps;
        std::fprintf(stderr, "[use] %s: %s at frame %llu (%d -> %d)\n", use_phase_name(st.use_phase), name,
                     static_cast<unsigned long long>(now), at, to);
    };
    const auto next = [&](UsePhase p) {
        pt::press(pt::kA);
        std::fprintf(stderr, "[use] %s: A at frame %llu\n", use_phase_name(st.use_phase),
                     static_cast<unsigned long long>(now));
        st.use_phase = p;
        st.use_since = now;
    };
    const char* abandon = nullptr;
    ml::View v;
    if (g.battle_active != nullptr && g.battle_active(bus)) {
        st.use_phase = UsePhase::Idle;
        std::fprintf(stderr, "[use] stopped: a battle\n");
        return;
    } else if (now - st.use_since > kUseStepFrames) {
        abandon = "the screen did not come";
    } else if (st.use_steps > kUseMaxSteps) {
        abandon = "too many moves";
    } else if (!pt::idle()) {
        // the last press is still held or just released
    } else if (st.use_phase == UsePhase::Main) {
        if (st.use_menu_frames >= kUseMenuSettle) {
            if (row.cursor == target && status && st.use.count == 1) {
                // A party of one: taken as going straight to the screen
                // (unmeasured; no such state).
                next(UsePhase::Idle);
                std::fprintf(stderr, "[use] Status of a party of one; the game takes over\n");
                GSR_PANEL_LOG("use status member=0 chosen");
            } else if (row.cursor == target) {
                next(UsePhase::Who);
            } else {
                const bool go_right = wrap_right(row.cursor, target, row.n);
                step(go_right ? pt::kRight : pt::kLeft, go_right ? "Right" : "Left", row.cursor, target);
            }
        }
    } else if (st.use_phase == UsePhase::Who) {
        const std::uint32_t who = item ? sites.who_item : status ? sites.status_who : sites.who_psy;
        const std::uint32_t which = item ? sites.which_item : sites.which_psy;
        if (current_list(g, bus, now, &v) && v.kind == ml::Kind::Grid && v.site == who) {
            // The member by who it is: the hero's place in the game's order
            // now, whichever row the panel showed it on.
            const int at = order_place(bus, v.count, st.use.hero);
            if (at < 0) abandon = "the member is not in the game's party";
            else if (v.cursor == at && status) {
                next(UsePhase::Idle);
                std::fprintf(stderr, "[use] Status of member %d (hero %d) chosen; the game takes over\n", at,
                             st.use.hero);
                GSR_PANEL_LOG("use status member=%d hero=%d chosen", at, st.use.hero);
            }
            else if (v.cursor == at) next(UsePhase::Which);
            else step(at > v.cursor ? pt::kRight : pt::kLeft, at > v.cursor ? "Right" : "Left", v.cursor, at);
        } else if (!status && current_list(g, bus, now, &v) && v.site == which &&
                   order_place(bus, 1, st.use.hero) == 0) {
            st.use_phase = UsePhase::Which;   // a party of one: no "Whose?"
            st.use_since = now;
        }
    } else if (st.use_phase == UsePhase::Which) {
        const std::uint32_t which = item ? sites.which_item : sites.which_psy;
        if (current_list(g, bus, now, &v) && v.kind == ml::Kind::List && v.site == which) {
            // The row: a Psynergy by its id in the game's own list; an item by
            // its place, the item command grid checking the game's item and
            // owner before Use (below).
            const int want = item ? st.use.row : mu::psy_list_place(*bus, sites, v.count, st.use.id);
            const int page = want / ml::kRows, r = want % ml::kRows, at = v.first / ml::kRows;
            if (want < 0) {
                abandon = "the Psynergy is not in the game's list";
            } else if (item && v.count != st.use.count) {
                abandon = "the game's list is not the tab's";
            } else if (at != page) {
                step(page > at ? pt::kRight : pt::kLeft, page > at ? "Right" : "Left", v.cursor, want);
            } else if (v.row != r) {
                step(r > v.row ? pt::kDownKey : pt::kUpKey, r > v.row ? "Down" : "Up", v.cursor, want);
            } else if (item) {
                next(UsePhase::Commands);
            } else {
                next(UsePhase::Idle);
                std::fprintf(stderr, "[use] Psynergy %d at row %d chosen; the game takes over\n", st.use.id, want);
                GSR_PANEL_LOG("use psy id=%d row=%d chosen", st.use.id, want);
            }
        }
    } else if (st.use_phase == UsePhase::Commands) {
        if (current_list(g, bus, now, &v) && v.kind == ml::Kind::Grid && v.site == sites.commands) {
            // The game's own item and owner, and its Use switch (member_use.h).
            std::uint32_t ctx = 0, flags = 0;
            const bool read = ml::iwram_word(bus, sites.context_slot, &ctx) &&
                              ((ctx >> 24) == 2u || (ctx >> 24) == 3u) &&
                              ml::iwram_word(bus, v.sp + mu::kCommandBytes, &flags);
            const unsigned word = read ? bus->read16(ctx + sites.item_word) : 0u;
            const unsigned owner = read ? bus->read8(ctx + sites.item_owner) : 0xFFu;
            if (!read || (word & 0x1FFu) != unsigned(st.use.id) || int(owner) != st.use.hero) {
                abandon = "the game picked another item";
            } else if ((flags & 0xFFu) != 1u) {
                abandon = "the game's Use is off";
            } else if (v.cursor == mu::kUse) {
                next(UsePhase::Idle);
                std::fprintf(stderr, "[use] Use on item row %d; the game takes over\n", st.use.row);
                GSR_PANEL_LOG("use item row=%d Use", st.use.row);
            } else {
                const bool up = v.cursor >= v.layout.cols;
                step(up ? pt::kUpKey : pt::kLeft, up ? "Up" : "Left", v.cursor, mu::kUse);
            }
        }
    }
    if (abandon != nullptr) {
        std::fprintf(stderr, "[use] %s walk abandoned at frame %llu (%s): %s\n", kind_name,
                     static_cast<unsigned long long>(now), use_phase_name(st.use_phase), abandon);
        GSR_PANEL_LOG("use walk abandoned (%s): %s", use_phase_name(st.use_phase), abandon);
        st.use_phase = player_has_control(g, bus, map, now) ? UsePhase::Idle : UsePhase::Back;
        st.use_backs = 0;
        st.use_back_at = 0;
    }
}

// The party move (panel_drag.h): the party panel's request, checked here and
// walked through the game's own menu one press at a time, each chosen from
// what the game has NOW: Select; the main menu's Status, A; on "whose
// status?" the hand to the member (Left/Right), then R (one place later) or
// L (one place earlier), re-reading the order after each; B to the field.
// The order must always read as the panel's with that one member moved;
// anything else, or a screen that does not come, backs out with B.
inline void party_walk(const Game& g, gba::GbaBus* bus, const gba::GbaPpu* ppu, const std::uint8_t* oam,
                       unsigned map) {
    State& st = state();
    namespace pd = gsr::panel_drag;
    namespace ml = gsr::menu_lists;
    namespace pt = gsr::panel_touch;
    const std::uint64_t now = ppu->frame_count();
    pd::PartyMove& q = pd::party_move();
    if (!q.pending && st.party_phase == PartyPhase::Idle) return;
    gsr::member_use::Sites sites;
    const bool have_sites = g.use_sites != nullptr && g.use_sites(&sites) && sites.status_who != 0u;

    // The order with the member at `from` moved to `at`.
    const auto moved = [](const pd::PartyMove& m, int at) {
        std::array<int, 8> o{};
        int k = 0;
        for (int i = 0; i < m.members; ++i)
            if (i != m.from) o[std::size_t(k++)] = m.heroes[std::size_t(i)];
        for (int i = m.members - 1; i > at; --i) o[std::size_t(i)] = o[std::size_t(i - 1)];
        o[std::size_t(at)] = m.heroes[std::size_t(m.from)];
        return o;
    };
    const auto same = [](const std::array<int, 8>& a, const std::array<int, 8>& b, int n) {
        for (int i = 0; i < n; ++i)
            if (a[std::size_t(i)] != b[std::size_t(i)]) return false;
        return true;
    };

    if (q.pending) {
        q.pending = false;
        const pd::PartyMove r = q;
        std::array<int, 8> order{};
        const char* why = nullptr;
        if (st.party_phase != PartyPhase::Idle) why = "a walk is under way";
        else if (!have_sites) why = "no Status site for this game";
        else if (now < r.frame || now - r.frame > 3u) why = "stale";
        else if (r.from < 0 || r.to < 0 || r.from >= r.members || r.to >= r.members || r.from == r.to)
            why = "no such place";
        else if (!player_has_control(g, bus, map, now)) why = "the player does not have control";
        else if (any_walk(st)) why = "another walk is under way";
        else if (!read_order(bus, r.members, &order) || !same(order, moved(r, r.from), r.members))
            why = "the game's order is not the panel's";
        std::fprintf(stderr, "[drag] party %d -> %d at frame %llu: %s%s\n", r.from, r.to,
                     static_cast<unsigned long long>(now), why ? "ignored, " : "Select", why ? why : "");
        GSR_PANEL_LOG("drag party %d->%d: %s", r.from, r.to, why ? why : "start");
        if (why != nullptr) return;
        st.party = r;
        st.party_phase = PartyPhase::Main;
        st.party_moved = false;
        st.party_since = now;
        st.party_steps = st.party_menu_frames = st.party_backs = 0;
        pt::press(pt::kSelect);
        return;
    }
    pt::drop_taps();   // taps and drags during the walk are dropped

    if (st.party_phase == PartyPhase::Back) {
        switch (back_out(g, bus, map, now, &st.party_backs, &st.party_back_at)) {
        case BackOut::Control:
            std::fprintf(stderr, "[drag] party: %s at frame %llu (%d B)\n",
                         st.party_moved ? "moved, back in the field" : "backed out",
                         static_cast<unsigned long long>(now), st.party_backs);
            GSR_PANEL_LOG("drag party %s (%d B)", st.party_moved ? "done" : "backed out", st.party_backs);
            st.party_phase = PartyPhase::Idle;
            break;
        case BackOut::Battle: st.party_phase = PartyPhase::Idle; break;
        case BackOut::GaveUp:
            std::fprintf(stderr, "[drag] party: stopped backing out at frame %llu (%d B, no control yet)\n",
                         static_cast<unsigned long long>(now), st.party_backs);
            GSR_PANEL_LOG("drag party stopped backing out");
            st.party_phase = PartyPhase::Idle;
            break;
        case BackOut::Pressed:
            std::fprintf(stderr, "[drag] party: B at frame %llu\n", static_cast<unsigned long long>(now));
            break;
        case BackOut::Waiting: break;
        }
        return;
    }

    MenuRow row;
    int status_at = -1;   // Status's place in the main menu
    if (st.party_phase == PartyPhase::Main && read_menu(g, bus, oam, &row, true, false))
        status_at = main_menu_place(row, gsr::member_use::kMainStatus);
    const bool menu = status_at >= 0;
    st.party_menu_frames = menu ? st.party_menu_frames + 1 : 0;
    const auto step = [&](std::uint16_t key, const char* name, int at, int to) {
        pt::press(key);
        ++st.party_steps;
        st.party_since = now;
        std::fprintf(stderr, "[drag] party %s: %s at frame %llu (%d -> %d)\n", party_phase_name(st.party_phase),
                     name, static_cast<unsigned long long>(now), at, to);
    };
    const char* abandon = nullptr;
    ml::View v;
    if (g.battle_active != nullptr && g.battle_active(bus)) {
        st.party_phase = PartyPhase::Idle;
        std::fprintf(stderr, "[drag] party: stopped, a battle\n");
        return;
    } else if (now - st.party_since > kUseStepFrames) {
        abandon = "the screen did not come";
    } else if (st.party_steps > kUseMaxSteps) {
        abandon = "too many moves";
    } else if (!pt::idle()) {
        // the last press is still held or just released
    } else if (st.party_phase == PartyPhase::Main) {
        if (st.party_menu_frames >= kUseMenuSettle) {
            if (row.cursor == status_at) {
                pt::press(pt::kA);
                std::fprintf(stderr, "[drag] party main menu: A at frame %llu\n", static_cast<unsigned long long>(now));
                st.party_phase = PartyPhase::Who;
                st.party_since = now;
            } else {
                const bool go_right = wrap_right(row.cursor, status_at, row.n);
                step(go_right ? pt::kRight : pt::kLeft, go_right ? "Right" : "Left", row.cursor, status_at);
            }
        }
    } else if (st.party_phase == PartyPhase::Who) {
        std::array<int, 8> order{};
        if (current_list(g, bus, now, &v) && v.kind == ml::Kind::Grid && v.site == sites.status_who) {
            // Where the member is now: the order must be the panel's with
            // that member moved and nothing else.
            int at = -1;
            if (v.count < st.party.members || !read_order(bus, st.party.members, &order)) {
                abandon = "the game's party is not the panel's";
            } else {
                for (int i = 0; i < st.party.members; ++i)
                    if (order[std::size_t(i)] == st.party.heroes[std::size_t(st.party.from)]) at = i;
                if (at < 0 || !same(order, moved(st.party, at), st.party.members))
                    abandon = "the game's order is not the panel's";
            }
            if (abandon != nullptr) {
            } else if (at == st.party.to) {
                std::fprintf(stderr, "[drag] party: member %d now at %d at frame %llu (%d presses); B to the field\n",
                             st.party.from, at, static_cast<unsigned long long>(now), st.party_steps);
                GSR_PANEL_LOG("drag party moved %d->%d", st.party.from, at);
                st.party_moved = true;
                st.party_phase = PartyPhase::Back;
                st.party_backs = 0;
                st.party_back_at = 0;
            } else if (v.cursor != at) {
                step(at > v.cursor ? pt::kRight : pt::kLeft, at > v.cursor ? "Right" : "Left", v.cursor, at);
            } else {
                const bool later = st.party.to > at;
                step(later ? pt::kR : pt::kL, later ? "R" : "L", at, at + (later ? 1 : -1));
            }
        }
    }
    if (abandon != nullptr) {
        std::fprintf(stderr, "[drag] party walk abandoned at frame %llu (%s): %s\n",
                     static_cast<unsigned long long>(now), party_phase_name(st.party_phase), abandon);
        GSR_PANEL_LOG("drag party abandoned (%s): %s", party_phase_name(st.party_phase), abandon);
        st.party_phase = player_has_control(g, bus, map, now) ? PartyPhase::Idle : PartyPhase::Back;
        st.party_moved = false;
        st.party_backs = 0;
        st.party_back_at = 0;
    }
}

// The Djinn drag's walk (panel_drag.h), started by a drop on the Djinn
// screen (below, update()). Closed loop like the list walk: the cursor
// re-read from the screen's frame call before every press.
inline void djinn_walk(const Game& g, gba::GbaBus* bus, const gba::GbaPpu* ppu) {
    State& st = state();
    namespace ml = gsr::menu_lists;
    namespace pt = gsr::panel_touch;
    if (st.dj_phase == DjinnPhase::Idle) return;
    pt::drop_taps();
    const std::uint64_t now = ppu->frame_count();
    ml::View v;
    const bool seen = current_list(g, bus, now, &v, kListGone);
    const bool djinn = seen && v.kind == ml::Kind::Djinn && v.site == st.dj_site;
    const bool fresh = djinn && current_list(g, bus, now, &v);   // its routine is running now
    const bool confirm = !djinn && seen && v.kind == ml::Kind::Confirm && current_list(g, bus, now, &v);
    if (st.screen != Screen::FieldMenu || (g.battle_active != nullptr && g.battle_active(bus))) {
        std::fprintf(stderr, "[drag] djinn: stopped at frame %llu (%s), the menu went away\n",
                     static_cast<unsigned long long>(now), djinn_phase_name(st.dj_phase));
        GSR_PANEL_LOG("drag djinn stopped: the menu went away");
        st.dj_phase = DjinnPhase::Idle;
        return;
    }
    if (st.dj_phase == DjinnPhase::Back) {
        if (fresh && !v.choice) {
            std::fprintf(stderr, "[drag] djinn: backed out at frame %llu (%d B)\n",
                         static_cast<unsigned long long>(now), st.dj_backs);
            GSR_PANEL_LOG("drag djinn backed out (%d B)", st.dj_backs);
            st.dj_phase = DjinnPhase::Idle;
        } else if (st.dj_backs >= kDjinnMaxBacks) {
            std::fprintf(stderr, "[drag] djinn: stopped backing out at frame %llu\n",
                         static_cast<unsigned long long>(now));
            st.dj_phase = DjinnPhase::Idle;
        } else if (pt::idle() && now >= st.dj_back_at + kUseBackEvery) {
            pt::press(pt::kB);
            ++st.dj_backs;
            st.dj_back_at = now;
            std::fprintf(stderr, "[drag] djinn: B at frame %llu\n", static_cast<unsigned long long>(now));
        }
        return;
    }
    const auto step = [&](std::uint16_t key, const char* name) {
        pt::press(key);
        ++st.dj_steps;
        st.dj_since = now;
        std::fprintf(stderr, "[drag] djinn %s: %s at frame %llu (cursor %d)\n", djinn_phase_name(st.dj_phase),
                     name, static_cast<unsigned long long>(now), v.cursor);
    };
    const auto next = [&](DjinnPhase p) {
        pt::press(pt::kA);
        std::fprintf(stderr, "[drag] djinn %s: A at frame %llu\n", djinn_phase_name(st.dj_phase),
                     static_cast<unsigned long long>(now));
        st.dj_phase = p;
        st.dj_since = now;
    };
    const char* abandon = nullptr;
    if (now - st.dj_since > kUseStepFrames) {
        abandon = "the screen did not come";
    } else if (st.dj_steps > kUseMaxSteps) {
        abandon = "too many moves";
    } else if (!pt::idle()) {
        // the last press is still held or just released
    } else if (st.dj_phase == DjinnPhase::Pick) {
        if (fresh && !v.choice) {
            // The Djinni by what it is (its member and its id), where it is now.
            const int col = v.cursor / 16, row = v.cursor % 16;
            const int e = st.dj_id >= 0 ? ml::entry_of(bus, v, st.dj_id) : st.dj_col * 16 + st.dj_row;
            const int to_col = e / 16, to_row = e % 16;
            if (e < 0 || to_col >= v.cols || to_row >= v.col_rows[to_col]) abandon = "the Djinni is not there";
            else if (col != to_col) step(to_col > col ? pt::kRight : pt::kLeft, to_col > col ? "Right" : "Left");
            else if (row != to_row) step(to_row > row ? pt::kDownKey : pt::kUpKey, to_row > row ? "Down" : "Up");
            else next(DjinnPhase::Choose);
        }
    } else if (st.dj_phase == DjinnPhase::Choose) {
        if (fresh && v.choice && v.choice_grid) {
            // The Lost Age: the hand over the members; the game decides Give
            // or Trade (with the Djinni under the hand) by its own rule.
            // The member dropped on, and the Djinni dropped on if any, by id.
            const int col = v.cursor / 16;
            const int e = st.dj_to_id >= 0 ? ml::entry_of(bus, v, st.dj_to_id)
                          : st.dj_to_col * 16 + (st.dj_to_row >= 0 ? st.dj_to_row : ml::kDjinnAnyRow);
            const int to_col = e < 0 ? v.cols : e / 16, to_row = e % 16 == ml::kDjinnAnyRow ? -1 : e % 16;
            if (to_col >= v.cols) abandon = "no such member";
            else if (col != to_col)
                step(to_col > col ? pt::kRight : pt::kLeft, to_col > col ? "Right" : "Left");
            else if (to_row >= 0 && to_row < v.col_rows[col] && v.choice_row >= 0 && v.choice_row != to_row)
                step(to_row > v.choice_row ? pt::kDownKey : pt::kUpKey, to_row > v.choice_row ? "Down" : "Up");
            else next(DjinnPhase::Confirm);
        } else if (fresh && v.choice) {
            // The Broken Seal: one option per member, Set/Standby on its
            // own, Trade or Give on another's (measured with two and three).
            // Option k is member k's: the member dropped on, by id.
            const int option = v.cursor / 16;
            const int e = st.dj_to_member >= 0 ? ml::entry_of(bus, v, st.dj_to_member) : st.dj_to_col * 16;
            const int to = e < 0 ? v.cols : e / 16;
            if (to >= v.cols) abandon = "no such option";
            else if (option != to)
                step(to > option ? pt::kRight : pt::kLeft, to > option ? "Right" : "Left");
            else next(DjinnPhase::Confirm);
        }
    } else if (st.dj_phase == DjinnPhase::Confirm) {
        if (confirm) {
            if (v.cols == 0) {
                abandon = "the game asks to Set it";
            } else {
                pt::press(pt::kA);
                std::fprintf(stderr, "[drag] djinn: A on \"Is this OK?\" at frame %llu; the game takes over\n",
                             static_cast<unsigned long long>(now));
                GSR_PANEL_LOG("drag djinn %d.%d -> %d confirmed", st.dj_col, st.dj_row, st.dj_to_col);
                st.dj_phase = DjinnPhase::Idle;
            }
        }
    }
    if (abandon != nullptr) {
        std::fprintf(stderr, "[drag] djinn walk abandoned at frame %llu (%s): %s\n",
                     static_cast<unsigned long long>(now), djinn_phase_name(st.dj_phase), abandon);
        GSR_PANEL_LOG("drag djinn abandoned (%s): %s", djinn_phase_name(st.dj_phase), abandon);
        st.dj_phase = fresh && !v.choice ? DjinnPhase::Idle : DjinnPhase::Back;
        st.dj_backs = 0;
        st.dj_back_at = 0;
    }
}

// Once per presented frame, from each game's publish_from_bus(), BEFORE
// anything in it can return early. Returns the pre-game view to show, or null
// when there is nothing mirrored this frame.
inline const gsr::map_panel::PreGameView* update(const Game& g, gba::GbaBus* bus,
                                                 const gba::GbaPpu* ppu, unsigned map) {
    State& st = state();
    st.next_bg = st.next_obj = st.next_bg_prio = 0;
    st.next_first_row = st.next_last_row = 0;
    st.next_keep_n = 0;
    st.next_hold = st.next_hold_bg = false;
    st.next_flow = false;
    gsr::name_entry::started().listener = on_name_start;
    // The bottom screen's touches, turned into taps once a frame
    // (panel_touch.h). Before anything below can return early.
    gsr::panel_touch::pump();
    // A drag's overlay is set again each frame by the screen that owns it.
    gsr::map_panel::drag_overlay().on = false;
    // A drag's walk is under way: every touch is dropped, as during the
    // other walks (party_walk, djinn_walk).
    if (st.party_phase != PartyPhase::Idle || st.dj_phase != DjinnPhase::Idle)
        gsr::panel_touch::drop_taps();
    // The frame the top screen is showing, as the VBlank latch captured it:
    // its first row's registers and its OAM. The live bus can already be
    // part-way into the next frame by the time this runs.
    if (bus == nullptr || ppu == nullptr || !ppu->has_latched_native_scene_state())
        return nullptr;
    const std::uint8_t* io = ppu->latched_native_line_io();
    const std::uint8_t* oam = ppu->latched_native_oam();
    const Screen before = st.screen;
    MenuRow menu_row;
    const bool menu_at_0 = map == 0u && read_menu(g, bus, oam, &menu_row);
    st.screen = classify(io, oam, map, ppu->frame_count(), menu_at_0);
    // The main menu in play. Only where no pre-game screen was recognised:
    // those are decided by their construction and the title menu's latch.
    // With F1's switch off it is never recognised, so the party panel and its
    // taps behave exactly as they did before it existed.
    if (menu_trace_on())
        st.tr_pres_flag = g.field_menu_open != nullptr && g.field_menu_open(bus, map);
    if (st.screen == Screen::None && st.field_menu_enabled && g.field_menu_open != nullptr &&
        g.field_menu_open(bus, map)) {
        st.screen = Screen::FieldMenu;
        st.menu_tail = kMenuTail;
    } else if (st.screen == Screen::None && st.menu_tail > 0) {
        // The flag drops before the party window has left the graphics
        // card's picture (TBS tbs.state3: 2 frames, 4064 px each, card path
        // only; trip note 2026-12-17). The menu stays recognised that long,
        // so the card keeps standing down; nothing below is tappable then.
        --st.menu_tail;
        st.screen = Screen::FieldMenu;
        gsr::panel_touch::drop_taps();
    } else {
        st.menu_tail = 0;
    }
    // A shop, under the menus' switch: the same move (BG0 + priority 0).
    if (st.screen == Screen::None && st.field_menu_enabled && g.shop_open != nullptr &&
        g.shop_open(bus, map))
        st.screen = Screen::Shop;
    // Battle: the battle slot, on a frame built as a battle. With F1's switch
    // off it is never recognised, so the bottom screen is what it was.
    if (st.screen == Screen::None && st.battle_enabled && g.battle_active != nullptr &&
        g.battle_active(bus) && gsr::battle::is_battle_frame(io16(io, 0)))
        st.screen = Screen::Battle;
    // A Yes/No asked on the field, no menu or shop up (an NPC's question):
    // on our counter's page below, the speaker's text on top, under the
    // menus' switch and the counter's (thor/notes/2026-12-28-field-yesno.md).
    // The generic menu with exactly the options Yes (05) and No (06), RAM and
    // screen agreeing (read_menu). A frame or two of disagreement (the
    // highlight moving on a walk's Right) keeps it, unless A or B was pressed
    // since: the answer. Custom Battle's opponent panel (custom_battle.h)
    // takes the keys over its Yes/No: not then. Its first frames, before the
    // icons are drawn, from RAM alone (kQuestionRamOnly): the band went up
    // at that VBlank (at_capture).
    if (st.screen == Screen::None && question_may_show(g, map)) {
        const std::uint64_t now = ppu->frame_count();
        MenuRow q;
        int ram_row = -1, ram_cursor = -1;
        const bool ram = read_yes_no_ram(g, bus, &ram_row, &ram_cursor);
        if (!ram) st.question_ram_since = 0;
        else if (st.question_ram_since == 0u) st.question_ram_since = now;
        const std::uint16_t keys = std::uint16_t(~(bus->io().raw()[0x130] | (bus->io().raw()[0x131] << 8)));
        const auto since = [&](bool seen, std::uint64_t f) { return seen && f + 1u >= st.question_seen; };
        if (read_menu(g, bus, oam, &q, true) && q.n == 2 && q.id[0] == kOptionYes && q.id[1] == kOptionNo &&
            q.tile_row >= 0 && q.tile_row < 20) {
            st.screen = Screen::Question;
            st.question_seen = now;
            st.question_row = q.tile_row;
        } else if (ram && now >= st.question_ram_since && now - st.question_ram_since <= kQuestionRamOnly) {
            st.screen = Screen::Question;
            st.question_seen = now;
            st.question_row = ram_row;
        } else if (st.question_row >= 0 && now >= st.question_seen && now - st.question_seen <= kQuestionLinger &&
                   (keys & (gsr::panel_touch::kA | gsr::panel_touch::kB)) == 0u &&
                   !since(st.a_seen, st.last_a_frame) && !since(st.b_seen, st.last_b_frame)) {
            st.screen = Screen::Question;
        }
    } else {
        st.question_ram_since = 0;
    }
    if (st.screen == Screen::Question) {
        st.question_tail = kQuestionTail;
    } else if (st.screen == Screen::None && before == Screen::Question && st.question_tail > 0 &&
               st.question_row >= 0 && !gsr::custom_battle::panel_view().open) {
        --st.question_tail;
        st.screen = Screen::Question;
        gsr::panel_touch::drop_taps();
    }
    if ((st.screen == Screen::Question) != (before == Screen::Question)) {
        std::fprintf(stderr, "[question] %s at frame %llu (Yes/No tile row %d)\n",
                     st.screen == Screen::Question ? "up" : "gone", static_cast<unsigned long long>(ppu->frame_count()),
                     st.question_row);
        GSR_PANEL_LOG("question %s row=%d", st.screen == Screen::Question ? "up" : "gone", st.question_row);
    }
    if (st.screen != Screen::Question) st.question_row = -1;
    // New Game's questions, open or not. They and the name entry never share
    // a frame (the game is held between names while they are asked), but if
    // they did the questions would win: they take the key handler.
    gsr::new_game::View flow_view;
    const NewGame* ng = g.new_game;
    gsr::save_files::ListView save_list;
    gsr::menu_lists::View list_view;
    const bool flow_open = ng != nullptr && ng->view != nullptr && ng->view(&flow_view);
    if (flow_open && st.screen == Screen::NameEntry) st.screen = Screen::None;

    static const bool trace = gbarecomp::env_flag("GSR_PREGAME_TRACE");
    // Was START held this frame? Read from KEYINPUT itself (pressed = 0), so
    // it sees the pad, a touch's press and an input replay alike.
    if ((bus->io().raw()[0x130] & 0x08u) == 0u) {
        st.last_start_frame = ppu->frame_count();
        st.start_seen = true;
    }
    if ((bus->io().raw()[0x130] & 0x01u) == 0u) {
        st.last_a_frame = ppu->frame_count();
        st.a_seen = true;
    }
    if ((bus->io().raw()[0x130] & 0x02u) == 0u) {
        st.last_b_frame = ppu->frame_count();
        st.b_seen = true;
    }
    // The intro, as a state. The title ends it; the title giving way with no
    // START in the last second means the attract loop (measured: the PRESS
    // START sprites leave on the first frame of that fade, both games), and
    // with START it means the menu. The menu latch ends it too, which covers
    // The Broken Seal with no saves, whose boot goes straight to the menu.
    if (st.screen == Screen::Title || st.screen == Screen::NameEntry) st.intro = false;
    if (st.latched) st.intro = false;
    if (before == Screen::Title && st.screen != Screen::Title)
        st.intro = !(st.start_seen && ppu->frame_count() - st.last_start_frame <= 60u);
    if (map != 0u) st.intro = false;
    if (trace) {
        const gsr::name_entry::Cursor& nc = gsr::name_entry::last();
        std::fprintf(stderr, "[pregame] frame=%llu map=%u screen=%s intro=%d dc=0x%04X "
                     "applied=%u/%u/%u name=%d,%d@%llu keys=0x%03X\n",
                     static_cast<unsigned long long>(ppu->frame_count()), map,
                     screen_name(st.screen), int(st.intro), io16(io, 0), gba::g_panel_hide_bg,
                     gba::g_panel_hide_obj_prio, gba::g_panel_hide_bg_prio0, nc.col, nc.row,
                     static_cast<unsigned long long>(nc.frame),
                     unsigned(bus->io().raw()[0x130] | (bus->io().raw()[0x131] << 8)));
    }


    // What the frame being presented was rastered with, and what this frame
    // would hide on the next one.
    const unsigned applied_bg = gba::g_panel_hide_bg, applied_obj = gba::g_panel_hide_obj_prio;
    const unsigned applied_bg_prio = gba::g_panel_hide_bg_prio0;
    const bool allowed = (st.screen == Screen::FieldMenu || st.screen == Screen::Shop ||
                          st.screen == Screen::Question ?
                              st.field_menu_enabled :
                          st.screen == Screen::Battle    ? st.battle_enabled : st.enabled) &&
        gsr::map_panel::panel_up() &&
        !ppu->view_expanded() && int(ppu->render_width()) == kW &&
        int(ppu->render_height()) == kH;
    st.allowed_last = allowed;
    unsigned want_bg = 0, want_obj = 0, want_bg_prio = 0;
    if (allowed && st.screen == Screen::Title) { want_bg = kTitleBg; want_obj = kTitleObj; }
    if (allowed && (st.screen == Screen::Menu || st.screen == Screen::NameEntry ||
                    st.screen == Screen::FieldMenu || st.screen == Screen::Battle ||
                    st.screen == Screen::Shop || st.screen == Screen::Question)) {
        want_bg = kMenuBg;     // a question: only in its band (below)
        want_obj = kMenuObj;
    }
    if (allowed && st.screen == Screen::Battle) want_bg_prio = kBattleBgPrio0;
    const unsigned show_bg = want_bg | applied_bg, show_obj = want_obj | applied_obj;
    // Our own battle menu (battle_menu.h): the step the game is on, and
    // whether this page shows it (else the mirror below, as before). The
    // top screen hides the same layers either way.
    namespace bm = gsr::battle_menu;
    gsr::panel_touch::page_keys_elsewhere() = false;
    bm::Sites bm_sites;
    gsr::menu_lists::View bm_list;
    bool battle_ours = false;
    if (allowed && st.screen == Screen::Battle && bm::state().enabled && g.battle_menu != nullptr &&
        g.battle_menu(&bm_sites)) {
        const bool have = current_list(g, bus, ppu->frame_count(), &bm_list);
        battle_ours = bm::begin(*bus, bm_list, have, ppu->frame_count(),
                                (bus->io().raw()[0x130] & 0x01u) == 0u);
    } else {
        bm::stand_down();
    }
    // Our own shop counter (counter_menu.h): the step the shop is on -- its
    // icon menu, its wares, a party pick, a hero's items, the keeper
    // talking -- and whether this page shows it (else the mirror, as
    // before). The keeper's rows stay on the top screen while it does.
    namespace cm = gsr::counter_menu;
    cm::Sites cm_sites;
    bool counter_ours = false;
    // A question on the field: its Yes/No alone, never a list.
    const bool question = st.screen == Screen::Question;
    if (allowed && (st.screen == Screen::Shop || question) && cm::state().enabled && g.counter_menu != nullptr &&
        g.counter_menu(&cm_sites)) {
        gsr::menu_lists::View cl;
        const bool have = !question && current_list(g, bus, ppu->frame_count(), &cl);
        MenuRow row;
        bool have_menu = !have && read_menu(g, bus, oam, &row, true, false);
        cm::Menu menu;
        if (have_menu) {
            menu.n = std::min(row.n, cm::kMaxOptions);
            menu.cursor = row.cursor;
            for (int i = 0; i < menu.n; ++i) menu.id[std::size_t(i)] = row.id[i];
        } else if (question && st.question_ram_since != 0u && ppu->frame_count() >= st.question_ram_since &&
                   ppu->frame_count() - st.question_ram_since <= kQuestionRamOnly) {
            // Opening, its icons not drawn yet: the Yes/No from RAM.
            int r = -1, c = -1;
            if (read_yes_no_ram(g, bus, &r, &c)) {
                menu.n = 2;
                menu.cursor = c;
                menu.id[0] = kOptionYes;
                menu.id[1] = kOptionNo;
                have_menu = true;
            }
        }
        counter_ours = cm::begin(*bus, cm_sites, cl, have, menu, have_menu, ppu->frame_count());
    } else {
        cm::stand_down();
    }
    const unsigned show_bg_prio = want_bg_prio | applied_bg_prio;

    // New Game's questions, the letter grid included. Shown below while
    // open, and only when nothing of the console is hidden (they never share
    // a frame with the title menu). Drawn below while the top screen still
    // leaves them out (flow_applied), as for the layers.
    const bool want_flow = flow_open && allowed &&
                           want_bg == 0u && want_obj == 0u && applied_bg == 0u && applied_obj == 0u;
    const bool show_flow = flow_open && (want_flow || st.flow_applied);
    if (want_flow != st.flow_applied && want_flow != st.flow_said) {
        st.flow_said = want_flow;
        std::fprintf(stderr, "[pregame] new game questions %s the bottom screen at frame %llu (%s)\n",
                     want_flow ? "on" : "off", static_cast<unsigned long long>(ppu->frame_count()),
                     flow_view.title.c_str());
        GSR_PANEL_LOG("pregame new game questions %s bottom", want_flow ? "on" : "off");
    }

    // Touch. On the title, a tap anywhere on the bottom screen is START --
    // the button PRESS START asks for, pressed through the game's own pad
    // (panel_touch.h press()), so the game handles it exactly as a real
    // press. Only while PRESS START is actually on the bottom screen
    // (`allowed`): with the panel down or F1's switch off, nothing on the
    // bottom screen says "press start", so a tap there means nothing. The
    // title menu's taps are below; every other pre-game screen has no touch
    // action yet, and its taps are dropped so none fires later on a screen
    // that has one.
    // During the intro (and the attract loop), START skips to the title --
    // the game's own behaviour, measured in both games -- and a tap on the
    // bottom screen is the same START. The bottom screen shows only the empty
    // frame then, so there is nothing to hit-test: any tap. Only while the
    // panel is up and F1's switch is on, like everything else here.
    const bool intro_taps = st.screen == Screen::None && st.intro && map == 0u &&
                            st.enabled && gsr::map_panel::panel_up();
    if (flow_open) {
        // A tap on a row, or on a cell of the letter grid, is A there; on
        // Back, B (which on the grid leaves it). Only once the top
        // screen has left the questions out (so the bottom has shown them)
        // and the panel shows the whole picture they are drawn in. While the
        // questions are open no other screen's action may take a tap: the
        // game's key handler would hand its START to them.
        const auto& geo = gsr::map_panel::mirror_geometry();
        const bool ready = want_flow && st.flow_applied && geo.valid && geo.crop_x == 0 && geo.crop_y == 0 &&
                           geo.crop_w == kW && geo.crop_h == kH;
        gsr::panel_touch::Tap tap;
        if (gsr::panel_touch::take_tap(&tap)) {
            int cx = -1, cy = -1;
            const bool on = gsr::map_panel::panel_to_console(tap.x, tap.y, &cx, &cy);
            const int hit = ready && on ? hit_flow(*ng, flow_view, cx, cy) : kFlowMiss;
            const bool sent = hit != kFlowMiss &&
                ng->press(hit == kFlowBack ? gsr::panel_touch::kB : gsr::panel_touch::kA,
                          hit == kFlowBack ? gsr::new_game::Flow::kTapBack : hit);
            const bool grid = flow_view.entry != nullptr;
            std::fprintf(stderr, "[touch] new game: tap at panel %d,%d (console %d,%d) at frame %llu "
                         "on %s -> %s%d%s\n", tap.x, tap.y, cx, cy,
                         static_cast<unsigned long long>(ppu->frame_count()),
                         grid ? "the letter grid" : flow_view.title.c_str(),
                         !ready ? "dropped, not ready " : hit == kFlowMiss ? "dropped, missed " :
                         hit == kFlowBack ? "Back " : grid ? "cell " : "row ", hit,
                         hit != kFlowMiss && !sent ? " (dropped, one waiting)" : "");
            GSR_PANEL_LOG("touch new game tap panel=%d,%d console=%d,%d ready=%d hit=%d sent=%d",
                          tap.x, tap.y, cx, cy, int(ready), hit, int(sent));
        }
        gsr::panel_touch::drop_taps();
    } else if (st.screen == Screen::NameEntry && allowed) {
        // The game's keyboard: a tap on a key walks the game's cursor there
        // with the D-pad and presses A (below), so typing, DEL and END are
        // the game's own. Hit-tested against the live grid, the window the
        // routine's cursor note gives, once the panel shows the whole
        // picture. A miss, or a tap while not ready, is dropped: nothing is
        // pressed, so no START or A reaches the screen from a stray tap.
        // Keys tapped while a walk is on its way wait their turn.
        const auto& geo = gsr::map_panel::mirror_geometry();
        gsr::name_entry::Cursor nc;
        const bool ready = geo.valid && st.name_x1 > st.name_x0 && geo.crop_x == st.name_x0 &&
                           geo.crop_y == st.name_y0 && geo.crop_w == st.name_x1 - st.name_x0 &&
                           geo.crop_h == st.name_y1 - st.name_y0 && (applied_bg & kMenuBg) != 0u &&
                           name_cursor(ppu->frame_count(), &nc);
        gsr::panel_touch::Tap tap;
        while (gsr::panel_touch::take_tap(&tap)) {
            int cx = -1, cy = -1, col = -1, row = -1;
            const bool on = gsr::map_panel::panel_to_console(tap.x, tap.y, &cx, &cy);
            const bool hit = ready && on && hit_name_key(nc, cx, cy, &col, &row);
            const bool queued = hit && st.name_n < kNameQueue;
            if (queued) {
                if (st.name_n == 0) {
                    st.name_steps = 0;
                    st.name_since = ppu->frame_count();
                }
                st.name_keys[st.name_n++] = {col, row};
            }
            std::fprintf(stderr, "[touch] name entry: tap at panel %d,%d (console %d,%d) at frame %llu "
                         "-> %s col %d row %d (cursor %d,%d)\n", tap.x, tap.y, cx, cy,
                         static_cast<unsigned long long>(ppu->frame_count()),
                         !ready ? "dropped, not ready," : !hit ? "dropped, no key," :
                         !queued ? "dropped, queue full," : "key", col, row, nc.col, nc.row);
            GSR_PANEL_LOG("touch name tap panel=%d,%d console=%d,%d ready=%d key=%d,%d queued=%d",
                          tap.x, tap.y, cx, cy, int(ready), col, row, int(queued));
        }
    } else if (intro_taps) {
        gsr::panel_touch::Tap tap;
        if (gsr::panel_touch::take_tap(&tap)) {
            gsr::panel_touch::press(gsr::panel_touch::kStart);
            std::fprintf(stderr, "[touch] intro: tap at panel %d,%d -> START at frame %llu\n",
                         tap.x, tap.y, static_cast<unsigned long long>(ppu->frame_count()));
            GSR_PANEL_LOG("touch intro tap -> START");
            gsr::panel_touch::drop_taps();
        }
    } else if (st.screen == Screen::Title && allowed) {
        gsr::panel_touch::Tap tap;
        if (gsr::panel_touch::take_tap(&tap)) {
            gsr::panel_touch::press(gsr::panel_touch::kStart);
            // Where it landed, for the log: the console pixel when it was on
            // the mirrored PRESS START, which proves the geometry the next
            // interactions will hit-test with (panel_touch.h).
            int cx = -1, cy = -1;
            gsr::map_panel::panel_to_console(tap.x, tap.y, &cx, &cy);
            std::fprintf(stderr, "[touch] title: tap at panel %d,%d (console %d,%d) -> "
                         "START at frame %llu\n", tap.x, tap.y, cx, cy,
                         static_cast<unsigned long long>(ppu->frame_count()));
            GSR_PANEL_LOG("touch title tap panel=%d,%d console=%d,%d -> START", tap.x, tap.y,
                          cx, cy);
            gsr::panel_touch::drop_taps();
        }
    } else if (allowed && ((st.screen == Screen::Menu && !st.menu_strip) || st.screen == Screen::FieldMenu) &&
               g.save_list != nullptr && g.save_list(&save_list)) {
        // A save list (Continue, Copy, Erase; Save in the Pause menu): a tap on a file's row walks
        // the box's cursor to it with Up/Down and presses A (below), so the
        // game decides what A does there (an empty file on Continue refuses
        // it, as for a button). A tap on the scrollbar's upper or lower half
        // moves to the file just above or below the box, which scrolls it,
        // and presses nothing. Only once the panel shows the whole picture,
        // the picker's cursor and highlight agree, and not just after an A.
        // Everything else -- the file's details, the title tab -- is
        // dropped, and so is every tap during a walk.
        const auto& geo = gsr::map_panel::mirror_geometry();
        const bool ready = st.list_target < 0 && st.walk_target < 0 && geo.valid &&
                           geo.crop_x == 0 && geo.crop_y == 0 && geo.crop_w == kW &&
                           geo.crop_h == kH && save_list.settled && gsr::panel_touch::idle() &&
                           !(st.a_seen && ppu->frame_count() - st.last_a_frame <=
                                              std::uint64_t(kMenuAfterA));
        gsr::panel_touch::Tap tap;
        if (gsr::panel_touch::take_tap(&tap)) {
            int cx = -1, cy = -1, file = -1;
            bool scroll = false;
            const bool on = gsr::map_panel::panel_to_console(tap.x, tap.y, &cx, &cy);
            const int rows_y1 = save_list.y0 + 16 * gsr::save_files::kRows;
            // The scrollbar is 3 px wide: its column takes a fingertip's
            // slack either side (kListBarSlack), the rows the rest.
            if (ready && on && cx >= save_list.x0 && cx < save_list.bar_x1 + kListBarSlack &&
                cy >= save_list.y0 && cy < rows_y1) {
                if (cx >= save_list.bar_x - kListBarSlack) {
                    scroll = true;
                    file = cy < (save_list.y0 + rows_y1) / 2 ? save_list.base - 1
                                                             : save_list.base + gsr::save_files::kRows;
                    if (file < 0 || file >= gsr::save_files::kFiles) file = -1;
                } else {
                    file = save_list.base + (cy - save_list.y0) / 16;
                }
            }
            std::fprintf(stderr, "[touch] save list: tap at panel %d,%d (console %d,%d) at frame %llu "
                         "-> %s%d (row %d, window %d)\n", tap.x, tap.y, cx, cy,
                         static_cast<unsigned long long>(ppu->frame_count()),
                         !ready ? "dropped, not ready " : file < 0 ? "dropped, no file " :
                         scroll ? "scroll to file " : "file ", file, save_list.row, save_list.base);
            GSR_PANEL_LOG("touch save list tap panel=%d,%d console=%d,%d ready=%d file=%d scroll=%d row=%d base=%d",
                          tap.x, tap.y, cx, cy, int(ready), file, int(scroll), save_list.row,
                          save_list.base);
            if (file >= 0) {
                st.list_screen = st.screen;
                st.list_target = file;
                st.list_a = !scroll;
                st.list_steps = 0;
                st.list_since = ppu->frame_count();
            }
        }
        gsr::panel_touch::drop_taps();
    } else if (battle_ours) {
        // Our battle menu takes every tap, and the controller while it shows
        // something to choose (panel_touch.h §6). A pick walks the game's
        // cursor to the entry by its id and presses A (the list walk below);
        // Back is B.
        namespace pt = gsr::panel_touch;
        const bool keys = bm::wants_keys();
        pt::set_page_wants_keys(keys ? pt::kPageKeys : 0);
        pt::page_keys_elsewhere() = keys;
        const std::uint64_t now = ppu->frame_count();
        const bool settled =
            st.menu_target < 0 && st.walk_target < 0 && pt::idle() &&
            !(st.a_seen && now >= st.last_a_frame && now - st.last_a_frame <= std::uint64_t(kMenuAfterA)) &&
            !(st.b_seen && now >= st.last_b_frame && now - st.last_b_frame <= std::uint64_t(kMenuAfterA));
        const bm::Action a = bm::touch(settled, now);
        const gsr::menu_lists::View& lv = bm::state().lv;
        if (a.kind == bm::Action::Kind::Walk && a.entry >= 0) {
            st.menu_target = a.entry;
            st.menu_id = a.id;
            st.menu_steps = 0;
            st.menu_first = lv.first;
            st.menu_end = a.end;
            st.menu_site = lv.site;
            st.menu_screen = st.screen;
            st.menu_since = now;
            std::fprintf(stderr, "[battle menu] walk to entry %d (id %X)%s at frame %llu\n", a.entry, unsigned(a.id),
                         a.end == gsr::menu_lists::End::None ? ", aim only" : "", static_cast<unsigned long long>(now));
            GSR_PANEL_LOG("battle menu walk entry=%d id=%X aim=%d", a.entry, unsigned(a.id),
                          int(a.end == gsr::menu_lists::End::None));
        } else if (a.kind == bm::Action::Kind::Press) {
            pt::press(a.keys);
            std::fprintf(stderr, "[battle menu] press 0x%03X at frame %llu\n", unsigned(a.keys),
                         static_cast<unsigned long long>(now));
            GSR_PANEL_LOG("battle menu press 0x%03X", unsigned(a.keys));
        }
        pt::drop_taps();
    } else if (counter_ours) {
        // Our shop counter takes every tap and the controller. A pick walks
        // the game's cursor to the entry by its id and presses A (the walks
        // below); Back is B. A buy walks to the ware and presses A, then, on
        // the game's own carrier pick, walks to the hero and presses A.
        namespace pt = gsr::panel_touch;
        pt::set_page_wants_keys(pt::kPageKeys);
        pt::page_keys_elsewhere() = true;
        const std::uint64_t now = ppu->frame_count();
        const bool settled =
            st.menu_target < 0 && st.walk_target < 0 && pt::idle() &&
            !(st.a_seen && now >= st.last_a_frame && now - st.last_a_frame <= std::uint64_t(kMenuAfterA)) &&
            !(st.b_seen && now >= st.last_b_frame && now - st.last_b_frame <= std::uint64_t(kMenuAfterA));
        cm::Action a = cm::plan_step(*bus, cm_sites, settled);
        if (a.kind == cm::Action::Kind::None) a = cm::touch(*bus, cm_sites, settled, now);
        const gsr::menu_lists::View& lv = cm::state().lv;
        if ((a.kind == cm::Action::Kind::Walk || a.kind == cm::Action::Kind::Buy) && a.entry >= 0) {
            st.menu_target = a.entry;
            st.menu_id = a.id;
            st.menu_steps = 0;
            st.menu_first = lv.first;
            st.menu_end = gsr::menu_lists::End::A;
            st.menu_site = lv.site;
            st.menu_screen = st.screen;
            st.menu_since = now;
            if (a.kind == cm::Action::Kind::Buy) {
                cm::State& cs = cm::state();
                cs.plan_ware = a.ware;
                cs.plan_hero = a.hero;
                cs.plan_frame = now;
            }
            std::fprintf(stderr, "[counter] walk to entry %d (id %X)%s at frame %llu\n", a.entry, unsigned(a.id),
                         a.kind == cm::Action::Kind::Buy ? ", a buy" : "", static_cast<unsigned long long>(now));
            GSR_PANEL_LOG("counter walk entry=%d id=%X buy=%d", a.entry, unsigned(a.id),
                          int(a.kind == cm::Action::Kind::Buy));
        } else if (a.kind == cm::Action::Kind::Option && a.entry >= 0) {
            st.walk_target = a.entry;
            st.walk_id = std::uint8_t(a.id);
            st.walk_steps = 0;
            st.walk_since = now;
            st.walk_screen = st.screen;
            st.walk_strip = false;
            std::fprintf(stderr, "[counter] option %d (id %02X) at frame %llu\n", a.entry, unsigned(a.id),
                         static_cast<unsigned long long>(now));
            GSR_PANEL_LOG("counter option=%d id=%02X", a.entry, unsigned(a.id));
        } else if (a.kind == cm::Action::Kind::Press) {
            pt::press(a.keys);
            std::fprintf(stderr, "[counter] press 0x%03X at frame %llu\n", unsigned(a.keys),
                         static_cast<unsigned long long>(now));
            GSR_PANEL_LOG("counter press 0x%03X", unsigned(a.keys));
        }
        pt::drop_taps();
    } else if (allowed &&
               (st.screen == Screen::FieldMenu || st.screen == Screen::Shop || st.screen == Screen::Battle) &&
               current_list(g, bus, ppu->frame_count(), &list_view)) {
        // A list inside the menus (menu_lists.h): the party heads of "Whose
        // item?" and the like, and the paged lists of items and Psynergy. A
        // tap on an entry walks the game's cursor to it (Left/Right among
        // heads, Up/Down among rows; below) and presses A, so the game
        // decides what A does there. A tap on the ground is B, as on the
        // icon menus. Only once the panel shows the whole picture, the
        // game's hand is up, and not just after an A or a B.
        const auto& geo = gsr::map_panel::mirror_geometry();
        const std::uint64_t now = ppu->frame_count();
        const bool shown = geo.valid && geo.crop_x == 0 && geo.crop_y == 0 && geo.crop_w == kW &&
                           geo.crop_h == kH;
        int hx = 0, hy = 0;
        namespace ml = gsr::menu_lists;
        const bool djinn = list_view.kind == ml::Kind::Djinn;
        const bool confirm = list_view.kind == ml::Kind::Confirm || list_view.kind == ml::Kind::Pages;
        // Battle (thor/notes/2026-12-09-battle-touch.md): the pickers' hand is
        // tile 4; the icon rows are placed from their highlight; the target
        // pick needs neither. An empty picker ("You have no Djinn.") draws
        // no hand: it is ready for the ground (B) only
        // (thor/notes/2026-12-10-battle-touch-more.md).
        const bool paged = list_view.kind == ml::Kind::Paged;
        const bool target = list_view.kind == ml::Kind::Target;
        const bool hand = ml::hand(oam, &hx, &hy,
                                   djinn ? ml::kDjinnHandTile : paged ? ml::kBattleHandTile : ml::kHandTile,
                                   paged);
        if (list_view.kind == ml::Kind::Grid && list_view.layout.x0 < 0)
            list_view.layout.x0 = std::int16_t(ml::icon_row_x0(oam, list_view.cursor));
        const bool settled =
            shown && st.menu_target < 0 && st.walk_target < 0 && gsr::panel_touch::idle() &&
            !(st.a_seen && now - st.last_a_frame <= std::uint64_t(kMenuAfterA)) &&
            !(st.b_seen && now - st.last_b_frame <= std::uint64_t(kMenuAfterA)) &&
            (hand || (list_view.kind == ml::Kind::Grid && list_view.layout.x0 >= 0) || confirm || target || paged);
        // A swipe across a list of more than one page (the menus' items and
        // Psynergy, battle's pickers; Left/Right turn their page): right to
        // left is the next page (Right), left to right the page before
        // (Left), as a page is turned on a phone. Mostly sideways, and at
        // least kSwipePx; anything else is dropped as before.
        if ((paged || list_view.kind == ml::Kind::List) && settled && hand &&
            list_view.count > (paged ? list_view.rows : ml::kRows)) {
            gsr::panel_touch::Drop d;
            while (gsr::panel_touch::take_drop(&d)) {
                const int dx = d.x - d.x0, dy = d.y - d.y0;
                const bool swipe = std::abs(dx) >= kSwipePx && std::abs(dx) > 2 * std::abs(dy);
                std::fprintf(stderr, "[touch] %s: swipe %d,%d -> %d,%d at frame %llu -> %s (entry %d of %d)\n",
                             paged ? "picker" : "list", d.x0, d.y0, d.x, d.y,
                             static_cast<unsigned long long>(now),
                             !swipe ? "dropped" : dx < 0 ? "Right" : "Left", list_view.cursor, list_view.count);
                GSR_PANEL_LOG("touch swipe dx=%d dy=%d ok=%d", dx, dy, int(swipe));
                if (swipe) {
                    gsr::panel_touch::press(dx < 0 ? gsr::panel_touch::kRight : gsr::panel_touch::kLeft);
                    break;
                }
            }
        }
        // A drag on the Djinn screen (panel_drag.h): a Djinni dropped on
        // another member's column. While it is under way the Djinni's name
        // follows the finger and the column it would go to is outlined.
        if (djinn && settled && hand && !list_view.choice && st.screen == Screen::FieldMenu &&
            (list_view.choice_grid || list_view.cols >= kTbsDjinnMembers)) {
            namespace pt = gsr::panel_touch;
            const auto cell_at = [&](int px, int py, ml::DjinnCell* c) {
                int cx = -1, cy = -1;
                return gsr::map_panel::panel_to_console(px, py, &cx, &cy) &&
                       ml::djinn_cell(list_view, hx, hy, cx, cy, c);
            };
            const auto column = [](const ml::DjinnCell& c, int* y, int* h) {
                *y = c.row >= 0 ? c.y : ml::kDjinnHeadY0;
                *h = c.row >= 0 ? c.h : ml::kDjinnRowsY1 - ml::kDjinnHeadY0;
            };
            int x0 = 0, y0 = 0, x = 0, y = 0;
            ml::DjinnCell from, over;
            if (pt::dragging(&x0, &y0, &x, &y) && cell_at(x0, y0, &from) && from.row >= 0) {
                gsr::map_panel::DragOverlay& d = gsr::map_panel::drag_overlay();
                d = gsr::map_panel::DragOverlay{};
                d.on = true;
                d.content = gsr::map_panel::Content::PreGame;
                d.console = true;
                d.src_x = from.x; d.src_y = from.y; d.src_w = from.w; d.src_h = from.h;
                d.grab_x = x0; d.grab_y = y0; d.at_x = x; d.at_y = y;
                if (cell_at(x, y, &over) && over.col != from.col) {
                    d.tgt_x = over.x;
                    d.tgt_w = over.w;
                    column(over, &d.tgt_y, &d.tgt_h);
                }
            }
            pt::Drop drop;
            if (pt::take_drop(&drop)) {
                const bool ok = !any_walk(st) && cell_at(drop.x0, drop.y0, &from) && from.row >= 0 &&
                                cell_at(drop.x, drop.y, &over) && over.col != from.col;
                std::fprintf(stderr, "[drag] djinn: drop panel %d,%d -> %d,%d at frame %llu: %s",
                             drop.x0, drop.y0, drop.x, drop.y, static_cast<unsigned long long>(now),
                             ok ? "" : "ignored\n");
                if (ok)
                    std::fprintf(stderr, "Djinni %d.%d onto member %d (row %d)\n", from.col, from.row,
                                 over.col, over.row);
                GSR_PANEL_LOG("drag djinn drop %d,%d->%d,%d ok=%d", drop.x0, drop.y0, drop.x, drop.y, int(ok));
                if (ok) {
                    st.dj_phase = DjinnPhase::Pick;
                    st.dj_col = from.col;
                    st.dj_row = from.row;
                    st.dj_to_col = over.col;
                    st.dj_to_row = over.row;
                    st.dj_id = ml::entry_id(bus, list_view, from.col * 16 + from.row);
                    st.dj_to_id = ml::entry_id(bus, list_view,
                                               over.col * 16 + (over.row >= 0 ? over.row : ml::kDjinnAnyRow));
                    st.dj_to_member = ml::entry_id(bus, list_view, over.col * 16 + ml::kDjinnAnyRow);
                    std::fprintf(stderr, "[drag] djinn: by id %X onto %X (member %X)\n", st.dj_id, st.dj_to_id,
                                 st.dj_to_member);
                    st.dj_site = list_view.site;
                    st.dj_since = now;
                    st.dj_steps = st.dj_backs = 0;
                }
            }
        }
        gsr::panel_touch::Tap tap;
        if (gsr::panel_touch::take_tap(&tap)) {
            int cx = -1, cy = -1;
            const bool on = gsr::map_panel::panel_to_console(tap.x, tap.y, &cx, &cy);
            // The Djinn screen: a Djinni, a head (its column), or the L / R
            // lines at the top (menu_lists.h djinn_tap).
            const ml::DjinnTap dt =
                djinn && settled && on ? ml::djinn_tap(list_view, hx, hy, cx, cy) : ml::DjinnTap{};
            // "Is this OK?" after Set / Trade / Give: the question is A, its R
            // line R, anything below B (menu_lists.h confirm_tap).
            const char cb = confirm && settled && on ? ml::confirm_tap(list_view, cx, cy) : 0;
            // Battle's target pick: an ally's HP box column, or an enemy's
            // name (A), or the command band with its bobbing icon (A). Not on
            // the ground, which is B; the band is never ground in a pick.
            bool target_a = false;
            const bool band = target && cy >= ml::kBattleBandY;
            const bool names = target && st.view.names.count > 0 &&
                               ml::enemy_names_slot(list_view.count, cx, cy) >= 0;
            const bool ground = settled && on && !band && !names && ground_around(cx, cy);
            const int target_entry =
                target && settled && on && !ground ? ml::target_tap(list_view, cx, cy, &target_a) : -1;
            // A picker's page marker: the next page (Right).
            const bool page = paged && settled && on && hand && ml::page_tap(list_view, hy, cx, cy);
            const int entry = confirm || page ? -1 : djinn ? dt.entry : target ? target_entry
                              : settled && on && (hand || !paged) ? ml::hit(list_view, hx, hy, cx, cy) : -1;
            // Quality of Life shows six rows at a time: a tap on its title
            // line is L (six up), on its help line R (six down), as its own
            // buttons page it.
            const bool qol = list_view.site == kQolSite;
            const unsigned scroll =
                dt.button == 'L' || cb == 'L' ? gsr::panel_touch::kL : dt.button == 'R' || cb == 'R' ? gsr::panel_touch::kR :
                cb == 'A' || target_a ? gsr::panel_touch::kA : cb == 'r' || page ? gsr::panel_touch::kRight :
                entry >= 0 || !settled || !on || !qol || cx < ml::kQolRows.x0 ||
                        cx >= ml::kQolRows.x0 + ml::kQolRows.w ? 0u
                : cy >= ml::kQolTitleY0 && cy < ml::kQolRows.y0 ? gsr::panel_touch::kL
                : cy >= ml::kQolHelpY0 && cy < ml::kQolHelpY0 + 12 ? gsr::panel_touch::kR : 0u;
            // The Back button below the frame (map_panel.h): B, when the
            // ground would take one. Never on the picture, so never also an
            // entry, a line or the ground.
            const bool back_button = settled && geo.on_back(tap.x, tap.y);
            const bool back = back_button || cb == 'B' || (!confirm && entry < 0 && scroll == 0u && ground);
            const bool pick = list_view.kind == gsr::menu_lists::Kind::Grid;
            const char* kind = list_view.kind == ml::Kind::Pages ? "pages" : confirm ? "confirm" : djinn ? "djinn"
                               : target ? "target" : paged ? "picker" : pick ? "grid" : "list";
            std::fprintf(stderr, "[touch] %s: tap at panel %d,%d (console %d,%d) at frame %llu "
                         "-> %s%d (cursor %d of %d)\n", kind, tap.x, tap.y, cx, cy,
                         static_cast<unsigned long long>(now),
                         back_button ? "B (Back) " : back ? "B " : scroll == gsr::panel_touch::kA ? "A " :
                         scroll == gsr::panel_touch::kRight ? "Right " :
                         scroll == gsr::panel_touch::kL ? "L " :
                         scroll == gsr::panel_touch::kR ? "R " : !settled ? "dropped, not ready " :
                         entry < 0 ? "dropped, no entry " : "entry ", entry, list_view.cursor,
                         list_view.count);
            GSR_PANEL_LOG("touch %s tap panel=%d,%d console=%d,%d ready=%d entry=%d back=%d cursor=%d n=%d",
                          kind, tap.x, tap.y, cx, cy, int(settled), entry,
                          int(back), list_view.cursor, list_view.count);
            if (entry >= 0) {
                st.menu_target = entry;
                st.menu_id = ml::entry_id(bus, list_view, entry);
                st.menu_steps = 0;
                st.menu_first = list_view.first;
                st.menu_end = djinn ? dt.end
                              : list_view.kind == gsr::menu_lists::Kind::Grid
                                  ? gsr::menu_lists::end_for(list_view.layout, cx)
                                  : gsr::menu_lists::End::A;
                st.menu_site = list_view.site;
                st.menu_screen = st.screen;
                st.menu_since = now;
            } else if (scroll != 0u) {
                gsr::panel_touch::press(scroll);
            } else if (back) {
                gsr::panel_touch::press(gsr::panel_touch::kB);
            }
        }
        gsr::panel_touch::drop_taps();
    } else if (allowed && st.walk_target < 0 && st.menu_target < 0 &&
               (st.screen == Screen::Menu || st.screen == Screen::FieldMenu ||
                st.screen == Screen::Shop)) {
        // The game's generic menu (read_menu): the title menu, its Yes/No
        // questions, the main menu and the Pause menu in play, a shop's
        // menu. A tap on an option walks the game's cursor to it with
        // Left/Right and presses A (below). Only once the panel shows the
        // picture the tap is mapped into -- the title menu's settled strip,
        // or the whole screen -- when RAM and the screen agree on the menu,
        // and not just after an A or a B.
        // In play (the menus and shops), a tap on the panel's empty ground,
        // outside every window, is B: what backs out of the screen shown.
        // Anything else is dropped, like every tap on a screen with no action.
        const auto& geo = gsr::map_panel::mirror_geometry();
        const bool strip = st.screen == Screen::Menu && st.menu_strip;
        const bool shown =
            geo.valid &&
            (strip ? st.strip_x1 > st.strip_x0 && geo.crop_x == st.strip_x0 &&
                         geo.crop_y == st.strip_y0 && geo.crop_w == st.strip_x1 - st.strip_x0 &&
                         geo.crop_h == st.strip_y1 - st.strip_y0
                   : geo.crop_x == 0 && geo.crop_y == 0 && geo.crop_w == kW && geo.crop_h == kH);
        const std::uint64_t now = ppu->frame_count();
        const bool settled =
            shown && gsr::panel_touch::idle() &&
            !(st.a_seen && now - st.last_a_frame <= std::uint64_t(kMenuAfterA)) &&
            !(st.b_seen && now - st.last_b_frame <= std::uint64_t(kMenuAfterA));
        MenuRow row;
        const bool ready = settled && read_menu(g, bus, oam, &row, !strip, st.screen == Screen::FieldMenu);
        gsr::panel_touch::Tap tap;
        if (gsr::panel_touch::take_tap(&tap)) {
            int cx = -1, cy = -1;
            const bool on = gsr::map_panel::panel_to_console(tap.x, tap.y, &cx, &cy);
            const int option = ready && on ? hit_option(row, cx, cy) : -1;
            const bool back_button = option < 0 && settled && geo.on_back(tap.x, tap.y);
            const bool back = back_button || (option < 0 && settled && on && st.screen != Screen::Menu &&
                                              ground_around(cx, cy));
            std::fprintf(stderr, "[touch] %s: tap at panel %d,%d (console %d,%d) at frame %llu "
                         "-> %s%d (cursor %d of %d)\n", screen_name(st.screen), tap.x, tap.y, cx, cy,
                         static_cast<unsigned long long>(now),
                         back_button ? "B (Back) " : back ? "B " : !settled ? "dropped, not ready " :
                         option < 0 ? "dropped, no option " : "option ", option, row.cursor, row.n);
            GSR_PANEL_LOG("touch %s tap panel=%d,%d console=%d,%d ready=%d option=%d back=%d cursor=%d n=%d",
                          screen_name(st.screen), tap.x, tap.y, cx, cy, int(ready), option,
                          int(back), row.cursor, row.n);
            if (option >= 0) {
                st.walk_target = option;
                st.walk_id = option_id(row, option);
                st.walk_steps = 0;
                st.walk_since = now;
                st.walk_screen = st.screen;
                st.walk_strip = strip;
            } else if (back) {
                gsr::panel_touch::press(gsr::panel_touch::kB);
            }
        }
        gsr::panel_touch::drop_taps();
    } else if (st.screen != Screen::None || map == 0u) {
        gsr::panel_touch::drop_taps();
    }
    // Otherwise a file may be loaded and the bottom screen may be the party:
    // the taps are left for party_items::update(), which each game calls right
    // after this and which takes or drops every one of them.

    // The walk. One press at a time, each after the last has been released
    // (panel_touch::idle), choosing it from the cursor the game has NOW, so a
    // press the game ignored is made again and nothing overshoots. A only
    // when the cursor is on the tapped option, found by its id (MenuRow::id;
    // the Pause menu has none, so by place). Abandoned, with no A, if the
    // main menu goes away, if RAM and the screen stop agreeing for too long,
    // if the option is gone, or after more steps than there are options.
    if (st.walk_target >= 0) {
        gsr::panel_touch::drop_taps();   // taps during a walk are dropped
        MenuRow row;
        const std::uint64_t now = ppu->frame_count();
        const char* abandon = nullptr;
        if (st.screen != st.walk_screen || !allowed ||
            (st.screen == Screen::Menu && st.menu_strip != st.walk_strip))
            abandon = "the menu went away";
        else if (now - st.walk_since > std::uint64_t(kWalkFrames))
            abandon = "timed out";
        else if (gsr::panel_touch::idle() &&
                 read_menu(g, bus, oam, &row, !st.walk_strip, st.walk_screen == Screen::FieldMenu)) {
            const int want = st.walk_id != 0u ? option_place(row, st.walk_id) : st.walk_target;
            if (want < 0 || want >= row.n) {
                abandon = "the option is gone";
            } else if (row.cursor == want) {
                gsr::panel_touch::press(gsr::panel_touch::kA);
                std::fprintf(stderr, "[touch] %s: A on option %d (id %02X) at frame %llu (%d moves)\n",
                             screen_name(st.screen), want, unsigned(st.walk_id),
                             static_cast<unsigned long long>(now), st.walk_steps);
                GSR_PANEL_LOG("touch menu A option=%d id=%02X moves=%d", want, unsigned(st.walk_id), st.walk_steps);
                st.walk_target = -1;
            } else if (st.walk_steps >= row.n) {
                abandon = "too many moves";
            } else if (row.column) {
                // A column (Pause): straight there, Up or Down, never round
                // an end.
                const bool down = want > row.cursor;
                gsr::panel_touch::press(down ? gsr::panel_touch::kDownKey : gsr::panel_touch::kUpKey);
                ++st.walk_steps;
                std::fprintf(stderr, "[touch] menu: %s at frame %llu (cursor %d -> option %d)\n",
                             down ? "Down" : "Up", static_cast<unsigned long long>(now), row.cursor, want);
            } else {
                // The shorter way round; the cursor wraps at both ends.
                const bool go_right = wrap_right(row.cursor, want, row.n);
                gsr::panel_touch::press(go_right ? gsr::panel_touch::kRight
                                                 : gsr::panel_touch::kLeft);
                ++st.walk_steps;
                std::fprintf(stderr, "[touch] menu: %s at frame %llu (cursor %d -> option %d)\n",
                             go_right ? "Right" : "Left", static_cast<unsigned long long>(now), row.cursor, want);
            }
        }
        if (abandon != nullptr) {
            std::fprintf(stderr, "[touch] menu: walk to option %d abandoned at frame %llu: %s\n",
                         st.walk_target, static_cast<unsigned long long>(now), abandon);
            GSR_PANEL_LOG("touch menu walk abandoned option=%d: %s", st.walk_target, abandon);
            st.walk_target = -1;
        }
    }

    // The save list's walk, closed loop like the title menu's: before each
    // press the box's cursor is re-read (row + window = the file it is on),
    // and the next press is chosen from it, so a press the game ignored is
    // made again. Up/Down never wrap here: the target is always within the
    // nine. A only on a tapped row. Abandoned, with no A, if the box goes.
    if (st.list_target >= 0) {
        gsr::panel_touch::drop_taps();
        gsr::save_files::ListView v;
        const std::uint64_t now = ppu->frame_count();
        const char* abandon = nullptr;
        if (st.screen != st.list_screen || !allowed || g.save_list == nullptr || !g.save_list(&v))
            abandon = "the save list went away";
        else if (now - st.list_since > std::uint64_t(kListFrames))
            abandon = "timed out";
        else if (gsr::panel_touch::idle() && v.settled) {
            const int at = v.base + v.row;
            if (at == st.list_target) {
                if (st.list_a) gsr::panel_touch::press(gsr::panel_touch::kA);
                std::fprintf(stderr, "[touch] save list: %s file %d at frame %llu (%d moves)\n",
                             st.list_a ? "A on" : "scrolled to", st.list_target,
                             static_cast<unsigned long long>(now), st.list_steps);
                GSR_PANEL_LOG("touch save list %s file=%d moves=%d", st.list_a ? "A" : "scroll",
                              st.list_target, st.list_steps);
                st.list_target = -1;
            } else if (st.list_steps >= gsr::save_files::kFiles) {
                abandon = "too many moves";
            } else {
                const bool down = st.list_target > at;
                gsr::panel_touch::press(down ? gsr::panel_touch::kDownKey : gsr::panel_touch::kUpKey);
                ++st.list_steps;
                std::fprintf(stderr, "[touch] save list: %s at frame %llu (file %d -> %d)\n",
                             down ? "Down" : "Up", static_cast<unsigned long long>(now), at,
                             st.list_target);
            }
        }
        if (abandon != nullptr) {
            std::fprintf(stderr, "[touch] save list: walk to file %d abandoned at frame %llu: %s\n",
                         st.list_target, static_cast<unsigned long long>(now), abandon);
            GSR_PANEL_LOG("touch save list walk abandoned file=%d: %s", st.list_target, abandon);
            st.list_target = -1;
        }
    }

    // A list's walk, closed loop like the others: before each press the
    // list's cursor is re-read from its routine's last frame call, and the
    // next press chosen from it. Left/Right among heads, Up/Down among rows,
    // never across a wrap: the entry tapped is on the row or page shown. A
    // only on the entry. Abandoned, with no A, if the list goes, its page
    // turns, or after more moves than it has entries.
    if (st.menu_target >= 0) {
        gsr::panel_touch::drop_taps();
        gsr::menu_lists::View v;
        const std::uint64_t now = ppu->frame_count();
        const char* abandon = nullptr;
        if (st.screen != st.menu_screen || !allowed ||
            !current_list(g, bus, now, &v, kListGone) || v.site != st.menu_site)
            abandon = "the list went away";
        else if (now - st.menu_since > std::uint64_t(kWalkFrames))
            abandon = "timed out";
        else if (v.first != st.menu_first &&
                 !(v.kind == gsr::menu_lists::Kind::Paged && st.menu_id >= 0 && v.rows > 0) &&
                 !(v.kind == gsr::menu_lists::Kind::Grid && v.has_ids && st.menu_id >= 0 && v.layout.rows == 1))
            abandon = "the list scrolled";   // a picker, or a row of ids, walked by id turns its own pages
        else if (gsr::panel_touch::idle() && current_list(g, bus, now, &v)) {
            const bool grid = v.kind == gsr::menu_lists::Kind::Grid;
            const bool dj = v.kind == gsr::menu_lists::Kind::Djinn;
            // The entry by its id where the list holds ids (a battle target or
            // icon, a Djinni or a member: menu_lists entry_id), where it is now.
            const int want = st.menu_id >= 0 ? gsr::menu_lists::entry_of(bus, v, st.menu_id) : st.menu_target;
            // Battle's target pick steps Left/Right through its entries.
            const int cols = grid ? v.layout.cols : dj ? 16 : v.kind == gsr::menu_lists::Kind::Target ? v.count : 1;
            // Djinn: the column first, then the row (unless only the column
            // counts); entries are column * 16 + row.
            const bool any_row = dj && want % 16 == gsr::menu_lists::kDjinnAnyRow;
            const bool reached = any_row ? v.cursor / 16 == want / 16
                                         : v.cursor == want;
            if (want < 0) {
                abandon = "the entry is gone";
            } else if (reached) {
                // On the entry: A, or Left/Right on its value, or nothing.
                using gsr::menu_lists::End;
                const End end = st.menu_end;
                if (end == End::A) gsr::panel_touch::press(gsr::panel_touch::kA);
                if (end == End::Left) gsr::panel_touch::press(gsr::panel_touch::kLeft);
                if (end == End::Right) gsr::panel_touch::press(gsr::panel_touch::kRight);
                if (end == End::Left || end == End::Right)
                    std::fprintf(stderr, "[touch] %s: %s at frame %llu (value of entry %d, %d moves)\n",
                                 dj ? "djinn" : grid ? "grid" : "list", end == End::Left ? "Left" : "Right",
                                 static_cast<unsigned long long>(now), want, st.menu_steps);
                else
                    std::fprintf(stderr, "[touch] %s: %s entry %d at frame %llu (%d moves)\n",
                                 dj ? "djinn" : grid ? "grid" : "list", end == End::A ? "A on" : "reached",
                                 want, static_cast<unsigned long long>(now), st.menu_steps);
                GSR_PANEL_LOG("touch list A entry=%d moves=%d", want, st.menu_steps);
                st.menu_target = -1;
            } else if (st.menu_steps >= (dj ? v.cols + gsr::menu_lists::kDjinnAnyRow
                                         : v.kind == gsr::menu_lists::Kind::Paged ? v.count + v.rows : v.count)) {
                abandon = "too many moves";
            } else if (v.kind == gsr::menu_lists::Kind::Paged && st.menu_id >= 0 && v.rows > 0 &&
                       want / v.rows != v.cursor / v.rows) {
                // A battle picker's entry on another page (our battle menu
                // shows them all): Left/Right turn the game's page.
                const bool forward = want > v.cursor;
                gsr::panel_touch::press(forward ? gsr::panel_touch::kRight : gsr::panel_touch::kLeft);
                ++st.menu_steps;
                std::fprintf(stderr, "[touch] list: %s at frame %llu (page of entry %d -> %d)\n",
                             forward ? "Right" : "Left", static_cast<unsigned long long>(now), v.cursor, want);
            } else {
                // Rows first (Up/Down), then cells along the row (Left/Right).
                // Djinn: columns (Left/Right) first, then rows (Up/Down).
                // A single row walked by id (a shop's wares or heads, Thor
                // fork 2026-12-28): Left/Right, the game scrolls it.
                const bool across = dj ? want / 16 != v.cursor / 16
                                       : (grid && v.has_ids && st.menu_id >= 0 && v.layout.rows == 1) ||
                                             want / cols == v.cursor / cols;
                const bool wraps = grid && v.layout.wrap && v.count > 0;
                const bool forward =
                    wraps ? (want - v.cursor + v.count) % v.count <= v.count / 2 : want > v.cursor;
                const auto key = across ? (forward ? gsr::panel_touch::kRight : gsr::panel_touch::kLeft)
                                        : (forward ? gsr::panel_touch::kDownKey : gsr::panel_touch::kUpKey);
                gsr::panel_touch::press(key);
                ++st.menu_steps;
                std::fprintf(stderr, "[touch] %s: %s at frame %llu (entry %d -> %d)\n",
                             dj ? "djinn" : grid ? "grid" : "list",
                             across ? (forward ? "Right" : "Left") : (forward ? "Down" : "Up"),
                             static_cast<unsigned long long>(now), v.cursor, want);
            }
        }
        if (abandon != nullptr) {
            std::fprintf(stderr, "[touch] list: walk to entry %d abandoned at frame %llu: %s\n",
                         st.menu_target, static_cast<unsigned long long>(now), abandon);
            GSR_PANEL_LOG("touch list walk abandoned entry=%d: %s", st.menu_target, abandon);
            st.menu_target = -1;
        }
    }

    // Tap-to-use: the party panel's request, and its walk (above). First, for
    // the member page's STATUS tab: whether a walk would start now.
    gsr::member_use::walk_ready() = g.use_sites != nullptr && !any_walk(st) &&
                                    player_has_control(g, bus, map, ppu->frame_count());
    gsr::member_use::sites_read() = g.use_sites != nullptr && g.use_sites(&gsr::member_use::sites());
    use_walk(g, bus, ppu, oam, map);
    // Drag: the party panel's move, and the Djinn screen's (above).
    party_walk(g, bus, ppu, oam, map);
    djinn_walk(g, bus, ppu);

    // Name entry's walk, closed loop like the menu's: before each press the
    // cursor is noted again and must agree with the hand on screen; on the
    // key, A, and on to the next tapped key. Given up, with no A and every
    // waiting key dropped, if the keyboard goes away, after too many moves
    // or too long.
    if (st.name_n > 0) {
        const std::uint64_t now = ppu->frame_count();
        const int tc = st.name_keys[0][0], tr = st.name_keys[0][1];
        gsr::name_entry::Cursor nc;
        const char* abandon = nullptr;
        if (st.screen != Screen::NameEntry || !allowed)
            abandon = "the keyboard went away";
        else if (now - st.name_since > std::uint64_t(kNameKeyFrames))
            abandon = "timed out";
        else if (gsr::panel_touch::idle() && name_cursor(now, &nc) && name_hand_at(oam, nc)) {
            if (nc.col == tc && nc.row == tr) {
                gsr::panel_touch::press(gsr::panel_touch::kA, kNameHold);
                std::fprintf(stderr, "[touch] name entry: A on col %d row %d at frame %llu (%d moves)\n",
                             tc, tr, static_cast<unsigned long long>(now), st.name_steps);
                GSR_PANEL_LOG("touch name A col=%d row=%d moves=%d", tc, tr, st.name_steps);
                for (std::size_t i = 1; i < st.name_n; ++i) st.name_keys[i - 1] = st.name_keys[i];
                --st.name_n;
                st.name_steps = 0;
                st.name_since = now;
            } else if (st.name_steps >= kNameMaxSteps) {
                abandon = "too many moves";
            } else {
                const std::uint16_t key = name_step(nc.col, nc.row, tc, tr);
                gsr::panel_touch::press(key, kNameHold);
                ++st.name_steps;
                if (trace)
                    std::fprintf(stderr, "[touch] name entry: 0x%03X at frame %llu (cursor %d,%d -> %d,%d)\n",
                                 unsigned(key), static_cast<unsigned long long>(now), nc.col, nc.row, tc, tr);
            }
        }
        if (abandon != nullptr) {
            std::fprintf(stderr, "[touch] name entry: walk to col %d row %d abandoned at frame %llu: %s "
                         "(%zu keys dropped)\n", tc, tr, static_cast<unsigned long long>(now), abandon,
                         st.name_n);
            GSR_PANEL_LOG("touch name walk abandoned col=%d row=%d: %s", tc, tr, abandon);
            st.name_n = 0;
        }
    }

    if (st.screen != before) {
        std::fprintf(stderr, "[pregame] %s -> %s (map %u, panel %s)\n", screen_name(before),
                     screen_name(st.screen), map, allowed ? "up" : "not up");
        GSR_PANEL_LOG("pregame %s map=%u allowed=%d mirror_us=%.0f", screen_name(st.screen),
                      map, int(allowed), st.frames > 0 ? st.mirror_us / st.frames : 0.0);
        if (st.screen != Screen::Title) {
            st.title_x0 = kW; st.title_y0 = kH; st.title_x1 = 0; st.title_y1 = 0;
        }
        st.strip_x0 = kW; st.strip_y0 = kH; st.strip_x1 = 0; st.strip_y1 = 0;
        st.seen_x0 = st.seen_x1 = -1; st.seen_y0 = kH; st.seen_y1 = 0; st.seen_frames = 0;
        if (st.screen == Screen::NameEntry) {
            st.name_x0 = kW; st.name_y0 = kH; st.name_x1 = 0; st.name_y1 = 0;
            st.name_still = 0;
        }
    }
    if (show_flow) {
        // The questions alone, over the panel's ground.
        const auto t0 = std::chrono::steady_clock::now();
        for (std::size_t i = 0; i < st.mirror.size(); i += 3) {
            st.mirror[i] = gsr::map_panel::kPreGroundR;
            st.mirror[i + 1] = gsr::map_panel::kPreGroundG;
            st.mirror[i + 2] = gsr::map_panel::kPreGroundB;
        }
        ng->paint(st.mirror.data(), kW, kH);
        st.mirror_us += std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - t0).count();
        st.frames += 1;
        st.next_flow = want_flow;
        gsr::map_panel::PreGameView& v = st.view;
        v.mirror = st.mirror.data();
        v.crop_x = 0; v.crop_y = 0; v.crop_w = kW; v.crop_h = kH;
        v.fit = true;
        v.back = false;
        v.hash = fnv(st.mirror.data(), st.mirror.size(), 2166136261u) ^ 0x5F1F0u;
        return &v;
    }
    // The field two frames deep, for a full-screen screen an event opens
    // (the held sprites below say how it is used).
    if ((st.screen == Screen::None || st.screen == Screen::Shop || st.screen == Screen::Question) && map != 0u &&
        st.field_menu_enabled && gsr::map_panel::panel_up() && !ppu->view_expanded() &&
        int(ppu->render_width()) == kW && int(ppu->render_height()) == kH) {
        ppu->push_latched_field_copy();
        st.field_copy_older = st.field_copy_sprites;
        st.field_copy_sprites = field_sprites(oam);
    } else if (st.screen != Screen::FieldMenu && st.field_copy_sprites >= 0) {
        gba::field_copy_clear();
        st.field_copy_sprites = st.field_copy_older = -1;
    }
    if (show_bg == 0u && show_obj == 0u && show_bg_prio == 0u) return nullptr;

    // The mirror: only what is (or is about to be) hidden on the top screen,
    // over the panel's own ground.
    const auto t0 = std::chrono::steady_clock::now();
    std::array<std::uint8_t, 0x400> pal{};
    std::memcpy(pal.data(), ppu->latched_native_pal(), pal.size());
    pal[0] = std::uint8_t(gsr::map_panel::kPreGroundBgr555 & 0xFFu);
    pal[1] = std::uint8_t(gsr::map_panel::kPreGroundBgr555 >> 8);
    const bool drawn =
        ppu->render_latched_scene_showing(st.mirror.data(), pal.data(), show_bg, show_obj,
                                          show_bg_prio, gba::g_panel_keep_obj_n != 0u);
    if (!drawn) {
        if (trace)
            std::fprintf(stderr, "[pregame] frame=%llu mirror refused (rows %s)\n",
                         static_cast<unsigned long long>(ppu->frame_count()),
                         ppu->view_expanded() ? "expanded" : "incomplete");
        // Nothing can be shown below, so nothing more is hidden above. What
        // the presented frame already hid is one frame, and it ends here.
        return nullptr;
    }
    // The menus in play, a shop or battle, or the frame still hiding one as it
    // closes.
    const auto in_play = [](Screen s) {
        return s == Screen::FieldMenu || s == Screen::Battle || s == Screen::Shop || s == Screen::Question;
    };
    const bool field_view = in_play(st.screen) ||
        (want_bg == 0u && want_obj == 0u && in_play(st.applied_screen));
    if ((show_bg & kMenuBg) && st.screen != Screen::NameEntry && g.paint_overlays != nullptr)
        g.paint_overlays(st.mirror.data(), kW, kH);
    // Our battle menu's command icons: the icon row's own layer, alone (no
    // highlight over the chosen one), until every icon shown is kept.
    if (battle_ours && bm_list.kind == gsr::menu_lists::Kind::Grid) {
        const int x0 = gsr::menu_lists::icon_row_x0(oam, bm_list.cursor);
        if (bm::wants_icons(bm_list, x0)) {
            static std::array<std::uint8_t, kW * kH * 3> icons{};
            if (ppu->render_latched_scene_showing(icons.data(), pal.data(), 0u, 0u, kBattleBgPrio0, false))
                bm::take_icons(bm_list, x0, icons.data(), kW, gsr::map_panel::kPreGroundR,
                               gsr::map_panel::kPreGroundG, gsr::map_panel::kPreGroundB);
        }
    }
    // Battle, picking an enemy: every candidate's name in the label window
    // (map_panel.h PreGameView::names), so any of them can be tapped. Made
    // here, before the pointer's copy is drawn: with the names up the copy
    // goes over the picked one's slot, not the game's single label.
    gsr::map_panel::PreGameView::Names names{};
    if (st.screen == Screen::Battle && allowed) {
        namespace ml = gsr::menu_lists;
        ml::View tv;
        // One enemy keeps the game's own name, in its own font.
        if (current_list(g, bus, ppu->frame_count(), &tv) && tv.kind == ml::Kind::Target && !tv.allies &&
            tv.count >= 2 && tv.count <= gsr::map_panel::PreGameView::kNameSlots) {
            auto& nm = names;
            bool ok = true;
            for (int i = 0; i < tv.count && ok; ++i)
                ok = gsr::enemy_hp_bar::enemy_name(tv.ids[i], nm.text[i], sizeof nm.text[i]);
            if (ok) {
                nm.count = tv.count;
                nm.current = tv.cursor;
                nm.x0 = ml::kNamesX0;
                nm.x1 = ml::kNamesX1;
                nm.y0 = ml::kNamesY0;
                nm.y1 = ml::kNamesY1;
                const std::uint8_t* bg = st.mirror.data() + (std::size_t(ml::kNamesY0 + 1) * kW + 12) * 3u;
                std::copy(bg, bg + 3, nm.bg);
            } else {
                nm = {};
            }
        }
    }
    // Battle's target pointer: kept on the top screen (decided below for the
    // next frame); below, the one the top kept on this frame -- left out of
    // the mirror -- is drawn over its label.
    std::array<Obj, gba::kPanelKeepObjMax> pointers{};
    unsigned n_pointers = 0;
    bool ml_target = false;
    if (st.screen == Screen::Battle || gba::g_panel_keep_obj_n != 0u) {
        Cells cells;
        bg0_cells(io, ppu->latched_native_vram(), &cells);
        ml_target = false;
        if (st.screen == Screen::Battle && want_obj != 0u) {
            gsr::menu_lists::View tv;
            ml_target = gsr::menu_lists::view(bus, ppu->frame_count(), &tv) &&
                        tv.kind == gsr::menu_lists::Kind::Target;
            n_pointers = battle_pointers(oam, &pointers, ml_target);
        }
        for (unsigned k = 0; k < gba::g_panel_keep_obj_n && k < gba::kPanelKeepObjMax; ++k) {
            Obj o;
            const int idx = int(gba::g_panel_keep_obj[k] >> 16);
            if (idx < 128 && obj_at(oam, idx, &o) && ((oam[idx * 8 + 1] >> 2) & 3u) == 0u &&
                (o.attr2 & 0x3FFu) == (gba::g_panel_keep_obj[k] & 0x3FFu)) {
                int px = 0, py = 0;
                pointer_place(o, cells, &px, &py);
                // The name row replaces the game's label: over the picked
                // name's slot (3+ enemies put the label under another slot).
                if (names.count > 0 && names.current >= 0 && names.current < names.count) {
                    const int slot = (names.x1 - names.x0) / names.count;
                    px = names.x0 + names.current * slot + slot / 2 - o.w / 2;
                    py = std::max(0, names.y0 - o.h);
                }
                draw_obj(st.mirror.data(), o, px, py, oam, ppu->latched_native_vram(),
                         ppu->latched_native_pal(), io);
            }
        }
    }
    // GSR_PANEL_MIRROR_DUMP=<frame>:<path>: the mirror, 240x160 PPM, once
    // (verification: what the bottom screen is given, before scaling).
    {
        static const char* dump = std::getenv("GSR_PANEL_MIRROR_DUMP");
        static unsigned long long dump_at = dump ? std::strtoull(dump, nullptr, 0) : ~0ull;
        if (dump != nullptr && ppu->frame_count() >= dump_at) {
            dump_at = ~0ull;
            const char* colon = std::strchr(dump, ':');
            if (std::FILE* f = colon ? std::fopen(colon + 1, "wb") : nullptr) {
                std::fprintf(f, "P6\n%d %d\n255\n", kW, kH);
                std::fwrite(st.mirror.data(), 1, st.mirror.size(), f);
                std::fclose(f);
            }
        }
    }
    st.mirror_us += std::chrono::duration<double, std::micro>(
        std::chrono::steady_clock::now() - t0).count();
    st.frames += 1;
    if (static_cast<unsigned long long>(st.frames) % 600ull == 0ull) {
        const auto& c = gsr::map_panel::pregame_compose_cost();
        std::fprintf(stderr, "[pregame] mirror cost: %.0f us a frame over %.0f frames; "
                     "compose %.0f us, %llu composes\n",
                     st.mirror_us / st.frames, st.frames, c.mean(), c.count);
        GSR_PANEL_LOG("pregame mirror %.0f us/frame over %.0f; compose %.0f us x%llu",
                      st.mirror_us / st.frames, st.frames, c.mean(), c.count);
    }
    st.next_bg = want_bg;
    st.next_obj = want_obj;
    st.next_bg_prio = want_bg_prio;
    st.next_first_row = counter_ours ? cm::keeper_rows() : 0u;
    if (question && counter_ours && st.question_row >= 0) {
        // The Yes/No's band only: the speaker's window, on the other side,
        // stays on the top screen. Row 0 hidden needs the end row alone.
        question_band(st.question_row, &st.next_first_row, &st.next_last_row);
    } else if (question) {
        st.next_bg = st.next_obj = 0;   // nothing below, so nothing hidden above
    }
    st.next_keep_n = n_pointers;
    for (unsigned k = 0; k < n_pointers; ++k)
        st.next_keep[k] = (std::uint32_t(pointers[k].idx) << 16) | (pointers[k].attr2 & 0x3FFu);
    // The pointer skips a frame now and then (as it starts, 26568 in the
    // note): masks land a frame late, so the keep holds through such a gap
    // while the target pick lasts, or the next frame would hide it.
    if (ml_target && n_pointers == 0u) {
        st.next_keep_n = std::min<unsigned>(gba::g_panel_keep_obj_n, gba::kPanelKeepObjMax);
        for (unsigned k = 0; k < st.next_keep_n; ++k) st.next_keep[k] = gba::g_panel_keep_obj[k];
    }
    // Held sprites (gba_ppu.h g_panel_hold_objects). The game's full-screen
    // menus take the field's sprites away -- the hero leaves OAM and his
    // tiles become menu graphics -- and the field stays on the top screen,
    // so the top keeps the sprites of the frame the menu was first seen on
    // (the field is frozen under every menu, so nothing there would move).
    // A full-screen screen an event opens (The Broken Seal's Djinn tutorial,
    // thor/notes/2026-12-18-djinn-tutorial.md) has no main menu before it to
    // trail behind: its first recognised frame already has the field's sprites
    // gone and its tiles overwritten. So while the field or a shop is up its
    // last two frames are kept (gba_ppu.h field_copy_push), and a menu that
    // arrives with the field's sprites already fewer than the older copy's
    // holds that copy, frozen: two frames older than the drop, as below. A
    // menu that arrives without the drop (the main menu) takes the path
    // below, as before.
    if (st.screen == Screen::FieldMenu && (want_bg | want_obj) != 0u && !gba::g_panel_hold_objects &&
        st.field_copy_older > 0 && field_sprites(oam) < st.field_copy_older &&
        gba::field_copy_hold_older()) {
        if (gbarecomp::env_flag("GSR_PREGAME_TRACE"))
            std::fprintf(stderr, "[pregame] frame=%llu held the field copy (sudden menu)\n",
                         static_cast<unsigned long long>(ppu->frame_count()));
        st.next_hold = true;
        st.bg_held = st.bg_frozen = true;
        st.next_hold_bg = true;
    } else if (st.screen == Screen::FieldMenu && (want_bg | want_obj) != 0u) {
        st.next_hold = gba::g_panel_hold_objects || ppu->hold_latched_objects();
        // Held backgrounds (gba_ppu.h g_panel_hold_bg). The same menus can
        // write their graphics over tiles a field layer shows. Measured in
        // The Broken Seal's town: the frame the Item screen drops the
        // field's sprites (9 -> 0) is drawn with tile block 0, which BG3
        // shares with the menu, already rewritten. So the top draws the
        // backgrounds two frames behind the game for as long as the menu is
        // up, and stops following on the frame the sprites drop. The field
        // is frozen under the menu, so the lag is its water animating two
        // frames late.
        const int sprites = field_sprites(oam);
        if (!st.bg_frozen && st.staged_sprites >= 0 && sprites < st.staged_sprites)
            st.bg_frozen = true;
        if (!st.bg_frozen) {
            st.bg_held = gba::hold_backgrounds_commit() || st.bg_held;
            ppu->stage_latched_backgrounds();
            st.staged_sprites = sprites;
        }
        st.next_hold_bg = st.next_hold && st.bg_held;
    }
    if (st.screen == Screen::FieldMenu && st.field_copy_sprites >= 0) {
        gba::field_copy_clear();
        st.field_copy_sprites = st.field_copy_older = -1;
    }

    // Layout.
    gsr::map_panel::PreGameView& v = st.view;
    v.mirror = st.mirror.data();
    v.battle = nullptr;
    v.counter = nullptr;
    const bool title_view = (show_bg & kMenuBg) == 0u;
    v.fit = false;
    v.back = field_view && want_back(g, bus, ppu->frame_count(), allowed);
    v.names = names;
    // The field menus' flag can be up with nothing drawn: measured in The
    // Lost Age, ~9 frames before the main menu draws in, and 11 frames after
    // Pause's window is gone (2026-12-08-start-menu-bottom.md). The bottom
    // screen keeps its picture then instead of going empty: the menu's last
    // one, or before any, the party panel (no view), whose taps wait.
    const bool field_menu = st.screen == Screen::FieldMenu ||
        (st.screen == Screen::None && st.applied_screen == Screen::FieldMenu);
    if (!field_menu) {
        st.menu_held_ok = false;
    } else if (field_view) {
        const std::uint8_t* m = st.mirror.data();
        bool empty = true;
        for (std::size_t i = 0; i < st.mirror.size() && empty; i += 3)
            empty = m[i] == gsr::map_panel::kPreGroundR &&
                    m[i + 1] == gsr::map_panel::kPreGroundG &&
                    m[i + 2] == gsr::map_panel::kPreGroundB;
        if (trace && empty)
            std::fprintf(stderr, "[pregame] frame=%llu menu empty: %s\n",
                         static_cast<unsigned long long>(ppu->frame_count()),
                         st.menu_held_ok ? "held" : "party panel");
        if (!empty) {
            st.menu_held = st.mirror;
            st.menu_held_ok = true;
        } else if (st.menu_held_ok) {
            st.mirror = st.menu_held;
        } else {
            gsr::panel_touch::drop_taps();
            return nullptr;
        }
    }
    if (field_view) {
        // The whole console picture, fitted: the menu's windows reach the
        // corners (the party window top right, the icons bottom left) and the
        // screens it opens fill the frame, so any crop would shift as they
        // change.
        v.crop_x = 0; v.crop_y = 0; v.crop_w = kW; v.crop_h = kH;
        v.fit = true;
    } else if (st.screen == Screen::NameEntry) {
        // What it draws -- the portrait, the name and the keyboard -- and
        // the hand's reach over the whole grid, scaled to fill the frame with
        // no box of its own. Measured 199 x 111 console px (x 17..216, y
        // 8..119) in both games: x5 on both panels, against x4 for the whole
        // picture.
        const int was[4] = {st.name_x0, st.name_y0, st.name_x1, st.name_y1};
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x) {
                const std::uint8_t* q = st.mirror.data() + (std::size_t(y) * kW + x) * 3u;
                if (q[0] == gsr::map_panel::kPreGroundR && q[1] == gsr::map_panel::kPreGroundG &&
                    q[2] == gsr::map_panel::kPreGroundB)
                    continue;
                st.name_x0 = std::min(st.name_x0, x); st.name_y0 = std::min(st.name_y0, y);
                st.name_x1 = std::max(st.name_x1, x + 1); st.name_y1 = std::max(st.name_y1, y + 1);
            }
        const gsr::name_entry::Cursor& nc = gsr::name_entry::last();
        if (nc.seen) {
            using namespace gsr::name_entry;
            st.name_x0 = std::max(0, std::min(st.name_x0, nc.win_x * 8 - 7));
            st.name_x1 = std::min(kW, std::max(st.name_x1, (nc.win_x + kActionColumn) * 8 + 9));
            st.name_y0 = std::max(0, std::min(st.name_y0, nc.win_y * 8 + 15));
            st.name_y1 = std::min(kH, std::max(st.name_y1, (nc.win_y + kRows - 1) * 8 + 31));
        }
        const bool grew = was[0] != st.name_x0 || was[1] != st.name_y0 || was[2] != st.name_x1 ||
                          was[3] != st.name_y1;
        st.name_still = grew ? 0 : std::min(st.name_still + 1, kNameSettle);
        if (st.name_still < kNameSettle) v.mirror = nullptr;   // the empty frame
        if (st.name_x1 > st.name_x0) {
            v.crop_x = st.name_x0; v.crop_y = st.name_y0;
            v.crop_w = st.name_x1 - st.name_x0; v.crop_h = st.name_y1 - st.name_y0;
            v.fit = true;
        } else {
            v.crop_x = 0; v.crop_y = 0; v.crop_w = kW; v.crop_h = kH;   // nothing yet
        }
    } else if (title_view) {
        const Census c = census(oam);
        if (c.n > 0 && c.all_prio0) {
            st.title_x0 = std::min(st.title_x0, c.x0); st.title_y0 = std::min(st.title_y0, c.y0);
            st.title_x1 = std::max(st.title_x1, c.x1); st.title_y1 = std::max(st.title_y1, c.y1);
        }
        if (st.title_x1 <= st.title_x0) return nullptr;    // nothing seen yet
        const int m = 4;
        v.crop_x = std::max(0, st.title_x0 - m);
        v.crop_y = std::max(0, st.title_y0 - m);
        v.crop_w = std::min(kW, st.title_x1 + m) - v.crop_x;
        v.crop_h = std::min(kH, st.title_y1 + m) - v.crop_y;
    } else {
        // Full picture as soon as anything is drawn above the strip; back to
        // the strip when nothing is. A frame with nothing at all keeps the
        // last layout, so a fade does not flip it.
        const auto ground = [&](int x, int y) {
            const std::uint8_t* p = st.mirror.data() + (std::size_t(y) * kW + x) * 3u;
            return p[0] == gsr::map_panel::kPreGroundR && p[1] == gsr::map_panel::kPreGroundG &&
                   p[2] == gsr::map_panel::kPreGroundB;
        };
        int x0 = kW, y0 = kH, x1 = 0, y1 = 0;
        for (int y = 0; y < kH; ++y)
            for (int x = 0; x < kW; ++x)
                if (!ground(x, y)) {
                    x0 = std::min(x0, x); y0 = std::min(y0, y);
                    x1 = std::max(x1, x + 1); y1 = std::max(y1, y + 1);
                }
        if (trace && x1 > x0)
            std::fprintf(stderr, "[pregame] frame=%llu content x %d..%d y %d..%d\n",
                         static_cast<unsigned long long>(ppu->frame_count()), x0, x1, y0, y1);
        if (x1 > x0) {
            const bool strip = y0 >= kStripTop;
            if (strip != st.menu_strip) {
                st.strip_x0 = kW; st.strip_y0 = kH; st.strip_x1 = 0; st.strip_y1 = 0;
        st.seen_x0 = st.seen_x1 = -1; st.seen_y0 = kH; st.seen_y1 = 0; st.seen_frames = 0;
            }
            st.menu_strip = strip;
            if (strip) {
                if (st.strip_x1 <= st.strip_x0) {
                    // The menu as the game draws it is right of centre --
                    // The Lost Age's spans console x 24..240, The Broken
                    // Seal's 40..232 -- and sits low in its rows. So the
                    // strip is the menu's own box with the same margin on
                    // opposite sides, and the composer centres it. The
                    // margin is wider than what moves inside it: the
                    // highlight reaches 5 px past the leftmost icon, and the
                    // icons bob between rows 130 and 132 (both measured, both
                    // games). So once the menu's width has held for
                    // kStripSettle frames the box is fixed, and the row never
                    // shifts as the cursor moves. It may run past the
                    // console's edge; the composer draws ground there.
                    if (x0 == st.seen_x0 && x1 == st.seen_x1) {
                        ++st.seen_frames;
                    } else {
                        st.seen_x0 = x0; st.seen_x1 = x1; st.seen_frames = 1;
                        st.seen_y0 = kH; st.seen_y1 = 0;
                    }
                    st.seen_y0 = std::min(st.seen_y0, y0);
                    st.seen_y1 = std::max(st.seen_y1, y1);
                    if (st.seen_frames >= kStripSettle) {
                        st.strip_x0 = x0 - kStripMarginX; st.strip_x1 = x1 + kStripMarginX;
                        st.strip_y0 = st.seen_y0 - kStripMarginY;
                        st.strip_y1 = st.seen_y1 + kStripMarginY;
                    }
                } else if (x0 < st.strip_x0 || x1 > st.strip_x1 ||
                           y0 < st.strip_y0 || y1 > st.strip_y1) {
                    // Something reached past the margin: grow rather than
                    // cut it off.
                    st.strip_x0 = std::min(st.strip_x0, x0); st.strip_x1 = std::max(st.strip_x1, x1);
                    st.strip_y0 = std::min(st.strip_y0, y0); st.strip_y1 = std::max(st.strip_y1, y1);
                }
            }
        }
        if (st.menu_strip && st.strip_x1 > st.strip_x0) {
            v.crop_x = st.strip_x0;
            v.crop_w = st.strip_x1 - st.strip_x0;
            v.crop_y = st.strip_y0;
            v.crop_h = st.strip_y1 - st.strip_y0;
        } else if (st.menu_strip && st.seen_x1 > st.seen_x0) {
            // Still settling: the box as it is this frame, not shown -- fitted,
            // a box still growing would zoom as the menu draws in.
            v.mirror = nullptr;
            v.crop_x = st.seen_x0 - kStripMarginX;
            v.crop_w = st.seen_x1 - st.seen_x0 + 2 * kStripMarginX;
            v.crop_y = st.seen_y0 - kStripMarginY;
            v.crop_h = st.seen_y1 - st.seen_y0 + 2 * kStripMarginY;
        } else {
            v.crop_x = 0;
            v.crop_w = kW;
            v.crop_y = st.menu_strip ? kStripTop : 0;
            v.crop_h = kH - v.crop_y;
        }
        v.fit = true;
    }
    std::uint32_t h = 2166136261u;
    const int hx0 = std::max(0, v.crop_x), hx1 = std::min(kW, v.crop_x + v.crop_w);
    for (int y = std::max(0, v.crop_y); y < std::min(kH, v.crop_y + v.crop_h); ++y)
        if (hx1 > hx0)
            h = fnv(st.mirror.data() + (std::size_t(y) * kW + hx0) * 3u,
                    std::size_t(hx1 - hx0) * 3u, h);
    h = fnv(reinterpret_cast<const std::uint8_t*>(&v.crop_y), sizeof v.crop_y, h);
    h = fnv(reinterpret_cast<const std::uint8_t*>(&v.crop_x), sizeof v.crop_x, h);
    h = fnv(reinterpret_cast<const std::uint8_t*>(&v.crop_w), sizeof v.crop_w, h);
    h = fnv(reinterpret_cast<const std::uint8_t*>(&v.crop_h), sizeof v.crop_h, h);
    h ^= v.fit ? 0x9E3779B9u : 0u;
    h ^= v.back ? 0xB4C6B4C6u : 0u;
    if (v.names.count > 0)   // fields only, not the struct's tail padding
        h = fnv(reinterpret_cast<const std::uint8_t*>(&v.names),
                offsetof(gsr::map_panel::PreGameView::Names, text) + sizeof v.names.text, h);
    h ^= v.mirror == nullptr ? 0x7F4A7C15u : 0u;
    v.hash = h;
    // Our battle menu: drawn instead of the mirror (which its Wait step shows).
    if (battle_ours) {
        v.battle = bm::build(*bus, bm_sites, st.mirror.data(), h);
        if (v.battle != nullptr) v.hash = v.battle->hash ^ 0x5BD1E995u;
    }
    // Our shop counter: drawn instead of the mirror.
    if (counter_ours) {
        v.counter = cm::build(*bus, cm_sites, ppu->frame_count());
        if (v.counter != nullptr) v.hash = v.counter->hash ^ 0x2545F491u;
    }
    return &v;
}

// Is the menu's BG0 hidden on the frame being presented? The host painters
// that belong to the menu stay off the top screen exactly then.
inline bool menu_hidden_on_top() { return (gba::g_panel_hide_bg & kMenuBg) != 0u; }

// Are New Game's questions on the bottom screen on the frame being presented?
// The game's top-screen painter leaves them out exactly then.
inline bool flow_hidden_on_top() { return state().flow_applied; }

// The title menu's copyright notice, painted out of the top screen. Only
// while the menu really is hidden there (so the picture is the console's,
// not the card's, and the windows that would cover the logo are gone), and
// only when the rows bounding the notice are one flat colour: that colour is
// the backdrop the notice sits on, so filling with it is exact, and a screen
// whose picture is anything else -- a revision that moved its logo, a reset
// mid-menu -- fails the test and keeps its pixels.
inline void paint_top(const Game& g, std::uint8_t* rgb, int width, int height, bool direct) {
    if (g.copyright_bottom <= g.copyright_top || rgb == nullptr || direct) return;
    if (width != kW || height != kH || !menu_hidden_on_top() || state().screen != Screen::Menu)
        return;
    const int above = g.copyright_top - 1, below = g.copyright_bottom;
    if (above < 0 || below >= kH) return;
    const std::uint8_t* ref = rgb + std::size_t(above) * kW * 3u;
    auto flat = [&](int y) {
        const std::uint8_t* row = rgb + std::size_t(y) * kW * 3u;
        for (int x = 0; x < kW; ++x)
            if (!std::equal(ref, ref + 3, row + std::size_t(x) * 3u)) return false;
        return true;
    };
    if (!flat(above) || !flat(below)) return;
    for (int y = g.copyright_top; y < g.copyright_bottom; ++y)
        for (int x = 0; x < kW; ++x)
            std::memcpy(rgb + (std::size_t(y) * kW + x) * 3u, ref, 3);
}

// The VBlank boundary, from each game's scene-capture hook, before it
// decides whether the card stands down.
//
// The field menu opens here, not at the next present. The game raises the
// menu flag and writes the window into BG0's map in one pass; the window is
// in the picture from the next frame (TBS tbs.state3: flag and BG0 map both
// change by VBlank 13572; the console draws the window from 13573, but the
// card's copy of video memory, taken at this VBlank, already holds it). A
// present decides from the live flag, and on the Thor a VBlank can pass with
// no present after it, so the card drew the window's first frame (its text,
// without the frame) and the first hidden frame was re-drawn from rows the
// compositor never drew (black from mid-screen;
// thor/notes/2026-12-17-menu-open.md). So:
//   - the masks go up now, so the console draws the next frame, live;
//   - this VBlank's capture is not taken: the card draws the frame before it
//     once more, the field without the window (card_keeps_menu_first_frame).
inline void at_capture(const Game& g, gba::GbaBus* bus, const gba::GbaPpu* ppu, unsigned map) {
    State& st = state();
    if (bus == nullptr || ppu == nullptr) return;
    const bool flag = st.field_menu_enabled && g.field_menu_open != nullptr &&
                      g.field_menu_open(bus, map);
    const bool opening = flag && !st.cap_menu && st.screen == Screen::None &&
        gsr::map_panel::panel_up() && !ppu->view_expanded() &&
        int(ppu->render_width()) == kW && int(ppu->render_height()) == kH;
    // Battle's masks go up at a present (update()), so the frame after it is
    // the first the card must yield, and the console, off until this hook
    // turns it on, did not draw it: presenting it showed a stale console
    // picture, the field from before the card took over (card path, both
    // games, every entry; thor/notes/2026-12-18-battle-states.md §7). The
    // card draws the frame before once more instead, as for the field menu.
    // A shop, inn or Sanctum opened from the field likewise: its masks go up
    // at a present, and the frame after was a stale console picture (TBS
    // Vault inn: the lamps' colours from before the card took over, 8775 px;
    // thor/notes/2026-12-28-field-yesno.md).
    const bool battle_first = (st.screen == Screen::Battle || st.screen == Screen::Question ||
                               st.screen == Screen::Shop) &&
                              gba::hide_suppression_requested();
    // A question on the field opening: the slot holds its Yes/No a frame
    // before the icons are drawn (kQuestionRamOnly), so its band goes up
    // here, as the field menu's masks do, and neither picture ever shows the
    // icons; at a present the band came a frame late, mid-frame, and the
    // card path showed the icons for a frame and a half-hidden one after.
    int q_row = -1, q_cursor = -1;
    const bool q_ram = read_yes_no_ram(g, bus, &q_row, &q_cursor);
    const bool question_opening = q_ram && !st.cap_question && !flag && st.screen == Screen::None &&
        !gba::hide_suppression_requested() && question_may_show(g, map) &&
        !(g.shop_open != nullptr && g.shop_open(bus, map)) &&
        !(g.battle_active != nullptr && g.battle_active(bus)) && gsr::map_panel::panel_up() &&
        !ppu->view_expanded() && int(ppu->render_width()) == kW && int(ppu->render_height()) == kH;
    st.card_first = (opening || battle_first || question_opening) && !ppu->native_raster_enabled();
    if (opening) {
        gba::g_panel_hide_bg |= kMenuBg;
        gba::g_panel_hide_obj_prio |= kMenuObj;
    }
    if (question_opening) {
        unsigned first = 0, last = 0;
        question_band(q_row, &first, &last);
        gba::g_panel_hide_bg |= kMenuBg;
        gba::g_panel_hide_obj_prio |= kMenuObj;
        gba::g_panel_hide_first_row = first;
        gba::g_panel_hide_last_row = last;
        std::fprintf(stderr, "[question] opening at VBlank %llu (Yes/No tile row %d)\n",
                     static_cast<unsigned long long>(ppu->frame_count()), q_row);
    }
    st.cap_menu = flag;
    st.cap_question = q_ram;
    if (!menu_trace_on()) return;
    st.tr_cap_flag = g.field_menu_open != nullptr && g.field_menu_open(bus, map);
    st.tr_cap_frame = ppu->frame_count();
    const std::uint8_t* io = bus->io().raw();
    st.tr_cap_dispcnt = io16(io, 0);
    // BG0's screen block, summed: changes when the game writes a window.
    const unsigned base = ((io16(io, 8) >> 8) & 0x1Fu) * 0x800u;
    const std::uint8_t* v = bus->vram_ptr();
    unsigned sum = 0;
    for (unsigned k = 0; k < 0x800u; ++k) sum = sum * 31u + v[base + k];
    st.tr_cap_bg0 = sum & 0xFFFFu;
    st.tr_cap_hide = gba::hide_suppression_requested();
    st.tr_cap_raster = ppu->native_raster_enabled();
}

// The field menu opened at the last VBlank and the console did not draw that
// frame (at_capture): the card keeps its previous capture (each game's
// capture hook takes none) and draws it although the menu's masks are up
// (each game's card present).
inline bool card_keeps_menu_first_frame() { return state().card_first; }

// One line per present while the menu flag or screen is changing: 4 frames
// before (kept), 12 after. card=1: the graphics card's picture was shown
// (nothing hidden when the present began).
inline void menu_trace_present() {
    State& st = state();
    if (!menu_trace_on()) return;
    const gba::GbaPpu* ppu = gbarecomp::active_ppu();
    const std::uint64_t f = ppu != nullptr ? ppu->frame_count() : 0u;
    const bool card = !gba::hide_suppression_requested() || st.card_first;
    std::array<char, 220> line{};
    std::snprintf(line.data(), line.size(),
                  "menu-trace f=%llu df=%llu cap=%d@%llu pres=%d scr=%s applied=%s card=%d "
                  "first=%d cap_hide=%d cap_raster=%d latch=%llu dc=%04X bg0=%04X tail=%d",
                  static_cast<unsigned long long>(f),
                  static_cast<unsigned long long>(f - st.tr_last_frame), int(st.tr_cap_flag),
                  static_cast<unsigned long long>(st.tr_cap_frame), int(st.tr_pres_flag),
                  screen_name(st.screen), screen_name(st.applied_screen), int(card),
                  int(st.card_first), int(st.tr_cap_hide), int(st.tr_cap_raster),
                  static_cast<unsigned long long>(ppu != nullptr ? ppu->latched_native_rows_frame() : 0u),
                  st.tr_cap_dispcnt, st.tr_cap_bg0, st.menu_tail);
    st.tr_last_frame = f;
    const bool change = st.tr_cap_flag != st.tr_last_cap || st.tr_pres_flag != st.tr_last_pres ||
                        st.screen != st.tr_last_screen;
    st.tr_last_cap = st.tr_cap_flag;
    st.tr_last_pres = st.tr_pres_flag;
    st.tr_last_screen = st.screen;
    if (change) {
        const unsigned n = std::min<unsigned>(st.tr_ring_n, unsigned(st.tr_ring.size()));
        for (unsigned k = 0; k < n; ++k) {
            const char* l = st.tr_ring[(st.tr_ring_n - n + k) % st.tr_ring.size()].data();
            std::fprintf(stderr, "[%s]\n", l);
            GSR_PANEL_LOG("%s", l);
        }
        st.tr_ring_n = 0;
        st.tr_left = 12;
    }
    if (st.tr_left > 0) {
        --st.tr_left;
        std::fprintf(stderr, "[%s]\n", line.data());
        GSR_PANEL_LOG("%s", line.data());
    } else {
        st.tr_ring[st.tr_ring_n++ % st.tr_ring.size()] = line;
    }
}

// The end of every present: apply this frame's decision for the next frame,
// and forget it, so the next frame must decide again.
inline void end_of_present() {
    State& st = state();
    menu_trace_present();
    gba::g_panel_hide_bg = st.next_bg;
    gba::g_panel_hide_obj_prio = st.next_obj;
    gba::g_panel_hide_bg_prio0 = st.next_bg_prio;
    gba::g_panel_hide_first_row = st.next_first_row;
    gba::g_panel_hide_last_row = st.next_last_row;
    st.next_first_row = st.next_last_row = 0;
    gba::g_panel_keep_obj_n = st.next_keep_n;
    for (unsigned k = 0; k < st.next_keep_n; ++k) gba::g_panel_keep_obj[k] = st.next_keep[k];
    st.next_keep_n = 0;
    st.applied_screen = (st.next_bg | st.next_obj | st.next_bg_prio) != 0u ? st.screen : Screen::None;
    st.next_bg = st.next_obj = st.next_bg_prio = 0;
    gba::g_panel_hold_objects = st.next_hold;
    gba::g_panel_hold_bg = st.next_hold_bg;
    if (!st.next_hold) {
        st.bg_held = st.bg_frozen = false;
        if (st.staged_sprites >= 0) gba::hold_backgrounds_stage(nullptr, nullptr, nullptr);
        st.staged_sprites = -1;
    }
    st.next_hold = st.next_hold_bg = false;
    st.flow_applied = st.next_flow;
    st.next_flow = false;
}

// RAII for the present hooks, which return from more than one place.
struct ApplyAtEnd {
    ~ApplyAtEnd() { end_of_present(); }
};

}  // namespace gsr::pregame
