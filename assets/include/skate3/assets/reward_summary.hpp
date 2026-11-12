// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/assets/retail_screen.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace skate3::assets {
// The post-challenge rewards screen: screens/unlock/unlockoverlay (fedata.big), driven by the native FERewardSummary object
// (TU3 FE binding table names, RECOVERED: GetTimerValue, GetPrevBoardSaleMilestone, GetNextBoardSaleMilestone,
// GetOnlineBoardSalesReward, GetOwnedBoardSalesReward, GetKilledBoardSalesReward, GetTotalBoardSales, GetUnlockCategoryNames,
// GetUnlockCategoryIDs, GetUnlocksInCategory, IsCategoryShownAsList). The movie animates the board-sales bar from the previous
// total to the new one, the Owned / Killed bonus rows and the next board-sales milestone.
struct RewardSummaryModel {
    std::uint32_t total_before = 0;   // RewardData board sales before this challenge's payout
    std::uint32_t owned_reward = 0;   // first-completion block (0xBB024AB8 scalar 1)
    std::uint32_t killed_reward = 0;  // tier-1 upgrade block (0x88712759 scalar 1)
    std::uint32_t online_reward = 0;  // online bonus (not ported: 0)
    // The board-sales milestones (RECOVERED: milestone_01..05 / final kind-0 trigger values).
    std::array<std::uint32_t, 6> milestones{15000, 50000, 100000, 300000, 600000, 1000000};
    std::uint32_t total() const { return total_before + owned_reward + killed_reward + online_reward; }
};

class RewardSummaryScreen final : public RetailScreen {
public:
    explicit RewardSummaryScreen(std::shared_ptr<const AptMovieContext>);
    void setup(RewardSummaryModel model) { model_ = model; }
    bool done() const { return done_; }
    std::vector<std::string> sounds; // Audio.PlaySound cue names, drained by the host
protected:
    void on_prepare() override { done_ = false; }
    void on_open() override;
    bool on_input(FeInput) override;
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    RewardSummaryModel model_;
    bool done_ = false;
};
}
