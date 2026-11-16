// SPDX-License-Identifier: GPL-3.0-only
// Original hud2/hudabd and hud2/hudthrowmes APT script APIs (see hud_skate.hpp). The movies draw everything.
#include "skate3/assets/hud_skate.hpp"
#include "skate3/assets/apt_script.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
namespace skate3::assets {

// ---------------------------------------------------------------- hud2/hudabd
HudAbdScreen::HudAbdScreen(std::shared_ptr<const AptMovieContext> movie) : movie_(std::move(movie)) {
    if (!movie_) throw std::runtime_error("Original hudabd movie missing");
    player_ = std::make_unique<AptPlayer>(movie_, this);
    player_->flush_actions();
    if (screen_.is_undefined()) screen_ = player_->variable(player_->root(), "screen");
    if (screen_.is_undefined()) throw std::runtime_error("Original hudabd controller missing");
    player_->root().set_visible(false);
}
HudAbdScreen::~HudAbdScreen() = default;
void HudAbdScreen::state(int n) {
    const AptValue args[] = {AptValue::of(n)};
    player_->call_method(screen_, "SetState", args);
    player_->flush_actions();
}
void HudAbdScreen::set(const Data& data) {
    if (data == data_) return;
    const Data before = std::exchange(data_, data);
    if (!shown_) return;
    // ABDHUD::Update 826675E0: the dirty parts in this order
    if (before.list != data_.list) state(4);
    if (before.set != data_.set) state(5);
    if (before.copy != data_.copy) state(6);
    if (before.list_visible != data_.list_visible) state(data_.list_visible ? 7 : 8);
    if (before.gesture_visible != data_.gesture_visible) state(data_.gesture_visible ? 100 : 101);
}
void HudAbdScreen::show(bool on) {
    if (on == shown_) return;
    if (on) {
        player_->root().set_visible(true); // the ScreenManager shows a loaded screen's clip (as the leaderboard HUD)
        shown_ = true;
        state(1); // Show(true) + UpdateAll
        state(data_.list_visible ? 7 : 8);
        state(data_.gesture_visible ? 100 : 101);
    } else {
        state(2);
        shown_ = false;
        player_->root().set_visible(false);
    }
}
void HudAbdScreen::update(double seconds) {
    const auto step = std::max(1u, player_->milliseconds_per_frame()) / 1000.;
    clock_ += std::max(0., seconds);
    for (int n = 0; clock_ >= step && n < 16; ++n) { clock_ -= step; player_->advance(); }
    if (shown_) player_->root().set_visible(true);
}
void HudAbdScreen::render(std::vector<render::UiVertex>& v, std::vector<render::UiBatch>& b) const { if (shown_) player_->render(v, b); }
AptValue HudAbdScreen::global(std::string_view name) {
    for (const char* object : {"ScreenManager", "HUDComponents", "FELanguage", "Audio", "Tricks"})
        if (name == object) return AptValue::path("_global." + std::string(name));
    if (name == "Screen_EdgeOffset") return AptValue::of(apt_hud_edge_offset());
    if (name.starts_with("FE_SOUND_")) return AptValue::of(std::string(name)); // the cue name, as hud_countdown.cpp (INFERRED)
    return {};
}
AptValue HudAbdScreen::invoke(const AptValue& object, std::string_view method, std::span<const AptValue> args) {
    const auto array = [](std::vector<AptValue> items) { return AptValue::of(AptScript::make_array(std::move(items))); };
    const auto item = [&](const Trick& t) { return array({AptValue::of(t.name), AptValue::of(t.gesture), AptValue::of(t.spin)}); };
    if (object.text == "_global.ScreenManager" && method == "OnLoaded") { if (args.size() > 1) screen_ = args[1]; return {}; }
    if (object.text == "_global.HUDComponents") {
        if (method == "ABD_GetNumTricksInList") return AptValue::of(static_cast<double>(data_.list.size()));
        if (method == "ABD_GetTrickHalNames") { // N names, then N spins
            std::vector<AptValue> items;
            for (const auto& t : data_.list) items.push_back(AptValue::of(t.name));
            for (const auto& t : data_.list) items.push_back(AptValue::of(t.spin));
            return array(std::move(items));
        }
        if (method == "ABD_GetTrickSetData") return item(data_.set);
        if (method == "ABD_GetTricCopyData") return item(data_.copy);
        if (method == "ABD_GetMoveToUpperPosition") return AptValue::of(false); // INFERRED default: the lower position
        if (method == "PlayerStance_IsRegular") return AptValue::of(true);
    }
    if (object.text == "_global.Tricks" && method == "IsStanceTrickGesturesFlipped") return AptValue::of(false);
    if (object.text == "_global.FELanguage") {
        if (method == "GetLanguage") return AptValue::of("english");
        if (method == "GetLocalizedFormatString") { // (id, 0): the name's text, to which the movie appends " " + spin
            const std::string id = args.empty() ? std::string() : args[0].to_string();
            if (!id.empty() && id.front() == '#') return AptValue::of(id.substr(1));
            return AptValue::of(localize && id.starts_with("ID_") ? localize(id) : id);
        }
    }
    if (object.text == "_global.Audio" && method == "PlaySound") { if (!args.empty()) sounds.push_back(args[0].to_string()); return {}; }
    missing_.insert(object.text + "." + std::string(method));
    return {};
}

// ---------------------------------------------------------------- hud2/hudthrowmes
HudThrowMessageScreen::HudThrowMessageScreen(std::shared_ptr<const AptMovieContext> movie) : movie_(std::move(movie)) {
    if (!movie_) throw std::runtime_error("Original hudthrowmes movie missing");
    player_ = std::make_unique<AptPlayer>(movie_, this);
    player_->flush_actions();
    if (screen_.is_undefined()) screen_ = player_->variable(player_->root(), "screen");
    if (screen_.is_undefined()) throw std::runtime_error("Original hudthrowmes controller missing");
    player_->root().set_visible(false);
}
HudThrowMessageScreen::~HudThrowMessageScreen() = default;
void HudThrowMessageScreen::state(int n) {
    const AptValue args[] = {AptValue::of(n)};
    player_->call_method(screen_, "SetState", args);
    player_->flush_actions();
}
void HudThrowMessageScreen::show(bool on) {
    if (on == shown_) return;
    shown_ = on;
    player_->root().set_visible(on);
    state(on ? -1 : -2); // Show / Hide (-2 does nothing in the movie: the host stops drawing)
    if (!on) played_ = false;
}
// Update 82669468 -> Refresh 826692F8: sent for a dirty message whether or not the component was shown (the movie's SetState
// shows the screen itself for every state but -2).
void HudThrowMessageScreen::message(int letters, bool skate_mode, bool local) {
    shown_ = true;
    player_->root().set_visible(true);
    state(skate_mode ? letters : letters + 5);
    played_ = true;
    // The component's own cue after the state (GlobalFEPlaySound by the fe record's key half): S.K.A.T.E. letters 1..4 and the
    // fifth; 1-Up's three letters, one set when the letter is the local player's (the data's flag) and one when it is not.
    static constexpr std::uint32_t one_up_local[] = {0xCB9624A4u, 0x59708C04u, 0xBB725A63u}, one_up_other[] = {0x806E8F25u, 0xA64002B7u, 0x29E6ED21u};
    std::uint32_t cue = 0;
    if (skate_mode) cue = letters >= 5 ? 0x5221C726u : 0x4490DB56u;
    else if (letters >= 1 && letters <= 3) cue = (local ? one_up_local : one_up_other)[letters - 1];
    if (cue) {
        char text[32];
        std::snprintf(text, sizeof text, "FE sound 0x%08X", cue);
        sounds.emplace_back(text);
    }
}
void HudThrowMessageScreen::update(double seconds) {
    const auto step = std::max(1u, player_->milliseconds_per_frame()) / 1000.;
    clock_ += std::max(0., seconds);
    for (int n = 0; clock_ >= step && n < 16; ++n) { clock_ -= step; player_->advance(); }
    if (shown_) player_->root().set_visible(true);
}
// Nothing is drawn before the first letter: the movie's holder sits on its first frame until a message plays it.
void HudThrowMessageScreen::render(std::vector<render::UiVertex>& v, std::vector<render::UiBatch>& b) const { if (shown_ && played_) player_->render(v, b); }
AptValue HudThrowMessageScreen::global(std::string_view name) {
    for (const char* object : {"ScreenManager", "Audio", "FELanguage"})
        if (name == object) return AptValue::path("_global." + std::string(name));
    if (name == "Screen_EdgeOffset") return AptValue::of(apt_hud_edge_offset());
    if (name.starts_with("FE_SOUND_")) return AptValue::of(std::string(name));
    return {};
}
AptValue HudThrowMessageScreen::invoke(const AptValue& object, std::string_view method, std::span<const AptValue> args) {
    if (object.text == "_global.ScreenManager" && method == "OnLoaded") { if (args.size() > 1) screen_ = args[1]; return {}; }
    if (object.text == "_global.FELanguage" && method == "GetLanguage") return AptValue::of("english");
    if (object.text == "_global.Audio" && method == "PlaySound") { if (!args.empty()) sounds.push_back(args[0].to_string()); return {}; }
    missing_.insert(object.text + "." + std::string(method));
    return {};
}

// ---------------------------------------------------------------- hud2/hudonlinevoting
HudVotingScreen::HudVotingScreen(std::shared_ptr<const AptMovieContext> movie) : movie_(std::move(movie)) {
    if (!movie_) throw std::runtime_error("Original hudonlinevoting movie missing");
    player_ = std::make_unique<AptPlayer>(movie_, this);
    player_->flush_actions();
    // the controller is the root's `screen` (screen = new hudonlinevoting(this)); OnLoaded's second argument is the clip here
    if (const auto controller = player_->variable(player_->root(), "screen"); !controller.is_undefined()) screen_ = controller;
    if (screen_.is_undefined()) throw std::runtime_error("Original hudonlinevoting controller missing");
}
HudVotingScreen::~HudVotingScreen() = default;
void HudVotingScreen::state(int n) {
    const AptValue args[] = {AptValue::of(n)};
    player_->call_method(screen_, "SetState", args);
    player_->flush_actions();
}
void HudVotingScreen::show(bool on) {
    if (on == shown_) return;
    shown_ = on;
    used_ = true;
    if (on) {
        vote_ = 1;      // StartVoting: OK again, dirty
        state(1);
        state(3 + vote_);
    } else {
        state(2);       // "hudoutro": the movie hides its root when it ends
    }
}
void HudVotingScreen::set_vote(int score) {
    score = std::clamp(score, 0, 3);
    if (!shown_ || score == vote_) return;
    vote_ = score;
    state(3 + vote_);
}
void HudVotingScreen::update(double seconds) {
    const auto step = std::max(1u, player_->milliseconds_per_frame()) / 1000.;
    clock_ += std::max(0., seconds);
    for (int n = 0; clock_ >= step && n < 16; ++n) { clock_ -= step; player_->advance(); }
}
// The movie shows and hides its own root (the intro's and the outro's frame actions), so it is drawn once it was used.
void HudVotingScreen::render(std::vector<render::UiVertex>& v, std::vector<render::UiBatch>& b) const { if (used_) player_->render(v, b); }
AptValue HudVotingScreen::global(std::string_view name) {
    if (name == "ScreenManager") return AptValue::path("_global.ScreenManager");
    if (name == "Screen_EdgeOffset") return AptValue::of(apt_hud_edge_offset());
    return {};
}
AptValue HudVotingScreen::invoke(const AptValue& object, std::string_view method, std::span<const AptValue> args) {
    if (object.text == "_global.ScreenManager" && method == "OnLoaded") { if (args.size() > 1) screen_ = args[1]; return {}; }
    missing_.insert(object.text + "." + std::string(method));
    return {};
}
}
