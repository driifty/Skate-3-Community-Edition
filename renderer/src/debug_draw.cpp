#include "skate3/render/debug_draw.hpp"
#include "skate3/render/camera.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace skate3::render {
namespace {
constexpr float tau = 6.28318531f;

// Any unit vector perpendicular to n.
Vec3 perpendicular(Vec3 n) {
    const Vec3 helper = std::fabs(n.y) < 0.9f ? Vec3{0.f, 1.f, 0.f} : Vec3{1.f, 0.f, 0.f};
    return normalize(cross(n, helper));
}
} // namespace

void DebugDraw::line(Vec3 a, Vec3 b, std::uint32_t rgba, DebugDepth depth) {
    auto& out = depth == DebugDepth::on_top ? on_top_ : tested_;
    out.push_back({{a.x, a.y, a.z}, rgba});
    out.push_back({{b.x, b.y, b.z}, rgba});
}

void DebugDraw::arrow(Vec3 from, Vec3 to, std::uint32_t rgba, DebugDepth depth) {
    line(from, to, rgba, depth);
    const Vec3 d = to - from;
    const float len = length(d);
    if (len <= 0.f) return;
    const Vec3 f = d * (1.f / len), side = perpendicular(f), up = cross(side, f);
    const float head = std::min(len * 0.25f, 0.5f);
    for (const Vec3 s : {side, side * -1.f, up, up * -1.f}) line(to, to - f * head + s * (head * 0.4f), rgba, depth);
}

void DebugDraw::point(Vec3 p, float size, std::uint32_t rgba, DebugDepth depth) {
    const float h = size * 0.5f;
    line(p - Vec3{h, 0.f, 0.f}, p + Vec3{h, 0.f, 0.f}, rgba, depth);
    line(p - Vec3{0.f, h, 0.f}, p + Vec3{0.f, h, 0.f}, rgba, depth);
    line(p - Vec3{0.f, 0.f, h}, p + Vec3{0.f, 0.f, h}, rgba, depth);
}

void DebugDraw::circle(Vec3 centre, Vec3 normal, float radius, std::uint32_t rgba, DebugDepth depth, int segments) {
    segments = std::max(segments, 3);
    const Vec3 n = normalize(normal), u = perpendicular(n), v = cross(n, u);
    Vec3 previous = centre + u * radius;
    for (int i = 1; i <= segments; ++i) {
        const float t = tau * static_cast<float>(i) / static_cast<float>(segments);
        const Vec3 p = centre + u * (radius * std::cos(t)) + v * (radius * std::sin(t));
        line(previous, p, rgba, depth);
        previous = p;
    }
}

void DebugDraw::sphere(Vec3 centre, float radius, std::uint32_t rgba, DebugDepth depth, int segments) {
    circle(centre, {1.f, 0.f, 0.f}, radius, rgba, depth, segments);
    circle(centre, {0.f, 1.f, 0.f}, radius, rgba, depth, segments);
    circle(centre, {0.f, 0.f, 1.f}, radius, rgba, depth, segments);
}

void DebugDraw::box(Vec3 c, Vec3 h, const Basis& b, std::uint32_t rgba, DebugDepth depth) {
    Vec3 corner[8];
    for (int i = 0; i < 8; ++i) {
        const float sx = (i & 1) ? 1.f : -1.f, sy = (i & 2) ? 1.f : -1.f, sz = (i & 4) ? 1.f : -1.f;
        corner[i] = c + b[0] * (sx * h.x) + b[1] * (sy * h.y) + b[2] * (sz * h.z);
    }
    for (int i = 0; i < 8; ++i)
        for (int bit : {1, 2, 4})
            if (!(i & bit)) line(corner[i], corner[i | bit], rgba, depth);
}

void DebugDraw::capsule(Vec3 a, Vec3 b, float r, std::uint32_t rgba, DebugDepth depth, int segments) {
    const Vec3 axis = b - a;
    const float len = length(axis);
    const Vec3 n = len > 0.f ? axis * (1.f / len) : Vec3{0.f, 1.f, 0.f};
    const Vec3 u = perpendicular(n), v = cross(n, u);
    circle(a, n, r, rgba, depth, segments);
    circle(b, n, r, rgba, depth, segments);
    for (const Vec3 s : {u, u * -1.f, v, v * -1.f}) line(a + s * r, b + s * r, rgba, depth);
    // Hemisphere arcs in two planes.
    const int half = std::max(segments / 2, 2);
    for (const Vec3 s : {u, v})
        for (const auto& [end, dir] : {std::pair{a, n * -1.f}, std::pair{b, n}}) {
            Vec3 previous = end + s * r;
            for (int i = 1; i <= half; ++i) {
                const float t = 3.14159265f * static_cast<float>(i) / static_cast<float>(half);
                const Vec3 p = end + s * (r * std::cos(t)) + dir * (r * std::sin(t));
                line(previous, p, rgba, depth);
                previous = p;
            }
        }
}

void DebugDraw::axes(Vec3 o, const Basis& b, float len, DebugDepth depth) {
    line(o, o + b[0] * len, debug_colour::red, depth);
    line(o, o + b[1] * len, debug_colour::green, depth);
    line(o, o + b[2] * len, debug_colour::blue, depth);
}

void DebugDraw::clear() {
    tested_.clear();
    on_top_.clear();
}

} // namespace skate3::render
