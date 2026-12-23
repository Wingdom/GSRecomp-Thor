// Thor fork: the settings pages on the bottom screen (GameOverlay.java).
//
// Upstream's pages stay what they are: ImGui code in host_config_ui.cpp and
// the games. While a page is open and Java can show it on the bottom screen,
// record() runs that same page code once a frame in a private ImGui context
// that is never drawn, and writes down what it submitted: headings, text,
// switches, choices with their options, sliders with their range, buttons,
// bind boxes, and which are disabled. Java draws that as Android views. A tap
// comes back as an action and is applied in the next pass through the same
// widget (ImGui's own activation, as a controller's A would press it) or, for
// a slider, as the value the slider's own code then saves. So every setting
// reads and writes its config through upstream's code path, and an option
// upstream adds to a page shows up here with no change.
#pragma once

#include <string>

typedef unsigned int ImGuiID;

namespace gbarecomp::bottom_pages {

using DrawFn = void (*)(void* user);

// One pass of `draw` (call it from the thread that owns ImGui, inside or
// outside the main context's frame). `armed`: a bind box waits for a press.
void record(int page_id, const char* title, bool armed, DrawFn draw, void* user);
bool recording();
// No page on the bottom screen this frame: Java goes back to the grid.
void closed();
// Java asked to leave the page for the grid (taken once).
bool take_back();

// Hooks in upstream's helpers (host_config_ui.cpp). No-ops unless recording.
void caption(const char* text);   // caption(): help for the setting above
void heading(const char* text);   // SettingsPanel's title
// finish_slider(): records the slider; true if Java set it (value written).
bool slider(ImGuiID id, double* value, double lo, double hi, double step, bool integer);
// native_combo(), before BeginCombo: opens it, so its options are recorded.
void combo_ahead(const char* imgui_id);
// native_selectable(), after Selectable: whether that option is the current
// one (ImGui reports no such state for a Selectable).
void option(bool selected);
// tab_strip(): recorded instead of drawn; Java may switch `*selected`.
void tabs(const char* const* names, int count, int* selected);

// Java (any thread).
std::string page();               // the description, "" with no page
void act(const std::string& action);
void set_java_ready(bool on);     // the bottom screen can show pages
bool java_ready();                // set, and polled within the last second

// Desktop tests: the page to record with no Java (-1 none), and after each
// record its dump and the next scripted action (bottom_pages.cpp).
int test_page();
void test_frame();

}  // namespace gbarecomp::bottom_pages
