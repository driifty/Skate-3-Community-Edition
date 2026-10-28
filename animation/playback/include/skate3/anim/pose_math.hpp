#pragma once
// SQT pose arithmetic of the TU3 ACS/FetchSys path, ported from the Rust
// reference (skate-core animation/pose_*.rs, output/{sqt,hierarchy}.rs).
// Provenance: RECOVERED per reference (addresses below are the reference's);
// arithmetic follows the reference HOST policy (exact 1/sqrt, separate
// multiply/add dot products, fused multiply-add where the reference fuses).
// Nothing here is hardware-verified Xbox VMX arithmetic.
#include "skate3/anim/sqt.hpp"
#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace skate3::anim {

using Quaternion = std::array<float, 4>;
using Matrix = std::array<std::array<float, 4>, 4>; // rows X, Y, Z, translation

// Fused cross arithmetic 82D17908..17A24 (no normalisation).
std::array<float, 3> rotate(const Quaternion& q, const std::array<float, 3>& v);
Quaternion multiply(const Quaternion& a, const Quaternion& b);

// ACS immediate AddSQT 828CCC08 (SkaterAnim::AddBindPose 82B98118). Operand b
// supplies the reference frame; the motion operand supplies the channel weight.
Sqt add(const Sqt& a, const Sqt& b, bool motion_is_a);

// Standard SQT blend 828CB418..4A4 / worker 828D6BA8..6C2C: shortest-arc
// lerp, then one reciprocal-square-root normalisation refined twice.
Sqt blend_sample(const Sqt& first, const Sqt& second, float weight);
// ACSChannelBlend 828CC91C..CA64: weight scaled by a subtree's channel
// weight (translation.w), clamped to [0, 1].
Sqt channel_blend_sample(const Sqt& first, const Sqt& second, float weight, bool use_first_weights);
// 828CBF68..828CC0B4: authored-order weighted accumulation, one normalisation.
Pose weighted(std::span<const Pose> poses, std::span<const float> weights);

// ACS immediate Mirror 828CDAF8 with the stock hierarchy pairing.
void mirror(Pose& pose, std::span<const std::int32_t> parents, std::span<const std::int32_t> partners,
            std::uint32_t trajectory_mode);

// FetchSys trajectory delta 82D178D8 (modifies only the trajectory SQT).
struct LoopTransform { Quaternion rotation{0.f, 0.f, 0.f, 1.f}; std::array<float, 3> translation{}; };
Sqt trajectory_delta(const Sqt& current, const Sqt& previous, const LoopTransform* loop);

// Timed frame selection 82D20788 (fraction truncated to 16 bits at 82D20C08,
// expanded by literal 822F88B8 at 82D1E090).
struct FrameSelection { std::size_t first{}, second{}; float coefficient{}; };
FrameSelection select_frames(float time, float fps, std::size_t frames, bool blend_frames, float truncation_offset);
// Decoded two-key interpolation 82D1DE08; same-frame extraction is not normalised.
Sqt sample_key(const Sqt& first, const Sqt& second, const FrameSelection&);
// VBR two-frame extraction: at an 8-frame block boundary the second key is
// decoded for both (VERIFIED in the listing at 82D1E0C0..E0 and 82E89BD0..BF4).
Sqt sample_key_vbr(const Sqt& first, const Sqt& second, const FrameSelection&);

// Per-bone matrix 828D3800 and hierarchy composition 828D3B58 (in place).
Matrix sqt_to_matrix(const Sqt&);
void compose_hierarchy_in_place(std::span<const std::int32_t> parents, std::int32_t detached_parent,
                                std::vector<Matrix>& matrices);

} // namespace skate3::anim
