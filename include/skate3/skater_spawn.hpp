#pragma once
#include "skate3/skater_body.hpp"
#include <filesystem>
#include <string>

// Physical skater spawn (research/PHYSICAL_SKATER.md, step 3): SkeletonData's
// forward physics bone frames (82BD6E24..6F40), GetPartFrame 82BD9878, Reset
// 82BD9990 and Part::SetTransform 82BD4318 (generated transcription).
// Not covered: Reset's target/hook publication after the 26 parts
// (82BD9CE0..9E94, drives step) and Init's physical-record observations.
namespace skate3::research {
using PoseWords = std::array<std::uint32_t, 16>; // rows X, Y, Z, translation (guest words)
// Private S3RIG01: RIG_TPOSE global transforms of the 24 PHYS_TPOSE bones, the
// SkeletonData pose gathered at 82BD6F7C..6FC4 (reference-decoder export).
struct SkaterRigPose {
    std::string source_sha256;
    std::array<PoseWords, 24> parts{};
    static SkaterRigPose read(const std::filesystem::path&);
};
struct SkaterSpawnOps {
    JointBuildOps vector;
    std::uint32_t (*dot4)(const VectorWords&, const VectorWords&); // vmsum4fp128 policy
};
SkaterSpawnOps reference_skater_spawn_candidate();
// DIAGNOSTIC ONLY: the unchanged Rust reference's host arithmetic.
SkaterSpawnOps rust_policy_skater_spawn_candidate();
// 82BD6E24..6F40: rows from the bone record quaternion (+48) through the
// sqrt2-scaled products (82139A00) and masks 822FB8A0/B0/C0; translation +64.
PoseWords physics_bone_frame(const PhysicsBoneRecord&, const SkaterSpawnOps&);
// 82BD9878: physics frame times animation frame, then 82AE0A40.
PoseWords part_frame(const PoseWords& physics, const PoseWords& animation, const SkaterSpawnOps&);
struct SkaterPart {
    PoseWords requested{};        // Part+0..63
    PoseWords local_mass_frame{}; // Part+68 record: identity for centred primitives (INFERRED)
    BodyWords body{};
    InertiaWords inertia{};       // Body+92 record
};
// 82BD4318 (generated): live body pose, quaternion and inertia cache from
// the requested matrix; velocities and other body words survive.
void set_part_transform(SkaterPart&, const PoseWords& requested, const SkaterSpawnOps&);
struct SkaterSpawn {
    PoseWords animation_to_world{}; // +11920: spawn * inverse(part frame 0)
    PoseWords world_to_animation{}; // +11984: inverse of the above
    std::array<SkaterPart, 26> parts{};
};
// 82BD9990 on fresh bodies. Fresh body words follow the DeckLab convention
// (index, active state 4, simulation words 36..39): HOST, not a TU3 constructor.
SkaterSpawn spawn_skater(const SkaterProfile&, const SkaterBody&, const SkaterRigPose&, const PoseWords& spawn,
                         const SimulationWords&, const SkaterSpawnOps&);
}
