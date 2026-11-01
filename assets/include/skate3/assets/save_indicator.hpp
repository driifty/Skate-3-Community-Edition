// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/assets/apt_renderer.hpp"
#include <memory>
#include <string>
#include <vector>

namespace skate3::assets {

// ==== saves ==== The game's save icon: the save tag of the autosave control (controls/autosave.apt, the orange disc with the
// lightning bolt; the same control's load tag is the loading-screen wheel). TU3's StateMemcardAutoSaveFlow (0x82712878) shows it
// while a profile save runs, e.g. leaving Edit Skater, and keeps it up at least 2.0 s (mTimeInState / 60 >= 2.0;
// research/SAVE_PROFILE_AND_CONTAINER.md 3.4). The control publishes Save_EnableTag(bool) as a _global function whose body is
// autosave.mThis.SetSavingVisible(bool); the host calls that on the instance, as LoadingScreen does with the load tag. As on the
// console (user capture 2026-11-01 17-50-26, Edit Skater exit) the icon sits alone in the centre of the screen: the root
// timeline's "central" section, and the host hides the loading wheel while it is up (LoadingScreen::set_wheel_visible).
class SaveIndicator final : public AptHost {
public:
    explicit SaveIndicator(std::shared_ptr<const AptMovieContext> autosave);
    ~SaveIndicator() override;
    void show();                               // a save was written: the tag on, for at least kMinimumSeconds
    void update(double seconds);               // the movie's frames; the tag off once the minimum has passed
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const;
    bool visible() const { return on_ || fade_ > 0.0; }
    static constexpr double kMinimumSeconds = 2.0;

    AptValue global(std::string_view name) override;
    AptValue invoke(const AptValue& object, std::string_view method, std::span<const AptValue> args) override;
    void trace(std::string_view) override {}

private:
    void set_visible(bool);
    std::shared_ptr<const AptMovieContext> context_;
    std::unique_ptr<AptPlayer> player_;
    AptValue tag_;
    bool on_ = false;
    double shown_ = 0.0, clock_ = 0.0, fade_ = 0.0;  // seconds on, frame clock, the hide animation still playing
};

} // namespace skate3::assets
