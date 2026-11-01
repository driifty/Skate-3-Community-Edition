#pragma once
#include <cstdint>
#include <optional>
#include <utility>

// Internal render resolution policy, kept separate from the window/output size.
//
// - parity_720p: every pass renders 720 lines. On a 16:9 output that is exactly
//   1280x720, the native output resolution targeted for pixel comparison.
//   Showing it in a larger window is a presentation-only scale; captures are
//   always the unscaled internal image.
// - match_output: every pass renders at the output (swapchain) size. This is
//   the high-resolution path: geometry, shading and every render target are
//   produced at that size, NOT a 720p image upscaled. By definition it is not
//   pixel-comparable to the original.
// - fixed: every pass renders at an explicit size (e.g. 2560x1440 supersampled
//   into a smaller window); presentation scales to fit.
//
// Aspect (widescreen fix, parity_720p and match_output): follow_output (default)
// gives the internal image the output's aspect, so a 21:9, 32:9, 16:10 or 4:3
// output is filled: parity_720p keeps the 720 lines and widens or narrows the
// width (2560x1080 -> 1706x720, 1024x768 -> 960x720). It extends TU3's own
// non-widescreen mode (XBox2GraphicsMan::Init 8280A200: 960x720, the same 720
// lines): everything keeps the 720-line scale, so the scene keeps its vertical
// FOV (Hor+; 4:3 crops the sides as TU3 does) and the UI stage keeps its scale,
// centred (frame_x_scale), with edge-anchored items moved by the game's own
// Screen_EdgeOffset (assets/apt_renderer.hpp set_apt_screen). pillarbox is the
// old behaviour: a 16:9 image with bars (--aspect pillarbox). An output within
// two pixels of 16:9 keeps exactly 1280x720.
//
// Rule for all current and future passes: any value that depends on pixel size
// (texel offsets, blur radii, half-res buffer sizes, half-pixel conventions)
// derives from the internal extent, never from a hard-coded 1280x720; values
// authored for the 16:9 frame keep the 720-line scale (frame_x_scale).
namespace skate3::render {

struct Extent { std::uint32_t width{}, height{}; };

struct RenderResolution {
    enum class Mode : std::uint8_t { parity_720p, match_output, fixed };
    enum class Aspect : std::uint8_t { follow_output, pillarbox };
    Mode mode = Mode::parity_720p;
    Extent fixed_extent{1280, 720}; // used by Mode::fixed
    Aspect aspect = Aspect::follow_output;
};

inline constexpr Extent parity_extent{1280, 720};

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
