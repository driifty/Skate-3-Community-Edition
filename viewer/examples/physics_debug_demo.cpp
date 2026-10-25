// Kinematic controller playtest against the original collision mesh.
// This is a controllable prototype, not Skate 3's recovered rigid-body solver.
#include "skate3/viewer/debug_viewer.hpp"
#include "skate3/render/camera.hpp"
#include <windows.h>
#include <Xinput.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <iostream>

#pragma comment(lib, "Xinput9_1_0.lib")

using namespace skate3;
using namespace skate3::render;

namespace {
std::array<float, 4> quaternion_from_up_forward(Vec3 up, Vec3 forward) {
    const Vec3 y = normalize(up);
    const Vec3 x = normalize(cross(y, forward));
    const Vec3 z = cross(x, y);
    const float trace = x.x + y.y + z.z;
    std::array<float, 4> q{};
    if (trace > 0.f) {
        const float s = std::sqrt(trace + 1.f) * 2.f;
        q = {(y.z-z.y)/s, (z.x-x.z)/s, (x.y-y.x)/s, 0.25f*s};
    } else if (x.x > y.y && x.x > z.z) {
        const float s = std::sqrt(1.f + x.x - y.y - z.z) * 2.f;
        q = {0.25f*s, (y.x+x.y)/s, (z.x+x.z)/s, (y.z-z.y)/s};
    } else if (y.y > z.z) {
        const float s = std::sqrt(1.f + y.y - x.x - z.z) * 2.f;
        q = {(y.x+x.y)/s, 0.25f*s, (z.y+y.z)/s, (z.x-x.z)/s};
    } else {
        const float s = std::sqrt(1.f + z.z - x.x - y.y) * 2.f;
        q = {(z.x+x.z)/s, (z.y+y.z)/s, 0.25f*s, (x.y-y.x)/s};
    }
    return q;
}

float deadzone(SHORT v, SHORT dz) {
    const float x = static_cast<float>(v) / 32767.f;
    if (std::abs(x) <= static_cast<float>(dz) / 32767.f) return 0.f;
    const float scaled = (std::abs(x) - static_cast<float>(dz)/32767.f) /
                         (1.f - static_cast<float>(dz)/32767.f);
    return std::copysign(scaled, x);
}

std::array<float, 4> yaw_rotation(float yaw) {
    return {0.f, std::sin(yaw * 0.5f), 0.f, std::cos(yaw * 0.5f)};
}
} // namespace

int main(int argc, char** argv) {
    try {
        viewer::DebugViewerOptions options;
        options.map = argc > 1 ? argv[1] : "private/University.s3collision";
        options.title = "Skate 3 physics playtest [XInput kinematic prototype]";
        for (int i = 2; i < argc; ++i) {
            const std::string arg = argv[i];
            if (i + 1 >= argc) throw std::invalid_argument(arg + " needs a value");
            if (arg == "--frames") options.frames = std::stoull(argv[++i]);
            else if (arg == "--screenshot") options.screenshot = argv[++i];
            else if (arg == "--skater") options.skater_model = argv[++i];
            else if (arg == "--skater-scale") options.skater_scale = std::stof(argv[++i]);
            else throw std::invalid_argument("unknown option " + arg);
        }
        if (options.screenshot && !options.frames) options.frames = 90;

        viewer::DebugViewer viewer(options);
        const CollisionAsset& asset = viewer.collision().asset();
        constexpr std::uint32_t board_id = 1, skater_id = 2;
        viewer.set_body_shape(board_id, {BodyShape::Kind::box, {0.12f, 0.035f, 0.42f}, 0.f, 0.f,
                                         debug_colour::orange, "board proxy"});
        viewer.set_body_shape(skater_id, {BodyShape::Kind::capsule, {}, 0.28f, 0.55f,
                                          debug_colour::cyan, "skater proxy"});
        viewer.follow(skater_id);

        XINPUT_STATE state{};
        bool controller_connected = false;
        Vec3 position = asset.spawn;
        Vec3 velocity{};
        Vec3 ground_normal{0.f, 1.f, 0.f};
        float yaw = asset.heading;
        bool grounded = false;
        bool previous_jump = false;
        std::uint64_t tick = 0;
        auto previous = std::chrono::steady_clock::now();
        std::cout << "XInput controls: left stick steer/push | A jump | X brake | B reset | right stick camera\n"
                     "Prototype movement uses collision ray support and is not the retail solver.\n";

        while (viewer.frame()) {
            const auto now = std::chrono::steady_clock::now();
            const float dt = std::clamp(std::chrono::duration<float>(now - previous).count(), 0.f, 1.f/30.f);
            previous = now;

            XINPUT_STATE current{};
            const bool connected = XInputGetState(0, &current) == ERROR_SUCCESS;
            if (connected != controller_connected) {
                controller_connected = connected;
                std::cout << (connected ? "XInput controller connected\n" : "XInput controller disconnected\n");
            }
            const WORD buttons = connected ? current.Gamepad.wButtons : 0;
            const float steer = connected ? deadzone(current.Gamepad.sThumbLX, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE) : 0.f;
            const float push = connected ? deadzone(current.Gamepad.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE) : 0.f;
            const bool jump = connected && (buttons & XINPUT_GAMEPAD_A);
            const bool brake = connected && (buttons & XINPUT_GAMEPAD_X);
            const bool reset = connected && (buttons & XINPUT_GAMEPAD_B);
            if (connected) {
                auto camera = viewer.camera();
                const float look_x = deadzone(current.Gamepad.sThumbRX, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
                const float look_y = deadzone(current.Gamepad.sThumbRY, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
                camera.rotate(look_x * dt * 2.f, -look_y * dt * 2.f);
                viewer.set_camera(camera);
            }

            if (reset) {
                position = asset.spawn;
                velocity = {};
                yaw = asset.heading;
                grounded = false;
            }

            // A modest prototype controller: throttle acceleration and steering
            // respond to stick deflection. This is intentionally not a retail model.
            yaw -= steer * dt * (1.15f + std::min(length(velocity) * 0.12f, 1.5f));
            Vec3 forward{std::sin(yaw), 0.f, std::cos(yaw)};
            velocity = velocity + forward * (push * 11.f * dt);
            if (brake) velocity = velocity * std::max(0.f, 1.f - 5.f * dt);
            else velocity = velocity * std::max(0.f, 1.f - 0.45f * dt);
            velocity.y -= 20.f * dt;
            if (jump && !previous_jump && grounded) {
                velocity.y = 7.f;
                grounded = false;
            }
            previous_jump = jump;
            position = position + velocity * dt;

            const auto hit = viewer.collision().debug_raycast(position + Vec3{0.f, 5.f, 0.f},
                                                               {0.f, -1.f, 0.f}, 30.f, false);
            if (hit && velocity.y <= 0.f && position.y <= hit->point.y + 0.88f) {
                position.y = hit->point.y + 0.88f;
                ground_normal = normalize(hit->normal);
                velocity.y = 0.f;
                grounded = true;
                // Remove inward normal velocity and damp lateral drift against
                // the supporting face. This is ray-based stabilization only.
                const float vn = dot(velocity, ground_normal);
                if (vn < 0.f) velocity = velocity - ground_normal * vn;
                const Vec3 tangent = velocity - ground_normal * dot(velocity, ground_normal);
                velocity = velocity - tangent * std::min(0.8f * dt, 1.f);
            } else grounded = false;

            TransformSnapshot snapshot;
            snapshot.sim_tick = ++tick;
            BodyTransform skater{};
            skater.stable_id = skater_id;
            skater.position[0] = position.x;
            skater.position[1] = position.y;
            skater.position[2] = position.z;
            const auto skater_q = yaw_rotation(yaw);
            std::copy(skater_q.begin(), skater_q.end(), skater.rotation);
            snapshot.bodies.push_back(skater);

            BodyTransform board{};
            board.stable_id = board_id;
            board.position[0] = position.x;
            board.position[1] = position.y - 0.72f;
            board.position[2] = position.z;
            const auto board_q = quaternion_from_up_forward(grounded ? ground_normal : Vec3{0.f,1.f,0.f}, forward);
            std::copy(board_q.begin(), board_q.end(), board.rotation);
            snapshot.bodies.push_back(board);
            viewer.publish(snapshot);

            char status[192];
            std::snprintf(status, sizeof status, "%s | speed %.1f | %s | A jump X brake B reset",
                          grounded ? "grounded" : "airborne", length(velocity),
                          controller_connected ? "XInput connected" : "XInput disconnected");
            viewer.set_status(status);
        }
        return viewer.validation_messages() == 0 ? 0 : 5;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
}
