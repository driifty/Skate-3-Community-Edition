#pragma once
#include "skate3/joint_builder.hpp"
#include <span>

// TU3 ollie pop kernels (research/OLLIE_PATH.md):
//   82D93618 Toolkit_CalcGroundJump: mechanical listing transcription (private
//            src/generated), inlining acos 82453298 and clamp 82BD3D90, with
//            PointGraph 82481E10 host-coded and instruction-reviewed.
//   82C04168 set every board part's linear velocity (W words kept).
//   82D94C10 placement of physics_jump into the board-toolkit cache.
// Nothing here is hardware-verified Xbox arithmetic.
namespace skate3::research {

// 82D93618 inputs. Offsets are the native ones; only the words listed below
// are read (see research/OLLIE_PATH.md):
//   processed +160 effective forward, +352 forward, +400 velocity, +480 ground
//   reference, +544 reference up, +576 filtered ground normal, +592 animation
//   COM, +704 prepared velocity, +2468/+2484/+2488 flags, +2624 jump strength,
//   +2628/+2632 jump controls, +2648 gravity Y, +2656 surface speed;
//   +2548 -> holder, holder+4 -> physics_mode layout (+64, +68, +72).
struct GroundJumpInputs {
    std::array<std::uint32_t, 425> settings{};  // board-toolkit cache bytes 0..1699 (see ground_jump_settings_cache)
    std::array<std::uint32_t, 668> processed{}; // processed player input bytes 0..2671
    std::array<std::uint32_t, 2> mode_holder{}; // pointer slots (never read as data)
    std::array<std::uint32_t, 28> mode{};       // physics_mode layout (112 bytes)
};
// JumpInfo: +0 velocity (4 words), +16 scalar, +20 active byte (big-endian byte 0 of word 5).
using GroundJumpWords = std::array<std::uint32_t, 8>;
inline bool ground_jump_active(const GroundJumpWords& w) { return (w[5] >> 24) != 0; }
GroundJumpWords ground_jump_candidate(const GroundJumpInputs&, JointBuildOps);

// 82D94C10 copies these physics_jump layout ranges into the cache (RECOVERED
// from the copier; slot 208 of the settings global matches the 460-byte layout):
// 1260<-+0x80 (80 B), 1340<-+0xD0 (80 B), 1420<-+420, 1424<-+288 (64 B),
// 1488<-+352 (64 B), 1552<-+456, 1556<-+0 (128 B), 1684<-+424, 1688<-+428,
// 1692<-+436, 1696<-+432. HippyJumpMin/MaxHeight (+440/+444) are not copied.
using PhysicsJumpLayout = std::array<std::uint32_t, 115>; // 460 bytes
void place_physics_jump(std::array<std::uint32_t, 425>& settings, const PhysicsJumpLayout&);

// 82C04168: every part body's +32 linear velocity XYZ := velocity XYZ; W and
// angular rates untouched. Bodies in the assembly's part order.
void set_board_linear_velocity(std::span<BodyWords> parts, const VectorWords& velocity);
}
