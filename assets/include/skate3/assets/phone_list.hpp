// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/assets/apt_renderer.hpp"
#include <functional>
#include <set>

namespace skate3::assets {
// What the native side answers the original hud2/hudphonelist movie (the LB quick menu: Go To Marker / Place Marker,
// object dropper / photographer, reset all objects, music). TU3: Sk8::HUD::PhonelistHUD (vtable 82341FA0) reads
// Game.CanUseSessionMarker / CanPlaceSessionMarker (GameCmdTranslator 825A5710 / 825A5798) into its data (sub_82668A40)
// and re-sends SetState(50) when they change while open (sub_82667F90).
struct PhoneListModel {
    bool can_use_marker = false, can_place_marker = true;
    // Not ported yet: the movie greys these rows (alpha 40) or leaves the music rows out.
    bool object_dropper = false, photographer = false, reset_all_objects = false, music = false, in_skate_park = false;
    // ==== Media Controls mod ==== HOST: an A "Pause Music" / "Play Music" row under the music rows (LB + A). The movie has six
    // rows (text0..5 / mButton0..5, its "3".."6" layouts); the open world uses five, so the sixth takes it. Not in a skate
    // park world, where the Y "Reset All Props" row already fills the sixth.
    bool play_pause = false, music_playing = false;
};

// Runs the original movie. TU3 drives it through JuiceToFE events = SetState(n): 1 opens the quick menu (mcQuickMenu
// "maximized" + UpdateMainMenu; sub_82668A40), 0 closes it (UpdateMinimizedMenu, "hidden"; sub_82668998), 50 refreshes
// the rows. No UI geometry, text or glyphs are synthesized here (HOST: the Media Controls A row relabels the movie's own sixth
// row with a "#" literal and the movie's A glyph).
class PhoneListScreen final : public AptHost {
public:
    PhoneListScreen(std::shared_ptr<const AptMovieContext>, PhoneListModel&);
    ~PhoneListScreen() override;
    void open();
    void close();
    void refresh(); // SetState(50) after the model changed while open
    bool is_open() const { return open_; }
    void update(double seconds);
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const;
    AptPlayer* player() const { return player_.get(); }
    const std::set<std::string>& missing() const { return missing_; }
    AptValue global(std::string_view) override;
    AptValue invoke(const AptValue&, std::string_view, std::span<const AptValue>) override;
    // Controller glyphs (buttons.rx2 "button_%s.Texture"), set by the host like the other screens' texture lookup.
    std::function<const AptTextureBinding*(std::string_view)> textures;
    const AptTextureBinding* image_texture(std::string_view name) const override { return textures ? textures(name) : nullptr; }
    // The A row shows now (PhoneListModel::play_pause, the music rows, no reset row).
    bool play_pause_row() const { return model_.play_pause && model_.music && !model_.reset_all_objects; }
    // Its label again after PhoneListModel::music_playing changed (no SetState: the menu does not re-lay itself out).
    void relabel() { if (open_ && play_pause_row()) label_play_pause_row(); }
private:
    void set_state(int state);
    void label_play_pause_row();
    std::shared_ptr<const AptMovieContext> movie_;
    PhoneListModel& model_;
    std::unique_ptr<AptPlayer> player_;
    AptValue screen_;
    double clock_{};
    bool open_{};
    std::set<std::string> missing_;
};
}
