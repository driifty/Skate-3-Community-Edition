#include "skate3/render/render_resolution.hpp"
#include <algorithm>
#include <cmath>

namespace skate3::render {

namespace {
Extent unscaled_extent(const RenderResolution& r, Extent output) {
    switch (r.mode) {
    case RenderResolution::Mode::match_output:
        if (r.aspect == RenderResolution::Aspect::pillarbox) { const Rect f = fit_preserving_aspect(parity_extent, output); return {f.width, f.height}; }
        return output;
    case RenderResolution::Mode::fixed: return r.fixed_extent;
    }
    return output;
}
// ==== resolution ==== a side times the scale, to an even size (the video encoder's and the half-size targets' rule), 64..16384
std::uint32_t scaled_side(std::uint32_t side, float scale) {
    const double v = std::round(static_cast<double>(side) * static_cast<double>(scale) * 0.5) * 2.0;
    return static_cast<std::uint32_t>(std::clamp(v, 64.0, 16384.0));
}
} // namespace

Extent internal_extent(const RenderResolution& r, Extent output) {
    if (output.width == 0 || output.height == 0) return {};
    const Extent base = unscaled_extent(r, output);
    if (!(r.scale > 0.f) || r.scale == 1.f || !base.width || !base.height) return base;
    const float scale = std::clamp(r.scale, 0.25f, 4.f);
    return {scaled_side(base.width, scale), scaled_side(base.height, scale)};
}

Rect fit_preserving_aspect(Extent source, Extent output) {
    if (!source.width || !source.height || !output.width || !output.height) return {};
    // Integer cross-multiplication keeps the result exact for equal aspect ratios.
    const std::uint64_t sw = source.width, sh = source.height, ow = output.width, oh = output.height;
    std::uint32_t w = output.width, h = output.height;
    if (ow * sh > oh * sw) { // pillarbox, unless the bars are narrower than one source pixel (oh / sh)
        w = static_cast<std::uint32_t>(std::max<std::uint64_t>(1, oh * sw / sh));
        if ((ow - w) * sh <= oh) w = output.width;
    } else {                 // letterbox, same rule (ow / sw)
        h = static_cast<std::uint32_t>(std::max<std::uint64_t>(1, ow * sh / sw));
        if ((oh - h) * sw <= ow) h = output.height;
    }
    return {static_cast<std::int32_t>((output.width - w) / 2), static_cast<std::int32_t>((output.height - h) / 2), w, h};
}

std::optional<std::pair<float, float>> output_to_internal(float x, float y, Rect presented, Extent internal) {
    const float px = x - static_cast<float>(presented.x), py = y - static_cast<float>(presented.y);
    if (px < 0.f || py < 0.f || px >= static_cast<float>(presented.width) || py >= static_cast<float>(presented.height))
        return std::nullopt;
    return std::pair{px * static_cast<float>(internal.width) / static_cast<float>(presented.width),
                     py * static_cast<float>(internal.height) / static_cast<float>(presented.height)};
}

const char* mode_name(RenderResolution::Mode m) {
    switch (m) {
    case RenderResolution::Mode::match_output: return "native-output";
    case RenderResolution::Mode::fixed: return "fixed";
    }
    return "?";
}

} // namespace skate3::render
