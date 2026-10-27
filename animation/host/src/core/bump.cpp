// skate-core animation/bump.rs (SetBumpCoefficients Begin 82BB0660).
#include "skate3/anim/core/bump.hpp"
#include "skate3/anim/input/native_math.hpp"
#include <cmath>

namespace skate3::anim::core::bump {
namespace {
// native_arithmetic.rs dot3.
float dot3(const std::array<float, 4>& left, const std::array<float, 4>& right) {
    return left[0] * right[0] + left[1] * right[1] + left[2] * right[2];
}
// Rust f32::clamp: `if self < min { min }`, then `if self > max { max }`;
// NaN passes through unchanged.
float clamp(float value, float low, float high) {
    if (value < low) value = low;
    if (value > high) value = high;
    return value;
}
} // namespace

std::array<float, 2> coefficients(std::array<float, 4> acceleration, bool mirrored, const Settings& settings) {
    acceleration[0] *= settings.scale_x_acc;
    const float squared = dot3(acceleration, acceleration);
    float inverse = input::reciprocal_square_root_estimate(squared);
    for (int i = 0; i < 2; ++i) inverse = std::fma(inverse * 0.5f, std::fma(-squared, inverse * inverse, 1.0f), inverse);
    const float magnitude = squared == 0.0f ? 0.0f : squared * inverse;
    const float t =
        clamp((magnitude - settings.min_bump_mag) / (settings.max_bump_mag - settings.min_bump_mag), 0.0f, 1.0f);
    const float weight = std::fma(t, 1.0f - settings.min_bump_blend_value, settings.min_bump_blend_value);
    // Initializer 82F826F8 broadcasts 82181A88 into 830BD350: length threshold 1e-6.
    std::array<float, 2> direction{0.0f, 0.0f};
    if (magnitude > input::bits(0x358637bdu)) direction = {acceleration[0] * inverse, acceleration[2] * inverse};
    std::array<float, 2> result{};
    for (std::size_t i = 0; i < 2; ++i) {
        const float value = direction[i] * weight;
        result[i] = mirrored ? -value : value;
    }
    return result;
}

} // namespace skate3::anim::core::bump
