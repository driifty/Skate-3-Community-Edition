#pragma once
#include "skate3/joint_solver.hpp"
#include "skate3/triangle_feature.hpp"

// TU3 candidate rw::physics::JointJacobian::Build 82AE3BC8 (called per joint by
// the batch builder 82AE39D0, inlining the RQD helper 82AE0DB0). It fills one
// 384-byte joint row (research/JOINTS.md) from the joint's frame and
// parameter records, both rigid bodies and the step context. The body is a
// mechanical one-statement-per-instruction transcription
// (tools/listing_transcriber), not a semantic rewrite. Nothing here is
// hardware-verified Xbox arithmetic.
namespace skate3::research {

// Vector backend: the FeatureOps VMX entries (lanes, vnmsubfp, vmsum3fp,
// vrefp, vrsqrtefp, vcmp*fp, fsubs) plus vminfp/vmaxfp.
struct JointBuildOps {
    FeatureOps feature;
    std::uint32_t (*vector_min)(std::uint32_t, std::uint32_t);
    std::uint32_t (*vector_max)(std::uint32_t, std::uint32_t);
};
JointBuildOps reference_joint_build_candidate();
// DIAGNOSTIC ONLY: the unchanged Rust reference's host arithmetic.
JointBuildOps rust_policy_joint_build_candidate();

// Guest records, host-order words. Guest pointers stay opaque: the Joint's
// own pointer fields (+0 frames, +4 parameters, +16 body A, +20 body B) are
// bound here as host records and their words are never read.
struct JointBuildInputs {
    std::array<std::uint32_t, 8> joint{};        // Joint+0..+31; only +28 is read, and its +76 store is overwritten
    std::uint32_t joint_address{};               // opaque guest Joint*, copied to row +204
    std::array<std::uint32_t, 20> frames{};      // 80-byte frame record (Joint+0 target)
    std::array<std::uint32_t, 16> parameters{};  // 64-byte parameter record (Joint+4 target)
    BodyWords body_a{}, body_b{};                // rigid bodies +0..+175
    // r5 object (batch builder 82AE39D0's r3). Only the 16-byte lvlx at +160
    // (time step in lane 0) is read; the lvlx is a full load only because the
    // object is assumed 16-byte aligned, as the guest allocator provides.
    std::array<std::uint32_t, 44> context{};
};
JointWords build_joint_row_candidate(const JointBuildInputs&, JointBuildOps);

namespace tu3_words {
// Runtime globals read by 82AE3BC8, both filled by CRT initializers listed in
// the table at 82FA5A00 (constants, not tuning): 830BDE50 = splat .rdata
// 822F8FEC, 830BDE60 = splat .rdata 8206D108.
inline constexpr std::uint32_t joint_near_parallel = 0x3F7FFF58;
inline constexpr std::uint32_t joint_finite_infinity = 0x7F7FFFFF;
}
}
