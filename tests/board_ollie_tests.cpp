// Hook drive (82C0D330 family) and ollie launch (82D93618 + 82C04168) on the
// seven-body DeckLab. `--smoke PROFILE` needs an S3DECK03 profile (retail
// physics_jump/physics_mode). Analytic tolerances are test bounds, not tuning.
#include "skate3/deck_lab.hpp"
#include "skate3/ollie_graph.hpp"
#include <bit>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace skate3;
using namespace skate3::research;
unsigned checks = 0;
void require(bool ok, const char* why) { ++checks; if (!ok) throw std::runtime_error(why); }
float f(std::uint32_t x) { return std::bit_cast<float>(x); }
std::uint32_t u(float x) { return std::bit_cast<std::uint32_t>(x); }

void hook_routines() {
    const auto ops = reference_joint_build_candidate();
    auto h = create_hook_drive(ops);
    require(f(h.frames[0]) == 0 && f(h.frames[1]) == 0 && f(h.frames[2]) == 0 && std::fabs(f(h.frames[3]) - 1.f) < 1e-6f,
            "82C00940 identity rows -> child quaternion (0,0,0,1)");
    require(f(h.frames[8]) == 0 && f(h.frames[9]) == 0 && f(h.frames[10]) == 0 && std::fabs(f(h.frames[11]) - 1.f) < 1e-6f,
            "82C00AF0 identity rows -> parent quaternion (0,0,0,1)");
    require(h.frames[4] == 0 && h.frames[5] == 0 && h.frames[6] == 0 && h.frames[12] == 0 && h.frames[14] == 0, "Hook translations zero");
    require(h.dynamics == std::array<std::uint32_t, 8>{0, 0, 0, 2, 0, 0, 0, 2} && !h.animated, "Created disabled: (0,0,0,2) twice");
    auto soft = h; hook_enable_animation_soft(soft, ops);
    // Cross-check of the Rust reference's documented constants (not used as inputs).
    require(f(soft.dynamics[0]) == 5000.f && soft.dynamics[3] == 1 && soft.dynamics[2] == 0x44E0FFFEu, "82C04708 linear soft spring 5000");
    require(std::fabs(f(soft.dynamics[1]) - 2.f * std::sqrt(5000.f)) < 1e-3f, "Linear damping 2*sqrt(spring)");
    require(f(soft.dynamics[4]) == 20000.f && soft.dynamics[7] == 1 && soft.dynamics[6] == 0x470C9FFFu, "82C0D5C0 angular soft spring 20000");
    require(std::fabs(f(soft.dynamics[5]) - 2.f * std::sqrt(20000.f)) < 1e-2f && soft.animated, "Angular damping 2*sqrt(spring); animated");
    auto air = h; hook_enable_angular_only(air, ops);
    require(air.dynamics[0] == 0 && air.dynamics[3] == 2 && air.dynamics[4] == soft.dynamics[4] && air.dynamics[7] == 1 && air.animated,
            "82C05658 angular soft, linear (0,0,0,2)");
    hook_disable_animation(air);
    require(air.dynamics == h.dynamics && !air.animated, "Ground enter disables both halves");
}

void smoke(const std::filesystem::path& path) {
    const auto profile = read_deck_profile(path);
    require(profile.board && profile.jump, "S3DECK03 full-board profile required");
    CollisionAsset asset; Triangle t; t.points = {Vec3{-100, 0, -100}, Vec3{0, 0, 100}, Vec3{100, 0, -100}};
    t.one_sided = t.has_edges = true; t.edges = {0x20, 0x20, 0x20}; asset.triangles.push_back(t);
    CollisionWorld world(std::move(asset));
    DeckLab lab(profile);
    require(lab.has_hook(), "Full board carries the hook drive");
    lab.reset({0, 1, 0});
    for (unsigned i = 0; i < 600; ++i) lab.tick(world);
    const float rest_y = f(lab.body()[5]);
    // Launch: easy mode (physics_mode index 0), full strength, flat ground.
    // HOST INPUTS until the skater/animation exist: COM and ground reference
    // at the deck, reference up/normal +Y, deck forward, gravity from the body.
    auto in = lab.jump_inputs(0);
    const auto& deck = lab.body();
    const auto put = [&](unsigned byte, float x, float y, float z) { in.processed[byte / 4] = u(x); in.processed[byte / 4 + 1] = u(y); in.processed[byte / 4 + 2] = u(z); };
    put(160, f(deck[24]), f(deck[25]), f(deck[26])); put(352, f(deck[24]), f(deck[25]), f(deck[26]));
    put(400, f(deck[8]), f(deck[9]), f(deck[10])); put(480, f(deck[4]), f(deck[5]), f(deck[6]));
    put(544, 0, 1, 0); put(576, 0, 1, 0); put(592, f(deck[4]), f(deck[5]), f(deck[6]));
    in.processed[2468 / 4] = 0x00400000u; in.processed[2624 / 4] = u(1.f); in.processed[2648 / 4] = deck[37];
    const VectorWords target_q{deck[0], deck[1], deck[2], deck[3]};
    BoardPose target{}; for (unsigned c = 0; c < 3; ++c) for (unsigned k = 0; k < 4; ++k) target[c][k] = deck[16 + 4 * c + k];
    for (unsigned k = 0; k < 3; ++k) target[3][k] = deck[4 + k];
    const auto jump = lab.launch_jump(in);
    require(ground_jump_active(jump), "Jump flag launches");
    const float g = -f(deck[37]), vy = f(jump[1]), height = f(profile.jump->modes[0][18]);
    require(std::fabs(vy - std::sqrt(2.f * g * height)) < 1e-3f * vy, "Easy full-strength pop: v = sqrt(2 g JumpMaxHeight)");
    bool all = true; for (const auto& b : lab.bodies()) all = all && b[9] == jump[1];
    require(all, "82C04168: all seven parts carry the jump velocity");
    lab.enter_air(); lab.set_hook_target(target_q, target);
    float apex = rest_y, max_tilt = 0; unsigned ticks = 0; bool landed = false;
    for (; ticks < 240 && !landed; ++ticks) {
        lab.tick(world);
        const auto& b = lab.body();
        apex = std::max(apex, f(b[5]));
        max_tilt = std::max(max_tilt, std::max(std::abs(f(b[20])), std::abs(f(b[22]))));
        landed = ticks > 10 && f(b[5]) < rest_y + 0.02f;
    }
    std::cout << std::setprecision(6) << "OLLIE_SMOKE rest_y=" << rest_y << " pop_vy=" << vy << " apex=" << apex << " rise=" << apex - rest_y
              << " max_tilt=" << max_tilt << " landed_tick=" << ticks << " [free board, host COM inputs; not gameplay]\n";
    const float expected_rise = vy * vy / (2.f * g);
    require(apex - rest_y > 0.9f * expected_rise && apex - rest_y < 1.1f * expected_rise, "Ballistic rise ~ v^2/2g (linear drag 0)");
    require(max_tilt < 0.05f, "Hook angular-only keeps the deck at the target orientation in the air");
    require(landed, "Board comes back down");
    lab.enter_ground();
    require(lab.hook().dynamics[3] == 2 && lab.hook().dynamics[7] == 2 && !lab.hook().animated, "Ground enter disables the hook");
}
// Same chain as the deck viewer: flick -> T_Ollie runner (stock clips) -> JUMP
// -> launch_jump (easy) -> air -> ground on wheel contact. Host skater fields.
void flick(const std::filesystem::path& profile_path, const std::string& clips_path) {
    const auto profile = read_deck_profile(profile_path);
    const auto clips = ClipLibrary::read(clips_path);
    CollisionAsset asset; Triangle t; t.points = {Vec3{-100, 0, -100}, Vec3{0, 0, 100}, Vec3{100, 0, -100}};
    t.one_sided = t.has_edges = true; t.edges = {0x20, 0x20, 0x20}; asset.triangles.push_back(t);
    CollisionWorld world(std::move(asset));
    DeckLab lab(profile); lab.reset({0, 1, 0});
    for (unsigned i = 0; i < 600; ++i) lab.tick(world);
    const float rest = f(lab.body()[5]);
    OllieRunner run(clips, {}); run.start({{"Ollie", 1.f}, {"GestureSpeed", 1.f}}, 1.f);
    int jump_tick = -1, land_tick = -1; float apex = rest;
    for (int tick = 1; tick <= 300 && land_tick < 0; ++tick) {
        if (jump_tick < 0) {
            const auto j = run.tick(lab.timestep());
            if (j.jump) {
                auto in = lab.jump_inputs(0); const auto& d = lab.body();
                const auto put = [&](unsigned byte, float x, float y, float z) { in.processed[byte / 4] = u(x); in.processed[byte / 4 + 1] = u(y); in.processed[byte / 4 + 2] = u(z); };
                put(160, f(d[24]), f(d[25]), f(d[26])); put(352, f(d[24]), f(d[25]), f(d[26])); put(400, f(d[8]), f(d[9]), f(d[10]));
                put(480, f(d[4]), f(d[5]), f(d[6])); put(544, 0, 1, 0); put(576, 0, 1, 0); put(592, f(d[4]), f(d[5]), f(d[6]));
                in.processed[2468 / 4] = 0x00400000u; in.processed[2624 / 4] = u(j.jump_strength); in.processed[2648 / 4] = d[37];
                const VectorWords q{d[0], d[1], d[2], d[3]}; BoardPose pose{};
                for (unsigned c = 0; c < 3; ++c) for (unsigned k = 0; k < 4; ++k) pose[c][k] = d[16 + 4 * c + k];
                for (unsigned k = 0; k < 3; ++k) pose[3][k] = d[4 + k];
                require(ground_jump_active(lab.launch_jump(in)), "Runner JUMP launches the board");
                lab.enter_air(); lab.set_hook_target(q, pose); jump_tick = tick;
            }
        }
        lab.tick(world);
        apex = std::max(apex, f(lab.body()[5]));
        if (jump_tick > 0 && tick > jump_tick + 10) {
            bool wheels = false; for (const auto& c : lab.last_contacts()) wheels = wheels || (c.body_a < 4 && c.normal.y > .5f);
            if (wheels) { lab.enter_ground(); lab.restore_linear_drag(); land_tick = tick; }
        }
    }
    std::cout << "FLICK_SMOKE jump_tick=" << jump_tick << " land_tick=" << land_tick << " rise=" << apex - rest << " [stock clips + easy data; host skater fields]\n";
    require(jump_tick > 0 && land_tick > jump_tick && apex - rest > 0.5f, "Flick pops the board and it lands on its wheels");
}
} // namespace

int main(int argc, char** argv) {
    try {
        hook_routines();
        if (argc == 3 && std::string(argv[1]) == "--smoke") smoke(argv[2]);
        else if (argc == 4 && std::string(argv[1]) == "--flick") flick(argv[2], argv[3]);
        else if (argc != 1) { std::cerr << "Usage: skate3_board_ollie_tests [--smoke S3DECK03]\n"; return 2; }
        std::cout << "PASS " << checks << " hook/ollie checks [candidate; not Xbox captures]\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << '\n'; return 1; }
}
