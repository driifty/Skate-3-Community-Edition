#pragma once
#include "skate3/triangle_feature.hpp"
#include <array>

// Native physics/world primitive pair query candidates, translated from the
// supplied TU3 candidate image (see research/WORLD_QUERY.md):
//
//   Physics/world pair query (called by 8277BC58)   8277B720
//   Separating-direction dispatch, table 82FD56F0    82AD3AF0
//   Generic SAT                                      82ACF070 (+ leaf 82ACEA30 axes)
//   GP callbacks, static table 82FD5870 (type 1/3):
//     sphere   maximum feature / project / batch     82ADD7E0 / 82ADD800 / 82ADD820
//     triangle maximum feature / project / batch     82ADDD68 (+ leaf 82AC6F88) / 82ADE3B8 / 82ADE400
//   FindFeatureIntersectionPrism                     82ACE190: point/point, point/segment
//                                                    (82AC6EE8) and point/face (82ACC160) paths
//   GP instances                                     sphere 82ADD860 (no transform), triangle 82ADE468
//
// Full queries support sphere/capsule/triangle/box GP types1..4 through the
// recovered SAT, feature and prism paths, and the cylinder (type 5, 2026-11-09:
// research/CYLINDER_GP.md) through its own candidate SAT (82ACFE70 / 82ACFEC8),
// interval and feature callbacks; AddRimToRimCandidates (cylinder pairs) is not
// ported. Capsule/box/cylinder callbacks require explicit caller scratch.
// Unrecovered paths throw, never approximate.
// Nothing here is hardware-verified Xbox arithmetic.
namespace skate3::research {

// FeatureOps plus the VMX min/max used by the triangle interval callbacks.
// ReXGlue lowers vminfp/vmaxfp to SSE min/max under flush mode: the SECOND
// operand is selected on unordered or equal. The AltiVec architectural rule
// (NaN propagation, -0 < +0) differs; neither is hardware-verified.
struct QueryOps {
    FeatureOps feature;
    std::uint32_t (*vector_min)(std::uint32_t, std::uint32_t);
    std::uint32_t (*vector_max)(std::uint32_t, std::uint32_t);
};
QueryOps reference_query_candidate();
// DIAGNOSTIC ONLY: rust_policy_feature_candidate plus Rust's `a < b ? a : b`.
QueryOps rust_policy_query_candidate();

enum class GpType : std::uint32_t { sphere = 1, capsule = 2, triangle = 3, box = 4, cylinder = 5 };

// Native 192-byte GP instance as 48 host-order words. Word 32 (+128) is the
// fatness (a sphere's radius), word 33 (+132) the guest Volume pointer and
// word 34 (+136) a second guest word: both are opaque and only copied.
// +140/+141 (word 35, big-endian bytes) are the normal/edge counts, +144 the
// type and +148 the flags. Callback words +164..+176 are not stored; dispatch
// uses the type, as the static table 82FD5870 does.
struct GpInstance {
    std::array<std::uint32_t, 48> words{};
    GpType type() const { return static_cast<GpType>(words[36]); }
    std::uint32_t normal_count() const { return words[35] >> 24; }
    std::uint32_t edge_count() const { return (words[35] >> 16) & 0xFFu; }
    std::uint32_t fatness() const { return words[32]; }
};
// 82ADD860 static path: centre is Volume+48 (all four lanes), radius Volume+80.
GpInstance sphere_gp_instance(const VectorWords& center, std::uint32_t radius, std::uint32_t volume_flags,
                              std::uint32_t volume_word);
// 82ADE468 layout of an already built GpTriangle (+140 = 1 normal, +141 = 3 edges).
GpInstance triangle_gp_instance(const GpTriangle&, std::uint32_t volume_word);
// 82AD9B68 CapsuleVolume::CreateGPInstance. Volume +48 centre, +32 axis, +68
// half-length, +80 radius, +92 flags. `transform` = rows 0..2 and translation
// (the dispatch passes the part world matrix, entry +144) or null for the
// static path. Native read-modify-write: only lane 0 of +112 (word 28) and the
// +140/+141 bytes are written, so `gp` keeps its other previous words there.
void capsule_gp_instance(const VectorWords& center, const VectorWords& axis, std::uint32_t half_length,
                         std::uint32_t radius, std::uint32_t volume_flags, std::uint32_t volume_word,
                         const std::array<VectorWords, 4>* transform, GpInstance& gp, QueryOps);
GpTriangle gp_triangle_view(const GpInstance&);
// ==== cylinder (GP type 5) ==== RECOVERED (IDA copy research/private/tu3/symbols/sk83_tu3-cyl.i64; the session notes' cylinder-gp.md):
// CylinderVolume::CreateGPInstance 82ADB780 with the volume already in world space: `position` its centre, x / y / z its rows (z =
// the cylinder axis). Writes +0 P, +0x10 Z, +0x20 Y, +0x30 X, +0x40 Z, +0x70 lanes 0 / 1 (half-height, radius; lanes 2 / 3 kept),
// +0x80 fatness, +0x84 the volume word, +0x88 0, the +0x8C / +0x8D bytes 1 / 1, +0x90 type 5, +0x94 flags; +0x50 / +0x60 untouched.
void cylinder_gp_instance(const VectorWords& position, const VectorWords& x, const VectorWords& y, const VectorWords& z,
                          std::uint32_t half_height, std::uint32_t radius, std::uint32_t fatness, std::uint32_t volume_flags,
                          std::uint32_t volume_word, GpInstance& gp);

// 82ACEA30. Writes up to 16 candidate axes, including the native speculative
// raw store at the next slot when a candidate is rejected. Returns the count;
// zero is the native null return.
std::uint32_t separating_axis_candidates(const GpInstance& a, const GpInstance& b,
                                         std::array<VectorWords, 16>& axes, QueryOps);

// Native 48-byte interval: min (+0), max (+16); +32 is never written.
struct GpInterval { VectorWords min{}, max{}; };
// +168 single (`batch` false) or +172 batch callback for sphere/capsule/triangle GPs.
GpInterval project_gp(const GpInstance&, const VectorWords& direction, bool batch, QueryOps);

struct SeparatingDirection {
    VectorWords separation{}; // splat of the best separation (82ACF424..F434)
    VectorWords normal{};     // A toward B
    std::array<VectorWords, 16> axes{};
    std::uint32_t axis_count{};  // after the native (0,0,1,0) substitution
    bool null_axes{};            // 82ACEA30 returned null
    std::uint32_t selected{};
    bool flipped{};
};
// 82ACF070 (generic). Callable for sphere/triangle pairs only.
SeparatingDirection generic_separating_direction(const GpInstance& a, const GpInstance& b, QueryOps);
// 82AD3AF0: table 82FD56F0[type_a * 6 + type_b]. Only generic entries whose GP
// batch callbacks are recovered are accepted.
SeparatingDirection pair_separating_direction(const GpInstance& a, const GpInstance& b, QueryOps);

// Native 576-byte maximum-feature record as host-order words:
//   +0 tag, +16 + 64*i segment i {origin, direction, edge plane, length},
//   +528 face normal, +544 point, +560 segment count.
struct MaximumFeature {
    std::array<std::uint32_t, 144> words{};
    std::uint32_t tag() const { return words[0]; }
    std::uint32_t count() const { return words[140]; }
};
struct GpFeatureScratch {
    std::array<std::uint32_t,16> capsule_segment{};
    VectorWords box_edge_plane{};
    VectorWords cylinder_edge_plane{}; // 82ADA958's side-edge feature leaves its plane word unwritten (the caller's stale v61)
};
// +164 callback. `mode` is r4 (1 for A, 0 for B in 8277B720). `normal_threshold`
// is the live 830BDD40 word read by 82AC6F88 (tu3_words::crt_normal_threshold).
// Words the native callback does not write keep the caller's values.
void maximum_feature(const GpInstance&, std::uint32_t mode, const VectorWords& direction,
                     std::uint32_t normal_threshold, MaximumFeature& out, QueryOps, GpFeatureScratch* = nullptr);

// 82AC6E50. The plane vector (scratch words 8..11) is native caller scratch
// and deliberately preserved. Threshold is the live 830BDD40 word.
void initialize_feature_segment_candidate(std::array<std::uint32_t,16>& scratch,
    const VectorWords& origin,const VectorWords& end,std::uint32_t normal_threshold,QueryOps);
// 82AD98A0. Capsule axis at +64, half-length at +112, centre at +0.
// Explicit scratch prevents silently fabricating the native unwritten plane.
// This callback alone does not enable capsule pair queries or identify board shapes.
void capsule_maximum_feature_candidate(const GpInstance&,const VectorWords& direction,
    MaximumFeature& out,std::array<std::uint32_t,16>& segment_scratch,std::uint32_t normal_threshold,QueryOps);

// 82AC6EE8 on a segment record (words origin[4], direction[4], plane[4], length[4]).
// Returns the native region: 1 before, 2 interior, 3 after.
std::uint32_t closest_point_on_feature_segment(const std::array<std::uint32_t, 16>& segment,
                                               VectorWords& point, QueryOps);

// Native 544-byte prism: A points +0 (16 x 16), B points +256, override normal
// +512, count +528, override flag +532 (caller clears it).
struct FeaturePrism {
    std::array<std::uint32_t, 136> words{};
    std::uint32_t count() const { return words[132]; }
};
// 82ACE190: point, segment and face paths (face/face via world_kernels).
// `normal_threshold` is the live 830BDD40 vector read by the specialized
// quad paths 82ACCEF0/82ACD7D8 (tu3_words::crt_normal_threshold).
std::uint32_t find_feature_intersection_prism(FeaturePrism&, MaximumFeature& a, MaximumFeature& b,
                                              const VectorWords& normal, std::uint32_t normal_threshold, QueryOps);

// 8277B720 output record (r6) as host-order words: +0/+4 A/B word +132, +8/+12
// A/B word +136, +16 count, +32 normal (B toward A), then pair i at +48 + 32*i
// (A point) and +64 + 32*i (B point). Words +20..+28 are never written.
struct PairQueryRecord { std::array<std::uint32_t, 144> words{}; };

struct PairQueryTrace {
    std::uint32_t separation{};          // f1 from 82AD3AF0
    VectorWords initial_normal{};        // A toward B
    bool separation_rejected{};
    FeaturePrism prism{};                // after 82ACE190
    std::uint32_t prism_return{};
    bool refinement_tested{};            // count == 1
    std::uint32_t refinement_length{};
    bool override_direction{};           // prism +532 after the count==1 gate
    bool refined{};                      // all-lane >= separation
    bool refined_flip{};
    bool fixup_called{};
    FixupResult fixup{};
    VectorWords final_normal{};          // A toward B, before publication negates it
};
struct PairQueryResult {
    std::uint32_t native_return{};       // r3: count, or 0
    PairQueryTrace trace{};
};
// 8277B720. `limit` is f1 (see world_separation_limit_candidate); the fixup
// settings carry f2/f3/r9 and the runtime face tolerances. The record is
// published even when the fixup rejects (native r3 = 0 in that case).
PairQueryResult world_pair_query_candidate(const GpInstance& a, const GpInstance& b, std::uint32_t limit,
                                           const FixupSettings&, std::uint32_t normal_threshold,
                                           PairQueryRecord& out, QueryOps, GpFeatureScratch* = nullptr);
// 82AD43A8: general assembly volume pair, triangle A then B correction,
// is_object=false, rejected fixups do NOT publish. `limit` already contains
// (padding_b + padding_a) + additional padding in native scalar order.
PairQueryResult primitive_pair_query_candidate(const GpInstance&,const GpInstance&,std::uint32_t limit,
    const FixupSettings&,std::uint32_t normal_threshold,PairQueryRecord&,QueryOps,GpFeatureScratch* = nullptr);
} // namespace skate3::research
