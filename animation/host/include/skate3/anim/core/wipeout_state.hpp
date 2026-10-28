#pragma once
// skate-core player/wipeout_state/math.rs and orientation.rs: the vector
// helpers AddRunoutAttribs Begin 82BBA4A8 calls (projected_angle 8286CD88 ->
// signed_angle 8296EC98, math::length, math::wrap_angle) and the pieces those
// pull in (dot/sub/scale/cross/clamp; trigonometry.rs acos 82453298).
// Only what the animation families call is ported.
// Provenance: RECOVERED per reference. Arithmetic follows the reference HOST
// policy: the vrsqrtefp stand-in is the exact IEEE 1/sqrt, the recovered
// refinement steps are kept (board_motion_output::inverse_length_squared), and
// std::fma appears exactly where the reference uses mul_add. Working PC math,
// not bit-exact Xenon instruction emulation.
#include <array>

namespace skate3::anim::core::wipeout_state {

namespace math {
// math.rs `V`.
using V = std::array<float, 4>;

V sub(const V& a, const V& b);
V scale(const V& a, float b);
// native_arithmetic::dot3: a0*b0 + a1*b1 + a2*b2, left to right, unfused.
float dot(const V& a, const V& b);
// math.rs cross: fused lanes, including the w lane (-a3)*b3 + a3*b3.
V cross(const V& a, const V& b);
// dot(a,a) == 0 -> 0, else square * inverse_length_squared(square, 2).
float length(const V& a);
// fsel clamp: low if low - v >= 0, then high unless high - v >= 0.
float clamp(float v, float low, float high);
// Turn reduction with a strict > 0.5 boundary (positive pi is preserved).
float wrap_angle(float angle);
} // namespace math

namespace orientation {
// 8296EC98: both squared lengths > 0x38D1B717, one rsqrt refinement, acos of
// the clamped dot; the negative half (cross . axis < 0) returns 2pi - angle.
float signed_angle(const math::V& left, const math::V& right, const math::V& axis);
// 8286CD88: |left|^2 * |right|^2 > 0x37800000, then signed_angle of the
// projections onto the plane normal to `axis`.
float projected_angle(const math::V& left, const math::V& right, const math::V& axis);
} // namespace orientation

} // namespace skate3::anim::core::wipeout_state
