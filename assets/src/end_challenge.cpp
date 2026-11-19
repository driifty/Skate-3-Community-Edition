// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/end_challenge.hpp"
#include "skate3/assets/apt_script.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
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
EndChallengeScreen::EndChallengeScreen(std::shared_ptr<const AptMovieContext> movie)
    : RetailScreen(std::move(movie), "EndChallengeSmall", {"Mission", "Audio"}) {}
void EndChallengeScreen::setup(std::vector<EndMissionOption> slots, bool won, bool killed_it) {
    slots_ = std::move(slots);
    if (slots_.size() > 4) slots_.resize(4);
    won_ = won;
    killed_it_ = killed_it;
    choice_.reset();
}
std::optional<EndMissionOption> EndChallengeScreen::option_for(FeInput input) const {
    // FrontEndState_EndChallengeOptions::ReceiveInput 825F12E8: A / B / X pick option 0 / 1 / 2 (the glyphs AddItem
    // gave them). INFERRED: the FeInput select / back / option codes are the A / B / X buttons of the crossbar tables.
    int index = input == FeInput::select ? 0 : input == FeInput::back ? 1 : input == FeInput::option ? 2 : -1;
    if (index < 0) return std::nullopt;
    int count = 0;
    while (count < static_cast<int>(slots_.size()) && slots_[count] != EndMissionOption::Unknown) ++count;
    if (index >= count) return std::nullopt;
    return resolve_end_mission_option(slots_[index], won_);
}
bool EndChallengeScreen::on_input(FeInput input) {
    choice_ = option_for(input);
    return choice_.has_value();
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
    }
    if (object == "Audio" && method == "PlaySound") { if (!args.empty()) sounds.push_back(args[0].to_string()); return AptValue{}; }
    return RetailScreen::native(object, method, args);
}

// ==== Party Play ==== versus results (challenge/throwdownresults)
ThrowdownResultsScreen::ThrowdownResultsScreen(std::shared_ptr<const AptMovieContext> movie)
    : RetailScreen(std::move(movie), "ThrowdownResults", {"Mission", "HUDComponents", "Audio"}) {
    waits_for_intro_ = false; // RECOVERED: the movie never calls ScreenManager.IntroComplete (its input is live once it is up)
}
void ThrowdownResultsScreen::setup(std::vector<EndMissionOption> slots, int throwdown_type, std::string title, std::vector<ThrowdownRow> rows, bool won) {
    slots_ = std::move(slots);
    if (slots_.size() > 3) slots_.resize(3);
    throwdown_ = throwdown_type;
    title_ = std::move(title);
    rows_ = std::move(rows);
    std::stable_sort(rows_.begin(), rows_.end(), [](const auto& a, const auto& b) { return a.rank < b.rank; }); // sub_8266BA50
    won_ = won;
    choice_.reset();
}
std::optional<EndMissionOption> ThrowdownResultsScreen::option_for(FeInput input) const {
    const int index = input == FeInput::select ? 0 : input == FeInput::back ? 1 : input == FeInput::option ? 2 : -1;
    if (index < 0 || index >= static_cast<int>(slots_.size()) || slots_[static_cast<std::size_t>(index)] == EndMissionOption::Unknown) return std::nullopt;
    return resolve_end_mission_option(slots_[static_cast<std::size_t>(index)], won_);
}
bool ThrowdownResultsScreen::on_input(FeInput input) {
    choice_ = option_for(input);
    return choice_.has_value();
}
std::optional<AptValue> ThrowdownResultsScreen::native(std::string_view object, std::string_view method, std::span<const AptValue> args) {
    static const bool trace = [] { char* e = nullptr; std::size_t n = 0; const bool on = _dupenv_s(&e, &n, "SKATE3_TRACE_THROWDOWN") == 0 && e; std::free(e); return on; }();
    if (trace) std::fprintf(stderr, "THROWDOWN native %.*s.%.*s\n", static_cast<int>(object.size()), object.data(), static_cast<int>(method.size()), method.data());
    if (object == "Mission") {
        if (method == "GetEndMissionThrowDownType") return AptValue::of(throwdown_);
        if (method == "GetWinState") return AptValue::of(won_);
        if (method == "GetTitle") return AptValue::of(title_.empty() ? std::string("#") : title_);
        if (method == "GetNumEndMissionOptions") return AptValue::of(static_cast<int>(slots_.size()));
        if (method == "GetEndMissionOptionText") {
            const int i = args.empty() ? 0 : static_cast<int>(args[0].to_number());
            if (i < 0 || i >= static_cast<int>(slots_.size())) return AptValue::of("#");
            return AptValue::of(end_mission_option_text(resolve_end_mission_option(slots_[static_cast<std::size_t>(i)], won_)));
        }
    }
    if (object == "HUDComponents") {
        if (method == "Results_GetNumPlayers") return AptValue::of(static_cast<int>(rows_.size()));
        if (method == "Results_GetSelfRank") {
            for (const auto& r : rows_) if (r.local) return AptValue::of(r.rank);
            return AptValue::of(1);
        }
        if (method == "Results_GetLeaderboardDataBlock") {
            std::vector<AptValue> items;
            for (std::size_t i = 0; i < rows_.size(); ++i) {
                const auto& r = rows_[i];
                items.push_back(AptValue::of(r.rank));
                items.push_back(AptValue::of("#" + std::to_string(r.value)));
                items.push_back(AptValue::of(r.fvalue));
                items.push_back(AptValue::of(std::string("#")));
                items.push_back(AptValue::of(std::string("#-:--")));
                items.push_back(AptValue::of(r.local));
                items.push_back(AptValue::of(static_cast<int>(i)));
                items.push_back(AptValue::of("#" + r.name));
            }
            return AptValue::of(AptScript::make_array(std::move(items)));
        }
    }
    if (object == "Audio" && method == "PlaySound") { if (!args.empty()) sounds.push_back(args[0].to_string()); return AptValue{}; }
    return RetailScreen::native(object, method, args);
}
}
