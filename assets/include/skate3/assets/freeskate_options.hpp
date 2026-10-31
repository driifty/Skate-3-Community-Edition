// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/assets/apt_renderer.hpp"
#include "skate3/assets/challenge_map.hpp"
#include <functional>
#include <set>

namespace skate3::assets {
// What the native FreeSkateOption service (_global.FreeSkateOption) holds for source/screens/main/freeskate_options.
// The movie asks for the three settings and the selected row; the native side owns their values and changes them from
// the pad. Native 8260A4E8 changes normalized values by float0.1, clamps to 0..1;
// the original getters convert those values into ten displayed bars. Fresh defaults: native common-backend initializer824FAB90; profile overrides pending.
struct FreeSkateOptionsModel {
    float traffic = 1.f, pedestrians = 1.f; // 824FAC00/+08: both fresh densities use original1.0 constant.
    bool ai_skaters = true;           // GetAISkatersSetting == true shows ID_COMMON_ON
    int selection = 0;                // 0 traffic, 1 pedestrians, 2 AI skaters (kState_* in the movie)
};

// Runs the original freeskate_options movie and its imported controls (panel, highlight_selector, highlight_slider).
// No UI geometry, text or slider art is synthesized here.
class FreeSkateOptionsScreen final : public AptHost {
public:
    FreeSkateOptionsScreen(std::shared_ptr<const AptMovieContext>, FreeSkateOptionsModel&);
    ~FreeSkateOptionsScreen() override;
    void open();                    // plays the movie's intro
    void close();                   // plays the outro
    bool is_open() const { return open_; }
    bool ready() const { return intro_complete_ && !closing_; }
    // up/down move the row, left/right change it, back returns true (the state pops).
    bool input(FeInput);
    void update(double seconds);
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const;
    const FreeSkateOptionsModel& editing() const { return draft_; }
    static int displayed_bars(float density); // Native translator 825AD680 / 825AD6F8.
    AptPlayer* player() const { return player_.get(); }
    const std::set<std::string>& missing() const { return missing_; }
    AptValue global(std::string_view) override;
    // FE image slots (fe\source\images\... -> UI texture), set by the host like the other screens' texture lookup.
    std::function<const AptTextureBinding*(std::string_view)> textures;
    const AptTextureBinding* image_texture(std::string_view name) const override { return textures ? textures(name) : nullptr; }
    AptValue invoke(const AptValue&, std::string_view, std::span<const AptValue>) override;
private:
    void set_state(int state);
    std::shared_ptr<const AptMovieContext> movie_;
    FreeSkateOptionsModel& model_;
    FreeSkateOptionsModel draft_;
    std::unique_ptr<AptPlayer> player_;
    AptValue screen_;
    double clock_{};
    bool open_{}, closing_{}, intro_complete_{}, outro_done_{};
    std::set<std::string> missing_;
};
}
