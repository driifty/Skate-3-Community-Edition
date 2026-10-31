// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>
namespace skate3::assets {
// TU3 Observatory::ChallengeStatusData v3, Save82C1CF98/Load82C1D260.
// Preserve unknown list meanings and raw score bits; not a whole career save.
struct NativeChallengeScore {
    std::uint64_t challenge_id{};
    std::uint32_t value_bits{};
    bool operator==(const NativeChallengeScore&) const = default;
};
struct NativeChallengeStatusChunk {
    static constexpr std::uint32_t tag=0xcf5ea754u,version=3;
    std::uint32_t reserved_header{};
    std::array<std::uint64_t,512> initial_ids{}; // Native object+4.
    std::array<std::array<std::uint64_t,1024>,2> status_ids{}; //+14,+24.
    std::array<std::uint64_t,1024> auxiliary_ids{}; //+34.
    std::array<NativeChallengeScore,1024> scores{}; //+44 tree.
    std::array<std::uint64_t,512> trailing_ids{}; //+60.
    // Native82C1D988 returns0/1 for matching lists,2 for absence.
    unsigned prior_status(std::uint64_t challenge_id) const;
    // Native82C1D878 mutation; tier is the original list index0/1.
    // Higher tiers replace lower ones. Extra flag records auxiliary membership.
    // Zero IDs/invalid tiers are rejected; capacity errors leave all lists intact.
    bool record_result(std::uint64_t challenge_id,unsigned tier,bool auxiliary=false);
    bool operator==(const NativeChallengeStatusChunk&) const = default;
};
NativeChallengeStatusChunk read_native_challenge_status_chunk(const std::filesystem::path&);
void write_native_challenge_status_chunk(const std::filesystem::path&,const NativeChallengeStatusChunk&);
std::vector<std::uint8_t> replace_native_profile_challenge_status(std::span<const std::uint8_t>,const NativeChallengeStatusChunk&);
// Reads the original nested component without mapping it to host mission flags.
NativeChallengeStatusChunk decode_native_profile_challenge_status(std::span<const std::uint8_t>);
NativeChallengeStatusChunk decode_native_challenge_status_chunk(std::span<const std::uint8_t>);
std::vector<std::uint8_t> encode_native_challenge_status_chunk(const NativeChallengeStatusChunk&);
}
