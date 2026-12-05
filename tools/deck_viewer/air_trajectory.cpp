// TU3 air trajectory selector port; provenance and policy in air_trajectory.hpp.
#include "air_trajectory.hpp"
#include "rust_parity.hpp"
#include "skate3/anim/input/native_math.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <string>

namespace skate3::viewer::reference::trajectory {
namespace {

constexpr float word(std::uint32_t w) { return std::bit_cast<float>(w); }
constexpr V4 kZero{0.f, 0.f, 0.f, 0.f};
constexpr V4 kUpVector{0.f, 1.f, 0.f, 0.f};
const float kStep = word(0x3C888889u); // math.rs STEP (1/60)

// ---- math.rs (four lanes, as the Rust [f32; 4]) ----
float dot(const V4& a, const V4& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; } // native_arithmetic::dot3
V4 add(const V4& a, const V4& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2], a[3] + b[3]}; }
V4 sub(const V4& a, const V4& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3]}; }
V4 scale(const V4& a, float s) { return {a[0] * s, a[1] * s, a[2] * s, a[3] * s}; }
V4 madd(const V4& a, float s, const V4& b) {
    return {std::fma(a[0], s, b[0]), std::fma(a[1], s, b[1]), std::fma(a[2], s, b[2]), std::fma(a[3], s, b[3])};
}
V4 cross(const V4& a, const V4& b) {
    return {std::fma(-a[2], b[1], a[1] * b[2]), std::fma(-a[0], b[2], a[2] * b[0]), std::fma(-a[1], b[0], a[0] * b[1]), 0.f};
}
float rsqrt_estimate(float v) { return anim::input::reciprocal_square_root_estimate(v); }
float recip_estimate(float v) { return anim::input::reciprocal_estimate(v); }
float inverse_length(float square) {
    float v = rsqrt_estimate(square);
    for (int i = 0; i < 2; ++i) v = std::fma(v * 0.5f, std::fma(-square, v * v, 1.f), v);
    return v;
}
float reciprocal(float value) {
    float inverse = recip_estimate(value);
    for (int i = 0; i < 2; ++i) inverse = std::fma(inverse, std::fma(-inverse, value, 1.f), inverse);
    return inverse;
}
// Rust f32::max / f32::min (the non-NaN operand when one is NaN).
float fmax_rs(float a, float b) { return std::fmax(a, b); }
float fmin_rs(float a, float b) { return std::fmin(a, b); }
// trigonometry.rs acos / sin / cos (standalone 82473930).
float native_acos(float value) { return reference::native_acos(value); }
float native_sin(float angle) { return anim::input::native_sin(angle); }
float native_cos(float angle) {
    const float turns = std::nearbyint(angle * word(0x3E22F983u));
    const float x = std::fma(-word(0x40C90FDBu), turns, angle);
    const float x2 = x * x;
    const float x4 = x2 * x2;
    const float x6 = x4 * x2;
    const float x8 = x4 * x4;
    const float x10 = x6 * x4;
    const float x12 = x6 * x6;
    const float x14 = x8 * x6;
    const float x16 = x8 * x8;
    const float x18 = x10 * x8;
    const float x22 = x12 * x10;
    const float x20 = x10 * x10;
    float value = std::fma(-0.5f, x2, 1.f);
    const std::pair<float, std::uint32_t> terms[] = {{x4, 0x3d2aaaabu},  {x6, 0xbab60b61u},  {x8, 0x37d00d01u},
                                                     {x10, 0xb493f27eu}, {x12, 0x310f76c8u}, {x14, 0xad49cba5u},
                                                     {x16, 0x29573f9fu}, {x18, 0xa53413c3u}, {x20, 0x20f2a15du},
                                                     {x22, 0x9c8671cbu}};
    for (const auto& [power, coefficient] : terms) value = std::fma(word(coefficient), power, value);
    return value;
}
// 8296EBB0: squared-length gate, ONE refinement, clamped dot, native acos.
float angle_between(const V4& a, const V4& b) {
    const float aa = dot(a, a);
    const float bb = dot(b, b);
    if (!(aa > word(0x38d1b717u) && bb > word(0x38d1b717u))) return 0.f;
    const auto unit = [](const V4& v, float square) {
        const float r = rsqrt_estimate(square);
        return scale(v, std::fma(r * 0.5f, std::fma(-square, r * r, 1.f), r));
    };
    return native_acos(fmin_rs(fmax_rs(dot(unit(a, aa), unit(b, bb)), -1.f), 1.f));
}
float length(const V4& a) {
    const float square = dot(a, a);
    return square == 0.f ? 0.f : square * inverse_length(square);
}
V4 normalize(const V4& a) {
    const float square = dot(a, a);
    const float inverse = inverse_length(square);
    const float len = square == 0.f ? 0.f : square * inverse;
    // 830BD350's initializer 82F826F8 broadcasts 82181A88 (1e-6).
    return len > word(0x358637bdu) ? scale(a, inverse) : kZero;
}
V4 transform(const Frame& m, const V4& a) { return madd(m[2], a[2], madd(m[1], a[1], madd(m[0], a[0], m[3]))); }
// Rust `as i32` (saturating, NaN -> 0).
std::int32_t to_i32(float v) {
    if (std::isnan(v)) return 0;
    if (v >= 2147483648.f) return std::numeric_limits<std::int32_t>::max();
    if (v <= -2147483648.f) return std::numeric_limits<std::int32_t>::min();
    return static_cast<std::int32_t>(v);
}

// ---- triangle_query.rs / triangle_sweep*.rs / triangle_closest.rs (Vector3) ----
using P3 = std::array<float, 3>;
float dot3p(const P3& a, const P3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
P3 sub3(const P3& a, const P3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
P3 add3(const P3& a, const P3& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
P3 scale3(const P3& v, float s) { return {v[0] * s, v[1] * s, v[2] * s}; }
P3 madd3(const P3& a, float s, const P3& b) { return {std::fma(a[0], s, b[0]), std::fma(a[1], s, b[1]), std::fma(a[2], s, b[2])}; }
P3 cross3(const P3& a, const P3& b) {
    return {std::fma(-a[2], b[1], a[1] * b[2]), std::fma(-a[0], b[2], a[2] * b[0]), std::fma(-a[1], b[0], a[0] * b[1])};
}
float inverse_length3(float squared) {
    float inverse = rsqrt_estimate(squared);
    for (int i = 0; i < 2; ++i) inverse = std::fma(inverse * 0.5f, std::fma(-squared, inverse * inverse, 1.f), inverse);
    return inverse;
}
const float kMinReciprocal = word(0x00200000u); // literal 8212BF74

bool thin_triangle(TriangleLineHit& out, const P3& start, const P3& direction, const std::array<P3, 3>& vertices) {
    const P3& a = vertices[0];
    const P3& b = vertices[1];
    const P3& c = vertices[2];
    const P3 ac = sub3(c, a);
    const P3 ab = sub3(b, a);
    const P3 perpendicular = cross3(direction, ac);
    const float determinant = dot3p(ab, perpendicular);
    if (!(determinant > word(0x322bcc77u))) return false;
    const P3 from_a = sub3(start, a);
    const float lower = determinant * word(0xb727c5acu);
    const float upper = determinant - lower;
    const float u = dot3p(from_a, perpendicular);
    if (u < lower || u > upper) return false;
    const P3 perpendicular2 = cross3(from_a, ab);
    const float v = dot3p(direction, perpendicular2);
    if (v < lower || v + u > upper) return false;
    const float distance = dot3p(ac, perpendicular2);
    if (distance < lower || distance > upper) return false;
    const float inverse = 1.f / determinant;
    const float fraction = distance * inverse;
    const P3 normal = cross3(sub3(a, b), sub3(a, c));
    out.position = madd3(direction, fraction, start);
    out.normal = scale3(normal, inverse_length3(dot3p(normal, normal)));
    out.fraction = fraction;
    out.volume_parameter = {u * inverse, v * inverse, 0.f};
    return true;
}

struct Closest { P3 point{}; std::uint32_t region{}; float u{}, v{}; };
Closest closest(const P3& point, const std::array<P3, 3>& vertices) {
    const P3& origin = vertices[0];
    const P3 edge_b = sub3(vertices[1], origin);
    const P3 edge_c = sub3(vertices[2], origin);
    const P3 toward_origin = sub3(origin, point);
    const float bb = dot3p(edge_b, edge_b);
    const float cc = dot3p(edge_c, edge_c);
    const float bc = dot3p(edge_b, edge_c);
    const float bp = dot3p(edge_b, toward_origin);
    const float cp = dot3p(edge_c, toward_origin);
    const float determinant = std::fma(cc, bb, -(bc * bc));
    const float u_numerator = std::fma(cp, bc, -(bp * cc));
    const float v_numerator = std::fma(bp, bc, -(cp * bb));
    const float opposite_length_squared = std::fma(-bc, 2.f, bb) + cc;
    int feature;
    if (determinant < word(0x00200000u)) {
        if (bb > cc) feature = bb > opposite_length_squared ? 0 : 2;
        else if (cc > opposite_length_squared) feature = 1;
        else feature = 2;
    } else if (u_numerator + v_numerator > determinant) {
        if (u_numerator < 0.f) feature = cp + cc < bp + bc ? 1 : 2;
        else if (v_numerator < 0.f) feature = bp + bb < cp + bc ? 0 : 2;
        else feature = 2;
    } else if (u_numerator < 0.f) {
        feature = -cp > 0.f ? 1 : 0;
    } else if (v_numerator < 0.f) {
        feature = -bp > 0.f ? 0 : 1;
    } else {
        feature = 3;
    }
    float u, v;
    std::uint32_t region;
    switch (feature) {
    case 0:
        if (!(bp < 0.f)) { u = 0.f; v = 0.f; region = 0; }
        else if (!(-bp < bb)) { u = 1.f; v = 0.f; region = 1; }
        else { u = -(bp / bb); v = 0.f; region = 3; }
        break;
    case 1:
        if (!(cp < 0.f)) { u = 0.f; v = 0.f; region = 0; }
        else if (!(-cp < cc)) { u = 0.f; v = 1.f; region = 2; }
        else { u = 0.f; v = -(cp / cc); region = 4; }
        break;
    case 2: {
        const float numerator = ((cp + cc) - bc) - bp;
        if (!(numerator > 0.f)) { u = 0.f; v = 1.f; region = 2; }
        else if (!(numerator < opposite_length_squared)) { u = 1.f; v = 0.f; region = 1; }
        else { u = numerator / opposite_length_squared; v = 1.f - u; region = 5; }
        break;
    }
    default: {
        const float inverse = 1.f / determinant;
        u = inverse * u_numerator;
        v = inverse * v_numerator;
        region = 6;
        break;
    }
    }
    return {madd3(edge_c, v, madd3(edge_b, u, origin)), region, u, v};
}

struct Fraction {
    float numerator{}, denominator{};
    float value() const { return numerator / denominator; }
    bool before(const Fraction& other) const { return numerator * other.denominator < other.numerator * denominator; }
};
enum class RootKind { Away, Miss, Hit };
struct Root { RootKind kind; Fraction fraction{}; };
Root sphere_root(const P3& start, const P3& delta, const P3& center, float radius) {
    const P3 toward_center = sub3(center, start);
    const float radius_squared = radius * radius;
    if (dot3p(toward_center, toward_center) < radius_squared) return {RootKind::Hit, {0.f, 1.f}};
    const float approach = dot3p(toward_center, delta);
    if (!(approach > 0.f)) return {RootKind::Away, {}};
    const float delta_squared = dot3p(delta, delta);
    const P3 perpendicular = cross3(toward_center, delta);
    const float discriminant = std::fma(delta_squared, radius_squared, -dot3p(perpendicular, perpendicular));
    if (discriminant < 0.f) return {RootKind::Miss, {}};
    const float overrun = approach - delta_squared;
    if (overrun > 0.f && overrun * overrun > discriminant) return {RootKind::Miss, {}};
    return {RootKind::Hit, {approach - std::sqrt(discriminant), delta_squared}};
}
Root cylinder_root(const P3& start, const P3& delta, const P3& origin, const P3& edge, float radius) {
    const P3 perpendicular = cross3(sub3(origin, start), edge);
    const float distance_squared = dot3p(perpendicular, perpendicular);
    const float radius_squared = (dot3p(edge, edge) * radius) * radius;
    if (distance_squared < radius_squared) return {RootKind::Hit, {0.f, 1.f}};
    const P3 delta_perpendicular = cross3(delta, edge);
    const float approach = dot3p(perpendicular, delta_perpendicular);
    if (!(approach > 0.f)) return {RootKind::Away, {}};
    const float delta_squared = dot3p(delta_perpendicular, delta_perpendicular);
    const float residual = std::fma(approach, approach, -(delta_squared * distance_squared));
    const float discriminant = std::fma(delta_squared, radius_squared, residual);
    if (discriminant < 0.f) return {RootKind::Miss, {}};
    const float overrun = approach - delta_squared;
    if (!(overrun < 0.f) && !(overrun * overrun < discriminant)) return {RootKind::Miss, {}};
    return {RootKind::Hit, {approach - std::sqrt(discriminant), delta_squared}};
}
bool replaces(const std::optional<Fraction>& hit, const Fraction& candidate) {
    return candidate.denominator > kMinReciprocal && candidate.numerator > 0.f && (!hit || !hit->before(candidate));
}
void advance_fraction(TriangleLineHit& result, float fraction) {
    result.fraction = std::fma(1.f - result.fraction, fraction, result.fraction);
}
float inverse_radius(float radius) {
    float inverse = recip_estimate(radius);
    for (int i = 0; i < 2; ++i) inverse = std::fma(inverse, std::fma(-inverse, radius, 1.f), inverse);
    return inverse;
}
bool walk(TriangleLineHit& result, P3 start, P3 delta, const std::array<P3, 3>& vertices, const Closest& feature,
          float radius) {
    std::uint32_t region = feature.region;
    P3 vertex = feature.point;
    for (int step = 0; step < 5; ++step) {
        float fraction;
        if (region <= 2) {
            const Root root = sphere_root(start, delta, vertex, radius);
            if (root.kind == RootKind::Away) return false;
            std::optional<Fraction> hit;
            if (root.kind == RootKind::Hit) hit = root.fraction;
            std::array<P3, 2> adjacent;
            if (region == 0) adjacent = {sub3(vertices[1], vertices[0]), sub3(vertices[2], vertices[0])};
            else if (region == 1) adjacent = {sub3(vertices[0], vertices[1]), sub3(vertices[2], vertices[1])};
            else adjacent = {sub3(vertices[0], vertices[2]), sub3(vertices[1], vertices[2])};
            std::uint32_t next_region = region;
            for (std::uint32_t index = 0; index < 2; ++index) {
                const Fraction candidate{dot3p(sub3(vertex, start), adjacent[index]), dot3p(delta, adjacent[index])};
                if (replaces(hit, candidate)) {
                    hit = candidate;
                    next_region = (region + (index == 0 ? 6u : 9u)) / 2u;
                }
            }
            if (!hit) return false;
            fraction = hit->value();
            if (next_region <= 2) {
                advance_fraction(result, fraction);
                result.position = madd3(delta, fraction, start);
                result.normal = scale3(sub3(result.position, vertex), inverse_radius(radius));
                result.volume_parameter = {region == 1 ? 1.f : 0.f, region == 2 ? 1.f : 0.f, 0.f};
                return true;
            }
            region = next_region;
        } else {
            P3 origin, edge;
            if (region == 3) { origin = vertices[0]; edge = sub3(vertices[1], vertices[0]); }
            else if (region == 4) { origin = vertices[0]; edge = sub3(vertices[2], vertices[0]); }
            else { origin = vertices[1]; edge = sub3(vertices[2], vertices[1]); }
            vertex = origin;
            const Root root = cylinder_root(start, delta, origin, edge, radius);
            if (root.kind == RootKind::Away) return false;
            std::optional<Fraction> hit;
            if (root.kind == RootKind::Hit) hit = root.fraction;
            const P3 end = add3(origin, edge);
            const Fraction forward{dot3p(sub3(end, start), edge), dot3p(delta, edge)};
            const Fraction backward{dot3p(sub3(start, origin), edge), -forward.denominator};
            if (replaces(hit, forward)) {
                hit = forward;
                vertex = end;
                region /= 2;
            } else if (replaces(hit, backward)) {
                hit = backward;
                region = (region - 3) / 2;
            }
            if (!hit) return false;
            fraction = hit->value();
            if (region > 2) {
                advance_fraction(result, fraction);
                result.position = madd3(delta, fraction, start);
                const float along_edge = dot3p(sub3(result.position, origin), edge) * (1.f / dot3p(edge, edge));
                const P3 nearest = madd3(edge, along_edge, origin);
                result.normal = scale3(sub3(result.position, nearest), inverse_radius(radius));
                if (region == 3) result.volume_parameter = {along_edge, 0.f, 0.f};
                else if (region == 4) result.volume_parameter = {0.f, along_edge, 0.f};
                else result.volume_parameter = {1.f - along_edge, along_edge, 0.f};
                return true;
            }
        }
        advance_fraction(result, fraction);
        start = madd3(delta, fraction, start);
        delta = scale3(delta, 1.f - fraction);
        if (fraction > 1.f) return false;
    }
    // The source returns success after its fifth transition, position/normal untouched.
    return true;
}
float l1(const P3& v) { return (std::fabs(v[1]) + std::fabs(v[2])) + std::fabs(v[0]); }
bool sweep(TriangleLineHit& result, const P3& start, P3 delta, const std::array<P3, 3>& vertices, float radius) {
    result.fraction = 0.f;
    const P3& a = vertices[0];
    const P3& b = vertices[1];
    const P3& c = vertices[2];
    const P3 ab = sub3(b, a);
    const P3 ac = sub3(c, a);
    P3 from_a = sub3(start, a);
    const P3 cross_ac = cross3(delta, ac);
    float determinant = dot3p(ab, cross_ac);
    float side = 1.f;
    if (determinant < 0.f) {
        side = -1.f;
        determinant = -determinant;
    }
    if (dot3p(result.normal, from_a) * side < -radius) return false;
    const float u = dot3p(from_a, cross_ac) * side;
    const float u_margin = l1(cross_ac) * radius;
    if (u < -u_margin || u > u_margin + determinant) return false;
    const P3 cross_ab = cross3(ab, delta);
    const float v = dot3p(from_a, cross_ab) * side;
    const float v_margin = l1(cross_ab) * radius;
    if (v < -v_margin || v > v_margin + determinant || v + u > (u_margin + v_margin) + determinant) return false;
    if (determinant > kMinReciprocal) {
        const P3 offset = sub3(from_a, scale3(result.normal, side * radius));
        const float distance = -(dot3p(offset, cross3(ac, ab)) * side);
        if (distance > determinant) return false;
        if (!(distance < 0.f)) {
            const float inverse = 1.f / determinant;
            result.fraction = inverse * distance;
            const float u2 = dot3p(offset, cross_ac) * side;
            if (!(u2 < 0.f) && !(u2 > determinant)) {
                const float v2 = dot3p(offset, cross_ab) * side;
                if (!(v2 < 0.f) && !(v2 + u2 > determinant)) {
                    result.position = madd3(delta, result.fraction, start);
                    result.normal = scale3(result.normal, side);
                    result.volume_parameter = {inverse * u2, inverse * v2, 0.f};
                    return true;
                }
            }
            from_a = madd3(delta, result.fraction, from_a);
            delta = scale3(delta, 1.f - result.fraction);
        }
    }
    const P3 point = add3(from_a, a);
    const Closest feature = closest(point, vertices);
    const P3 separation = sub3(point, feature.point);
    const float squared = dot3p(separation, separation);
    const float penetration = std::fma(radius, radius, -squared);
    if (penetration > 0.f) {
        result.position = point;
        if (squared > 0.f) {
            float inverse = rsqrt_estimate(squared);
            inverse = std::fma(inverse * 0.5f, std::fma(-squared, inverse * inverse, 1.f), inverse);
            result.normal = scale3(separation, inverse);
        }
        result.volume_parameter = {feature.u, feature.v, penetration};
        return true;
    }
    if (feature.region == 6) {
        result.position = point;
        // 82ADEFA0 compares the absolute determinant retained in f1.
        if (determinant < 0.f) result.normal = scale3(result.normal, -1.f);
        result.volume_parameter = {feature.u, feature.v, 0.f};
        return true;
    }
    return walk(result, point, delta, vertices, feature, radius);
}

// ---- world.rs helpers ----
// 82761698 full separating-axis triangle/AABB predicate.
float dot_plain(const V4& a, const V4& b) { return (a[0] * b[0] + a[1] * b[1]) + a[2] * b[2]; }
bool separated(const std::array<V4, 3>& vertices, const V4& axis, const V4& half) {
    const float p0 = dot_plain(vertices[0], axis), p1 = dot_plain(vertices[1], axis), p2 = dot_plain(vertices[2], axis);
    const float minimum = fmin_rs(fmin_rs(p0, p1), p2);
    const float maximum = fmax_rs(fmax_rs(p0, p1), p2);
    const float radius = (half[0] * std::fabs(axis[0]) + half[1] * std::fabs(axis[1])) + half[2] * std::fabs(axis[2]);
    return minimum > radius || maximum < -radius;
}
bool triangle_box(const std::array<V4, 3>& vertices, const V4& minimum, const V4& maximum) {
    V4 center{}, half{};
    for (int i = 0; i < 4; ++i) {
        center[i] = (minimum[i] + maximum[i]) * 0.5f;
        half[i] = (maximum[i] - minimum[i]) * 0.5f;
    }
    const std::array<V4, 3> v{sub(vertices[0], center), sub(vertices[1], center), sub(vertices[2], center)};
    const std::array<V4, 3> edges{sub(v[1], v[0]), sub(v[2], v[1]), sub(v[0], v[2])};
    const std::array<V4, 3> axes{V4{1.f, 0.f, 0.f, 0.f}, V4{0.f, 1.f, 0.f, 0.f}, V4{0.f, 0.f, 1.f, 0.f}};
    for (const V4& edge : edges)
        for (const V4& axis : axes)
            if (separated(v, cross(edge, axis), half)) return false;
    for (const V4& axis : axes)
        if (separated(v, axis, half)) return false;
    return !separated(v, cross(edges[0], edges[1]), half);
}
// board_world/broadphase.rs THIN_MARGIN and conservative_bounds.
const float kThinMargin = word(0x3727c5acu);
struct Bounds { std::array<float, 3> min{}, max{}; };
std::optional<Bounds> bounds_from_points(std::initializer_list<P3> points) {
    std::optional<Bounds> b;
    for (const P3& p : points) {
        if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return std::nullopt;
        if (!b) { b = Bounds{p, p}; continue; }
        for (int i = 0; i < 3; ++i) {
            b->min[i] = fmin_rs(b->min[i], p[i]);
            b->max[i] = fmax_rs(b->max[i], p[i]);
        }
    }
    return b;
}
Bounds conservative_bounds(const Bounds& b, float padding) {
    float s = 1.f;
    for (int i = 0; i < 3; ++i) s = fmax_rs(fmax_rs(s, std::fabs(b.min[i])), std::fabs(b.max[i]));
    const float pad = padding + s * (8.f * std::numeric_limits<float>::epsilon());
    Bounds out;
    for (int i = 0; i < 3; ++i) { out.min[i] = b.min[i] - pad; out.max[i] = b.max[i] + pad; }
    return out;
}
P3 xyz(const V4& v) { return {v[0], v[1], v[2]}; }
V4 lanes(const P3& v) { return {v[0], v[1], v[2], 0.f}; }
std::array<P3, 3> points(const Triangle& t) {
    return {P3{t.points[0].x, t.points[0].y, t.points[0].z}, P3{t.points[1].x, t.points[1].y, t.points[1].z},
            P3{t.points[2].x, t.points[2].y, t.points[2].z}};
}

// ---- launch.rs ----
bool adjust_velocity(LaunchInfo& info, const SelectorInput& input, const SelectorSettings& s) {
    const V4 n = input.ground_normal;
    const V4 v = info.start_velocity;
    V4 normal = scale(n, dot(v, n));
    normal[1] = 0.f;
    const V4 combined = add(V4{0.f, v[1], 0.f, 0.f}, normal);
    const V4 residual = sub(v, combined);
    const float lean = fmin_rs(fmax_rs(input.directional_input - 0.25f, -1.f), 1.f);
    const V4 aligned = normalize(sub(kUpVector, scale(n, lean * s.vert_jump_align_max_angle)));
    if (n[1] >= s.vert_jump_align_max_ground_normal_y) return false;
    if (normalize(combined)[1] > s.vert_jump_align_min_direction_y) {
        // The second term really uses UNIT velocity, not the original speed.
        const V4 left = scale(add(scale(aligned, length(combined)), residual), s.vert_jump_align_factor);
        const V4 right = scale(normalize(v), 1.f - s.vert_jump_align_factor);
        info.start_velocity = scale(normalize(add(left, right)), length(v));
        return true;
    }
    if (!info.player_jumped && input.previous_physics_state != 200) {
        const V4 normal_part = scale(n, dot(v, n));
        info.start_velocity = add(scale(normal_part, s.natural_air_off_verts_scalar), sub(v, normal_part));
    }
    return false;
}
std::vector<V4> candidate_velocities(const LaunchInfo& info, const SelectorSettings& s) {
    const std::size_t count = std::min<std::uint16_t>(info.trajectory_count, 7);
    std::vector<V4> velocities;
    velocities.reserve(count);
    if (count == 0) return velocities;
    const V4 v = info.start_velocity;
    velocities.push_back(v);
    V4 right = normalize(cross(kUpVector, v));
    V4 forward = normalize(cross(right, kUpVector));
    const float speed = length(v);
    float cone_speed = info.player_jumped ? length(info.com_velocity) : speed;
    const float radians = s.host_cone_scale != 1.f ? word(0x3c8efa35u) * s.host_cone_scale : word(0x3c8efa35u); // (==== Realistic Mod ====)
    const float x = info.cone_angle_x * radians;
    const float z = (s.cone_angle_z_vs_speed.evaluate(cone_speed * 0.05f) * info.cone_angle_z) * radians;
    cone_speed = fmin_rs(fmax_rs(cone_speed, s.speed_factor_min), s.speed_factor_max);
    right = scale(right, native_sin(x) * cone_speed);
    forward = scale(forward, native_sin(z) * cone_speed);
    if (count > 1) {
        const float step = word(0x40c90fdbu) / static_cast<float>(count - 1);
        float angle = 0.f;
        for (std::size_t i = 1; i < count; ++i) {
            const V4 candidate = madd(forward, native_cos(angle), madd(right, native_sin(angle), v));
            velocities.push_back(scale(normalize(candidate), fmin_rs(length(candidate), speed)));
            angle += step;
        }
    }
    return velocities;
}
// 82D68698 deliberately uses the original -19.6 and -1/9.8 coefficients.
float max_time(const V4& velocity, const SelectorSettings& s) {
    const float square = std::fma(velocity[1], velocity[1], -(s.trajectory_max_drop * word(0xc19ccccdu)));
    const float root = square == 0.f ? 0.f : square * inverse_length(square);
    return fmin_rs((-velocity[1] - root) * word(0xbdd0fac6u), s.trajectory_max_time);
}
LaunchBatch make_batch(const LaunchInfo& info, const SelectorInput& input, const SelectorSettings& s) {
    LaunchBatch batch;
    batch.velocities = candidate_velocities(info, s);
    const float ground = s.displacement_vs_ground_normal.evaluate(std::fabs(input.ground_normal[1]));
    const float speed = s.displacement_vs_speed.evaluate(input.board_vertical_velocity * 0.1f);
    const float blend = fmax_rs(speed, ground);
    const float height =
        dot(sub(info.animation_com_position, input.contact_position), info.reckoning_transform[1]) - s.trajectory_radius;
    const float displacement =
        fmin_rs(height, s.trajectory_displacement) * (1.f - blend) + s.trajectory_displacement * blend;
    V4 origin = sub(info.animation_com_position, scale(info.reckoning_transform[1], displacement));
    V4 board_position = info.board_position;
    if (info.use_position_override) {
        origin = info.start_position_override;
        board_position = info.board_position_override;
    }
    const V4 com_displacement = sub(info.animation_com_position, origin);
    const float duration = max_time(info.start_velocity, s);
    batch.requests.reserve(batch.velocities.size());
    for (const V4& velocity : batch.velocities)
        batch.requests.push_back(QueryRequest{Trajectory{madd(velocity, info.timestep, origin), velocity, input.gravity, duration},
                                              s.trajectory_radius, s.trajectory_error_start, s.trajectory_error_end});
    batch.origin = origin;
    batch.board_position = board_position;
    batch.com_displacement = com_displacement;
    batch.local_board_position = transform(info.reckoning_inverse, sub(info.board_position, origin));
    batch.local_com_position = transform(info.reckoning_inverse, com_displacement);
    return batch;
}
// tTrajectory::AdjustTrajectory 82D609E0 changes velocity only.
void adjust_trajectory(Trajectory& trajectory, std::int32_t frame, const V4& adjustment, float maximum) {
    if (frame <= 0) return;
    const V4 correction = scale(adjustment, reciprocal(static_cast<float>(frame) * kStep));
    const float scalar = dot(correction, correction) > maximum * maximum ? maximum / length(correction) : 1.f;
    trajectory.velocity = madd(correction, scalar, trajectory.velocity);
}

// ---- query.rs ----
float step_size(float gravity_y, float error_radius) {
    const float square = reciprocal(gravity_y) * (-8.f * error_radius);
    return square == 0.f ? 0.f : square * inverse_length(square);
}
// 8276C558 writes both collision seconds and integer frame.
std::pair<float, std::int32_t> time_at_contact(const QueryRequest& request, const V4& position, float time) {
    const float epsilon = word(0x38d1b717u);
    const Trajectory& trajectory = request.trajectory;
    if (epsilon >= std::fabs(reciprocal(2.f) * trajectory.acceleration[1])) {
        const float distance = length(sub(position, trajectory.position));
        if (!(std::fabs(distance) > epsilon)) return {0.f, 0};
        const float speed = length(trajectory.velocity);
        if (!(std::fabs(speed) > epsilon)) return {0.f, 0};
        const float frames = reciprocal(speed) * distance;
        // 8276C794..C7A8: vmulfp128 -> vrfim128 (round toward -inf) -> vcfpsxws128 -> collisionFrame; only the
        // gravity branch below rounds up (bl ceil 8276C8DC / 8276C900).
        return {frames * kStep, to_i32(std::floor(frames))};
    }
    float closest_square = std::numeric_limits<float>::max();
    bool found = false;
    while (trajectory.duration >= time) {
        const V4 delta = sub(position, trajectory.position_at(time));
        const float square = dot(delta, delta);
        if (closest_square >= square) {
            closest_square = square;
        } else if (square > closest_square) {
            time -= kStep;
            found = true;
            break;
        }
        time += kStep;
    }
    if (!found) time = trajectory.duration;
    // 82F4E948 is ceiling.
    return {time, to_i32(std::ceil(reciprocal(kStep) * time))};
}
// 82771018, using at most 64 triangles retained by 82772028 in world order.
V4 average_landing_normal(const std::vector<std::array<V4, 3>>& triangles, const V4& velocity) {
    std::vector<V4> accepted;
    accepted.reserve(64);
    V4 most_up = kZero;
    float highest = -1.f;
    const std::size_t n = std::min<std::size_t>(triangles.size(), 64);
    for (std::size_t i = 0; i < n; ++i) {
        const auto& triangle = triangles[i];
        V4 normal = cross(sub(triangle[1], triangle[0]), sub(triangle[2], triangle[0]));
        // This first stage uses Normalize, not NormalizeSafe.
        normal = scale(normal, inverse_length(dot(normal, normal)));
        if (normal[1] > 0.7f || dot(normal, velocity) <= 0.f) {
            const float up = dot(normal, kUpVector);
            if (up > highest) {
                highest = up;
                most_up = normal;
            }
            accepted.push_back(normal);
        }
    }
    if (accepted.empty()) return kUpVector;
    V4 total = kZero;
    for (const V4& normal : accepted)
        if (dot(most_up, normal) > 0.5f) total = add(total, normal);
    return normalize(total);
}

float apex_time(const Prediction& p) {
    const float v = p.request.trajectory.velocity[1];
    const float g = p.request.trajectory.acceleration[1];
    if (v < 0.f || g >= 0.f) return 0.f;
    return v * reciprocal(-g);
}
float wall_score(Prediction& p, bool reject_grind, const SelectorSettings& s, float& highest, const LineQuery& line) {
    const V4 normal = p.result.contact_normal;
    if (!(std::fabs(normal[1]) < 0.5f)) return 0.f;
    const V4 start = madd(normal, s.wall_ride_test_distance, p.result.contact_position);
    const V4 end = add(start, V4{0.f, -10.f, 0.f, 0.f});
    const std::optional<SurfaceHit> hit = line(start, end, 0.f);
    if (!hit) return 0.f;
    if (!(dot(hit->normal, normal) < s.wall_ride_normal_dot_limit)) return 0.f;
    const float height = std::fabs(hit->position[1] - start[1]);
    if (reject_grind) return height * s.wall_ride_height_score - 1000.f;
    const V4 position = p.collision_position();
    V4 delta = sub(p.request.trajectory.position, position);
    float slope = delta[1];
    delta[1] = 0.f;
    const float horizontal = length(delta);
    if (horizontal > word(0x3c23d70au)) slope *= reciprocal(horizontal);
    if (slope > s.wall_ride_angle_allow_landing) return height * s.wall_ride_height_score - 1000.f;
    if (height < s.wall_ride_minimum_height) return height - 1000.f;
    const float boost = s.wall_ride_boost.evaluate(height);
    if (position[1] > highest) highest = position[1];
    adjust_trajectory(p.request.trajectory, p.result.contact_frame, V4{0.f, boost, 0.f, 0.f}, s.maximum_trajectory_adjust);
    return height * s.wall_ride_height_score;
}

// ---- settings.rs loaders ----
PointGraph<8> graph8(const anim::StockCollections& d, const char* c, const char* name, bool negative) {
    const auto field = d.field(c, "default", name);
    const char* expected = negative ? "Sk8::PointNegGraphData8" : "Sk8::PointGraphData8";
    if (field.type != assets::attrib_hash64(expected))
        throw std::runtime_error(std::string("Wrong stock graph type ") + c + "/" + name);
    return negative ? graph20(d, c, name) : graph16(d, c, name);
}
PointGraph<4> negative_graph4(const anim::StockCollections& d, const char* c, const char* name) {
    if (d.field(c, "default", name).type != assets::attrib_hash64("Sk8::PointNegGraphData4"))
        throw std::runtime_error(std::string("Wrong stock graph type ") + c + "/" + name);
    const auto w = floats<12>(d, c, "default", name);
    PointGraph<4> g;
    for (std::size_t i = 0; i < 4; ++i) { g.x[i] = w[4 + i]; g.y[i] = w[8 + i]; }
    return g;
}

} // namespace

// ---- prediction.rs ----
V4 Trajectory::position_at(float time) const {
    const float square = time * time;
    V4 out{};
    for (int i = 0; i < 4; ++i) out[i] = std::fma(acceleration[i] * 0.5f, square, std::fma(velocity[i], time, position[i]));
    return out;
}
V4 Trajectory::velocity_at(float time) const {
    V4 out{};
    for (int i = 0; i < 4; ++i) out[i] = std::fma(acceleration[i], time, velocity[i]);
    return out;
}
std::pair<V4, float> Trajectory::highest_position() const {
    // 82D2CCA0: downward velocity or nonnegative gravity has no apex.
    if (velocity[1] < 0.f || acceleration[1] >= 0.f) return {position, 0.f};
    const float t = velocity[1] * reciprocal(-acceleration[1]);
    return {position_at(t), t};
}
QueryResult QueryResult::miss() {
    QueryResult r;
    r.contact_position = kZero;
    r.contact_normal = kUpVector;
    r.landing_normal = kUpVector;
    r.contact_time = -1.f;
    r.contact_transform = kIdentity;
    r.contact_frame = -1;
    r.surface = 0;
    r.geometry = 0;
    return r;
}
V4 QueryResult::suggested_normal() const { return valid() ? landing_normal : kUpVector; }
void adjust_trajectory_82d609e0(Trajectory& trajectory, std::int32_t frame, const V4& adjustment, float maximum) {
    adjust_trajectory(trajectory, frame, adjustment, maximum);
}
V4 Prediction::collision_position() const { return request.trajectory.position_at(result.contact_time); }
V4 Prediction::collision_velocity() const {
    return request.trajectory.velocity_at(static_cast<float>(result.contact_frame) * kStep);
}

// ---- query.rs query_trajectory ----
QueryResult query_trajectory(const QueryRequest& request, const LineQuery& line, const NearbyQuery& nearby) {
    const Trajectory& trajectory = request.trajectory;
    float start_step = trajectory.duration;
    float end_step = trajectory.duration;
    if (trajectory.acceleration[1] < 0.f) {
        start_step = step_size(trajectory.acceleration[1], request.start_error * request.radius);
        end_step = step_size(trajectory.acceleration[1], request.end_error * request.radius);
    }
    const float minimum_square = ((request.start_error * request.radius) * request.start_error) * request.radius;
    float time = 0.f;
    V4 start = trajectory.position_at(time);
    V4 end = trajectory.position_at(time + start_step);
    while (trajectory.duration > time) {
        const V4 delta = sub(end, start);
        if (dot(delta, delta) > minimum_square) {
            // 82770B40 rejects a segment only when all XYZ are tiny.
            if (std::fabs(delta[0]) > word(0x37800000u) || std::fabs(delta[1]) > word(0x37800000u) ||
                std::fabs(delta[2]) > word(0x37800000u)) {
                if (const std::optional<SurfaceHit> hit = line(start, end, request.radius)) {
                    const auto [contact_time, contact_frame] = time_at_contact(request, hit->position, time);
                    const auto triangles = nearby(hit->position, request.radius);
                    const V4 velocity = trajectory.velocity_at(static_cast<float>(contact_frame) * kStep);
                    QueryResult r;
                    r.contact_position = hit->position;
                    r.contact_normal = hit->normal;
                    r.landing_normal = average_landing_normal(triangles, velocity);
                    r.contact_time = contact_time;
                    r.contact_frame = contact_frame;
                    r.contact_transform = hit->transform;
                    r.surface = hit->surface;
                    r.geometry = hit->geometry;
                    return r;
                }
            }
            start = end;
        }
        const float fraction = reciprocal(trajectory.duration) * time;
        const float step = std::fma(end_step, fraction, (1.f - fraction) * start_step);
        time += step;
        // The native walk evaluates beyond the horizon; it does not clamp end.
        end = trajectory.position_at(time + step);
    }
    return QueryResult::miss();
}

float GrindEvaluation::penalty_input() const {
    if (effective_lock_distance) {
        const float denominator = *effective_lock_distance + word(0x3e19999au);
        if (denominator < penalty_domain) return (penalty_domain / denominator) * distance;
    }
    return distance;
}
GrindEvaluation no_grind_edges_evaluation(const SelectorSettings& s) {
    GrindEvaluation e;
    e.score = 0.f;
    e.distance = 1000.f;
    e.penalty_domain = s.grind_penalty_domain;
    return e;
}

// ---- triangle_query.rs dispatcher 82ADF5D8 ----
bool triangle_segment(TriangleLineHit& result, const P3& start, const P3& direction, const std::array<P3, 3>& vertices,
                      float line_radius, float triangle_fatness) {
    const float radius = line_radius + triangle_fatness;
    if (radius == 0.f) {
        TriangleLineHit hit;
        if (thin_triangle(hit, start, direction, vertices)) {
            result = hit;
            return true;
        }
        return false;
    }
    const P3 normal = cross3(sub3(vertices[0], vertices[1]), sub3(vertices[0], vertices[2]));
    result.normal = scale3(normal, inverse_length3(dot3p(normal, normal)));
    if (sweep(result, start, direction, vertices, radius)) {
        result.position = sub3(result.position, scale3(result.normal, line_radius));
        return true;
    }
    return false;
}
std::array<float, 3> triangle_feature_normal(const std::array<P3, 3>& v) {
    // Points carry lane 3 = 1.0; their differences and cross have lane 3 = 0.
    const P3 raw = cross3(sub3(v[1], v[0]), sub3(v[2], v[0]));
    const float squared = dot3p(raw, raw);
    if (!(squared > word(0x34000000u))) return raw;
    const float seed = rsqrt_estimate(squared);
    return scale3(raw, std::fma(seed * 0.5f, std::fma(-squared, seed * seed, 1.f), seed));
}

// ---- world.rs ----
TrajectoryWorld::TrajectoryWorld(const CollisionWorld& world) : world_(&world) {
    // BoardWorld::new: maximum thin-leaf barycentric margin over the triangles.
    for (const Triangle& t : world.asset().triangles) {
        const auto p = points(t);
        const auto b = bounds_from_points({p[0], p[1], p[2]});
        float margin;
        if (!b) {
            margin = std::numeric_limits<float>::infinity();
        } else {
            const float span = fmax_rs(fmax_rs(b->max[0] - b->min[0], b->max[1] - b->min[1]), b->max[2] - b->min[2]);
            margin = span * (2.f * kThinMargin);
        }
        maximum_triangle_margin_ = fmax_rs(maximum_triangle_margin_, margin);
    }
}
std::vector<std::uint32_t> TrajectoryWorld::candidates(const V4& start, const V4& end, float radius) const {
    // board_world line_candidate_bounds: static triangles have fatness 0.
    std::optional<Bounds> query;
    if (std::isfinite(radius) && !(radius < 0.f)) {
        const float span = fmax_rs(fmax_rs(std::fabs(end[0] - start[0]), std::fabs(end[1] - start[1])),
                                   std::fabs(end[2] - start[2]));
        if (const auto b = bounds_from_points({xyz(start), xyz(end)}))
            query = conservative_bounds(*b, radius + 0.f + maximum_triangle_margin_ + span * kThinMargin);
    }
    const auto& triangles = world_->asset().triangles;
    if (!query || !std::isfinite(query->min[0]) || !std::isfinite(query->min[1]) || !std::isfinite(query->min[2]) ||
        !std::isfinite(query->max[0]) || !std::isfinite(query->max[1]) || !std::isfinite(query->max[2])) {
        std::vector<std::uint32_t> all(triangles.size());
        for (std::uint32_t i = 0; i < all.size(); ++i) all[i] = i;
        return all;
    }
    // Inclusive, ascending broadphase superset of the triangles overlapping `query`.
    return world_->query_bounds(Vec3{query->min[0], query->min[1], query->min[2]},
                                Vec3{query->max[0], query->max[1], query->max[2]});
}
std::optional<SurfaceHit> TrajectoryWorld::line(const V4& start, const V4& end, float radius) const {
    if (!std::isfinite(radius) || radius < 0.f || !std::isfinite(start[0]) || !std::isfinite(start[1]) ||
        !std::isfinite(start[2]) || !std::isfinite(start[3]) || !std::isfinite(end[0]) || !std::isfinite(end[1]) ||
        !std::isfinite(end[2]) || !std::isfinite(end[3]))
        throw std::runtime_error("Non-finite trajectory collision request or invalid radius");
    const P3 origin = xyz(start);
    const P3 delta{end[0] - origin[0], end[1] - origin[1], end[2] - origin[2]};
    float nearest = std::numeric_limits<float>::max();
    std::optional<SurfaceHit> result;
    const auto& triangles = world_->asset().triangles;
    for (const std::uint32_t index : candidates(start, end, radius)) {
        const Triangle& triangle = triangles[index];
        const auto vertices = points(triangle);
        TriangleLineHit hit;
        if (triangle_segment(hit, origin, delta, vertices, radius, 0.f)) {
            const float lower = -hit.fraction >= 0.f ? 0.f : hit.fraction;
            const float fraction = 1.f - lower >= 0.f ? lower : 1.f;
            if (fraction < nearest) {
                nearest = fraction;
                SurfaceHit s;
                s.position = lanes(hit.position);
                s.normal = lanes(triangle_feature_normal(vertices));
                s.transform = kIdentity;
                s.surface = triangle.surface;
                s.geometry = index;
                result = s;
            }
        }
    }
    return result;
}
std::optional<float> TrajectoryWorld::thin_line_fraction(const V4& start, const V4& end) const {
    const P3 origin = xyz(start);
    const P3 delta{end[0] - origin[0], end[1] - origin[1], end[2] - origin[2]};
    std::optional<float> nearest;
    const auto& triangles = world_->asset().triangles;
    for (const std::uint32_t index : candidates(start, end, 0.f)) {
        TriangleLineHit hit;
        if (triangle_segment(hit, origin, delta, points(triangles[index]), 0.f, 0.f) && (!nearest || hit.fraction < *nearest))
            nearest = hit.fraction;
    }
    return nearest;
}
std::optional<TrajectoryWorld::ThinLineHit> TrajectoryWorld::thin_line_hit(const V4& start, const V4& end) const {
    const P3 origin = xyz(start);
    const P3 delta{end[0] - origin[0], end[1] - origin[1], end[2] - origin[2]};
    std::optional<ThinLineHit> nearest;
    const auto& triangles = world_->asset().triangles;
    for (const std::uint32_t index : candidates(start, end, 0.f)) {
        TriangleLineHit hit;
        if (triangle_segment(hit, origin, delta, points(triangles[index]), 0.f, 0.f) && (!nearest || hit.fraction < nearest->fraction))
            nearest = ThinLineHit{hit.fraction, lanes(hit.normal), triangles[index].surface, lanes(hit.position)};
    }
    return nearest;
}
std::vector<std::array<V4, 3>> TrajectoryWorld::nearby(const V4& center, float radius) const {
    if (!std::isfinite(radius) || radius < 0.f) throw std::runtime_error("Invalid nearby-trajectory triangle radius");
    V4 minimum{}, maximum{};
    for (int i = 0; i < 4; ++i) { minimum[i] = center[i] - radius; maximum[i] = center[i] + radius; }
    std::vector<std::array<V4, 3>> out;
    out.reserve(64);
    const auto& triangles = world_->asset().triangles;
    for (const std::uint32_t index : candidates(center, center, radius)) {
        const auto p = points(triangles[index]);
        const std::array<V4, 3> vertices{lanes(p[0]), lanes(p[1]), lanes(p[2])};
        if (triangle_box(vertices, minimum, maximum)) {
            out.push_back(vertices);
            if (out.size() == 64) break;
        }
    }
    return out;
}
QueryResult TrajectoryWorld::query(const QueryRequest& request) const {
    return query_trajectory(
        request, [this](const V4& s, const V4& e, float r) { return line(s, e, r); },
        [this](const V4& c, float r) { return nearby(c, r); });
}

// ---- settings.rs ----
SelectorSettings SelectorSettings::load(const anim::StockCollections& d) {
    const auto t = [&](const char* name) { return d.real("physics_trajectory", "default", name); };
    const auto r = [&](const char* name) { return d.real("physics_reckoning", "default", name); };
    SelectorSettings s;
    s.cone_x = t("ConeAngleX");
    s.cone_z = t("ConeAngleZ");
    s.trajectory_max_time = t("TrajectoryMaxTime");
    s.trajectory_max_drop = t("TrajectoryMaxDrop");
    s.trajectory_error_start = t("TrajectoryMaxErrorStart");
    s.trajectory_error_end = t("TrajectoryMaxErrorEnd");
    s.speed_factor_min = t("SpeedFactorMin");
    s.speed_factor_max = t("SpeedFactorMax");
    s.cone_angle_z_vs_speed = graph8(d, "physics_trajectory", "ConeAngleZVsSpeed", false);
    s.cone_x_second_pass = t("ConeAngleXSecondPass");
    s.cone_z_second_pass = t("ConeAngleZSecondPass");
    s.landing_time_bonus = graph8(d, "physics_trajectory", "LandingTimeBonus", true);
    s.landing_com_scalar_vs_slope = graph8(d, "physics_trajectory", "LandingComScalarVsSlope", true);
    s.landing_force_scalar = graph8(d, "physics_trajectory", "LandingForceScalarVsDPVelNorm", false);
    s.grind_penalty_vs_distance = graph8(d, "physics_trajectory", "GrindPenaltyVsDistToGrind", true);
    s.score_middle_bonus = t("ScoreMiddleBonus");
    s.score_landing_force = t("ScoreLandingForce");
    s.score_landing_direction = t("ScoreLandingDirection");
    s.score_transition = t("ScoreTransition");
    s.surface_unrideable_score = t("ScoreSurface_Unrideable");
    s.surface_dont_align_score = t("ScoreSurface_DontAlign");
    s.natural_air_off_verts_scalar = t("NaturalAirOffVertsScalar");
    s.minimum_valid_time = t("MinTimeForTrajectoryToBeValid");
    s.minimum_time_after_apex = t("MinTimeAfterApexForTransition");
    s.minimum_normal_delta_second_pass = t("MinNormalDeltaForSecondPass");
    s.maximum_trajectory_adjust = t("MaxTrajectoryAdjust");
    s.wall_ride_test_distance = t("WallRideTestDist");
    s.wall_ride_minimum_height = t("WallRideMinHeightFromGround");
    s.wall_ride_angle_allow_landing = t("WallRideAngleToAllowLanding");
    s.wall_ride_height_score = t("ScoreWallrideHeight");
    s.wall_ride_boost = negative_graph4(d, "physics_trajectory", "WallRideBoost");
    // Globals 8289D5C8: ED14 class lookup; ED48 stores 188, layout 248.
    s.wall_ride_normal_dot_limit = d.real("physics_feet", "default", "WallRideMaxDotFloorWall");
    s.displacement_vs_speed = graph8(d, "physics_reckoning", "TrajectoryDispVsSpeed", false);
    s.displacement_vs_ground_normal = graph8(d, "physics_reckoning", "TrajectoryDispVsGroundNorm", false);
    s.trajectory_radius = r("TrajectoryRadius");
    s.trajectory_displacement = r("TrajectoryDisplacement");
    s.minimum_trajectory_frames = static_cast<std::int32_t>(d.integer("physics_reckoning", "default", "MinTrajectorySize"));
    s.vert_jump_align_factor = r("VertJumpAlignFactor");
    s.vert_jump_align_max_ground_normal_y = r("VertJumpAlignMaxGroundNormalY");
    s.vert_jump_align_min_direction_y = r("VertJumpAlignMinJumpDirY");
    s.vert_jump_align_max_angle = r("VertJumpAlignMaxAngle");
    s.grind_penalty_domain = bits(d.words<20>("physics_trajectory", "default", "GrindPenaltyVsDistToGrind")[2]);
    return s;
}
std::vector<std::uint32_t> SelectorSettings::words() const {
    std::vector<std::uint32_t> w;
    const auto f = [&](float v) { w.push_back(std::bit_cast<std::uint32_t>(v)); };
    const auto g8 = [&](const PointGraph<8>& g) { for (float v : g.x) f(v); for (float v : g.y) f(v); };
    f(cone_x); f(cone_z); f(trajectory_max_time); f(trajectory_max_drop); f(trajectory_error_start);
    f(trajectory_error_end); f(speed_factor_min); f(speed_factor_max); g8(cone_angle_z_vs_speed);
    f(cone_x_second_pass); f(cone_z_second_pass); g8(landing_time_bonus); g8(landing_com_scalar_vs_slope);
    g8(landing_force_scalar); g8(grind_penalty_vs_distance); f(score_middle_bonus); f(score_landing_force);
    f(score_landing_direction); f(score_transition); f(surface_unrideable_score); f(surface_dont_align_score);
    f(natural_air_off_verts_scalar); f(minimum_valid_time); f(minimum_time_after_apex);
    f(minimum_normal_delta_second_pass); f(maximum_trajectory_adjust); f(wall_ride_test_distance);
    f(wall_ride_minimum_height); f(wall_ride_angle_allow_landing); f(wall_ride_height_score);
    for (float v : wall_ride_boost.x) f(v);
    for (float v : wall_ride_boost.y) f(v);
    f(wall_ride_normal_dot_limit); g8(displacement_vs_speed); g8(displacement_vs_ground_normal);
    f(trajectory_radius); f(trajectory_displacement); w.push_back(static_cast<std::uint32_t>(minimum_trajectory_frames));
    f(vert_jump_align_factor); f(vert_jump_align_max_ground_normal_y); f(vert_jump_align_min_direction_y);
    f(vert_jump_align_max_angle); f(grind_penalty_domain);
    return w;
}
float grind_lock_distance(const anim::StockCollections& d, const char* mode) {
    return d.real("physics_mode", mode, "GrindLockDist");
}

// ---- selector.rs ----
const std::vector<QueryRequest>& TrajectorySelector::requests() const {
    static const std::vector<QueryRequest> empty;
    return batch_ ? batch_->requests : empty;
}
void TrajectorySelector::reset() {
    valid_ = false;
    suggested_normal_.reset();
    grind_normal_.reset();
    just_changed_ = false;
    all_predictions_missed_ = false;
    pass_ = 0;
    grind_locked_to_middle_ = false;
    if (selection_) selection_->com_trajectory = Trajectory{kZero, kZero, kZero, -1.f};
}
bool TrajectorySelector::launch(LaunchInfo info, const SelectorInput& input, const SelectorSettings& s) {
    if (pending_) return false;
    if (info.trajectory_count == 0) throw std::runtime_error("GetLaunchInfo supplied zero trajectory candidates");
    pass_ = 0;
    valid_ = false;
    grind_acquired_9652_ = false; // 82D679E4
    // Launch invalidates 9636 but retains the cached winning result and COM.
    selected_index_.reset();
    grind_normal_.reset();
    adjusted_on_vert_ = adjust_velocity(info, input, s);
    launch_info_ = info;
    launch_pass(input, s);
    return true;
}
void TrajectorySelector::launch_pass(const SelectorInput& input, const SelectorSettings& s) {
    if (!launch_info_) throw std::logic_error("Launch owns the packet before its batch");
    const LaunchInfo info = *launch_info_;
    all_predictions_missed_ = false;
    if (selection_) selection_->wall_ride = false;
    LaunchBatch batch = make_batch(info, input, s);
    // Only velocities are written by InitTrajectoryInfo; other candidate fields persist.
    const std::size_t wanted = std::max(candidates_.size(), batch.requests.size());
    while (candidates_.size() < wanted) {
        Candidate c;
        c.prediction = Prediction{QueryResult::miss(), batch.requests[0]};
        c.start_velocity = kZero;
        c.normal = kZero;
        c.collision_velocity = kZero;
        c.collision_position = kZero;
        candidates_.push_back(c);
    }
    for (std::size_t index = 0; index < batch.requests.size(); ++index) {
        Candidate& c = candidates_[index];
        c.start_velocity = batch.velocities[index];
        c.prediction = Prediction{QueryResult::miss(), batch.requests[index]};
    }
    batch_ = std::move(batch);
    pending_ = true;
}
bool TrajectorySelector::score(std::size_t count, const SelectorInput& input, const SelectorSettings& s,
                               const GrindEvaluator& grind, const LineQuery& line) {
    bool all_miss = true; // selector 9662, consumed by PhysicsAir COM latch
    float highest_wall = -1000000.f;
    for (std::size_t index = 0; index < count; ++index) {
        Candidate& c = candidates_[index];
        c.score = 0.f;
        c.wall_score = 0.f;
        c.wall_ride = false;
        c.grind.reset();
        if (!c.prediction.result.valid()) continue;
        all_miss = false;
        if (c.prediction.result.contact_frame < s.minimum_trajectory_frames) continue;
        const bool middle = index == 0 && pass_ == 1;
        const float middle_bonus = middle && !adjusted_on_vert_ ? s.score_middle_bonus : 0.f;
        c.collision_position = c.prediction.collision_position();
        c.normal = c.prediction.result.suggested_normal();
        c.prediction.result.contact_normal = c.normal;
        c.collision_velocity = c.prediction.collision_velocity();
        const float force_dot = dot(c.normal, c.collision_velocity);
        const float sideways = length(cross(c.normal, normalize(c.collision_velocity)));
        const float scalar = s.landing_force_scalar.evaluate(std::fabs(force_dot));
        const float force_score = (force_dot * s.score_landing_force) * scalar;
        const float direction_score = (sideways * s.score_landing_direction) * scalar;
        const bool acquire = middle && !((input.flags_2472 & 0x20000000u) != 0 &&
                                         (input.offboard_flags_1776 & 0x04000000u) != 0 &&
                                         (input.offboard_flags_1776 & 0x08000000u) == 0);
        const GrindEvaluation evaluation = grind(c.prediction, acquire);
        c.grind = evaluation.target;
        if (acquire && evaluation.target) grind_acquired_9652_ = true; // CalculateGrindScore 82D69D38 (stays set until Launch)
        float grind_score;
        if ((input.flags_2476 & 0x02000000u) != 0) grind_score = 0.f;
        else if (evaluation.score != 0.f) grind_score = evaluation.score;
        else if (input.grind_lock_distance > 0.5f || !middle)
            grind_score = s.grind_penalty_vs_distance.evaluate(evaluation.penalty_input());
        else grind_score = 0.f;
        if (grind_score <= 0.f) {
            c.wall_score = wall_score(c.prediction, grind_score < 0.f, s, highest_wall, line);
            c.wall_ride = c.wall_score > 0.f;
            if (c.wall_score < 0.f) c.prediction.result.contact_normal = kUpVector;
        }
        float surface_score = 0.f;
        if (grind_score <= 1.f) {
            switch ((c.prediction.result.surface >> 7) & 31u) {
            case 6:
                surface_score = s.surface_unrideable_score;
                c.prediction.result.contact_normal = input.reference_up;
                break;
            case 7:
                surface_score = s.surface_dont_align_score;
                c.prediction.result.contact_normal = input.reference_up;
                break;
            case 8: surface_score = s.surface_dont_align_score; break;
            default: break;
            }
        }
        c.normal = c.prediction.result.contact_normal;
        float transition = 0.f;
        if (adjusted_on_vert_) {
            if (input.directional_input < 0.5f && grind_score > 0.f) {
                c.grind.reset();
                grind_acquired_9652_ = false; // 82D69580..9590
                grind_score = s.grind_penalty_vs_distance.evaluate(0.f);
            }
            const float sign = input.directional_input >= 0.5f ? 1.f : -1.f;
            V4 heading = input.heading_direction;
            heading[1] = 0.f;
            const float since_apex = std::fabs(c.prediction.result.contact_time - apex_time(c.prediction));
            const float penalty = since_apex >= s.minimum_time_after_apex ? 0.f : -500.f;
            const float coefficient = ((1.f - std::fabs(input.ground_normal[1])) * sign) * s.score_transition;
            transition = dot(c.normal, normalize(heading)) * coefficient + penalty;
        }
        c.score = s.landing_time_bonus.evaluate(c.prediction.result.contact_time) +
                  (((((direction_score + 1.f) + force_score) + middle_bonus) + grind_score) + transition);
        c.score += surface_score;
        static const bool selector_trace = [] { // Diagnostic (clean-landing parity): per-candidate score terms
#if defined(_MSC_VER)
            char* value = nullptr; std::size_t size = 0;
            const bool on = _dupenv_s(&value, &size, "SKATE3_SELECTOR_TRACE") == 0 && value != nullptr;
            std::free(value); return on;
#else
            return std::getenv("SKATE3_SELECTOR_TRACE") != nullptr;
#endif
        }();
        if (selector_trace)
            std::printf("SELECTOR_SCORE pass %u cand %zu v %.3f,%.3f,%.3f t %.3f n %.3f,%.3f,%.3f time %.3f dir %.2f force %.2f mid %.2f grind %.2f trans %.2f surf %.2f total %.2f\n",
                        static_cast<unsigned>(pass_), index, c.start_velocity[0], c.start_velocity[1], c.start_velocity[2],
                        c.prediction.result.contact_time, c.normal[0], c.normal[1], c.normal[2],
                        s.landing_time_bonus.evaluate(c.prediction.result.contact_time), direction_score, force_score, middle_bonus,
                        grind_score, transition, surface_score, c.score);
    }
    // AddWallRideScores runs after ALL candidates, using the final highest Y.
    for (std::size_t index = 0; index < count; ++index) {
        Candidate& c = candidates_[index];
        if (c.prediction.result.valid() && c.prediction.result.contact_frame >= s.minimum_trajectory_frames) {
            if (c.wall_score == 0.f && c.prediction.collision_position()[1] > highest_wall) c.wall_score = 2000.f;
            c.score += c.wall_score;
        }
    }
    return all_miss;
}
bool TrajectorySelector::complete_batch(const std::vector<QueryResult>& results, const SelectorInput& input,
                                        const SelectorSettings& s, const GrindEvaluator& grind, const LineQuery& line) {
    just_changed_ = false;
    if (!pending_) return valid_;
    const std::size_t count = requests().size();
    if (results.size() != count) throw std::runtime_error("Trajectory completion count differs from submitted batch");
    just_changed_ = pass_ == 2;
    pending_ = false;
    pass_ = static_cast<std::uint16_t>(pass_ + 1);
    for (std::size_t i = 0; i < std::min(candidates_.size(), results.size()); ++i) candidates_[i].prediction.result = results[i];
    all_predictions_missed_ = score(count, input, s, grind, line);
    std::size_t index = 0;
    float best = -100000000.f;
    for (std::size_t i = 0; i < count; ++i) {
        if (candidates_[i].score > best) {
            best = candidates_[i].score;
            index = i;
        }
    }
    const Candidate c = candidates_[index];
    for (std::size_t i = 0; i < count; ++i)
        if (candidates_[i].grind) {
            grind_normal_ = candidates_[i].grind->vertical_normal;
            break;
        }
    selected_index_ = index;
    // The copied COM trajectory is only recalculated on a valid-time result.
    Selection selection;
    selection.candidate_index = index;
    selection.prediction = c.prediction;
    selection.start_velocity = c.start_velocity;
    selection.landing_normal = c.normal;
    selection.collision_velocity = c.collision_velocity;
    selection.collision_position = c.collision_position;
    // Ctor 82D66DC0 initializes 2704/2720/2736 = zero, 2752 = -1.
    selection.com_trajectory = selection_ ? selection_->com_trajectory : Trajectory{kZero, kZero, kZero, -1.f};
    selection.surface_category = selection_ ? selection_->surface_category : 0u;
    selection.wall_ride = c.wall_ride;
    selection.grind = c.grind;
    if (c.prediction.result.contact_time < s.minimum_valid_time) {
        suggested_normal_ = c.prediction.result.contact_normal;
        valid_ = false;
        just_changed_ = false;
        selection_ = selection;
        return false;
    }
    selection.surface_category = (c.prediction.result.surface >> 7) & 31u;
    selection.com_trajectory = com_trajectory(selection, input, s);
    // IsSecondPassRequired 82D68C80: 9653 = 9652 && selected index 0. 9652 is the sticky "a centre acquisition
    // succeeded since the Launch" byte, so a pass-2 centre win (no acquisition in pass 2) keeps the pass-1 lock.
    grind_locked_to_middle_ = index == 0 && (::skate3::viewer::reference::rust_parity::trajectory_lock_per_candidate ? c.grind.has_value() : grind_acquired_9652_);
    const bool second_pass = pass_ == 1 && count >= 2 && !grind_locked_to_middle_ &&
                             !(angle_between(selection.landing_normal, input.ground_normal) <
                               s.minimum_normal_delta_second_pass);
    selection_ = selection;
    valid_ = true;
    if (second_pass) {
        if (!launch_info_) throw std::logic_error("completed launch packet");
        launch_info_->start_velocity = selection.start_velocity;
        launch_info_->cone_angle_x = s.cone_x_second_pass;
        launch_info_->cone_angle_z = s.cone_z_second_pass;
        launch_pass(input, s);
        pass_ = 2;
    }
    return valid_;
}
Trajectory TrajectorySelector::com_trajectory(const Selection& selection, const SelectorInput& input,
                                              const SelectorSettings& s) const {
    if (!launch_info_ || !batch_) throw std::logic_error("completed launch packet / query batch");
    const LaunchInfo& info = *launch_info_;
    Trajectory trajectory = selection.prediction.request.trajectory;
    const float scalar = s.landing_com_scalar_vs_slope.evaluate(selection.landing_normal[1]);
    const V4 delta = sub(info.animation_com_position, trajectory.position);
    const float height = std::fabs(dot(input.reference_up, sub(batch_->origin, info.animation_com_position))) * scalar;
    const V4 offset = scale(selection.landing_normal, height);
    if (selection.prediction.result.contact_frame > 0) {
        trajectory.position = add(trajectory.position, delta);
        adjust_trajectory(trajectory, selection.prediction.result.contact_frame, sub(offset, delta),
                          s.maximum_trajectory_adjust);
    }
    return trajectory;
}

// ---- air_trajectory/mod.rs ----
AirTrajectoryRuntime::AirTrajectoryRuntime(SelectorSettings settings)
    : settings_(std::move(settings)) {
    grind_ = [domain = settings_.grind_penalty_domain](Prediction&, bool) {
        GrindEvaluation e;
        e.score = 0.f;
        e.distance = 1000.f;
        e.penalty_domain = domain;
        return e;
    };
}
AirTrajectoryRuntime::AirTrajectoryRuntime(SelectorSettings settings, GrindEvaluator grind)
    : settings_(std::move(settings)), grind_(std::move(grind)) {
    if (!grind_) throw std::invalid_argument("Air trajectory requires a grind evaluator");
}
bool AirTrajectoryRuntime::launch(const LaunchInfo& info, const SelectorInput& input, const TrajectoryWorld& world) {
    const bool launched = selector_.launch(info, input, settings_);
    if (launched) submit(world);
    return launched;
}
bool AirTrajectoryRuntime::update(const SelectorInput& input, const TrajectoryWorld& world) {
    // ==== skate3-phys ==== a batch submitted this tick is not ready until the next world step (82D68800 mIsReady).
    if (!pending_results_ || (ticked_ && submitted_tick_ == tick_)) return selector_.update_without_completion();
    const std::vector<QueryResult> results = std::move(*pending_results_);
    pending_results_.reset();
    const bool valid = selector_.complete_batch(results, input, settings_, grind_,
                                                [&world](const V4& s, const V4& e, float r) { return world.line(s, e, r); });
    if (selector_.pending()) submit(world);
    return valid;
}
void AirTrajectoryRuntime::submit(const TrajectoryWorld& world) {
    std::vector<QueryResult> results;
    results.reserve(selector_.requests().size());
    for (const QueryRequest& request : selector_.requests()) results.push_back(world.query(request));
    if (observer_) observer_(selector_, results);
    pending_results_ = std::move(results);
    submitted_tick_ = tick_;
    ++submissions_;
}

// ---- air_phase.rs / air_phase/input.rs / air::state ----
namespace {
const V4 kComAcceleration{0.f, word(0xc11ccccdu), 0.f, 0.f}; // initializer 82F826B0 / 822F8B40
// air::state AirMath (math.rs) over the PhysicsAirMath contract.
float air_length(const V4& value) {
    const float square = dot(value, value);
    const float len = square * inverse_length_squared(square, 2);
    return square == 0.f ? 0.f : len;
}
V4 clamp_vector_within_max_length(const V4& value, float maximum) {
    // 82BD3D90..3E74, including the original short-vector bge and fsel.
    const float len = air_length(value);
    if (!(len >= word(0x37800000u))) return value;
    const float bound = maximum - len >= -0.f ? len : maximum;
    float inverse = recip_estimate(len);
    for (int i = 0; i < 2; ++i) inverse = std::fma(inverse, std::fma(-inverse, len, 1.f), inverse);
    return {(value[0] * bound) * inverse, (value[1] * bound) * inverse, (value[2] * bound) * inverse,
            (value[3] * bound) * inverse};
}
} // namespace

LaunchInfo physics_air_launch_info(const Frame& reckoning_system, const Frame& reckoning_inverse_system,
                                   const V4& velocity_400, const V4& prepared_jump_704, const V4& skeleton_local_com_16208,
                                   const V4& skeleton_local_board_16240, const V4& board_position_deck3,
                                   const V4& animation_com_592, float timestep_2604, std::uint32_t flags_2468,
                                   const SelectorSettings& s) {
    LaunchInfo info;
    info.reckoning_transform = reckoning_system;
    info.reckoning_inverse = reckoning_inverse_system;
    info.start_velocity = velocity_400;
    info.com_velocity = prepared_jump_704;
    info.skeleton_vector_160 = skeleton_local_com_16208;
    info.skeleton_vector_176 = skeleton_local_board_16240;
    info.board_position = board_position_deck3;
    info.animation_com_position = animation_com_592;
    info.cone_angle_x = s.cone_x;
    info.cone_angle_z = s.cone_z;
    info.timestep = timestep_2604;
    info.trajectory_count = (flags_2468 & 0x2000u) != 0 ? 7 : 1;
    return info;
}
V4 calculate_velocity_from_jump(const PhysicsAirFrame& frame, std::int32_t frames) {
    const float frame_seconds = frame.delta_time_2604 * static_cast<float>(frames);
    const float gravity_delta = frame_seconds * frame.gravity_y_2648;
    V4 predicted = frame.jump_velocity_848;
    predicted[0] += 0.f;
    predicted[1] += gravity_delta;
    predicted[2] += 0.f;
    predicted[3] += 0.f;
    const V4 current = frame.current_velocity_400;
    V4 error{current[0] - predicted[0], current[1] - predicted[1], current[2] - predicted[2], current[3] - predicted[3]};
    V4 output = predicted;
    // vcmpgtfp(error.y, -3.0): false (incl. equality/unordered) selects the current vertical velocity.
    if (!(error[1] > word(0xC0400000u))) output[1] = current[1];
    error[1] = 0.f;
    const float horizontal_error_squared = dot(error, error);
    // Native fcmpu+blt skips correction only for an ordered value below 9.0.
    if (!(horizontal_error_squared < word(0x41100000u))) {
        V4 predicted_horizontal = output;
        predicted_horizontal[1] = 0.f;
        const float maximum_length = air_length(predicted_horizontal);
        V4 current_horizontal = current;
        current_horizontal[1] = 0.f;
        const V4 clamped = clamp_vector_within_max_length(current_horizontal, maximum_length);
        output[0] = clamped[0];
        output[2] = clamped[2];
    }
    return output;
}
void integrate_trajectory_fixed_step(ComTrajectory& trajectory) {
    const float fixed_step = word(0x3C888889u);
    const float step_squared = fixed_step * fixed_step;
    V4 linear_position{}, next_velocity{}, next_position{};
    for (int lane = 0; lane < 4; ++lane) linear_position[lane] = std::fma(trajectory.velocity[lane], fixed_step, trajectory.position[lane]);
    for (int lane = 0; lane < 4; ++lane) next_velocity[lane] = std::fma(trajectory.acceleration[lane], fixed_step, trajectory.velocity[lane]);
    const float half = word(0x3F800000u) * word(0x3F000000u);
    for (int lane = 0; lane < 4; ++lane)
        next_position[lane] = std::fma(trajectory.acceleration[lane] * half, step_squared, linear_position[lane]);
    trajectory.position = next_position;
    trajectory.velocity = next_velocity;
}

// ==== Realistic Mod ==== the COM acceleration: TU3's word unless the player's gravity is scaled
const V4& PhysicsAirTrajectory::com_acceleration() const { return com_acceleration_set_ ? com_acceleration_ : kComAcceleration; }
void PhysicsAirTrajectory::set_gravity_scale(float scale) {
    com_acceleration_set_ = scale != 1.f;
    com_acceleration_ = kComAcceleration;
    if (com_acceleration_set_) com_acceleration_[1] = kComAcceleration[1] * scale;
}
void PhysicsAirTrajectory::enter(const PhysicsAirFrame& frame) {
    selector_latch_174_ = false;
    trajectory_query_countdown_ = 0;
    landing_normal_ = kUpVector;
    bool use_com;
    if (frame.previous_physics_category_2516 == 400 || frame.previous_physics_state_2504 == 701) {
        use_com = (frame.flags_2468 & 0x4000u) == 0;
    } else {
        const std::int32_t p = frame.previous_physics_state_2504;
        use_com = !(p == 100 || p == 103 || p == 201);
    }
    use_centre_of_mass_velocity_ = use_com;
    if (use_com) {
        V4 velocity = frame.trajectory_velocity_608;
        if (frame.previous_physics_state_2504 == 500) velocity[1] = fmin_rs(velocity[1] * word(0x3f266666u), 3.f);
        if (frame.frames_since_jump_correction_2576 < 12)
            velocity = calculate_velocity_from_jump(frame, frame.frames_since_jump_correction_2576);
        centre_of_mass_trajectory_ = ComTrajectory{frame.trajectory_position_592, velocity, com_acceleration(), -1.f};
    }
}
bool PhysicsAirTrajectory::advance(const PhysicsAirFrame& frame, const LaunchInfo& base_info, const SelectorInput& input,
                                   const V4& current_landing_normal_1152, AirTrajectoryRuntime& runtime,
                                   const TrajectoryWorld& world) {
    trajectory_query_countdown_ =
        static_cast<std::int32_t>(static_cast<std::uint32_t>(trajectory_query_countdown_) - 1u); // wrapping_sub
    bool launched = false;
    if (trajectory_query_countdown_ <= 0 && (frame.flags_2468 & 0x8000u) == 0 && frame.previous_physics_state_2504 != 0 &&
        !runtime.selector().pending()) {
        LaunchInfo info = base_info;
        if (frame.frames_since_jump_correction_2576 < 12) {
            info.start_velocity = calculate_velocity_from_jump(frame, frame.frames_since_jump_correction_2576);
        } else if (use_centre_of_mass_velocity_) {
            // COM helper 82D34570 repeats Fill, then offsets start/board and narrows the cone.
            const V4 velocity = centre_of_mass_trajectory_.velocity;
            for (int i = 0; i < 4; ++i) info.start_velocity[i] = std::fma(com_acceleration()[i], word(0x3c888889u), velocity[i]);
            info.start_position_override = info.animation_com_position;
            info.start_position_override[1] += word(0xbf266666u);
            info.board_position_override = info.animation_com_position;
            info.board_position_override[1] += word(0xbf4ccccdu);
            info.use_position_override = true;
            info.trajectory_count = 5;
            info.cone_angle_x *= word(0x3ecccccdu);
            info.cone_angle_z *= word(0x3ecccccdu);
        }
        info.player_jumped = false;
        last_launch_info_ = info;
        runtime.launch(info, input, world);
        trajectory_query_countdown_ = 7;
        launched = true;
    }
    runtime.update(input, world);
    const V4 normal = runtime.selector().suggested_normal().value_or(current_landing_normal_1152);
    landing_normal_ = normal;
    if (!use_centre_of_mass_velocity_) {
        if (!selector_latch_174_) selector_latch_174_ = runtime.selector().all_predictions_missed();
        if (selector_latch_174_) {
            use_centre_of_mass_velocity_ = true;
            centre_of_mass_trajectory_ =
                ComTrajectory{frame.trajectory_position_592, frame.trajectory_velocity_608, com_acceleration(), -1.f};
        }
    }
    if (frame.state_timer_2664 <= 0.f) {
        // blend = 0: the air reckoning update is the caller's.
    } else if ((frame.flags_2468 & 0x4000u) != 0) {
        use_centre_of_mass_velocity_ = false;
    }
    if (use_centre_of_mass_velocity_) integrate_trajectory_fixed_step(centre_of_mass_trajectory_);
    return launched;
}
std::optional<float> PhysicsAirTrajectory::air_184_write() const {
    if (selector_latch_174_) return word(0x40800000u);
    return std::nullopt;
}

// ---- KnownAir ----
void KnownAirLandingClock::init(const TrajectorySelector& selector) {
    if (!selector.selection()) throw std::runtime_error("KnownAir requires a completed selected trajectory");
    landing_normal_64_ = selector.selection()->landing_normal;
    // 82D35580 reads r30+48; r30 is the complete winning result.
    collision_time_196_ = selector.selection()->prediction.result.contact_time;
}
void KnownAirLandingClock::enter(const TrajectorySelector& selector) {
    time_in_state_180_ = 0.f;
    init(selector);
}
void KnownAirLandingClock::update(const TrajectorySelector& selector, std::uint32_t flags_2468, float delta_time_2604) {
    if (selector.just_changed()) init(selector);
    if ((flags_2468 & 0x8u) == 0) time_in_state_180_ += delta_time_2604;
}
float KnownAirLandingClock::time_until_collision_184(std::uint32_t flags_2468) const {
    if ((flags_2468 & 0x8u) != 0) return word(0x7F7FFFFFu);
    return collision_time_196_ - time_in_state_180_;
}

} // namespace skate3::viewer::reference::trajectory
