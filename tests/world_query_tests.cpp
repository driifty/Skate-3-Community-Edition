// Physics/world pair query candidate tests (sphere against world triangle).
// Analytic oracles below are double-precision closest-point geometry,
// independent of the Rust reference; the corpus commands feed the separate
// offline Rust differential (tools/compare_world_query_reference).
#include "skate3/world_query.hpp"
#include <bit>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

namespace {
using namespace skate3;
using namespace skate3::research;
unsigned checks = 0;
void require(bool ok, const char* why) { ++checks; if (!ok) throw std::runtime_error(why); }
template<class F> void rejects(F action, const char* why) {
    bool caught = false; try { action(); } catch (const std::exception&) { caught = true; } require(caught, why);
}
std::uint32_t u(float x) { return std::bit_cast<std::uint32_t>(x); }
float f(std::uint32_t x) { return std::bit_cast<float>(x); }
VectorWords vec(float x, float y, float z, float w = 0.f) { return {u(x), u(y), u(z), u(w)}; }
VectorWords point(float x, float y, float z) { return vec(x, y, z, 1.f); }
bool near(std::uint32_t a, double b, double tolerance) { return std::fabs(f(a) - b) <= tolerance; }
bool near3(const std::uint32_t* a, const std::array<double,3>& b, double t) {
    return near(a[0], b[0], t) && near(a[1], b[1], t) && near(a[2], b[2], t);
}
bool near3(const VectorWords& a, const std::array<double,3>& b, double t) { return near3(a.data(), b, t); }

using D3 = std::array<double,3>;
D3 sub(D3 a, D3 b) { return {a[0]-b[0], a[1]-b[1], a[2]-b[2]}; }
D3 add(D3 a, D3 b) { return {a[0]+b[0], a[1]+b[1], a[2]+b[2]}; }
D3 mul(D3 a, double s) { return {a[0]*s, a[1]*s, a[2]*s}; }
double dot(D3 a, D3 b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }
D3 cross(D3 a, D3 b) { return {a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]}; }
D3 unit(D3 a) { return mul(a, 1.0 / std::sqrt(dot(a, a))); }
// Ericson, Real-Time Collision Detection 5.1.5: closest point on a triangle.
D3 closest_on_triangle(D3 p, D3 a, D3 b, D3 c) {
    const D3 ab = sub(b, a), ac = sub(c, a), ap = sub(p, a);
    const double d1 = dot(ab, ap), d2 = dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) return a;
    const D3 bp = sub(p, b); const double d3 = dot(ab, bp), d4 = dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) return b;
    const double vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) return add(a, mul(ab, d1 / (d1 - d3)));
    const D3 cp = sub(p, c); const double d5 = dot(ab, cp), d6 = dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) return c;
    const double vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) return add(a, mul(ac, d2 / (d2 - d6)));
    const double va = d3 * d6 - d5 * d4;
    if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) return add(b, mul(sub(c, b), (d4 - d3) / ((d4 - d3) + (d5 - d6))));
    const double denom = 1.0 / (va + vb + vc);
    return add(a, add(mul(ab, vb * denom), mul(ac, vc * denom)));
}

// p0=(0,0,0) p1=(0,0,4) p2=(4,0,0): authored normal (p1-p0)x(p2-p0) = +Y.
Triangle floor_triangle(std::array<std::uint8_t,3> edges = {0x20, 0x20, 0x20}, bool one_sided = true) {
    Triangle t; t.points = {Vec3{0,0,0}, Vec3{0,0,4}, Vec3{4,0,0}}; t.edges = edges; t.has_edges = true; t.one_sided = one_sided;
    return t;
}
FixupSettings settings(float bend = 1.f, float epsilon = 0.f, bool object = false) {
    return {u(bend), u(epsilon), object, tu3_words::initial_face_tolerance, tu3_words::initial_face_tolerance};
}
GpInstance world_triangle(const Triangle& t, QueryOps q, std::uint32_t volume_word = 0xB0B0B0B0u) {
    return triangle_gp_instance(build_world_gp_triangle(t, tu3_words::crt_normal_threshold, q.feature), volume_word);
}
GpInstance sphere(float x, float y, float z, float r) { return sphere_gp_instance(point(x, y, z), u(r), 0, 0xA0A0A0A0u); }
D3 d3(const Vec3& v) { return {v.x, v.y, v.z}; }

PairQueryResult query(const GpInstance& a, const GpInstance& b, float limit, PairQueryRecord& out, QueryOps q,
                      const FixupSettings& s = settings()) {
    return world_pair_query_candidate(a, b, u(limit), s, tu3_words::crt_normal_threshold, out, q);
}

// A sphere against the floor triangle: B is the exact closest point, A the
// sphere surface point toward it, and the normal points from B to the centre.
void check_contact(QueryOps q, D3 centre, double radius, const char* why) {
    const auto t = floor_triangle();
    PairQueryRecord out;
    const auto r = query(sphere(float(centre[0]), float(centre[1]), float(centre[2]), float(radius)), world_triangle(t, q), 10.f, out, q);
    const D3 closest = closest_on_triangle(centre, d3(t.points[0]), d3(t.points[1]), d3(t.points[2]));
    const D3 n = unit(sub(centre, closest));
    require(r.native_return == 1 && out.words[4] == 1, why);
    require(near3(out.words.data() + 8, n, 2e-5), why);
    require(near3(out.words.data() + 16, closest, 2e-5), why);
    require(near3(out.words.data() + 12, sub(centre, mul(n, radius)), 2e-5), why);
    require(out.words[0] == 0xA0A0A0A0u && out.words[1] == 0xB0B0B0B0u && out.words[2] == 0 && out.words[3] == 0,
            "Guest words +132/+136 are copied, not followed");
}

void analytic_queries(QueryOps q) {
    check_contact(q, {1, 2, 1}, 0.5, "Face region: closest point below the centre");
    check_contact(q, {-1, 1.5, 1}, 0.5, "Edge region: refinement turns the normal toward edge p0-p1");
    check_contact(q, {3, 1, 3}, 0.25, "Edge region of the hypotenuse");
    check_contact(q, {-1, 1, -1}, 0.25, "Vertex region: clamped to corner p0");
    {   // Face case trace: one SAT axis (triangle normal), refinement keeps it.
        PairQueryRecord out;
        const auto r = query(sphere(1, 2, 1, 0.5f), world_triangle(floor_triangle(), q), 10.f, out, q);
        // The GP normal carries one rsqrte refinement, so these are within ulps.
        require(near(r.trace.separation, 2.0, 1e-5) && near(r.trace.initial_normal[1], -1.0, 1e-6),
                "SAT separation 2 along -Y (A toward B)");
        require(r.trace.refinement_tested && r.trace.refined && !r.trace.refined_flip, "count==1 refinement accepted without flip");
        require(r.trace.fixup_called && r.trace.fixup.trace.path == FixupPath::face_one_sided, "World triangle fixup, face path");
    }
    {   // Separation gate: sep > (fatB + limit) + fatA rejects before features; no publication.
        PairQueryRecord out; out.words.fill(0xDEADBEEFu);
        auto r = query(sphere(1, 2, 1, 0.5f), world_triangle(floor_triangle(), q), 1.4f, out, q);
        require(r.native_return == 0 && r.trace.separation_rejected && out.words[4] == 0xDEADBEEFu, "Gate rejects with record untouched");
        r = query(sphere(1, 2, 1, 0.5f), world_triangle(floor_triangle(), q), 1.5f, out, q);
        require(r.native_return == 1 && !r.trace.separation_rejected, "Equality passes (fcmpu; bgt)");
        require(out.words[5] == 0xDEADBEEFu && out.words[6] == 0xDEADBEEFu && out.words[7] == 0xDEADBEEFu,
                "Record words +20..+28 are never written");
    }
    {   // Back side of a one-sided triangle: fixup rejects, the record is still published.
        PairQueryRecord out;
        const auto r = query(sphere(1, -1, 1, 0.5f), world_triangle(floor_triangle(), q), 10.f, out, q);
        require(r.native_return == 0 && r.trace.fixup.trace.path == FixupPath::face_one_sided && !r.trace.fixup.accepted,
                "One-sided back face rejected by fixup");
        require(out.words[4] == 1 && near3(out.words.data() + 8, D3{0, -1, 0}, 0) && near3(out.words.data() + 12, D3{1, -0.5, 1}, 2e-6),
                "Rejected query still publishes count, normal and points (r3 = 0)");
    }
    {   // Triangle fatness offsets the B point along the normal after fixup.
        auto gp = build_world_gp_triangle(floor_triangle(), tu3_words::crt_normal_threshold, q.feature);
        gp.fatness = u(0.125f);
        PairQueryRecord out;
        query(sphere(1, 2, 1, 0.5f), triangle_gp_instance(gp, 1), 10.f, out, q);
        require(near3(out.words.data() + 16, D3{1, 0.125, 1}, 1e-6) && near3(out.words.data() + 12, D3{1, 1.5, 1}, 1e-6),
                "A + n*fatA, B - n*fatB with n from A toward B");
    }
    {   // Disabled vertex between two convex edges rejects in the vertex region.
        PairQueryRecord out;
        const auto r = query(sphere(-1, 1, -1, 0.25f), world_triangle(floor_triangle({0x60, 0x20, 0x20}), q), 10.f, out, q);
        require(r.native_return == 0 && r.trace.fixup.trace.path == FixupPath::vertex_one_sided_disabled_reject,
                "Vertex-disabled corner rejects the refined vertex normal");
    }
}

GpInstance counted(std::uint32_t normals, std::uint32_t edges) {
    GpInstance gp; gp.words[35] = (normals << 24) | (edges << 16); gp.words[36] = 2; return gp;
}
void put(GpInstance& gp, unsigned byte, const VectorWords& v) { for (unsigned i = 0; i < 4; ++i) gp.words[byte / 4 + i] = v[i]; }

void axes(QueryOps q) {
    std::array<VectorWords,16> out{};
    {   GpInstance a = counted(3, 0), b = counted(1, 0);
        put(a, 16, vec(1, 0, 0)); put(a, 32, vec(0, 1, 0)); put(a, 48, vec(0, 0, 1)); put(b, 16, vec(0, 0, -1));
        require(separating_axis_candidates(a, b, out, q) == 4 && out[0] == vec(0, 0, 1) && out[1] == vec(0, 1, 0) &&
                out[2] == vec(1, 0, 0) && out[3] == vec(0, 0, -1), "Normals copied +48, +32, +16 for A, then B");
    }
    {   GpInstance a = counted(0, 1), b = counted(0, 1);
        put(a, 64, vec(1, 0, 0)); put(b, 64, vec(1, 0, 0));
        out = {};
        // Parallel edges: the pair cross and the perpendicular fail; delta fallback cross(cross(d,e),e).
        put(a, 0, point(0, 2, 0)); put(b, 0, point(0, 0, 0));
        require(separating_axis_candidates(a, b, out, q) == 1 && near3(out[0], D3{0, -1, 0}, 1e-6),
                "Parallel segments fall back to the in-plane separation (d x e) x e");
    }
    {   // Per-secondary gate (82ACECD4/82ACED68): a tiny A edge passes the
        // perpendicular gate but its own secondary fails; Rust normalizes both.
        // |perp| = |A| = 1e-4 > 2^-23, but |A x perp| = 1e-8 < 2^-23.
        GpInstance a = counted(0, 1), b = counted(0, 1);
        put(a, 64, vec(1e-4f, 0, 0)); put(b, 64, vec(0, 0, 1));
        out = {};
        const auto count = separating_axis_candidates(a, b, out, q);
        require(count == 1 && near3(out[0], D3{1, 0, 0}, 1e-6), "Only the B secondary survives its own length gate");
        require(near3(out[1], D3{0, 0, 0}, 0), "No speculative slot beyond the survivor");
    }
    {   // Edge-pair speculative store: a rejected raw cross remains in the next slot.
        GpInstance a = counted(1, 1), b = counted(0, 1);
        put(a, 16, vec(0, 1, 0)); put(a, 64, vec(1, 0, 0)); put(b, 64, vec(1, 1e-8f, 0)); // |perp| < 2^-23 too
        out = {};
        require(separating_axis_candidates(a, b, out, q) == 1 && out[0] == vec(0, 1, 0) && f(out[1][2]) != 0.f,
                "Rejected edge-pair candidate stays as a raw speculative store");
    }
    {   GpInstance a = sphere(0, 0, 0, 1), b = sphere(0, 0, 0, 1);
        require(separating_axis_candidates(a, b, out, q) == 0, "Coincident points: native null return");
        const auto s = generic_separating_direction(a, b, q);
        require(s.null_axes && s.axis_count == 1 && s.normal == vec(0, 0, 1) && s.separation[0] == u(0.f),
                "Null axes substitute (0,0,1,0)");
    }
}

// Native FPU compare / vmulfp details found by listing review (WORLD_KERNELS.md).
// Each case is built so the native choice changes an observable output word.
void native_compare_fixes(QueryOps reference, QueryOps rust) {
    {   // 82ACBAD0 parallel single-point path, right branch: A picks its origin
        // when !(a0 >= a1) (fcmpu; bge). NaN dots therefore select the origin
        // (tag - 1); a vector `a1 > a0` test would pick the far end (tag + 1).
        MaximumFeature a, b; FeaturePrism prism;
        const auto segment = [](MaximumFeature& m, const VectorWords& origin) {
            m.words[0] = 10; m.words[140] = 1;
            const VectorWords record[4] = {origin, vec(1, 0, 0), {}, vec(1, 1, 1, 1)};
            for (unsigned k = 0; k < 4; ++k) for (unsigned i = 0; i < 4; ++i) m.words[4 + 4 * k + i] = record[k][i];
        };
        const float nan = f(0x7FC00000);
        segment(a, point(nan, 0, 0)); segment(b, point(nan, 0, 0));
        for (const auto q : {reference, rust}) {
            auto fa = a, fb = b;
            require(find_feature_intersection_prism(prism, fa, fb, vec(0, 1, 0), tu3_words::crt_normal_threshold, q) == 1 && prism.count() == 1,
                    "Parallel NaN segments take the single-point path");
            require(fa.tag() == 9 && fb.tag() == 11, "82ACC044..C110 polarity: A origin (tag-1), B end (tag+1)");
        }
    }
    {   // 82ACFE60: triangle/box normal is axis * (+1.0) through vmulfp. A
        // denormal lane flushes under the FTZ reference policy and survives
        // under the Rust policy; a sign-bit flip would keep it in both.
        GpInstance tri, box;
        const auto put4 = [](GpInstance& gp, unsigned word, const VectorWords& v) { for (unsigned i = 0; i < 4; ++i) gp.words[word + i] = v[i]; };
        const std::uint32_t denormal = 0x00000123;
        put4(tri, 0, point(0, 0, 0)); put4(tri, 4, {denormal, u(1.f), 0, 0});
        put4(tri, 8, point(0, 0, 4)); put4(tri, 12, point(4, 0, 0));
        put4(tri, 16, vec(1, 0, 0)); put4(tri, 20, vec(-0.70710678f, 0, 0.70710678f)); put4(tri, 24, vec(0, 0, -1));
        tri.words[35] = 0x01030000; tri.words[36] = 3;
        put4(box, 0, point(0, 5, 0));
        for (unsigned i = 0; i < 3; ++i) {
            VectorWords axis{}; axis[i] = u(1.f);
            put4(box, 4 + 4 * i, axis); put4(box, 16 + 4 * i, axis); box.words[28 + i] = u(0.5f);
        }
        box.words[35] = 0x03030000; box.words[36] = 4;
        const auto r = pair_separating_direction(tri, box, reference), s = pair_separating_direction(tri, box, rust);
        require(r.selected == 0 && !r.flipped && s.selected == 0 && !s.flipped, "Triangle normal selected, not flipped");
        require(r.normal[0] == 0 && s.normal[0] == denormal, "vmulfp by +1.0 flushes the denormal lane only under FTZ");
    }
    {   // 82ACD7D8 (quad/quad) gates edge crossings on |den| > [830BDD40], the
        // live CRT threshold vector, now an explicit input. An extreme value
        // must suppress every crossing and leave only contained corners.
        const auto box = [](float cx, float cy, bool rotate) {
            GpInstance g; g.words[36] = 4; g.words[35] = 0x03030000;
            const VectorWords c = point(cx, cy, 0);
            for (unsigned k = 0; k < 4; ++k) g.words[k] = c[k];
            const VectorWords axes[3] = {rotate ? vec(0.6f, 0, 0.8f) : vec(1, 0, 0), vec(0, 1, 0), rotate ? vec(-0.8f, 0, 0.6f) : vec(0, 0, 1)};
            for (unsigned k = 0; k < 3; ++k) for (unsigned j = 0; j < 4; ++j) { g.words[4 + 4 * k + j] = axes[k][j]; g.words[16 + 4 * k + j] = axes[k][j]; }
            for (unsigned k = 0; k < 3; ++k) g.words[28 + k] = u(1.f);
            return g;
        };
        const auto a = box(0, 0, false), b = box(0.5f, 2, true); // A top face y=1 meets B bottom face y=1
        for (const auto q : {reference, rust}) {
            MaximumFeature fa, fb; GpFeatureScratch scratch{};
            maximum_feature(a, 1, vec(0, 1, 0), tu3_words::crt_normal_threshold, fa, q, &scratch);
            maximum_feature(b, 0, vec(0, -1, 0), tu3_words::crt_normal_threshold, fb, q, &scratch);
            require(fa.count() == 4 && fb.count() == 4, "Box faces are quads");
            FeaturePrism live, blocked;
            auto la = fa, lb = fb, ba = fa, bb = fb;
            find_feature_intersection_prism(live, la, lb, vec(0, 1, 0), tu3_words::crt_normal_threshold, q);
            find_feature_intersection_prism(blocked, ba, bb, vec(0, 1, 0), 0x7F000000, q);
            require(live.count() > blocked.count(), "Quad/quad edge crossings depend on the explicit 830BDD40 threshold");
        }
    }
    {   // 82AD7A98 edge branch: the inline segment initializer gates on
        // squared length > [830BDD40]. An extreme threshold leaves a zero
        // length and zero direction; the CRT value gives the full 2h edge.
        GpInstance g; g.words[36] = 4; g.words[35] = 0x03030000;
        const VectorWords c = point(1, 2, 3);
        for (unsigned k = 0; k < 4; ++k) g.words[k] = c[k];
        for (unsigned k = 0; k < 3; ++k) {
            VectorWords axis{}; axis[k] = u(1.f);
            for (unsigned j = 0; j < 4; ++j) { g.words[4 + 4 * k + j] = axis[j]; g.words[16 + 4 * k + j] = axis[j]; }
            g.words[28 + k] = u(0.5f);
        }
        const auto diagonal = vec(0.70710678f, 0.70710678f, 0); // x, y far from tangent; z near: one small axis
        for (const auto q : {reference, rust}) {
            MaximumFeature live, blocked; GpFeatureScratch scratch{};
            maximum_feature(g, 1, diagonal, tu3_words::crt_normal_threshold, live, q, &scratch);
            maximum_feature(g, 1, diagonal, 0x7F000000, blocked, q, &scratch);
            require(live.count() == 1 && near3(live.words.data() + 4, D3{1.5, 2.5, 2.5}, 1e-6) &&
                    near(live.words[16], 1.0, 1e-5) && near3(live.words.data() + 8, D3{0, 0, 1}, 1e-5),
                    "Box edge branch: segment from the best corner along the near axis, length 2h");
            require(blocked.count() == 1 && blocked.words[16] == 0 && blocked.words[8] == 0 && blocked.words[10] == 0,
                    "Edge-segment gate reads the explicit 830BDD40 threshold");
        }
    }
}

// 82AD9B68 capsule CreateGPInstance: transform chain and native partial writes.
void capsule_gp(QueryOps q) {
    GpInstance gp; gp.words.fill(0xA5A5A5A5u);
    const std::array<VectorWords,4> m = {vec(0.6f, 0, -0.8f), vec(0, 1, 0), vec(0.8f, 0, 0.6f), point(1, 2, 3)};
    capsule_gp_instance(point(1, 0, 0), vec(0, 0, 1), u(0.25f), u(0.05f), 0x101, 0xC0C0C0C0u, &m, gp, q);
    require(near3(gp.words.data(), D3{1.6, 2, 2.2}, 1e-6) && gp.words[3] == u(1.f), "Centre = ((c.x*r0 + t) + c.y*r1) + c.z*r2");
    require(near3(gp.words.data() + 16, D3{0.8, 0, 0.6}, 1e-6) && gp.words[19] == 0, "Axis rotated without translation");
    require(gp.words[28] == u(0.25f) && gp.words[29] == 0xA5A5A5A5u && gp.words[30] == 0xA5A5A5A5u && gp.words[31] == 0xA5A5A5A5u,
            "+112: only lane 0 (half-length) is written");
    require(gp.words[35] == 0x0001A5A5u && gp.words[36] == 2 && gp.words[32] == u(0.05f) && gp.words[33] == 0xC0C0C0C0u &&
            gp.words[34] == 0 && gp.words[37] == 0x101, "Counts bytes 0/1, type 2, radius, opaque volume word, flags");
    GpInstance plain;
    capsule_gp_instance(point(4, 5, 6), vec(1, 0, 0), u(1.f), u(0.5f), 0, 0, nullptr, plain, q);
    require(plain.words[0] == u(4.f) && plain.words[16] == u(1.f) && plain.normal_count() == 0 && plain.edge_count() == 1,
            "Static path copies centre and axis");
}

// ==== cylinder (GP type 5) ==== 82ADB780 layout, 82ADB4B0 interval, 82ADA958 feature cases (the session notes' cylinder-gp.md).
void cylinder_gp(QueryOps q) {
    const auto w = [](double x) { return u(static_cast<float>(x)); };
    const VectorWords P{w(1.0), w(2.0), w(3.0), w(1.0)}, X{w(1.0), 0, 0, 0}, Y{0, 0, w(-1.0), 0}, Z{0, w(1.0), 0, 0}; // axis = +Y
    GpInstance gp;
    gp.words[30] = 0xABCDu; gp.words[20] = 0x1234u; // +0x78 lane 2 and +0x50 must survive
    cylinder_gp_instance(P, X, Y, Z, w(0.64), w(0.28), w(0.0), 1u, 7u, gp);
    require(gp.type() == GpType::cylinder && gp.normal_count() == 1 && gp.edge_count() == 1, "Cylinder GP type and counts");
    require(gp.words[4] == Z[0] && gp.words[5] == Z[1] && gp.words[16 + 1] == Z[1] && gp.words[8 + 2] == Y[2] && gp.words[12] == X[0], "Cylinder GP axes at +0x10 / +0x20 / +0x30 / +0x40");
    require(gp.words[28] == w(0.64) && gp.words[29] == w(0.28) && gp.words[30] == 0xABCDu && gp.words[20] == 0x1234u, "Cylinder dims lanes 0 / 1 only, +0x50 untouched");
    const auto along = project_gp(gp, {0, w(1.0), 0, 0}, false, q);
    require(near(along.min[0], 2.0 - 0.64, 1e-5) && near(along.max[0], 2.0 + 0.64, 1e-5), "Cylinder interval along the axis = +-hh");
    const auto across = project_gp(gp, {w(1.0), 0, 0, 0}, true, q);
    require(near(across.min[0], 1.0 - 0.28, 1e-5) && near(across.max[0], 1.0 + 0.28, 1e-5), "Cylinder interval across the axis = +-R");
    const double s = std::sqrt(0.5);
    const auto diagonal = project_gp(gp, {w(s), w(s), 0, 0}, false, q);
    require(near(diagonal.max[0], (1.0 + 2.0) * s + 0.64 * s + 0.28 * s, 1e-4), "Cylinder interval hh |k| + R sqrt(1 - k^2)");
    GpFeatureScratch scratch;
    MaximumFeature cap;
    maximum_feature(gp, 1, {0, w(1.0), 0, 0}, 0, cap, q, &scratch);
    require(cap.count() == 8 && near3(cap.words.data() + 132, {0.0, 1.0, 0.0}, 1e-6), "Cylinder top cap: 8 edges, normal +axis");
    for (unsigned i = 0; i < 8; ++i) require(near(cap.words[4 + 16 * i + 1], 2.64, 1e-5), "Cap vertices on the top rim");
    MaximumFeature bottom;
    maximum_feature(gp, 1, {0, w(-1.0), 0, 0}, 0, bottom, q, &scratch);
    require(bottom.count() == 8 && near3(bottom.words.data() + 132, {0.0, -1.0, 0.0}, 1e-6) && near(bottom.words[4 + 1], 1.36, 1e-5), "Cylinder bottom cap");
    MaximumFeature point;
    maximum_feature(gp, 1, {w(1.0), w(0.3), 0, 0}, 0, point, q, &scratch);
    require(point.count() == 0 && near3(point.words.data() + 136, {1.28, 2.64, 3.0}, 1e-5), "Cylinder oblique: the top rim support point");
    MaximumFeature side;
    scratch.cylinder_edge_plane = {0x11u, 0x22u, 0x33u, 0x44u};
    maximum_feature(gp, 1, {w(1.0), 0, 0, 0}, 0, side, q, &scratch);
    require(side.count() == 1 && near3(side.words.data() + 4, {1.28, 2.64, 3.0}, 1e-5) && near3(side.words.data() + 8, {0.0, -1.0, 0.0}, 1e-6) &&
            near(side.words[16], 1.28, 1e-5) && side.words[12] == 0x11u, "Cylinder side edge: top rim point, down the axis, length 2 hh, plane = caller scratch");
    // GetCandidates 82AD15D0 + ChooseBestCandidate 82AD2710 through the world pair query: an upright bin 1 cm above the floor triangle
    // rests on its bottom cap (the 8-gon against the face), normal +Y (B toward A).
    const auto floor = world_triangle(floor_triangle(), q);
    GpInstance bin;
    cylinder_gp_instance({w(1.2), w(0.65), w(1.2), w(1.0)}, X, Y, Z, w(0.64), w(0.28), 0, 0, 0xC0C0C0C0u, bin);
    {
        PairQueryRecord out;
        GpFeatureScratch fs;
        const auto sep = pair_separating_direction(bin, floor, q);
        require(near(sep.separation[0], 0.01, 1e-5) && near3(sep.normal, {0.0, -1.0, 0.0}, 1e-6), "Upright cylinder over a face: separation 1 cm along -Y (cylinder toward the floor)");
        const auto r = world_pair_query_candidate(bin, floor, w(0.1), settings(), tu3_words::crt_normal_threshold, out, q, &fs);
        require(r.native_return == 8 && near3(out.words.data() + 8, {0.0, 1.0, 0.0}, 1e-5), "Upright cylinder: 8 cap contacts, normal +Y");
        for (std::uint32_t i = 0; i < 8; ++i)
            require(near(out.words[12 + 8 * i + 1], 0.01, 1e-5) && near(out.words[16 + 8 * i + 1], 0.0, 1e-5), "Cap contacts 1 cm above the floor points");
        const auto reverse = pair_separating_direction(floor, bin, q); // VolCyl 82ACFEC8: the cylinder second, the normal negated
        require(near(reverse.separation[0], 0.01, 1e-5) && near3(reverse.normal, {0.0, 1.0, 0.0}, 1e-6), "Floor then cylinder: normal from the floor up");
    }
    {   // tipped 40 degrees about Z: the lowest rim point alone touches (oblique support point, one contact)
        const double a = 40.0 * 3.14159265358979 / 180.0, ca = std::cos(a), sa = std::sin(a);
        const VectorWords tz{w(-sa), w(ca), 0, 0}, tx{w(ca), w(sa), 0, 0}, ty{0, 0, w(-1.0), 0};
        const double low = 0.64 * ca + 0.28 * sa; // the centre height that puts the lowest rim point on the floor
        GpInstance tipped;
        cylinder_gp_instance({w(1.6), w(low + 0.005), w(1.6), w(1.0)}, tx, ty, tz, w(0.64), w(0.28), 0, 0, 0, tipped);
        PairQueryRecord out;
        GpFeatureScratch fs;
        const auto r = world_pair_query_candidate(tipped, floor, w(0.1), settings(), tu3_words::crt_normal_threshold, out, q, &fs);
        require(r.native_return == 1 && near3(out.words.data() + 8, {0.0, 1.0, 0.0}, 1e-4) && near(out.words[12 + 1], 0.005, 1e-4), "Tipped cylinder: one rim contact");
    }
}

void kernels(QueryOps q) {
    const auto tri = world_triangle(floor_triangle(), q);
    {   const auto i = project_gp(tri, vec(1, 0, 0), true, q);
        require(i.min == VectorWords{0, 0, 0, 0} && i.max == VectorWords{u(4.f), u(4.f), u(4.f), u(4.f)}, "Triangle interval splats min/max");
        require(q.vector_min(u(0.f), u(-0.f)) == u(-0.f) && q.vector_max(u(-0.f), u(0.f)) == u(0.f),
                "vmin/vmax select the second operand on equality");
    }
    {   MaximumFeature m; m.words[0] = 0x12345678;
        maximum_feature(tri, 0, vec(0, 1, 0), tu3_words::crt_normal_threshold, m, q);
        require(m.count() == 3 && m.tag() == 8, "Face, (projection < 0) == mode: tag 8");
        require(near3(m.words.data() + 4, D3{0, 0, 0}, 0) && near3(m.words.data() + 20, D3{4, 0, 0}, 0) &&
                near3(m.words.data() + 36, D3{0, 0, 4}, 0), "Segment origins p0, p2, p1");
        require(m.words[16] == m.words[19] && near(m.words[16], 4.0, 1e-5), "Length lane splatted");
        const D3 centroid{4.0 / 3, 0, 4.0 / 3};
        for (unsigned i = 0; i < 3; ++i) {
            const auto* s = m.words.data() + 4 + 16 * i;
            const D3 plane{f(s[8]), f(s[9]), f(s[10])}, origin{f(s[0]), f(s[1]), f(s[2])};
            require(std::fabs(dot(plane, plane) - 1) < 1e-5 && dot(plane, sub(centroid, origin)) < 0,
                    "Edge planes are unit and point out of the face");
        }
        maximum_feature(tri, 1, vec(0, 1, 0), tu3_words::crt_normal_threshold, m, q);
        require(m.tag() == 0 && near3(m.words.data() + 8, D3{0, 0, 1}, 1e-6) && near3(m.words.data() + 20, D3{0, 0, 4}, 0),
                "Mismatched mode: p0 -> p1 along -edge2, then p1, tag 0");
    }
    {   MaximumFeature m; m.words[0] = 0x12345678;
        maximum_feature(tri, 0, vec(1, 0, 0), tu3_words::crt_normal_threshold, m, q);
        require(m.count() == 0 && near3(m.words.data() + 136, D3{4, 0, 0}, 0) && m.tag() == 0x12345678,
                "Near-tangent vertex support: p2, tag untouched");
        maximum_feature(tri, 0, vec(0.70710678f, 0, 0.70710678f), tu3_words::crt_normal_threshold, m, q);
        require(m.count() == 1 && near3(m.words.data() + 4, D3{4, 0, 0}, 0) && near3(m.words.data() + 8, D3{-0.70710678, 0, 0.70710678}, 1e-5),
                "Near-tangent edge support: segment p2 -> p1");
    }
    {   std::array<std::uint32_t,16> s{};
        const auto set = [&](unsigned at, const VectorWords& v) { for (unsigned i = 0; i < 4; ++i) s[at + i] = v[i]; };
        set(0, point(1, 0, 0)); set(4, vec(0, 0, 1)); set(12, vec(2, 2, 2, 2));
        VectorWords p = point(5, 3, -1);
        require(closest_point_on_feature_segment(s, p, q) == 1 && p == point(1, 0, 0), "Before origin: region 1");
        p = point(5, 3, 1.5f);
        require(closest_point_on_feature_segment(s, p, q) == 2 && near3(p, D3{1, 0, 1.5}, 0), "Interior: region 2");
        p = point(0, 0, 3);
        require(closest_point_on_feature_segment(s, p, q) == 3 && near3(p, D3{1, 0, 2}, 0), "After end: region 3");
        set(12, vec(2, 2, 9, 2)); p = point(0, 0, 3);
        require(closest_point_on_feature_segment(s, p, q) == 2, "Upper test requires ALL length lanes");
    }
    {   MaximumFeature a, b; FeaturePrism prism;
        a.words[140] = 0; for (unsigned i = 0; i < 4; ++i) a.words[136 + i] = point(1, 2, 3)[i];
        b.words[140] = 0; for (unsigned i = 0; i < 4; ++i) b.words[136 + i] = point(4, 5, 6)[i];
        require(find_feature_intersection_prism(prism, a, b, vec(0, 1, 0), tu3_words::crt_normal_threshold, q) == 1 && prism.count() == 1 &&
                near3(prism.words.data(), D3{1, 2, 3}, 0) && near3(prism.words.data() + 64, D3{4, 5, 6}, 0), "Point/point");
        b.words[140] = 1; b.words[0] = 10;
        const VectorWords seg[4] = {point(0, 0, 0), vec(1, 0, 0), {}, vec(2, 2, 2, 2)};
        for (unsigned k = 0; k < 4; ++k) for (unsigned i = 0; i < 4; ++i) b.words[4 + 4 * k + i] = seg[k][i];
        find_feature_intersection_prism(prism, a, b, vec(0, 1, 0), tu3_words::crt_normal_threshold, q);
        require(near3(prism.words.data() + 64, D3{1, 0, 0}, 0) && near3(prism.words.data(), D3{1, 2, 3}, 0) && b.tag() == 10,
                "Point/segment: closest on B, tag += 2 - region (interior keeps it)");
        b.words[140] = 9;
        rejects([&] { find_feature_intersection_prism(prism, a, b, vec(0, 1, 0), tu3_words::crt_normal_threshold, q); }, "Feature storage beyond eight segments rejected");
    }
    require(pair_separating_direction(sphere(0,0,0,1),sphere(0,0,1,1),q).axis_count==1,"Sphere/sphere 82ACE9C0 recovered single axis");
    GpInstance box; box.words[36] = 4;
    GpInstance cylinder; cylinder.words[36] = 5;
    require(pair_separating_direction(box,box,q).axis_count==16,"Box/box 82ACF448 recovered ordered axes");
    // Type-5 entries are recovered (82ACFE70 / 82ACFEC8): cylinder_gp checks them
    (void)cylinder;
    // Type-5 projection is recovered (GPCylinder::GetInterval 82ADB4B0): cylinder_gp checks it
    QueryOps missing = q; missing.vector_min = nullptr;
    rejects([&] { project_gp(tri, vec(1, 0, 0), true, missing); }, "Incomplete backend rejected");
}

void capsule_callbacks(QueryOps q) {
    GpInstance gp;gp.words[36]=2;put(gp,0,point(1,2,3));put(gp,64,vec(0,1,0));gp.words[28]=u(2);
    const auto single=project_gp(gp,vec(1,1,0),false,q),batch=project_gp(gp,vec(1,1,0),true,q);
    require(single.min==vec(1,1,1,1)&&single.max==vec(5,5,5,5)&&single.min==batch.min&&single.max==batch.max,
            "Capsule single/batch projection uses axial half-length, excludes fatness");
    gp.words[32]=u(99);require(project_gp(gp,vec(0,0,1),false,q).min==vec(3,3,3,3),"Projection does not inflate by capsule radius");
    MaximumFeature out;out.words.fill(0x7fc12345);std::array<std::uint32_t,16> scratch;scratch.fill(0x12345678);
    capsule_maximum_feature_candidate(gp,vec(0,1,0),out,scratch,tu3_words::crt_normal_threshold,q);
    require(out.tag()==0&&out.count()==0&&out.words[136]==u(1)&&out.words[137]==u(4)&&out.words[138]==u(3),"Capsule positive endpoint feature");
    require(scratch==std::array<std::uint32_t,16>{0x12345678,0x12345678,0x12345678,0x12345678,0x12345678,0x12345678,0x12345678,0x12345678,0x12345678,0x12345678,0x12345678,0x12345678,0x12345678,0x12345678,0x12345678,0x12345678},"Point branch leaves segment scratch untouched");
    capsule_maximum_feature_candidate(gp,vec(0,-1,0),out,scratch,tu3_words::crt_normal_threshold,q);
    require(out.count()==0&&out.words[137]==u(0),"Capsule negative endpoint feature");
    capsule_maximum_feature_candidate(gp,vec(1,0,0),out,scratch,tu3_words::crt_normal_threshold,q);
    require(out.count()==1&&out.words[4]==u(1)&&out.words[5]==u(4)&&near(out.words[9],-1,1e-5)&&near(out.words[16],4,1e-5),"Capsule side feature from plus endpoint toward minus endpoint");
    for(unsigned k=0;k<4;++k)require(out.words[12+k]==0x12345678,"Unwritten native segment plane preserved explicitly");
    capsule_maximum_feature_candidate(gp,vec(0,f(0x3d4ccccd),0),out,scratch,tu3_words::crt_normal_threshold,q);
    require(out.count()==0,"Capsule tangent threshold equality chooses point");
    initialize_feature_segment_candidate(scratch,point(1,2,3),point(1,2,3),tu3_words::crt_normal_threshold,q);
    require(scratch[4]==0&&scratch[5]==0&&scratch[6]==0&&scratch[12]==0,"Degenerate segment native zero selection");
}

// --- differential corpus (SK3WQR01) ---
constexpr unsigned input_words = 24, output_words = 102;
struct Rng { std::uint32_t s; std::uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float unit() { return static_cast<float>(next() >> 8) / 16777216.f; } };
void put(std::vector<std::uint8_t>& b, std::uint32_t w) { for (int i = 3; i >= 0; --i) b.push_back(static_cast<std::uint8_t>(w >> (8 * i))); }
std::uint32_t get(const std::vector<std::uint8_t>& b, std::size_t at) {
    return (std::uint32_t(b[at]) << 24) | (std::uint32_t(b[at + 1]) << 16) | (std::uint32_t(b[at + 2]) << 8) | b[at + 3];
}
std::vector<std::uint8_t> read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary); if (!file) throw std::runtime_error("Cannot read " + path);
    return {std::istreambuf_iterator<char>(file), {}};
}
void write_new(const std::string& path, const std::vector<std::uint8_t>& bytes) {
    if (std::filesystem::exists(path)) throw std::runtime_error("Refusing existing output file");
    std::ofstream file(path, std::ios::binary);
    if (!file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) throw std::runtime_error("Write failed");
}
std::vector<std::uint8_t> capsule_corpus(const std::string& asset_path={}){
    std::optional<CollisionAsset> asset;if(!asset_path.empty())asset=load_collision_asset(asset_path);
    const unsigned count=asset?8192u:2048u;
    std::vector<std::uint8_t> out={'S','K','3','C','A','P','0','1'};put(out,count);Rng rng{0xcab5e1};
    const std::array<VectorWords,4> axes{vec(0,1,0),vec(1,0,0),vec(.6f,.8f,0),vec(.48f,.64f,.6f)};
    const auto value=[&](){return u(static_cast<float>(static_cast<int>(rng.next()%1025)-512)/32.f);};
    for(unsigned i=0;i<count;++i){
        GpInstance gp;for(auto& w:gp.words)w=value();gp.words[36]=2;put(gp,64,axes[i%4]);gp.words[28]=u(static_cast<float>(i%17)/8.f);
        VectorWords d{value(),value(),value(),0};if(i%8==0)d=vec(0,0,0);if(i%8==1)d=vec(0,f(0x3d4ccccc),0);if(i%8==2)d=vec(0,f(0x3d4ccccd),0);
        if(asset){
            const auto& triangle=asset->triangles[std::size_t{i}*asset->triangles.size()/count];
            const auto world=build_world_gp_triangle(triangle,tu3_words::crt_normal_threshold,reference_feature_candidate());
            VectorWords centre{};for(unsigned k=0;k<3;++k)centre[k]=u((f(world.vertices[0][k])+f(world.vertices[1][k])+f(world.vertices[2][k]))/3.f);centre[3]=u(1);
            put(gp,0,centre);put(gp,64,world.normal);d=i%2?world.normal:world.edges[0];
        }
        for(auto w:gp.words)put(out,w);
        for(auto w:d)put(out,w);
        for(unsigned j=0;j<144;++j)put(out,0xa0000000u+j);for(unsigned j=0;j<16;++j)put(out,0xb0000000u+j);
        put(out,tu3_words::crt_normal_threshold);
    }return out;
}
std::vector<std::uint8_t> evaluate_capsules(const std::vector<std::uint8_t>& bytes,QueryOps q){
    constexpr std::size_t in_words=213;
    if(bytes.size()<12||!std::equal(bytes.begin(),bytes.begin()+8,"SK3CAP01"))throw std::runtime_error("Bad capsule corpus");
    const auto count=get(bytes,8);if(count>65536||bytes.size()!=12+count*in_words*4)throw std::runtime_error("Bad capsule corpus length");
    std::vector<std::uint8_t> out;
    for(unsigned i=0;i<count;++i){std::size_t at=12+i*in_words*4;const auto next=[&](){const auto w=get(bytes,at);at+=4;return w;};
        GpInstance gp;for(auto& w:gp.words)w=next();VectorWords d;for(auto& w:d)w=next();MaximumFeature feature;for(auto& w:feature.words)w=next();
        std::array<std::uint32_t,16> scratch;for(auto& w:scratch)w=next();const auto threshold=next();
        capsule_maximum_feature_candidate(gp,d,feature,scratch,threshold,q);
        for(auto w:feature.words)put(out,w);for(auto w:scratch)put(out,w);
        for(bool batch:{false,true}){const auto interval=project_gp(gp,d,batch,q);for(auto w:interval.min)put(out,w);for(auto w:interval.max)put(out,w);}
    }return out;
}
std::vector<std::uint8_t> header(std::uint32_t count) {
    std::vector<std::uint8_t> b = {'S','K','3','W','Q','R','0','1'};
    for (unsigned i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>(count >> (8 * i)));
    return b;
}
// Input: vertices[9], edge bytes|has_edges<<24|one_sided<<25, centre[3], radius,
// velocity[3], padding, maximum, bend, epsilon, is_object, triangle fatness, reserved.
// Sphere centres are placed by the integer RNG and basic arithmetic only (no
// libm), so the corpus is identical on every conforming toolchain.
void append_case(std::vector<std::uint8_t>& out, const Triangle& t, Rng& r) {
    for (const auto& p : t.points) { put(out, u(p.x)); put(out, u(p.y)); put(out, u(p.z)); }
    put(out, t.edges[0] | (t.edges[1] << 8) | (t.edges[2] << 16) | (t.has_edges ? 1u << 24 : 0) | (t.one_sided ? 1u << 25 : 0));
    // Barycentric target, extended past edges/corners for 1/3 of cases.
    float w0 = r.unit(), w1 = r.unit(); const float spread = (r.next() % 3 == 0) ? 1.6f : 1.f;
    w0 = (w0 - 0.15f) * spread; w1 = (w1 - 0.15f) * spread;
    const float w2 = 1.f - w0 - w1;
    const Vec3 a = t.points[0], b = t.points[1], c = t.points[2];
    const Vec3 target{a.x * w0 + b.x * w1 + c.x * w2, a.y * w0 + b.y * w1 + c.y * w2, a.z * w0 + b.z * w1 + c.z * w2};
    const Vec3 e1{b.x - a.x, b.y - a.y, b.z - a.z}, e2{c.x - a.x, c.y - a.y, c.z - a.z};
    const Vec3 n{e1.y * e2.z - e1.z * e2.y, e1.z * e2.x - e1.x * e2.z, e1.x * e2.y - e1.y * e2.x};
    const float scale = (r.unit() * 2.f - 0.5f) * (std::fabs(n.x) + std::fabs(n.y) + std::fabs(n.z) > 0
                        ? 1.f / (std::fabs(n.x) + std::fabs(n.y) + std::fabs(n.z)) : 0.f); // L1-normalised offset
    const float radius = 0.05f + r.unit() * 0.6f;
    put(out, u(target.x + n.x * scale)); put(out, u(target.y + n.y * scale)); put(out, u(target.z + n.z * scale));
    put(out, u(radius));
    put(out, u((r.unit() - .5f) * 20)); put(out, u((r.unit() - .5f) * 20)); put(out, u((r.unit() - .5f) * 20));
    put(out, u(r.unit() * 0.1f)); put(out, u(r.unit() * 2));
    put(out, u((r.next() & 1) ? 1.f : r.unit() * 2 - 1)); put(out, u((r.next() & 1) ? r.unit() * 0.1f : 0.f)); put(out, r.next() & 1);
    put(out, u((r.next() % 4 == 0) ? r.unit() * 0.05f : 0.f)); put(out, 0);
}
float arbitrary(Rng& r) {
    switch (r.next() % 3) {
    case 0: return static_cast<float>(static_cast<int>(r.next() % 64) - 32) * 0.25f;
    case 1: return (r.unit() - 0.5f) * 8;
    default: return f((r.next() & 0x807FFFFF) | ((123u + r.next() % 6) << 23));
    }
}
std::vector<std::uint8_t> synthetic_corpus() {
    Rng r{0x5E0A11u}; constexpr std::uint32_t count = 2048; auto out = header(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        Triangle t;
        for (auto& p : t.points) p = {arbitrary(r), arbitrary(r), arbitrary(r)};
        t.has_edges = (r.next() % 8) != 0; t.one_sided = r.next() & 1;
        for (auto& e : t.edges) e = static_cast<std::uint8_t>((r.next() & 0xE0) | (r.next() % 28)); // Rust rejects 28..31
        append_case(out, t, r);
    }
    return out;
}
std::vector<std::uint8_t> asset_corpus(const std::string& path, std::uint32_t count) {
    const auto asset = load_collision_asset(path);
    Rng r{0x0B417u}; auto out = header(count);
    const auto stride = asset.triangles.size() / count;
    for (std::uint32_t i = 0; i < count; ++i) append_case(out, asset.triangles[i * stride + r.next() % stride], r);
    return out;
}

struct Stats { std::uint64_t cases{}, gate{}, prism{}, refined{}, flips{}, fixup_rejected{}, accepted{}, unsupported{}; };
Stats stats;
std::vector<std::uint8_t> evaluate(const std::vector<std::uint8_t>& in, QueryOps q) {
    if (in.size() < 12 || std::memcmp(in.data(), "SK3WQR01", 8) != 0) throw std::runtime_error("Bad world-query corpus header");
    const std::uint32_t count = in[8] | (in[9] << 8) | (in[10] << 16) | (std::uint32_t(in[11]) << 24);
    if (count > 65536 || in.size() != 12 + std::size_t(count) * input_words * 4) throw std::runtime_error("Bad world-query corpus length");
    auto out = header(count);
    stats = {};
    for (std::uint32_t c = 0; c < count; ++c) {
        std::array<std::uint32_t,input_words> w{};
        for (unsigned i = 0; i < input_words; ++i) w[i] = get(in, 12 + (std::size_t(c) * input_words + i) * 4);
        Triangle t;
        for (unsigned i = 0; i < 3; ++i) t.points[i] = {f(w[i * 3]), f(w[i * 3 + 1]), f(w[i * 3 + 2])};
        for (unsigned i = 0; i < 3; ++i) t.edges[i] = static_cast<std::uint8_t>(w[9] >> (8 * i));
        t.has_edges = (w[9] >> 24) & 1; t.one_sided = (w[9] >> 25) & 1;
        std::array<VectorWords,3> p{};
        for (unsigned i = 0; i < 3; ++i) p[i] = {w[i * 3], w[i * 3 + 1], w[i * 3 + 2], 0x3F800000};
        const auto gp = build_gp_triangle(p, decode_unit_edges(t, q.feature), w[22], tu3_words::crt_normal_threshold, q.feature);
        const auto limit = world_separation_limit_candidate({w[14], w[15], w[16], 0}, gp.normal, w[17], w[18], q.feature);
        const FixupSettings s{w[19], w[20], w[21] != 0, tu3_words::initial_face_tolerance, tu3_words::initial_face_tolerance};
        PairQueryRecord record;
        PairQueryResult result;
        ++stats.cases;
        result = world_pair_query_candidate(sphere_gp_instance({w[10], w[11], w[12], 0x3F800000}, w[13], 0, 0),
                                            triangle_gp_instance(gp, 0), limit, s, tu3_words::crt_normal_threshold, record, q);
        const auto& tr = result.trace;
        stats.gate += tr.separation_rejected; stats.refined += tr.refined; stats.flips += tr.refined_flip;
        stats.fixup_rejected += tr.fixup_called && !tr.fixup.accepted; stats.accepted += result.native_return != 0;
        put(out, result.native_return != 0 ? 1u : 0u);
        if (result.native_return == 0) { for (unsigned i = 1; i < output_words - 1; ++i) put(out, 0); }
        else {
            put(out, record.words[4]);
            for (unsigned i = 0; i < 3; ++i) put(out, record.words[8 + i]);
            for (unsigned k = 0; k < 16; ++k) for (unsigned i = 0; i < 6; ++i)
                put(out, k < record.words[4] ? record.words[12 + 8 * k + (i < 3 ? i : i + 1)] : 0u);
        }
        put(out, limit);
    }
    if (out.size() != 12 + std::size_t(count) * output_words * 4) throw std::runtime_error("Internal output size");
    return out;
}

// Original University triangles: spheres placed over interior, edge and
// corner targets. Invariants are checked against the double-precision oracle.
void university(const std::string& path, std::uint32_t count, QueryOps q) {
    const auto asset = load_collision_asset(path);
    Rng r{0x11A1Eu};
    const auto stride = asset.triangles.size() / count;
    std::uint64_t accepted = 0, gate = 0, fixup_rejected = 0, refined = 0, oracle_ok = 0, oracle_checked = 0;
    double worst = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto& t = asset.triangles[i * stride + r.next() % stride];
        std::vector<std::uint8_t> one;
        append_case(one, t, r);
        std::array<std::uint32_t,input_words> w{};
        for (unsigned k = 0; k < input_words; ++k) w[k] = get(one, k * 4);
        const auto gp = build_world_gp_triangle(t, tu3_words::crt_normal_threshold, q.feature);
        PairQueryRecord record;
        const auto res = world_pair_query_candidate(sphere_gp_instance({w[10], w[11], w[12], 0x3F800000}, w[13], 0, 0),
                                                    triangle_gp_instance(gp, 0), u(10.f), settings(1.f, 0.f, false),
                                                    tu3_words::crt_normal_threshold, record, q);
        gate += res.trace.separation_rejected; refined += res.trace.refined;
        fixup_rejected += res.trace.fixup_called && !res.trace.fixup.accepted;
        if (res.native_return == 0) continue;
        ++accepted;
        require(record.words[4] == 1, "Sphere/triangle produces exactly one pair");
        if (res.trace.fixup.trace.bent) continue; // bend reprojection moves B off the closest point by design
        const D3 centre{f(w[10]), f(w[11]), f(w[12])};
        const D3 closest = closest_on_triangle(centre, d3(t.points[0]), d3(t.points[1]), d3(t.points[2]));
        const D3 got{f(record.words[16]), f(record.words[17]), f(record.words[18])};
        const double error = std::sqrt(dot(sub(got, closest), sub(got, closest)));
        const double size = std::sqrt(dot(sub(d3(t.points[1]), d3(t.points[0])), sub(d3(t.points[1]), d3(t.points[0]))));
        ++oracle_checked;
        if (error <= 1e-4 * (1 + size)) ++oracle_ok;
        worst = std::max(worst, error);
    }
    std::cout << "WORLD_QUERY_UNIVERSITY cases=" << count << " accepted=" << accepted << " gate_rejected=" << gate
              << " fixup_rejected=" << fixup_rejected << " refined=" << refined << " oracle_checked=" << oracle_checked
              << " oracle_within_tolerance=" << oracle_ok << " worst_error=" << worst << '\n';
}
} // namespace

int main(int argc, char** argv) {
    try {
        const std::string mode = argc > 1 ? argv[1] : "";
        if(mode=="--export-capsule-corpus"&&argc==3){write_new(argv[2],capsule_corpus());return 0;}
        if(mode=="--export-asset-capsule-corpus"&&argc==4){write_new(argv[3],capsule_corpus(argv[2]));return 0;}
        if((mode=="--evaluate-capsule-corpus"||mode=="--evaluate-capsule-corpus-rust-policy")&&argc==4){write_new(argv[3],evaluate_capsules(read_file(argv[2]),mode=="--evaluate-capsule-corpus"?reference_query_candidate():rust_policy_query_candidate()));return 0;}
        if (mode == "--export-corpus" && argc == 3) { write_new(argv[2], synthetic_corpus()); std::cout << "Exported synthetic world-query corpus\n"; return 0; }
        if (mode == "--export-asset-corpus" && argc == 5) { write_new(argv[3], asset_corpus(argv[2], static_cast<std::uint32_t>(std::stoul(argv[4])))); std::cout << "Exported asset world-query corpus (private)\n"; return 0; }
        if ((mode == "--evaluate-corpus" || mode == "--evaluate-corpus-rust-policy") && argc == 4) {
            write_new(argv[3], evaluate(read_file(argv[2]), mode == "--evaluate-corpus" ? reference_query_candidate() : rust_policy_query_candidate()));
            std::cout << "WORLD_QUERY_PATHS cases=" << stats.cases << " gate_rejected=" << stats.gate << " refined=" << stats.refined
                      << " refined_flip=" << stats.flips << " fixup_rejected=" << stats.fixup_rejected << " accepted=" << stats.accepted << '\n';
            return 0;
        }
        if (mode == "--university" && argc == 4) { university(argv[2], static_cast<std::uint32_t>(std::stoul(argv[3])), reference_query_candidate()); return 0; }
        if (argc != 1) { std::cerr << "Usage: skate3_world_query_tests [--export-corpus NEW | --export-asset-corpus ASSET NEW COUNT |"
                                      " --evaluate-corpus[-rust-policy] IN NEW | --university ASSET COUNT]\n"; return 2; }
        const auto reference = reference_query_candidate(), rust = rust_policy_query_candidate();
        analytic_queries(reference); analytic_queries(rust);
        axes(reference); axes(rust);
        kernels(reference); kernels(rust);
        capsule_gp(reference); capsule_gp(rust);
        cylinder_gp(reference); cylinder_gp(rust);
        native_compare_fixes(reference, rust);
        capsule_callbacks(reference);capsule_callbacks(rust);
        const auto corpus = synthetic_corpus();
        require(evaluate(corpus, reference) == evaluate(corpus, reference), "Evaluation is deterministic");
        std::cout << "PASS " << checks << " world-query checks (synthetic; not Xbox captures)\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
