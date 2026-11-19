// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/loading_screen.hpp"
#include "skate3/assets/apt_script.hpp"
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <stdexcept>

namespace skate3::assets {

LoadingScreen::LoadingScreen(std::shared_ptr<const AptMovieContext> movie, std::shared_ptr<const AptMovieContext> wheel) : context_(std::move(movie)), wheel_context_(std::move(wheel)) {
    if (!context_) throw std::runtime_error("Original loading screen movie missing");
    restart();
}
LoadingScreen::~LoadingScreen() = default;

void LoadingScreen::restart() {
    screen_ = {};
    player_.reset();
    ready_ = populated_ = outro_done_ = false;
    clock_ = 0;
    player_ = std::make_unique<AptPlayer>(context_, this);
    player_->hud_colours = false; // HOST mod: loading screens keep the retail colours (the HUD colour picker skips them)
    if (screen_.is_undefined()) screen_ = player_->variable(player_->root(), "screen");
    player_->root().goto_label("intro", true); // ScreenManager.OnLoaded -> gotoAndPlay("intro")
    player_->flush_actions();
    wheel_player_.reset();
    if (wheel_context_) { // ScreenManager shows the loading tag: autosave.Load_EnableTag(true)
        wheel_player_ = std::make_unique<AptPlayer>(wheel_context_, this);
        wheel_player_->hud_colours = false;
        const AptValue tag = wheel_player_->variable(wheel_player_->root(), "loadtag");
        const AptValue args[] = {AptValue::of(true)};
        // The control publishes Load_EnableTag(true) as a _global function; its body is autosave.mThis.SetLoadingVisible(true), called here on the instance.
        wheel_player_->call_method(tag, "SetLoadingVisible", args);
        wheel_player_->flush_actions();
    }
}

AptValue LoadingScreen::global(std::string_view name) {
    for (const char* object : {"ScreenManager", "TipsLoader", "Game", "Audio", "FELanguage"})
        if (name == object) return AptValue::path("_global." + std::string(name));
    if (name == "Screen_EdgeOffset") return AptValue::of(apt_screen_edge_offset());
    return {};
}

AptValue LoadingScreen::invoke(const AptValue& object, std::string_view method, std::span<const AptValue> args) {
    const auto arg = [&](std::size_t i) { return i < args.size() ? args[i] : AptValue{}; };
    if (object.text == "_global.ScreenManager") {
        if (method == "OnLoaded") { screen_ = arg(1); if (screen_.object) screen_.object->props["Id"] = AptValue::of(1); return {}; }
        if (method == "IntroComplete") { ready_ = true; return {}; }
        if (method == "OutroComplete") { outro_done_ = true; return {}; }
    }
    if (object.text == "_global.Audio") return {};
    if (method == "GetPlatform") return AptValue::path("_global.Platform_XBOX360"); // autosave.apt shows its Xbox 360 wheel
    if (object.text == "_global.TipsLoader" && method == "IsStatsEnabled") return AptValue::of(!stats_.empty());
    if (object.text == "_global.TipsLoader" && method == "GetStats") {
        std::vector<AptValue> rows;
        const double request = arg(0).to_number();
        const auto count = static_cast<unsigned>(std::isfinite(request) ? std::clamp(request, 1.0, 65.0) : 1.0);
        for (unsigned i = 0; i < count; ++i) {
            const auto [name, value] = i < stats_.size() ? stats_[i] : StatsRows::value_type{};
            rows.push_back(AptValue::of(AptScript::make_array({AptValue::of(name), AptValue::of(value)})));
        }
        return AptValue::of(AptScript::make_array(std::move(rows)));
    }
    // TipsLoader.Is*Enabled: the native tip selection is not ported; every other module stays off.
    if (object.text == "_global.TipsLoader" && method.starts_with("Is") && method.ends_with("Enabled")) return AptValue::of(false);
    missing_.push_back(object.text + "." + std::string(method));
    return {};
}

void LoadingScreen::update(double seconds) {
    const double step = std::max(1u, player_->milliseconds_per_frame()) / 1000.0;
    clock_ += seconds;
    for (int n = 0; clock_ >= step && n < 16; ++n) { clock_ -= step; player_->advance(); if (wheel_player_) wheel_player_->advance(); }
    if (ready_ && !populated_) { // tiploader::SetState(kState_Populate = 1)
        const AptValue args[] = {AptValue::of(1)};
        player_->call_method(screen_, "SetState", args);
        player_->flush_actions();
        populated_ = true;
    }
}

void LoadingScreen::settle() {
    for (int n = 0; n < 400 && !(ready_ && populated_); ++n) update(1.0 / 60.0);
    for (int n = 0; n < 40; ++n) update(1.0 / 60.0);
}

void LoadingScreen::begin_outro() {
    const AptValue args[] = {AptValue::of(2)};
    player_->call_method(screen_, "SetState", args);
    player_->root().goto_label("outro", true);
    player_->flush_actions();
    outro_done_ = false;
}

void LoadingScreen::render(std::vector<render::UiVertex>& vertices, std::vector<render::UiBatch>& batches) const {
    player_->render(vertices, batches);
    if (wheel_player_ && wheel_visible_) wheel_player_->render(vertices, batches);
}
void LoadingScreen::render_black_transition(std::vector<render::UiVertex>& vertices,std::vector<render::UiBatch>& batches) const {
    batches.push_back({static_cast<std::uint32_t>(vertices.size()),6,false});
    for(const auto xy:std::array<std::array<float,2>,6>{{{-1,-1},{1,-1},{1,1},{-1,-1},{1,1},{-1,1}}}){
        render::UiVertex v;v.position[0]=xy[0];v.position[1]=xy[1];v.colour[0]=v.colour[1]=v.colour[2]=0;v.texture=0xffffffffu;vertices.push_back(v);
    }
    if(wheel_player_&&wheel_visible_)wheel_player_->render(vertices,batches);
}
std::vector<std::string> LoadingScreen::warnings() const {
    auto out = player_->warnings();
    if (wheel_player_) for (const auto& w : wheel_player_->warnings()) out.push_back("wheel: " + w);
    return out;
}

} // namespace skate3::assets
