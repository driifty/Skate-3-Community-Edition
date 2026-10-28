// skate-core physics/board_motion_output.rs dot / inverse_length_squared / length.
#include "skate3/anim/core/board_motion_output.hpp"
#include "skate3/anim/input/native_math.hpp"
#include <cmath>

namespace skate3::anim::core::board_motion_output {

float dot(const Vector3& a, const Vector3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

float inverse_length_squared(float squared, std::size_t refinements) {
    // The PC rsqrt seed preserves subnormals. Squaring its finite inverse can
    // overflow during refinement (landing residuals around 1e-22). Rescale the
    // exponent before refinement, then undo that scale:
    // rsqrt(x * 2^24) * 2^12 = rsqrt(x). Normal inputs keep the same path.
    float rescale = 1.0f;
    if (squared > 0.0f && std::fpclassify(squared) == FP_SUBNORMAL) {
        squared = squared * 16'777'216.0f;
        rescale = 4096.0f;
    }
    float inverse = input::reciprocal_square_root_estimate(squared);
    for (std::size_t i = 0; i < refinements; ++i) {
        const float correction = std::fma(-squared, inverse * inverse, 1.0f);
        inverse = std::fma(inverse * 0.5f, correction, inverse);
    }
    return inverse * rescale;
}

float length(const Vector3& v) {
    const float squared = dot(v, v);
    const float value = squared * inverse_length_squared(squared, 2);
    return squared == 0.0f ? 0.0f : value;
}

} // namespace skate3::anim::core::board_motion_output
