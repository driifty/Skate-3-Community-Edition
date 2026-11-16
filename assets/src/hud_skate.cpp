// SPDX-License-Identifier: GPL-3.0-only
// Original hud2/hudonlinevoting APT script API (see hud_skate.hpp). The movie draws everything.
#include "skate3/assets/hud_skate.hpp"
#include "skate3/assets/apt_script.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
namespace skate3::assets {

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
