#pragma once
#include "skate3/skater_spawn.hpp"
#include "skate3/joint_solver.hpp"

namespace skate3::research {
// Explicit nearest physical ancestors from SkeletonData's initial rig hierarchy
// (82BD3720); exported by tools/skater_rig_export, never an inferred bone order.
struct SkaterJointTopology {
    std::string source_sha256;
    std::array<int, 24> parents{};
    static SkaterJointTopology read(const std::filesystem::path&, const SkaterProfile&);
};
// 82BE7EC4..812C: five-word SkeletonJointData copies into owner+1612+20*j.
inline constexpr std::array<unsigned,22> skeleton_joint_data_offsets{
    240,20,320,360,280,40,180,220,140,0,60,80,100,380,340,300,260,420,200,160,120,400};
struct SkaterJointRecord {
    std::size_t parent{}, child{};
    std::array<std::uint32_t,16> parameters{};
    std::array<std::uint32_t,20> frames{};
};
using SkaterJoints = std::array<SkaterJointRecord,22>;
// TU3 82BE5B30, followed by normal-state limits 82BE58A8. Requires the
// S3SKEL03 free-mode inputs; accepts explicit hierarchy and initial rig pose.
SkaterJoints build_skater_joints(const SkaterProfile&, const SkaterRigPose&,
    const SkaterJointTopology&, const SkaterSpawnOps&);
// 82BE58A8 only: overwrites limit angles/cosines, preserves mode selectors.
void set_skater_normal_joint_limits(SkaterJoints&, const SkaterProfile&, const SkaterSpawnOps&);
// Existing 82AE3BC8 builder with the 82AE39D0 active-pair gate. These rows
// append to the future shared board/skater solve; no separate integration.
std::vector<JointConstraint> build_skater_joint_rows(const SkaterJoints&, const SkaterSpawn&,
    std::size_t reaction_base, const SimulationWords&, const JointBuildOps&);
}
