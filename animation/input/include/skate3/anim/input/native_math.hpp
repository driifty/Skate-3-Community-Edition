#pragma once
// Scalar helpers shared by the TU3 input producers, ported from the Rust
// reference (skate-core physics/native_arithmetic.rs, input/angle.rs,
// input/controller.rs `magnitude`, trigonometry.rs `sin`, point_graph.rs).
// Provenance: RECOVERED per reference. Arithmetic follows the reference HOST
// policy: estimates are exact IEEE reciprocals / reciprocal square roots, the
// recovered refinement steps are kept, and std::fma appears exactly where the
// reference uses mul_add. Nothing here is hardware-verified Xenon arithmetic.
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace skate3::anim::input {

constexpr float bits(std::uint32_t word) { return std::bit_cast<float>(word); }
constexpr std::uint32_t word(float value) { return std::bit_cast<std::uint32_t>(value); }

// native_arithmetic.rs: vrefp / vrsqrtefp stand-ins (value.recip(),
// value.sqrt().recip()).
float reciprocal_estimate(float value);
float reciprocal_square_root_estimate(float value);

// controller.rs `magnitude`: reciprocal-square-root estimate, two native
// refinement steps, then squared * inverse (zero input returns zero).
float magnitude(float squared);

// angle.rs: scalar lane of native SIMD atan 82473B98.
float native_atan(float value);
// angle.rs: intention left-stick angle (atan(x / -y) with the native quadrant
// and vertical-zero selections).
float left_stick_angle(float x, float y);

// trigonometry.rs `sin`: scalar sine with the native turn reduction.
float native_sin(float angle);

// point_graph.rs: TU3 PointGraph scalar evaluator 0x82481E10. Native endpoint
// handling and slope-first binary32 interpolation; an unordered input or a NaN
// final key selects the last value.
template <std::size_t N>
struct PointGraph {
    static_assert(N > 0);
    std::array<float, N> x{};
    std::array<float, N> y{};

    float evaluate(float input) const {
        if (input < x[0]) return y[0];
        if (!(input < x[N - 1])) return y[N - 1];
        for (std::size_t upper = 1; upper < N; ++upper) {
            if (!(input < x[upper])) continue;
            const std::size_t lower = upper - 1;
            const float width = x[upper] - x[lower];
            if (width <= 0.0f) return y[upper];
            const float slope = (y[upper] - y[lower]) / width;
            return std::fma(slope, input - x[lower], y[lower]);
        }
        return y[0];
    }
};

} // namespace skate3::anim::input
