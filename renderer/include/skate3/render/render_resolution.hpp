#pragma once
#include <cstdint>
#include <optional>
#include <utility>

// Internal render resolution policy, kept separate from the window/output size.
//
// - parity_720p: every pass renders at 1280x720, the native output resolution
//   targeted for pixel comparison. Showing it in a larger window is a
//   presentation-only scale; captures are always the unscaled 1280x720 image.
// - match_output: every pass renders at the output (swapchain) size. This is
//   the high-resolution path: geometry, shading and every render target are
//   produced at that size, NOT a 720p image upscaled. By definition it is not
//   pixel-comparable to the original.
// - fixed: every pass renders at an explicit size (e.g. 2560x1440 supersampled
//   into a smaller window); presentation scales to fit.
//
// Rule for all current and future passes: any value that depends on pixel size
// (texel offsets, blur radii, half-res buffer sizes, half-pixel conventions)
// derives from the internal extent, never from a hard-coded 1280x720.
namespace skate3::render {

struct Extent { std::uint32_t width{}, height{}; };

struct RenderResolution {
    enum class Mode : std::uint8_t { parity_720p, match_output, fixed };
    Mode mode = Mode::parity_720p;
    Extent fixed_extent{1280, 720}; // used by Mode::fixed
};

inline constexpr Extent parity_extent{1280, 720};

// Internal extent for a given output size. Zero output gives zero (paused).
Extent internal_extent(const RenderResolution&, Extent output);

// Destination rectangle inside the output that shows the internal image with
// its aspect ratio preserved and centred (letterbox/pillarbox bars elsewhere).
struct Rect { std::int32_t x{}, y{}; std::uint32_t width{}, height{}; };
Rect fit_preserving_aspect(Extent source, Extent output);

// Maps an output-space pixel (e.g. a mouse click) to internal render pixels,
// or nullopt when it falls on a bar outside the presented rectangle.
std::optional<std::pair<float, float>> output_to_internal(float x, float y, Rect presented, Extent internal);

const char* mode_name(RenderResolution::Mode);

} // namespace skate3::render
