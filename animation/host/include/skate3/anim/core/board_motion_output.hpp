#pragma once
// skate-core physics/board_motion_output.rs vector helpers `dot`,
// `inverse_length_squared` and `length` (the native_arithmetic.rs dot3 /
// reciprocal-square-root host policy they call).
// Provenance: RECOVERED per reference. Arithmetic follows the reference HOST
// policy: the vrsqrtefp stand-in is the exact IEEE 1/sqrt
// (input::reciprocal_square_root_estimate), the recovered refinement steps are
// kept, and std::fma appears exactly where the reference uses mul_add. This is
// working PC math, not bit-exact Xenon instruction emulation.
#include <array>
#include <cstddef>

namespace skate3::anim::core::board_motion_output {

// math::Vector3 {x, y, z}.
using Vector3 = std::array<float, 3>;

// native_arithmetic::dot3([a.x, a.y, a.z, 0], [b.x, b.y, b.z, 0]):
// left[0]*right[0] + left[1]*right[1] + left[2]*right[2], left to right.
float dot(const Vector3& a, const Vector3& b);

// Reciprocal square root with `refinements` native Newton steps. A positive
// subnormal input is rescaled by 2^24 before refinement and the result by
// 2^12 afterwards (the PC seed would otherwise overflow while squaring).
float inverse_length_squared(float squared, std::size_t refinements);

// squared * inverse_length_squared(squared, 2); exactly zero for zero input.
float length(const Vector3& v);

} // namespace skate3::anim::core::board_motion_output
