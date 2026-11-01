// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/assets/apt_renderer.hpp"
#include <memory>
#include <string>
#include <vector>

namespace skate3::assets {

// Plays the original loading screen movie (screens/main/tiploader.apt) shown while a district loads.
// The movie's own script runs: background, "Loading" label, spotlight and the intro/outro timelines.
// The native TipsLoader (Coach Frank tip, stats, hint, leaderboard, feed, reel) is not ported, so
// every optional tip module stays disabled; nothing is drawn by the host itself.
class LoadingScreen final : public AptHost {
public:
    // `wheel` is the original autosave/loading indicator control (controls/autosave.apt), played on top (bottom-right wheel).
    LoadingScreen(std::shared_ptr<const AptMovieContext> movie, std::shared_ptr<const AptMovieContext> wheel = {});
    ~LoadingScreen() override;
    void restart();                     // OpenScreen(tiploader): intro, then SetState(Populate)
    // TipsLoader.GetStats rows (name, formatted value). Empty = the stats module stays off.
    void set_stats(std::vector<std::pair<std::string, std::string>> rows) { stats_ = std::move(rows); }
    void update(double seconds);
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const;
    void render_black_transition(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const;
    bool intro_complete() const { return ready_; }
    // Plays the movie forward without drawing until its intro is done and the stats are populated (the steady loading picture).
    void settle();
    // CloseScreen: SetState(kState_Outro = 2), then the movie's outro timeline; outro_complete() once ScreenManager.OutroComplete fired.
    void begin_outro();
    bool outro_complete() const { return outro_done_; }
    // The loading wheel off while the save icon is up (the console shows the centred save icon alone, then the wheel again).
    void set_wheel_visible(bool v) { wheel_visible_ = v; }
    std::vector<std::string> warnings() const;
    std::vector<std::string> missing() const { return {missing_.begin(), missing_.end()}; }

    AptValue global(std::string_view name) override;
    AptValue invoke(const AptValue& object, std::string_view method, std::span<const AptValue> args) override;
    void trace(std::string_view) override {}

private:
    std::shared_ptr<const AptMovieContext> context_;
    std::shared_ptr<const AptMovieContext> wheel_context_;
    bool wheel_visible_ = true;
    std::unique_ptr<AptPlayer> player_, wheel_player_;
    AptValue screen_;
    bool ready_ = false, populated_ = false, outro_done_ = false;
    double clock_ = 0;
    std::vector<std::string> missing_;
    std::vector<std::pair<std::string, std::string>> stats_;
};

} // namespace skate3::assets
