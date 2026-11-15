// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "skate3/assets/apt_renderer.hpp"
namespace skate3::assets {
struct MissionEntryModel {
    enum class View { hidden, nearby, confirmation } view=View::hidden;
    std::string title,description,family;
    std::vector<std::string> objectives;
    // ==== career story ==== the Kill It list and the challenge's standing (controls/challenge_info, session notes
    // poster-killit-report.md): HUDComponents.SignUp_GetNumObjectives(killed) / SignUp_GetObjectiveTitle(index, killed),
    // Mission.IsChallengeKillable / IsChallengeOwned / IsChallengeKilled. Killable and not owned: the two lists cross-fade
    // ("Own it:" / "Kill it:"); killable and owned: the Kill it list alone; not killable: Own it alone.
    std::vector<std::string> killed_objectives;
    bool killable=false,owned=false,killed=false;
    // Mission.AreRewardsShownForChallenge / GetBoardSalesReward(isMap, killedBlock): the board sales of the Owned and the
    // Killed block; the movie's InitRewards shows a line while its amount is > 0 and not earned yet.
    bool rewards_shown=false;std::uint32_t owned_reward=0,killed_reward=0;
    bool can_accept=false;
};
// Plays the original actionoverlay2/challenge_signup movies and imported controls.
// Does not synthesize UI geometry, positions, icons, animation or button art.
class MissionEntryScreen {
public:
    using TextureLookup=std::function<const AptTextureBinding*(std::string_view)>;
    MissionEntryScreen(std::shared_ptr<const AptMovieContext> overlay,std::shared_ptr<const AptMovieContext> poster,MissionEntryModel&,TextureLookup);
    ~MissionEntryScreen();
    void update(double seconds);
    void render(std::vector<render::UiVertex>&,std::vector<render::UiBatch>&)const;
    std::vector<std::string> warnings()const;
    std::vector<std::u16string> visible_texts()const;
    AptPlayer* poster_player() const;
    AptPlayer* overlay_player() const;
private:
    struct Movie;
    std::unique_ptr<Movie> overlay_,poster_;
    MissionEntryModel& model_;
    MissionEntryModel::View previous_=MissionEntryModel::View::hidden;
};
}
