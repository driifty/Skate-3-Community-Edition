// Triangle feature-selection candidate tests. Analytic oracles below are
// independent of the Rust reference; the optional corpus commands feed the
// separate offline Rust differential (tools/compare_feature_reference).
#include "skate3/triangle_feature.hpp"
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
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
bool near(std::uint32_t a, float b, float tolerance) { return std::fabs(f(a) - b) <= tolerance; }
bool near3(const VectorWords& a, float x, float y, float z, float t) { return near(a[0], x, t) && near(a[1], y, t) && near(a[2], z, t); }
bool same3(const VectorWords& a, const VectorWords& b) { return a[0] == b[0] && a[1] == b[1] && a[2] == b[2]; }

Triangle authored(std::array<Vec3,3> p, std::array<std::uint8_t,3> edges, bool has_edges, bool one_sided) {
    Triangle t; t.points = p; t.edges = edges; t.has_edges = has_edges; t.one_sided = one_sided; return t;
}
// p0=(0,0,0) p1=(2,0,0) p2=(0,0,2): authored-order normal (p1-p0)x(p2-p0) = -Y.
Triangle right_triangle(std::array<std::uint8_t,3> edges, bool one_sided = true) {
    return authored({Vec3{0,0,0}, Vec3{2,0,0}, Vec3{0,0,2}}, edges, true, one_sided);
}
FixupSettings settings(float bend = 1.f, float epsilon = 0.f, bool object = false) {
    return {u(bend), u(epsilon), object, tu3_words::initial_face_tolerance, tu3_words::initial_face_tolerance};
}
float expected_cosine(unsigned exponent) { return 1.f - f(0x411DE9E7) / static_cast<float>(8u << exponent); }

void edge_decode(FeatureOps ops) {
    const auto none = decode_unit_edges(authored({}, {}, false, false), ops);
    require(none.flags == 0x1E3 && none.cosines == std::array<std::uint32_t,3>{0xBF800000, 0xBF800000, 0xBF800000},
            "Edgeless unit keeps constructor flags/cosines, including dirty bit 2");
    require(decode_unit_edges(authored({}, {}, false, true), ops).flags == 0x1E3,
            "Edgeless unit does not read mesh sidedness");
    // byte0: convex, code 5; byte1: vertex-disable, code 3; byte2: both + bit 7 (ignored), code 2.
    const auto d = decode_unit_edges(authored({}, {0x25, 0x43, 0xE2}, true, true), ops);
    require(d.flags == (0x103u | 0x10u | 0x20u | 0x80u | 0x400u | 0x800u), "Edge byte bits map to native flags");
    require(decode_unit_edges(authored({}, {0x25, 0x43, 0xE2}, true, false), ops).flags == (0x103u | 0x20u | 0x80u | 0x400u | 0x800u),
            "Mesh one-sided flag is copied only with edge data");
    require(d.cosines[0] == u(expected_cosine(5)) && d.cosines[1] == u(expected_cosine(3)) && d.cosines[2] == u(expected_cosine(2)),
            "Cosine is 1 - pi^2/(8<<code), fdivs then fsubs");
    // pi^2/8 is an exact exponent shift: 0x411DE9E7 - (3<<23).
    require(decode_unit_edges(authored({}, {0, 0, 0}, true, false), ops).cosines[0] == u(1.f - f(0x3F9DE9E7)),
            "Code 0 divides by exactly eight");
    const auto high = decode_unit_edges(authored({}, {28, 29, 31}, true, false), ops);
    require(high.cosines[0] == u(1.f + f(0x411DE9E7) / 2147483648.f), "Code 28 uses the negative signed shift");
    require(high.cosines[1] == 0xFF800000 && high.cosines[2] == 0xFF800000, "Codes 29..31 divide by zero: -infinity, no clamp");
}

void gp_build(FeatureOps ops, bool exact) {
    GpBuildTrace trace;
    const auto t = build_world_gp_triangle(right_triangle({0x22, 0x22, 0x22}), tu3_words::crt_normal_threshold, ops, &trace);
    require(trace.normalized && f(trace.normal_squared) == 16.f, "Normal squared length is Dot3 of the raw cross product");
    require(trace.raw_normal[0] == 0 || trace.raw_normal[0] == 0x80000000, "Raw normal X is a signed zero");
    require(f(trace.raw_normal[1]) == -4.f, "Raw normal is (p1-p0)x(p2-p0), authored order");
    const float t1 = exact ? 0.f : 2e-4f, t2 = exact ? 0.f : 1e-3f;
    require(near3(t.normal, 0, -1, 0, t1), "Normal normalized with one rsqrte refinement");
    require(near3(t.edges[0], 0, 0, 1, t1) && near3(t.edges[2], -1, 0, 0, t1), "Edges are p2-p0 and p0-p1, unit length");
    require(near3(t.edges[1], 0.70710678f, 0, -0.70710678f, t1 + 1e-7f), "Edge1 is p1-p2, unit length");
    require(near(t.lengths[0], 2, t2) && near(t.lengths[1], 2.8284271f, t2) && near(t.lengths[2], 2, t2), "Lengths from two refined reciprocals");
    require(t.lengths[3] == t.lengths[0], "Length W lane repeats len0 (vperm mask 822FB890)");
    require(t.flags == (0x103u & ~2u) + 0x10u + 0xE0u && t.fatness == 0, "GP copies flags without the dirty bit; world fatness 0");
    // W lanes do not leak into XYZ anywhere in the construction.
    std::array<VectorWords,3> p = {point(0,0,0), point(2,0,0), point(0,0,2)};
    auto q = p; q[0][3] = u(7.f); q[1][3] = u(-3.f); q[2][3] = u(1e30f);
    const auto edges = decode_unit_edges(right_triangle({0x22, 0x22, 0x22}), ops);
    const auto a = build_gp_triangle(p, edges, 0, tu3_words::crt_normal_threshold, ops);
    const auto b = build_gp_triangle(q, edges, 0, tu3_words::crt_normal_threshold, ops);
    require(same3(a.normal, b.normal) && same3(a.edges[0], b.edges[0]) && same3(a.edges[1], b.edges[1]) &&
            same3(a.edges[2], b.edges[2]) && a.lengths == b.lengths, "Vertex W lanes never influence XYZ results");
    // Threshold is strict and uses the supplied live word.
    GpBuildTrace degenerate;
    build_world_gp_triangle(authored({Vec3{0,0,0}, Vec3{1,0,0}, Vec3{2,0,0}}, {}, false, false), tu3_words::crt_normal_threshold, ops, &degenerate);
    require(!degenerate.normalized, "Collinear triangle keeps its raw (zero) normal");
    GpBuildTrace boundary;
    const auto tiny = build_world_gp_triangle(right_triangle({}), u(16.f), ops, &boundary);
    require(!boundary.normalized && f(tiny.normal[1]) == -4.f, "Squared length equal to the threshold is NOT normalized");
    rejects([&] { build_gp_triangle(p, {0x101, {}}, 0, 0, ops); }, "Cached-normal path is rejected, not guessed");
}

void classification(FeatureOps ops) {
    const auto t = build_world_gp_triangle(right_triangle({}), tu3_words::crt_normal_threshold, ops);
    const auto dir = [&](float x, float z) { const float l = std::sqrt(x * x + z * z); return vec(x / l, 0, z / l); };
    // Outward directions in the triangle plane (independent geometry).
    require(classify_triangle_direction(t, dir(0, -1), ops) == TriangleRegion::edge0, "Edge0 is corner 0 -> 1");
    require(classify_triangle_direction(t, dir(1, 1), ops) == TriangleRegion::edge1, "Edge1 is corner 1 -> 2");
    require(classify_triangle_direction(t, dir(-1, 0), ops) == TriangleRegion::edge2, "Edge2 is corner 2 -> 0");
    require(classify_triangle_direction(t, dir(-1, -1), ops) == TriangleRegion::vertex0, "Vertex0 is corner 0");
    require(classify_triangle_direction(t, dir(0.8f, -0.6f), ops) == TriangleRegion::vertex1, "Vertex1 is corner 1");
    require(classify_triangle_direction(t, dir(-0.6f, 0.8f), ops) == TriangleRegion::vertex2, "Vertex2 is corner 2");
    require(classify_triangle_direction(t, vec(0, 0, 0), ops) == TriangleRegion::face, "Zero direction falls through to face");
}

// Normal tilted from `axis` by `degrees` toward the in-plane `out` direction.
VectorWords tilt(VectorWords axis, VectorWords out, float degrees) {
    const float r = degrees * 3.14159265f / 180.f, c = std::cos(r), s = std::sin(r);
    return vec(f(axis[0]) * c + f(out[0]) * s, f(axis[1]) * c + f(out[1]) * s, f(axis[2]) * c + f(out[2]) * s);
}

void fixup(FeatureOps ops) {
    const auto down = vec(0, -1, 0), up = vec(0, 1, 0), out0 = vec(0, 0, -1);
    const auto none = std::span<ContactPairWords>{};
    {   // Face region.
        const auto one = build_world_gp_triangle(right_triangle({}), tu3_words::crt_normal_threshold, ops);
        const auto two = build_world_gp_triangle(right_triangle({}, false), tu3_words::crt_normal_threshold, ops);
        auto n = down;
        auto r = fix_up_triangle_candidate(one, n, none, false, settings(), ops);
        require(r.accepted && r.trace.path == FixupPath::face_one_sided && !r.trace.classified, "One-sided front face accepted");
        r = fix_up_triangle_candidate(one, n, none, true, settings(), ops);
        require(!r.accepted, "Reverse flips the tested side: one-sided backside rejected");
        n = up;
        require(!fix_up_triangle_candidate(one, n, none, false, settings(), ops).accepted, "One-sided backside rejected");
        require(fix_up_triangle_candidate(two, n, none, false, settings(), ops).trace.path == FixupPath::face_two_sided,
                "Two-sided triangle accepts either face");
    }
    // Code 2: cosine 1 - pi^2/32 = 0.69157 (~46.2 degrees).
    const float c2 = expected_cosine(2);
    {   // Two-sided edge: convex uses +projection, non-convex uses -projection.
        const auto convex = build_world_gp_triangle(right_triangle({0x22, 0x02, 0x02}, false), tu3_words::crt_normal_threshold, ops);
        const auto concave = build_world_gp_triangle(right_triangle({0x02, 0x02, 0x02}, false), tu3_words::crt_normal_threshold, ops);
        auto n = tilt(down, out0, 40);
        auto r = fix_up_triangle_candidate(convex, n, none, false, settings(), ops);
        require(r.trace.region == TriangleRegion::edge0 && r.trace.path == FixupPath::edge_two_sided && r.accepted,
                "Convex edge accepts a normal inside its cone");
        require(std::fabs(f(r.trace.projection) - std::cos(40 * 3.14159265f / 180)) < 1e-5f, "Projection is Dot3(toward, n)");
        n = tilt(down, out0, 50);
        require(!fix_up_triangle_candidate(convex, n, none, false, settings(), ops).accepted, "Convex edge rejects outside its cone");
        n = tilt(down, out0, 40);
        require(!fix_up_triangle_candidate(concave, n, none, false, settings(), ops).accepted, "Concave two-sided edge needs -projection");
        n = tilt(up, out0, 40);
        require(fix_up_triangle_candidate(concave, n, none, false, settings(), ops).accepted, "Concave edge accepts the reflected side");
        (void)c2;
    }
    {   // One-sided convex edge with convexity epsilon (scalar fadds).
        const auto t = build_world_gp_triangle(right_triangle({0x22, 0x02, 0x02}), tu3_words::crt_normal_threshold, ops);
        auto n = tilt(down, out0, 50);
        require(!fix_up_triangle_candidate(t, n, none, false, settings(), ops).accepted, "One-sided convex edge: no epsilon rejects");
        auto r = fix_up_triangle_candidate(t, n, none, false, settings(1, 0.1f), ops);
        require(r.accepted && r.trace.path == FixupPath::edge_one_sided_convex, "Epsilon is added to projection");
    }
    {   // One-sided concave edge bend (cosine <= bend threshold): projection > sqrt(1-c^2).
        const auto t = build_world_gp_triangle(right_triangle({0x02, 0x02, 0x02}), tu3_words::crt_normal_threshold, ops);
        const float sine = std::sqrt(1 - c2 * c2); // ~0.722: tilt below ~43.8 degrees passes
        std::array<ContactPairWords,2> pairs = {{{point(0.5f, 3, 0.25f), point(0.5f, 0, 0.25f)},
                                                 {point(1, -2, 0.5f), point(0.75f, 0, 0.5f)}}};
        auto n = tilt(down, out0, 40);
        auto r = fix_up_triangle_candidate(t, n, pairs, false, settings(1), ops);
        require(f(r.trace.projection) > sine && r.accepted && r.trace.path == FixupPath::edge_one_sided_bend && r.trace.bent,
                "Concave one-sided edge bends to the face normal");
        require(near3(n, 0, -1, 0, 2e-4f), "Bent normal is the triangle normal (reverse=false)");
        // A' = B + n*dot(A-B,n): A keeps B's in-plane coordinates.
        require(near3(pairs[0].a, 0.5f, 3, 0.25f, 1e-3f) && near3(pairs[1].a, 0.75f, -2, 0.5f, 1e-3f), "Reprojection moves A onto B's normal line");
        require(f(pairs[0].b[0]) == 0.5f && f(pairs[1].b[0]) == 0.75f, "B is unchanged when reverse is false");
        auto m = tilt(down, out0, 40);
        require(!fix_up_triangle_candidate(t, m, none, false, settings(0.5f), ops).accepted, "Cosine above bend threshold rejects");
        auto k = tilt(down, out0, 45);
        require(!fix_up_triangle_candidate(t, k, none, false, settings(1), ops).accepted, "Projection below sqrt(1-c^2) rejects");
        // Reverse: the B side moves and the normal is negated.
        std::array<ContactPairWords,1> rp = {{{point(0.5f, 0, 0.25f), point(0.25f, 5, 0.75f)}}};
        auto rn = tilt(up, vec(0, 0, 1), 40); // toward = -rn
        r = fix_up_triangle_candidate(t, rn, rp, true, settings(1), ops);
        require(r.accepted && near3(rn, 0, 1, 0, 2e-4f) && near3(rp[0].b, 0.5f, 5, 0.25f, 1e-3f) && f(rp[0].a[1]) == 0.f,
                "Reverse bend negates the normal and rewrites B");
        // is_object treats a near-flat (cosine ~ 1) concave edge as convex.
        const auto flat = build_world_gp_triangle(right_triangle({20, 20, 20}), tu3_words::crt_normal_threshold, ops);
        auto o = tilt(down, out0, 1);
        require(fix_up_triangle_candidate(flat, o, none, false, settings(1, 0, true), ops).trace.path == FixupPath::edge_one_sided_object_flat,
                "is_object near-flat concave edge uses the convex epsilon test");
    }
    {   // Vertices.
        const auto out_v0 = vec(-0.70710678f, 0, -0.70710678f);
        const auto all_convex = build_world_gp_triangle(right_triangle({0x22, 0x22, 0x22}), tu3_words::crt_normal_threshold, ops);
        auto n = tilt(down, out_v0, 30);
        auto r = fix_up_triangle_candidate(all_convex, n, none, false, settings(), ops);
        require(r.trace.region == TriangleRegion::vertex0 && r.trace.path == FixupPath::vertex_one_sided_cosines && r.accepted,
                "Convex vertex inside both edge cones accepted");
        n = tilt(down, out_v0, 80);
        require(!fix_up_triangle_candidate(all_convex, n, none, false, settings(), ops).accepted, "Vertex outside the edge cones rejected");
        // Disabled vertex 0 (byte 0 bit 6), edge2 convex, edge0 concave -> TU3 bend recovery.
        const auto disabled = build_world_gp_triangle(right_triangle({0x42, 0x02, 0x22}), tu3_words::crt_normal_threshold, ops);
        n = tilt(down, out_v0, 30);
        r = fix_up_triangle_candidate(disabled, n, none, false, settings(), ops);
        require(r.accepted && r.trace.path == FixupPath::vertex_one_sided_disabled_bend, "Disabled vertex with one convex edge bends");
        // Bend direction is toward with its component along the convex edge (edge2 = p2->p0, GP edges[0]) removed.
        const auto along = all_convex.edges[0];
        const float d = f(r.trace.toward[0]) * f(along[0]) + f(r.trace.toward[1]) * f(along[1]) + f(r.trace.toward[2]) * f(along[2]);
        float x = f(r.trace.toward[0]) - d * f(along[0]), y = f(r.trace.toward[1]) - d * f(along[1]), z = f(r.trace.toward[2]) - d * f(along[2]);
        const float l = std::sqrt(x * x + y * y + z * z); x /= l; y /= l; z /= l;
        require(near3(r.trace.bend_direction, x, y, z, 5e-4f) && same3(n, r.trace.bend_direction), "Disabled-vertex bend direction");
        const auto both = build_world_gp_triangle(right_triangle({0x62, 0x02, 0x22}), tu3_words::crt_normal_threshold, ops);
        n = tilt(down, out_v0, 30);
        require(!fix_up_triangle_candidate(both, n, none, false, settings(), ops).accepted, "Disabled vertex between two convex edges rejected");
        n = tilt(down, out_v0, 30);
        require(fix_up_triangle_candidate(both, n, none, false, settings(1, 0, true), ops).trace.path == FixupPath::vertex_one_sided_cosines,
                "is_object ignores disabled vertices on one-sided triangles");
        const auto two = build_world_gp_triangle(right_triangle({0x62, 0x22, 0x22}, false), tu3_words::crt_normal_threshold, ops);
        n = tilt(down, out_v0, 30);
        require(fix_up_triangle_candidate(two, n, none, false, settings(1, 0, true), ops).trace.path == FixupPath::vertex_two_sided_disabled_reject,
                "Two-sided disabled vertex rejects even for objects");
    }
    {   // Edgeless (no 0x100) GP flags: synthetic, world triangles always carry 0x100.
        auto t = build_world_gp_triangle(right_triangle({}), tu3_words::crt_normal_threshold, ops);
        t.flags = 0x10 | 0x20;
        auto s = settings(); s.edgeless_face_tolerance = u(0.5f);
        auto n = tilt(down, out0, 40);
        auto r = fix_up_triangle_candidate(t, n, none, false, s, ops);
        require(r.trace.path == FixupPath::edgeless_projection_accept && r.native_return == 1, "Edgeless tolerance is a separate setting");
        s.edgeless_face_tolerance = tu3_words::initial_face_tolerance;
        r = fix_up_triangle_candidate(t, n, none, false, s, ops);
        require(r.trace.path == FixupPath::edgeless_feature_flag && r.native_return == 0x20 && r.accepted, "Native return is the raw flag mask");
    }
    {   // Native unordered polarity on scalar compares.
        const auto t = build_world_gp_triangle(right_triangle({0x22, 0x02, 0x02}), tu3_words::crt_normal_threshold, ops);
        auto n = tilt(down, out0, 40);
        auto s = settings(); s.convexity_epsilon = 0x7FC00000;
        require(fix_up_triangle_candidate(t, n, none, false, s, ops).accepted, "fcmpu/bge: NaN sum ACCEPTS (differs from Rust >=)");
        auto c = build_world_gp_triangle(right_triangle({0x02, 0x02, 0x02}), tu3_words::crt_normal_threshold, ops);
        c.edge_cosines[0] = 0x7FC00000;
        require(!fix_up_triangle_candidate(c, n, none, false, settings(), ops).accepted, "fcmpu/ble: NaN cosine REJECTS");
    }
    std::array<ContactPairWords,17> many{};
    auto t = build_world_gp_triangle(right_triangle({}), tu3_words::crt_normal_threshold, ops);
    auto n = down;
    rejects([&] { fix_up_triangle_candidate(t, n, many, false, settings(), ops); }, "More than 16 pairs rejected");
    FeatureOps missing = ops; missing.reciprocal_estimate = nullptr;
    rejects([&] { fix_up_triangle_candidate(t, n, {}, false, settings(), missing); }, "Incomplete backend rejected");
}

void separation(FeatureOps ops) {
    const auto n = vec(0, 1, 0);
    require(f(world_separation_limit_candidate(vec(0, -60, 0), n, u(0.25f), u(5), ops)) == 1.25f, "Approach * 1/60 plus padding");
    require(f(world_separation_limit_candidate(vec(0, -600, 0), n, u(0.25f), u(5), ops)) == 5.25f, "Limited by maximum separating distance");
    require(f(world_separation_limit_candidate(vec(0, 60, 0), n, u(0.25f), u(5), ops)) == 0.25f, "Separating motion contributes zero");
    require(f(world_separation_limit_candidate(vec(0, 0, 0), n, u(0.f), u(5), ops)) == 0.f, "Rest gives zero limit");
}

// --- differential corpus (SK3FTR01) ---
constexpr unsigned input_words = 47, output_words = 48;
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
// Input: v0..v2 xyz[9], edge bytes|has_edges<<24|one_sided<<25 [1], normal xyz[3], reverse[1],
// bend/epsilon/is_object[3], pair count[1], pairs a.xyz b.xyz x4 [24], velocity xyz[3], padding, maximum [2].
void append_case(std::vector<std::uint8_t>& out, const Triangle& t, Rng& r) {
    for (auto p : t.points) { put(out, u(p.x)); put(out, u(p.y)); put(out, u(p.z)); }
    put(out, t.edges[0] | (t.edges[1] << 8) | (t.edges[2] << 16) | (t.has_edges ? 1u << 24 : 0) | (t.one_sided ? 1u << 25 : 0));
    // Normal: mix of the authored face normal and in-plane edge/vertex directions.
    const Vec3 a{t.points[1].x - t.points[0].x, t.points[1].y - t.points[0].y, t.points[1].z - t.points[0].z};
    const Vec3 b{t.points[2].x - t.points[0].x, t.points[2].y - t.points[0].y, t.points[2].z - t.points[0].z};
    Vec3 n{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    const float nl = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    if (nl > 0) { n.x /= nl; n.y /= nl; n.z /= nl; }
    const unsigned corner = r.next() % 3;
    const auto& c = t.points[corner]; const auto& d = t.points[(corner + 1) % 3]; const auto& e = t.points[(corner + 2) % 3];
    const bool at_vertex = r.next() & 1;
    const Vec3 centre{(c.x + d.x + e.x) / 3, (c.y + d.y + e.y) / 3, (c.z + d.z + e.z) / 3};
    // Vertex cases aim from the centroid at a corner; edge cases use the in-plane
    // perpendicular of edge c->d pointing away from the opposite corner e.
    Vec3 o{c.x - centre.x, c.y - centre.y, c.z - centre.z};
    if (!at_vertex) {
        const Vec3 g{d.x - c.x, d.y - c.y, d.z - c.z};
        o = {n.y * g.z - n.z * g.y, n.z * g.x - n.x * g.z, n.x * g.y - n.y * g.x};
        if (o.x * (e.x - c.x) + o.y * (e.y - c.y) + o.z * (e.z - c.z) > 0) o = {-o.x, -o.y, -o.z};
    }
    const float dn = o.x * n.x + o.y * n.y + o.z * n.z; o = {o.x - dn * n.x, o.y - dn * n.y, o.z - dn * n.z};
    const float ol = std::sqrt(o.x * o.x + o.y * o.y + o.z * o.z); if (ol > 0) { o.x /= ol; o.y /= ol; o.z /= ol; }
    const unsigned spread = r.next() & 3; // small tilts reach bends/cones; some full-sphere cases
    const float angle = r.unit() * 3.14159265f * (spread == 0 ? 1.f : spread == 1 ? 0.5f : 0.25f), side = (r.next() & 1) ? 1.f : -1.f;
    const float cs = std::cos(angle) * side, sn = std::sin(angle);
    put(out, u(n.x * cs + o.x * sn)); put(out, u(n.y * cs + o.y * sn)); put(out, u(n.z * cs + o.z * sn));
    put(out, r.next() & 1);
    put(out, u((r.next() & 1) ? 1.f : r.unit() * 2 - 1)); put(out, u((r.next() & 1) ? r.unit() * 0.1f : 0.f)); put(out, r.next() & 1);
    const unsigned pairs = r.next() % 5; put(out, pairs);
    for (unsigned i = 0; i < 4; ++i) for (unsigned k = 0; k < 6; ++k) {
        const auto& base = t.points[(i + k) % 3];
        const float v = (k % 3 == 0 ? base.x : k % 3 == 1 ? base.y : base.z) + (r.unit() - 0.5f) * 4;
        put(out, i < pairs ? u(v) : 0);
    }
    put(out, u((r.unit() - .5f) * 40)); put(out, u((r.unit() - .5f) * 40)); put(out, u((r.unit() - .5f) * 40));
    put(out, u(r.unit())); put(out, u(r.unit() * 2));
}
std::vector<std::uint8_t> header(std::uint32_t count) {
    std::vector<std::uint8_t> b = {'S','K','3','F','T','R','0','1'};
    for (unsigned i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>(count >> (8 * i)));
    return b;
}
float arbitrary(Rng& r) { // dyadic, cancellation-prone and arbitrary-mantissa coordinates
    switch (r.next() % 3) {
    case 0: return static_cast<float>(static_cast<int>(r.next() % 64) - 32) * 0.25f;
    case 1: return (r.unit() - 0.5f) * 8;
    default: return f((r.next() & 0x807FFFFF) | ((119u + r.next() % 16) << 23));
    }
}
std::vector<std::uint8_t> synthetic_corpus() {
    Rng r{0x7E1A11u}; constexpr std::uint32_t count = 2048; auto out = header(count);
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
    Rng r{0xA55E7u}; auto out = header(count);
    const auto stride = asset.triangles.size() / count;
    for (std::uint32_t i = 0; i < count; ++i) append_case(out, asset.triangles[i * stride + r.next() % stride], r);
    return out;
}
std::array<std::uint64_t,16> path_counts{};
std::uint64_t accepted_count{}, classified_count{};
std::vector<std::uint8_t> evaluate(const std::vector<std::uint8_t>& in, FeatureOps ops) {
    if (in.size() < 12 || std::memcmp(in.data(), "SK3FTR01", 8) != 0) throw std::runtime_error("Bad feature corpus header");
    const std::uint32_t count = in[8] | (in[9] << 8) | (in[10] << 16) | (std::uint32_t(in[11]) << 24);
    if (count > 65536 || in.size() != 12 + std::size_t(count) * input_words * 4) throw std::runtime_error("Bad feature corpus length");
    auto out = header(count);
    for (std::uint32_t c = 0; c < count; ++c) {
        std::array<std::uint32_t,input_words> w{};
        for (unsigned i = 0; i < input_words; ++i) w[i] = get(in, 12 + (std::size_t(c) * input_words + i) * 4);
        Triangle t;
        for (unsigned i = 0; i < 3; ++i) t.points[i] = {f(w[i * 3]), f(w[i * 3 + 1]), f(w[i * 3 + 2])};
        for (unsigned i = 0; i < 3; ++i) t.edges[i] = static_cast<std::uint8_t>(w[9] >> (8 * i));
        t.has_edges = (w[9] >> 24) & 1; t.one_sided = (w[9] >> 25) & 1;
        const auto volume = decode_unit_edges(t, ops);
        const auto gp = build_world_gp_triangle(t, tu3_words::crt_normal_threshold, ops);
        VectorWords normal = {w[10], w[11], w[12], 0};
        const FixupSettings s{w[14], w[15], w[16] != 0, tu3_words::initial_face_tolerance, tu3_words::initial_face_tolerance};
        std::array<ContactPairWords,4> pairs{};
        for (unsigned i = 0; i < 4; ++i) {
            pairs[i].a = {w[18 + i * 6], w[19 + i * 6], w[20 + i * 6], 0x3F800000};
            pairs[i].b = {w[21 + i * 6], w[22 + i * 6], w[23 + i * 6], 0x3F800000};
        }
        const auto result = fix_up_triangle_candidate(gp, normal, std::span(pairs).first(std::min<std::uint32_t>(w[17], 4)), w[13] != 0, s, ops);
        ++path_counts[static_cast<unsigned>(result.trace.path)]; accepted_count += result.accepted; classified_count += result.trace.classified;
        put(out, volume.flags & ~2u);
        for (auto x : volume.cosines) put(out, x);
        for (unsigned i = 0; i < 3; ++i) put(out, gp.normal[i]);
        for (const auto& e : gp.edges) for (unsigned i = 0; i < 3; ++i) put(out, e[i]);
        for (unsigned i = 0; i < 3; ++i) put(out, gp.lengths[i]);
        put(out, result.accepted ? 1 : 0);
        for (unsigned i = 0; i < 3; ++i) put(out, normal[i]);
        for (const auto& p : pairs) { for (unsigned i = 0; i < 3; ++i) put(out, p.a[i]); for (unsigned i = 0; i < 3; ++i) put(out, p.b[i]); }
        put(out, world_separation_limit_candidate({w[41], w[42], w[43], 0}, gp.normal, w[44], w[45], ops));
        // Word 46 (input) is reserved; keep layout explicit.
    }
    if (out.size() != 12 + std::size_t(count) * output_words * 4) throw std::runtime_error("Internal output size");
    return out;
}

void survey(const std::string& path, FeatureOps ops) {
    const auto asset = load_collision_asset(path);
    WorldFeatureSurvey s;
    const auto gp = build_world_gp_triangles(asset.triangles, tu3_words::crt_normal_threshold, ops, &s);
    require(gp.size() == asset.triangles.size(), "Every decoded world triangle gets a GP triangle");
    std::cout << "FEATURE_SURVEY triangles=" << s.triangles << " edge_bytes=" << s.with_edge_bytes << " edgeless=" << s.edgeless
              << " one_sided=" << s.one_sided << " convex_edges=" << s.convex_edges << " disabled_vertices=" << s.disabled_vertices
              << " codes_28_31=" << s.exponent_codes_28_to_31 << " unnormalized=" << s.unnormalized_normals
              << " nonfinite=" << s.nonfinite_words << "\nFEATURE_CODES";
    for (unsigned i = 0; i < 32; ++i) if (s.exponent_histogram[i]) std::cout << ' ' << i << ':' << s.exponent_histogram[i];
    std::cout << '\n';
}
} // namespace

int main(int argc, char** argv) {
    try {
        const std::string mode = argc > 1 ? argv[1] : "";
        if (mode == "--export-corpus" && argc == 3) { write_new(argv[2], synthetic_corpus()); std::cout << "Exported synthetic feature corpus\n"; return 0; }
        if (mode == "--export-asset-corpus" && argc == 5) { write_new(argv[3], asset_corpus(argv[2], static_cast<std::uint32_t>(std::stoul(argv[4])))); std::cout << "Exported asset feature corpus (private)\n"; return 0; }
        if (mode == "--evaluate-corpus" && argc == 4) { write_new(argv[3], evaluate(read_file(argv[2]), reference_feature_candidate())); return 0; }
        if (mode == "--evaluate-corpus-rust-policy" && argc == 4) { write_new(argv[3], evaluate(read_file(argv[2]), rust_policy_feature_candidate())); return 0; }
        if (mode == "--path-stats" && argc == 3) {
            const auto bytes = evaluate(read_file(argv[2]), reference_feature_candidate());
            static const char* names[16] = {"edgeless_face","edgeless_projection_accept","edgeless_backside_reject","edgeless_feature_flag",
                "face_one_sided","face_two_sided","edge_one_sided_convex","edge_one_sided_object_flat","edge_one_sided_bend_rejected",
                "edge_one_sided_bend","edge_two_sided","vertex_one_sided_cosines","vertex_one_sided_disabled_reject",
                "vertex_one_sided_disabled_bend","vertex_two_sided_disabled_reject","vertex_two_sided_cosines"};
            std::cout << "FIXUP_PATHS cases=" << (bytes.size() - 12) / (output_words * 4) << " accepted=" << accepted_count << " classified=" << classified_count << '\n';
            for (unsigned i = 0; i < 16; ++i) std::cout << "  " << names[i] << '=' << path_counts[i] << '\n';
            return 0;
        }
        if (mode == "--survey" && argc == 3) { survey(argv[2], reference_feature_candidate()); return 0; }
        if (argc != 1) { std::cerr << "Usage: skate3_feature_tests [--export-corpus NEW | --export-asset-corpus ASSET NEW COUNT |"
                                      " --evaluate-corpus[-rust-policy] IN NEW | --survey ASSET]\n"; return 2; }
        const auto reference = reference_feature_candidate(), rust = rust_policy_feature_candidate();
        edge_decode(reference); edge_decode(rust);
        gp_build(reference, false); gp_build(rust, true);
        classification(reference); classification(rust);
        fixup(reference); fixup(rust);
        separation(reference); separation(rust);
        const auto corpus = synthetic_corpus();
        require(evaluate(corpus, reference) == evaluate(corpus, reference), "Evaluation is deterministic");
        std::cout << "PASS " << checks << " triangle-feature checks (synthetic; not Xbox captures)\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL after " << checks << " checks: " << error.what() << '\n';
        return 1;
    }
}
