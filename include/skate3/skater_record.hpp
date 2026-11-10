#pragma once
#include "skate3/skater_spawn.hpp"

// Physical skater record and COM publication (research/PHYSICAL_SKATER.md,
// step 7): GetPartTransform 82585CB0, record update 82BEBD28 with COM sum
// 82BEC1E8 (SkeletonState at Skeleton+6464), and publication 82BD9FB0..A060
// into Skeleton+16144, the value ProcessData forwards to processed +592.
namespace skate3::research {
// 82585CB0 with a body and a local mass frame: local x body matrix (body rows
// +64/+80/+96, translation +16, all four lanes).
PoseWords skater_part_transform(const PoseWords& local_mass_frame, const BodyWords&, const SkaterSpawnOps&);
struct SkaterPhysicalRecord {
    std::array<PoseWords, 26> pose{};             // +1552
    std::array<VectorWords, 26> positions{};      // +3216
    std::array<VectorWords, 26> velocities{};     // +3632
    std::array<VectorWords, 26> velocity_changes{}; // +4048
    VectorWords centre_of_mass{};                 // +4464
    VectorWords centre_of_mass_velocity{};        // +4480
    std::uint32_t timestep_word{};                // +5220 (820849C8: 1/60)
};
// 82BEBD28 + 82BEC1E8: part 0 is the explicit board frame (runtime caller
// 82BD9EA8 passes the deck part's 82585CB0 transform; Init 82BD8010 passes
// skater part 0); parts 1..25 are 82585CB0 of the live skater parts.
void update_physical_record(SkaterPhysicalRecord&, const PoseWords& board_frame, const SkaterSpawn&,
                            const SkaterComWeights&, const SkaterSpawnOps&);
struct SkaterComPublication {
    VectorWords centre_of_mass{};  // Skeleton+16144
    VectorWords previous{};        // Skeleton+16160
    VectorWords velocity{};        // Skeleton+16176
};
// Reset 82BD9E80..9E94 seeds +16144 with the hips (part 23) requested
// translation and clears +16208; +16160/+16176 are left as they were.
void seed_com_publication(SkaterComPublication&, const SkaterSpawn&);
// 82BD9FB0..A060: dt is the caller's f1; flag = Skeleton[0]+2472 & 0x400.
void publish_centre_of_mass(SkaterComPublication&, const VectorWords& com, std::uint32_t dt, bool flag_0x400,
                            const SkaterSpawnOps&);
}
