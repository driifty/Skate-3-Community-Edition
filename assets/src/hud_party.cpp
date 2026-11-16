// SPDX-License-Identifier: GPL-3.0-only
// Original hud2/hudthrowmes, hud2/dpo and hud2/homscoring hosts (see hud_party.hpp). The movies draw and animate everything; these
// answer their natives and send the components' screen states.
#include "skate3/assets/hud_party.hpp"
#include "skate3/assets/crossbar_menu.hpp" // format_number (EA::Localizer FormatNumber, grouped)
#include <utility>

namespace skate3::assets {
namespace {
const std::vector<std::string> kNatives{"HUDComponents", "FELanguage", "Audio", "ScreenManager"};
}

// ---------------------------------------------------------------- hud2/hudthrowmes
HudThrowMesScreen::HudThrowMesScreen(std::shared_ptr<const AptMovieContext> movie) : RetailScreen(std::move(movie), "ThrowDownMessageHUD", kNatives) {
    waits_for_intro_ = false; // a HUD component: no IntroComplete handshake
}
std::uint32_t HudThrowMesScreen::message(int letters, bool skate_mode, bool local_player) {
    if (!is_open()) return 0;
    // 0x826692F8: data+12 (ShowSkateMessage's 3rd argument, default true) -> SetState(n), else SetState(n + 5) (1-Up's letters)
    set_state(skate_mode ? letters : letters + 5);
    if (skate_mode) return letters >= 5 ? 0x5221C726u : 0x4490DB56u;
    static constexpr std::uint32_t mine[3]{0xCB9624A4u, 0x59708C04u, 0xBB725A63u}, theirs[3]{0x806E8F25u, 0xA64002B7u, 0x29E6ED21u};
    if (letters < 1 || letters > 3) return 0;
    return (local_player ? mine : theirs)[letters - 1];
}
void HudThrowMesScreen::reset() { if (is_open()) set_state(-2); }

// ---------------------------------------------------------------- hud2/dpo
HudDpoScreen::HudDpoScreen(std::shared_ptr<const AptMovieContext> movie) : RetailScreen(std::move(movie), "DPOHUD", kNatives) {
    waits_for_intro_ = false;
}
void HudDpoScreen::show(bool on) {
    if (on == shown_) return;
    shown_ = on;
    if (!is_open()) return;
    if (on) { set_state(1); set_state(3); } // OnShow 0x82667758
    else set_state(2);                      // OnHide 0x82666FF0
}
void HudDpoScreen::set(Data d) {
    if (d == data_) return;
    data_ = std::move(d);
    if (shown_ && is_open()) set_state(3); // Update 0x82667880 -> 0x826677C0 (only while shown)
}
AptValue HudDpoScreen::global(std::string_view name) {
    if (name == "LeaderboardHUD_Height") return AptValue::of(leaderboard_height ? leaderboard_height() : 0.0);
    return RetailScreen::global(name);
}
std::optional<AptValue> HudDpoScreen::native(std::string_view object, std::string_view method, std::span<const AptValue>) {
    if (object != "HUDComponents") return std::nullopt;
    if (method == "DPO_GetParams")
        return array({AptValue::of(data_.text_a), AptValue::of(data_.text_b), AptValue::of(data_.title), AptValue::of(data_.icon), AptValue::of(data_.highlight)});
    if (method == "DPO_IsUsingTwoDPOs") return AptValue::of(false); // d+840: DPOUseSecondDPO, not called offline
    return std::nullopt;
}

// ---------------------------------------------------------------- hud2/homscoring
HudHomScoringScreen::HudHomScoringScreen(std::shared_ptr<const AptMovieContext> movie) : RetailScreen(std::move(movie), "HOMScoringHUD", kNatives) {
    waits_for_intro_ = false;
}
void HudHomScoringScreen::show(bool on) {
    if (on == shown_) return;
    shown_ = on;
    if (is_open()) set_state(on ? 1 : 2); // OnShow 0x82667450 / OnHide 0x82666FF0
}
void HudHomScoringScreen::set(Data d) {
    if (d == data_) return;
    data_ = std::move(d);
    if (shown_ && is_open()) set_state(3); // 0x82667498: UpdateScoring while shown
}
std::optional<AptValue> HudHomScoringScreen::native(std::string_view object, std::string_view method, std::span<const AptValue> args) {
    // UpdateScoring: mScore.mActual.label = "#" + FELanguage.GetLocalizedFormatNumberString(score, 1) (the movie adds the '#')
    if (object == "FELanguage" && method == "GetLocalizedFormatNumberString")
        return text(format_number(static_cast<std::int64_t>(args.empty() ? 0.0 : args[0].to_number())));
    if (object != "HUDComponents") return std::nullopt;
    if (method == "HOM_GetScore") return AptValue::of(data_.score);   // 0x8265FE70: d+12
    if (method == "HOM_GetMultiplier") return AptValue::of(0);         // 0x8265FED0: d+16, only zeroed
    if (method == "HOM_GetBonusScores") {                              // 0x8265FF30: 5 integers
        std::vector<AptValue> out;
        for (const int v : data_.bonus_scores) out.push_back(AptValue::of(v));
        return array(std::move(out));
    }
    if (method == "HOM_GetBonusData") {                                // 0x82660028: 5 floats, then 5 booleans (d+60.., never written)
        std::vector<AptValue> out;
        for (const double v : data_.bonus_data) out.push_back(AptValue::of(v));
        for (int i = 0; i < 5; ++i) out.push_back(AptValue::of(false));
        return array(std::move(out));
    }
    if (method == "HOM_GetBonusCollisionData")                         // 0x82660130: [cars d+68, DMOs d+76, d+84, pedestrians d+72, d+80]
        return array({AptValue::of(0), AptValue::of(0), AptValue::of(false), AptValue::of(0), AptValue::of(0)});
    if (method == "HOM_GetBonusCollisionScore")                        // 0x826601E8: cars, DMOs, pedestrians; [" "] for an empty list
        return array({array({AptValue::of(" ")}), array({AptValue::of(" ")}), array({AptValue::of(" ")})});
    return std::nullopt;
}
}
