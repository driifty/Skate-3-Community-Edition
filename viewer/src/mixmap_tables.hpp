// Retail MixMap table generation and fixed-point conversions.
// Formulas/constants follow the TU3 MixMap reference and retail image values.
#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>

namespace skate3::viewer::audio {

inline constexpr std::int32_t kMixMapSilentMb = -10000;

inline std::int32_t mixmap_trunc(float x) {
    if (std::isnan(x)) return 0;
    if (x >= static_cast<float>(std::numeric_limits<std::int32_t>::max())) return std::numeric_limits<std::int32_t>::max();
    if (x <= static_cast<float>(std::numeric_limits<std::int32_t>::min())) return std::numeric_limits<std::int32_t>::min();
    return static_cast<std::int32_t>(x);
}

inline std::int32_t mixmap_wrap_add(std::int32_t a, std::int32_t b) {
    return std::bit_cast<std::int32_t>(std::uint32_t(a) + std::uint32_t(b));
}
inline std::int32_t mixmap_wrap_sub(std::int32_t a, std::int32_t b) {
    return std::bit_cast<std::int32_t>(std::uint32_t(a) - std::uint32_t(b));
}
inline std::int32_t mixmap_wrap_mul(std::int32_t a, std::int32_t b) {
    return std::bit_cast<std::int32_t>(std::uint32_t(a) * std::uint32_t(b));
}

struct MixMapTables {
    std::array<std::int32_t, 602> pow{};
    std::array<std::int32_t, 512> log{};
    std::array<std::int32_t, 512> curve{};
    std::array<float, 12> semi{};
    std::array<float, 100> fine{};
    std::array<float, 2> k_ratio{std::bit_cast<float>(0xBFFF1FC4u), std::bit_cast<float>(0x3FFF1FC4u)};
    float k_min_ramp{16.666f};
    float k_frame_ms{std::bit_cast<float>(0x41855557u)};

    MixMapTables() {
        for (std::size_t r = 0; r < pow.size(); ++r)
            pow[r] = static_cast<std::int32_t>(32768.0 * std::pow(10.0, -double(r + 1) / 2000.0));
        pow[601] = 16384;
        for (std::size_t i = 0; i < log.size(); ++i) {
            const auto threshold = 16384 + 32 * static_cast<std::int32_t>(i);
            const auto above = std::count_if(pow.begin(), pow.end(), [threshold](auto p) { return p >= threshold; });
            log[i] = std::max(0, 601 - static_cast<std::int32_t>(above));
        }
        for (std::size_t i = 0; i < curve.size(); ++i)
            curve[i] = static_cast<std::int32_t>(std::floor(32767.0 * std::cos(1.57079632679489661923 * double(i) / 511.0)));
        for (std::size_t i = 0; i < semi.size(); ++i) semi[i] = static_cast<float>(std::pow(2.0, double(i) / 12.0));
        for (std::size_t i = 0; i < fine.size(); ++i) fine[i] = static_cast<float>(std::pow(2.0, double(i) / 1200.0));
        fine[15] = std::bit_cast<float>(0x3F811D25u);
        fine[36] = std::bit_cast<float>(0x3F82B087u);
        fine[56] = std::bit_cast<float>(0x3F843546u);
        fine[65] = std::bit_cast<float>(0x3F84E5AEu);
    }

    std::int32_t mb_to_lin(std::int32_t mb) const {
        if (mb > 0) return 0;
        const auto neg = -static_cast<std::int64_t>(mb);
        const auto k = neg / 602;
        const auto rem = static_cast<std::size_t>(neg - 602 * k);
        if (k > 15) return 0;
        return pow[rem] >> static_cast<unsigned>(k);
    }

    std::int32_t lin_to_mb_or(std::int32_t input, std::int32_t fallback) const {
        const auto x = static_cast<std::uint32_t>(input);
        if (x == 0 || x > 0x7FFF) return fallback;
        const auto c = 14 - (31 - static_cast<std::int32_t>(std::countl_zero(x)));
        std::uint32_t idx{};
        if (c <= 5) idx = (x - (1u << (14 - c))) >> (5 - c);
        else {
            const auto shift = static_cast<unsigned>(c - 5);
            const auto scaled = ((x << shift) - 512u) | ((1u << shift) - 1u);
            idx = scaled & 0x1FFu;
        }
        return log[idx] - 602 * (c + 1);
    }
    std::int32_t lin_to_mb(std::int32_t input) const { return lin_to_mb_or(input, kMixMapSilentMb); }

    std::int32_t shape(std::int32_t x, std::uint32_t kind) const {
        const auto frac = [](std::int32_t v) { return static_cast<std::int32_t>((((std::uint32_t(v) >> 1) & 0xF) << 10) | 1023); };
        switch (kind) {
        case 0: {
            const auto i = x >> 6;
            if (i < 0 || i >= 511) return 0;
            const auto t = curve[static_cast<std::size_t>(i)];
            if (!t) return 0;
            return mixmap_wrap_add((mixmap_wrap_mul(curve[static_cast<std::size_t>(i + 1)] - t, frac(x)) >> 15), t);
        }
        case 1: return shape(mixmap_wrap_sub(32767, x), 0);
        case 2: { const auto y = shape(x, 0); return mixmap_wrap_mul(y, y) >> 15; }
        case 3: return shape(mixmap_wrap_sub(32767, x), 2);
        case 4: {
            const auto i = mixmap_wrap_sub(511, x >> 6);
            const auto at = [this](std::int32_t q) -> std::int32_t { return q >= 0 && q < 512 ? curve[static_cast<std::size_t>(q)] : 0; };
            const auto a = i >= 0 && i < 512 ? 32767 - at(i) : 32767;
            const auto next = mixmap_wrap_add(i, 1);
            const auto b = 32767 - at(next);
            return mixmap_wrap_add((mixmap_wrap_mul(b - a, frac(x)) >> 15), a);
        }
        case 5: return shape(mixmap_wrap_sub(32767, x), 4);
        case 6: { const auto y = shape(x, 4); return mixmap_wrap_mul(y, y) >> 15; }
        case 7: return shape(mixmap_wrap_sub(32767, x), 6);
        case 8: return mixmap_wrap_sub(32767, x);
        case 9: return x;
        default: return 0;
        }
    }
    float curve01(std::uint32_t kind, float f) const {
        const auto r = kind <= 9 ? shape(mixmap_trunc(f * 32767.0f), kind) : 0;
        return static_cast<float>(r) * (1.0f / 32767.0f);
    }
    float cents_ratio(std::int32_t cents) const {
        const bool neg = cents < 0;
        auto c = cents;
        float f0 = 1.0f;
        if (c >= 1200) { const auto q = c / 1200; c -= q * 1200; f0 *= static_cast<float>(std::pow(2.0f, q)); }
        if (c <= -1200) { const auto q = (-1200 - c) / 1200 + 1; c += q * 1200; f0 *= static_cast<float>(std::pow(2.0f, q)); }
        if (!neg) return (fine[static_cast<std::size_t>(c % 100)] * semi[static_cast<std::size_t>(c / 100)]) * f0;
        const auto r = -c;
        return ((1.0f / semi[static_cast<std::size_t>(r / 100)]) / f0) * (1.0f / fine[static_cast<std::size_t>(r % 100)]);
    }
    std::int32_t ratio_to_cents(float ratio) const {
        const auto linear = ratio > 1.0f ? (32767.0f / ratio) : (ratio * 32767.0f);
        const auto k = ratio > 1.0f ? k_ratio[0] : k_ratio[1];
        return mixmap_trunc(static_cast<float>(lin_to_mb(mixmap_trunc(linear))) * k);
    }
    std::int32_t pitch_4096(std::int32_t cents) const { return mixmap_trunc(cents_ratio(cents) * 4096.0f); }
};

} // namespace skate3::viewer::audio
