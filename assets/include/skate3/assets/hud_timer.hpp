// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/assets/apt_renderer.hpp"
#include <array>
#include <optional>
#include <set>
#include <string>

namespace skate3::assets {
// The original hud2/hudtimer movie (the challenge countdown / count-up timer, Sk8::HUD::TimerHUD).
// RECOVERED (movie bytecode, private/hud-data/actions/*_hudtimer.txt): SetState 1 Show(true) (hudintro), 2 Show(false)
// (hudoutro), 3 UpdateTimerHUD (HUDComponents.Timer_GetData(): [0] the time text, [1] == 0 -> red text), 4 flash + big,
// 5 normal. RECOVERED (TimerHUD::UpdateTime 82663940): under 10.0 s (0x821963E4) the red flag is set and state 4 is
// sent on every whole-second change; going back above sends state 5.
class HudTimerScreen final : public AptHost {
public:
    explicit HudTimerScreen(std::shared_ptr<const AptMovieContext>);
    ~HudTimerScreen() override;
    // Seconds left (or elapsed); nullopt hides the timer.
    void set_time(std::optional<float> seconds);
    // ==== demo files v2 ==== what it shows (the HUD a demo keeps, demo_hud.hpp)
    const std::optional<float>& time() const { return time_; }
    const std::optional<std::string>& text() const { return text_; }
    bool red() const { return red_; }
    // HOST (Community Edition, the demo recording marker): the movie shows `text` instead of a timer reading, red (the
    // movie's under-10-seconds colour, ScreenManager.mColour_Red) or white; nullopt hides it. The text is refreshed when it
    // changes (state 3); no flash states.
    void set_text(std::optional<std::string> text, bool red);
    // HOST: not drawn for a moment while it stays up (a blink: no outro / intro).
    void set_blank(bool blank) { blank_ = blank; }
    // HOST: puts the timer's text (the movie's mcTextTimer clip, authored at the bottom centre) at (x, y) in stage units,
    // `scale` percent of its size, by moving and scaling the movie's root (its own timeline never moves the root).
    void place(float x, float y, float scale);
    std::string font_codes() const; // diagnostics: every family and the non-ASCII codes it maps (the HUD's Futura Glow has no circle)
    void update(double seconds);
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const;
    const std::set<std::string>& missing() const { return missing_; }
    std::string describe() const; // diagnostics: root visibility / frame / child count, missing natives
    AptValue global(std::string_view) override;
    AptValue get(const AptValue&, std::string_view) override;
    AptValue invoke(const AptValue&, std::string_view, std::span<const AptValue>) override;
    bool skate1() const { return skate1_; } // ==== HUD Style ==== Skate 1's timerhud
private:
    void state(int);
    void skate1_show(bool);
    bool skate1_ = false;
    std::shared_ptr<const AptMovieContext> movie_;
    std::unique_ptr<AptPlayer> player_;
    AptValue screen_;
    std::optional<float> time_;
    std::optional<std::string> text_;
    bool red_{}, blank_{};
    std::optional<std::array<float, 2>> authored_; // mcTextTimer's authored place (place)
    float last_ = -1.f;
    bool shown_{};
    double clock_{};
    std::set<std::string> missing_;
};
// RECOVERED: GetTimeFromFloat 82663BC0 takes ceil(max(t, 0)) whole seconds and splits them into hours / minutes / seconds; its
// hundredths output is always 0. EA::Localizer BuildTimeFormatString 8290EB38 prints the hours / minutes fields only when non-zero
// or after a printed field; a field's digits are max(the TimeFormatInfo width, the value's digits), and the seconds field is 2
// wide: 20 s reads "20" (the retail Party Play capture), 2 s "02" (the user's retail play), 80 s "1:20". INFERRED: the separator
// ':' (formatter template 0x82FDE25E) and the minutes' width 1; "00" at zero (the graphs hide the timer there).
std::string timer_hud_text(float seconds);
}
