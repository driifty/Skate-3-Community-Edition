// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== online ==== A challenge trigger tester (the skater's cylinder) against a trigger box, computed exactly as the Skate 2
// Rust port computes it, so both games derive the same trigger enter / exit ticks from the same facts.
//
// Reference (Rust, read only): crates/skate2-core/src/session/selected_session_career.rs career_collisions,
// challenge/trigger_tester.rs, physics/collision/narrow_phase.rs, physics/grind_data_octree.rs and
// camera/graph/trigger_camera_group.rs. Every operation is single precision in the Rust order; Rust's f32::mul_add is
// std::fma here and Rust never contracts a * b + c on its own, so nothing here may be contracted either (the targets that
// include this build with /fp:strict). Rust's f32 `sum()` folds from -0.0, i.e. it is the plain left-to-right sum.
//
// The trigger box is the volume's world box as park_world_data.cpp composes it (rows = box rows x item rows, centre =
// box centre x item rows + item translation, plain multiply-adds). The Rust port composes with compose_affine, whose axes
// are the same plain sums but whose translation is a chain of fmas (transform_point). The parks' items are identity
// rotations, for which both give the same bits; an item with a real rotation could differ in the last bit of the centre.
#include "skate3/assets/park_world_data.hpp"

#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <utility>

namespace online_trigger {

using V3 = std::array<float, 3>;
using Affine = std::array<float, 16>; // Matrix44Affine: three axes, then the position (4 floats each)

// ---------------------------------------------------------------- vector helpers (narrow_phase.rs 4469-4509)

inline V3 sub(const V3& a, const V3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
inline V3 add(const V3& a, const V3& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
inline V3 scale(const V3& a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }
inline V3 negate(const V3& a) { return {-a[0], -a[1], -a[2]}; }
// narrow_phase.rs dot: left[0].mul_add(right[0], left[1].mul_add(right[1], left[2] * right[2]))
inline float dot(const V3& a, const V3& b) { return std::fma(a[0], b[0], std::fma(a[1], b[1], a[2] * b[2])); }
inline float length_squared(const V3& a) { return dot(a, a); }
// narrow_phase.rs cross (and trigger_tester.rs cross: the same expression)
inline V3 cross(const V3& a, const V3& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
// narrow_phase.rs normalize_or_zero
inline V3 normalize_or_zero(const V3& a) {
    const float squared = length_squared(a);
    if (squared == 0.f) return {0.f, 0.f, 0.f};
    const float inverse = 1.f / std::sqrt(squared);
    return scale(a, inverse);
}

// ---------------------------------------------------------------- the tester (trigger_tester.rs)

// trigger_tester.rs dot: the plain a0*b0 + a1*b1 + a2*b2 (no mul_add)
inline float tester_dot(const V3& a, const V3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
// trigger_tester.rs normalize
inline V3 tester_normalize(const V3& v) {
    const float length_squared_ = tester_dot(v, v);
    if (length_squared_ == 0.f) return {0.f, 0.f, 0.f};
    const float inverse = 1.f / std::sqrt(length_squared_);
    return {v[0] * inverse, v[1] * inverse, v[2] * inverse};
}

// TesterTuning::default (the Challenge_TriggerVolumes cvars): cylinder, width 0.34, height addition 0.05, offset -0.02.
inline constexpr float kTesterWidth = 0.34f;
inline constexpr float kTesterHeightAddition = 0.05f;
inline constexpr float kTesterHeightOffset = -0.02f;

struct Tester {
    Affine transform{};  // x, y, z axes and the position
    float half_height = 0.f; // CylinderVolume shape word 0
    float radius = 0.f;      // CylinderVolume shape word 1 (the width); the volume's own radius (fatness) is 0
};

// trigger_tester.rs generate: TriggerVolumeUtils::GenerateTesterVolume (0x82e20f90), the cylinder case.
inline Tester generate_tester(const V3& base, const V3& top, const V3& centre_of_mass) {
    const V3 down = sub(base, centre_of_mass);
    const V3 reference = down[0] > 0.001f ? V3{1.f, 0.f, 0.f} : V3{0.f, 0.f, 1.f};
    const V3 z = tester_normalize(down);
    const V3 x = tester_normalize(cross(reference, z));
    const V3 y = cross(z, x);
    const V3 rise = sub(top, base);
    const float height = std::sqrt(tester_dot(rise, rise));
    const float half = std::fma(height, 0.5f, kTesterHeightAddition);
    const float offset = kTesterHeightOffset + half;
    const V3 position{base[0] - z[0] * offset, base[1] - z[1] * offset, base[2] - z[2] * offset};
    Tester t;
    t.transform = {x[0], x[1], x[2], 0.f, y[0], y[1], y[2], 0.f, z[0], z[1], z[2], 0.f, position[0], position[1], position[2], 1.f};
    t.half_height = half;
    t.radius = kTesterWidth;
    return t;
}

struct Bounds {
    V3 minimum{}, maximum{};
};

// trigger_tester.rs Tester::bounds (Volume::GetBBox, tight, of the cylinder).
inline Bounds tester_bounds(const Tester& t) {
    const V3 axis{t.transform[8], t.transform[9], t.transform[10]};
    const V3 centre{t.transform[12], t.transform[13], t.transform[14]};
    Bounds b;
    for (std::size_t i = 0; i < 3; ++i) {
        const float extent = std::fabs(axis[i]) * t.half_height + t.radius * std::sqrt(std::fmax(1.f - axis[i] * axis[i], 0.f));
        b.minimum[i] = centre[i] - extent;
        b.maximum[i] = centre[i] + extent;
    }
    return b;
}

// grind_data_octree.rs OctreeBounds::overlaps, the last test of cManagedOctTree::GetCollisions (0x82e238b8) / the RW box
// query (0x824d6af8) against an entry's m_BBox (the trigger item's +64 / +80, trigger_camera_group.rs try_register):
// W ignored, only an ordered > on some axis rejects (touching boxes meet).
inline bool bounds_overlap(const Bounds& a, const Bounds& b) {
    for (std::size_t axis = 0; axis < 3; ++axis)
        if (a.minimum[axis] > b.maximum[axis] || b.minimum[axis] > a.maximum[axis]) return false;
    return true;
}

// ---------------------------------------------------------------- GP primitives (narrow_phase.rs)

enum class GpType { Box, Cylinder };

struct GpPrimitive {
    GpType type = GpType::Box;
    V3 position{};                    // points[0]
    std::array<V3, 3> face_normals{}; // box: the axes; cylinder: z, y, x
    std::array<V3, 3> edge_directions{};
    std::array<float, 3> dimensions{}; // box: half extents; cylinder: half height, radius
    float fatness = 0.f;
};

// narrow_phase.rs transform_point
inline V3 transform_point(const Affine& m, const V3& p) {
    V3 out{};
    for (std::size_t row = 0; row < 3; ++row)
        out[row] = std::fma(m[8 + row], p[2], std::fma(m[4 + row], p[1], std::fma(m[row], p[0], m[12 + row])));
    return out;
}

// narrow_phase.rs compose_affine (outer = the parent transform RenderWare passes to CreateGPInstance, inner = the volume's).
inline Affine compose_affine(const Affine& outer, const Affine& inner) {
    Affine r{};
    for (std::size_t column = 0; column < 3; ++column)
        for (std::size_t row = 0; row < 3; ++row)
            r[column * 4 + row] = outer[0 * 4 + row] * inner[column * 4 + 0] + outer[1 * 4 + row] * inner[column * 4 + 1] +
                                  outer[2 * 4 + row] * inner[column * 4 + 2];
    const V3 t = transform_point(outer, {inner[12], inner[13], inner[14]});
    r[12] = t[0];
    r[13] = t[1];
    r[14] = t[2];
    r[15] = 1.f;
    return r;
}

// GpPrimitive::from_volume (each volume's CreateGPInstance), the cylinder case: the tester's identity volume transform
// composed under the tester transform; fatness is the volume radius (0 for the tester cylinder).
inline GpPrimitive tester_primitive(const Tester& t) {
    static constexpr Affine identity{1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f};
    const Affine m = compose_affine(t.transform, identity);
    const V3 ax{m[0], m[1], m[2]}, ay{m[4], m[5], m[6]}, az{m[8], m[9], m[10]};
    GpPrimitive p;
    p.type = GpType::Cylinder;
    p.position = {m[12], m[13], m[14]};
    p.face_normals = {az, ay, ax};
    p.edge_directions = {az, V3{}, V3{}};
    p.dimensions = {t.half_height, t.radius, 0.f};
    p.fatness = 0.f;
    return p;
}

// GpPrimitive::from_volume, the box case: axes as face normals and edge directions, half extents, fatness = radius.
inline GpPrimitive box_primitive(const skate3::assets::ArenaTriggerVolume& v) {
    GpPrimitive p;
    p.type = GpType::Box;
    p.position = v.rows[3];
    p.face_normals = {v.rows[0], v.rows[1], v.rows[2]};
    p.edge_directions = p.face_normals;
    p.dimensions = v.half_extent;
    p.fatness = v.fatness;
    return p;
}

struct Interval {
    float minimum = 0.f, maximum = 0.f;
};

// GpPrimitive::projection_interval (the shape's GetInterval), box and cylinder; fatness not included.
inline Interval projection_interval(const GpPrimitive& p, const V3& direction) {
    const float centre = dot(p.position, direction);
    float extent = 0.f;
    if (p.type == GpType::Box) {
        extent = std::fabs(dot(p.face_normals[0], direction)) * p.dimensions[0];
        extent = extent + std::fabs(dot(p.face_normals[1], direction)) * p.dimensions[1];
        extent = extent + std::fabs(dot(p.face_normals[2], direction)) * p.dimensions[2];
    } else {
        const float axial = dot(p.edge_directions[0], direction);
        const float radial = std::sqrt(std::fabs(1.f - axial * axial));
        extent = std::fabs(axial) * p.dimensions[0] + radial * p.dimensions[1];
    }
    return {centre - extent, centre + extent};
}

struct Separating {
    V3 direction{};
    float separation = 0.f;
};

// narrow_phase.rs separation_on_direction: the candidate oriented by its larger gap (the original owns a tie).
inline Separating separation_on_direction(const GpPrimitive& first, const GpPrimitive& second, const V3& candidate) {
    const Interval a = projection_interval(first, candidate), b = projection_interval(second, candidate);
    const float first_to_second = b.minimum - a.maximum;
    const float second_to_first = a.minimum - b.maximum;
    if (second_to_first > first_to_second) return {negate(candidate), second_to_first};
    return {candidate, first_to_second};
}

// narrow_phase.rs best_separating_direction_from_candidates: the cylinder ChooseBestCandidate (0x82adafb0), strict
// first-best (a later candidate replaces the winner only with a strictly greater separation).
template <std::size_t N>
inline Separating best_separating_direction(const GpPrimitive& first, const GpPrimitive& second, const std::array<V3, N>& candidates) {
    Separating best = separation_on_direction(first, second, candidates[0]);
    for (std::size_t i = 1; i < N; ++i) {
        const Separating current = separation_on_direction(first, second, candidates[i]);
        if (current.separation > best.separation) best = current;
    }
    return best;
}

// narrow_phase.rs line_edge_separating_candidate: AddLineToEdgeCandidate (0x82acac68).
inline V3 line_edge_separating_candidate(const V3& line_base, const V3& line_direction, const V3& edge_base, const V3& edge_direction,
                                         float edge_middle, float edge_half_length) {
    const V3 line_edge_cross = cross(line_direction, edge_direction);
    if (FLT_MIN > length_squared(line_edge_cross)) {
        const V3 base_delta = sub(line_base, edge_base);
        const V3 parallel_candidate = cross(cross(line_direction, base_delta), line_direction);
        if (FLT_MIN > length_squared(parallel_candidate)) return line_direction;
        return normalize_or_zero(parallel_candidate);
    }
    const V3 edge_parameter_plane = cross(line_direction, line_edge_cross);
    const float edge_parameter = dot(edge_parameter_plane, sub(line_base, edge_base)) / dot(edge_parameter_plane, edge_direction);
    const float edge_offset = edge_parameter - edge_middle;
    bool clamped = false;
    float parameter = 0.f;
    if (edge_offset > edge_half_length) {
        clamped = true;
        parameter = edge_middle + edge_half_length;
    } else if (-edge_half_length > edge_offset) {
        clamped = true;
        parameter = edge_middle - edge_half_length;
    }
    if (clamped) {
        const V3 endpoint = add(edge_base, scale(edge_direction, parameter));
        // as the executable: the endpoint itself goes into the double cross (line_base is not subtracted)
        return normalize_or_zero(cross(line_direction, cross(endpoint, line_direction)));
    }
    return normalize_or_zero(line_edge_cross);
}

// narrow_phase.rs nearest_rim_point
inline V3 nearest_rim_point(const V3& centre, const V3& normal, float radius, const V3& point) {
    const V3 centre_delta = sub(point, centre);
    const float axial = dot(centre_delta, normal);
    V3 radial{};
    for (std::size_t i = 0; i < 3; ++i) radial[i] = std::fma(normal[i], -axial, centre_delta[i]);
    const float radial_squared = length_squared(radial);
    const V3 radial_direction = FLT_MIN > radial_squared ? radial : scale(radial, 1.f / std::sqrt(radial_squared));
    V3 out{};
    for (std::size_t i = 0; i < 3; ++i) out[i] = std::fma(radial_direction[i], radius, centre[i]);
    return out;
}

// narrow_phase.rs rim_edge_pair_candidate
inline V3 rim_edge_pair_candidate(const V3& centre, const V3& normal, const V3& edge_direction, const V3& rim, const V3& edge) {
    const V3 pair_delta = sub(edge, rim);
    const float pair_delta_squared = length_squared(pair_delta);
    if (pair_delta_squared > FLT_MIN) return scale(pair_delta, 1.f / std::sqrt(pair_delta_squared));
    const V3 fallback = cross(cross(sub(rim, centre), normal), edge_direction);
    const float fallback_squared = length_squared(fallback);
    if (fallback_squared > FLT_MIN) return scale(fallback, 1.f / std::sqrt(fallback_squared));
    return normal;
}

// narrow_phase.rs rim_to_edge_separating_candidate: RimToEdge (0x82ad3710).
inline V3 rim_to_edge_separating_candidate(const V3& centre, const V3& normal, float radius, const V3& edge_start, const V3& edge_end) {
    const V3 edge_direction = sub(edge_end, edge_start);
    const bool reversed = dot(edge_direction, normal) < 0.f;
    V3 lower_edge = reversed ? edge_end : edge_start;
    const V3 first_upper = reversed ? edge_start : edge_end;

    const V3 edge_in_rim_plane = cross(cross(normal, edge_direction), normal);
    const float projection_denominator = dot(edge_direction, edge_in_rim_plane);
    const float projection_numerator = dot(sub(centre, edge_start), edge_in_rim_plane);
    const float projection_parameter =
        projection_denominator > 0.f ? projection_numerator / projection_denominator : projection_numerator * projection_denominator;
    V3 projected_edge{};
    for (std::size_t i = 0; i < 3; ++i) projected_edge[i] = std::fma(edge_direction[i], projection_parameter, edge_start[i]);

    V3 upper_edge = (projection_parameter > 0.f && 1.f > projection_parameter) ? projected_edge : first_upper;
    V3 upper_rim = nearest_rim_point(centre, normal, radius, upper_edge);
    float upper_metric = dot(sub(upper_rim, upper_edge), edge_direction);
    V3 lower_rim = nearest_rim_point(centre, normal, radius, lower_edge);
    float lower_metric = dot(sub(lower_rim, lower_edge), edge_direction);

    if (upper_metric * lower_metric > 0.f) {
        if (std::fabs(lower_metric) > std::fabs(upper_metric)) return rim_edge_pair_candidate(centre, normal, edge_direction, upper_rim, upper_edge);
        return rim_edge_pair_candidate(centre, normal, edge_direction, lower_rim, lower_edge);
    }
    if (lower_metric > upper_metric) {
        std::swap(upper_edge, lower_edge);
        std::swap(upper_rim, lower_rim);
        std::swap(upper_metric, lower_metric);
    }
    float weight = 1.f;
    for (int iteration = 0; iteration < 10; ++iteration) {
        if (!(upper_metric > lower_metric)) break; // partial_cmp != Greater (NaN stops too)
        const float metric_span = upper_metric - lower_metric;
        const float weight_denominator = weight + 1.f;
        weight *= 0.5f;
        const float interpolation = (upper_metric / metric_span + weight) / weight_denominator;
        const float complement = 1.f - interpolation;
        V3 edge{};
        for (std::size_t i = 0; i < 3; ++i) edge[i] = std::fma(lower_edge[i], interpolation, upper_edge[i] * complement);
        const V3 rim = nearest_rim_point(centre, normal, radius, edge);
        const float metric = dot(sub(rim, edge), edge_direction);
        if (0.f > metric) {
            lower_edge = edge;
            lower_rim = rim;
            lower_metric = metric;
        } else {
            upper_edge = edge;
            upper_rim = rim;
            upper_metric = metric;
        }
    }
    if (upper_metric > -lower_metric) return rim_edge_pair_candidate(centre, normal, edge_direction, lower_rim, lower_edge);
    return rim_edge_pair_candidate(centre, normal, edge_direction, upper_rim, upper_edge);
}

// narrow_phase.rs rim_to_parametric_edge_separating_candidate
inline V3 rim_to_parametric_edge_separating_candidate(const V3& rim_centre, const V3& rim_normal, float rim_radius, const V3& edge_base,
                                                      const V3& edge_direction, float edge_middle, float edge_half_length) {
    const float lower = edge_middle - edge_half_length;
    const float upper = edge_middle + edge_half_length;
    V3 edge_start{}, edge_end{};
    for (std::size_t i = 0; i < 3; ++i) {
        edge_start[i] = std::fma(edge_direction[i], lower, edge_base[i]);
        edge_end[i] = std::fma(edge_direction[i], upper, edge_base[i]);
    }
    return rim_to_edge_separating_candidate(rim_centre, rim_normal, rim_radius, edge_start, edge_end);
}

// narrow_phase.rs box_signed_extents_toward
inline std::array<float, 3> box_signed_extents_toward(const GpPrimitive& box, const V3& point) {
    const V3 delta = sub(point, box.position);
    std::array<float, 3> out{};
    for (std::size_t a = 0; a < 3; ++a) out[a] = 0.f > dot(delta, box.edge_directions[a]) ? -box.dimensions[a] : box.dimensions[a];
    return out;
}

// narrow_phase.rs box_signed_extents_along
inline std::array<float, 3> box_signed_extents_along(const GpPrimitive& box, const V3& direction) {
    std::array<float, 3> out{};
    for (std::size_t a = 0; a < 3; ++a) out[a] = 0.f > dot(direction, box.edge_directions[a]) ? -box.dimensions[a] : box.dimensions[a];
    return out;
}

// narrow_phase.rs box_corner_from_signed_extents
inline V3 box_corner_from_signed_extents(const GpPrimitive& box, const std::array<float, 3>& signed_extents) {
    V3 out{};
    for (std::size_t c = 0; c < 3; ++c) {
        const float first_two = std::fma(box.edge_directions[0][c], signed_extents[0], box.edge_directions[1][c] * signed_extents[1]);
        const float offset = std::fma(box.edge_directions[2][c], signed_extents[2], first_two);
        out[c] = offset + box.position[c];
    }
    return out;
}

// narrow_phase.rs cylinder_box_separating_candidates: the cylinder/box slice of GetCandidates (0x82ad4f68), its
// 16 entries in order: the cylinder axis, the three box normals, each cap rim (positive axis as both rims' normal) against
// the three edges at the box corner toward that cap, then the centre line against the six silhouette edges.
inline std::array<V3, 16> cylinder_box_separating_candidates(const GpPrimitive& cylinder, const GpPrimitive& box) {
    const V3 centre = cylinder.position;
    const V3 axis = cylinder.edge_directions[0];
    const float half_length = cylinder.dimensions[0];
    const float radius = cylinder.dimensions[1];
    V3 positive_cap{};
    for (std::size_t i = 0; i < 3; ++i) positive_cap[i] = std::fma(axis[i], half_length, centre[i]);
    const V3 negative_cap = sub(centre, scale(axis, half_length));

    std::array<V3, 16> c{};
    std::size_t n = 0;
    c[n++] = axis;
    for (const V3& normal : box.face_normals) c[n++] = normal;
    for (const V3& cap : {positive_cap, negative_cap}) {
        const auto signed_extents = box_signed_extents_toward(box, cap);
        const V3 corner = box_corner_from_signed_extents(box, signed_extents);
        for (std::size_t a = 0; a < 3; ++a)
            c[n++] = rim_to_parametric_edge_separating_candidate(cap, axis, radius, corner, box.edge_directions[a], -signed_extents[a],
                                                                 box.dimensions[a]);
    }
    const auto s = box_signed_extents_along(box, axis);
    const std::array<V3, 3> silhouette{box_corner_from_signed_extents(box, {-s[0], s[1], s[2]}),
                                       box_corner_from_signed_extents(box, {s[0], -s[1], s[2]}),
                                       box_corner_from_signed_extents(box, {s[0], s[1], -s[2]})};
    static constexpr std::array<std::array<std::size_t, 2>, 6> pairs{{{0, 1}, {0, 2}, {1, 2}, {1, 0}, {2, 0}, {2, 1}}};
    for (const auto& [corner, edge_axis] : pairs)
        c[n++] = line_edge_separating_candidate(centre, axis, silhouette[corner], box.edge_directions[edge_axis], -s[edge_axis],
                                                box.dimensions[edge_axis]);
    return c;
}

// narrow_phase.rs rw_overlap for (cylinder, box): rw::collision::Overlap (0x82ad6188) through
// cylinder_box_separating_direction; `separation > (fatness1 + fatness2) + padding` rejects (unordered overlaps), every
// feature-prism branch after it returns success.
inline bool rw_overlap(const GpPrimitive& cylinder, const GpPrimitive& box, float padding) {
    const Separating best = best_separating_direction(cylinder, box, cylinder_box_separating_candidates(cylinder, box));
    return !(best.separation > (cylinder.fatness + box.fatness) + padding);
}

// selected_session_career.rs career_collisions for one challenge volume: TriggerVolumeUtils::GenerateTesterVolume, the
// octree's bounds test against the item's m_BBox, then IsColldingWithTriggerVolume (0x82e213b8): Overlap with padding 0.
// The caller skips frames whose tester is not valid (they keep the previous list).
inline bool tester_overlaps(const V3& base, const V3& top, const V3& centre_of_mass, const skate3::assets::ArenaTriggerVolume& volume) {
    const Tester tester = generate_tester(base, top, centre_of_mass);
    if (!bounds_overlap(tester_bounds(tester), Bounds{volume.aabb_min, volume.aabb_max})) return false;
    return rw_overlap(tester_primitive(tester), box_primitive(volume), 0.f);
}

} // namespace online_trigger
