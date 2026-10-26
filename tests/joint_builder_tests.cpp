// Joint row builder 82AE3BC8 candidate tests. Analytic oracles below are
// independent of the Rust reference (they run the built row through the
// joint pass and check the physical effect); the corpus commands feed
// tools/compare_joint_build_reference.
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

// Body at rest at `position`, identity orientation/basis, unit inverse mass and
// identity inverse inertia; state bit 4 (active) set when `active`.
BodyWords body(float x, float y, float z, bool active = true, std::uint32_t reaction = 0) {
    BodyWords b{};
    b[3] = u(1);                                  // quaternion (0,0,0,1)
    put3(b, 4, x, y, z); b[7] = reaction;         // +16 position, +28 reaction (opaque)
    put3(b, 16, 1, 0, 0); put3(b, 20, 0, 1, 0); put3(b, 24, 0, 0, 1); // basis columns
    put3(b, 28, 1, 0, 0); b[31] = u(1);           // +112 packed full, W inverse mass
    put3(b, 32, 1, 1, 0); b[35] = active ? 4u : 0u; // +128 packed split, W state
    return b;
}
JointBuildInputs joint(BodyWords a, BodyWords b, std::uint32_t swing_mode, std::uint32_t twist_mode) {
    JointBuildInputs in;
    in.body_a = a; in.body_b = b;
    in.frames[3] = in.frames[11] = in.frames[19] = u(1); // identity frame orientations, zero anchors
    in.parameters[14] = swing_mode; in.parameters[15] = twist_mode;
    in.context[40] = u(0.25f);                    // +160 time step
    in.joint[7] = 0xA5A5A5A5u; in.joint_address = 0x40001230u;
    return in;
}
// Relative B-A linear correction after one joint pass on resting bodies.
std::array<float, 3> close_once(const JointWords& row, JointOps ops, ReactionWords& a, ReactionWords& b) {
    std::vector<JointConstraint> rows{{row, 0, 1}};
    std::vector<ReactionWords> r{a, b};
    solve_joint_pass(rows, r, ops);
    a = r[0]; b = r[1];
    return {f(b[0]) - f(a[0]), f(b[1]) - f(a[1]), f(b[2]) - f(a[2])};
}

void analytic(JointBuildOps ops, JointOps solve) {
    {   // Opaque words: reaction pointers in arm W, Joint+28 at +76, Joint* at +204.
        const auto row = build_joint_row_candidate(joint(body(0, 0, 0, true, 0x1111u), body(0, 0, 0, true, 0x2222u), 4, 2), ops);
        require(row[3] == 0x1111u && row[7] == 0x2222u, "Arm W lanes keep each body's reaction word (vsel XYZ mask)");
        // 82AE49D8 stores Joint+28 at +76, but 82AE49E0 then stores the whole
        // +64 vector over it: the word never survives.
        require(row[19] != 0xA5A5A5A5u && row[51] == 0x40001230u, "Joint+28 store at +76 is dead; Joint address lands in +204");
        for (unsigned i = 8; i < 16; ++i) require(row[i] == 0, "Accumulators +32/+48 start cleared");
    }
    {   // Separation d along x with no allowance: one pass closes it exactly.
        const float d = 0.25f;
        const auto row = build_joint_row_candidate(joint(body(0, 0, 0), body(d, 0, 0), 4, 2), ops);
        require(f(row[40]) == d / 2 && f(row[44]) == d / 2, "Linear X limits = d / (mA + mB)");
        ReactionWords a{}, b{};
        const auto rel = close_once(row, solve, a, b);
        require(rel[0] == -d && rel[1] == 0 && rel[2] == 0, "Joint closes the separation in one iteration");
    }
    {   // Moving apart at v: the predicted separation is v*dt and is cancelled.
        auto b0 = body(0, 0, 0); b0[9] = u(2.f);    // +36 linear velocity y
        const auto row = build_joint_row_candidate(joint(body(0, 0, 0), b0, 4, 2), ops);
        ReactionWords a{}, b{};
        const auto rel = close_once(row, solve, a, b);
        require(rel[0] == 0 && rel[1] == -0.5f && rel[2] == 0, "Predicted separation v*dt is closed");
    }
    {   // Inactive body: no mass, no inertia (vsel on state bit 4), row stays finite.
        const auto row = build_joint_row_candidate(joint(body(0, 0, 0), body(0.25f, 0, 0, false), 4, 2), ops);
        for (unsigned i = 84; i < 96; ++i) require(row[i] == 0, "Inactive B inertia columns and inverse mass are zero");
        require(f(row[40]) == 0.25f, "All of the correction goes to the active body");
    }
    {   // Skipped angular modes (swing > 3, twist > 1) keep the +-FLT_MAX
        // position bounds, but the rate is still clamped by the velocity
        // allowances (+32 twist, +36 swing): zero allowance opposes the spin,
        // a huge allowance leaves it free.
        auto spinning = body(0, 0, 0); put3(spinning, 12, 0.5f, -1.f, 2.f); // +48 angular velocity
        for (const float allowance : {0.f, 1.0e30f}) {
            auto in = joint(body(0, 0, 0), spinning, 4, 2);
            in.parameters[8] = in.parameters[9] = u(allowance);
            const auto row = build_joint_row_candidate(in, ops);
            std::vector<JointConstraint> rows{{row, 0, 1}};
            std::vector<ReactionWords> r(2);
            solve_joint_pass(rows, r, solve);
            const float spin[3] = {0.5f, -1.f, 2.f};
            for (unsigned i = 0; i < 3; ++i) {
                const float rel = f(r[1][8 + i]) - f(r[0][8 + i]);
                if (allowance == 0) require(rel * spin[i] < 0, "Zero rate allowance opposes the relative spin on every axis");
                else require(rel == 0, "Unbounded rate allowance leaves rotation free");
            }
        }
    }
    JointBuildOps missing = ops; missing.vector_max = nullptr;
    bool caught = false; try { build_joint_row_candidate(joint(body(0, 0, 0), body(0, 0, 0), 0, 0), missing); } catch (const std::exception&) { caught = true; }
    require(caught, "Incomplete backend rejected");
}

// --- differential corpus (SK3JBD01): joint[8], address, frames[20],
// parameters[16], body A[44], body B[44], context[44] in; row[96] out ---
constexpr unsigned in_words = 8 + 1 + 20 + 16 + 44 * 3;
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
// Unit quaternion (x,y,z,w) when `unit`, raw values otherwise.
void quaternion(Rng& r, std::uint32_t* w, bool unit) {
    float q[4]; for (auto& x : q) x = value(r);
    if (unit) {
        float n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        if (n == 0) { q[3] = 1; n = 1; }
        for (auto& x : q) x /= n;
    }
    for (unsigned i = 0; i < 4; ++i) w[i] = u(q[i]);
}
// Host rotation matrix columns of a unit quaternion (corpus input only).
void basis_of(const std::uint32_t* q, std::uint32_t* b) {
    const double x = f(q[0]), y = f(q[1]), z = f(q[2]), w = f(q[3]);
    const double m[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y)},
                            {2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x)},
                            {2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y)}};
    for (unsigned c = 0; c < 3; ++c) for (unsigned k = 0; k < 3; ++k) b[4 * c + k] = u(static_cast<float>(m[c][k]));
}
// Even cases are "physical" (every quaternion unit, body basis consistent with
// its orientation, positive inertia); odd cases are raw words. The kind is
// recorded in Joint+0, which 82AE3BC8 never reads.
std::vector<std::uint8_t> corpus() {
    Rng r{0x3BC8u}; constexpr std::uint32_t n = 4096; auto out = header("SK3JBD01", n);
    for (std::uint32_t c = 0; c < n; ++c) {
        const bool physical = c % 2 == 0;
        std::array<std::uint32_t, in_words> w{};
        for (unsigned i = 0; i < 8; ++i) w[i] = r.next();          // Joint+0..+31 (only +28 read)
        w[0] = physical ? 0u : 1u;
        w[8] = r.next();                                            // opaque Joint*
        std::uint32_t* frames = &w[9];
        for (unsigned i = 0; i < 20; ++i) frames[i] = u(value(r));
        quaternion(r, frames, physical || r.next() % 2); quaternion(r, frames + 8, physical || r.next() % 2);
        quaternion(r, frames + 16, physical || r.next() % 2);
        std::uint32_t* p = &w[29];
        for (unsigned i = 0; i < 14; ++i) p[i] = u(std::fabs(value(r)));
        p[12] = u(value(r)); p[13] = u(value(r));                   // thresholds may be negative
        p[14] = r.next() % 6; p[15] = r.next() % 4;                 // swing 0..5, twist 0..3 (incl. skip paths)
        for (unsigned body = 0; body < 2; ++body) {
            std::uint32_t* b = &w[45 + 44 * body];
            for (unsigned i = 0; i < 44; ++i) b[i] = u(value(r));
            quaternion(r, b, physical || r.next() % 2);
            if (physical) {
                basis_of(b, b + 16);
                for (unsigned i : {28u, 29u, 30u, 32u, 33u, 34u}) b[i] = u(std::fabs(f(b[i])) + (i == 28 || i == 32 || i == 33 ? 0.5f : 0.f));
            }
            b[7] = r.next();                                        // +28 reaction pointer (opaque)
            b[35] = (r.next() % 4 ? 4u : 0u) | (r.next() & ~4u & 0xFFu); // +140 state
            b[31] = u(std::fabs(value(r)));                         // +124 inverse mass
        }
        std::uint32_t* ctx = &w[133];
        for (unsigned i = 0; i < 44; ++i) ctx[i] = r.next();
        ctx[40] = r.next() % 2 ? u(1.f / 60.f) : u(std::fabs(value(r)) + 0.0078125f);
        for (auto x : w) put(out, x);
    }
    return out;
}
std::vector<std::uint8_t> evaluate(const std::vector<std::uint8_t>& in, JointBuildOps ops) {
    if (in.size() < 12 || std::memcmp(in.data(), "SK3JBD01", 8) != 0) throw std::runtime_error("Bad joint build corpus header");
    const std::uint32_t n = in[8] | (in[9] << 8) | (in[10] << 16) | (std::uint32_t(in[11]) << 24);
    if (in.size() != 12 + std::size_t(n) * in_words * 4) throw std::runtime_error("Bad joint build corpus length");
    auto out = header("SK3JBO01", n);
    for (std::uint32_t c = 0; c < n; ++c) {
        std::array<std::uint32_t, in_words> w;
        for (unsigned i = 0; i < in_words; ++i) w[i] = get(in, 12 + (std::size_t(c) * in_words + i) * 4);
        JointBuildInputs x;
        std::copy_n(w.begin(), 8, x.joint.begin()); x.joint_address = w[8];
        std::copy_n(w.begin() + 9, 20, x.frames.begin()); std::copy_n(w.begin() + 29, 16, x.parameters.begin());
        std::copy_n(w.begin() + 45, 44, x.body_a.begin()); std::copy_n(w.begin() + 89, 44, x.body_b.begin());
        std::copy_n(w.begin() + 133, 44, x.context.begin());
        for (auto word : build_joint_row_candidate(x, ops)) put(out, word);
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
        if (argc != 1) { std::cerr << "Usage: skate3_joint_build_tests [--export-corpus NEW | --evaluate-corpus[-rust-policy] IN NEW]\n"; return 2; }
        analytic(reference_joint_build_candidate(), reference_joint_candidate());
        analytic(rust_policy_joint_build_candidate(), rust_policy_joint_candidate());
        std::cout << "PASS " << checks << " joint-build checks (synthetic; not Xbox captures)\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << '\n'; return 1; }
}
