#pragma once

#include "skate3/assets/skate_map.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>

namespace skate3::viewer::host::ce_mods_icon {

inline constexpr std::uint32_t size = 128;

namespace artwork {
struct Point { int x, y; };

// PROVISIONAL CE presentation. Outlines traced from the supplied emblem in its
// own 730 by 730 coordinate space. The source wordmark is outside these contours.
inline constexpr Point upper_left[]{
    {6, 1}, {0, 10}, {2, 282}, {5, 285}, {12, 282}, {41, 251},
    {54, 252}, {197, 389}, {199, 399}, {183, 426}, {179, 450}, {185, 477},
    {201, 503}, {226, 525}, {254, 538}, {284, 541}, {306, 534}, {327, 511},
    {330, 501}, {328, 474}, {310, 434}, {253, 341}, {220, 277}, {203, 223},
    {201, 175}, {209, 132}, {233, 86}, {278, 37}, {314, 10}, {317, 3},
    {310, 0},
};
inline constexpr Point upper_right[]{
    {545, 3}, {549, 10}, {592, 36}, {637, 72}, {686, 122}, {722, 169},
    {727, 167}, {729, 10}, {723, 1}, {552, 0},
};
inline constexpr Point lower_right[]{
    {435, 187}, {423, 199}, {418, 211}, {419, 239}, {443, 291}, {497, 380},
    {526, 437}, {543, 490}, {548, 540}, {539, 590}, {513, 640}, {480, 677},
    {424, 724}, {434, 728}, {722, 726}, {728, 716}, {726, 407}, {719, 407},
    {681, 450}, {666, 446}, {529, 314}, {528, 304}, {542, 278}, {544, 256},
    {540, 240}, {525, 215}, {506, 197}, {476, 182}, {454, 180},
};
inline constexpr Point lower_left[]{
    {2, 562}, {0, 718}, {5, 727}, {167, 729}, {187, 725}, {183, 718},
    {149, 699}, {102, 664}, {43, 606}, {7, 561},
};
inline constexpr std::array<std::span<const Point>, 4> contours{upper_left, upper_right, lower_right, lower_left};
} // namespace artwork

inline assets::SkateTexture make_texture() {
    constexpr int samples = 4;
    constexpr int sample_width = size * samples;
    constexpr float mark_inset = 0.145f;
    constexpr float mark_scale = (1.f - 2.f * mark_inset) / 729.f;
    constexpr float tile_half_width = 0.418f;
    constexpr float corner_radius = 0.028f;
    assets::SkateTexture icon{"ce:mods-icon", size, size};
    icon.rgba.resize(size * size * 4);

    for (std::uint32_t y = 0; y < size; ++y) {
        std::array<int, size> cutout{};
        for (int sub_y = 0; sub_y < samples; ++sub_y) {
            const float v = (y * samples + sub_y + 0.5f) / sample_width;
            const float line = (v - mark_inset) / mark_scale;
            for (const auto contour : artwork::contours) {
                std::array<float, std::size(artwork::lower_right) + std::size(artwork::upper_left)> intersections{};
                std::size_t count = 0;
                for (std::size_t i = 0, previous = contour.size() - 1; i < contour.size(); previous = i++) {
                    const auto a = contour[previous];
                    const auto b = contour[i];
                    if ((a.y > line) == (b.y > line)) continue;
                    intersections[count++] = a.x + (line - a.y) * (b.x - a.x) / (b.y - a.y);
                }
                std::sort(intersections.begin(), intersections.begin() + count);
                for (std::size_t i = 0; i + 1 < count; i += 2) {
                    const auto sample_at = [=](float x) {
                        return std::clamp(static_cast<int>(std::ceil((mark_inset + x * mark_scale) * sample_width - 0.5f)),
                                          0, sample_width);
                    };
                    const int end = sample_at(intersections[i + 1]);
                    for (int sx = sample_at(intersections[i]); sx < end; ++sx) ++cutout[sx / samples];
                }
            }
        }
        for (std::uint32_t x = 0; x < size; ++x) {
            // The underlying APT artwork supplies the accent and glow through
            // the emblem. Limit the outer tile to the neighboring icons' footprint.
            const float u = (x + 0.5f) / size;
            const float v = (y + 0.5f) / size;
            const float dx = std::abs(u - 0.5f) - tile_half_width + corner_radius;
            const float dy = std::abs(v - 0.5f) - tile_half_width + corner_radius;
            const float edge = std::hypot(std::max(dx, 0.f), std::max(dy, 0.f))
                + std::min(std::max(dx, dy), 0.f) - corner_radius;
            const float tile = std::clamp(0.5f - edge * size, 0.f, 1.f);
            const auto out = (y * size + x) * 4;
            icon.rgba[out] = 28;
            icon.rgba[out + 1] = 44;
            icon.rgba[out + 2] = 53;
            icon.rgba[out + 3] = static_cast<std::uint8_t>(std::lround(255.f * tile * (1.f - cutout[x] / 16.f)));
        }
    }
    return icon;
}

} // namespace skate3::viewer::host::ce_mods_icon
