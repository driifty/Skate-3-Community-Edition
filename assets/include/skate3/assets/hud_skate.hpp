// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/assets/apt_renderer.hpp"
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace skate3::assets {
// The original hud2/hudabd movie: S.K.A.T.E.'s trick panel (component ABDHUD over ABDHUDData): the trick the leader SET, the
// trick the follower just tried (COPY) and the already-been-done list.
// RECOVERED (movie bytecode, private/hud-data/actions/*_hudabd.txt, and ABDHUD::Update 826675E0; side-session notes
// online-skate-hud.md): SetState 1 Show(true) + UpdateAll, 2 Show(false), 3 UpdateAll, 4 the list, 5 the set trick, 6 the copy
// trick, 7 / 8 the list visible / hidden, 100 / 101 the title and the two trick panels shown / hidden. Natives on HUDComponents:
// ABD_GetNumTricksInList -> N; ABD_GetTrickHalNames -> N names then N spins (a spin above 0 shows as name + " " + spin);
// ABD_GetTrickSetData / ABD_GetTricCopyData -> [name, gesture, spin] (an empty item is ["#", "none", 0]);
// ABD_GetMoveToUpperPosition -> bool. The component, when its data is dirty, sends 4, 5, 6, 7 / 8, 100 / 101 for the parts
// that changed; Show sends 1, Hide 2. The copy panel plays "success" / "failed" by comparing the copy with the set trick.
// HOST: a trick's gesture art (gFETrickGuideGestures of its first input) is not looked up, so the items carry "none".
class HudAbdScreen final : public AptHost {
public:
    struct Trick {
        std::string name = "#";      // a HAL id, or "#literal"; "#" = empty
        std::string gesture = "none";
        int spin = 0;                // degrees (180 x the air's half turns); 0 = none shown
        bool operator==(const Trick&) const = default;
    };
    struct Data {
        std::vector<Trick> list;     // the list's slots in slot order (an empty slot: "#")
        Trick set, copy;
        bool list_visible = true, gesture_visible = true;
        bool operator==(const Data&) const = default;
    };
    explicit HudAbdScreen(std::shared_ptr<const AptMovieContext>);
    ~HudAbdScreen() override;
    void set(const Data&);            // the data; refreshes the changed parts when shown
    void show(bool on);
    bool showing() const { return shown_; }
    void update(double seconds);
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const;
    std::function<std::string(std::string_view id)> localize; // FELanguage.GetLocalizedFormatString (UTF-8)
    std::function<const AptTextureBinding*(std::string_view)> textures; // the gesture item's art (host lookup)
    const AptTextureBinding* image_texture(std::string_view name) const override { return textures ? textures(name) : nullptr; }
    std::vector<std::string> sounds;  // Audio.PlaySound cues for the host (FE_SOUND_GESTURE_COPY_SUCCESS / _FAIL)
    const std::set<std::string>& missing() const { return missing_; }
    AptValue global(std::string_view) override;
    AptValue invoke(const AptValue&, std::string_view, std::span<const AptValue>) override;
private:
    void state(int);
    std::shared_ptr<const AptMovieContext> movie_;
    std::unique_ptr<AptPlayer> player_;
    AptValue screen_;
    Data data_;
    bool shown_{};
    double clock_{};
    std::set<std::string> missing_;
};

// The original hud2/hudthrowmes movie: the big S-K-A-T-E / 1-U-P letters when a player takes one (component
// ThrowDownMessageHUD, HUD2.ShowSkateMessage 82850F18: state, skate mode, flag).
// RECOVERED (movie bytecode, *_hudthrowmes.txt, and the component's Refresh 826692F8): the component sends SetState(state) in
// skate mode, else state + 5, once per ShowSkateMessage; 1..5 play mHolder "skate" and the letters up to that one, 6..8 play
// "1up"; Show sends -1 and Hide -2 (which does nothing inside the movie: the host stops drawing). The state is the letter
// number, not a total; the data names no player. The banner runs on the movie's own timeline.
class HudThrowMessageScreen final : public AptHost {
public:
    explicit HudThrowMessageScreen(std::shared_ptr<const AptMovieContext>);
    ~HudThrowMessageScreen() override;
    void show(bool on);
    // ShowSkateMessage(group, letters, skate mode, flag): the letter's banner (shows the screen too) and the component's cue,
    // "FE sound 0x<key half>" in `sounds` (the 1-Up cue differs when the letter is the local player's: `local`, the flag).
    void message(int letters, bool skate_mode, bool local = false);
    bool showing() const { return shown_; }
    void update(double seconds);
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const;
    std::vector<std::string> sounds;  // Audio.PlaySound cues for the host (FE_SOUND_1UP_*_USER)
    const std::set<std::string>& missing() const { return missing_; }
    AptValue global(std::string_view) override;
    AptValue invoke(const AptValue&, std::string_view, std::span<const AptValue>) override;
private:
    void state(int);
    std::shared_ptr<const AptMovieContext> movie_;
    std::unique_ptr<AptPlayer> player_;
    AptValue screen_;
    bool shown_{}, played_{};
    double clock_{};
    std::set<std::string> missing_;
};

// The original hud2/hudonlinevoting movie: the vote on another player's run (component OnlineVotingHUD), with the four face
// buttons and the vote now chosen.
// RECOVERED (movie bytecode, *_hudonlinevoting.txt; the Skate 2 port's turn_hud.rs for the component, side-session notes
// online-voting-hud.md): the screen reads no data and calls no native but ScreenManager.OnLoaded. SetState 1 Show(true) (plays
// "hudintro", which makes the root visible), 2 Show(false) (plays "hudoutro", which hides it), 3 + score the vote: BAD 0
// "weak", OK 1 "ok", GOOD 2 "sweet", SICK 3 "gnarly". Skate 3's movie words them Fail, Whatevs, Tight and Sick and puts
// them on the pad's diamond at A, B, X and Y (seen: score 0 lights the bottom label, 2 the left one). The component sends
// 1 on show and then, for a dirty vote, 3 + score;
// every StartVoting resets the vote to OK and marks it dirty, so a show is followed by 4.
class HudVotingScreen final : public AptHost {
public:
    explicit HudVotingScreen(std::shared_ptr<const AptMovieContext>);
    ~HudVotingScreen() override;
    void show(bool on);       // a vote starts (the local vote back to OK) / ends
    void set_vote(int score); // the local player's vote, 0 BAD .. 3 SICK
    std::function<const AptTextureBinding*(std::string_view)> textures; // the four buttons' glyphs ("button_A_hud.Texture" ...)
    const AptTextureBinding* image_texture(std::string_view name) const override { return textures ? textures(name) : nullptr; }
    bool showing() const { return shown_; }
    void update(double seconds);
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const;
    const std::set<std::string>& missing() const { return missing_; }
    AptValue global(std::string_view) override;
    AptValue invoke(const AptValue&, std::string_view, std::span<const AptValue>) override;
private:
    void state(int);
    std::shared_ptr<const AptMovieContext> movie_;
    std::unique_ptr<AptPlayer> player_;
    AptValue screen_;
    bool shown_{}, used_{};
    int vote_ = 1;
    double clock_{};
    std::set<std::string> missing_;
};
}
