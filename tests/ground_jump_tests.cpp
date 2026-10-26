// 82D93618 ground jump / 82C04168 board velocity candidate tests. Analytic
// oracles are physical (jump speed reaching the authored height); the corpus
// commands feed tools/compare_ground_jump_reference.
#include "skate3/ground_jump.hpp"
#include <bit>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace skate3;
using namespace skate3::research;
unsigned checks = 0;
void require(bool ok, const char* why) { ++checks; if (!ok) throw std::runtime_error(why); }
std::uint32_t u(float x) { return std::bit_cast<std::uint32_t>(x); }
float f(std::uint32_t x) { return std::bit_cast<float>(x); }

// physics_jump layout with every graph flat at `level` (xs 0..1 / -1..1).
PhysicsJumpLayout flat_jump(float level, float min_scalar = 0.1f) {
    PhysicsJumpLayout j{};
    for (unsigned i = 0; i < 16; ++i) { j[i] = u(static_cast<float>(i) / 15.f); j[16 + i] = u(level); } // +0 Graph16
    for (unsigned g : {0x80u, 0xD0u}) for (unsigned i = 0; i < 8; ++i) {                                // NegGraph8: 16-byte header
        j[g / 4 + 4 + i] = u(-1.f + 2.f * static_cast<float>(i) / 7.f); j[g / 4 + 12 + i] = u(level); }
    for (unsigned g : {288u, 352u}) for (unsigned i = 0; i < 8; ++i) {                                  // Graph8
        j[g / 4 + i] = u(static_cast<float>(i) / 7.f); j[g / 4 + 8 + i] = u(level); }
    j[420 / 4] = u(27.8f); j[424 / 4] = u(min_scalar); j[428 / 4] = u(1.5f); j[432 / 4] = u(0.18f); j[436 / 4] = u(0.2f);
    j[456 / 4] = u(0.25f); // AbsoluteMinHeight
    return j;
}
template<std::size_t N> void put4(std::array<std::uint32_t, N>& w, unsigned byte, float x, float y, float z, float ww = 0) {
    w[byte / 4] = u(x); w[byte / 4 + 1] = u(y); w[byte / 4 + 2] = u(z); w[byte / 4 + 3] = u(ww);
}
GroundJumpInputs resting(float strength, float min_height = 0.5f, float max_height = 1.f) {
    GroundJumpInputs in;
    place_physics_jump(in.settings, flat_jump(1.f));
    in.mode[64 / 4] = u(min_height); in.mode[68 / 4] = u(min_height); in.mode[72 / 4] = u(max_height);
    put4(in.processed, 160, 0, 0, 1); put4(in.processed, 352, 0, 0, 1);   // forward +Z
    put4(in.processed, 544, 0, 1, 0); put4(in.processed, 576, 0, 1, 0);   // up / flat ground normal
    in.processed[2468 / 4] = 0x00400000u;                                  // jump flag from the animation
    in.processed[2624 / 4] = u(strength);
    in.processed[2648 / 4] = u(-9.8f);
    return in;
}
VectorWords velocity(const GroundJumpWords& w) { return {w[0], w[1], w[2], w[3]}; }

void analytic(JointBuildOps ops) {
    {   const auto out = ground_jump_candidate(resting(1.f), ops);
        const double expect = std::sqrt(2.0 * 9.8 * 1.0);
        require(ground_jump_active(out), "Jump flag set -> active");
        require(std::fabs(f(out[1]) - expect) < 2e-5 * expect && f(out[0]) == 0 && f(out[2]) == 0,
                "Full strength, at rest on flat ground: v = sqrt(2 g H_max) straight up");
    }
    {   const auto out = ground_jump_candidate(resting(0.f), ops);
        const double expect = std::sqrt(2.0 * 9.8 * 0.5);
        require(std::fabs(f(out[1]) - expect) < 2e-5 * expect, "Zero strength reaches the mode's minimum height");
    }
    {   auto in = resting(1.f); put4(in.processed, 592, 0, 0.4f, 0); // COM already 0.4 m up
        const auto out = ground_jump_candidate(in, ops);
        require(std::fabs(f(out[1]) - std::sqrt(2.0 * 9.8 * 0.6)) < 2e-5 * 3.5, "Only the remaining height is launched");
    }
    {   auto in = resting(1.f); in.processed[2468 / 4] = 0;
        const auto out = ground_jump_candidate(in, ops);
        require(!ground_jump_active(out) && out[0] == 0 && out[1] == 0 && out[2] == 0, "No jump flag -> inactive, zero velocity");
        in.processed[2480 / 4] = 0x1000u; // Rust's 'hippy' bit: TU3 82D93618 never reads +2480
        require(!ground_jump_active(ground_jump_candidate(in, ops)), "+2480 has no effect in TU3 82D93618");
    }
    {   auto in = resting(1.f); in.processed[2488 / 4] = 0x10000000u;  // fixed launch branch
        const auto out = ground_jump_candidate(in, ops);
        require(f(out[2]) == 2.3f && f(out[1]) == 1.f, "+2488 bit selects forward*2.3 + (0,1,0)");
    }
    {   auto in = resting(1.f); in.processed[2628 / 4] = u(1.f);         // stick X adjustment
        const auto out = ground_jump_candidate(in, ops);
        require(std::fabs(f(out[0])) > 0.1f && std::fabs(f(out[2])) < 1e-6f, "Jump control X steers sideways only");
    }
    {   std::vector<BodyWords> parts(7);
        for (auto& b : parts) { b[11] = 0xDEADBEEFu; b[12] = u(3.f); }
        set_board_linear_velocity(parts, {u(1.f), u(2.f), u(3.f), u(9.f)});
        bool ok = true;
        for (const auto& b : parts) ok = ok && f(b[8]) == 1 && f(b[9]) == 2 && f(b[10]) == 3 && b[11] == 0xDEADBEEFu && f(b[12]) == 3;
        require(ok, "82C04168 sets XYZ linear velocity on every part, keeps W and angular");
    }
}

// --- differential corpus (SK3GJD01): settings[425], processed[668], mode[28] ---
constexpr unsigned in_words = 425 + 668 + 28;
struct Rng { std::uint32_t s; std::uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float unit() { return static_cast<float>(next() >> 8) / 16777216.f; } };
void put(std::vector<std::uint8_t>& b, std::uint32_t w) { for (int i = 3; i >= 0; --i) b.push_back(static_cast<std::uint8_t>(w >> (8 * i))); }
std::uint32_t get(const std::vector<std::uint8_t>& b, std::size_t at) {
    return (std::uint32_t(b[at]) << 24) | (std::uint32_t(b[at + 1]) << 16) | (std::uint32_t(b[at + 2]) << 8) | b[at + 3];
}
std::vector<std::uint8_t> header(const char* magic, std::uint32_t n) {
    std::vector<std::uint8_t> b(magic, magic + 8);
    for (unsigned i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>(n >> (8 * i)));
    return b;
}
std::vector<std::uint8_t> corpus() {
    Rng r{0x3618u}; constexpr std::uint32_t n = 4096; auto out = header("SK3GJD01", n);
    for (std::uint32_t c = 0; c < n; ++c) {
        // Monotonic graphs with random levels, random heights and physical inputs.
        PhysicsJumpLayout j = flat_jump(1.f, 0.05f + 0.3f * r.unit());
        for (unsigned i = 0; i < 16; ++i) j[16 + i] = u(0.2f + r.unit());
        for (unsigned g : {0x80u, 0xD0u}) for (unsigned i = 0; i < 8; ++i) j[g / 4 + 12 + i] = u(0.5f + r.unit());
        for (unsigned g : {288u, 352u}) for (unsigned i = 0; i < 8; ++i) j[g / 4 + 8 + i] = u(r.unit());
        j[420 / 4] = u(5.f + 30.f * r.unit()); j[428 / 4] = u(2.f * r.unit()); j[432 / 4] = u(r.unit()); j[436 / 4] = u(r.unit());
        j[456 / 4] = u(0.5f * r.unit());
        GroundJumpInputs in;
        place_physics_jump(in.settings, j);
        in.mode[16] = u(0.3f + r.unit()); in.mode[17] = u(0.3f + r.unit()); in.mode[18] = u(0.8f + r.unit());
        const auto vec = [&](unsigned byte, float scale, bool unit) {
            float x = (r.unit() - .5f) * scale, y = (r.unit() - .5f) * scale, z = (r.unit() - .5f) * scale;
            if (unit) { y = std::fabs(y) + 0.3f; const float l = std::sqrt(x * x + y * y + z * z); x /= l; y /= l; z /= l; }
            put4(in.processed, byte, x, y, z, r.unit());
        };
        vec(160, 2, true); vec(352, 2, true); vec(400, 12, false); vec(480, 4, false); vec(544, 2, true); vec(576, 2, true);
        vec(592, 4, false); vec(704, 12, false);
        if (r.next() % 8 == 0) put4(in.processed, 704, 0, 0, 0); // zero prepared velocity
        in.processed[2468 / 4] = (r.next() % 8 ? 0x00400000u : 0u) | (r.next() & 0x00300000u);
        in.processed[2480 / 4] = r.next() % 4 == 0 ? 0x1000u : 0u;
        in.processed[2484 / 4] = r.next() % 2 ? 0x800u : 0u;
        in.processed[2488 / 4] = r.next() % 8 == 0 ? 0x10000000u : 0u;
        in.processed[2624 / 4] = u(r.unit()); in.processed[2628 / 4] = u(2.f * r.unit() - 1.f); in.processed[2632 / 4] = u(2.f * r.unit() - 1.f);
        in.processed[2648 / 4] = u(-9.8f - r.unit()); in.processed[2656 / 4] = u(30.f * r.unit());
        for (auto w : in.settings) put(out, w);
        for (auto w : in.processed) put(out, w);
        for (auto w : in.mode) put(out, w);
    }
    return out;
}
std::vector<std::uint8_t> evaluate(const std::vector<std::uint8_t>& in, JointBuildOps ops) {
    if (in.size() < 12 || std::memcmp(in.data(), "SK3GJD01", 8) != 0) throw std::runtime_error("Bad ground jump corpus");
    const std::uint32_t n = in[8] | (in[9] << 8) | (in[10] << 16) | (std::uint32_t(in[11]) << 24);
    if (in.size() != 12 + std::size_t(n) * in_words * 4) throw std::runtime_error("Bad ground jump corpus length");
    auto out = header("SK3GJO01", n);
    for (std::uint32_t c = 0; c < n; ++c) {
        GroundJumpInputs x;
        std::size_t at = 12 + std::size_t(c) * in_words * 4;
        for (auto& w : x.settings) { w = get(in, at); at += 4; }
        for (auto& w : x.processed) { w = get(in, at); at += 4; }
        for (auto& w : x.mode) { w = get(in, at); at += 4; }
        const auto r = ground_jump_candidate(x, ops);
        for (unsigned i = 0; i < 4; ++i) put(out, r[i]);
        put(out, r[4]); put(out, ground_jump_active(r) ? 1u : 0u);
    }
    return out;
}
std::vector<std::uint8_t> read_file(const std::string& p) {
    std::ifstream file(p, std::ios::binary); if (!file) throw std::runtime_error("Cannot read " + p);
    return {std::istreambuf_iterator<char>(file), {}};
}
void write_new(const std::string& p, const std::vector<std::uint8_t>& bytes) {
    if (std::filesystem::exists(p)) throw std::runtime_error("Refusing existing output file");
    std::ofstream file(p, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}
} // namespace

int main(int argc, char** argv) {
    try {
        const std::string mode = argc > 1 ? argv[1] : "";
        if (mode == "--export-corpus" && argc == 3) { write_new(argv[2], corpus()); return 0; }
        if (mode == "--evaluate-corpus" && argc == 4) { write_new(argv[3], evaluate(read_file(argv[2]), reference_joint_build_candidate())); return 0; }
        if (mode == "--evaluate-corpus-rust-policy" && argc == 4) { write_new(argv[3], evaluate(read_file(argv[2]), rust_policy_joint_build_candidate())); return 0; }
        if (argc != 1) { std::cerr << "Usage: skate3_ground_jump_tests [--export-corpus NEW | --evaluate-corpus[-rust-policy] IN NEW]\n"; return 2; }
        analytic(reference_joint_build_candidate()); analytic(rust_policy_joint_build_candidate());
        std::cout << "PASS " << checks << " ground-jump checks (synthetic; not Xbox captures)\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << '\n'; return 1; }
}
