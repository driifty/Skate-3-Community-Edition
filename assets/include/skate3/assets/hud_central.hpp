// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/assets/apt_renderer.hpp"
#include <optional>
#include <set>
#include <vector>

namespace skate3::assets {
// The original hud2/hudcentral movie (central messages: challenge complete / failed, celebratory banners). The host
// publishes a message; this class answers the movie's HUDComponents.Central_* calls and drives SetState. States and
// the message data layout are read from the movie bytecode (private/hud-data/actions/..._hudcentral.txt, research/FTL_LEADER.md):
// SetState(4) ShowMessage(mcMessageText, Central_GetMessageData(), "center", true, Central_GetAudioHook());
// SetState(17) ShowCelebratory(Central_GetMessageData(), Central_GetAudioHook()); SetState(5) hides both.
// Message data: [0] text (an ID_ key or "#" literal), [1] colour (0 off-white, 1 red, 2 = celebratory banner).
struct HudCentralMessage {
    std::string text;            // localisation key, or "#literal"
    int colour = 0;
    std::string audio_hook = "kAUDIOHOOK_NONE"; // a hudcentral.kAUDIOHOOK_* name; the movie plays the matching FE sound
};
class HudCentralScreen final : public AptHost {
public:
    explicit HudCentralScreen(std::shared_ptr<const AptMovieContext>);
    ~HudCentralScreen() override;
    void show(HudCentralMessage, bool celebratory); // SetState(17) when celebratory, else SetState(4)
    void hide();                                     // SetState(5)
    bool showing() const { return showing_; }
    void update(double seconds);
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const;
    AptPlayer* player() const { return player_.get(); }
    const std::set<std::string>& missing() const { return missing_; }
    std::vector<std::string> sounds;                 // Audio.PlaySound names the movie asked for, drained by the host
    AptValue global(std::string_view) override;
    AptValue get(const AptValue&, std::string_view) override;
    AptValue invoke(const AptValue&, std::string_view, std::span<const AptValue>) override;
private:
    void state(int);
    std::shared_ptr<const AptMovieContext> movie_;
    std::unique_ptr<AptPlayer> player_;
    AptValue screen_;
    HudCentralMessage message_;
    bool showing_{};
    double clock_{};
    std::set<std::string> missing_;
};

// Model and host for the original hud2/hudobjective2 movie (the compact
// bottom-right challenge card shown during gameplay).
struct HudObjectiveModel {
    bool visible{};
    std::string activity_title, activity_type;
    std::vector<std::string> objectives;
    std::vector<bool> completed;
    std::vector<bool> checkbox_rows;
};
class HudObjectiveScreen final : public AptHost {
public:
    explicit HudObjectiveScreen(std::shared_ptr<const AptMovieContext>);
    ~HudObjectiveScreen() override;
    void set_model(HudObjectiveModel);
    void update(double seconds);
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const;
    AptValue global(std::string_view) override;
    AptValue get(const AptValue&, std::string_view) override;
    AptValue invoke(const AptValue&, std::string_view, std::span<const AptValue>) override;
private:
    void state(int);
    std::shared_ptr<const AptMovieContext> movie_;
    std::unique_ptr<AptPlayer> player_;
    AptValue screen_;
    HudObjectiveModel model_;
    bool initialized_{};
    double clock_{};
    std::set<std::string> missing_;
};

// Original hud2/huddistance movie. The movie renders the text; the host only supplies
// DistanceMeter_GetData [formatted value, native red-state flag] and lifecycle states.
struct HudDistanceModel { bool visible{}; std::optional<float> meters, max_meters; };
class HudDistanceScreen final : public AptHost {
public:
    explicit HudDistanceScreen(std::shared_ptr<const AptMovieContext>);
    ~HudDistanceScreen() override;
    void set_model(HudDistanceModel);
    void update(double seconds);
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const;
    AptValue global(std::string_view) override;
    AptValue get(const AptValue&, std::string_view) override;
    AptValue invoke(const AptValue&, std::string_view, std::span<const AptValue>) override;
private:
    void state(int);
    std::shared_ptr<const AptMovieContext> movie_;
    std::unique_ptr<AptPlayer> player_;
    AptValue screen_;
    HudDistanceModel model_;
    std::string text_;
    bool red_{}, initialized_{};
    double clock_{};
    double since_refresh_{}; // PROVISIONAL: seconds since the last DistanceMeter text refresh
};
}
