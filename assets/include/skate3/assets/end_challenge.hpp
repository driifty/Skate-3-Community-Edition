// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/assets/retail_screen.hpp"
#include <optional>
#include <vector>

namespace skate3::assets {
// The single-player end-of-challenge screen: hudComponents/endchallenge_small (FrontEndState_EndChallengeOptions,
// OnEnter 825F0CE8). research/FTL_MISSIONS_GUIDE.md section 4.
// RECOVERED: the challenge stategraph sets the option slots (FrontEnd.SetEndChallengeOption); the movie reads them
// through Mission.GetNumEndMissionOptions (825BC6A0: up to 4, until Unknown = 12) and GetEndMissionOptionText
// (825BC700: resolver 825ECF80, then the 128-byte ID table at 0x8221EB28); option 0 is the A button, 1 B, 2 X
// (AddItem order in SetupOptions). Mission.Results_GetKilledIt picks the "killed" / "owned" panel.
enum class EndMissionOption : int {
    Continue = 0, Retry = 1, Rematch = 2, ViewPhotos = 3, ViewReplay = 4, SaveReplay = 5, OnlineScores = 6,
    ViewDemoPhotos = 7, Quit = 8, HighlightReel = 9, ContinueRetry = 10, RetryQuit = 11, Unknown = 12, Next = 13,
    Previous = 14, ShowGamerCard = 15, ExitPartyPlay = 16, AdjustSettings = 17, MoreActivities = 18, ChangeDifficulty = 19
};
// 825ECF80: Continue_Retry -> Continue when won, else Retry; Retry_Quit -> Retry when won, else Quit.
EndMissionOption resolve_end_mission_option(EndMissionOption, bool won);
// The text table at 0x8221EB28 (indices 0..19).
const char* end_mission_option_text(EndMissionOption);

// ==== Party Play ==== the versus results screen: challenge/throwdownresults (S.K.A.T.E. / 1-Up letters, Spot Battle / Hall of Meat
// ranks). RECOVERED from the movie (private/hud-data actions, aptdis): OnLoaded takes Mission.GetEndMissionThrowDownType (1 -> the
// "1up" frames, 2 -> "skate"), Mission.GetWinState and Mission.GetTitle; SetEndOptions adds option 0 / 1 / 2 on A / B / X through
// Mission.GetNumEndMissionOptions / GetEndMissionOptionText; FillData reads HUDComponents.Results_GetLeaderboardDataBlock (8 items a
// row), Results_GetNumPlayers and Results_GetSelfRank. RECOVERED (Results_GetLeaderboardDataBlock 0x8265E950 over the 76-byte rows
// FrontEnd.Results_SetPlayerData 0x82854CD8 / 0x825ECA28 write): [0] rank (+0), [1] the int value as text (+4, FormatNumber), [2] the
// float (+12), [3] string +38, [4] the time (+60), [5] row == local player, [6] row index, [7] the player name (+16), rows in rank
// order. INFERRED: GetEndMissionThrowDownType from the challenge type, the +38 string empty, the time "-:--".
struct ThrowdownRow { int rank = 0, value = 0; double fvalue = 0; std::string name; bool local = false; };
class ThrowdownResultsScreen final : public RetailScreen {
public:
    explicit ThrowdownResultsScreen(std::shared_ptr<const AptMovieContext>);
    void setup(std::vector<EndMissionOption> slots, int throwdown_type, std::string title, std::vector<ThrowdownRow> rows, bool won);
    std::optional<EndMissionOption> take_choice() { auto c = choice_; choice_.reset(); return c; }
    // The option the button would pick (A / B / X = slots 0 / 1 / 2, resolved), without picking it: the host asks TU3's popups
    // (OptionSelect 0x825F13F8: 0xD5 Exit Party Play, 0xD9 Retry / Rematch) over the screen first.
    std::optional<EndMissionOption> option_for(FeInput) const;
    std::vector<std::string> sounds;
protected:
    bool on_input(FeInput) override;
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    std::vector<EndMissionOption> slots_;
    int throwdown_ = 0;
    std::string title_;
    std::vector<ThrowdownRow> rows_;
    bool won_ = true;
    std::optional<EndMissionOption> choice_;
};

class EndChallengeScreen final : public RetailScreen {
public:
    explicit EndChallengeScreen(std::shared_ptr<const AptMovieContext>);
    // The stategraph's option slots (unresolved, as SetEndChallengeOption stored them), the win flag and Killed It.
    void setup(std::vector<EndMissionOption> slots, bool won, bool killed_it);
    // The option the player chose (resolved), once; the screen asks to close after a choice.
    std::optional<EndMissionOption> take_choice() { auto c = choice_; choice_.reset(); return c; }
    std::optional<EndMissionOption> option_for(FeInput) const; // as ThrowdownResultsScreen::option_for
    std::vector<std::string> sounds; // Audio.PlaySound cue names (FE_SOUND_RESULTS_SCREEN), drained by the host
protected:
    bool on_input(FeInput) override;
    std::optional<AptValue> native(std::string_view object, std::string_view method, std::span<const AptValue> args) override;
private:
    std::vector<EndMissionOption> slots_;
    bool won_ = true, killed_it_ = false;
    std::optional<EndMissionOption> choice_;
};
}
