#pragma once
#include "skate3/skater_joints.hpp"

namespace skate3::research {
// 82BE78C8..7B40: 9-word drive settings for parts1..23, not part*36.
inline constexpr std::array<unsigned,23> skeleton_drive_data_offsets{
    432,468,648,684,756,576,288,324,396,216,0,36,72,108,540,720,612,504,180,360,252,144,792};
struct SkaterDriveSettings {
    std::array<std::array<std::uint32_t,4>,2> animation{}; // str/disp, angular str/disp
    std::array<std::uint32_t,4> soft{}; // collision disp/str, ragdoll disp/str
    std::array<std::uint32_t,12> transition{}; // native owner+232..276
    std::uint32_t transition_calls{};
    bool enabled{};
    std::array<std::uint32_t,2> strength{};
    std::array<std::array<std::uint32_t,2>,24> collision_strength{};
};
SkaterDriveSettings skater_drive_settings(const SkaterProfile&, const SkaterSpawnOps&);
struct SkaterBoneDriveDynamics {
    std::array<std::array<std::uint32_t,8>,2> channels{};
    std::uint32_t mode{}, transition_counter{};
    std::array<std::uint32_t,2> strengths{};
    bool transition_active{};
};
// Diagnostic policy for known reference differences; default keeps native
// fmsubs and unordered counter branch (82BED0C0..D8 / 82BED050..64).
enum class DriveInterpolationPolicy { native, rust_reference };
void enable_skater_bone_drive(SkaterBoneDriveDynamics&,unsigned channel,std::uint32_t strength,
    const SkaterDriveSettings&,const SkaterSpawnOps&,DriveInterpolationPolicy=DriveInterpolationPolicy::native);
using SkaterDriveFrames=std::array<std::uint32_t,16>;
SkaterDriveFrames skater_bone_drive_frames(const PoseWords& child,const PoseWords& inverse_child,
    const PoseWords& inverse_parent,const SkaterSpawnOps&);
struct SkaterBoneDrives {
    std::array<std::size_t,2> parent{};
    std::array<bool,2> active{true,true};
    std::array<SkaterDriveFrames,2> frames{};
    SkaterBoneDriveDynamics dynamics;
};
struct SkaterDrives {
    std::array<SkaterPart,4> targets{}; // static state1, zero response, same future island
    std::array<SkaterDriveFrames,4> target_frames{};
    std::array<std::array<std::uint32_t,8>,4> target_parameters{};
    std::array<SkaterBoneDrives,22> bones{}; // physical children1..22
    SkaterDriveSettings settings;
};
// Constructor82BEA670 / InitHooks82BEAB70 and Reset target publication.
// Explicit initial rig/physical pose; no implicit animation or target derivatives.
SkaterDrives build_skater_drives(const SkaterRigPose&,const SkaterJointTopology&,
    const SkaterSpawn&,const PoseWords& spawn_frame,const SimulationWords&,const SkaterDriveSettings&,const SkaterSpawnOps&);
void set_skater_drive_target(SkaterDrives&,unsigned target,const PoseWords&,const SkaterSpawnOps&);
// 82BEB488, caller supplies real IK-adjusted animation-coordinate physical pose
// and collision weight. Targets are published separately by their native owner.
void update_skater_drives(SkaterDrives&,const std::array<PoseWords,24>& pose,bool partial,
    std::uint32_t collision_weight,const SkaterSpawnOps&,DriveInterpolationPolicy=DriveInterpolationPolicy::native);
struct SkaterDriveBatch {
    std::vector<DriveConstraint> rows;
    // part is target index0..3 for target=true, physical child1..22 otherwise.
    struct Identity{bool target{};std::size_t part{},channel{};bool spy{};};
    std::vector<Identity> identities;
};
// Four targets, then LOCAL/LOCAL_ROOT per child, normalize before admission.
SkaterDriveBatch build_skater_drive_rows(SkaterDrives&,const SkaterSpawn&,std::size_t body_reaction_base,
    std::size_t target_reaction_base,const SimulationWords&,const SkaterSpawnOps&,const FeatureOps& preparation);
}
