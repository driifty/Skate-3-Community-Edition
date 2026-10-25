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

Vec3 clamp_length(Vec3 value, float maximum) {
    const float magnitude = length(value);
    return magnitude > maximum && magnitude > 0.f ? value * (maximum / magnitude) : value;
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
        Vec3 support_point{position.x, position.y - 0.88f, position.z};
        float yaw = asset.heading;
        bool grounded = false;
        bool flick_crouched = false;
        bool push_was_down = false;
        float push_cooldown = 0.f;
        float flick_x_at_crouch = 0.f;
        FlickTrick active_trick = FlickTrick::none;
        float trick_time = 0.f;
        std::uint64_t tick = 0;
        auto previous = std::chrono::steady_clock::now();
        std::cout << "XInput: left stick steer | tap A/X for a push stroke | B brake | RS down then flick up=ollie, up-left=kickflip, up-right=heelflip; scoop sideways then flick up=center=shove-it | Back reset\n"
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
            const bool push_pressed = push && !push_was_down && push_cooldown <= 0.f;
            push_was_down = push;
            push_cooldown = std::max(0.f, push_cooldown - dt);
            if (push_pressed) push_cooldown = 0.38f;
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
                // In regular stance, the stock Flick-It direction is heel-side
                // (left) for a kickflip and toe-side (right) for a heelflip.
                else if (flick_x < -0.30f) active_trick = FlickTrick::kickflip;
                else if (flick_x > 0.30f) active_trick = FlickTrick::heelflip;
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
                support_point = {position.x, position.y - 0.88f, position.z};
                ground_normal = {0.f, 1.f, 0.f};
                active_trick = FlickTrick::none;
                trick_time = 0.f;
                viewer.follow(skater_id);
            }

            // Apply steering and drive in the supporting surface's tangent
            // plane. Project gravity onto that plane so hills accelerate or
            // resist the rider naturally instead of cancelling all vertical
            // movement at the next ray hit.
            yaw -= steer * dt * (1.15f + std::min(length(velocity) * 0.12f, 1.5f));
            Vec3 forward{std::sin(yaw), 0.f, std::cos(yaw)};
            const bool was_grounded = grounded;
            if (grounded) {
                Vec3 tangent_forward = forward - ground_normal * dot(forward, ground_normal);
                tangent_forward = normalize(tangent_forward);
                // A/X are provisional push strokes, not continuous engine
                // force. Require a fresh button press and a short stroke
                // interval to avoid runaway prototype acceleration. This is a
                // stability guard, not a recovered retail cap or push constant.
                if (push_pressed) velocity = velocity + tangent_forward * 1.4f;
                const Vec3 gravity{0.f, -20.f, 0.f};
                velocity = velocity + (gravity - ground_normal * dot(gravity, ground_normal)) * dt;
                velocity = velocity - ground_normal * dot(velocity, ground_normal);
                velocity = velocity * std::exp(-(brake ? 5.f : 0.28f) * dt);
                velocity = clamp_length(velocity, 12.f);
            } else {
                if (brake) velocity = velocity * std::max(0.f, 1.f - 5.f * dt);
                velocity.y -= 20.f * dt;
            }
            if (pop && grounded) {
                velocity = velocity + ground_normal * 7.f;
                grounded = false;
            }
            position = position + velocity * dt;
            if (active_trick != FlickTrick::none) trick_time += dt;

            // Probe the board centre and both wheel contact points. A single
            // centre ray lets the rider sink/tilt through banked collision.
            const auto support_ray = [&](Vec3 offset) -> std::optional<RayHit> {
                const Vec3 origin = position + offset + Vec3{0.f, 5.f, 0.f};
                auto hit = viewer.collision().debug_raycast(origin, {0.f, -1.f, 0.f}, 30.f, false);
                if (hit && hit->normal.y < 0.f) hit->normal = hit->normal * -1.f;
                if (hit && hit->normal.y < 0.15f) return {};
                return hit;
            };
            const Vec3 wheel_offset = forward * 0.34f;
            const std::array<std::optional<RayHit>, 3> supports{
                support_ray({}), support_ray(wheel_offset), support_ray(wheel_offset * -1.f)};
            Vec3 next_support{}, next_normal{};
            unsigned support_count = 0;
            for (const auto& hit : supports) {
                if (!hit) continue;
                next_support = next_support + hit->point;
                next_normal = next_normal + hit->normal;
                ++support_count;
            }
            if (support_count) {
                next_support = next_support * (1.f / static_cast<float>(support_count));
                next_normal = normalize(next_normal);
                if (length(next_normal) < 0.001f) next_normal = {0.f, 1.f, 0.f};
                const float separation = dot(position - next_support, next_normal);
                const float normal_speed = dot(velocity, next_normal);
                const bool touching = separation <= 0.96f && separation >= -0.20f;
                const bool can_land = normal_speed <= 0.f && touching;
                if (!pop && touching && (was_grounded || can_land)) {
                    support_point = next_support;
                    ground_normal = next_normal;
                    position = support_point + ground_normal * 0.88f;
                    if (normal_speed < 0.f) velocity = velocity - ground_normal * normal_speed;
                    velocity = velocity - ground_normal * dot(velocity, ground_normal);
                    grounded = true;
                    if (active_trick != FlickTrick::none && trick_time > 0.18f) active_trick = FlickTrick::none;
                } else grounded = false;
            } else grounded = false;

            TransformSnapshot snapshot;
            snapshot.sim_tick = ++tick;
            BodyTransform skater{};
            skater.stable_id = skater_id;
            if (reset) skater.flags |= body_flags::teleported;
            const Vec3 actor_origin = grounded ? support_point : position - Vec3{0.f, 0.88f, 0.f};
            skater.position[0] = actor_origin.x;
            skater.position[1] = actor_origin.y;
            skater.position[2] = actor_origin.z;
            const float lean = -steer * 0.18f;
            const float tuck = flick_crouched ? 0.28f : (!grounded ? 0.18f : 0.f);
            const auto skater_base = quaternion_from_up_forward(grounded ? ground_normal : Vec3{0.f,1.f,0.f}, forward);
            const auto skater_q = multiply_quaternions(skater_base,
                multiply_quaternions(axis_rotation({0.f, 0.f, 1.f}, lean), axis_rotation({1.f, 0.f, 0.f}, tuck)));
            std::copy(skater_q.begin(), skater_q.end(), skater.rotation);
            if (flick_crouched) skater.position[1] -= 0.12f;
            snapshot.bodies.push_back(skater);

            BodyTransform board{};
            board.stable_id = board_id;
            if (reset) board.flags |= body_flags::teleported;
            const Vec3 board_origin = grounded ? support_point : position - Vec3{0.f, 0.88f, 0.f};
            board.position[0] = board_origin.x;
            board.position[1] = board_origin.y;
            board.position[2] = board_origin.z;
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
            viewer.set_follow_speed(length(velocity));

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

