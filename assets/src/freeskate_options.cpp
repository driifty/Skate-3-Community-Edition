// SPDX-License-Identifier: GPL-3.0-only
// Original freeskate_options APT script API (traffic / pedestrian / AI skater rows).
#include "skate3/assets/freeskate_options.hpp"
#include <algorithm>
#include <stdexcept>
namespace skate3::assets {
namespace {
constexpr int kTraffic = 0, kPedestrian = 1, kAiSkaters = 2, kUpdateSelection = 999; // movie kState_* and SetState(999)
}
FreeSkateOptionsScreen::FreeSkateOptionsScreen(std::shared_ptr<const AptMovieContext> movie, FreeSkateOptionsModel& model)
    : movie_(std::move(movie)), model_(model) {
    if (!movie_) throw std::runtime_error("Original freeskate_options movie missing");
    player_ = std::make_unique<AptPlayer>(movie_, this);
    if (screen_.is_undefined()) screen_ = player_->variable(player_->root(), "screen");
    if (screen_.is_undefined()) throw std::runtime_error("Original freeskate_options controller missing");
    player_->flush_actions();
}
FreeSkateOptionsScreen::~FreeSkateOptionsScreen() = default;
void FreeSkateOptionsScreen::open() {
    open_ = true; closing_ = false; intro_complete_ = false; outro_done_ = false;
    player_->call_method(screen_, "OnLoaded", {});
    player_->root().goto_label("intro", true);
    player_->flush_actions();
}
void FreeSkateOptionsScreen::close() {
    if (!open_ || closing_) return;
    closing_ = true;
    player_->root().goto_label("outro", true);
    player_->flush_actions();
}
void FreeSkateOptionsScreen::set_state(int state) {
    const AptValue args[] = {AptValue::of(state)};
    player_->call_method(screen_, "SetState", args);
    player_->flush_actions();
}
bool FreeSkateOptionsScreen::input(FeInput in) {
    if (!ready()) return false;
    switch (in) {
    case FeInput::back: close(); return true;
    case FeInput::up: case FeInput::down: {
        model_.selection = (model_.selection + (in == FeInput::down ? 1 : 2)) % 3;
        set_state(kUpdateSelection);
        return false;
    }
    case FeInput::left: case FeInput::right: {
        const int step = in == FeInput::right ? 1 : -1;
        if (model_.selection == kTraffic) { model_.traffic = std::clamp(model_.traffic + step, 0, 10); set_state(kTraffic); }
        else if (model_.selection == kPedestrian) { model_.pedestrians = std::clamp(model_.pedestrians + step, 0, 10); set_state(kPedestrian); }
        else { model_.ai_skaters = step > 0; set_state(kAiSkaters); }
        return false;
    }
    default: return false;
    }
}
void FreeSkateOptionsScreen::update(double seconds) {
    if (!open_) return;
    const auto step = std::max(1u, player_->milliseconds_per_frame()) / 1000.;
    clock_ += std::max(0., seconds);
    for (int n = 0; clock_ >= step && n < 16; ++n) {
        clock_ -= step;
        player_->advance();
    }
    if (closing_ && outro_done_) { open_ = false; closing_ = false; }
}
void FreeSkateOptionsScreen::render(std::vector<render::UiVertex>& v, std::vector<render::UiBatch>& b) const {
    if (open_) player_->render(v, b);
}
AptValue FreeSkateOptionsScreen::global(std::string_view name) {
    for (const char* object : {"ScreenManager", "FreeSkateOption", "Audio", "LetterBox", "FELanguage"})
        if (name == object) return AptValue::path("_global." + std::string(name));
    if (name == "Screen_EdgeOffset") return AptValue::of(0);
    return {};
}
AptValue FreeSkateOptionsScreen::invoke(const AptValue& object, std::string_view method, std::span<const AptValue> args) {
    if (object.text == "_global.ScreenManager") {
        if (method == "OnLoaded") { if (args.size() > 1) screen_ = args[1]; return {}; }
        if (method == "IntroComplete") { intro_complete_ = true; return {}; }
        if (method == "OutroComplete") { outro_done_ = true; return {}; }
    }
    if (object.text == "_global.FreeSkateOption") {
        if (method == "GetTrafficSetting") return AptValue::of(model_.traffic);
        if (method == "GetPedestrianSetting") return AptValue::of(model_.pedestrians);
        if (method == "GetAISkatersSetting") return AptValue::of(model_.ai_skaters);
        if (method == "GetSelection") return AptValue::of(model_.selection);
    }
    if (object.text == "_global.Audio") return {}; // FE sound playback is not routed here
    if (object.text == "_global.LetterBox") return {};
    if (object.text == "_global.FELanguage" && method == "GetLanguage") return AptValue::of("english");
    missing_.insert(object.text + "." + std::string(method));
    return {};
}
}
