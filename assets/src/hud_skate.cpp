// SPDX-License-Identifier: GPL-3.0-only
// Original hud2/hudthrowmes and hud2/hudonlinevoting APT script APIs (see hud_skate.hpp). The movies draw everything.
#include "skate3/assets/hud_skate.hpp"
#include "skate3/assets/apt_script.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
namespace skate3::assets {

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
