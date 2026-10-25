// skate3_physics_debug_demo: template for hooking physics tests into the viewer.
//
// THIS IS NOT PHYSICS. A kinematic "probe" follows a scripted circle around the
// spawn; every host tick it asks the ORIGINAL collision for debug raycasts (the
// inspection query in CollisionWorld, not the retail contact solver) and shows:
//  - a board-sized box placed on the ground hit, aligned to the hit normal,
//  - four corner rays standing in for where wheel probes would go,
//  - hit points, normals and the hit triangle outline.
// Replace the scripted probe with your simulation: step it, publish a
// TransformSnapshot of value copies, add debug draws, then call frame().
//
// Host keys (free for hosts): Space pause/resume, N single step, F follow the board.
#include "skate3/viewer/debug_viewer.hpp"
#include "skate3/render/camera.hpp"
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <exception>
#include <iostream>

using namespace skate3;
using namespace skate3::render;

namespace {
// Quaternion (xyzw) whose basis has `up` as local +Y and faces `forward` projected on the plane.
std::array<float, 4> quaternion_from_up_forward(Vec3 up, Vec3 forward) {
    const Vec3 y = normalize(up);
    const Vec3 x = normalize(cross(y, forward)); // right-handed: x = y × z
    const Vec3 z = cross(x, y);
    const float trace = x.x + y.y + z.z;
    std::array<float, 4> q{};
    if (trace > 0.f) {
        const float s = std::sqrt(trace + 1.f) * 2.f;
        q = {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, 0.25f * s};
    } else if (x.x > y.y && x.x > z.z) {
        const float s = std::sqrt(1.f + x.x - y.y - z.z) * 2.f;
        q = {0.25f * s, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s};
    } else if (y.y > z.z) {
        const float s = std::sqrt(1.f + y.y - x.x - z.z) * 2.f;
        q = {(y.x + x.y) / s, 0.25f * s, (z.y + y.z) / s, (z.x - x.z) / s};
    } else {
        const float s = std::sqrt(1.f + z.z - x.x - y.y) * 2.f;
        q = {(z.x + x.z) / s, (z.y + y.z) / s, 0.25f * s, (x.y - y.x) / s};
    }
    return q;
}
} // namespace

int main(int argc, char** argv) {
    try {
        viewer::DebugViewerOptions options;
        options.map = argc > 1 ? argv[1] : "private/University.skate";
        options.title = "skate3 physics debug demo [DIAGNOSTIC - kinematic probe, NOT physics]";
        for (int i = 2; i + 1 < argc; ++i)
            if (std::string(argv[i]) == "--frames") options.frames = std::stoull(argv[i + 1]);
            else if (std::string(argv[i]) == "--screenshot") options.screenshot = argv[i + 1];
        if (options.screenshot && !options.frames) options.frames = 90;
        viewer::DebugViewer viewer(options);
        const CollisionAsset& asset = viewer.collision().asset();

        constexpr std::uint32_t board_id = 1, probe_id = 2;
        viewer.set_body_shape(board_id, {BodyShape::Kind::box, {0.1f, 0.03f, 0.4f}, 0.f, 0.f, debug_colour::orange, "board"});
        viewer.set_body_shape(probe_id, {BodyShape::Kind::sphere, {}, 0.15f, 0.f, debug_colour::magenta, "probe"});
        viewer.follow(board_id);

        // Host-owned tick. The renderer assumes nothing about simulation cadence;
        // a real test uses the physics owner's tick and time source.
        bool paused = false;
        std::uint64_t tick = 0;
        std::cout << "Host keys: Space pause/resume, N single step, F follow on/off\n";
        while (viewer.frame()) {
            if (viewer.key_pressed(VK_SPACE)) paused = !paused;
            const bool step = !paused || viewer.key_pressed('N');
            if (step) ++tick;

            // --- "simulation" (scripted kinematic probe; replace with physics) ---
            const float angle = static_cast<float>(tick) * 0.01f;
            const Vec3 centre = asset.spawn;
            const Vec3 probe = centre + Vec3{std::cos(angle) * 6.f, 3.f, std::sin(angle) * 6.f};
            const Vec3 heading{-std::sin(angle), 0.f, std::cos(angle)};

            TransformSnapshot snapshot;
            snapshot.sim_tick = tick;
            BodyTransform p{};
            p.stable_id = probe_id;
            p.position[0] = probe.x, p.position[1] = probe.y, p.position[2] = probe.z;
            snapshot.bodies.push_back(p);

            const Vec3 down{0.f, -1.f, 0.f};
            const auto hit = viewer.collision().debug_raycast(probe, down, 50.f); // inspection query
            DebugDraw& draw = viewer.draw();
            draw.line(probe, hit ? hit->point : probe + down * 50.f, hit ? debug_colour::green : debug_colour::red);
            if (hit) {
                draw.point(hit->point, 0.2f, debug_colour::yellow);
                draw.arrow(hit->point, hit->point + hit->normal * 1.f, debug_colour::cyan, DebugDepth::on_top);
                const Triangle& t = asset.triangles[hit->triangle];
                for (int i = 0; i < 3; ++i) draw.line(t.points[i], t.points[(i + 1) % 3], debug_colour::white, DebugDepth::on_top);

                BodyTransform board{};
                board.stable_id = board_id;
                const Vec3 at = hit->point + hit->normal * 0.08f;
                board.position[0] = at.x, board.position[1] = at.y, board.position[2] = at.z;
                const auto q = quaternion_from_up_forward(hit->normal, heading);
                std::copy(q.begin(), q.end(), board.rotation);
                snapshot.bodies.push_back(board);

                // Four corner rays (where wheel probes would be) against the original collision.
                const Basis b = quaternion_to_basis(board.rotation, QuaternionOrder::xyzw);
                for (const float sx : {-0.09f, 0.09f})
                    for (const float sz : {-0.3f, 0.3f}) {
                        const Vec3 origin = at + b[0] * sx + b[2] * sz + b[1] * 0.3f;
                        const auto c = viewer.collision().debug_raycast(origin, b[1] * -1.f, 1.f);
                        draw.line(origin, c ? c->point : origin - b[1] * 1.f, c ? debug_colour::yellow : debug_colour::red);
                        if (c) draw.point(c->point, 0.06f, debug_colour::yellow);
                    }
            }
            viewer.publish(snapshot);

            char status[160];
            std::snprintf(status, sizeof status, "tick %llu%s | ground %s | Space pause, N step, F follow",
                          static_cast<unsigned long long>(tick), paused ? " (paused)" : "",
                          hit ? std::to_string(hit->point.y).c_str() : "none");
            viewer.set_status(status);
        }
        return viewer.validation_messages() == 0 ? 0 : 5;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
}
