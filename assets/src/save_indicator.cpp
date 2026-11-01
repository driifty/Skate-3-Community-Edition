// SPDX-License-Identifier: GPL-3.0-only
// ==== saves ==== The game's save icon (skate3/assets/save_indicator.hpp).
#include "skate3/assets/save_indicator.hpp"
#include "skate3/assets/apt_script.hpp"
#include <algorithm>
#include <stdexcept>

namespace skate3::assets {

SaveIndicator::SaveIndicator(std::shared_ptr<const AptMovieContext> autosave) : context_(std::move(autosave)) {
    if (!context_) throw std::runtime_error("autosave control missing");
    player_ = std::make_unique<AptPlayer>(context_, this);
    tag_ = player_->variable(player_->root(), "loadtag");
    player_->flush_actions();
}
SaveIndicator::~SaveIndicator() = default;

void SaveIndicator::set_visible(bool on) {
    const AptValue args[] = {AptValue::of(on)};
    player_->call_method(tag_, "SetSavingVisible", args); // the body of _global.Save_EnableTag / Save_HideTag
    player_->flush_actions();
}
void SaveIndicator::show() {
    shown_ = 0.0;
    if (!on_) {
        set_visible(true);
        // the autosave flow's icon sits in the centre of the screen (the console's Edit Skater exit): the root timeline's
        // "central" section (frame 19) places the tag at the stage centre; SetSavingVisible itself plays "corner" (frame 4),
        // the bottom-right spot the loading wheel uses
        player_->root().goto_label("central", true);
        player_->flush_actions();
    }
    on_ = true;
    fade_ = 0.0;
}
void SaveIndicator::update(double seconds) {
    if (!visible()) return;
    const double step = std::max(1u, player_->milliseconds_per_frame()) / 1000.0;
    clock_ += seconds;
    for (int n = 0; clock_ >= step && n < 16; ++n) { clock_ -= step; player_->advance(); }
    if (on_) {
        shown_ += seconds;
        if (shown_ >= kMinimumSeconds) { set_visible(false); on_ = false; fade_ = 0.5; } // the tag's own hide animation
    } else fade_ = std::max(0.0, fade_ - seconds);
}
void SaveIndicator::render(std::vector<render::UiVertex>& vertices, std::vector<render::UiBatch>& batches) const {
    if (visible()) player_->render(vertices, batches);
}

AptValue SaveIndicator::global(std::string_view name) {
    if (name == "Screen_EdgeOffset") return AptValue::of(apt_screen_edge_offset());
    if (name == "ScreenManager" || name == "Audio") return AptValue::path("_global." + std::string(name));
    return {};
}
AptValue SaveIndicator::invoke(const AptValue&, std::string_view method, std::span<const AptValue>) {
    if (method == "GetPlatform") return AptValue::path("_global.Platform_XBOX360"); // the Xbox 360 icon
    return {};
}

} // namespace skate3::assets
