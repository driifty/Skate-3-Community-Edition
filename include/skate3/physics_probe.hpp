#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

// Isolated research kernels, deliberately not a complete physics step.
namespace skate3::research {
using BodyWords = std::array<std::uint32_t,44>;
using ReactionWords = std::array<std::uint32_t,16>;
using SimulationWords = std::array<std::uint32_t,44>;
using InertiaWords = std::array<std::uint32_t,10>;
using VectorWords = std::array<std::uint32_t,4>;

// Explicit numerical dependency: no implicit host replacement for Xenon math.
// This backend does NOT emulate VSCR/FPSCR, denormals, NaN payloads or estimates.
struct Binary32Ops {
    float (*add)(float,float);
    float (*multiply)(float,float);
    float (*fused_multiply_add)(float,float,float);
};
Binary32Ops host_ieee_candidate();

struct PrefixResult {
    VectorWords linear_displacement{}; // v8 at 82AE6664
    VectorWords angular_displacement{}; // v7 at 82AE6664
    VectorWords orientation_displacement{}; // v13 at 82AE6664
};
// 82AE6598..82AE6660: mutates position XYZ only. Does NOT update velocity,
// orientation, contacts or reactions. Simulation time step is supplied at A0.
PrefixResult displacement_prefix(BodyWords&, const ReactionWords&,
                                 const SimulationWords&, Binary32Ops);
// 82AE6958..82AE69A4: squares are the cap-selected f12/f13 values, NOT a new
// dot product. Mutates previous-energy at 9C and cooldown counter at AC only.
void sleep_tail(BodyWords&, const InertiaWords&, const SimulationWords&,
                std::uint32_t angular_squared, std::uint32_t linear_squared,
                Binary32Ops);

enum class Kernel : std::uint32_t { displacement_prefix=1, sleep_tail=2, body_update=3 };
enum class Origin : std::uint32_t { synthetic=0, external_unverified=1 };
struct ProbeOutput {
    BodyWords body{};
    PrefixResult prefix{}; // all zero for sleep_tail and complete body_update
    ReactionWords reactions{}; // complete body-update output; zero/unused for v1
};
struct Snapshot {
    Kernel kernel{};
    Origin origin{};
    std::array<std::uint8_t,32> image_sha256{};
    BodyWords body{};
    ReactionWords reactions{};
    SimulationWords simulation{};
    InertiaWords inertia{};
    std::uint32_t angular_squared{}, linear_squared{};
    ProbeOutput expected{};
};
// Strict bounded, versioned mixed-endian format; see research/SNAPSHOTS.md.
Snapshot read_snapshot(const std::filesystem::path&);
ProbeOutput replay(const Snapshot&, Binary32Ops);
struct WordDifference {
    std::uint32_t output_word{}, expected{}, actual{};
};
std::vector<WordDifference> compare(const ProbeOutput&, const ProbeOutput&);
}
