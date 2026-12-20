// Golden Sun: The Lost Age -- F12 saves the last 2 seconds (always on).
//
// F12 saves the shared frame history under logs/tla_rewind_NNNN/. It holds
// presented frames, renderer snapshots, scanline registers and memory at
// the key press, so the recorded input can replay that moment. Show
// "F12 SAVED" for 3 seconds.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <new>
#define GSR_MAP_PANEL_JNI   // this unit emits the JNI entry point
#include "tla_map_panel.h"

#include "gba_ppu.h"
#include "frame_history.h"
#include "gpu_present.h"
#include "host_overlay.h"
#include "runtime_bus_bridge.h"
#include "tla.h"
#include "../../shared_game/battle_speed_level.h"
#include "../../shared_game/vram_watch.h"
#include "../../shared_game/unpacker_guard.h"

namespace {

gbarecomp::FrameHistory g_history("tla_rewind_");
// Phones: what the runner paints (the battle HP bar and ">>", the Quality of
// Life menu, the Golden Sun save import, the Custom Battle panel, the radial
// menu, the new-game questions and the notice) over the card's picture when
// the frame is shown straight from the card (none of them reads the picture).
gbarecomp::GpuOverlayLayer g_overlay_layer;

bool present(uint8_t* rgb, uint32_t width, uint32_t height) {
    // The Thor's bottom screen. This hook is the one place that runs every
    // presented frame whatever the renderer is doing, so the panel does not
    // depend on the opt-in GPU field path.
    tla_map_panel::publish_from_bus();
    // Whatever this present decided for the pre-game screens takes effect at
    // its end, on every way out of this function (pregame_panel.h).
    gsr::pregame::ApplyAtEnd pregame_apply;
    // GSR_VRAM_WATCH research switch (shared_game/vram_watch.h). Installed
    // from here because this is the one place that certainly runs every
    // frame; the engine's function_entry_observer is gated on the ROM SHA-1
    // and did not fire. Off unless the variable is set.
    gsr::vram_watch::install();
    // A backwards guest clock (a state load) starts a new history in
    // FrameHistory::record; never reuse a pre-load picture for the spell
    // setup hold below.
    const bool have_last = g_history.count() &&
        runtime_current_frame() >= g_history.back(0).guest_frame;
    auto frame = gbarecomp::FrameHistory::capture();
    frame.battle_2x = tla_battle_speed_active();
    // A torn spell picture, and Retreat's native map running unseen, show
    // the last picture again: drawn again on the card from its snapshot, or
    // copied from the kept picture when the card did not draw it.
    const bool same_size = have_last && g_history.back(0).width == width &&
        g_history.back(0).height == height;
    const bool last_on_card = same_size && g_history.back(0).gpu_drawn &&
        g_history.back(0).scene;
    // The bottom screen's map is summoned with R, the button the game itself
    // uses, so the game still opens its own map screen -- and there is
    // nothing under that screen to reveal (measured: hiding BG1 leaves
    // 38 400 of 38 400 pixels of backdrop, and the field's video memory is
    // overwritten besides; thor/notes/2026-12-01-status-panel.md). So the top
    // screen keeps the last field picture for as long as the map is up,
    // exactly as Retreat's native map already does one line below.
    //
    // A sustained hold needs no store of its own: record() copies the picture
    // we hand it into the ring, so the held frame becomes the next frame's
    // back(0) and the field picture carries itself forward.
    const bool spell_setup = tla_battle_spell_setup_frame();
    const bool have_picture = same_size && !g_history.back(0).rgb.empty();
    // The hold shows the picture the panel keeps (map_panel.h TopKeep), not
    // the ring's last frame: in a launcher session the ring's last frame
    // around the transition is the field renderer's own refusal, and holding
    // that gave a black top screen. It engages only when a kept picture of
    // this frame's size exists, so the fallback is the game's own map rather
    // than a blank screen.
    const bool map_hold = gsr::map_panel::hold_top_frame() &&
        gsr::map_panel::hold_ready(int(width), int(height));
    const bool held_frame =
        (same_size && (last_on_card || have_picture) && spell_setup) || map_hold;
    const bool retreat_hold = tla_retreat_hold_frame();
    // **The map hold must not go to the card.** The card redraws a held frame
    // from the last scene snapshot it captured, which works for a torn spell
    // frame and for Retreat because those snapshots are still field scenes
    // the card can read. It does not survive the map screen: the map takes
    // the video memory the snapshot reads, and the card then reports a
    // successful draw of a BLACK frame -- measured, with
    // held_on_card=1 drawn=1 gpu_drawn=1 and a black top screen, which is
    // the one outcome this feature exists to avoid. So the map hold paints
    // the picture the panel kept instead, and because map_hold already
    // requires have_top_keep() there is always one to paint. If there is
    // not, the hold does not engage and the game's own map shows as it
    // always did.
    const bool held_on_card =
        ((same_size && (last_on_card || have_picture) && spell_setup) || retreat_hold) &&
        last_on_card;
    if (held_on_card) {
        frame.scene = g_history.back(0).scene;
        frame.scene_frame = g_history.back(0).scene_frame;
    } else {
        try {
            frame.scene = tla_gpu_field_snapshot(width, height, &frame.scene_frame);
        } catch (const std::bad_alloc&) {
            static bool reported = false;
            if (!reported) {
                reported = true;
                std::fprintf(stderr, "[tla] F12: renderer snapshot allocation failed; keeping images only\n");
            }
        }
    }
    // When the picture is copied back, held pictures and the menus wait for
    // the card: the queued copy would show the menus a frame late, and would
    // alternate a held picture with the one queued before it.
    const bool synchronous = (held_frame || retreat_hold ||
                              tla_settings_page_overlay_visible() ||
                              tla_gs_save_import_visible()) &&
        !gbarecomp::gpu_present_accepting();
    // Only painters that read the picture need it copied back from the card.
    // Everything else goes to the overlay layer (g_overlay_layer), so a phone
    // can show the card's picture directly (gpu_present.h). Copying back stalls
    // the game thread on the GPU (over half the frame time on mobile GPUs like
    // Adreno 619). The GPU turns red save files red itself
    // (FieldSceneRenderer::set_window_red).
    const bool cpu_paint = (held_frame || retreat_hold) && !held_on_card;
    bool drawn = tla_gpu_field_present(rgb, width, height, frame, synchronous, !cpu_paint,
                                       held_on_card ? g_history.back(0).scene.get() : nullptr);
    const bool direct = gbarecomp::gpu_present_current() != nullptr;
    if (held_on_card && drawn && frame.gpu_drawn) {
        frame.held_frame = true;
    } else if (map_hold && gsr::map_panel::paint_top(rgb, int(width), int(height))) {
        frame.held_frame = true;
        drawn = true;
    } else if (held_frame && !g_history.back(0).rgb.empty()) {
        const auto& last = g_history.back(0);
        std::copy(last.rgb.begin(), last.rgb.end(), rgb);
        frame = last;
        frame.rgb.clear();
        frame.held_frame = true;
        drawn = true;
    }
    // One line the first time the map hold takes a frame, naming how that
    // frame reached the screen. The same shape as the layer work's
    // "[layers] present:" line, and for the same reason: when the top screen
    // comes out wrong on the device this is the only thing that can say which
    // of the two paths was taken.
    if (map_hold) {
        static bool said = false;
        if (!said) {
            said = true;
            std::fprintf(stderr,
                "[map-hold] first held frame: held_frame=%d held_on_card=%d "
                "direct=%d kept=%d kept_mean=%d whole=%u edge=%u\n",
                int(held_frame), int(held_on_card), int(direct),
                int(gsr::map_panel::have_top_keep(int(width), int(height))),
                gsr::map_panel::top_keep_mean(), gsr::map_panel::top_keep().whole,
                gsr::map_panel::top_keep().edge);
        }
    }
    const bool card_drawn = frame.gpu_drawn;  // red save files done on the card
    // The title menu's copyright notice, out of the top screen while the menu
    // is on the bottom one (The Broken Seal does not draw one there at all).
    gsr::pregame::paint_top(tla_map_panel::kPregame, rgb, int(width), int(height), direct);
    // The indicator belongs to the delivered picture, not the live guest.
    std::uint8_t* const layer = direct ? g_overlay_layer.begin(width, height) : rgb;
    if (frame.battle_2x) {
        tla_paint_text(layer, width, height, 4, 4,
                       gsr::battle_speed_level::indicator(), 5);
        drawn = true;
    }
    // Quality of Life: on the bottom screen while the START menu is
    // (tla_map_panel.h pregame_paint_overlays).
    if (!gsr::pregame::menu_hidden_on_top())
        drawn = tla_settings_page_paint(layer, width, height) || drawn;
    drawn = tla_gs_save_import_paint(layer, width, height) || drawn;
    drawn = tla_enemy_hp_bar_paint(layer, width, height) || drawn;
    // The Custom Battle panel shades only inside its own window, which it
    // paints first, so it reads the layer's pixels, never the picture's.
    drawn = tla_custom_battle_paint(layer, width, height) || drawn;
    drawn = tla_retreat_travel_paint(layer, direct || card_drawn ? nullptr : rgb,
                                     width, height) || drawn;
    drawn = tla_radial_psynergy_paint(layer, width, height) || drawn;
    // The save box's scrollbar and red rows go with the box: to the bottom
    // screen's mirror while the menu is down there (pregame_panel.h).
    if (!gsr::pregame::menu_hidden_on_top())
        drawn = tla_save_files_paint(layer, card_drawn ? nullptr : rgb, width, height) || drawn;
    // New Game's questions likewise: on the bottom screen while they are
    // shown there (pregame_panel.h), and then left out of this one.
    if (!gsr::pregame::flow_hidden_on_top())
        drawn = tla_new_game_paint(layer, width, height) || drawn;
    g_history.record(direct ? nullptr : rgb, width, height, std::move(frame));

    std::string unpacker_note;
    const auto notice = g_history.update_report(
        gsr::unpacker_guard_capture_due(&unpacker_note) ? &unpacker_note : nullptr);
    // After recording, so the notice is not in the saved frames.
    if (notice != gbarecomp::FrameHistory::ReportNotice::None) {
        tla_paint_text(layer, width, height, static_cast<int>(width) / 2 - 9 * 6 / 2,
                       4, "F12 SAVED");
        drawn = true;
    }
    if (direct) g_overlay_layer.finish();
    return drawn;
}

}  // namespace

// The engine's 5x7 letters (host_overlay.h), white with a dark shadow, one
// cell every `advance` pixels.
void tla_paint_text(uint8_t* rgb, uint32_t width, uint32_t height, int x0,
                    int y0, const char* text, int advance) {
    for (int pass = 0; pass < 2; ++pass) {  // shadow first, then letter
        const int d = pass == 0 ? 1 : 0;
        const uint8_t v = pass == 0 ? 0x28 : 0xF8;
        for (int i = 0; text[i]; ++i) {
            const uint8_t* rows = gbarecomp::overlay_glyph(text[i]);
            for (int y = 0; y < 7; ++y)
                for (int x = 0; x < 5; ++x) {
                    if (!(rows[y] & (0x80 >> x))) continue;
                    const int px = x0 + i * advance + x + d, py = y0 + y + d;
                    if (px < 0 || py < 0 || px >= static_cast<int>(width) ||
                        py >= static_cast<int>(height))
                        continue;
                    uint8_t* p = rgb + (static_cast<size_t>(py) * width + px) * 3u;
                    p[0] = p[1] = p[2] = v;
                }
        }
    }
}

// The VBlank boundary, for the panel (tla_gpu_field.cpp capture()).
void tla_panel_at_capture() { tla_map_panel::at_capture(); }
bool tla_panel_card_first() { return gsr::pregame::card_keeps_menu_first_frame(); }

void tla_rewind_reset() {
    g_history.clear();
}

void tla_install_rewind() {
    gbarecomp::set_frame_present_override_hook(present);
}
