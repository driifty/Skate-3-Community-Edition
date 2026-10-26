#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// Private physical-skater profile S3SKEL02/03/04 (research/PHYSICAL_SKATER.md):
// 24 stock PHYS_TPOSE bone records (raw words copied from the animation bank)
// and raw retail Attribulator layouts read by the skater body construction
// (82BE4900 and callees). Little-endian host words of big-endian guest words.
// Data only: body construction/spawn/joints consume these explicit inputs.
namespace skate3::research {
// 82BE7C20..7EC0: physics_skeleton_bones layout byte offset copied (6 words)
// into owner+172 + part*24, in PHYS_TPOSE part order.
inline constexpr std::array<std::uint32_t, 24> skeleton_bone_data_offsets{
    96, 312, 336, 456, 480, 528, 408, 216, 240, 288, 168, 0,
    24, 48, 72, 384, 504, 432, 360, 144, 264, 192, 120, 552};
struct PhysicsBoneRecord {
    std::string name;
    std::array<std::uint32_t, 28> words{};
    // Field positions used by the Rust reference loader (to be verified against
    // the TU3 constructor): size words 8..10, rotation 12..15, translation 16..18.
    std::array<float, 3> size() const;
    std::array<float, 4> rotation() const;
    std::array<float, 3> translation() const;
};
struct SkaterProfile {
    std::vector<PhysicsBoneRecord> bones;               // PHYS_TPOSE order
    std::array<std::uint32_t, 56> skeleton{};           // physics_skeleton/default (224 B)
    std::array<std::uint32_t, 144> skeleton_bones{};    // physics_skeleton_bones/default (576 B)
    std::array<std::uint32_t, 110> skeleton_joints{};   // physics_skeleton_joints/default (440 B)
    std::array<std::uint32_t, 207> skeleton_drives{};   // physics_skeleton_drives/default (828 B)
    std::array<std::uint32_t, 4> animation_drives_local{}, animation_drives_root{}; // 16 B each
    // Scalars outside those layouts (raw words).
    std::uint32_t capsule_radius_scalar{};       // physics_skeleton_bones Hash_07204F10DD937907
    std::uint32_t ragdoll_inverse_mass_factor{}; // physics_wipeout +312
    std::uint32_t inertia_multiply_type{};       // animation +352
    std::uint32_t inertia_factor{};              // animation +356
    // S3SKEL03 only: out-of-layout bool words from joint collection lookups
    // 82BE6674 / 82BE6848. S3SKEL02 leaves them absent, never guessed false.
    std::optional<std::array<std::uint32_t, 2>> joint_free_modes;
    // S3SKEL04: 18 standalone physics_skeleton_drives scalars, followed by
    // animation Use_Drives, DriveStrengthLocal, DriveStrengthRootLocal.
    // Raw layout arrays above do NOT hold these out-of-layout attributes.
    std::optional<std::array<std::uint32_t, 21>> drive_attributes;
    // physics_skeleton_bones PART_<bone> (Sk8::Physics::SkeletonBoneData) at
    // skeleton_bone_data_offsets[part] (82BE7860; the writer checks the name):
    // six raw words, as copied to owner+172 + part*24.
    std::array<std::uint32_t, 6> bone_data(std::size_t part) const;
    static SkaterProfile read(const std::filesystem::path&);
    int bone_index(const std::string& name) const; // -1 when absent (case-insensitive)
};
}
