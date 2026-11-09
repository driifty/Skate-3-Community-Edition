// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/assets/apt_renderer.hpp"
#include "skate3/assets/save_icon_state.hpp"
#include <memory>
#include <string>
#include <vector>

namespace skate3::assets {

// ==== saves ==== The game's save icon: the save tag of the autosave control (controls/autosave.apt, the orange disc with the
// lightning bolt; the same control's load tag is the loading-screen wheel). main.apt loads it as _level2, over everything.
// Where it goes is decided per save (save_icon_state.hpp, research/SAVE_ICON.md; RECOVERED unless marked):
// * show(central) is FrontEndManager::EnableAutoSaveTag(true) 825DF4F8: _global.Save_EnableTag(central ? "true" : "false", ...),
//   whose body is autosave.mThis.SetSavingVisible(true, style); the host calls that on the instance (as LoadingScreen does with
//   the load tag), so the movie itself picks the place: "true" -> root _x = 0 and the "central" section (stage centre);
//   anything else -> UpdatePosition (root _x -= _global.Screen_EdgeOffset once, when it is > 0) and the "corner" section
//   (1148,630: bottom right). Each call restarts it, as TU3 calls EnableAutoSaveTag for every write.
// * While a central icon is up TU3 also dims the screen: FrontEndManager+0x14B makes the "fadebackground" custom control
//   (controls/fadebackground.apt in main.apt's screen layer) draw RenderBackground(0, 0, 0, 0.8) (AptRenderingIntegration::
//   CustomControlRender 825D4828, colour 8232FA80). The port draws that quad under the icon. Difference: TU3's layer is under
//   main.apt's popups and the _level1 HUD; here it is drawn over everything the host drew before the icon.
// * Hiding: Sk8IFEMemcard::OnUpdateIconVisibility 825223F0 hides the save tag once the write has finished and more than 3.0 s
//   have passed since the icon first appeared (the stopwatch is not restarted by a write while it is up), then
//   SetSavingVisible(false, "false") (_visible = false at once, no hide animation). The port's writes finish at once; TU3's
//   autosave flow keeps its write state at least 2.0 s (StateMemcardAutoSaveFlow 82712878, mTimeInState / 60 >= 2.0), so a
//   write here counts as finished 2.0 s after it was shown (INFERRED for content writes, whose flows were not timed).
// * Wider than 16:9 (port extension, INFERRED): the corner icon sits at the screen's edge like the gameplay HUD
//   (apt_hud_edge_offset): the movie only applies positive offsets, so the host moves the root by the negative one itself.
//   At 16:9 (offset 0) and 4:3 (136) everything is TU3's own script.
class SaveIndicator final : public AptHost {
public:
    explicit SaveIndicator(std::shared_ptr<const AptMovieContext> autosave);
    ~SaveIndicator() override;
    void show(bool central);                   // a write started: Save_EnableTag(central, ...)
    void update(double seconds);               // the movie's frames; the tag off once TU3's rule allows it
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const;
    bool visible() const { return on_; }
    bool central() const { return on_ && central_; }
    // The icon's state, for a host that takes over from another (a scene reload with its own UI textures): TU3's icon belongs to
    // the FrontEndManager / Sk8IFEMemcard singletons and outlives front-end states, so the new host's icon carries on.
    struct State { bool on = false, central = false; double since_first = 0.0, since_last = 0.0; };
    State state() const { return {on_, central_, since_first_, since_last_}; }
    void restore(const State&);
    AptInstance& root() { return player_->root(); } // tests: the placed tag
    static constexpr double kMinimumSeconds = 3.0;      // OnUpdateIconVisibility 825223F0: elapsed > 3.0
    static constexpr double kWriteSeconds = 2.0;        // StateMemcardAutoSaveFlow: the write state's minimum time
    static constexpr float kBackdropAlpha = 0.8f;       // RenderBackground colour 8232FA80 = (0, 0, 0, 0.8)

    AptValue global(std::string_view name) override;
    AptValue invoke(const AptValue& object, std::string_view method, std::span<const AptValue> args) override;
    void trace(std::string_view) override {}

private:
    void set_saving_visible(bool on, bool central);
    std::shared_ptr<const AptMovieContext> context_;
    std::unique_ptr<AptPlayer> player_;
    AptValue tag_;
    bool on_ = false, central_ = false;
    double since_first_ = 0.0, since_last_ = 0.0, clock_ = 0.0; // the stopwatch, the latest write, the frame clock
};

} // namespace skate3::assets
