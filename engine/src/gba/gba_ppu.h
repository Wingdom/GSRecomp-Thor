// gba_ppu.h: GBA PPU covering scanline timing, VBlank/HBlank/VCount events, and
// the software compositor (BG, OBJ, windows, blending).
//
// Cycle accounting per GBATEK § "GBA Picture Processing Unit":
//   1 dot           = 4 cycles
//   HDraw window    = 252 dots (1008 cycles) per scanline
//   HBlank window   = 56 dots  (224 cycles) per scanline
//   scanline total  = 308 dots / 1232 cycles
//   visible lines   = 160
//   VBlank lines    = 68 (scanlines 160..227)
//   frame total     = 228 scanlines = 280896 cycles
//
// VCOUNT increments at the start of each scanline. The HBlank flag is set at
// dot 252 (cycle 1008 of the line) and cleared at the start of the next line.

#pragma once

#include <array>
#include <cstdint>
#include <cstddef>

namespace gbarecomp::debug { class SnapshotWriter; class SnapshotReader; }

namespace gba {

// Held sprites and backgrounds; see g_panel_hold_objects below.
void hold_objects_capture(const uint8_t* vram, const uint8_t* oam, const uint8_t* pal);
void hold_backgrounds_stage(const uint8_t* vram, const uint8_t* pal, const uint8_t* io);
void field_copy_push(const uint8_t* vram, const uint8_t* oam, const uint8_t* pal, const uint8_t* io);

// Payload-free accounting for the expanded-margin compositor. These enums are
// a deliberately small ABI contract. A game-side observer can aggregate the
// result without seeing any tile entry, palette value or framebuffer byte.
enum WsMarginProviderTraceResult : std::size_t {
    kWsMarginProviderReplace = 0,
    kWsMarginProviderKeepWrapped = 1,
    kWsMarginProviderUnavailable = 2,
    kWsMarginProviderTraceResultCount = 3,
};

// Final compositor layer selected for a margin pixel. The last three values
// describe non-layer outcomes rather than guest layers.
enum WsMarginTraceLayer : std::size_t {
    kWsMarginTraceBg0 = 0,
    kWsMarginTraceBg1 = 1,
    kWsMarginTraceBg2 = 2,
    kWsMarginTraceBg3 = 3,
    kWsMarginTraceObj = 4,
    kWsMarginTraceBackdrop = 5,
    kWsMarginTracePillarbox = 6,
    kWsMarginTraceForcedBlank = 7,
    kWsMarginTraceLayerCount = 8,
};

// Source selected for the final margin pixel.
//   - `wrapped` is a normal resident tilemap entry, including the
//     no-provider path.
//   - `keep_wrapped` means a provider explicitly kept that entry.
// The matrix in WsMarginDiagnostics keeps the layer/source pairing, which is
// needed to find the cause of a coloured seam.
enum WsMarginTraceSource : std::size_t {
    kWsMarginSourceWrapped = 0,
    kWsMarginSourceProviderReplace = 1,
    kWsMarginSourceProviderKeepWrapped = 2,
    kWsMarginSourceObj = 3,
    kWsMarginSourceBackdrop = 4,
    kWsMarginSourcePillarbox = 5,
    kWsMarginSourceForcedBlank = 6,
    kWsMarginTraceSourceCount = 7,
};

struct WsMarginDiagnostics {
    std::uint64_t margin_pixels = 0;
    std::uint64_t left_margin_pixels = 0;
    std::uint64_t right_margin_pixels = 0;
    std::uint64_t top_margin_pixels = 0;
    std::uint64_t bottom_margin_pixels = 0;

    // [BG][replace, keep-wrapped, unavailable]. An unavailable result means
    // the provider was queried and declined that sample; it is not a wrapped
    // fallback.
    std::array<std::array<std::uint64_t,
                          kWsMarginProviderTraceResultCount>, 4>
        provider_results{};

    // [final layer][final source] over all margin pixels.
    std::array<std::array<std::uint64_t, kWsMarginTraceSourceCount>,
               kWsMarginTraceLayerCount>
        final_selected{};

    // Same layer/source matrix for horizontal left (0) and right (1) margins.
    // Vertical-only rows are intentionally absent from this matrix; the global
    // matrix above still includes them.
    std::array<std::array<std::array<std::uint64_t,
                                     kWsMarginTraceSourceCount>,
                              kWsMarginTraceLayerCount>, 2>
        horizontal_final_selected{};
};

using WsMarginDiagnosticsCallback = void (*)(const WsMarginDiagnostics&);

// Optional observer, normally installed only by a game's diagnostics build.
// A null pointer keeps the compositor's hot path free of accounting work.
extern "C" WsMarginDiagnosticsCallback g_ws_margin_diagnostics;

// Aggregate scanline-rasteriser cost, readable headless. Used to scope frame
// interpolation, which would need to run render() more than once per guest
// frame; the windowed frame-phase ring cannot answer that question because it
// only records inside the present block.
std::uint64_t gba_ppu_render_ns();
std::uint64_t gba_ppu_render_frames();

class GbaPpu {
public:
    static constexpr std::size_t kLineIoBytes = 0x58;
    // Hardware constants.
    static constexpr uint32_t kDotsVisible      = 252;
    static constexpr uint32_t kDotsHBlank       = 56;
    static constexpr uint32_t kDotsPerScanline  = kDotsVisible + kDotsHBlank;  // 308
    static constexpr uint32_t kCyclesPerDot     = 4;
    static constexpr uint32_t kCyclesPerScanline =
        kDotsPerScanline * kCyclesPerDot;                                       // 1232
    static constexpr uint32_t kLinesVisible     = 160;
    static constexpr uint32_t kLinesTotal       = 228;
    static constexpr uint32_t kCyclesPerFrame   =
        kLinesTotal * kCyclesPerScanline;                                       // 280896

    GbaPpu();
    ~GbaPpu();

    // Events that fired during a tick. The caller routes them to the IRQ
    // controller, gated on the DISPSTAT enable bits the BIOS sets. Returning
    // events instead of using a callback keeps the PPU pure and portable.
    struct TickEvents {
        bool vblank_started = false;  // scanline crossed from 159 → 160
        bool hblank_started = false;  // dot crossed visible → HBlank
        bool vcount_matched = false;  // scanline became == compare value
        bool frame_completed = false; // scanline wrapped 227 → 0
    };

    // Advance the PPU by `cycles` host cycles. This advances the dot and
    // scanline counters and sets or clears the VBlank/HBlank flags. The
    // caller (the scheduler) accumulates the cycle budget per CPU step.
    //
    // `vcount_compare` is the value in DISPSTAT[15:8]. A VCount match is
    // reported in the returned events.
    TickEvents tick(uint32_t cycles, uint16_t vcount_compare = 0xFFFFu);

    // Live state for IO reads.
    uint16_t vcount() const { return static_cast<uint16_t>(vcount_); }
    bool     in_vblank() const { return scanline_ >= kLinesVisible; }
    bool     in_hblank() const { return dot_in_scanline_ >= kDotsVisible; }
    uint32_t cycles_until_next_event() const;

    // Reset to scanline 0, dot 0. Used by the runtime on cold boot.
    void reset();

    // Save-state serialization (all internal timing + latched frame).
    // No live pointers to skip. See debug/snapshot.h.
    void serialize(gbarecomp::debug::SnapshotWriter& w) const;
    void deserialize(gbarecomp::debug::SnapshotReader& r);

    // Total frames completed since reset, useful for sync points.
    uint64_t frame_count() const { return frame_count_; }

    // Frame size, and render() below fills an RGB888 buffer of it.
    static constexpr uint32_t kScreenWidth  = 240;
    static constexpr uint32_t kScreenHeight = 160;
    static constexpr std::size_t kFramebufferBytes =
        kScreenWidth * kScreenHeight * 3;

    // ── View-area expansion (opt-in enhancement; default OFF = faithful) ──
    // The runner can ask the PPU to render extra margin columns and rows
    // around the 240x160 screen.
    //   - With every margin 0 the PPU runs the literal vanilla path
    //     (render_scanline_internal). Off-mode is therefore byte-identical to
    //     the faithful build by construction, not by algebraic equivalence
    //     (per the widescreen design review).
    //   - Horizontal widening reuses each scanline's latched register state.
    //   - Vertical widening synthesizes host rows from the nearest captured
    //     edge scanline. It keeps signed logical coordinates and leaves
    //     VCOUNT/HBlank state unchanged.
    // The margins are present-time host state. They are never serialized into
    // the snapshot, so the save format is unchanged.
    // Experimental limit: 120 horizontal and 80 vertical pixels per side, a
    // 480x320 maximum. The default stays the literal 240x160.
    static constexpr uint32_t kMaxExtraX = 120;
    static constexpr uint32_t kMaxExtraY = 80;
    // The native compositor output can be supersampled horizontally (up to
    // 10x). That limit is kept separate from the 480px widened-view limit, so
    // the faithful and widescreen framebuffers and the resize policy do not
    // change.
    static constexpr uint32_t kMaxRenderWidth  = kScreenWidth + 2u * kMaxExtraX;  // 480
    static constexpr uint32_t kMaxNativeRenderWidth = kScreenWidth * 10u;          // 2400
    static constexpr uint32_t kMaxCompositeWidth =
        (kMaxRenderWidth > kMaxNativeRenderWidth)
            ? kMaxRenderWidth : kMaxNativeRenderWidth;
    static constexpr uint32_t kMaxRenderHeight = kScreenHeight + 2u * kMaxExtraY;  // 320
    static constexpr std::size_t kMaxFramebufferBytes =
        static_cast<std::size_t>(kMaxRenderWidth) * kMaxRenderHeight * 3;

    // Set the per-side view margins (clamped to the compile-time max per axis).
    // Call once at runtime init from the runner's --widescreen wiring.
    void set_view_margins(uint32_t left, uint32_t right,
                          uint32_t top, uint32_t bottom);
    uint32_t view_extra_left()   const { return extra_left_; }
    uint32_t view_extra_right()  const { return extra_right_; }
    uint32_t view_extra_top()    const { return extra_top_; }
    uint32_t view_extra_bottom() const { return extra_bottom_; }
    bool     view_expanded()     const {
        return (extra_left_ | extra_right_ | extra_top_ | extra_bottom_) != 0;
    }
    // Active output dimensions = vanilla + active margins (== 240/160 when OFF).
    uint32_t render_width()  const { return kScreenWidth  + extra_left_ + extra_right_; }
    uint32_t render_height() const { return kScreenHeight + extra_top_ + extra_bottom_; }
    std::size_t render_bytes() const {
        return static_cast<std::size_t>(render_width()) * render_height() * 3;
    }

    void render(uint8_t* rgb,
                uint16_t dispcnt,
                const uint8_t* io,    // 1 KB IO page for BGxCNT, BGxX/Y/PA/PB/PC/PD
                const uint8_t* vram,
                const uint8_t* oam,
                const uint8_t* pal) const;

    // Render a read-only, VBlank-captured presentation state. `line_io`
    // contains 160 consecutive kLineIoBytes records and `affine_line_refs`
    // contains four hidden BG2/BG3 reference coordinates per line.
    void render_captured_scene(uint8_t* rgb,
                               const uint8_t* line_io,
                               const int32_t* affine_line_refs,
                               const uint8_t* vram,
                               const uint8_t* oam,
                               const uint8_t* pal) const;
    const uint8_t* latched_native_line_io() const {
        return latched_native_line_io_[0].data();
    }
    const bool* latched_native_line_io_valid() const {
        return latched_native_line_io_valid_.data();
    }
    const int32_t* latched_native_affine_line_refs() const {
        return &latched_native_affine_line_ref_[0][0][0];
    }
    const bool* latched_native_affine_line_ref_valid() const {
        return latched_native_affine_line_ref_valid_.data();
    }
    // `draw` false (a Turbo frame that will not be shown): record the row's
    // registers, walk the affine references and run the margin policy as
    // usual, but put no pixels down. The VBlank capture then describes the
    // frame it is taken on, not the last frame that was drawn.
    void render_scanline(uint32_t y,
                         uint16_t dispcnt,
                         const uint8_t* io,
                         const uint8_t* vram,
                         const uint8_t* oam,
                         const uint8_t* pal,
                         bool draw = true);
    // The guest frame whose row 0 the latched rows began on. Equal to
    // frame_count() at VBlank when the rows are this frame's own.
    uint64_t latched_native_rows_frame() const {
        return latched_native_rows_frame_;
    }

    // GoldenSunRecomp edit (see MODIFICATIONS.md): stop this compositor from
    // drawing, while it still records each scanline's registers and walks the
    // affine references.
    // A host that draws the frame another way (GoldenSunRecomp's GPU
    // renderer, via the frame-present override) then pays for the raster once
    // instead of twice. If that renderer refuses a frame, the screen shows
    // whatever the host paints instead of a picture from here, which makes
    // the refusal visible.
    // Default on: with nothing calling this, the PPU behaves exactly as before.
    void set_native_raster_enabled(bool on) { native_raster_enabled_ = on; }
    bool native_raster_enabled() const { return native_raster_enabled_; }

    // GBA affine backgrounds keep hidden reference coordinates. Writes to
    // BG2X/Y or BG3X/Y reload the corresponding hidden coordinate; each
    // rendered scanline then advances it by PB/PD. GbaIo calls this after a
    // reference-register write, including writes performed by HBlank DMA.
    void reload_affine_reference(uint32_t layer, bool y_coord,
                                 uint32_t raw_value);
    void reload_affine_references(const uint8_t* io);
    void serialize_affine_state(gbarecomp::debug::SnapshotWriter& w) const;
    void deserialize_affine_state(gbarecomp::debug::SnapshotReader& r);

    // Latch the just-finished visible frame. The BIOS mutates OAM/PAL
    // during VBlank; screenshots must therefore use the frame captured
    // at VBlank start, not whatever live memory contains later.
    void mark_framebuffer_latched();
    void latch_native_scene_state(uint16_t dispcnt,
                                  const uint8_t* io,
                                  const uint8_t* vram,
                                  const uint8_t* oam,
                                  const uint8_t* pal);
    bool has_latched_native_scene_state() const {
        return has_latched_native_state_;
    }
    const uint8_t* latched_framebuffer() const { return latched_fb_.data(); }
    bool has_latched_framebuffer() const { return has_latched_fb_; }

    // GoldenSunRecomp edit. Was the latched framebuffer drawn with exactly
    // the layer and sprite suppression that is in force now?
    //
    // This matters because the latch is the GOOD picture. render_scanline()
    // builds it one row at a time from that row's own registers, and it
    // consults hide_bg_layer() while doing so -- so the latch is both
    // scanline-accurate and already suppressed. render() cannot match it on
    // any scene whose registers change per scanline (every mode 1 and mode 2
    // Golden Sun scene): it applies the end-of-frame registers to all 160
    // rows. Measured on savestates of both games, the two pictures differ by
    // 62-89% on affine scenes and are identical on mode 0.
    //
    // The one case the latch cannot be trusted is the one that made the
    // caller stop trusting it at all: a savestate carries latched_fb_ and
    // has_latched_fb_, so a restore produces a latch drawn before the
    // suppression request existed. Recording what it was drawn with answers
    // that precisely, instead of discarding every latch and falling back to
    // the renderer that cannot draw the scene.
    bool latched_framebuffer_matches_suppression() const;

    // Re-render the frame from the registers each row was actually drawn
    // with, rather than render()'s end-of-frame snapshot. Same
    // render_scanline_internal, so hide_bg_layer() still applies. False when
    // this frame's rows were not all recorded, or in the expanded view (whose
    // margin rows render() owns); the caller then falls back to render().
    bool render_current_lines(uint8_t* rgb,
                              const uint8_t* vram,
                              const uint8_t* oam,
                              const uint8_t* pal) const;

    // GoldenSunRecomp edit (Thor). The frame the VBlank latch captured
    // (latch_native_scene_state: every row's registers, and VRAM, OAM and
    // palette before VBlank DMA touched them), drawn again with ONLY the BG
    // layers in `show_bg` (bit n = BG n) and the sprite priorities in
    // `show_obj_prio` (bit n = priority n), whatever the player's or the
    // panel's suppression flags say, and with `pal` in place of the latched
    // palette (null: the latched one). This is the bottom panel's mirror: the
    // complement of what the panel hides on the top screen, from exactly the
    // frame the top screen shows, so a blink, a cursor or a highlight stays
    // in step with the game.
    //
    // Not render_current_lines(): a present can run after the next frame's
    // first rows have overwritten this frame's records (measured on the
    // title menu, about one present in twelve), and the mirror must not fail
    // where the picture above it did not. False with no latched scene, a row
    // missing from it, or the expanded view.
    // `show_bg_prio0` (bit n = BG n) also shows those layers on the rows where
    // their BGnCNT gives them priority 0 (g_panel_hide_bg_prio0's complement).
    // `drop_kept` leaves out the sprites the top keeps (g_panel_keep_obj).
    bool render_latched_scene_showing(uint8_t* rgb,
                                      const uint8_t* pal,
                                      unsigned show_bg,
                                      unsigned show_obj_prio,
                                      unsigned show_bg_prio0 = 0,
                                      bool drop_kept = false) const;
    // Hold the latched frame's sprites (g_panel_hold_objects). False with no
    // latched frame.
    bool hold_latched_objects() const {
        if (!has_latched_native_state_) return false;
        hold_objects_capture(latched_native_vram_.data(), latched_native_oam_.data(),
                             latched_native_pal_.data());
        return true;
    }
    const uint8_t* latched_native_vram() const { return latched_native_vram_.data(); }
    // Add the latched frame to the field copies (field_copy_push).
    void push_latched_field_copy() const {
        field_copy_push(has_latched_native_state_ ? latched_native_vram_.data() : nullptr,
                        latched_native_oam_.data(), latched_native_pal_.data(),
                        latched_native_line_io());
    }
    // Stage the latched frame's backgrounds (g_panel_hold_bg).
    void stage_latched_backgrounds() const {
        hold_backgrounds_stage(has_latched_native_state_ ? latched_native_vram_.data() : nullptr,
                               latched_native_pal_.data(), latched_native_line_io());
    }
    const uint8_t* latched_native_oam() const { return latched_native_oam_.data(); }
    const uint8_t* latched_native_pal() const { return latched_native_pal_.data(); }

private:
    void render_deferred_native_rows();
    void dump_row_state(uint16_t dispcnt);
    void render_vertical_margin_rows();

    uint32_t scanline_        = 0;   // 0..227
    uint32_t dot_in_scanline_ = 0;   // 0..307 (in dots, not cycles)
    uint32_t cycle_in_dot_    = 0;   // 0..3
    uint16_t vcount_          = 0;
    uint64_t frame_count_     = 0;
    // Oversized to the compile-time max so the widened frame fits without
    // reallocation; only the first render_bytes() are used (vanilla = 115200).
    std::array<uint8_t, kMaxFramebufferBytes> latched_fb_{};
    bool has_latched_fb_ = false;
    // GoldenSunRecomp edit: the suppression flags latched_fb_ was drawn with,
    // packed. Deliberately NOT serialized, and reset to kLatchHideUnknown on
    // deserialize, so a restored latch never claims to match.
    static constexpr uint32_t kLatchHideUnknown = 0xFFFFFFFFu;
    uint32_t latched_fb_hide_state_ = kLatchHideUnknown;
    uint16_t latched_native_dispcnt_ = 0;
    std::array<uint8_t, 0x400> latched_native_io_{};
    std::array<uint8_t, 96 * 1024> latched_native_vram_{};
    std::array<uint8_t, 0x400> latched_native_oam_{};
    std::array<uint8_t, 0x400> latched_native_pal_{};
    using LineIo = std::array<uint8_t, kLineIoBytes>;
    std::array<LineIo, kScreenHeight> line_io_{};
    std::array<bool, kScreenHeight> line_io_valid_{};
    uint64_t line_io_frame_ = 0;
    uint64_t latched_native_rows_frame_ = 0;
    // GoldenSunRecomp edit, see set_native_raster_enabled().
    bool native_raster_enabled_ = true;
    std::array<LineIo, kScreenHeight> latched_native_line_io_{};
    std::array<bool, kScreenHeight> latched_native_line_io_valid_{};
    bool has_latched_native_state_ = false;

    std::array<std::array<int32_t, 2>, 2> affine_ref_{};
    bool affine_ref_valid_ = false;
    std::array<std::array<std::array<int32_t, 2>, 2>, kScreenHeight>
        affine_line_ref_{};
    std::array<bool, kScreenHeight> affine_line_ref_valid_{};
    std::array<std::array<std::array<int32_t, 2>, 2>, kScreenHeight>
        latched_native_affine_line_ref_{};
    std::array<bool, kScreenHeight>
        latched_native_affine_line_ref_valid_{};

    // Live-only, payload-free expanded-margin diagnostics. This state is never
    // serialized and is touched only when an observer is installed.
    WsMarginDiagnostics wide_margin_diagnostics_{};
    WsMarginDiagnosticsCallback wide_margin_diagnostics_callback_ = nullptr;
    bool wide_margin_diagnostics_active_ = false;

    // View-area margins (present-time host state; NOT serialized, see above).
    uint32_t extra_left_   = 0;
    uint32_t extra_right_  = 0;
    uint32_t extra_top_    = 0;
    uint32_t extra_bottom_ = 0;
};

// Widescreen margin tilemap provider (Step C; see gba_ppu.cpp). The
// runtime-side sidecar sets it; nullptr means vanilla wide behaviour. It is
// queried for every regular-BG sample whose signed logical X or Y lies outside
// the native 240x160 canvas.
// Return values:
//   - 0: no authored continuation.
//   - 1: replace the wrapped hardware entry with the one written to out_entry.
//   - 2: accept the wrapped entry, for a deliberately tiled effect rather
//        than room geometry.
enum WsTilemapProviderResult : int {
    kWsTilemapUnavailable = 0,
    kWsTilemapReplace = 1,
    kWsTilemapKeepWrapped = 2,
};

// Optional read-only policy for expanded-view margins. The compositor calls it
// for each rendered row with the standard DISPCNT value and that row's IO
// snapshot (the edge-line state for synthesized top and bottom rows). It
// returns a mask saying which margins to blacken. Zero allows the normal
// expanded samples.
// While a callback is installed, its per-scanline result is authoritative and
// the legacy g_ws_pillarbox* globals are ignored. A null callback keeps the
// historical global-flag behaviour.
enum WsMarginPolicyFlags : unsigned {
    kWsMarginPillarboxLeft  = 1u << 0,
    kWsMarginPillarboxRight = 1u << 1,
    kWsMarginPillarboxBoth  = kWsMarginPillarboxLeft |
                              kWsMarginPillarboxRight,
    kWsMarginPillarboxTop    = 1u << 2,
    kWsMarginPillarboxBottom = 1u << 3,
    kWsMarginPillarboxVertical = kWsMarginPillarboxTop |
                                  kWsMarginPillarboxBottom,
    kWsMarginPillarboxAll = kWsMarginPillarboxBoth |
                             kWsMarginPillarboxVertical,
};
extern "C" unsigned (*g_ws_margin_policy)(uint16_t dispcnt,
                                            const uint8_t* io);

// Margin tilemap provider; see WsTilemapProviderResult above.
extern "C" int (*g_ws_tilemap_provider)(int bg, int hw_x, int screen_y,
                                        uint16_t* out_entry);
// Optional game-owned source for regular-BG map entries, native and expanded
// alike. Called with logical screen coordinates (which may fall outside
// 0..239 / 0..159 in the expanded renderer); return non-zero having written a
// screen entry to *out_entry, or zero to leave the hardware fetch in place.
//
// Unlike g_ws_tilemap_provider above, this is consulted for EVERY sample, not
// only those beyond the native area. That is the point: a game that can
// reconstruct its own map answers uniformly, so an off-screen sample is an
// ordinary lookup rather than a special case that has to invent an answer.
// The PPU keeps no game knowledge -- it passes screen coordinates and takes
// an entry back. nullptr (default) = unmodified hardware behaviour.
extern "C" int (*g_ws_field_tilemap_source)(int bg, int screen_x, int screen_y,
                                            uint16_t* out_entry);
// Optional per-invocation hook paired with g_ws_field_tilemap_source. The
// compositor calls it once before each rendered row, so a game-owned source
// can prepare row-specific register state and reuse it for that row's pixel
// samples. The callback receives the logical row, including negative/
// vertical-margin rows in the expanded renderer, the DISPCNT used for that
// row, and the row's IO snapshot (or nullptr when none exists). nullptr
// leaves the source callback unchanged.
extern "C" void (*g_ws_field_tilemap_source_begin)(int screen_y,
                                                     uint16_t dispcnt,
                                                     const uint8_t* io);
// Counters for diagnosing the expanded view, read by the game's
// room-buffer report. [0] wide scanlines rendered, [1] entries supplied by the
// game, [2] objects skipped as parked, [3] margin samples left blank.
extern "C" unsigned long long g_ws_expanded_diag[4];
// See the definition site in gba_ppu.cpp: running session totals of OBJ
// entries whose axes were/weren't both authenticated by a provider. Read by
// the game's tracer as a per-frame delta.
extern "C" unsigned long long g_ws_obj_trusted_total;
extern "C" unsigned long long g_ws_obj_untrusted_total;
// 1 while render_scanline_wide is rendering the first logical scanline
// (logical_y == 0) of a frame, 0 otherwise. Measurement-only gate so a
// per-object tally driven by the OBJ providers (which run once per object
// per scanline) can be counted once per object per frame, matching the
// logical_y == 0 gate g_ws_obj_trusted_total/g_ws_obj_untrusted_total above
// already use. Set and cleared by render_scanline_wide itself, including on
// every early-return path.
extern "C" int g_ws_obj_census_line;
// Optional per-game presentation remap for regular BG samples in the expanded
// renderer. The callback receives the physical output X and may suppress the
// sample (-1), leave the hardware X unchanged (0), or provide an authentic
// hardware X through out_hw_x (1). It is called for margin columns only; the
// native 240 columns and the native 240x160 renderer never call it.
extern "C" int (*g_ws_bg_x_provider)(int bg, int output_x, int screen_y,
                                     int* out_hw_x);
// Bitmask of regular BG layers that may use g_ws_bg_x_provider. Defaults to
// all layers; game adapters can narrow it to avoid per-pixel callback traffic.
extern "C" unsigned g_ws_bg_x_provider_layers;
// Optional per-game sample remap for regular BG layers in the expanded
// renderer, for scenes the game presents at a different scale or offset than
// the guest chose (a fixed battle backdrop zoomed to fill the wider canvas,
// say). The callback receives the physical output column and the logical row
// (negative above the native window, >=160 below it) and may suppress the
// sample (-1), leave it alone (0), or return the hardware pixel to read
// instead through out_hw_x/out_hw_y (1).
//
// A remapped sample is the game's own answer, so the compositor asks the
// window registers about the SOURCE pixel rather than the output pixel, and
// skips the wrapped-margin providers below: the game has already said which
// hardware pixel belongs here. The native 240x160 renderer never calls it.
extern "C" int (*g_ws_bg_sample_provider)(int bg, int output_x, int screen_y,
                                          int* out_hw_x, int* out_hw_y);
// Diagnostic: while non-zero, the next few expanded frames whose mode matches
// write every authentic row's latched display state to logs/battle_rows.csv
// and then stop. It answers one question a per-frame trace cannot: which of
// these registers the game changes WITHIN a frame, and therefore what a
// magnified layer has to follow. Set by the game adapter, never by a raw
// environment variable.
extern "C" int g_ws_row_state_dump_mode;   // -1 off, else the BG mode to catch
extern "C" int g_ws_row_state_dump_frames; // frames still to write
// While non-zero, the expanded renderer does NOT draw the authentic scanlines
// as the emulator produces them. It draws all 160 of them at VBlank instead,
// from the latched per-row state.
//
// Streaming is right for an untransformed view, where output row N shows row
// N and that row's registers are the ones in hand. It cannot work for a
// magnified layer: output row N then shows a DIFFERENT source row, whose
// registers may not have been written yet -- they belong to a scanline the
// emulator has not reached. Drawing at VBlank gives every row access to every
// other row's registers. Set per frame by the game adapter; zero (default)
// keeps the streaming behaviour exactly.
extern "C" int g_ws_defer_native_rows;
// Bitmask of regular BG layers that may use g_ws_bg_sample_provider. Defaults
// to none, so the hook costs nothing until a game adapter opts a layer in.
extern "C" unsigned g_ws_bg_sample_provider_layers;
// Bitmask of layers whose remapped samples skip the window test entirely:
// the game adapter owns where such a layer appears, so a guest window that
// letterboxes it must not also clip the remap. Defaults to none.
extern "C" unsigned g_ws_bg_sample_provider_ignore_window_layers;
// Per-game policy for self-sufficient authored margin providers. Off keeps the
// established fail-closed window/savestate behavior. On lets provider-sourced
// regular BG margins continue independently beside native HUD/dialog windows.
extern "C" int g_ws_authored_margin_layers;
// Legacy Step-C margin flags. They are consulted only when
// g_ws_margin_policy is null; a game-owned callback supersedes stale values
// (including values restored by a savestate load).
extern "C" int g_ws_pillarbox;
extern "C" int g_ws_pillarbox_left;
extern "C" int g_ws_pillarbox_right;
extern "C" int g_ws_pillarbox_top;
extern "C" int g_ws_pillarbox_bottom;
// Generic, game-owned per-frame world-space pixel shift for the expanded
// (wide) renderer only. When nonzero, every regular-BG sample (native columns
// and margins alike) and every OBJ's screen position moves by this amount in
// hardware pixels before any wrap/native-window math, so the whole expanded
// canvas pans as one rigid unit instead of the native window and its margins
// drifting apart. Zero (default) leaves rendering byte-for-byte unchanged.
// The narrow (240x160 / non-wide) renderer never reads these.
extern "C" int g_ws_view_shift_x;
extern "C" int g_ws_view_shift_y;
// Optional per-game interpretation of the 9-bit OBJ X field in expanded-view
// rendering. Hardware-faithful signed decoding remains the default.
extern "C" int (*g_ws_obj_x_provider)(int raw_x, int* out_x);
// Optional per-game interpretation of the 8-bit OBJ Y field in expanded-view
// rendering. Hardware-faithful signed decoding remains the default; an
// installed provider may reinterpret authenticated raw values such as
// 160..199 as positive screen coordinates.
extern "C" int (*g_ws_obj_y_provider)(int raw_y, int* out_y);
// Richer per-game OBJ placement hook for screen-space UI. Called only by the
// expanded renderer and before g_ws_obj_x_provider; receives the OAM index and
// raw attributes so a game can distinguish HUD sprites from world objects.
extern "C" int (*g_ws_obj_attr_x_provider)(int oam_index,
                                            std::uint16_t attr0,
                                            std::uint16_t attr1,
                                            std::uint16_t attr2,
                                            int* out_x);
// Richer per-game OBJ placement hook for the Y axis, mirroring
// g_ws_obj_attr_x_provider exactly. Called only by the expanded renderer and
// before g_ws_obj_y_provider; receives the OAM index and raw attributes so a
// game can disambiguate the raw Y field's dual meaning (genuine widened
// positive Y vs. hardware-standard negative Y) using per-slot knowledge.
extern "C" int (*g_ws_obj_attr_y_provider)(int oam_index,
                                            std::uint16_t attr0,
                                            std::uint16_t attr1,
                                            std::uint16_t attr2,
                                            int* out_y);
// Per-game "this OBJ slot is a parked dummy" hook. A game that hides unused
// sprites by moving them off the visible screen -- rather than clearing their
// enable bit -- makes those slots reappear the moment the view is widened,
// because the place it parks them in is inside the new margins. The expanded
// renderer therefore asks the game, once per OBJ per frame, whether a slot is
// one of those; a slot that says yes is confined to the authentic window and
// so stays invisible exactly as it is on hardware.
//
// Returns non-zero for a parked dummy. Null (the default) means no slot is
// parked, which is the correct answer for a game that disables its unused
// sprites properly.
extern "C" int (*g_ws_obj_park_provider)(int oam_index,
                                          std::uint16_t attr0,
                                          std::uint16_t attr1,
                                          std::uint16_t attr2);
// Per-game full tile number of an OBJ slot, for a game that gives sprites a
// second 32 KB page (GbaBus::set_obj_extra): the slot's 10-bit tile number
// plus 0x400 when its artwork is in that page. Returns -1 when it does not
// know, and the slot keeps its own 10 bits.
extern "C" int (*g_ws_obj_tile_provider)(int oam_index,
                                          std::uint16_t attr0,
                                          std::uint16_t attr1,
                                          std::uint16_t attr2);
// The tile number every renderer draws an OBJ slot from (0..0x7FF).
inline std::uint32_t ws_obj_tile(int oam_index, std::uint16_t attr0,
                                 std::uint16_t attr1, std::uint16_t attr2) {
    const int full = g_ws_obj_tile_provider
        ? g_ws_obj_tile_provider(oam_index, attr0, attr1, attr2) : -1;
    return full >= 0 ? static_cast<std::uint32_t>(full) & 0x7FFu
                     : attr2 & 0x3FFu;
}

// Live BG-layer visibility toggle, driven by the in-game F1 menu
// (Video > Layers). Purely presentational: forces a
// regular/affine BG layer fully transparent without touching guest memory
// or DISPCNT. false (default) = layer renders normally. Session-only, never
// persisted or serialized into a save state.
extern "C" bool g_hide_bg0;
extern "C" bool g_hide_bg1;
extern "C" bool g_hide_bg2;
extern "C" bool g_hide_bg3;

// The same for sprites (OBJ), which DISPCNT enables at bit 12 alongside the
// BG layers at bits 8..11. Golden Sun draws its menu portraits and item icons
// as sprites, so suppressing BG0 alone leaves them floating over the field;
// this completes the picture. Identical contract: presentational only, never
// persisted, guest memory and DISPCNT untouched.
extern "C" bool g_hide_obj;

// Selective sprite suppression by OBJ priority (attr2 bits 10..11), a bit per
// priority: bit 0 hides priority-0 sprites, and so on. Measured in The Lost
// Age: menu portraits and icons, and the battle cursor, are priority 0, while
// the player, NPCs and battlers are priority 2 -- so priority separates the
// interface from the world. 0 (default) suppresses nothing. Independent of
// g_hide_obj, which hides every sprite regardless.
extern "C" unsigned g_hide_obj_prio;

// Did the environment ask for suppression at startup? True whenever any of
// GBARECOMP_HIDE_BG, GBARECOMP_HIDE_OBJ or GBARECOMP_HIDE_OBJ_PRIO was set to
// a non-empty value, *whatever* it asked for. Two callers need exactly that
// question, and neither can ask "is anything hidden right now" instead:
//
//   - the F1 Layers page shows its controls frozen, so a scripted measurement
//     run keeps the configuration it was given no matter what the menu last
//     said. The environment is the override.
//   - hide_suppression_requested() below. GBARECOMP_HIDE_BG=off is the
//     documented measurement baseline: it names no layer, so it hides
//     nothing, but it must still force a live render or the baseline compares
//     a cached frame against live renders and silently invalidates the whole
//     comparison (thor/notes/2026-11-27-layer-registers.md).
//
// Read once, on the first call.
bool hide_suppression_env_set();

// Is anything being suppressed, or was the environment asked at startup?
//
// runtime.cpp's present_first() consults this every frame. The latched
// framebuffer was composed before the request -- and a savestate restores a
// latch from the moment it was saved -- so serving it would show layers the
// caller asked to hide, and a static scene never refreshes the latch, so it
// is not a transient. This was once a read-the-environment-once check; the
// Layers page can turn suppression on mid-session, which such a check cannot
// see, so it asks the live flags as well.
// GoldenSunRecomp edit (Thor): suppression that belongs to the BOTTOM PANEL,
// not to the player. Bit n of g_panel_hide_bg hides BG n and bit n of
// g_panel_hide_obj_prio hides OBJ priority n, OR'd with the F1 Layers flags
// above wherever those are consulted. Kept apart so the panel never writes
// the player's switches and the Layers page never shows the panel's: the
// game's panel code (shared_game/pregame_panel.h) sets these once per
// presented frame, only while the same elements are being shown on the
// bottom screen, and clears them the moment it is not.
extern "C" unsigned g_panel_hide_bg;
extern "C" unsigned g_panel_hide_obj_prio;
// And bit n of g_panel_hide_bg_prio0 hides BG n only on the rows where its
// BGnCNT gives it priority 0, read per row. For battle, whose BG1 is the
// command icons on the rows it sets to priority 0 and the arena or a spell
// effect on rows at priority 1-3 (thor/notes/2026-12-08-battle-bottom.md).
extern "C" unsigned g_panel_hide_bg_prio0;
// ... and only from this row down: the battle's icon band (rows 136-159).
// Above it a priority-0 BG1 is the boss entry's letterbox wipe, not
// interface (thor/notes/2026-12-18-battle-states.md §7).
inline constexpr unsigned kPanelHideBgPrio0FirstRow = 136;
// Thor fork (2026-12-28): nonzero, g_panel_hide_bg and g_panel_hide_obj_prio
// apply only from this row down. A layer is hidden on the rows from it; a
// sprite only when some part of it reaches it (a sprite wholly above stays,
// whole). A shop's or an inn's keeper, portrait and line in rows 0-39, stays
// on the top screen while the rest of the game's windows go below
// (thor/notes/2026-12-28-shop-compare.md).
extern "C" unsigned g_panel_hide_first_row;
// ... and, nonzero, only above this row (exclusive): a band, first..last-1.
// A sprite is hidden when some part of it is in the band; one wholly above
// or below stays, whole. A question on the field: its Yes/No at the top or
// the bottom goes below, the speaker's text on the other side stays
// (thor/notes/2026-12-28-field-yesno.md). Either one nonzero turns the band on.
extern "C" unsigned g_panel_hide_last_row;
// Sprites the panel keeps on the top screen although their priority is
// hidden: up to kPanelKeepObjMax entries, each (OAM index << 16) | tile
// number, matched against the frame being drawn (so an index that now holds
// another sprite is not kept). Battle's target pointer, which points at a
// battler (thor/notes/2026-12-08-battle-bottom.md). The bottom panel's
// mirror is not affected. Eight: a range target's centre pointer and its
// side pointers (thor/notes/2026-12-10-range-pointers.md).
inline constexpr unsigned kPanelKeepObjMax = 8;
extern "C" unsigned g_panel_keep_obj_n;
extern "C" uint32_t g_panel_keep_obj[kPanelKeepObjMax];

// GoldenSunRecomp edit (Thor): held sprites, the panel's other tool. While
// g_panel_hold_objects is set, the console compositor draws sprites from the
// copy hold_objects_capture() took -- OAM, the sprite tiles (VRAM 0x10000+)
// and the sprite palette -- and everything else live. For a screen the game
// builds over the field by taking the field's sprites away (its full-screen
// menus drop the hero from OAM and reuse his tiles) while the panel sends
// that screen below: the top keeps the field as it was, hero included. Set
// once per present by the game's panel code, like g_panel_hide_*, and only
// together with them (the card stands down then, so this compositor is the
// one drawing). The bottom panel's mirror never sees the copy.
extern "C" bool g_panel_hold_objects;
void hold_objects_capture(const uint8_t* vram, const uint8_t* oam, const uint8_t* pal);
//
// Held backgrounds, the same idea for the background layers: while
// g_panel_hold_bg is set (only ever with g_panel_hold_objects), every layer
// reads its tiles, maps and palette from the held copy too, on each row
// whose video mode and BGnCNT equal the ones the copy was taken with (any
// other row draws live). The game's full-screen menus can write their
// graphics over tiles a field layer shows (The Broken Seal's town: BG3
// shares tile block 0 with the menu's BG0), on the very frame they drop the
// field's sprites, before anything can see it. So the copy trails the game:
// each present commits the frame staged on the previous one
// (hold_backgrounds_commit) and stages its own
// (GbaPpu::stage_latched_backgrounds); once the loss is seen the panel stops
// doing both, and what it holds is two frames older than the loss.
extern "C" bool g_panel_hold_bg;
bool hold_backgrounds_commit();   // false with nothing staged; empties the stage
// The field, two frames deep (sprites, backgrounds, palette, registers),
// kept while it is up, for a full-screen screen an event opens with no
// menu before it to trail behind (The Broken Seal's Djinn tutorial): its
// first frame already has the field's tiles overwritten. field_copy_push adds a
// frame (GbaPpu::push_latched_field_copy); field_copy_hold_older puts the
// older of the two into the held copy (false unless both are there).
void field_copy_clear();
bool field_copy_hold_older();

inline bool hide_suppression_requested() {
    return g_hide_bg0 || g_hide_bg1 || g_hide_bg2 || g_hide_bg3 ||
           g_hide_obj || g_hide_obj_prio != 0u || g_panel_hide_bg != 0u ||
           g_panel_hide_obj_prio != 0u || g_panel_hide_bg_prio0 != 0u ||
           hide_suppression_env_set();
}

}  // namespace gba
