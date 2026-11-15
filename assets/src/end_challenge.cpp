// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/end_challenge.hpp"
#include "skate3/assets/apt_script.hpp"
#include <cstdio>
#include <array>

namespace skate3::assets {
EndMissionOption resolve_end_mission_option(EndMissionOption o, bool won) {
    if (o == EndMissionOption::ContinueRetry) return won ? EndMissionOption::Continue : EndMissionOption::Retry;
    if (o == EndMissionOption::RetryQuit) return won ? EndMissionOption::Retry : EndMissionOption::Quit;
    return o;
}
const char* end_mission_option_text(EndMissionOption o) {
    static constexpr std::array<const char*, 20> table{
        "ID_COMMON_CONTINUE", "ID_COMMON_RETRY", "ID_PARTYPLAY_REMATCH", "ID_MEDIA_VIEW_PHOTO_CAPS", "ID_REPLAY_EDITREPLAY",
        "ID_COMMON_SAVE_REPLAY_CAPS", "ID_ONLINE_SCORES_CAPS", "ID_DEMO_PHOTOCHALLENGE_VIEWPHOTO", "ID_COMMON_QUIT",
        "ID_COMMON_HIGHLIGHTREEL_CAPS", "ID_COMMON_UNKNOWN", "ID_COMMON_UNKNOWN", "ID_COMMON_UNKNOWN", "ID_COMMON_NEXT",
        "ID_COMMON_PREVIOUS", "ID_LOGBOOK_NOT_COMPLETED", "ID_PARTYPLAY_EXIT_GAME", "ID_PARTYPLAY_CHANGE_SETTINGS",
        "ID_COMMON_MORE_ACTIVITIES", "ID_COMMON_CHANGE_DIFFICULTY"};
    const auto i = static_cast<std::size_t>(o);
    return i < table.size() ? table[i] : "ID_COMMON_UNKNOWN";
}
EndChallengeScreen::EndChallengeScreen(std::shared_ptr<const AptMovieContext> movie, std::string name)
    : RetailScreen(std::move(movie), std::move(name), {"Mission", "Audio", "HUDComponents"}) {}
void EndChallengeScreen::setup(std::vector<EndMissionOption> slots, bool won, bool killed_it) {
    slots_ = std::move(slots);
    if (slots_.size() > 4) slots_.resize(4);
    won_ = won;
    killed_it_ = killed_it;
    choice_.reset();
}
bool EndChallengeScreen::on_input(FeInput input) {
    // FrontEndState_EndChallengeOptions::ReceiveInput 825F12E8: A / B / X pick option 0 / 1 / 2 (the glyphs AddItem
    // gave them). INFERRED: the FeInput select / back / option codes are the A / B / X buttons of the crossbar tables.
    int index = input == FeInput::select ? 0 : input == FeInput::back ? 1 : input == FeInput::option ? 2 : -1;
    if (index < 0) return false;
    int count = 0;
    while (count < static_cast<int>(slots_.size()) && slots_[count] != EndMissionOption::Unknown) ++count;
    if (index >= count) return false;
    const auto option = resolve_end_mission_option(slots_[index], won_);
    // Next / Previous page through the result tables (the round's results, then the final standings)
    if (option == EndMissionOption::Next && table_ + 1 < tables_.size()) { ++table_; set_state(6); return false; }
    if (option == EndMissionOption::Previous && table_ > 0) { --table_; set_state(6); return false; }
    choice_ = option;
    return true;
}
std::optional<AptValue> EndChallengeScreen::native(std::string_view object, std::string_view method, std::span<const AptValue> args) {
    if (object == "Mission") {
        if (method == "GetNumEndMissionOptions") {
            int count = 0;
            while (count < static_cast<int>(slots_.size()) && slots_[count] != EndMissionOption::Unknown) ++count;
            return AptValue::of(count);
        }
        if (method == "GetEndMissionOptionText") {
            const int i = args.empty() ? 0 : static_cast<int>(args[0].to_number());
            if (i < 0 || i >= static_cast<int>(slots_.size())) return AptValue::of("#");
            const auto o = resolve_end_mission_option(slots_[i], won_);
            if (o == EndMissionOption::Unknown) return AptValue::of("#");
            return AptValue::of(end_mission_option_text(o));
        }
        if (method == "Results_GetKilledIt") return AptValue::of(killed_it_);
        if (method == "GetWinState") return AptValue::of(won_);
        if (method == "GetEndMissionThrowDownType") return AptValue::of(throwdown_);
        if (method == "GetTitle") return AptValue::of(table_ < tables_.size() ? tables_[table_].title : std::string("#"));
    }
    if (object == "HUDComponents") { // the standings table (FrontEndState_LeaderBoard's active block)
        const EndChallengeTable* t = table_ < tables_.size() ? &tables_[table_] : nullptr;
        if (method == "Results_GetNumPlayers") return AptValue::of(t ? static_cast<int>(t->rows.size()) : 0);
        if (method == "Results_GetLayoutType") return AptValue::of(t ? t->type : 5);
        if (method == "Results_GetLeaderboardType") return AptValue::of(t ? t->group : 0);
        if (method == "Results_GetSelfRank") return AptValue::of(t ? t->self_rank : 0);
        if (method == "Results_GetThrowdownType") return AptValue::of(throwdown_);
        if (method == "Results_GetLeaderboardMainTitle") return AptValue::of(t ? t->title : std::string("#"));
        if (method == "Results_GetLeaderboardColTitle") {
            const auto column = args.empty() ? 0u : static_cast<std::size_t>(args[0].to_number());
            return AptValue::of(t && column < t->columns.size() ? t->columns[column] : std::string("#"));
        }
        if (method == "NumberToDistance") { // sMethod_NumberToDistance 826635F8 (HOST: one decimal, no unit conversion)
            char text[32];
            std::snprintf(text, sizeof text, "#%.1f", args.empty() ? 0. : static_cast<double>(args[0].to_number()));
            return AptValue::of(std::string(text));
        }
        if (method == "Results_GetLeaderboardDataBlock") { // 8 values per row, sorted by place
            std::vector<AptValue> block;
            if (t)
                for (std::size_t k = 0; k < t->rows.size(); ++k) {
                    const auto& row = t->rows[k];
                    block.push_back(AptValue::of(row.place));
                    block.push_back(AptValue::of(row.score));
                    block.push_back(AptValue::of(row.number));
                    block.push_back(AptValue::of(row.status.empty() ? std::string("#") : row.status));
                    block.push_back(AptValue::of(row.time.empty() ? std::string("#") : row.time));
                    block.push_back(AptValue::of(false));
                    block.push_back(AptValue::of(static_cast<int>(k)));
                    block.push_back(AptValue::of(row.name));
                }
            return AptValue::of(AptScript::make_array(std::move(block)));
        }
    }
    if (object == "Audio" && method == "PlaySound") { if (!args.empty()) sounds.push_back(args[0].to_string()); return AptValue{}; }
    return RetailScreen::native(object, method, args);
}
}
