#pragma once
#include "skate3/board_records.hpp"
#include "skate3/skater_profile.hpp"

// Physical skater body construction (research/PHYSICAL_SKATER.md, step 2):
// TU3 SkeletonBody init 82BE4900 with 82BE5180 (parts 24/25), shape
// constructors 82E0AD30/82E0AE98/82E0AF30, moments 82AE7228/82AE6B78,
// SetMass 82AE7770 and inertia adjusts 82E0B070/82E0B110. Data come from the
// S3SKEL02 profile; no stock constants are assumed here.
// Not covered: the hat path (82BE5428, part 1 when owner+148 != 0) and the
// local mass frame (+64..+127/+140), which is identity for centred primitives.
namespace skate3::research {
// Skeleton shape descriptor owner+3200 + part*176 word 0 (not the GP type).
enum class SkaterShape : std::uint32_t { box = 1, capsule = 2, sphere = 3 };
struct SkaterPartRecord {
    SkaterShape shape{};
    std::array<std::uint32_t, 3> half_extents{}; // box: descriptor +80
    std::uint32_t radius{}, half_length{};        // descriptor +96 / +100
    std::uint32_t volume{};          // 82BE4D18 output (bone box x*y*z; 0 for the root, unset for 24/25)
    std::uint32_t base_mass{};       // MassOfSkeleton * volume; root 0.001 (82063A48)
    std::uint32_t ragdoll_mass{}, animated_mass{};
    std::uint32_t inverse_mass_ragdoll{};  // owner+2148 (RagdollInvMassFactor / ragdoll mass)
    std::uint32_t inverse_mass_animated{}; // owner+2052 (1 / animated mass)
    VectorWords ragdoll_inverse_inertia{}; // owner+2640: body+16 after SetMass(ragdoll)
    InertiaWords inertia{};                // live body +16..+55 after construction (incl. 82BE7280)
    std::array<std::uint32_t, 3> slot_words{}; // live body +128/+132/+136
    bool volume_flag_cleared{};            // volume +92 bit 0 cleared (82BE4D70, 82BE51E0)
};
struct SkaterBody { std::array<SkaterPartRecord, 26> parts{}; };
// 82AE6B78 rounded-box forward moments (radius 0 for 82AD7998 boxes).
PrimitiveMoments box_moments(const std::array<std::uint32_t, 3>& half_extents, std::uint32_t radius, QueryOps);
SkaterBody build_skater_body(const SkaterProfile&, QueryOps);
// 82BEBAA8 on record +4560 (the 82BE4900 volume output for parts 0..23):
// ordered fadds into +5216, one fdivs 1/total, then fmuls into +4656.
struct SkaterComWeights {
    std::array<std::uint32_t, 24> part{}, fractional{};
    std::uint32_t total{};
};
SkaterComWeights skater_com_weights(const SkaterBody&, QueryOps);
}
