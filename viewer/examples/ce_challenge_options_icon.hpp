#pragma once

// ==== online ==== HOST: the Challenge Options crossbar row's icon (user, 2026-11-30: "challenge options needs a new icon (make
// yourself)"; the row had borrowed Quit Session's). The same kind of tile as the Mods row's (ce_mods_icon.hpp): the neighbouring
// icons' dark rounded footprint with the symbol cut out, so the row's own themed accent and glow (the Game Settings label it sits
// on, as the Mods row) show through the symbol. The symbol: a chequered flag on a pole (the challenge) over a cog (its options).

#include "ce_mods_icon.hpp"

#include "skate3/assets/skate_map.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace skate3::viewer::host::ce_challenge_options_icon {

inline constexpr std::uint32_t size = ce_mods_icon::size;

// Whether the point (u, v), 0..1 from the tile's top left, is part of the symbol.
inline bool in_symbol(float u, float v) {
    if (u >= 0.255f && u < 0.300f && v >= 0.170f && v < 0.830f) return true; // the pole
    if (u >= 0.300f && u < 0.720f && v >= 0.200f && v < 0.520f) {             // the flag: 4 x 3 squares, every other one
        const int column = static_cast<int>((u - 0.300f) / 0.105f), row = static_cast<int>((v - 0.200f) / (0.320f / 3.f));
        return (column + row) % 2 == 0;
    }
    constexpr float cx = 0.660f, cy = 0.710f; // the cog: a ring with eight teeth
    const float dx = u - cx, dy = v - cy, r = std::hypot(dx, dy);
    if (r > 0.050f && r < 0.115f) return true;
    if (r >= 0.100f && r < 0.160f)
        for (int k = 0; k < 8; ++k) {
            const float angle = static_cast<float>(k) * 0.78539816f;
            const float along = dx * std::cos(angle) + dy * std::sin(angle), across = -dx * std::sin(angle) + dy * std::cos(angle);
            if (along > 0.f && std::abs(across) < 0.028f) return true;
        }
    return false;
}

// The symbol's coverage of a pixel, 0..1 (4 x 4 samples).
inline float symbol_cover(std::uint32_t x, std::uint32_t y) {
    constexpr int samples = 4;
    int hit = 0;
    for (int sy = 0; sy < samples; ++sy)
        for (int sx = 0; sx < samples; ++sx)
            if (in_symbol((static_cast<float>(x) + (static_cast<float>(sx) + 0.5f) / samples) / size,
                          (static_cast<float>(y) + (static_cast<float>(sy) + 0.5f) / samples) / size))
                ++hit;
    return static_cast<float>(hit) / (samples * samples);
}

inline assets::SkateTexture make_texture() {
    assets::SkateTexture icon{"ce:challenge-options-icon", size, size};
    icon.rgba.resize(size * size * 4);
    for (std::uint32_t y = 0; y < size; ++y)
        for (std::uint32_t x = 0; x < size; ++x) {
            const float tile = ce_mods_icon::tile_cover(x, y, 0.418f, 0.028f);
            const auto out = (y * size + x) * 4;
            icon.rgba[out] = 28;
            icon.rgba[out + 1] = 44;
            icon.rgba[out + 2] = 53;
            icon.rgba[out + 3] = static_cast<std::uint8_t>(std::lround(255.f * tile * (1.f - symbol_cover(x, y))));
        }
    return icon;
}

} // namespace skate3::viewer::host::ce_challenge_options_icon
