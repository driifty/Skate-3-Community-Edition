#pragma once
#include "skate3/physics_probe.hpp"

namespace skate3::research {
// Separate contract: scalar host operations alone cannot silently supply dot
// reduction, VNMSUB's zero sign, or a reciprocal-square-root estimate.
struct RotationOps {
    Binary32Ops scalar;
    float (*negative_multiply_subtract)(float,float,float);
    std::uint32_t (*dot3)(const VectorWords&,const VectorWords&);
    std::uint32_t (*dot4)(const VectorWords&,const VectorWords&);
    std::uint32_t (*reciprocal_sqrt_estimate)(std::uint32_t);
    bool (*equal)(float,float); // VMX comparison policy, including denormals
};
// Reused ReXGlue lookup-table algorithm plus an explicit host VMX candidate.
// NOT a console-verified backend; see research/ROTATION.md and third_party/.
std::uint32_t rex_reference_rsqrt(std::uint32_t);
RotationOps reference_rotation_candidate();
struct RotationTrace {
    VectorWords candidate{}, normalized{};
    std::uint32_t norm_squared{}, initial_estimate{};
    std::array<std::uint32_t,2> refined_estimates{};
};
// 82AE6664..82AE6804. Input displacement is the already computed native v13
// at 82AE6664, NOT an angular velocity or an Euler angle. No dt multiplication.
// Writes quaternion, basis XYZ, and packed inverse-inertia XYZ. All other body
// words, including basis/tensor W metadata, remain bit-identical.
RotationTrace rotation_inertia(BodyWords&, const InertiaWords&,
                               const VectorWords& displacement, RotationOps);
}
