// SPDX-License-Identifier: GPL-3.0-only
// ==== online ==== (HOST) The other players' boards roll their wheels (user, 2026-12-09: "other clients wheels dont roll in online").
// A remote board is the retail board bundle drawn as an extra actor: seven rigid bodies (0..3 the wheels, 4 / 5 the trucks, 6 the
// deck: DebugViewer's rigid board order), every one given the board's one matrix (online_play::to_puppet's SKATEBOARD_ROOT), so the
// wheels never turned. The wire carries no wheel angle (online/frames.hpp: the root, the pose, the board's speed), so each wheel is
// turned here about its own axle by how far the board moved along its length since the last drawn frame: rolling, angle += d / r.
// The axes come from the bundle itself (each body's bounds): the length is the axis the wheels are spread along most, up the one from
// the wheels to the deck, the axle the third (up x forward, so a forward roll turns the bottom of the wheel backwards).
#pragma once

#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace board_wheel_spin {

using Mat4 = std::array<float, 16>; // column-major, translation in [12..14]
using Vec3 = std::array<float, 3>;

struct Rig {
    bool valid = false;
    std::array<std::size_t, 4> wheel{0, 1, 2, 3}; // the wheels' pose slots
    std::array<Vec3, 4> centre{}; // the wheels' centres, model space
    Vec3 axle{}, forward{};       // unit, model space
    float radius = 0.f;           // model units
};

// From the bundle's bounds per pose slot (min x y z, max x y z: DebugViewer::extra_actor_body_bounds), the four wheels' slots and the
// deck's (a rigid board: bodies 0..3 and 6; a skinned one: its Right_WheelFront .. Left_WheelBack and Skateboard_Root joints,
// slots_of). Not valid for anything that is not a board with four wheel-sized parts.
inline Rig make(const std::vector<std::array<float, 6>>& bounds, std::array<std::size_t, 4> wheels = {0, 1, 2, 3}, std::size_t deck_slot = 6) {
    Rig rig;
    rig.wheel = wheels;
    if (deck_slot >= bounds.size()) return rig;
    for (const auto w : wheels) if (w >= bounds.size()) return rig;
    const auto centre_of = [](const std::array<float, 6>& b) { return Vec3{(b[0] + b[3]) * .5f, (b[1] + b[4]) * .5f, (b[2] + b[5]) * .5f}; };
    for (std::size_t w = 0; w < 4; ++w) {
        if (bounds[wheels[w]][3] < bounds[wheels[w]][0]) return rig; // a part with no vertices
        rig.centre[w] = centre_of(bounds[wheels[w]]);
    }
    // the length: the axis the wheel centres spread along most
    int length = 0;
    float spread_best = -1.f;
    for (int k = 0; k < 3; ++k) {
        float lo = 1e30f, hi = -1e30f;
        for (const auto& c : rig.centre) { lo = std::min(lo, c[static_cast<std::size_t>(k)]); hi = std::max(hi, c[static_cast<std::size_t>(k)]); }
        if (hi - lo > spread_best) { spread_best = hi - lo; length = k; }
    }
    // up: of the two others, the one the deck sits furthest above the wheels along
    if (bounds[deck_slot][3] < bounds[deck_slot][0]) return rig;
    const Vec3 deck = centre_of(bounds[deck_slot]);
    Vec3 mean{};
    for (const auto& c : rig.centre) for (std::size_t k = 0; k < 3; ++k) mean[k] += c[k] * .25f;
    int up = -1;
    float lift = 0.f;
    for (int k = 0; k < 3; ++k) {
        if (k == length) continue;
        const float d = deck[static_cast<std::size_t>(k)] - mean[static_cast<std::size_t>(k)];
        if (up < 0 || std::abs(d) > std::abs(lift)) { up = k; lift = d; }
    }
    if (up < 0 || std::abs(lift) < 1e-4f || spread_best <= 0.f) return rig;
    Vec3 u{}, f{};
    u[static_cast<std::size_t>(up)] = lift > 0.f ? 1.f : -1.f;
    f[static_cast<std::size_t>(length)] = 1.f;
    rig.forward = f;
    rig.axle = {u[1] * f[2] - u[2] * f[1], u[2] * f[0] - u[0] * f[2], u[0] * f[1] - u[1] * f[0]}; // up x forward
    // the radius: half the wheel's extent along up and the length (its round sides), averaged over the four
    float r = 0.f;
    for (const auto w : wheels)
        r += ((bounds[w][3 + static_cast<std::size_t>(up)] - bounds[w][static_cast<std::size_t>(up)]) +
              (bounds[w][3 + static_cast<std::size_t>(length)] - bounds[w][static_cast<std::size_t>(length)])) * .25f * .25f;
    rig.radius = r;
    rig.valid = r > 1e-4f;
    return rig;
}

// The wheels' and the deck's slots from the bundle's joint names (DebugViewer::extra_actor_joint_names): a rigid board's
// "body0".."body6" (0..3, 6), else the retail board joints by name, any case (research/BOARD_RENDER_ASSETS.md). False when absent.
inline bool slots_of(const std::vector<std::string>& names, std::array<std::size_t, 4>& wheels, std::size_t& deck_slot) {
    const auto lower = [](std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
    if (!names.empty() && lower(names.front()).rfind("body", 0) == 0) { wheels = {0, 1, 2, 3}; deck_slot = 6; return names.size() >= 7; }
    const std::array<const char*, 5> want{"right_wheelfront", "left_wheelfront", "right_wheelback", "left_wheelback", "skateboard_root"};
    std::array<std::size_t, 5> found{};
    for (std::size_t k = 0; k < want.size(); ++k) {
        found[k] = names.size();
        for (std::size_t i = 0; i < names.size(); ++i) if (lower(names[i]) == want[k]) { found[k] = i; break; }
        if (found[k] == names.size()) return false;
    }
    wheels = {found[0], found[1], found[2], found[3]};
    deck_slot = found[4];
    return true;
}

struct State {
    float angle = 0.f;
    bool has_previous = false;
    Vec3 previous{};
};

inline Mat4 multiply(const Mat4& a, const Mat4& b) {
    Mat4 out{};
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) {
            float s = 0.f;
            for (int k = 0; k < 4; ++k) s += a[static_cast<std::size_t>(k * 4 + r)] * b[static_cast<std::size_t>(c * 4 + k)];
            out[static_cast<std::size_t>(c * 4 + r)] = s;
        }
    return out;
}

// translate(c) * rotate(axis, angle) * translate(-c), column-major
inline Mat4 turn_about(const Vec3& c, const Vec3& a, float angle) {
    const float s = std::sin(angle), co = std::cos(angle), t = 1.f - co;
    const float x = a[0], y = a[1], z = a[2];
    Mat4 m{t * x * x + co,     t * x * y + s * z, t * x * z - s * y, 0.f,
           t * x * y - s * z, t * y * y + co,     t * y * z + s * x, 0.f,
           t * x * z + s * y, t * y * z - s * x, t * z * z + co,     0.f,
           0.f, 0.f, 0.f, 1.f};
    for (int r = 0; r < 3; ++r) {
        float moved = 0.f;
        for (int k = 0; k < 3; ++k) moved += m[static_cast<std::size_t>(k * 4 + r)] * c[static_cast<std::size_t>(k)];
        m[static_cast<std::size_t>(12 + r)] = c[static_cast<std::size_t>(r)] - moved;
    }
    return m;
}

// The board bundle's palette (`slots` entries): every body on `board`, the four wheels turned by the roll since the last call. A jump
// of more than `teleport` (world units: a respawn, a new player on the slot) turns nothing. Without a valid rig: `board` for all.
inline std::vector<Mat4> palette(const Rig& rig, const Mat4& board, State& state, std::size_t slots, float teleport = 3.f) {
    std::vector<Mat4> out(slots, board);
    if (!rig.valid) { state.has_previous = false; return out; }
    for (const auto w : rig.wheel) if (w >= slots) { state.has_previous = false; return out; }
    const Vec3 at{board[12], board[13], board[14]};
    // the board's length in the world (its matrix may carry a scale: the roll is in model units)
    Vec3 along{};
    for (std::size_t k = 0; k < 3; ++k) along[k] = board[k] * rig.forward[0] + board[4 + k] * rig.forward[1] + board[8 + k] * rig.forward[2];
    const float scale = std::sqrt(along[0] * along[0] + along[1] * along[1] + along[2] * along[2]);
    if (state.has_previous && scale > 1e-6f) {
        const Vec3 d{at[0] - state.previous[0], at[1] - state.previous[1], at[2] - state.previous[2]};
        if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < teleport * teleport) {
            const float rolled = (d[0] * along[0] + d[1] * along[1] + d[2] * along[2]) / scale; // world distance along the length
            state.angle = std::fmod(state.angle + rolled / (rig.radius * scale), 6.28318530718f);
        }
    }
    state.previous = at;
    state.has_previous = true;
    for (std::size_t w = 0; w < 4; ++w) out[rig.wheel[w]] = multiply(board, turn_about(rig.centre[w], rig.axle, state.angle));
    return out;
}

} // namespace board_wheel_spin
