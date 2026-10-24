#pragma once
#include "skate3/physics_probe.hpp"
#include <span>

namespace skate3::research {
using ContactWords=std::array<std::uint32_t,64>;
// A COMPILED native contact row, not the producer's uncompiled 256-byte record.
struct ContactOps {
    Binary32Ops vector;
    float (*negative_multiply_subtract)(float,float,float);
    bool (*greater_equal)(float,float);
};
ContactOps reference_contact_candidate();
struct ContactTrace {
    VectorWords position_error{},total_error{},candidate{};
    VectorWords static_low{},static_high{},dynamic_low{},dynamic_high{};
    VectorWords next{},change{};
};
// TU3 candidate Horus contact iteration 82AE2914..82AE2B88. The only contact
// record write is the four accumulated impulse words at +50. Both complete
// reaction buffers are updated in native order. Guest pointers stay opaque.
ContactTrace contact_iteration_candidate(ContactWords&,ReactionWords&,ReactionWords&,ContactOps);
struct ContactConstraint {
    ContactWords words{};
    std::size_t reaction_a{},reaction_b{};
};
// Exactly ONE contact pass: later rows observe prior writes. It does not run
// all iterations before joints/drives; caller owns family interleaving.
// Host bindings must reference distinct buffers; this is a host API restriction,
// not a claim that the native instruction loop checks pointer aliasing.
void solve_contact_pass(std::span<ContactConstraint>,std::span<ReactionWords>,ContactOps);

struct ContactOutput {ContactWords contact{};ReactionWords a{},b{};};
struct ContactSnapshot {
    Origin origin{};
    std::array<std::uint8_t,32> image_sha256{};
    ContactOutput input{},expected{};
};
ContactSnapshot read_contact_snapshot(const std::filesystem::path&);
ContactOutput replay_contact(const ContactSnapshot&,ContactOps);
std::vector<WordDifference> compare(const ContactOutput&,const ContactOutput&);
}
