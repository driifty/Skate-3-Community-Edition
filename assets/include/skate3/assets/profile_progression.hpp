// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace skate3::assets {
class ProfileSave;
struct NativeChallengeStatusChunk;

// Data consumed by the retail Career tab (825B0AC0, 825B0380 and 825B06C8).
struct ProfileProgression {
    struct Unlock {
        std::uint32_t category{};
        std::string name;
    };
    struct Challenge {
        std::uint64_t id{};
        bool killable{};
    };
    struct Counts {
        int total{}, completed{}, killable{}, killed{};
    };
    struct Row {
        std::string title, icon;
        std::int16_t order{};
        std::uint64_t target{};
        bool milestone{};
        std::array<bool, 3> icons{};
        std::optional<Unlock> unlock;
        std::vector<Challenge> challenges;
        Counts counts(const NativeChallengeStatusChunk*) const;
    };
    Row overall_career, overall_challenges;
    std::vector<Row> rows;
    static ProfileProgression load(const std::filesystem::path& db_big);
    // Record an accepted offline result and its payouts in one profile write.
    bool record_offline_result(ProfileSave&, std::uint64_t id, unsigned tier) const;

private:
    struct Payout { std::uint32_t cash{}, board_sales{}; };
    std::unordered_map<std::uint64_t, std::array<Payout, 2>> payouts_;
};
}
