#pragma once
// skate-core animation/bump.rs: SetBumpCoefficients Begin 82BB0660, ctor
// 82BC7318 / vtable 823200C8+48.
// Provenance: RECOVERED per reference (native_arithmetic dot3 and
// reciprocal-square-root host policy, two recovered refinement steps).
#include <array>

namespace skate3::anim::core::bump {

// skate-core field order (motion_bump.rs Settings orders them differently).
struct Settings {
    float scale_x_acc{}, min_bump_mag{}, min_bump_blend_value{}, max_bump_mag{};
};

// Input is PhysOutAnimation 112 (already ground-conditioned), not raw world
// acceleration. Returns the (X, Y) bump coefficients.
std::array<float, 2> coefficients(std::array<float, 4> acceleration, bool mirrored, const Settings& settings);

} // namespace skate3::anim::core::bump
