// skate3_feature_preview: headless CPU preview of the feature-viewer geometry
// (original collision triangles + feature/probe lines) written to PNG. Uses the
// renderer's public camera math and PNG writer; no GPU, window or Vulkan device.
// Diagnostic only: flat headlight shading, no materials, no parity claim.
#include "feature_debug.hpp"
#include "skate3/collision.hpp"
#include "skate3/render/camera.hpp"
#include "skate3/render/png_writer.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

using namespace skate3;
using namespace skate3::render;

namespace {
constexpr float degrees = 3.14159265f / 180.f;
std::vector<float> floats(const std::string& text) {
    std::vector<float> out; std::stringstream ss(text);
    for (std::string part; std::getline(ss, part, ',');) out.push_back(std::stof(part));
    return out;
}
struct Target {
    int width, height;
    std::vector<std::uint8_t> rgba;
    std::vector<float> depth; // reverse-Z: larger is nearer, 0 = cleared/far
    Target(int w, int h) : width(w), height(h), rgba(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u), depth(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0.f) {
        for (std::size_t i = 0; i < rgba.size(); i += 4) { rgba[i] = 19; rgba[i + 1] = 20; rgba[i + 2] = 24; rgba[i + 3] = 255; }
    }
    void put(int x, int y, float z, std::uint32_t c, float bias) {
        if (x < 0 || y < 0 || x >= width || y >= height) return;
        const auto i = static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
        if (z + bias < depth[i]) return;
        depth[i] = std::max(depth[i], z);
        for (unsigned k = 0; k < 4; ++k) rgba[i * 4 + k] = static_cast<std::uint8_t>(c >> (8 * k));
    }
};
struct Projected { float x, y, z; bool ok; };
Projected project(const Mat4& vp, Vec3 p, int w, int h) {
    const auto c = transform(vp, {p.x, p.y, p.z, 1.f});
    if (c[3] <= 1e-4f) return {0, 0, 0, false};
    return {(c[0] / c[3] * 0.5f + 0.5f) * static_cast<float>(w), (c[1] / c[3] * 0.5f + 0.5f) * static_cast<float>(h), c[2] / c[3], true};
}
void triangle(Target& t, const Projected (&p)[3], std::uint32_t c) {
    const float minx = std::floor(std::min({p[0].x, p[1].x, p[2].x})), maxx = std::ceil(std::max({p[0].x, p[1].x, p[2].x}));
    const float miny = std::floor(std::min({p[0].y, p[1].y, p[2].y})), maxy = std::ceil(std::max({p[0].y, p[1].y, p[2].y}));
    const float area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y);
    if (std::fabs(area) < 1e-6f) return;
    const int x0 = std::max(0, static_cast<int>(minx)), x1 = std::min(t.width - 1, static_cast<int>(maxx));
    const int y0 = std::max(0, static_cast<int>(miny)), y1 = std::min(t.height - 1, static_cast<int>(maxy));
    for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
        const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
        const float w0 = ((p[1].x - px) * (p[2].y - py) - (p[2].x - px) * (p[1].y - py)) / area;
        const float w1 = ((p[2].x - px) * (p[0].y - py) - (p[0].x - px) * (p[2].y - py)) / area;
        const float w2 = 1.f - w0 - w1;
        if (w0 < 0 || w1 < 0 || w2 < 0) continue;
        t.put(x, y, w0 * p[0].z + w1 * p[1].z + w2 * p[2].z, c, 0.f);
    }
}
void line(Target& t, Projected a, Projected b, std::uint32_t c) {
    const int steps = static_cast<int>(std::max(std::fabs(b.x - a.x), std::fabs(b.y - a.y))) + 1;
    if (steps > 20000) return;
    for (int i = 0; i <= steps; ++i) {
        const float s = static_cast<float>(i) / static_cast<float>(steps);
        const float x = a.x + (b.x - a.x) * s, y = a.y + (b.y - a.y) * s, z = a.z + (b.z - a.z) * s;
        for (int dx = 0; dx < 2; ++dx) for (int dy = 0; dy < 2; ++dy) // 2px lines for legibility
            t.put(static_cast<int>(x) + dx, static_cast<int>(y) + dy, z, c, z * 0.02f);
    }
}
} // namespace

int main(int argc, char** argv) {
    try {
        std::string path = "private/University.s3collision", out = "feature-preview.png";
        std::optional<Vec3> focus;
        std::optional<std::array<float, 5>> camera_override;
        std::optional<std::array<float, 2>> focus_xz;
        float radius = 8.f, distance = 7.f, height = 4.f, view_heading = 0.f;
        bool have_heading = false;
        featureviz::ProbeSettings probe;
        probe.fixup = {std::bit_cast<std::uint32_t>(-1.f), 0, false,
                       research::tu3_words::initial_face_tolerance, research::tu3_words::initial_face_tolerance};
        int width = 1280, height_px = 720;
        for (int i = 1; i < argc; ++i) {
            const std::string a = argv[i];
            auto next = [&]() -> std::string { if (i + 1 >= argc) throw std::invalid_argument(a + " needs a value"); return argv[++i]; };
            if (a == "--focus") { const auto v = floats(next()); focus = Vec3{v.at(0), v.at(1), v.at(2)}; }
            else if (a == "--focus-xz") { const auto v = floats(next()); focus_xz = std::array<float, 2>{v.at(0), v.at(1)}; }
            else if (a == "--radius") radius = std::stof(next());
            else if (a == "--probe") { const auto v = floats(next()); probe.enabled = true; probe.toward = featureviz::probe_direction(v.at(0) * degrees, v.at(1) * degrees); }
            else if (a == "--bend") probe.fixup.edge_cos_bend_normal_threshold = std::bit_cast<std::uint32_t>(std::stof(next()));
            else if (a == "--epsilon") probe.fixup.convexity_epsilon = std::bit_cast<std::uint32_t>(std::stof(next()));
            else if (a == "--object") probe.fixup.is_object = true;
            else if (a == "--view") { const auto v = floats(next()); distance = v.at(0); height = v.at(1); view_heading = v.at(2) * degrees; have_heading = true; }
            else if (a == "--camera") { const auto v = floats(next()); camera_override = std::array<float, 5>{v.at(0), v.at(1), v.at(2), v.at(3), v.at(4)}; }
            else if (a == "--size") { const auto v = floats(next()); width = static_cast<int>(v.at(0)); height_px = static_cast<int>(v.at(1)); }
            else if (a == "--out") out = next();
            else if (!a.empty() && a[0] != '-') path = a;
            else throw std::invalid_argument("unknown option " + a + " (see tools/feature_viewer/README.md)");
        }
        const CollisionWorld world(load_collision_asset(path));
        const auto& asset = world.asset();
        if (focus_xz) { // diagnostic raycast only: places the focus on the surface below
            const Vec3 origin{(*focus_xz)[0], asset.spawn.y + 40.f, (*focus_xz)[1]};
            const auto hit = world.debug_raycast(origin, {0.f, -1.f, 0.f}, 200.f, false);
            if (!hit) throw std::runtime_error("--focus-xz found no surface below");
            focus = hit->point;
        }
        const auto ops = research::reference_feature_candidate();
        const auto gp = research::build_world_gp_triangles(asset.triangles, research::tu3_words::crt_normal_threshold, ops);
        featureviz::DebugOptions debug;
        debug.focus = focus.value_or(asset.spawn);
        debug.radius = radius;
        debug.probe = probe;
        std::vector<LineVertex> lines;
        const auto stats = featureviz::append_feature_lines(lines, asset.triangles, gp, debug, ops);

        FreeFlyCamera camera;
        if (camera_override) {
            const auto& c = *camera_override;
            camera.position = {c[0], c[1], c[2]}; camera.yaw = c[3]; camera.pitch = c[4];
        } else {
            const Vec3 forward = heading_forward(have_heading ? view_heading : asset.heading);
            camera.position = debug.focus - forward * distance + Vec3{0.f, height, 0.f};
            camera.look_at(debug.focus);
        }
        const Mat4 vp = camera.view_projection(static_cast<float>(width) / static_cast<float>(height_px));
        Target target(width, height_px);
        const float cull = std::max(60.f, radius * 4.f);
        for (const auto& t : asset.triangles) {
            const Vec3 centre = (t.points[0] + t.points[1] + t.points[2]) * (1.f / 3.f);
            if (length(centre - camera.position) > cull) continue;
            const Projected p[3] = {project(vp, t.points[0], width, height_px), project(vp, t.points[1], width, height_px), project(vp, t.points[2], width, height_px)};
            if (!p[0].ok || !p[1].ok || !p[2].ok) continue;
            const Vec3 n = normalize(cross(t.points[1] - t.points[0], t.points[2] - t.points[0]));
            const float light = 0.25f + 0.55f * std::fabs(dot(n, normalize(camera.position - centre)));
            const auto g = static_cast<std::uint32_t>(std::clamp(light * 255.f, 0.f, 255.f));
            triangle(target, p, 0xff000000u | (g << 16) | (g << 8) | g);
        }
        for (std::size_t i = 0; i + 1 < lines.size(); i += 2) {
            const Vec3 a{lines[i].position[0], lines[i].position[1], lines[i].position[2]};
            const Vec3 b{lines[i + 1].position[0], lines[i + 1].position[1], lines[i + 1].position[2]};
            const auto pa = project(vp, a, width, height_px), pb = project(vp, b, width, height_px);
            if (pa.ok && pb.ok) line(target, pa, pb, lines[i].rgba);
        }
        write_png_rgba(out, target.rgba, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height_px));
        std::printf("PREVIEW %s focus=%.3f,%.3f,%.3f radius=%.1f triangles=%u convex=%u concave=%u disabled=%u",
                    out.c_str(), debug.focus.x, debug.focus.y, debug.focus.z, radius, stats.triangles, stats.convex_edges,
                    stats.concave_edges, stats.disabled_vertices);
        if (probe.enabled) std::printf(" probe=%.3f,%.3f,%.3f accepted=%u bent=%u rejected=%u", probe.toward.x, probe.toward.y,
                                       probe.toward.z, stats.accepted, stats.bent, stats.rejected);
        std::printf("\n");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
}
