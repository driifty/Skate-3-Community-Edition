// Drive row builder 82AE1AE8 candidate tests. Analytic oracles run the built
// row through the drive pass and check the physical effect (independent of the
// Rust reference); the corpus commands feed tools/compare_drive_build_reference.
#include "skate3/joint_builder.hpp"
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
template<std::size_t N> void put3(std::array<std::uint32_t, N>& w, unsigned at, float x, float y, float z) { w[at] = u(x); w[at + 1] = u(y); w[at + 2] = u(z); }
enum : std::uint32_t { no_drive = 0, soft = 1, hard = 2 };

// Same body convention as the joint-builder tests: identity orientation and
// basis, unit inverse mass and inverse inertia, active unless told otherwise.
BodyWords body(float x, float y, float z, bool active = true, std::uint32_t reaction = 0) {
    BodyWords b{};
    b[3] = u(1);
    put3(b, 4, x, y, z); b[7] = reaction;
    put3(b, 16, 1, 0, 0); put3(b, 20, 0, 1, 0); put3(b, 24, 0, 0, 1);
    put3(b, 28, 1, 0, 0); b[31] = u(1);
    put3(b, 32, 1, 1, 0); b[35] = active ? 4u : 0u;
    return b;
}
struct Params { float spring_or_max_velocity, damping, max_strength; std::uint32_t type; };
DriveBuildInputs drive(BodyWords a, BodyWords b, Params linear, Params angular) {
    DriveBuildInputs in;
    in.body_a = a; in.body_b = b;
    in.frames[3] = in.frames[11] = u(1);          // identity frame orientations, zero translations
    const Params p[2] = {linear, angular};
    for (unsigned i = 0; i < 2; ++i) {
        in.parameters[4 * i] = u(p[i].spring_or_max_velocity); in.parameters[4 * i + 1] = u(p[i].damping);
        in.parameters[4 * i + 2] = u(p[i].max_strength); in.parameters[4 * i + 3] = p[i].type;
    }
    in.context[40] = u(0.25f);                     // +160 time step
    in.drive[7] = 0xA5A5A5A5u; in.drive_address = 0x40004560u;
    return in;
}
constexpr Params strong_hard{1.0e6f, 0, 1.0e9f, hard}, off{0, 0, 0, no_drive};
// B-A linear (lane 0..2) and angular (8..10) corrections after one drive pass.
std::array<float, 6> once(const DriveWords& row, JointOps ops) {
    std::vector<DriveConstraint> rows{{row, 0, 1}};
    std::vector<ReactionWords> r(2);
    solve_drive_pass(rows, r, ops);
    return {f(r[1][0]) - f(r[0][0]), f(r[1][1]) - f(r[0][1]), f(r[1][2]) - f(r[0][2]),
            f(r[1][8]) - f(r[0][8]), f(r[1][9]) - f(r[0][9]), f(r[1][10]) - f(r[0][10])};
}

void analytic(JointBuildOps ops, JointOps solve) {
    {   // Opaque words.
        const auto row = build_drive_row_candidate(drive(body(0, 0, 0, true, 0x1111u), body(0, 0, 0, true, 0x2222u), strong_hard, off), ops);
        require(row[3] == 0x1111u && row[7] == 0x2222u, "Arm W lanes keep each body's reaction word");
        require(row[19] == 0xA5A5A5A5u && row[51] == 0x40004560u, "Drive+28 lands in +76 and the Drive address in +204");
        for (unsigned i : {8u, 9u, 10u, 12u, 13u, 14u}) require(row[i] == 0, "Accumulators start cleared");
    }
    {   // Hard linear drive, no damping, strong limits: one pass closes the offset.
        const auto rel = once(build_drive_row_candidate(drive(body(0, 0, 0), body(0.25f, -0.125f, 0), strong_hard, off), ops), solve);
        require(rel[0] == -0.25f && rel[1] == 0.125f && rel[2] == 0, "Hard drive closes the frame offset in one iteration");
        require(rel[3] == 0 && rel[4] == 0 && rel[5] == 0, "Angular type 0 applies nothing");
    }
    {   // Hard drive caps the position error at max velocity * dt (0.5 * 0.25).
        const Params capped{0.5f, 0, 1.0e9f, hard};
        const auto rel = once(build_drive_row_candidate(drive(body(0, 0, 0), body(1.0f, 0, 0), capped, off), ops), solve);
        require(std::fabs(rel[0] + 0.125f) < 1e-6f && rel[1] == 0, "Hard drive moves at most max velocity * dt");
    }
    {   // Soft drive: spring k with dt^2 k = 1 and no damping -> weight 1/2.
        const Params spring{16.f, 0, 1.0e9f, soft};
        const auto rel = once(build_drive_row_candidate(drive(body(0, 0, 0), body(0.25f, 0, 0), spring, off), ops), solve);
        require(std::fabs(rel[0] + 0.125f) < 1e-6f, "Soft drive closes s/(1+s) of the offset");
    }
    {   // Strength clamp: impulse limited to dt^2 * max_strength * inverse effective mass.
        const Params weak{1.0e6f, 0, 1.f, hard};
        const auto rel = once(build_drive_row_candidate(drive(body(0, 0, 0), body(0.25f, 0, 0), weak, off), ops), solve);
        // dt^2 * 1 = 0.0625, times inverse effective mass 0.5, applied to both bodies.
        require(std::fabs(rel[0] + 0.0625f) < 1e-6f, "Max strength clamps the impulse");
    }
    {   // No drive at all: nothing moves.
        const auto rel = once(build_drive_row_candidate(drive(body(0, 0, 0), body(0.25f, 0, 0), off, off), ops), solve);
        for (float x : rel) require(x == 0, "Type-0 drives apply nothing");
    }
    {   // Hard angular drive: B rotated by theta about z; error 2 tan(theta/2).
        const double theta = 0.2;
        auto b = body(0, 0, 0);
        b[2] = u(static_cast<float>(std::sin(theta / 2))); b[3] = u(static_cast<float>(std::cos(theta / 2)));
        const float c = static_cast<float>(std::cos(theta)), s = static_cast<float>(std::sin(theta));
        put3(b, 16, c, s, 0); put3(b, 20, -s, c, 0);
        const auto rel = once(build_drive_row_candidate(drive(body(0, 0, 0), b, off, strong_hard), ops), solve);
        const double expect = 2 * std::tan(theta / 2);
        require(std::fabs(rel[5] + expect) < 1e-5 && std::fabs(rel[3]) < 1e-6 && std::fabs(rel[4]) < 1e-6,
                "Angular drive removes the relative rotation about z");
    }
    {   // Inactive body takes no correction; all of it goes to the active one.
        const auto row = build_drive_row_candidate(drive(body(0, 0, 0), body(0.25f, 0, 0, false), strong_hard, off), ops);
        for (unsigned i = 84; i < 96; ++i) require(row[i] == 0, "Inactive B inertia columns and inverse mass are zero");
        const auto rel = once(row, solve);
        require(rel[0] == -0.25f, "Inactive partner: the active body closes the whole offset");
    }
    JointBuildOps missing = ops; missing.vector_min = nullptr;
    bool caught = false; try { build_drive_row_candidate(drive(body(0, 0, 0), body(0, 0, 0), off, off), missing); } catch (const std::exception&) { caught = true; }
    require(caught, "Incomplete backend rejected");
}

// --- differential corpus (SK3DBD01): drive[8], address, frames[16],
// parameters[8], body A[44], body B[44], context[44] in; row[96] out ---
constexpr unsigned in_words = 8 + 1 + 16 + 8 + 44 * 3;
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
float value(Rng& r) {
    switch (r.next() % 4) {
    case 0: return static_cast<float>(static_cast<int>(r.next() % 33) - 16) * 0.125f;
    case 1: return (r.unit() - 0.5f) * 4.f;
    case 2: return 0.f;
    default: return f((r.next() & 0x807FFFFF) | ((120u + r.next() % 10) << 23));
    }
}
void quaternion(Rng& r, std::uint32_t* w, bool unit) {
    float q[4]; for (auto& x : q) x = value(r);
    if (unit) {
        float n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        if (n == 0) { q[3] = 1; n = 1; }
        for (auto& x : q) x /= n;
    }
    for (unsigned i = 0; i < 4; ++i) w[i] = u(q[i]);
}
void basis_of(const std::uint32_t* q, std::uint32_t* b) {
    const double x = f(q[0]), y = f(q[1]), z = f(q[2]), w = f(q[3]);
    const double m[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y)},
                            {2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x)},
                            {2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y)}};
    for (unsigned c = 0; c < 3; ++c) for (unsigned k = 0; k < 3; ++k) b[4 * c + k] = u(static_cast<float>(m[c][k]));
}
// Even cases "physical" (unit quaternions, consistent bases, positive inertia),
// odd cases raw words; the kind is recorded in Drive+0, which is never read.
std::vector<std::uint8_t> corpus() {
    Rng r{0x1AE8u}; constexpr std::uint32_t n = 4096; auto out = header("SK3DBD01", n);
    for (std::uint32_t c = 0; c < n; ++c) {
        const bool physical = c % 2 == 0;
        std::array<std::uint32_t, in_words> w{};
        for (unsigned i = 0; i < 8; ++i) w[i] = r.next();
        w[0] = physical ? 0u : 1u;
        w[8] = r.next();
        std::uint32_t* frames = &w[9];
        for (unsigned i = 0; i < 16; ++i) frames[i] = u(value(r));
        quaternion(r, frames, physical || r.next() % 2); quaternion(r, frames + 8, physical || r.next() % 2);
        std::uint32_t* p = &w[25];
        for (unsigned i = 0; i < 8; ++i) p[i] = u(std::fabs(value(r)) * (r.next() % 2 ? 64.f : 1.f));
        p[3] = r.next() % 3; p[7] = r.next() % 3;                    // types 0..2 (the Rust enum's range)
        for (unsigned body = 0; body < 2; ++body) {
            std::uint32_t* b = &w[33 + 44 * body];
            for (unsigned i = 0; i < 44; ++i) b[i] = u(value(r));
            quaternion(r, b, physical || r.next() % 2);
            if (physical) {
                basis_of(b, b + 16);
                for (unsigned i : {28u, 29u, 30u, 32u, 33u, 34u}) b[i] = u(std::fabs(f(b[i])) + (i == 28 || i == 32 || i == 33 ? 0.5f : 0.f));
            }
            b[7] = r.next();
            b[35] = (r.next() % 4 ? 4u : 0u) | (r.next() & ~4u & 0xFFu);
            b[31] = u(std::fabs(value(r)));
        }
        std::uint32_t* ctx = &w[121];
        for (unsigned i = 0; i < 44; ++i) ctx[i] = r.next();
        ctx[40] = r.next() % 2 ? u(1.f / 60.f) : u(std::fabs(value(r)) + 0.0078125f);
        for (auto x : w) put(out, x);
    }
    return out;
}
std::vector<std::uint8_t> evaluate(const std::vector<std::uint8_t>& in, JointBuildOps ops) {
    if (in.size() < 12 || std::memcmp(in.data(), "SK3DBD01", 8) != 0) throw std::runtime_error("Bad drive build corpus header");
    const std::uint32_t n = in[8] | (in[9] << 8) | (in[10] << 16) | (std::uint32_t(in[11]) << 24);
    if (in.size() != 12 + std::size_t(n) * in_words * 4) throw std::runtime_error("Bad drive build corpus length");
    auto out = header("SK3DBO01", n);
    for (std::uint32_t c = 0; c < n; ++c) {
        std::array<std::uint32_t, in_words> w;
        for (unsigned i = 0; i < in_words; ++i) w[i] = get(in, 12 + (std::size_t(c) * in_words + i) * 4);
        DriveBuildInputs x;
        std::copy_n(w.begin(), 8, x.drive.begin()); x.drive_address = w[8];
        std::copy_n(w.begin() + 9, 16, x.frames.begin()); std::copy_n(w.begin() + 25, 8, x.parameters.begin());
        std::copy_n(w.begin() + 33, 44, x.body_a.begin()); std::copy_n(w.begin() + 77, 44, x.body_b.begin());
        std::copy_n(w.begin() + 121, 44, x.context.begin());
        for (auto word : build_drive_row_candidate(x, ops)) put(out, word);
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
        if (argc != 1) { std::cerr << "Usage: skate3_drive_build_tests [--export-corpus NEW | --evaluate-corpus[-rust-policy] IN NEW]\n"; return 2; }
        analytic(reference_joint_build_candidate(), reference_joint_candidate());
        analytic(rust_policy_joint_build_candidate(), rust_policy_joint_candidate());
        std::cout << "PASS " << checks << " drive-build checks (synthetic; not Xbox captures)\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << '\n'; return 1; }
}
