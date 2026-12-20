// touch_controls.h: on-screen GBA buttons for touch screens (Android).
//
// Read SDL's finger state each frame. Draw the buttons in the menu's
// ImGui pass, using window coordinates.
//
// Two round edge buttons: the menu (opens the F1 menu) and fast forward
// (>>, switches the Fast Forward (toggle) latch on and off; gold while on).
// Tap one, or drag it to move it. Menu > Controls > Place on-screen buttons
// lets the player move the GBA buttons too (saved in config.ini). Idle, each slides partly offscreen and can
// still be tapped; fast forward stays out while it runs.
//
// Desktop builds compile the stubs: touch_controls_enabled() is false there
// and nothing changes.
#pragma once

#include <cstdint>
#include <string>

#if defined(__ANDROID__) && defined(GBARECOMP_HAVE_SDL2)
struct SDL_TouchFingerEvent;
#endif

namespace gbarecomp {

bool touch_controls_enabled();

struct TouchControlsInput {
    std::uint16_t held = 0;     // GBA KEYINPUT bits held (1 = pressed)
    bool menu_pressed = false;  // the menu button was tapped this frame
    bool fast_forward_pressed = false;  // the >> button was tapped this frame
};

// Sample all current touches in a `width` by `height` window. Skip input
// while the menu is open.
TouchControlsInput touch_controls_poll(int width, int height, bool menu_open);

void touch_controls_set_menu_hidden(bool hidden);
#if defined(__ANDROID__) && defined(GBARECOMP_HAVE_SDL2)
void touch_controls_menu_gesture(const SDL_TouchFingerEvent& e, int w, int h, bool blocked);
#endif

// Show or hide the GBA buttons.
void touch_controls_set_buttons_shown(bool shown);

// Whether fast forward is running, for the >> button's look.
void touch_controls_set_fast_forward(bool on);
// Show or hide the >> button ([Video] TouchFastForward; shown by default).
void touch_controls_set_fast_forward_shown(bool shown);

// Placing: the player drags the GBA buttons, with Done and Reset at the
// top; the game gets no input. Smaller and Bigger resize the last button
// touched (the menu and >> buttons too), or every button while "All buttons"
// is ticked. Done (or opening the menu) ends it.
void touch_controls_begin_placing();
bool touch_controls_placing();
// True once after placing ends: save touch_controls_layout() then.
bool touch_controls_take_layout_changed();
// The saved places and sizes, for config.ini [Video] TouchLayout ("": the
// defaults). One item per button, ';' between: "x,y" or "-", then "*size".
std::string touch_controls_layout();
void touch_controls_set_layout(const char* text);

// Placing the game screen within empty letterbox space (portrait and landscape
// are stored separately so moving the picture in portrait does not shift it
// when rotated back to landscape).
void touch_controls_begin_placing_screen();
bool touch_controls_placing_screen();
void touch_controls_set_screen_rect(float nx, float ny, float nw, float nh);
void touch_controls_screen_align(int drawable_w, int drawable_h,
                                 float* align_x, float* align_y);
// Saved in config.ini [Video] ScreenPosition ("": centred in both orientations,
// otherwise "lx,ly;px,py" with each value in [0, 1]).
std::string touch_controls_screen_position();
void touch_controls_set_screen_position(const char* text);

// Draw the buttons in the current ImGui frame using window coordinates.
// Skip drawing while the menu is open.
void touch_controls_draw_overlay(float width, float height, bool menu_open);

// Android dialogs (GameOverlay.java). On Android the menu and >> buttons are
// Android views in the side bars, not drawn here (they still are while
// placing, to be resized), and the menu's home grid, the quit question and
// the controller question are Android dialogs. The engine keeps the logic:
// each frame config_ui_draw says which dialog it wants; Java shows it and
// sends back the choice, taken on a later frame. Desktop: no-ops, nothing
// is ever picked.
enum AndroidDialogKind : int {
    kAndroidDialogNone = 0,
    kAndroidDialogList = 1,     // items; choice = item index, -1 = Resume/Back;
                                // `selected`: the item whose page is open, -1 none
    kAndroidDialogConfirm = 2,  // items = {no, yes[, checkbox]}; 0 no/Back, 1 yes, 2 yes + ticked
    kAndroidDialogSlots = 3,    // as List, three larger tiles a row (Save state's slots)
};
constexpr int kAndroidNoChoice = -1000;
// Whether Java is up to show them (it polls GameOverlay.nativeButtons).
bool android_dialogs_active();
void android_dialog_begin_frame();
// True when Java will show it: the caller then draws nothing of its own.
bool android_dialog_want(int kind, const char* title, const char* message,
                         const char* const* items, int count, int selected = -1);
void android_dialog_end_frame();
// The choice for the dialog of `kind` shown this frame, or kAndroidNoChoice.
int android_dialog_take(int kind);

}  // namespace gbarecomp
