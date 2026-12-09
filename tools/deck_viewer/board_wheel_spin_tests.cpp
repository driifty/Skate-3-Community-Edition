// SPDX-License-Identifier: GPL-3.0-only
// board_wheel_spin.hpp: the axes found from a board's bounds, a roll of d turns each wheel by d / r about its axle, the bottom of the
// wheel goes backwards (it stays on the ground), a teleport turns nothing, and anything that is not a board is left as it was.
#include "board_wheel_spin.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); ++failures; }
}
bool near(float a, float b, float eps = 1e-4f) { return std::abs(a - b) < eps; }
using board_wheel_spin::Mat4;
using board_wheel_spin::Vec3;
Vec3 transform_point(const Mat4& m, const Vec3& p) {
    return {m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12], m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13],
            m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14]};
}
// A board along Z, up Y: wheels of radius 0.026 at x = +-0.1, z = +-0.3, y = 0.026; trucks above; the deck at y = 0.1.
std::vector<std::array<float, 6>> board_bounds() {
    std::vector<std::array<float, 6>> b;
    const float r = .026f, w = .016f;
    for (const float z : {.3f, -.3f})
        for (const float x : {.1f, -.1f}) b.push_back({x - w, 0.f, z - r, x + w, 2 * r, z + r});
    b.push_back({-.1f, .05f, .28f, .1f, .07f, .32f});
    b.push_back({-.1f, .05f, -.32f, .1f, .07f, -.28f});
    b.push_back({-.12f, .09f, -.4f, .12f, .11f, .4f});
    return b;
}
} // namespace

int main() {
    const auto rig = board_wheel_spin::make(board_bounds());
    check(rig.valid, "a board's rig");
    check(near(rig.forward[2], 1.f), "the length is Z");
    check(near(std::abs(rig.axle[0]), 1.f), "the axle is X");
    check(near(rig.radius, .026f), "the wheel radius");

    const Mat4 identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    board_wheel_spin::State state;
    auto first = board_wheel_spin::palette(rig, identity, state, 7);
    check(first.size() == 7 && first[0] == identity && first[6] == identity, "the first frame: nothing turned yet");

    // roll forward 2 mm along the length (+Z)
    Mat4 moved = identity;
    moved[14] = .002f;
    auto rolled = board_wheel_spin::palette(rig, moved, state, 7);
    check(near(state.angle, .002f / .026f), "a roll of d turns d / r");
    check(rolled[6] == moved && rolled[4] == moved, "the deck and the trucks ride the board");
    const Vec3 bottom{.1f, 0.f, .3f}; // the bottom of wheel 0 in model space
    const Vec3 c = rig.centre[0];
    // relative to its own centre (both through the same board matrix) the bottom point has gone backwards: it stays on the ground
    const Vec3 p = transform_point(rolled[0], bottom), centre_now = transform_point(rolled[6], c);
    check(p[2] - centre_now[2] < -.0015f, "the bottom of the wheel turns backwards on a forward roll");
    const float ground_shift = p[2] - bottom[2];
    check(std::abs(ground_shift) < 1e-4f, "the wheel's contact point hardly moves (rolling, not sliding)");

    // a respawn far away turns nothing
    const float before = state.angle;
    Mat4 far = moved;
    far[12] = 50.f;
    board_wheel_spin::palette(rig, far, state, 7);
    check(near(state.angle, before), "a teleport turns nothing");

    // a skinned board: its joints by name (any case), the wheels' poses at their own slots
    std::array<std::size_t, 4> wheels{};
    std::size_t deck_slot = 0;
    const std::vector<std::string> names{"Skateboard_Root", "Truck_Front", "Truck_Back", "Right_WheelFront", "Left_WheelFront",
                                         "Right_WheelBack", "Left_WheelBack"};
    check(board_wheel_spin::slots_of(names, wheels, deck_slot) && wheels[0] == 3 && wheels[3] == 6 && deck_slot == 0, "the joints by name");
    std::vector<std::array<float, 6>> skinned(7);
    const auto rigid = board_bounds();
    skinned[0] = rigid[6]; skinned[1] = rigid[4]; skinned[2] = rigid[5];
    for (std::size_t w = 0; w < 4; ++w) skinned[3 + w] = rigid[w];
    const auto skinned_rig = board_wheel_spin::make(skinned, wheels, deck_slot);
    check(skinned_rig.valid && near(skinned_rig.radius, .026f), "a skinned board's rig");
    board_wheel_spin::State skinned_state;
    board_wheel_spin::palette(skinned_rig, identity, skinned_state, 7);
    auto skinned_rolled = board_wheel_spin::palette(skinned_rig, moved, skinned_state, 7);
    check(skinned_rolled[0] == moved && !(skinned_rolled[3] == moved), "the deck rides, the wheel at slot 3 turns");
    std::vector<std::string> body_names{"body0", "body1", "body2", "body3", "body4", "body5", "body6"};
    check(board_wheel_spin::slots_of(body_names, wheels, deck_slot) && wheels[0] == 0 && deck_slot == 6, "a rigid board's bodies");
    check(!board_wheel_spin::slots_of({"Hips", "Spine"}, wheels, deck_slot), "not a board");

    // not a board: the matrix for every slot
    board_wheel_spin::State other;
    auto none = board_wheel_spin::palette(board_wheel_spin::make({}), moved, other, 3);
    check(none.size() == 3 && none[0] == moved, "no rig: the board's matrix everywhere");

    if (failures) return EXIT_FAILURE;
    std::printf("board_wheel_spin: all checks passed\n");
    return EXIT_SUCCESS;
}
