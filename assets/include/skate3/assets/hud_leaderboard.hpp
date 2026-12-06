// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/assets/apt_renderer.hpp"
// ==== merge career-story ==== the contest / 1-Up standings box of the story (LeaderboardHudScreen + LeaderboardHudModel) lives in
// hud_leaderboard_contest.hpp; this file keeps Party Play's HudLeaderboardScreen (both drive hud2/leaderboardhud; to be unified).
#include "skate3/assets/hud_leaderboard_contest.hpp"
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace skate3::assets {
// The original hud2/leaderboardhud movie: the challenge leaderboard in the corner (scores / ranks, the S.K.A.T.E. and 1-Up
// letters), Sk8::HUD::LeaderboardHUD over LeaderboardHUDData (research/PARTY_PLAY.md section 5).
// RECOVERED (movie bytecode, private/hud-data/actions/*_leaderboardhud.txt): SetState 1 Show(true), 2 Show(false), 3 SetupScreen
// (Leaderboard_GetSetupDataBlock: [0] players, [2] layout, [4] teams, [5] online, [6] show players; Leaderboard_GetLeaderboard-
// NameBlock), 4 / 5 RefreshAll (Leaderboard_GetLeaderboardDataBlock, 8 items a row in rank order + 2 team blocks of 3), 6
// UpdateVOIPIcons (online only). RECOVERED (HUDComponentsCmdTranslator 0x8265DBC8 / 0x8265DFD8 / 0x8265E510): the blocks' items.
// INFERRED (the LeaderboardHUD component's own update was not found): SetupScreen + Show when the component is shown, SetupScreen
// again when the player count, the layout or the rank order changes, RefreshAll whenever the data changes. RECOVERED (RefreshAll,
// movie offsets 0x8F0D..0x9030): data row i (rank order here) is drawn on clip player_<its position item> with the name
// mNameArray[i], which only SetupScreen reads; a RefreshAll after the ranks moved put each row's score (a player who left: "--",
// dimmed) under the name of the player who had held that rank (the user, 2026-11-27: a kick mid-challenge darkened another
// player's name; "other players points listed in the thing as mine and vise versa").
class HudLeaderboardScreen final : public AptHost {
public:
    struct Row {
        std::string name = "#";   // "#Name" (row+24)
        int rank = 0, value = 0, team = -1, index = 0;
        double fvalue = 0, fvalue2 = 0;
        bool highlight = false, ignored = false, turn = false, flag = false;
        bool operator==(const Row&) const = default;
    };
    struct Data {
        int layout = 0, count = 0;            // eLeaderboardHUDMenuType (+556), players (+412)
        bool teams = false, show_players = true, party_play = true;
        bool online = false;                  // Leaderboard_GetSetupDataBlock [5] (mIsOnlineMission)
        std::string variant, title;           // +424 (localized text; empty = TU3's "#Unknown", no variant line), Mission.GetTitle (a HAL id or "#literal")
        std::vector<Row> rows;                // by player id
        bool operator==(const Data&) const = default;
    };
    explicit HudLeaderboardScreen(std::shared_ptr<const AptMovieContext>);
    ~HudLeaderboardScreen() override;
    void set(const Data&);                    // the data; refreshes the movie when it changed
    const Data& data() const { return data_; } // ==== demo files v2 ==== the HUD a demo keeps (demo_hud.hpp)
    void show(bool on);
    bool showing() const { return shown_; }
    void update(double seconds);
    void render(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const;
    std::function<std::string(std::string_view id)> localize; // HAL text for ID_SCORE_NOT_COUNTED / ID_COMMON_DISTANCE (UTF-8)
    const std::set<std::string>& missing() const { return missing_; }
    AptValue global(std::string_view) override;
    AptValue get(const AptValue&, std::string_view) override;
    AptValue invoke(const AptValue&, std::string_view, std::span<const AptValue>) override;
    static std::string format_number(long long); // EA::Localizer FormatNumber with grouping (INFERRED "8,950")
    AptPlayer* player() const { return player_.get(); } // the movie's _global.LeaderboardHUD_Height for the DPO bar (TU3 shares _global)
private:
    void state(int);
    const Row& by_rank(int rank) const;
    std::vector<std::string> names_by_rank() const; // the name block's player names (what SetupScreen puts in mNameArray)
    std::string value_text(const Row&) const;
    std::shared_ptr<const AptMovieContext> movie_;
    std::unique_ptr<AptPlayer> player_;
    AptValue screen_;
    Data data_;
    bool shown_{}, set_up_{};
    int setup_count_ = -1, setup_layout_ = -1;
    std::vector<std::string> setup_names_; // the names the last SetupScreen read, by rank
    std::string setup_title_, setup_variant_; // the title / variant line the last SetupScreen read (a same-map move changes only these)
    double clock_{};
    std::set<std::string> missing_;
};
}
