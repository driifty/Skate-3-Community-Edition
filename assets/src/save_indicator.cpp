// SPDX-License-Identifier: GPL-3.0-only
// ==== saves ==== The game's save icon (skate3/assets/save_indicator.hpp) and where it goes (save_icon_state.hpp).
#include "skate3/assets/save_indicator.hpp"
#include "skate3/assets/apt_script.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <stdexcept>

namespace skate3::assets {

namespace save_icon {
namespace {
std::atomic<bool> g_central{false};             // FrontEndManager+0x1A0
std::atomic<std::uint64_t> g_serial{0};
std::atomic<bool> g_last_central{false};
} // namespace
void set_central(bool central) { g_central.store(central); }
bool central() { return g_central.load(); }
void notify_write() {
    g_last_central.store(g_central.load());
    g_serial.fetch_add(1);
}
Request last_request() { return {g_serial.load(), g_last_central.load()}; }
} // namespace save_icon

SaveIndicator::SaveIndicator(std::shared_ptr<const AptMovieContext> autosave) : context_(std::move(autosave)) {
    if (!context_) throw std::runtime_error("autosave control missing");
    player_ = std::make_unique<AptPlayer>(context_, this);
    tag_ = player_->variable(player_->root(), "loadtag");
    player_->flush_actions();
}
SaveIndicator::~SaveIndicator() = default;

// The body of _global.Save_EnableTag(central, delete) / Save_HideTag(): autosave.mThis.SetSavingVisible(on, style), style the
// string "true" / "false" as EnableAutoSaveTag passes it (the script compares it with the constant "true").
void SaveIndicator::set_saving_visible(bool on, bool central) {
    const AptValue args[] = {AptValue::of(on), AptValue::of(std::string(central ? "true" : "false"))};
    player_->call_method(tag_, "SetSavingVisible", args);
    player_->flush_actions();
}
void SaveIndicator::show(bool central) {
    if (!on_) since_first_ = 0.0; // ShowMemcardActivityIcon starts the stopwatch only when the icon was not up
    since_last_ = 0.0;
    on_ = true;
    central_ = central; // +0x14B, the dim
    set_saving_visible(true, central);
    // Port extension (wider than 16:9): UpdatePosition only applies a positive Screen_EdgeOffset; a negative one (the HUD's
    // screen-edge rule) moves the corner icon out to the edge the same way, _x = 0 - offset. "central" set _x = 0 itself.
    if (const double offset = apt_hud_edge_offset(); !central && offset < 0.0) player_->root().set_x(static_cast<float>(-offset));
}
void SaveIndicator::restore(const State& s) {
    if (!s.on) return;
    show(s.central);
    since_first_ = s.since_first;
    since_last_ = s.since_last;
}
void SaveIndicator::update(double seconds) {
    if (!on_) return;
    const double step = std::max(1u, player_->milliseconds_per_frame()) / 1000.0;
    clock_ += seconds;
    for (int n = 0; clock_ >= step && n < 16; ++n) { clock_ -= step; player_->advance(); }
    since_first_ += seconds;
    since_last_ += seconds;
    if (since_last_ >= kWriteSeconds && since_first_ > kMinimumSeconds) { // the write is done and the 3.0 s have passed
        set_saving_visible(false, false); // Save_HideTag: SetSavingVisible(false, "false")
        on_ = central_ = false;
        clock_ = 0.0;
    }
}
void SaveIndicator::render(std::vector<render::UiVertex>& vertices, std::vector<render::UiBatch>& batches) const {
    if (!on_) return;
    if (central_) { // "fadebackground": RenderBackground(0, 0, 0, 0.8) over the whole image, under the icon
        batches.push_back({static_cast<std::uint32_t>(vertices.size()), 6, false});
        for (const auto xy : std::array<std::array<float, 2>, 6>{{{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}}}) {
            render::UiVertex v;
            v.position[0] = xy[0];
            v.position[1] = xy[1];
            v.colour[0] = v.colour[1] = v.colour[2] = 0.f;
            v.colour[3] = kBackdropAlpha;
            v.texture = 0xffffffffu;
            vertices.push_back(v);
        }
    }
    player_->render(vertices, batches);
}

AptValue SaveIndicator::global(std::string_view name) {
    // The gameplay HUD's value: 0 at 16:9, 136 at 4:3 (TU3's), negative wider (only the host's extension above uses it)
    if (name == "Screen_EdgeOffset") return AptValue::of(apt_hud_edge_offset());
    if (name == "ScreenManager" || name == "Audio") return AptValue::path("_global." + std::string(name));
    return {};
}
AptValue SaveIndicator::invoke(const AptValue&, std::string_view method, std::span<const AptValue>) {
    if (method == "GetPlatform") return AptValue::path("_global.Platform_XBOX360"); // the Xbox 360 icon
    return {};
}

} // namespace skate3::assets
