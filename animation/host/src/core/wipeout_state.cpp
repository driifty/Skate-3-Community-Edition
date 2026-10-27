// skate-core player/wipeout_state/math.rs + orientation.rs (the subset the
// animation families call) and trigonometry.rs acos.
#include "skate3/anim/core/wipeout_state.hpp"
#include "skate3/anim/action/conditions.hpp"
#include "skate3/anim/core/board_motion_output.hpp"
#include <bit>
#include <cmath>

namespace skate3::anim::core::wipeout_state {

namespace {
constexpr float bits(std::uint32_t word) { return std::bit_cast<float>(word); }

// trigonometry.rs acos: scalar lane of TU3 vector acos 82453298,
// (pi * 0.5) - asin(value) with the shared inverse-sine polynomial
// (action::native_asin is trigonometry.rs asin term for term).
float acos(float value) { return (bits(0x40490FDBu) * 0.5f) - action::native_asin(value); }
} // namespace

namespace math {

V sub(const V& a, const V& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3]}; }

V scale(const V& a, float b) { return {a[0] * b, a[1] * b, a[2] * b, a[3] * b}; }

float dot(const V& a, const V& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

V cross(const V& a, const V& b) {
    return {std::fma(-a[2], b[1], a[1] * b[2]), std::fma(-a[0], b[2], a[2] * b[0]), std::fma(-a[1], b[0], a[0] * b[1]),
            std::fma(-a[3], b[3], a[3] * b[3])};
}

float length(const V& a) {
    const float square = dot(a, a);
    if (square == 0.0f) return 0.0f;
    return square * board_motion_output::inverse_length_squared(square, 2);
}

float clamp(float v, float low, float high) {
    v = low - v >= 0.0f ? low : v;
    return high - v >= 0.0f ? v : high;
}

float wrap_angle(float angle) {
    const float turns = angle * bits(0x3E22F983u);
    const float fraction = turns - std::floor(turns);
    const float centered = fraction > 0.5f ? fraction - 1.0f : fraction;
    return centered * bits(0x40C90FDBu);
}

} // namespace math

namespace orientation {

float signed_angle(const math::V& left_in, const math::V& right_in, const math::V& axis) {
    const float a = math::dot(left_in, left_in);
    const float b = math::dot(right_in, right_in);
    if (!(a > bits(0x38D1B717u) && b > bits(0x38D1B717u))) return 0.0f;
    const math::V left = math::scale(left_in, board_motion_output::inverse_length_squared(a, 1));
    const math::V right = math::scale(right_in, board_motion_output::inverse_length_squared(b, 1));
    const float angle = acos(math::clamp(math::dot(left, right), -1.0f, 1.0f));
    if (math::dot(math::cross(left, right), axis) < 0.0f) return bits(0x40C90FDBu) - angle;
    return angle;
}

float projected_angle(const math::V& left, const math::V& right, const math::V& axis) {
    if (!(math::dot(left, left) * math::dot(right, right) > bits(0x37800000u))) return 0.0f;
    return signed_angle(math::sub(left, math::scale(axis, math::dot(axis, left))),
                        math::sub(right, math::scale(axis, math::dot(axis, right))), axis);
}

} // namespace orientation

} // namespace skate3::anim::core::wipeout_state
