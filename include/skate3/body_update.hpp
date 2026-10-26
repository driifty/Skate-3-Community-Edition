#pragma once
#include "skate3/rotation_probe.hpp"

namespace skate3::research {
struct BodyUpdateOps {
    RotationOps vector;
    Binary32Ops scalar;
    float (*divide)(float,float);
};
BodyUpdateOps reference_body_candidate();
struct CapTrace {
    std::uint32_t uncapped_squared{}, selected_squared{}, ratio{}, scale{};
    bool capped{};
};
struct BodyUpdateTrace {
    PrefixResult prefix;
    RotationTrace rotation;
    CapTrace angular,linear;
};
// Complete straight-line/branch translation candidate for 82AE6598..82AE69F4.
// Does NOT solve contacts, activate bodies, choose dt, or implement a skater.
// Supplied pointed-to data are explicit buffers; guest pointer words stay opaque.
BodyUpdateTrace dynamic_update_candidate(BodyWords&,ReactionWords&,
    const SimulationWords&,const InertiaWords&,BodyUpdateOps);
ProbeOutput replay_body(const Snapshot&,BodyUpdateOps);
}
