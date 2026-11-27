#pragma once

#include "skate3/assets/skate_map.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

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

// The emblem's coverage per pixel, 0..16 (4 x 4 samples), inset by `mark_inset` of the size on each side.
inline std::vector<std::uint8_t> emblem_coverage(float mark_inset) {
    constexpr int samples = 4;
    constexpr int sample_width = size * samples;
    const float mark_scale = (1.f - 2.f * mark_inset) / 729.f;
    std::vector<std::uint8_t> coverage(size * size, 0);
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
        for (std::uint32_t x = 0; x < size; ++x) coverage[y * size + x] = static_cast<std::uint8_t>(std::min(cutout[x], 16));
    }
    return coverage;
}

// The rounded tile: 1 inside, 0 outside, antialiased over a pixel.
inline float tile_cover(std::uint32_t x, std::uint32_t y, float tile_half_width, float corner_radius) {
    const float u = (x + 0.5f) / size;
    const float v = (y + 0.5f) / size;
    const float dx = std::abs(u - 0.5f) - tile_half_width + corner_radius;
    const float dy = std::abs(v - 0.5f) - tile_half_width + corner_radius;
    const float edge = std::hypot(std::max(dx, 0.f), std::max(dy, 0.f)) + std::min(std::max(dx, dy), 0.f) - corner_radius;
    return std::clamp(0.5f - edge * size, 0.f, 1.f);
}

inline assets::SkateTexture make_texture() {
    const auto cutout = emblem_coverage(0.145f);
    assets::SkateTexture icon{"ce:mods-icon", size, size};
    icon.rgba.resize(size * size * 4);
    for (std::uint32_t y = 0; y < size; ++y)
        for (std::uint32_t x = 0; x < size; ++x) {
            // The underlying APT artwork supplies the accent and glow through
            // the emblem. Limit the outer tile to the neighboring icons' footprint.
            const float tile = tile_cover(x, y, 0.418f, 0.028f);
            const auto out = (y * size + x) * 4;
            icon.rgba[out] = 28;
            icon.rgba[out + 1] = 44;
            icon.rgba[out + 2] = 53;
            icon.rgba[out + 3] = static_cast<std::uint8_t>(std::lround(255.f * tile * (1.f - cutout[y * size + x] / 16.f)));
        }
    return icon;
}

// ==== Custom Cosmetics ==== the S3CE badge an Edit Skater tile of a custom item shows where a DLC item's tile shows the DLC icon
// (CreateSkaterScreen::custom_item_icon). User, 2026-11-27: "make it so its just the blue thing, so it sits like how the dlc icon
// sits, no border": the emblem alone in the light blue of Edit Skater's own tile glyphs (createskater.rx2's tick / lock / DLC
// plug), with their soft glow round it, on a transparent square.
inline assets::SkateTexture make_badge_texture() {
    const auto mark = emblem_coverage(0.06f);
    std::vector<float> glow(size * size, 0.f); // the coverage blurred (two box passes, radius 4) for the halo
    {
        std::vector<float> a(size * size), b(size * size);
        for (std::uint32_t i = 0; i < size * size; ++i) a[i] = mark[i] / 16.f;
        constexpr int r = 4;
        for (int pass = 0; pass < 2; ++pass) {
            for (int y = 0; y < int(size); ++y)
                for (int x = 0; x < int(size); ++x) {
                    float s = 0.f;
                    for (int k = -r; k <= r; ++k) s += a[std::size_t(y) * size + std::size_t(std::clamp(x + k, 0, int(size) - 1))];
                    b[std::size_t(y) * size + std::size_t(x)] = s / (2 * r + 1);
                }
            for (int y = 0; y < int(size); ++y)
                for (int x = 0; x < int(size); ++x) {
                    float s = 0.f;
                    for (int k = -r; k <= r; ++k) s += b[std::size_t(std::clamp(y + k, 0, int(size) - 1)) * size + std::size_t(x)];
                    a[std::size_t(y) * size + std::size_t(x)] = s / (2 * r + 1);
                }
        }
        glow = std::move(a);
    }
    assets::SkateTexture icon{"ce:custom-item-icon", size, size};
    icon.rgba.resize(size * size * 4);
    constexpr float fill[3]{165.f, 220.f, 255.f}, halo[3]{70.f, 160.f, 255.f};
    for (std::uint32_t i = 0; i < size * size; ++i) {
        const float m = mark[i] / 16.f, g = std::clamp(glow[i] * 0.55f, 0.f, 1.f);
        const float a = m + g * (1.f - m);
        for (int k = 0; k < 3; ++k)
            icon.rgba[i * 4 + k] = static_cast<std::uint8_t>(std::lround(a > 0.f ? (fill[k] * m + halo[k] * g * (1.f - m)) / a : 0.f));
        icon.rgba[i * 4 + 3] = static_cast<std::uint8_t>(std::lround(255.f * a));
    }
    return icon;
}

} // namespace skate3::viewer::host::ce_mods_icon
