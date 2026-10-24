#include "feature_debug.hpp"
#include "skate3/render/camera.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <sstream>
#include <stdexcept>

namespace skate3::featureviz {
namespace {
using research::GpTriangle;
using render::LineVertex;
using render::operator+;
using render::operator-;
using render::operator*;

float f(std::uint32_t w) { return std::bit_cast<float>(w); }
std::uint32_t u(float x) { return std::bit_cast<std::uint32_t>(x); }
Vec3 xyz(const research::VectorWords& v) { return {f(v[0]), f(v[1]), f(v[2])}; }
research::VectorWords words(Vec3 v) { return {u(v.x), u(v.y), u(v.z), 0}; }
void line(std::vector<LineVertex>& out, Vec3 a, Vec3 b, std::uint32_t rgba) {
    out.push_back({{a.x, a.y, a.z}, rgba});
    out.push_back({{b.x, b.y, b.z}, rgba});
}
void cross_marker(std::vector<LineVertex>& out, Vec3 p, float s, std::uint32_t rgba) {
    line(out, p - Vec3{s, 0, 0}, p + Vec3{s, 0, 0}, rgba);
    line(out, p - Vec3{0, s, 0}, p + Vec3{0, s, 0}, rgba);
    line(out, p - Vec3{0, 0, s}, p + Vec3{0, 0, s}, rgba);
}
float edge_degrees(std::uint32_t cosine) {
    const float c = f(cosine);
    if (!std::isfinite(c)) return 180.f;
    return std::acos(std::clamp(c, -1.f, 1.f)) * 57.2957795f;
}
// Point of the feature a region names (edge i = corner i -> i+1, vertex i = corner i).
Vec3 region_point(const Triangle& t, research::TriangleRegion r, Vec3 centre) {
    using R = research::TriangleRegion;
    const auto mid = [&](int a, int b) { return (t.points[a] + t.points[b]) * 0.5f; };
    switch (r) {
    case R::edge0: return mid(0, 1);
    case R::edge1: return mid(1, 2);
    case R::edge2: return mid(2, 0);
    case R::vertex0: return t.points[0];
    case R::vertex1: return t.points[1];
    case R::vertex2: return t.points[2];
    default: return centre;
    }
}
} // namespace

Vec3 probe_direction(float tilt, float azimuth) {
    return {std::sin(tilt) * std::cos(azimuth), std::cos(tilt), std::sin(tilt) * std::sin(azimuth)};
}

const char* path_name(research::FixupPath p) {
    static const char* names[16] = {"edgeless_face", "edgeless_projection_accept", "edgeless_backside_reject",
        "edgeless_feature_flag", "face_one_sided", "face_two_sided", "edge_one_sided_convex",
        "edge_one_sided_object_flat", "edge_one_sided_bend_rejected", "edge_one_sided_bend", "edge_two_sided",
        "vertex_one_sided_cosines", "vertex_one_sided_disabled_reject", "vertex_one_sided_disabled_bend",
        "vertex_two_sided_disabled_reject", "vertex_two_sided_cosines"};
    const auto i = static_cast<unsigned>(p);
    return i < 16 ? names[i] : "?";
}
const char* region_name(research::TriangleRegion r) {
    static const char* names[7] = {"face", "edge0", "edge1", "vertex1", "edge2", "vertex0", "vertex2"};
    const auto i = static_cast<unsigned>(r);
    return i < 7 ? names[i] : "?";
}

DebugStats append_feature_lines(std::vector<LineVertex>& out, std::span<const Triangle> triangles,
                                std::span<const GpTriangle> gp, const DebugOptions& o, research::FeatureOps ops) {
    if (triangles.size() != gp.size()) throw std::invalid_argument("Triangle and GP spans differ in size");
    if (!(o.radius >= 0.f)) throw std::invalid_argument("Debug radius must be nonnegative");
    DebugStats s;
    const float r2 = o.radius * o.radius;
    cross_marker(out, o.focus, 0.15f, colour::focus);
    if (o.probe.enabled) line(out, o.focus, o.focus + o.probe.toward * 1.5f, colour::probe);
    for (std::size_t i = 0; i < triangles.size(); ++i) {
        const Triangle& t = triangles[i];
        const Vec3 centre = (t.points[0] + t.points[1] + t.points[2]) * (1.f / 3.f);
        const Vec3 d = centre - o.focus;
        if (render::dot(d, d) > r2) continue;
        const GpTriangle& g = gp[i];
        ++s.triangles;
        const Vec3 n = xyz(g.normal);
        const Vec3 lift = n * 0.01f; // keep lines just above the surface they describe
        if (o.edges) for (int e = 0; e < 3; ++e) {
            const bool convex = g.flags & (research::triangle_flags::edge_convex_0 << e);
            const bool flat = edge_degrees(g.edge_cosines[e]) < o.flat_degrees;
            convex ? ++s.convex_edges : ++s.concave_edges;
            // Shrink toward the centroid so the two triangles sharing an edge stay distinguishable.
            const Vec3 a = t.points[e] + (centre - t.points[e]) * 0.06f + lift;
            const Vec3 b = t.points[(e + 1) % 3] + (centre - t.points[(e + 1) % 3]) * 0.06f + lift;
            line(out, a, b, convex ? (flat ? colour::flat_convex : colour::convex) : (flat ? colour::flat_concave : colour::concave));
        }
        if (o.vertices) for (int v = 0; v < 3; ++v)
            if (g.flags & (research::triangle_flags::vertex_disabled_0 << v)) {
                ++s.disabled_vertices;
                cross_marker(out, t.points[v] + (centre - t.points[v]) * 0.12f + lift, 0.04f, colour::disabled_vertex);
            }
        if (o.normals) line(out, centre + lift, centre + n * o.normal_length, colour::gp_normal);
        if (o.probe.enabled) {
            auto normal = words(o.probe.toward);
            const auto r = research::fix_up_triangle_candidate(g, normal, {}, false, o.probe.fixup, ops);
            ++s.probed;
            ++s.paths[static_cast<unsigned>(r.trace.path)];
            const std::uint32_t c = !r.accepted ? colour::rejected : r.trace.bent ? colour::bent : colour::accepted;
            r.accepted ? (r.trace.bent ? ++s.bent : ++s.accepted) : ++s.rejected;
            const Vec3 base = centre + n * 0.03f;
            line(out, base, base + xyz(normal) * (o.normal_length * 1.4f), c);
            if (r.trace.classified) line(out, base, region_point(t, r.trace.region, centre) + lift, colour::region);
        }
    }
    return s;
}

std::string describe_triangle(const Triangle& t, const GpTriangle& g, const ProbeSettings& probe, research::FeatureOps ops) {
    std::ostringstream o;
    char buffer[160];
    std::snprintf(buffer, sizeof buffer, "FEATURE flags=%03x one_sided=%d use_cosines=%d normal=%.5f,%.5f,%.5f",
                  g.flags, (g.flags & research::triangle_flags::one_sided) ? 1 : 0,
                  (g.flags & research::triangle_flags::use_edge_cosines) ? 1 : 0, f(g.normal[0]), f(g.normal[1]), f(g.normal[2]));
    o << buffer;
    for (int e = 0; e < 3; ++e) {
        std::snprintf(buffer, sizeof buffer, "\n  edge%d corner%d->%d byte=%02x code=%u %s cos=%.7f (%.3f deg) len=%.5f vertex%d=%s",
                      e, e, (e + 1) % 3, t.has_edges ? t.edges[e] : 0, t.has_edges ? (t.edges[e] & 31u) : 0u,
                      (g.flags & (research::triangle_flags::edge_convex_0 << e)) ? "convex " : "concave",
                      f(g.edge_cosines[e]), edge_degrees(g.edge_cosines[e]), f(g.lengths[(2 - e + 3) % 3]), e,
                      (g.flags & (research::triangle_flags::vertex_disabled_0 << e)) ? "disabled" : "enabled");
        o << buffer;
    }
    if (probe.enabled) {
        auto normal = words(probe.toward);
        const auto r = research::fix_up_triangle_candidate(g, normal, {}, false, probe.fixup, ops);
        std::snprintf(buffer, sizeof buffer, "\n  PROBE toward=%.4f,%.4f,%.4f projection=%.6f region=%s path=%s accepted=%d%s",
                      probe.toward.x, probe.toward.y, probe.toward.z, f(r.trace.projection), region_name(r.trace.region),
                      path_name(r.trace.path), r.accepted ? 1 : 0, r.trace.bent ? " bent" : "");
        o << buffer;
        if (r.trace.bent) {
            std::snprintf(buffer, sizeof buffer, " -> %.5f,%.5f,%.5f", f(normal[0]), f(normal[1]), f(normal[2]));
            o << buffer;
        }
    }
    return o.str();
}

} // namespace skate3::featureviz
