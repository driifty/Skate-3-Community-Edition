#include "skate3/render/gizmos.hpp"
#include "skate3/render/camera.hpp"

namespace skate3::render {
namespace {
constexpr std::uint32_t red = 0xff3030ffu, green = 0xff30ff30u, blue = 0xffff5030u;
constexpr std::uint32_t yellow = 0xff00e0ffu, white = 0xffffffffu, grey = 0xff909090u;

void line(std::vector<LineVertex>& out, Vec3 a, Vec3 b, std::uint32_t rgba) {
    out.push_back({{a.x, a.y, a.z}, rgba});
    out.push_back({{b.x, b.y, b.z}, rgba});
}
} // namespace

void append_axes(std::vector<LineVertex>& out, Vec3 o, float length) {
    line(out, o, o + Vec3{length, 0.f, 0.f}, red);
    line(out, o, o + Vec3{0.f, length, 0.f}, green);
    line(out, o, o + Vec3{0.f, 0.f, length}, blue);
}

void append_spawn_marker(std::vector<LineVertex>& out, Vec3 spawn, float heading, float size) {
    line(out, spawn, spawn + Vec3{0.f, size * 4.f, 0.f}, white);
    append_axes(out, spawn, size);
    const Vec3 f = heading_forward(heading);
    const Vec3 side = cross(f, {0.f, 1.f, 0.f});
    const Vec3 lift{0.f, size * 0.05f, 0.f};
    const Vec3 tip = spawn + lift + f * (size * 2.f);
    line(out, spawn + lift, tip, yellow);
    line(out, tip, tip - f * (size * 0.5f) + side * (size * 0.3f), yellow);
    line(out, tip, tip - f * (size * 0.5f) - side * (size * 0.3f), yellow);
}

void append_bounds(std::vector<LineVertex>& out, const Bounds& b) {
    if (b.empty) return;
    const Vec3 lo = b.minimum, hi = b.maximum;
    const Vec3 c[8] = {{lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, lo.y, hi.z}, {lo.x, lo.y, hi.z},
                       {lo.x, hi.y, lo.z}, {hi.x, hi.y, lo.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}};
    for (int i = 0; i < 4; ++i) {
        line(out, c[i], c[(i + 1) % 4], grey);
        line(out, c[i + 4], c[(i + 1) % 4 + 4], grey);
        line(out, c[i], c[i + 4], grey);
    }
}

} // namespace skate3::render
