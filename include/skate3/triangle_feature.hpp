#pragma once
#include "skate3/collision.hpp"
#include "skate3/physics_probe.hpp"
#include <span>
#include <vector>

// Native world-triangle feature selection candidates, translated from the
// supplied TU3 candidate image (see research/TRIANGLE_FEATURES.md):
//
//   ClusteredMesh::GetUnitVolumes edge decode   82AC8DBC..82AC8EC4
//   TriangleVolume constructor defaults          82AC7770
//   Triangle normal cache                        82AC75B8
//   TriangleVolume::CreateGPInstance (static)    82ADE468
//   FixUpTriangleResult                          82AD3130 (+ 82AD2860, 82AD2928,
//                                                82AD2A50, 82AD2BF0, 82AD2CB0, 82AD2E00)
//   World separation limit                       8277BF0C..8277BF88
//
// These are feature SELECTION/FILTER kernels. They do not generate contact
// points from a moving primitive (no primitive pair query, SAT, clipping or
// manifold reduction is implemented here) and are not a wheel model.
// Nothing here is hardware-verified Xbox arithmetic.
namespace skate3::research {

// Explicit numerical backend. Vector entries model VMX lanes (vaddfp, vmulfp,
// vmaddfp, vnmsubfp, vmsum3fp, vrsqrtefp, vrefp, vcmp*fp); scalar entries model
// FPU single operations (fadds/fmuls/fdivs). fcmpu/fsel/fabs/fneg are bit-exact
// host operations and are not injectable. Missing entries are rejected.
struct FeatureOps {
    Binary32Ops vector;
    float (*negative_multiply_subtract)(float,float,float); // -(a*b-c)
    std::uint32_t (*dot3)(const VectorWords&,const VectorWords&);
    std::uint32_t (*reciprocal_sqrt_estimate)(std::uint32_t);
    std::uint32_t (*reciprocal_estimate)(std::uint32_t);
    bool (*greater)(float,float);
    bool (*greater_equal)(float,float);
    bool (*equal)(float,float);
    Binary32Ops scalar;
    float (*scalar_divide)(float,float);
};
// Existing project reference candidates: software-FTZ VMX lanes, pairwise
// Dot3, the reused ReXGlue rsqrte table and the existing VREFP 1/x lowering.
FeatureOps reference_feature_candidate();
// DIAGNOSTIC ONLY: host arithmetic matching the unchanged Rust reference's
// native_arithmetic.rs (exact 1/sqrt, 1/x, left-to-right Dot3, fma(-a,b,c)).
// Used to separate translation differences from arithmetic-policy differences.
FeatureOps rust_policy_feature_candidate();

// Evidence-backed words (all from the supplied TU3 candidate image).
namespace tu3_words {
// 830BDD40 is zero in the post-loader image; CRT initializer 82F837D8 splats
// 8212BF78 into it before gameplay. Used by 82AC75B8 and Feature planes.
inline constexpr std::uint32_t crt_normal_threshold = 0x34000000;
// Static initial value of BOTH runtime globals 82FD55F4 / 82FD55F8, copied
// from .rdata 822F87E4 by 8266BC2C and 8277AC1C. 8275D610 later overwrites
// 82FD55F8 with Attribulator physics/default.TriangleEdgeCullingTolerance
// (layout +0x20). See FixupSettings.
inline constexpr std::uint32_t initial_face_tolerance = 0x3F7FF62B;
// DATA, not code: physics/default.TriangleEdgeCullingTolerance as shipped in
// the retail db.big (SHA-256 b5c5967a...), read with the merged VLT reader.
// It is what 8275D610 stores into 82FD55F8 when that collection is unmodified.
inline constexpr std::uint32_t stock_triangle_edge_culling_tolerance = 0x3F800000;
inline constexpr std::uint32_t prediction_step = 0x3C888889; // 820849C8, literal 1/60
}

// TriangleVolume words written by GetUnitVolumes (+68..+92 of the Volume).
// `flags` is Volume+92 INCLUDING the normal-cache dirty bit 2.
struct TriangleVolumeEdges {
    std::uint32_t flags{};
    std::array<std::uint32_t,3> cosines{}; // +68, +72, +76: edge byte 0, 1, 2
};
// Edge byte i describes authored corner i -> corner i+1. Native shift
// semantics are kept for exponent codes 28..31 (no rejection, no clamp).
TriangleVolumeEdges decode_unit_edges(const Triangle&, FeatureOps);

namespace triangle_flags {
inline constexpr std::uint32_t normal_dirty = 0x2;
inline constexpr std::uint32_t one_sided = 0x10;
inline constexpr std::uint32_t edge_convex_0 = 0x20;   // << i
inline constexpr std::uint32_t use_edge_cosines = 0x100;
inline constexpr std::uint32_t vertex_disabled_0 = 0x200; // << i
}

// Typed GPTriangle fields; byte offsets in comments. Guest pointer +132 and the
// type words +136..+176 are deliberately not represented. Vertex W lanes are
// supplied by the caller (native compressed-vertex W lanes are not reproduced);
// analysis shows no recovered path here lets W influence an XYZ lane.
struct GpTriangle {
    std::array<VectorWords,3> vertices{}; // +0, +32, +48
    VectorWords normal{};                 // +16
    std::array<VectorWords,3> edges{};    // +64 p2-p0, +80 p1-p2, +96 p0-p1 (unit)
    VectorWords lengths{};                // +112 (len0, len1, len2, len0)
    std::uint32_t fatness{};              // +128
    std::uint32_t flags{};                // +148 (dirty bit already cleared)
    std::array<std::uint32_t,3> edge_cosines{}; // +152..+160
};
struct GpBuildTrace {
    VectorWords raw_normal{};
    std::uint32_t normal_squared{};
    bool normalized{};
    std::array<std::uint32_t,3> inverse_lengths{};
};
// Static (identity-transform) CreateGPInstance. `normal_threshold` is the live
// 830BDD40 word; pass tu3_words::crt_normal_threshold for the recovered value.
// Requires the dirty bit (always set by the 82AC7770 constructor).
GpTriangle build_gp_triangle(const std::array<VectorWords,3>& vertices, const TriangleVolumeEdges&,
                             std::uint32_t fatness, std::uint32_t normal_threshold,
                             FeatureOps, GpBuildTrace* = nullptr);
// GetUnitVolumes -> constructor (fatness 0) -> CreateGPInstance, W lanes = 1.0.
GpTriangle build_world_gp_triangle(const Triangle&, std::uint32_t normal_threshold,
                                   FeatureOps, GpBuildTrace* = nullptr);

enum class TriangleRegion : std::uint32_t {
    face=0, edge0=1, edge1=2, vertex1=3, edge2=4, vertex0=5, vertex2=6
};
// 82AD2A50 on an already normalized in-plane direction.
TriangleRegion classify_triangle_direction(const GpTriangle&, const VectorWords& direction, FeatureOps);

struct FixupSettings {
    std::uint32_t edge_cos_bend_normal_threshold{}; // f1 (query settings +4)
    std::uint32_t convexity_epsilon{};              // f2 (query settings +8)
    bool is_object{};                               // r9 (query context +61)
    // Runtime globals; there is NO default. 82FD55F4 gates classification;
    // 82FD55F8 is the edgeless-triangle threshold that 8275D610 can overwrite.
    std::uint32_t face_tolerance{};
    std::uint32_t edgeless_face_tolerance{};
};
struct ContactPairWords { VectorWords a{}, b{}; };

enum class FixupPath : std::uint32_t {
    edgeless_face, edgeless_projection_accept, edgeless_backside_reject, edgeless_feature_flag,
    face_one_sided, face_two_sided,
    edge_one_sided_convex, edge_one_sided_object_flat, edge_one_sided_bend_rejected, edge_one_sided_bend,
    edge_two_sided,
    vertex_one_sided_cosines, vertex_one_sided_disabled_reject, vertex_one_sided_disabled_bend,
    vertex_two_sided_disabled_reject, vertex_two_sided_cosines
};
struct FixupTrace {
    VectorWords toward{};
    std::uint32_t projection{};
    TriangleRegion region{};
    bool classified{}; // false when |projection| failed the face tolerance gate
    VectorWords classification_direction{};
    FixupPath path{};
    bool bent{};
    VectorWords bend_direction{};
};
struct FixupResult {
    bool accepted{};
    std::uint32_t native_return{}; // r3: may be a nonzero flag mask, e.g. 0x20
    FixupTrace trace{};
};
// 82AD3130. `normal` and the selected side of each pair may be rewritten when
// the result bends. At most 16 pairs (native +528 capacity) are accepted.
FixupResult fix_up_triangle_candidate(const GpTriangle&, VectorWords& normal,
                                      std::span<ContactPairWords> contacts, bool reverse,
                                      const FixupSettings&, FeatureOps);

// 8277BF0C..8277BF88: predicted approach uses the literal 1/60, not caller dt.
std::uint32_t world_separation_limit_candidate(const VectorWords& velocity, const VectorWords& triangle_normal,
                                               std::uint32_t volume_padding, std::uint32_t maximum_separating_distance,
                                               FeatureOps);

struct WorldFeatureSurvey {
    std::uint64_t triangles{}, with_edge_bytes{}, edgeless{}, one_sided{};
    std::uint64_t convex_edges{}, disabled_vertices{}, exponent_codes_28_to_31{};
    std::uint64_t unnormalized_normals{}, nonfinite_words{};
    std::array<std::uint64_t,32> exponent_histogram{};
};
std::vector<GpTriangle> build_world_gp_triangles(std::span<const Triangle>, std::uint32_t normal_threshold,
                                                 FeatureOps, WorldFeatureSurvey* = nullptr);
} // namespace skate3::research
