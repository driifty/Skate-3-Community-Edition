// SPDX-License-Identifier: GPL-3.0-only
// Original hud2/hudtimer APT script API (see hud_timer.hpp). The movie draws everything.
#include "skate3/assets/hud_timer.hpp"
#include "skate3/assets/apt_script.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <functional>
#include <stdexcept>
namespace skate3::assets {
std::string timer_hud_text(float seconds) {
    const int total = static_cast<int>(std::ceil(std::max(0.f, seconds)));
    const int minutes = total / 60, secs = total % 60;
    char text[32];
    if (minutes > 0) std::snprintf(text, sizeof text, "%d:%02d", minutes, secs);
    else std::snprintf(text, sizeof text, "%02d", secs);
    return text;
}
HudTimerScreen::HudTimerScreen(std::shared_ptr<const AptMovieContext> movie) : movie_(std::move(movie)) {
    if (!movie_) throw std::runtime_error("Original hudtimer movie missing");
    // ==== HUD Style ==== (hud_style.hpp) Skate 1's timer is hudComponents/timerhud (a component of its hudbase): Show(visible, distance)
    // and its UpdateTimerHUD polls Mission.GetTimerHUDText ([text, whole seconds]; 5 .. 0 flash red) every few frames
    if (movie_->asset) {
        std::string source = movie_->asset->source;
        for (auto& c : source) c = c == '\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        skate1_ = source.starts_with("[skate 1]") && source.ends_with("hudcomponents/timerhud.apt");
    }
    player_ = std::make_unique<AptPlayer>(movie_, this);
    player_->flush_actions();
    if (screen_.is_undefined()) screen_ = player_->variable(player_->root(), "screen");
    if (screen_.is_undefined()) throw std::runtime_error("Original hudtimer controller missing");
}
HudTimerScreen::~HudTimerScreen() = default;
void HudTimerScreen::state(int n) {
    const AptValue args[] = {AptValue::of(n)};
    player_->call_method(screen_, "SetState", args);
    player_->flush_actions();
}
// ==== HUD Style ==== Skate 1: Show(true, false) / Show(false) (TimerHUD's hudbase hooks); the text is polled
void HudTimerScreen::skate1_show(bool on) {
    if (on == shown_) return;
    shown_ = on;
    player_->root().set_visible(on);
    const AptValue args[] = {AptValue::of(on), AptValue::of(false)};
    player_->call_method(screen_, "Show", args);
    player_->flush_actions();
}
void HudTimerScreen::set_time(std::optional<float> seconds) {
    if (skate1_) {
        time_ = seconds;
        if (seconds) text_.reset();
        skate1_show(seconds.has_value());
        return;
    }
    if (!seconds) {
        if (shown_) { state(2); shown_ = false; player_->root().set_visible(false); }
        time_.reset();
        last_ = -1.f;
        return;
    }
    time_ = seconds;
    // The movie's first frame hides its root; the ScreenManager shows a loaded screen's clip (screenmanager.apt 0x678,
    // as pause_submenus.cpp does for the FE screens), then Show(true) plays hudintro.
    if (!shown_) { player_->root().set_visible(true); state(1); shown_ = true; state(5); }
    // TimerHUD::UpdateTime 82663940: below 10.0 s (0x821963E4) state 4 (flash + big: the digits pop and fade over the
    // movie's 60-frame flash) whenever the whole-second value changes (82663A68 compares the rounded old / new times);
    // back above 10 s after being below sends state 5. The per-second tick sound (event 0xA2855FF0ABBBE111) is not ported.
    // The text (state 3, Timer_GetData) is only refreshed when the whole-second value (ceil) changes.
    constexpr float warning = 10.f;
    const bool second_changed = last_ < 0.f || std::ceil(last_) != std::ceil(*seconds);
    if (*seconds < warning && second_changed) state(4);
    else if (*seconds > warning && last_ >= 0.f && last_ < warning) state(5);
    last_ = *seconds;
    if (second_changed) state(3);
}
void HudTimerScreen::set_text(std::optional<std::string> text, bool red) {
    if (skate1_) {
        text_ = std::move(text);
        red_ = red;
        skate1_show(text_.has_value());
        return;
    }
    if (!text) {
        if (shown_) { state(2); shown_ = false; player_->root().set_visible(false); }
        text_.reset();
        return;
    }
    const bool changed = !text_ || *text_ != *text || red_ != red;
    text_ = std::move(text);
    red_ = red;
    if (!shown_) { player_->root().set_visible(true); state(1); shown_ = true; state(5); }
    if (changed) state(3);
}
void HudTimerScreen::place(float x, float y, float scale) {
    player_->hud_layout = false; // ==== Movable HUD ==== a placed timer (the demo recording marker) is not the challenge timer element
    auto& root = player_->root();
    if (!authored_) {
        authored_ = std::array<float, 2>{640.f, 632.f}; // (the clip's place in the retail movie, if the lookup finds nothing)
        root.for_each_child([&](const AptInstance& c) { if (c.name() == "mcTextTimer") authored_ = std::array<float, 2>{c.x(), c.y()}; });
    }
    const float s = scale / 100.f;
    root.set_xscale(scale);
    root.set_yscale(scale);
    root.set_x(x - s * (*authored_)[0]);
    root.set_y(y - s * (*authored_)[1]);
}
std::string HudTimerScreen::font_codes() const {
    std::string out;
    for (const auto& [family, binding] : movie_->fonts) {
        out += family + ":";
        for (const auto& [code, glyph] : binding.metrics.character_map)
            if (code > 0x7E) { char hex[16]; std::snprintf(hex, sizeof hex, " %04X", static_cast<unsigned>(code)); out += hex; }
        out += "; ";
    }
    return out;
}
void HudTimerScreen::update(double seconds) {
    const auto step = std::max(1u, player_->milliseconds_per_frame()) / 1000.;
    clock_ += std::max(0., seconds);
    for (int n = 0; clock_ >= step && n < 16; ++n) { clock_ -= step; player_->advance(); }
    // The root's frame action (_visible = false) runs again when its timeline loops; the ScreenManager owns the
    // shown screen's visibility, so keep it while the timer is up.
    if (shown_) player_->root().set_visible(true);
}
std::string HudTimerScreen::describe() const {
    auto& root = player_->root();
    std::size_t children = 0;
    root.for_each_child([&](const AptInstance&) { ++children; });
    std::string out = "root visible " + std::to_string(root.visible()) + " frame " + std::to_string(root.current_frame()) + "/" +
                      std::to_string(root.frame_count()) + " children " + std::to_string(children) + " screen " + (screen_.is_undefined() ? "undefined" : "set");
    for (const auto& m : missing_) out += " missing:" + m;
    std::function<void(const AptInstance&, int)> walk = [&](const AptInstance& i, int depth) {
        out += "\n   " + std::string(depth * 2, ' ') + (i.name().empty() ? "?" : i.name()) + " ch" + std::to_string(i.character_id()) + " f" +
               std::to_string(i.current_frame()) + " vis" + std::to_string(i.visible()) + " a" + std::to_string(static_cast<int>(i.alpha())) +
               " x" + std::to_string(static_cast<int>(i.x())) + " y" + std::to_string(static_cast<int>(i.y()));
        if (depth < 5) i.for_each_child([&](const AptInstance& c) { walk(c, depth + 1); });
    };
    walk(root, 0);
    return out;
}
void HudTimerScreen::render(std::vector<render::UiVertex>& v, std::vector<render::UiBatch>& b) const { if (shown_ && !blank_) player_->render(v, b); }
AptValue HudTimerScreen::global(std::string_view name) {
    for (const char* object : {"ScreenManager", "HUDComponents", "Mission", "Audio"}) if (name == object) return AptValue::path("_global." + std::string(name));
    if (name == "Screen_EdgeOffset") return AptValue::of(apt_hud_edge_offset());
    return {};
}
AptValue HudTimerScreen::get(const AptValue& object, std::string_view member) {
    if (object.text == "_global.ScreenManager") { // screenmanager.apt init, RECOVERED (see hud_central.cpp)
        if (member == "mColour_Red") return AptValue::of(0x97230B);
        if (member == "mColour_OffWhite") return AptValue::of(0xFFFEEC);
        if (member == "mColour_White") return AptValue::of(0xFFFFFF);
    }
    return AptHost::get(object, member);
}
AptValue HudTimerScreen::invoke(const AptValue& object, std::string_view method, std::span<const AptValue> args) {
    if (object.text == "_global.ScreenManager" && method == "OnLoaded") { if (args.size() > 1) screen_ = args[1]; return {}; }
    if (object.text == "_global.HUDComponents" && method == "Timer_GetData") {
        if (text_) return AptValue::of(AptScript::make_array({AptValue::of(*text_), AptValue::of(red_ ? 0 : 1)})); // set_text (HOST)
        const float t = time_.value_or(0.f);
        return AptValue::of(AptScript::make_array({AptValue::of(timer_hud_text(t)), AptValue::of(t < 10.f ? 0 : 1)}));
    }
    // ==== HUD Style ==== Skate 1's timerhud: [text, whole seconds] (its 5 .. 0 flash red); a challenge type it only stores; the
    // flash sounds are not played (the per-second tick is not ported for Skate 3's either)
    if (object.text == "_global.Mission" && method == "GetTimerHUDText") {
        if (text_) return AptValue::of(AptScript::make_array({AptValue::of(*text_), AptValue::of(red_ ? 0 : 99)}));
        const float t = time_.value_or(0.f);
        return AptValue::of(AptScript::make_array({AptValue::of(timer_hud_text(t)), AptValue::of(static_cast<int>(std::ceil(std::max(0.f, t))))}));
    }
    if (object.text == "_global.Mission" && method == "GetChallengeType") return AptValue::of(0);
    if (object.text == "_global.Audio") return {};
    missing_.insert(object.text + "." + std::string(method));
    return {};
}
}
