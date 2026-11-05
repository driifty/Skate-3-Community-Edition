#pragma once

#include "skate3/assets/big_archive.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <optional>
#include <stdexcept>
#include <vector>

namespace skate3::viewer {

using IndicatorCubic = std::array<std::array<float, 4>, 4>;

// The EB0021 spline with `guid` in one RW4 buffer (an .rx2 model or a challenge arena .xsf).
// `world_space`: a challenge-arena grind highlight (flag bit 1, coefficients in world space), else the authored
// indicator shape (flag bit 0, local to its locator).
inline std::optional<std::vector<IndicatorCubic>> find_indicator_spline(
    const std::vector<std::uint8_t>& bytes, std::uint64_t guid, bool world_space = false) {
    const auto word = [&](std::size_t offset) {
        if (offset > bytes.size() || bytes.size() - offset < 4)
            throw std::runtime_error("indicator spline: truncated RX2");
        return (std::uint32_t{bytes[offset]} << 24) | (std::uint32_t{bytes[offset+1]} << 16) |
               (std::uint32_t{bytes[offset+2]} << 8) | bytes[offset+3];
    };
    const std::size_t directory = word(0x30);
    const std::size_t records = word(0x20);
    if (directory > bytes.size() || records > (bytes.size() - directory) / 24)
        throw std::runtime_error("indicator spline: invalid RW4 directory");
    for (std::size_t i = 0; i < records; ++i) {
        const auto record = directory + i * 24;
        if (word(record + 20) != 0x00EB0021) continue;
        const std::size_t base = word(record);
        const std::size_t size = word(record + 8);
        if (base > bytes.size() || size > bytes.size() - base || size < 16)
            throw std::runtime_error("indicator spline: invalid RW4 record");
        const std::size_t headers = word(base + 8);
        const std::size_t count = word(base);
        if (headers > size || count > (size - headers) / 64)
            throw std::runtime_error("indicator spline: invalid header table");
        for (std::size_t j = 0; j < count; ++j) {
            const auto header = base + headers + j * 64;
            const auto id = (std::uint64_t{word(header + 8)} << 32) | word(header + 12);
            if (id != guid) continue;
            // TU3 827B0684 / 827B0958: authored cubic data requires flag bit 0.
            // film_univ_05's grind spline 2C701707002600AB carries flag 2 (Claude 2026-11-03, INFERRED: world-space highlight).
            if ((word(header + 48) & (world_space ? 3u : 1u)) == 0) return std::nullopt;
            const std::size_t segments = (std::min)(word(header + 52), 64u);
            const std::size_t payload = word(header + 56);
            if (payload > size || segments > (size - payload) / 64)
                throw std::runtime_error("indicator spline: invalid coefficient table");
            std::vector<IndicatorCubic> result(segments);
            for (std::size_t k = 0; k < segments; ++k)
                for (std::size_t c = 0; c < 4; ++c)
                    for (std::size_t axis = 0; axis < 4; ++axis)
                        result[k][c][axis] = std::bit_cast<float>(
                            word(base + payload + k * 64 + c * 16 + axis * 4));
            return result;
        }
    }
    return std::nullopt;
}

inline std::optional<std::vector<IndicatorCubic>> load_indicator_spline(
    const std::filesystem::path& big_dir, std::uint64_t guid) {
    const assets::BigArchive archive(big_dir / "miscload.big");
    const auto* entry = archive.find("data/content/world/models/visual_indicators_sk82.rx2");
    if (!entry) return std::nullopt;
    return find_indicator_spline(archive.read(*entry), guid);
}

} // namespace skate3::viewer
