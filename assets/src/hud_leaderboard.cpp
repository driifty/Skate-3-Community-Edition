// SPDX-License-Identifier: GPL-3.0-only
// Original hud2/leaderboardhud APT script API (see hud_leaderboard.hpp). The movie draws everything.
#include "skate3/assets/hud_leaderboard.hpp"

#include "skate3/assets/apt_script.hpp"
#include "skate3/assets/hud_timer.hpp"

#include <algorithm>
#include <cstdio>
#include <stdexcept>

namespace skate3::assets {

std::string leaderboard_hud_value(int menu_type, int value, float number) {
    char text[48];
    if (menu_type == 4) return "#" + timer_hud_text(number);                       // RankNameTime: BuildTimeFormatString
    if (menu_type == 6 || menu_type == 9 || menu_type == 10) {                       // float score / distance: "%.1f"
        std::snprintf(text, sizeof text, "#%.1f", static_cast<double>(number));
        return text;
    }
    // FormatNumber(int, true): a '#'-prefixed literal (INFERRED: thousands grouped with commas)
    std::string digits = std::to_string(value < 0 ? -static_cast<long long>(value) : static_cast<long long>(value));
    for (int at = static_cast<int>(digits.size()) - 3; at > 0; at -= 3) digits.insert(static_cast<std::size_t>(at), ",");
    return std::string("#") + (value < 0 ? "-" : "") + digits;
}

LeaderboardHudScreen::LeaderboardHudScreen(std::shared_ptr<const AptMovieContext> movie) : movie_(std::move(movie)) {
    if (!movie_) throw std::runtime_error("Original leaderboardhud movie missing");
    player_ = std::make_unique<AptPlayer>(movie_, this);
    player_->flush_actions();
    if (screen_.is_undefined()) screen_ = player_->variable(player_->root(), "screen");
    if (screen_.is_undefined()) throw std::runtime_error("Original leaderboardhud controller missing");
}
LeaderboardHudScreen::~LeaderboardHudScreen() = default;

void LeaderboardHudScreen::state(int n) {
    const AptValue args[] = {AptValue::of(n)};
    player_->call_method(screen_, "SetState", args);
    player_->flush_actions();
}

void LeaderboardHudScreen::set(std::optional<LeaderboardHudModel> model) {
    if (!model || model->rows.empty()) {
        if (shown_) { state(2); shown_ = false; player_->root().set_visible(false); }
        return;
    }
    // "dirty" (ranks, players, names, highlights, variant, type): SetupScreen + RefreshAll; a score alone: RefreshAll (state 5)
    bool dirty = !shown_ || model->menu_type != model_.menu_type || model->show_players != model_.show_players || model->variant != model_.variant ||
                 model->title != model_.title || model->rows.size() != model_.rows.size();
    bool scores = false;
    for (std::size_t i = 0; !dirty && i < model->rows.size(); ++i) {
        const auto& a = model->rows[i];
        const auto& b = model_.rows[i];
        dirty = a.rank != b.rank || a.name != b.name || a.highlight != b.highlight || a.slot != b.slot;
        scores = scores || a.value != b.value || a.number != b.number;
    }
    model_ = std::move(*model);
    if (!shown_) { player_->root().set_visible(true); state(1); shown_ = true; }
    if (dirty) { state(3); state(4); }
    else if (scores) state(5);
}

void LeaderboardHudScreen::update(double seconds) {
    const auto step = std::max(1u, player_->milliseconds_per_frame()) / 1000.;
    clock_ += std::max(0., seconds);
    for (int n = 0; clock_ >= step && n < 16; ++n) { clock_ -= step; player_->advance(); }
    if (shown_) player_->root().set_visible(true); // (as HudTimerScreen: the root's frame action hides it on a loop)
}

void LeaderboardHudScreen::render(std::vector<render::UiVertex>& v, std::vector<render::UiBatch>& b) const {
    if (shown_) player_->render(v, b);
}

const LeaderboardHudModel::Row* LeaderboardHudScreen::ranked(std::size_t k) const {
    const LeaderboardHudModel::Row* last = nullptr;
    for (const auto& row : model_.rows) {
        last = &row;
        if (row.rank == static_cast<int>(k) + 1) return &row;
    }
    return last;
}

AptValue LeaderboardHudScreen::global(std::string_view name) {
    for (const char* object : {"ScreenManager", "HUDComponents", "Mission", "FELeaderboard"})
        if (name == object) return AptValue::path("_global." + std::string(name));
    if (name == "Screen_EdgeOffset") return AptValue::of(apt_hud_edge_offset());
    return {};
}

AptValue LeaderboardHudScreen::get(const AptValue& object, std::string_view member) {
    if (object.text == "_global.ScreenManager") { // screenmanager.apt init, RECOVERED (see hud_central.cpp)
        if (member == "mColour_Red") return AptValue::of(0x97230B);
        if (member == "mColour_OffWhite") return AptValue::of(0xFFFEEC);
        if (member == "mColour_White") return AptValue::of(0xFFFFFF);
    }
    return AptHost::get(object, member);
}

AptValue LeaderboardHudScreen::invoke(const AptValue& object, std::string_view method, std::span<const AptValue> args) {
    if (object.text == "_global.ScreenManager" && method == "OnLoaded") { if (args.size() > 1) screen_ = args[1]; return {}; }
    if (object.text == "_global.ScreenManager") return {}; // IntroComplete / OutroComplete
    if (object.text == "_global.Mission" && method == "GetTitle") return AptValue::of("#" + model_.title);
    if (object.text == "_global.FELeaderboard" && method == "GetVoipStatus") return AptValue::of(std::string("invisible"));
    if (object.text == "_global.HUDComponents") {
        const auto players = static_cast<int>(model_.rows.size());
        if (method == "Leaderboard_GetSetupDataBlock")
            return AptValue::of(AptScript::make_array({AptValue::of(players), AptValue::of(0), AptValue::of(model_.menu_type),
                                                       AptValue::of(model_.variant.empty() ? std::string("#Unknown") : "#" + model_.variant),
                                                       AptValue::of(false), AptValue::of(false), AptValue::of(model_.show_players)}));
        if (method == "Leaderboard_GetLeaderboardNameBlock") {
            std::vector<AptValue> names;
            for (std::size_t k = 0; k < model_.rows.size(); ++k) names.push_back(AptValue::of("#" + ranked(k)->name));
            names.push_back(AptValue::of(std::string("#")));
            names.push_back(AptValue::of(std::string("#")));
            return AptValue::of(AptScript::make_array(std::move(names)));
        }
        if (method == "Leaderboard_GetLeaderboardDataBlock") {
            std::vector<AptValue> data;
            for (std::size_t k = 0; k < model_.rows.size(); ++k) {
                const auto& row = *ranked(k);
                data.push_back(AptValue::of(row.rank));
                data.push_back(AptValue::of(row.value));
                data.push_back(AptValue::of(leaderboard_hud_value(model_.menu_type, row.value, row.number)));
                data.push_back(AptValue::of(row.highlight));
                data.push_back(AptValue::of(false));                 // turn (party play)
                data.push_back(AptValue::of(0));                     // team + 1: none
                data.push_back(AptValue::of(static_cast<int>(k)));   // index in its column
                data.push_back(AptValue::of(row.slot));
            }
            for (int team = 0; team < 2; ++team) {
                data.push_back(AptValue::of(std::string("#0")));
                data.push_back(AptValue::of(team + 1));
                data.push_back(AptValue::of(false));
            }
            return AptValue::of(AptScript::make_array(std::move(data)));
        }
    }
    missing_.insert(object.text + "." + std::string(method));
    return {};
}

} // namespace skate3::assets
