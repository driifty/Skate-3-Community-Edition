#pragma once
#include "skate3/joint_builder.hpp"

// TU3 board hook drive (research/OLLIE_PATH.md). The hook is a separate static
// target body (state 1, zero inverse mass/inertia) registered by
// CreateHookDrive 82C0D330 as drive body A with the deck as body B. Its live
// state is the SkateboardBody block +896 (frames: child quaternion,
// translation, parent quaternion, translation) and +960 (linear then angular
// {spring|max velocity, damping, max strength, type}), plus the controller's
// animated byte +290. Routines are mechanical transcriptions (private
// src/generated). Nothing here is hardware-verified Xbox arithmetic.
namespace skate3::research {
struct HookDrive {
    std::array<std::uint32_t, 16> frames{};
    std::array<std::uint32_t, 8> dynamics{};
    bool animated{};
};
// 82C0D330 data part: identity rows (.rdata 82139A10/20/30) through 82C00940
// (child) and 82C00AF0 (parent), translations zero, both halves (0,0,0,2).
HookDrive create_hook_drive(JointBuildOps);
// 82C00940 / 82C00AF0: matrix33 rows (12 words) -> frame quaternion, not normalized.
void set_hook_child_frame(HookDrive&, const std::array<std::uint32_t, 12>& rows, JointBuildOps);
void set_hook_parent_frame(HookDrive&, const std::array<std::uint32_t, 12>& rows, JointBuildOps);
void hook_enable_animation_soft(HookDrive&, JointBuildOps); // 82C04708 (linear 5000 soft + 82C0D5C0)
void hook_enable_angular_only(HookDrive&, JointBuildOps);   // 82C05658 (82C0D5C0 + linear (0,0,0,2)) - air enter
void hook_enable_angular_soft(HookDrive&, JointBuildOps);   // 82C0D5C0 (angular 20000 soft)
// Ground enter 82D375D0..82D375FC (inline): animated 0, both halves written
// (f31, f31, f31, r10). Values (0, 0, 0, 2) are INFERRED from the identical
// 82C0D330/82C05658 disable pattern; the register sources were not traced.
void hook_disable_animation(HookDrive&);
inline constexpr std::uint32_t static_body_state = 1; // Static motion flag (+140)
}
