// Physical skater spawn (82BD9990). `--stock PROFILE RIG` spawns the stock
// skater at a test frame and prints SKATER_SPAWN words for the Rust differential.
#include "skate3/skater_spawn.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace skate3::research;
unsigned checks = 0;
void require(bool ok, const char* why) { ++checks; if (!ok) throw std::runtime_error(why); }
float f(std::uint32_t w) { return std::bit_cast<float>(w); }
std::uint32_t u(float x) { return std::bit_cast<std::uint32_t>(x); }
constexpr std::uint32_t one = 0x3f800000;

void synthetic() {
    const auto ops = reference_skater_spawn_candidate();
    PhysicsBoneRecord bone;
    bone.words[15] = one; bone.words[16] = u(1.f); bone.words[17] = u(2.f); bone.words[18] = u(3.f);
    const auto a = physics_bone_frame(bone, ops);
    require(a[0] == one && a[1] == 0 && a[2] == 0 && a[5] == one && a[10] == one && a[12] == u(1.f) && a[14] == u(3.f),
            "Identity quaternion gives identity rows and the raw translation");
    const PoseWords identity{one, 0, 0, 0, 0, one, 0, 0, 0, 0, one, 0, 0, 0, 0, one};
    const auto p = part_frame(a, identity, ops);
    require(p[0] == one && p[5] == one && p[10] == one && p[13] == u(2.f), "Part frame of identity rig keeps the bone frame");
}

void stock(const std::string& profile_path, const std::string& rig_path, bool rust_policy) {
    const auto profile = SkaterProfile::read(profile_path);
    const auto rig = SkaterRigPose::read(rig_path);
    // --stock-rust: DIAGNOSTIC Rust host arithmetic, for the word-for-word differential.
    const auto ops = rust_policy ? rust_policy_skater_spawn_candidate() : reference_skater_spawn_candidate();
    const auto body = build_skater_body(profile, rust_policy ? rust_policy_query_candidate() : reference_query_candidate());
    // Test spawn: 90 degrees about Y, at (1, 0.5, -2).
    const PoseWords spawn{0, 0, 0xbf800000, 0, 0, one, 0, 0, one, 0, 0, 0, u(1.f), u(.5f), u(-2.f), one};
    SimulationWords simulation{};
    const auto s = spawn_skater(profile, body, rig, spawn, simulation, ops);
    const auto& root = s.parts[0].body;
    require(std::fabs(f(root[4]) - 1.f) < 1e-5f && std::fabs(f(root[5]) - .5f) < 1e-5f && std::fabs(f(root[6]) + 2.f) < 1e-5f,
            "Part 0 (board root) lands on the spawn position");
    bool unit = true;
    for (const auto& p : s.parts) {
        float n = 0; for (unsigned k = 0; k < 4; ++k) n += f(p.body[k]) * f(p.body[k]);
        unit = unit && std::fabs(n - 1.f) < 1e-5f && std::isfinite(f(p.body[4])) && p.requested[15] != 0xffffffff;
    }
    require(unit, "Unit quaternions and finite positions for all 26 parts");
    const float hips = f(s.parts[23].body[5]) - f(root[5]);
    std::printf("SKATER_SPAWN hips height above board root %.6g\n", hips);
    require(hips > .5f && hips < 1.5f, "Hips stand about a metre above the board root");
    for (unsigned i = 0; i < 26; ++i) {
        const auto& b = s.parts[i].body;
        std::printf("SKATER_SPAWN %u", i);
        for (unsigned k : {0u, 1u, 2u, 3u, 4u, 5u, 6u, 16u, 17u, 18u, 20u, 21u, 22u, 24u, 25u, 26u, 28u, 29u, 30u, 31u, 32u, 33u, 34u})
            std::printf(" %08x", b[k]);
        std::puts("");
    }
}
} // namespace

int main(int argc, char** argv) {
    try {
        synthetic();
        if (argc == 4 && std::string(argv[1]) == "--stock") stock(argv[2], argv[3], false);
        else if (argc == 4 && std::string(argv[1]) == "--stock-rust") stock(argv[2], argv[3], true);
        else if (argc != 1) { std::cerr << "Usage: skate3_skater_spawn_tests [--stock PROFILE RIG]\n"; return 2; }
        std::cout << "PASS " << checks << " skater spawn checks\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << '\n'; return 1; }
}
