// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/reward_summary.hpp"
#include "skate3/assets/crossbar_menu.hpp"
#include <algorithm>

namespace skate3::assets {
RewardSummaryScreen::RewardSummaryScreen(std::shared_ptr<const AptMovieContext> movie)
    : RetailScreen(std::move(movie), "UnlockOverlay", {"FERewardSummary", "Mission", "coremenu", "Audio", "FELanguage"}) {}
void RewardSummaryScreen::on_open() {
    // INFERRED entry: the screen manager's SetState(1) (the intro) as for the other single-state overlays; the movie then runs its own
    // bar / bonus / unlock animation chain (NextAnimation).
    set_state(1);
}
bool RewardSummaryScreen::on_input(FeInput input) {
    // The movie's button row: ID_COMMON_CONTINUE (A). INFERRED: A closes the overlay.
    if (input == FeInput::select || input == FeInput::back) { done_ = true; return true; }
    return RetailScreen::on_input(input);
}
std::optional<AptValue> RewardSummaryScreen::native(std::string_view object, std::string_view method, std::span<const AptValue> args) {
    const auto before = model_.total_before;
    if (object == "FERewardSummary") {
        if (method == "GetTotalBoardSales") return AptValue::of(static_cast<double>(model_.total()));
        if (method == "GetOwnedBoardSalesReward") return AptValue::of(static_cast<double>(model_.owned_reward));
        if (method == "GetKilledBoardSalesReward") return AptValue::of(static_cast<double>(model_.killed_reward));
        if (method == "GetOnlineBoardSalesReward") return AptValue::of(static_cast<double>(model_.online_reward));
        // INFERRED: the milestone the bar starts from (the highest one reached before this payout, 0 for none) and the next one.
        if (method == "GetPrevBoardSaleMilestone") {
            std::uint32_t prev = 0;
            for (auto m : model_.milestones) if (m <= before) prev = m;
            return AptValue::of(static_cast<double>(prev));
        }
        if (method == "GetNextBoardSaleMilestone") {
            for (auto m : model_.milestones) if (m > before) return AptValue::of(static_cast<double>(m));
            return AptValue::of(static_cast<double>(model_.milestones.back()));
        }
        if (method == "GetTimerValue") return AptValue::of(0.0);
        // Unlock lists: not ported (the reward unlocks are only logged), so the movie takes its "No Unlocks" path.
        if (method == "GetUnlockCategoryNames" || method == "GetUnlockCategoryIDs") return array({});
        if (method == "GetUnlocksInCategory") return array({});
        if (method == "IsCategoryShownAsList") return AptValue::of(true);
    }
    if (object == "Mission" && (method == "GetIsOnlineMission" || method == "GetIsRankedMission" || method == "GetIsInTeamChallenge"))
        return AptValue::of(false);
    if (object == "coremenu" && method == "GetProgressionData") { // [milestone, count, start, goal, board sales] (crossbar_menu.hpp)
        int index = 0;
        for (auto m : model_.milestones) if (m <= before) ++index; // the bar's milestone (prev / next are relative to the total before)
        const auto start = index == 0 ? 0u : model_.milestones[static_cast<std::size_t>(index - 1)];
        const auto goal = model_.milestones[static_cast<std::size_t>(std::min<int>(index, 5))];
        return array({AptValue::of(index), AptValue::of(6), AptValue::of(static_cast<double>(start)), AptValue::of(static_cast<double>(goal)),
                      AptValue::of(static_cast<double>(model_.total()))});
    }
    if (object == "FELanguage" && method == "GetLocalizedFormatNumberString" && !args.empty()) {
        auto n = static_cast<long long>(args[0].to_number());
        std::string digits = std::to_string(n < 0 ? -n : n), out;
        for (std::size_t i = 0; i < digits.size(); ++i) { if (i && (digits.size() - i) % 3 == 0) out += ','; out += digits[i]; }
        if (n < 0) out = "-" + out;
        return text(std::u16string(out.begin(), out.end()));
    }
    if (object == "FELanguage" && method == "GetLocalizedFormatStringCustom" && !args.empty()) { // (key, values...)
        std::vector<std::u16string> values;
        // The movie passes its values as one array (ID_CROSSBAR_BOARD_SALES_MILESTONE "{0:d}/{1:d}" got "2,6"): split it.
        for (std::size_t i = 1; i < args.size(); ++i) {
            const auto v = args[i].to_string();std::size_t at = 0;
            while (true) { const auto comma = v.find(',', at); const auto part = v.substr(at, comma - at); values.emplace_back(part.begin(), part.end()); if (comma == std::string::npos) break; at = comma + 1; }
        }
        const auto key = args[0].to_string();
        return text(u"#" + format_custom(localize ? localize(key) : std::u16string(key.begin(), key.end()), values));
    }
    if (object == "Audio" && method == "PlaySound") { if (!args.empty()) sounds.push_back(args[0].to_string()); return AptValue{}; }
    return RetailScreen::native(object, method, args);
}
}
