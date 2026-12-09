#pragma once
#include <cstdint>
#include <optional>
#include <utility>

// Internal render resolution policy, kept separate from the window/output size.
//
// - match_output (default): every pass renders at the output (swapchain) size:
//   geometry, shading and every render target are produced at that size, not an
//   upscaled image. A 1280x720 window gives TU3's own 1280x720 image (pixel
//   comparisons: --window-size 1280,720). The 720-line parity mode (and its F2
//   toggle) was removed on 2026-11-08: the game always renders native.
// - fixed: every pass renders at an explicit size (e.g. 2560x1440 supersampled
//   into a smaller window); presentation scales to fit.
//
// Aspect (widescreen fix): follow_output (default) renders the whole output, so a
// 21:9, 32:9, 16:10 or 4:3 output is filled. It extends TU3's own non-widescreen
// mode (XBox2GraphicsMan::Init 8280A200: 960x720): the scene keeps its vertical
// FOV (Hor+; 4:3 crops the sides as TU3 does) and the UI stage keeps its 720-line
// scale, centred (frame_x_scale), with edge-anchored items moved by the game's own
// Screen_EdgeOffset (assets/apt_renderer.hpp set_apt_screen). pillarbox is the old
// behaviour: the largest 16:9 image that fits, with bars (--aspect pillarbox).
//
// Rule for all current and future passes: any value that depends on pixel size
// (texel offsets, blur radii, half-res buffer sizes, half-pixel conventions)
// derives from the internal extent, never from a hard-coded 1280x720; values
// authored for the 16:9 frame keep the 720-line scale (frame_x_scale).
namespace skate3::render {

struct Extent { std::uint32_t width{}, height{}; };

struct RenderResolution {
    enum class Mode : std::uint8_t { match_output, fixed };
    enum class Aspect : std::uint8_t { follow_output, pillarbox };
    Mode mode = Mode::match_output;
    Extent fixed_extent{1280, 720}; // used by Mode::fixed
    Aspect aspect = Aspect::follow_output;
    // ==== resolution ==== HOST (Video Settings > Resolution Scale): the size above times this (0.5..2), rounded to even sizes,
    // 64..16384. 1 = as before.
    float scale = 1.f;
    // ==== resolution ==== HOST: with an internal size other than the window's, the UI (HUD, menus) is drawn over the scaled
    // picture at the window's own size (sharp at any scale) instead of into the internal image. Off (the demo render, tests): as before.
    bool ui_at_output = false;
};

inline constexpr Extent parity_extent{1280, 720}; // TU3's 16:9 frame (the UI stage and pillarbox shape)

// Internal extent for a given output size. Zero output gives zero (paused).
Extent internal_extent(const RenderResolution&, Extent output);

// Destination rectangle inside the output that shows the internal image with
// its aspect ratio preserved and centred (letterbox/pillarbox bars elsewhere).
// Bars narrower than one source pixel are not drawn: the image fills the output.
struct Rect { std::int32_t x{}, y{}; std::uint32_t width{}, height{}; };
Rect fit_preserving_aspect(Extent source, Extent output);

// The 16:9 frame at the image's full height, centred (TU3's layout off 16:9: its
// 4:3 mode shows UI stage x 160..1120, AptRenderingIntegration 825D3D00), as a
// clip-space x scale: 16h / 9w, < 1 on wider images (room at the sides), > 1 on
// narrower ones (the sides are cropped), exactly 1 for a 16:9 image.
inline float frame_x_scale(Extent internal) {
    const std::uint64_t w9 = std::uint64_t{internal.width} * 9, h16 = std::uint64_t{internal.height} * 16;
    return w9 && h16 && w9 != h16 ? static_cast<float>(h16) / static_cast<float>(w9) : 1.f;
}

// A whole 16:9 picture fitted inside an image of any aspect (TU3 letterboxes 16:9
// video to 960x540 in 4:3, 8263C498), as clip-space scales about the centre:
// x_scale < 1 on wider images, y_scale < 1 on narrower ones, both 1 at 16:9.
struct ReferenceFrame { float x_scale = 1.f, y_scale = 1.f; };
inline ReferenceFrame reference_frame(Extent internal) { // inline: the assets library uses it without linking the renderer
    ReferenceFrame f;
    const std::uint64_t w9 = std::uint64_t{internal.width} * 9, h16 = std::uint64_t{internal.height} * 16;
    if (!w9 || !h16) return f;
    if (w9 > h16) f.x_scale = static_cast<float>(h16) / static_cast<float>(w9);
    else if (w9 < h16) f.y_scale = static_cast<float>(w9) / static_cast<float>(h16);
    return f;
}

// Maps an output-space pixel (e.g. a mouse click) to internal render pixels,
// or nullopt when it falls on a bar outside the presented rectangle.
std::optional<std::pair<float, float>> output_to_internal(float x, float y, Rect presented, Extent internal);

const char* mode_name(RenderResolution::Mode);

} // namespace skate3::render
