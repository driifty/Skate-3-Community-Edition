#include "skate3/render/render_resolution.hpp"
#include <algorithm>

namespace skate3::render {

namespace {
// `lines` rows at the output's aspect, the width rounded to an even number so the
// centred 16:9 frame sits on whole pixels; within two pixels of the 16:9 width
// (the even rounding of a near-16:9 window) it stays exactly `lines`, so 16:9
// outputs keep the parity image.
Extent follow_aspect(Extent lines, Extent output) {
    const std::uint64_t num = std::uint64_t{lines.height} * output.width + output.height; // round(h * aspect / 2) * 2
    const auto width = static_cast<std::uint32_t>(std::max<std::uint64_t>(1, num / (std::uint64_t{output.height} * 2)) * 2);
    if (width + 2 >= lines.width && width <= lines.width + 2) return lines;
    return {width, lines.height};
}
} // namespace

Extent internal_extent(const RenderResolution& r, Extent output) {
    if (output.width == 0 || output.height == 0) return {};
    const bool pillarbox = r.aspect == RenderResolution::Aspect::pillarbox;
    switch (r.mode) {
    case RenderResolution::Mode::parity_720p: return pillarbox ? parity_extent : follow_aspect(parity_extent, output);
    case RenderResolution::Mode::match_output:
        if (pillarbox) { const Rect f = fit_preserving_aspect(parity_extent, output); return {f.width, f.height}; }
        return output;
    case RenderResolution::Mode::fixed: return r.fixed_extent;
    }
    return parity_extent;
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
    case RenderResolution::Mode::parity_720p: return "parity-720p";
    case RenderResolution::Mode::match_output: return "native-output";
    case RenderResolution::Mode::fixed: return "fixed";
    }
    return "?";
}

} // namespace skate3::render
