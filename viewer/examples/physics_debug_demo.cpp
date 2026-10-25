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
#include <filesystem>
#include <iostream>
#include <numbers>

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

std::array<float, 4> axis_rotation(Vec3 axis, float angle) {
    axis = normalize(axis);
    const float s = std::sin(angle * 0.5f);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(angle * 0.5f)};
}

std::array<float, 4> multiply_quaternions(const std::array<float, 4>& a,
                                           const std::array<float, 4>& b) {
    return {
        a[3]*b[0] + a[0]*b[3] + a[1]*b[2] - a[2]*b[1],
        a[3]*b[1] - a[0]*b[2] + a[1]*b[3] + a[2]*b[0],
        a[3]*b[2] + a[0]*b[1] - a[1]*b[0] + a[2]*b[3],
        a[3]*b[3] - a[0]*b[0] - a[1]*b[1] - a[2]*b[2]
    };
}

enum class FlickTrick { none, ollie, kickflip, heelflip, pop_shove_it };

const char* trick_name(FlickTrick trick) {
    switch (trick) {
    case FlickTrick::ollie: return "OLLIE";
    case FlickTrick::kickflip: return "KICKFLIP";
    case FlickTrick::heelflip: return "HEELFLIP";
    case FlickTrick::pop_shove_it: return "POP SHOVE-IT";
    default: return "RIDE";
    }
}
} // namespace

int main(int argc, char** argv) {
    try {
        viewer::DebugViewerOptions options;
        options.map = argc > 1 ? argv[1] : "private/University.skate";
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
        if (!options.skater_model && options.map.extension() == ".skate") {
            const std::filesystem::path retail_cas = "private/default-cas-retail.s3skater";
            if (std::filesystem::exists(retail_cas)) options.skater_model = retail_cas;
        }
        if (options.screenshot && !options.frames) options.frames = 90;

        viewer::DebugViewer viewer(options);
        const CollisionAsset& asset = viewer.collision().asset();
        constexpr std::uint32_t board_id = 1, skater_id = 2;
        viewer.set_body_shape(board_id, {options.skater_model ? BodyShape::Kind::none : BodyShape::Kind::box, {0.12f, 0.035f, 0.42f}, 0.f, 0.f,
                                         debug_colour::orange, options.skater_model ? "retail board in CAS model" : "board proxy"});
        viewer.set_body_shape(skater_id, {options.skater_model ? BodyShape::Kind::none : BodyShape::Kind::capsule,
                                          {}, 0.28f, 0.55f, debug_colour::cyan,
                                          options.skater_model ? "stock CAS skater" : "skater proxy"});
        viewer.follow(skater_id);

        XINPUT_STATE state{};
        bool controller_connected = false;
        Vec3 position = asset.spawn;
        Vec3 velocity{};
        Vec3 ground_normal{0.f, 1.f, 0.f};
        float yaw = asset.heading;
        bool grounded = false;
        bool flick_crouched = false;
        float flick_x_at_crouch = 0.f;
        FlickTrick active_trick = FlickTrick::none;
        float trick_time = 0.f;
        std::uint64_t tick = 0;
        auto previous = std::chrono::steady_clock::now();
        std::cout << "XInput: left stick steer | A/X push | B brake | RS down then up=ollie, up-right=kickflip, up-left=heelflip; scoop sideways then up=center=shove-it | Back reset\n"
                     "Flick-It board/rider poses are procedural previews; movement is not the retail solver.\n";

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
            const bool push = connected && (buttons & (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_X));
            const bool brake = connected && (buttons & XINPUT_GAMEPAD_B);
            const bool reset = connected && (buttons & XINPUT_GAMEPAD_BACK);
            const float flick_x = connected ? deadzone(current.Gamepad.sThumbRX, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE) : 0.f;
            const float flick_y = connected ? deadzone(current.Gamepad.sThumbRY, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE) : 0.f;
            if (!flick_crouched && flick_y < -0.45f) {
                flick_crouched = true;
                flick_x_at_crouch = flick_x;
            } else if (flick_crouched && flick_y < 0.45f &&
                       std::abs(flick_x) > std::abs(flick_x_at_crouch)) {
                // Track a sideways scoop during the crouch, even when it
                // happens after the initial down input.
                flick_x_at_crouch = flick_x;
            }
            const bool pop = flick_crouched && flick_y > 0.45f;
            if (pop && grounded) {
                if (std::abs(flick_x_at_crouch) > 0.42f && std::abs(flick_x) < 0.30f)
                    active_trick = FlickTrick::pop_shove_it;
                else if (flick_x > 0.30f) active_trick = FlickTrick::kickflip;
                else if (flick_x < -0.30f) active_trick = FlickTrick::heelflip;
                else active_trick = FlickTrick::ollie;
                trick_time = 0.f;
                std::cout << "TRICK " << trick_name(active_trick) << '\n';
            }
            if (pop || !connected) flick_crouched = false;

            if (reset) {
                position = asset.spawn;
                velocity = {};
                yaw = asset.heading;
                grounded = false;
                active_trick = FlickTrick::none;
                trick_time = 0.f;
            }

            // A/X push and a down-then-up right-stick flick pops.
            // The resulting motion remains a simple kinematic placeholder.
            yaw -= steer * dt * (1.15f + std::min(length(velocity) * 0.12f, 1.5f));
            Vec3 forward{std::sin(yaw), 0.f, std::cos(yaw)};
            if (push && grounded) velocity = velocity + forward * (11.f * dt);
            if (brake) velocity = velocity * std::max(0.f, 1.f - 5.f * dt);
            else velocity = velocity * std::max(0.f, 1.f - 0.45f * dt);
            velocity.y -= 20.f * dt;
            if (pop && grounded) {
                velocity.y = 7.f;
                grounded = false;
            }
            position = position + velocity * dt;
            if (active_trick != FlickTrick::none) trick_time += dt;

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
                if (active_trick != FlickTrick::none && trick_time > 0.18f) active_trick = FlickTrick::none;
            } else grounded = false;

            TransformSnapshot snapshot;
            snapshot.sim_tick = ++tick;
            BodyTransform skater{};
            skater.stable_id = skater_id;
            skater.position[0] = position.x;
            skater.position[1] = position.y - (options.skater_model ? 0.88f : 0.f);
            skater.position[2] = position.z;
            const float lean = -steer * 0.18f;
            const float tuck = flick_crouched ? 0.28f : (!grounded ? 0.18f : 0.f);
            const auto skater_q = multiply_quaternions(yaw_rotation(yaw),
                multiply_quaternions(axis_rotation({0.f, 0.f, 1.f}, lean), axis_rotation({1.f, 0.f, 0.f}, tuck)));
            std::copy(skater_q.begin(), skater_q.end(), skater.rotation);
            skater.position[1] -= flick_crouched ? 0.12f : 0.f;
            snapshot.bodies.push_back(skater);

            BodyTransform board{};
            board.stable_id = board_id;
            board.position[0] = position.x;
            board.position[1] = position.y - 0.88f;
            board.position[2] = position.z;
            auto board_q = quaternion_from_up_forward(grounded ? ground_normal : Vec3{0.f,1.f,0.f}, forward);
            if (active_trick != FlickTrick::none && !grounded) {
                const float blend = std::clamp(trick_time / 0.52f, 0.f, 1.f);
                const float spin = 2.f * std::numbers::pi_v<float> * blend;
                std::array<float, 4> trick_q{};
                switch (active_trick) {
                case FlickTrick::kickflip: trick_q = axis_rotation({0.f, 0.f, 1.f}, spin); break;
                case FlickTrick::heelflip: trick_q = axis_rotation({0.f, 0.f, 1.f}, -spin); break;
                case FlickTrick::pop_shove_it: trick_q = axis_rotation({0.f, 1.f, 0.f}, spin); break;
                case FlickTrick::ollie: trick_q = axis_rotation({1.f, 0.f, 0.f}, 0.25f * std::sin(std::numbers::pi_v<float> * blend)); break;
                default: break;
                }
                board_q = multiply_quaternions(board_q, trick_q);
            }
            std::copy(board_q.begin(), board_q.end(), board.rotation);
            snapshot.bodies.push_back(board);
            viewer.publish(snapshot);

            char status[192];
            std::snprintf(status, sizeof status, "%s | %s | speed %.1f | %s",
                          grounded ? "grounded" : "airborne", trick_name(active_trick), length(velocity),
                          controller_connected ? "XInput connected" : "XInput disconnected");
            viewer.set_status(status);
        }
        return viewer.validation_messages() == 0 ? 0 : 5;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
}
