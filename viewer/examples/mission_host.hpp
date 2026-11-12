#pragma once
#include "skate3/missions/entry.hpp"
#include "skate3/io/long_path.hpp"
#include "skate3/assets/mission_entry.hpp"
#include "skate3/assets/challenge_map.hpp"
#include "skate3/assets/hud_central.hpp"
#include "skate3/viewer/debug_viewer.hpp"
#include "world_directory.hpp"
#include <windows.h>
#include <Xinput.h>
#include <iostream>
#include <limits>
#include <memory>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <utility>
#include <fstream>
#include <map>
#include <optional>
#include <deque>
#include <set>
#include <sstream>
#include <iomanip>
#include <cmath>
namespace skate3::viewer::host {
// Gameplay facts for the objective natives, produced by the scoring module (deck viewer score_feed.hpp).
struct GameplayTelemetry {
    std::uint64_t tick = 0;      // producer tick; a tick is consumed once
    bool in_sequence = false, sequence_completed = false, wiping_out = false, went_off_board = false;
    std::vector<std::set<std::string>> completed_trick_groups; // groups of each trick completed this tick
    std::vector<std::string> completed_tricks;                 // their scoring_trick collection names
    bool off_board = false, on_ground = false, grinding = false, manualing = false, nose_manual = false;
    float manual_length = 0, manual_time = 0, grind_length = 0, current_spin_degrees = 0;
    std::optional<float> grind_finished_length, sequence_points;
    bool air_finished = false; float air_spin_degrees = 0, air_height = 0; int air_body_flips = 0;
};
class MissionHost {
    missions::Catalog catalog_;
    missions::CareerProgression career_;
    bool content_browser_{};
    std::string active_district_;
    missions::EntryController entries_;
    const missions::Mission* initial_{};
    std::unique_ptr<missions::ObjectiveRuntime> runtime_;
    std::uint64_t last_tick_=(std::numeric_limits<std::uint64_t>::max)();
    std::vector<missions::PredicateResult> results_;
    std::string error_,last_log_;
    WORD previous_buttons_{};
    std::string requested_id_;
    bool wiping_=false;float out_of_range_seconds_=0.f;
    // cChallengeObjective::mCompletedTricks: the last 32 tricks completed while the objective is active (S2
    // objectives.rs TrickCompleteMsg; INFERRED for Skate 3), held here as their trick-group sets.
    std::deque<std::set<std::string>> completed_groups_;
    std::set<std::string> latched_;   // owned objectives whose predicate has returned true
    // cChallengeObjective accumulators (S2 objectives.rs; reset with the objective): trick history, grind lengths,
    // sequence points, the last finished air. INFERRED for Skate 3.
    std::deque<std::string> completed_names_;
    struct Accumulators { float last_grind=0,max_grind_seq=0,total_grind_seq=0,total_grind=0,last_sequence_points=0,accumulated_points=0;
                          float air_spin=0,air_height=0; int air_flips=0; } acc_{};
    std::uint64_t telemetry_tick_=(std::numeric_limits<std::uint64_t>::max)();
    std::string completed_title_;
    bool freeplay_{};
    const WorldDirectory* worlds_{}; // ==== worlds ==== every world's map (set by the host; null keeps the University / city-maps lookup)
    // ==== worlds ==== walk-in travel: the `teleports` challenge (ChallengeType 45, Lua stategraph `teleport`) whose TeleporterTrigger
    // volume the skater is in shows the sign-up HUD; D-pad Up posts cMsgTeleporterSignUp (SignUpHUD::UpdateDPadUp 826660F0) and the
    // Lua's yes/no popup then calls Teleport.ToWorldFileLocation(TeleportExitLocation). The popup is not ported: D-pad Up travels.
    const missions::Mission* teleport_nearby_{};
    std::string teleport_request_;
    std::optional<std::array<float,16>> teleport_matrix_; // the last map destination's locator (a location, a challenge start)
public:
    // ==== skate.Park ==== the park's teleporters (block E slots, 8286D6E8): a `teleports` interaction per slot, labelled
    // ID_COMMON_TELEPORT, whose entry volume skpk_teleporter_entry_vol_%u is a 2 x 2 x 2 half-extent box at the start matrix and
    // whose exit is the end matrix (remaining.md 7.3; the HUD wording INFERRED from the shared `teleports` machinery).
    struct ParkTeleport{std::array<float,16> start{},end{};};
    void set_park_teleports(std::vector<ParkTeleport> t){park_teleports_=std::move(t);park_teleport_nearby_.reset();}
    bool take_park_teleport(){return std::exchange(park_teleport_taken_,false);}
private:
    std::vector<ParkTeleport> park_teleports_;std::optional<std::size_t> park_teleport_nearby_;bool park_teleport_taken_=false;
    // A map location: an fe_locations row ("fe:") or a skate.Park world row ("park:<world>").
    static bool location_id(std::string_view id){return id.starts_with("fe:")||id.starts_with("park:");}
    // The world (WorldStream) a Locations row goes to: its district's, or for a skate.Park row the park world's stream.
    std::string location_world(const missions::MapDistrict& d,const missions::MapLocation& l)const{
        if(!d.world.empty())return d.world;
        if(l.id.starts_with("park:")&&worlds_)if(const auto* w=worlds_->find(l.id.substr(5)))return w->stream;
        return {};
    }
public:
    // Heading of a locator in the --spawn-yaw convention, atan2(Z.x, Z.z): Actor::Teleport takes the locator matrix as is
    // (maps-tu3-travel.md); TeleportPlayerNow 82DB8998 takes row 2 (Z) with Y zeroed as the deck's forward (RECOVERED).
    static float locator_yaw(const std::array<float,16>& m){return std::atan2(m[8],m[10])*57.29578f;}
private:
    // The challenge map's world -> map transform (sub_8268DB68): world tMapInfo {A, B, C, D, E, F} (field 20BBC594CD2FAEF8)
    // and Vector2 (B88A4034D63E905E), keyed by lower-case world name. private/mission-data/world-mapinfo.tsv, read from
    // the attrib world collections (inherited fields resolved).
    std::map<std::string,std::array<float,8>> map_info_;
    void read_map_info(const std::filesystem::path& file){
        skate3::io::ifstream in(file);std::string line;
        while(std::getline(in,line)){
            std::vector<std::string> f;std::size_t at=0;
            for(std::size_t tab;(tab=line.find('\t',at))!=std::string::npos;at=tab+1)f.push_back(line.substr(at,tab-at));
            f.push_back(line.substr(at));
            if(f.size()<11||f[0]=="world")continue;
            std::array<float,8> v{};
            try{for(std::size_t k=0;k<8;++k)v[k]=std::stof(f[3+k]);}catch(const std::exception&){continue;}
            map_info_[lower_ascii(f[0])]=v;
        }
    }
    static std::string lower_ascii(std::string v){for(auto& c:v)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return v;}
    // pos = (x, z) + Vector2; out = (E / (A - B) * (pos.x - centre.x) * 0.99, F / (C - D) * (pos.y - centre.y) * 0.95)
    // (0.99 @820ED5E8, 0.95 @82072818), no clamp; added to the map component clip's stage origin.
    std::optional<std::array<float,2>> map_offset(const std::string& world,float x,float z)const{
        const auto it=map_info_.find(lower_ascii(world));
        if(it==map_info_.end())return std::nullopt;
        const auto& [a,b,c,d,e,f,ox,oy]=it->second;
        const float w=a-b,h=c-d;
        if(w==0.f||h==0.f)return std::nullopt;
        return std::array<float,2>{e/w*(x+ox-(b+w*.5f))*.99f,f/h*(z+oy-(d+h*.5f))*.95f};
    }
    // A career-start operation that belongs to a DLC pack's starting graph: it activates a challenge of a DLC world (worlds.tsv package
    // column) or an action whose completion challenge is one.
    bool dlc_start_operation(const missions::ProgressionOperation& op)const{
        const auto dlc_mission=[&](std::string_view id){
            const auto* m=catalog_.find(id);const auto* w=m&&worlds_?worlds_->find(m->district):nullptr;
            return w&&!w->package.empty()&&w->package!="-";};
        if(op.method=="ChallengeStatus.ActivateChallenge")return dlc_mission(op.target);
        for(const auto& a:catalog_.completion_actions)if(a.id==op.target)return dlc_mission(a.mission);
        return false;
    }
    // ==== missions ==== follow the leader (deck viewer, challenge_ai_lines.hpp): Leader.GetDistanceToSkater /
    // GetDistanceToNearestAISkater inputs and a session-marker use, held until the next objective tick consumes them.
    std::optional<float> leader_distance_,nearest_ai_distance_;
    bool marker_used_{};
    std::uint64_t accepts_{},completions_{};
    std::string last_completed_id_;
    // ==== missions ==== objectives_shared volume handler h_7D651E5976F7947C (RECOVERED): when the leader enters
    // FTLEndVolume the AI is pinned, the DistanceMeter hidden and FollowTheLeaderRemainingTimer =
    // ChallengeTimer.AddHUDCountdownTimer(10.0) starts with the TimerHUD; its expiry is the challenge timer end, evaluated
    // by h_F391D911B79101B2 as eChallengeFlow.Lose -> CentralMessageHALIDChallengeFailed -> the end screen.
    std::optional<float> follow_remaining_;
    bool leader_end_volume_reached_{};
    std::uint64_t failures_{};
    std::string last_failed_id_,failed_message_;
    static std::string format_objective(std::string value,std::optional<float> distance_meters){
        constexpr std::string_view token="{0:distance.1}";
        if(distance_meters){
            std::ostringstream formatted;formatted<<std::fixed<<std::setprecision(1)<<(*distance_meters*3.f);
            const auto replacement=formatted.str()+" ft";
            for(std::size_t at=0;(at=value.find(token,at))!=std::string::npos;at+=replacement.size())value.replace(at,token.size(),replacement);
        }
        return value;
    }
public:
    MissionHost(const std::filesystem::path& bundle,std::string_view id,std::string district="DIST_University",bool content_browser=false,bool freeplay=false):catalog_(missions::Catalog::read(bundle)),career_(catalog_),content_browser_(content_browser),active_district_(std::move(district)),entries_(catalog_,active_district_),freeplay_(freeplay){
        if(!content_browser_&&catalog_.career_start.empty())throw std::runtime_error("Career startup data missing; regenerate the mission bundle");
        read_map_info(bundle.parent_path().parent_path()/"mission-data"/"world-mapinfo.tsv");
        entries_.set_admission([this](std::string_view mission){return content_browser_||career_.available(mission);});
        requested_id_=std::string(id);
        initial_=catalog_.find(id);
        if(id.empty()||location_id(id)||(!content_browser_&&!career_.available(id)))for(const auto& m:catalog_.missions)if((content_browser_||career_.available(m.id))&&m.district==active_district_&&m.start&&!m.owned_objectives.empty()){initial_=&m;break;}
        // A map location (fe:) opens its district even when no mission there is unlocked yet: any mission of the district only serves as the placeholder definition.
        if(!initial_&&(id.empty()||location_id(id)))for(const auto& m:catalog_.missions)if(m.district==active_district_&&m.start){initial_=&m;break;}
        if(!initial_&&(id.empty()||location_id(id))&&!catalog_.missions.empty())initial_=&catalog_.missions.front();
        if(!initial_)throw std::runtime_error("Mission not in bundle district: "+std::string(id));
        std::cout<<"MISSION_ENTRY district="<<active_district_<<" initial="<<initial_->id<<"; original signup HUD/poster; native progression admission and mission completion pending\n";
    }
    missions::CareerProgression::Snapshot career_snapshot() const { return career_.snapshot(); }
    // ==== worlds ==== TU3 re-activates every persistent progression action that has not fired whenever a career starts or loads
    // (827CEA60, research/SAVE_CAREER.md 3.1), so a save made before a DLC pack's starting action fired still gets that pack's challenges
    // (Danny Way's walk-in teleports among them). The port keeps no DLC starting-action ids: on a restore it re-applies the DLC part of
    // the career start (activations of DLC worlds' challenges, or of actions completed by them), skipping completed challenges and fired
    // actions. INFERRED mapping; set_worlds must come first (without the world table nothing is re-applied).
    void restore_career(const missions::CareerProgression::Snapshot& state) {
        auto merged=state;std::size_t challenges=0,actions=0;
        for(const auto& op:catalog_.career_start){
            if(!dlc_start_operation(op))continue;
            if(op.method=="ChallengeStatus.ActivateChallenge"&&!merged.completed.contains(op.target))challenges+=merged.available.insert(op.target).second;
            else if(op.method=="Actions.ActivateAction"&&!merged.fired.contains(op.target))actions+=merged.actions.insert(op.target).second;
        }
        if(challenges||actions)std::cout<<"CAREER_DLC_START re-applied challenges="<<challenges<<" actions="<<actions<<" (unfired DLC starting actions, TU3 827CEA60)\n";
        career_.restore(merged);
        // --mission-inspect of a challenge the restored save has unlocked: open it (it was locked before the restore).
        if(const auto* wanted=catalog_.find(requested_id_);wanted&&wanted!=initial_&&!runtime_&&career_.available(wanted->id)&&wanted->start){
            initial_=wanted;std::cout<<"MISSION_ENTRY initial="<<initial_->id<<" (unlocked by the restored career)"<<std::endl;}
    }
    const std::string& active_district()const{return active_district_;}
    // ==== loading times ==== the Challenge Map's location rows as "id=world" (SKATE3_TEST_TELEPORT list)
    std::vector<std::string> location_ids()const{
        std::vector<std::string> out;
        for(const auto& d:catalog_.map_districts)for(const auto& location:d.locations)out.push_back(location.id+"="+location_world(d,location));
        return out;
    }
    std::string destination_district(std::string_view id)const{
        for(const auto& location:catalog_.locations)if(location.id==id)return catalog_.district;
        for(const auto& d:catalog_.map_districts)for(const auto& location:d.locations)if(location.id==id)return location_world(d,location);
        if(const auto* m=catalog_.find(id))return m->district;
        throw std::runtime_error("Unknown map destination");
    }
    static bool iequals(std::string_view a,std::string_view b){return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),[](char x,char y){return std::tolower(static_cast<unsigned char>(x))==std::tolower(static_cast<unsigned char>(y));});}
    void set_worlds(const WorldDirectory* worlds){worlds_=worlds;}
    // The converted map of a world / stream: the world directory's (the installed maps, private/maps for DLC), else the old
    // private/University.skate and private/missions/city-maps packages.
    std::filesystem::path district_map(std::string_view district)const{
        if(worlds_&&!district.empty())if(auto map=worlds_->map(district);!map.empty())return map;
        if(district=="DIST_University")return "private/University.skate";
        const auto name=std::string(district.starts_with("DIST_")?district.substr(5):district);
        const auto root=std::filesystem::path("private/missions/city-maps");
        if(!skate3::io::exists(root/(name+".json")))return {};
        return root/"maps"/(name+".skate");
    }
    // The running challenge (after accept, until completion / leaving), and how many accepts there have been.
    const missions::Mission* active_mission()const{return runtime_?&runtime_->mission():nullptr;}
    std::uint64_t accepts()const{return accepts_;}
    // The follow countdown (seconds left) while it runs; leader_arrived() starts it once per attempt.
    std::optional<float> follow_remaining()const{return follow_remaining_;}
    bool leader_reached_end_volume()const{return leader_end_volume_reached_;}
    bool follow_active()const{return runtime_!=nullptr;}
    // An objective of the running challenge already latched complete (its spline indicator stops glowing).
    bool objective_latched(std::size_t index)const{if(!runtime_)return true;const auto& o=runtime_->mission().objectives;return index>=o.size()||latched_.contains(o[index].name);} // a challenge is running (its endpoint indicator is up)
    bool leader_inside_end_volume(const missions::Point& position)const{
        const auto* mission=active_mission();if(!mission||!mission->follow_end_volume_id)return false;
        for(const auto& volume:mission->volumes)if(volume.id==*mission->follow_end_volume_id)return volume.contains(position);
        return false;
    }
    void leader_arrived(){
        if(!runtime_||!runtime_->mission().follow_max_distance_meters||follow_remaining_)return;
        leader_end_volume_reached_=true;
        follow_remaining_=10.f; // AddHUDCountdownTimer(10.0) in h_7D651E5976F7947C
        std::cout<<"MISSION_FOLLOW leader in FTLEndVolume: distance meter hidden, 10 s remaining timer started"<<'\n';}
    std::uint64_t failures()const{return failures_;} // challenge failed count (the failed central message edge)
    const std::string& last_failed_id()const{return last_failed_id_;}
    const std::string& failed_message()const{return failed_message_;}
    std::uint64_t completions()const{return completions_;} // MISSION_COMPLETE count (the central message edge)
    std::string central_complete_message()const{return runtime_?runtime_->mission().central_complete:std::string{};}
    std::optional<int> follow_indicator()const{return runtime_?runtime_->follow_indicator():std::nullopt;}
    void set_leader_telemetry(std::optional<float> leader,std::optional<float> nearest_ai){leader_distance_=leader;nearest_ai_distance_=nearest_ai;}
    void note_session_marker_used(){marker_used_=true;}
    const missions::Mission& definition()const{return runtime_?runtime_->mission():entries_.selected()?*entries_.selected():*initial_;}
    // The authored challenge start is recovered from the retail mission bundle's locator transform.
    std::optional<std::array<float,16>> active_spawn_transform()const{
        if(!runtime_)return std::nullopt;
        const auto& mission=runtime_->mission();
        // The retail StartLocation's player slot 0 (objectives_shared spawn: AI.RepositionAI(LocalPlayerID, StartLocation)),
        // exported for every challenge from missions.big. The sign-up locator is only a fallback.
        return mission.challenge_start ? mission.challenge_start : mission.start;
    }
    std::optional<std::array<float,16>> active_leader_spawn_transform()const{
        if(!runtime_)return std::nullopt;
        return runtime_->mission().leader_start;
    }
    std::string active_description()const{return runtime_?runtime_->mission().description:std::string{};}
    assets::HudObjectiveModel objective_hud_model()const{
        assets::HudObjectiveModel model;
        const auto* mission=active_mission();if(!mission)return model;
        model.visible=true;model.activity_title=mission->title;
        for(auto index:mission->owned_objectives)if(index<mission->objectives.size()){
            model.objectives.push_back(format_objective(mission->objectives[index].label_hint,mission->follow_max_distance_meters));
            model.completed.push_back(latched_.contains(mission->objectives[index].name));
            model.checkbox_rows.push_back(mission->follow_max_distance_meters.has_value());
        }
        return model;
    }
    assets::HudDistanceModel distance_hud_model()const{
        assets::HudDistanceModel model;
        const auto* mission=active_mission();
        if(mission&&mission->follow_max_distance_meters&&leader_distance_&&*leader_distance_>=0.f&&!follow_remaining_){ // hidden once the leader is in FTLEndVolume
            model.visible=true;model.meters=leader_distance_;model.max_meters=mission->follow_max_distance_meters;
        }
        return model;
    }
    void populate_map(assets::ChallengeMapModel& model)const{
        const auto text=[](const std::string& value){
            const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0);
            std::wstring out(static_cast<std::size_t>(n),L'\0');
            if(n)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),out.data(),n);
            return std::u16string(out.begin(),out.end());
        };
        model.items.clear();model.super_categories={u"ID_MAP_FILTER_CHALLENGE_ACTIVE",u"ID_MAP_FILTER_CHALLENGE_COMPLETED",u"ID_MAP_FILTER_LOCATION"};model.listings.assign(3,{});model.super_category=0;
        for(const auto& filter:catalog_.map_filters){
            assets::ChallengeMapModel::Item category;category.text=text(filter.label);category.helper=text(filter.helper);
            assets::ChallengeMapModel::Item done_category=category; // map_listing completed predicate: the career's completed challenges
            for(const auto& m:catalog_.missions){
                if(!content_browser_&&!career_.available(m.id))continue;
                if(!m.start||m.title.empty()||m.id=="ots_ind_01")continue;
                const auto match=missions::evaluate_map_filter(m,filter);
                if(!match.error.empty())throw std::runtime_error("Original map filter "+filter.id+" failed: "+match.error);
                if(!match.value.value_or(false))continue;
                // No helper text: TU3's HasHelper (826485A0) is true only for map_filter / map_listing rows (the category above).
                assets::ChallengeMapModel::Item row;row.mission_id=m.id;row.text=text(m.title);row.description=text(m.description);
                row.can_travel=m.district==active_district_||!district_map(m.district).empty();row.can_sign_up=row.can_travel&&(!m.owned_objectives.empty()||(m.family=="tutorial"&&!m.objectives.empty()));
                for(auto index:m.owned_objectives)if(index<m.objectives.size()&&!m.objectives[index].label_hint.empty())row.objectives.push_back(text(m.objectives[index].label_hint));
                if(m.start)row.map_offset=map_offset(m.district,(*m.start)[12],(*m.start)[14]); // the cursor; its ChallengeIcon is not ported
                (!content_browser_&&career_.completed(m.id)?done_category:category).children.push_back(std::move(row));
            }
            if(!category.children.empty())model.listings[0].items.push_back(std::move(category));
            if(!done_category.children.empty())model.listings[1].items.push_back(std::move(done_category));
        }
        const auto lower=[](std::string v){for(auto& c:v)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return v;};
        for(const auto& d:catalog_.map_districts){ // retail listing order; destinations in another district need cross-district travel (not wired for locations yet)
            assets::ChallengeMapModel::Item district;district.text=text(d.title);district.helper=text(d.helper);
            // A location row has no helper text (HasHelper 826485A0: map_filter / map_listing only); its description and photo
            // show in the details panel (CIC, ChallengeMapScreen::location_image).
            for(const auto& location:d.locations){assets::ChallengeMapModel::Item row;row.mission_id=location.id;row.text=text(location.title);row.description=text(location.description);
                const auto world=location_world(d,location);row.can_travel=!world.empty()&&(iequals(world,active_district_)||!district_map(world).empty());
                // A skate.Park row draws no map icon: the icon block is suppressed for IsSkatePark worlds (their rows show a park screenshot).
                if(!location.id.starts_with("park:"))row.map_offset=map_offset(d.world,location.transform[12],location.transform[14]);
                row.map_icon="teleport"; // fe_locations.Icon default
                district.children.push_back(std::move(row));}
            std::stable_sort(district.children.begin(),district.children.end(),[](const auto& a,const auto& b){return a.text<b.text;});
            if(!district.children.empty())model.listings[2].items.push_back(std::move(district));
        }
        // Original map_listing progression_active/completed predicates reject
        // NoProfileFreeSkate and ProfileFreeSkate. Completed also needs genuine
        // completed challenges. Content inspection deliberately shows all data.
        if(!content_browser_){
            if(freeplay_){model.super_categories.erase(model.super_categories.begin(),model.super_categories.begin()+2);model.listings.erase(model.listings.begin(),model.listings.begin()+2);}
            else if(std::none_of(catalog_.missions.begin(),catalog_.missions.end(),[&](const auto& m){return career_.completed(m.id);})){model.super_categories.erase(model.super_categories.begin()+1);model.listings.erase(model.listings.begin()+1);}
        }
        model.items=model.listings[0].items;model.selected=0;model.sub_listing=false;model.teleport_request.clear();model.signup_request=false;model.stuff_title.clear();
    }

    // ==== world streaming ==== where teleport_to(id) puts a map location (fe: / park: rows), without doing it: the first stream focus
    // of a Challenge Map arrival (the district's blocking texture load then serves the destination, not the map's spawn).
    std::optional<missions::Point> location_position(std::string_view id)const{
        for(const auto& location:catalog_.locations)if(location.id==id){const auto& s=location.transform;return missions::Point{s[12],s[13],s[14]};}
        for(const auto& d:catalog_.map_districts)for(const auto& location:d.locations)
            if(location.id==id&&iequals(location_world(d,location),active_district_)){const auto& s=location.transform;return missions::Point{s[12],s[13],s[14]};}
        return std::nullopt;
    }
    missions::Point teleport_to(std::string_view id){
        // ==== teleport-respawn ==== the district's own fe_locations rows teleport through the locator too (cTeleportManager::
        // TeleportLocalToWorldLocation 82864628, onboard 0: the map's Location rows): without the matrix the viewer fell back to its
        // HOST drop at the locator (+1 m, no Teleporting 702, no skeleton reset), which kicked a riding / airborne skater off the board.
        for(const auto& location:catalog_.locations)if(location.id==id){runtime_.reset();entries_.leave();reset();const auto& s=location.transform;teleport_matrix_=s;std::cout<<"MISSION_MAP location "<<location.id<<" locator="<<location.locator<<'\n';return {s[12],s[13],s[14]};}
        for(const auto& d:catalog_.map_districts)for(const auto& location:d.locations)if(location.id==id&&iequals(location_world(d,location),active_district_)){runtime_.reset();entries_.leave();reset();const auto& s=location.transform;teleport_matrix_=s;std::cout<<"MISSION_MAP location "<<location.id<<" locator="<<location.locator<<" district="<<location_world(d,location)<<'\n';return {s[12],s[13],s[14]};}
        const auto* m=catalog_.find(id);if(freeplay_||!m||!m->start||m->district!=active_district_||(!content_browser_&&!career_.available(id)))throw std::runtime_error("Invalid or locked map mission entry");
        runtime_.reset();entries_.leave();initial_=m;reset();const auto& s=*m->start;teleport_matrix_=s; // "Go there": the challenge's start (MapStartLocation / Location)
        std::cout<<"MISSION_MAP teleport "<<m->id<<" (HOST locator reset; native travel pending)\n";return {s[12],s[13],s[14]};
    }
    // ==== missions ==== FrontEndState_EndChallengeOptions OptionSelect 825F13F8 Retry: run the challenge again from its
    // authored start (the accept edge in the viewer re-places the player and the leader). The career keeps its progress.
    bool restart(std::string_view id){
        const auto* m=catalog_.find(id);if(freeplay_||!m)return false;
        entries_.leave();initial_=m;reset();
        runtime_=std::make_unique<missions::ObjectiveRuntime>(*m);++accepts_;completed_title_.clear();follow_remaining_.reset();leader_end_volume_reached_=false;
        last_tick_=(std::numeric_limits<std::uint64_t>::max)();
        std::cout<<"MISSION_ENTRY retry "<<m->id<<'\n';return true;}
    const std::string& last_completed_id()const{return last_completed_id_;}
    // ==== missions ==== SignUp.SetAutoSignUp (completion scripts, RECOVERED): the challenge whose sign-up opens after the
    // end screen's Continue. Taken once; the viewer moves the player to its sign-up and opens the poster (user retail
    // captures 2026-11-03: Get Your Trick On after PCU Tour, This Is How We Do It after Get Your Trick On).
    std::optional<std::string> take_auto_signup(){
        auto id=career_.take_auto_signup();if(!id||freeplay_)return std::nullopt;
        const auto* m=catalog_.find(*id);if(!m||m->district!=active_district_||!m->start)return std::nullopt;
        return id;}
    void map_signup(std::string_view id){if(freeplay_||!entries_.open(id))throw std::runtime_error("Map challenge has no source-backed signup in this mode");std::cout<<"MISSION_ENTRY map confirmation "<<id<<'\n';}
    bool modal()const{return entries_.state()==missions::EntryController::State::confirmation;}
    void reset(){if(runtime_)runtime_->reset();results_.clear();error_.clear();last_tick_=(std::numeric_limits<std::uint64_t>::max)();completed_groups_.clear();latched_.clear();completed_names_.clear();acc_={};follow_remaining_.reset();leader_end_volume_reached_=false;}
    bool input(WORD buttons,bool key_accept,bool key_decline,bool paused,std::string_view scripted={},bool suppress_actions=false){
        if(freeplay_)return false;
        const auto pressed=[&](WORD bit){return (buttons&bit)&&!(previous_buttons_&bit);};
        const bool open=pressed(XINPUT_GAMEPAD_DPAD_UP)||scripted=="up"; // D-pad up only (F3 is the viewer's frame-rate cap toggle)
        const bool accept=key_accept||pressed(XINPUT_GAMEPAD_A)||scripted=="accept";
        const bool decline=key_decline||pressed(XINPUT_GAMEPAD_B)||scripted=="decline";
        previous_buttons_=buttons;
        // Continue can open the next auto-sign-up poster while A is still held.
        // Synchronize the edge latch but consume this transition tick so the
        // held button cannot accept the newly opened poster on the next tick.
        if(suppress_actions)return true;
        if(paused)return false;
        if(modal()){
            if(decline){std::cout<<"MISSION_ENTRY decline "<<definition().id<<'\n';entries_.decline();}
            else if(accept){runtime_=std::make_unique<missions::ObjectiveRuntime>(*entries_.selected());entries_.accept();++accepts_;follow_remaining_.reset();leader_end_volume_reached_=false;results_.clear();completed_groups_.clear();latched_.clear();completed_title_.clear();completed_names_.clear();acc_={};last_tick_=(std::numeric_limits<std::uint64_t>::max)();std::cout<<"MISSION_ENTRY accept "<<definition().id<<" (objective probe; native mission admission pending)\n";}
            return true;
        }
        if(open&&park_teleport_nearby_){teleport_matrix_=park_teleports_[*park_teleport_nearby_].end;park_teleport_taken_=true;std::cout<<"TELEPORT park slot "<<*park_teleport_nearby_<<'\n';return true;}
        if(open&&teleport_nearby_){teleport_request_=teleport_nearby_->id;std::cout<<"TELEPORT sign-up "<<teleport_request_<<" -> "<<teleport_nearby_->teleport->world<<" "<<teleport_nearby_->teleport->locator<<" (the yes/no popup is not ported)\n";return true;}
        if(open&&entries_.open()){std::cout<<"MISSION_ENTRY confirmation "<<definition().id<<'\n';return true;}
        return false;
    }
    // ==== worlds ==== the walk-in teleport the player signed up for (once), and its exit.
    std::string take_teleport_request(){return std::exchange(teleport_request_,{});}
    const missions::Mission::TeleportExit* teleport_exit(std::string_view id)const{const auto* m=catalog_.find(id);return m&&m->teleport?&*m->teleport:nullptr;}
    // The locator of the last teleport_to (once): a Challenge Map destination travels as TeleportLocalToWorldLocation(onboard 0).
    std::optional<std::array<float,16>> take_teleport_matrix(){return std::exchange(teleport_matrix_,std::nullopt);}
    void fill(assets::MissionEntryModel& model)const{
        model={};if(freeplay_)return;
        const auto* selected=entries_.selected();
        if(!selected&&park_teleport_nearby_){model.view=assets::MissionEntryModel::View::nearby;model.title="ID_COMMON_TELEPORT";return;}
        if(runtime_)return;
        if(!selected&&teleport_nearby_){model.view=assets::MissionEntryModel::View::nearby;model.title=teleport_nearby_->title;model.family=teleport_nearby_->family;return;} // the SignUpHUD's teleport prompt
        if(!selected)return;
        model.view=modal()?assets::MissionEntryModel::View::confirmation:assets::MissionEntryModel::View::nearby;
        model.title=selected->title;model.description=selected->description;model.family=selected->family;model.can_accept=!selected->objectives.empty();
        for(auto index:selected->owned_objectives)if(index<selected->objectives.size()&&!selected->objectives[index].label_hint.empty())model.objectives.push_back(format_objective(selected->objectives[index].label_hint,selected->follow_max_distance_meters));
    }
    void step(missions::Point point,std::uint64_t tick,const GameplayTelemetry* telemetry=nullptr){
        if(freeplay_)return;
        if(tick==last_tick_)return;last_tick_=tick;entries_.update(point);
        const auto* was=teleport_nearby_;teleport_nearby_=nullptr;
        if(!runtime_&&!modal())for(const auto& m:catalog_.missions){
            if(!m.teleport||!iequals(m.district,active_district_)||!(content_browser_||career_.available(m.id)))continue;
            for(const auto& v:m.volumes)if(v.id==m.teleport->volume&&v.supported&&v.contains(point))teleport_nearby_=&m;
        }
        if(teleport_nearby_!=was&&teleport_nearby_)std::cout<<"TELEPORT nearby "<<teleport_nearby_->id<<" ("<<teleport_nearby_->title<<")\n";
        const auto park_was=park_teleport_nearby_;park_teleport_nearby_.reset();
        if(!modal())for(std::size_t i=0;i<park_teleports_.size()&&!park_teleport_nearby_;++i){ // inside the oriented 2 x 2 x 2 box (free skate too)
            const auto& s=park_teleports_[i].start;const float d[3]{point[0]-s[12],point[1]-s[13],point[2]-s[14]};bool inside=true;
            for(int a=0;a<3;++a)inside=inside&&std::fabs(d[0]*s[4*a]+d[1]*s[4*a+1]+d[2]*s[4*a+2])<=2.f;
            if(inside)park_teleport_nearby_=i;}
        if(park_teleport_nearby_&&park_teleport_nearby_!=park_was)std::cout<<"TELEPORT park nearby slot "<<*park_teleport_nearby_<<'\n';
        if(runtime_){
            missions::Frame frame;frame.position=point;
            frame.distance_to_leader=leader_distance_;frame.distance_to_nearest_ai_skater=nearest_ai_distance_;
            frame.used_session_marker=std::exchange(marker_used_,false);
            if(telemetry&&telemetry->tick!=telemetry_tick_){ // fresh scoring tick: every ObjectiveLocomotion/Wipeout/Tricks input is real
                telemetry_tick_=telemetry->tick;
                frame.in_sequence=telemetry->in_sequence;frame.sequence_completed=telemetry->sequence_completed;
                frame.wiping_out=telemetry->wiping_out;frame.went_off_board=telemetry->went_off_board;
                std::set<std::string> this_frame;
                for(const auto& groups:telemetry->completed_trick_groups){
                    this_frame.insert(groups.begin(),groups.end());
                    if(completed_groups_.size()==32)completed_groups_.pop_front();
                    completed_groups_.push_back(groups);
                }
                std::set<std::string> current;for(const auto& g:completed_groups_)current.insert(g.begin(),g.end());
                frame.trick_groups=std::move(current);frame.trick_groups_this_frame=std::move(this_frame);
                fill_natives(*telemetry,frame);
            }
            try{results_=runtime_->update(frame);error_.clear();}catch(const std::exception& e){error_=e.what();}
            check_completion();
            if(runtime_&&follow_remaining_){ // one 60 Hz objective tick of the remaining timer
                *follow_remaining_-=1.f/60.f;
                if(*follow_remaining_<=0.f){
                    fail_follow("FollowTheLeaderRemainingTimer expired: eChallengeFlow.Lose");}
            }
            // Out of range (PROVISIONAL, user playtest 2026-11-03: retail fails a follower beyond FTLMaxFollowDistance).
            // No native loss path is recovered yet. A bail must not fail on its own (user report), so the check pauses
            // while the player wipes out and recovers, and needs 1 s continuously out of range.
            if(telemetry)wiping_=telemetry->wiping_out;
            if(wiping_)out_of_range_seconds_=0.f;
            else if(runtime_&&!follow_remaining_&&!leader_end_volume_reached_&&runtime_->mission().follow_max_distance_meters&&
                    leader_distance_&&*leader_distance_>*runtime_->mission().follow_max_distance_meters){
                out_of_range_seconds_+=1.f/60.f;
                if(out_of_range_seconds_>=1.f){out_of_range_seconds_=0.f;fail_follow("PROVISIONAL leader beyond FTLMaxFollowDistance for 1 s (not wiping out)");}
            }else out_of_range_seconds_=0.f;
        }
        const auto next=status();if(next!=last_log_){std::cout<<next<<'\n';last_log_=next;}
    }
    // Natives answered from the scoring telemetry (names and semantics: S2 objective_natives.rs; INFERRED for Skate 3).
    void fill_natives(const GameplayTelemetry& t,missions::Frame& frame){
        for(const auto& name:t.completed_tricks){if(completed_names_.size()==32)completed_names_.pop_front();completed_names_.push_back(name);}
        if(t.grind_finished_length){acc_.last_grind=*t.grind_finished_length;acc_.max_grind_seq=(std::max)(acc_.max_grind_seq,acc_.last_grind);acc_.total_grind_seq+=acc_.last_grind;acc_.total_grind+=acc_.last_grind;}
        if(t.sequence_points){acc_.last_sequence_points=*t.sequence_points;acc_.accumulated_points+=*t.sequence_points;}
        if(t.air_finished){acc_.air_spin=t.air_spin_degrees;acc_.air_height=t.air_height;acc_.air_flips=t.air_body_flips;}
        const auto value=[&](const char* key,double v){frame.values[key]=v;};
        const auto flag=[&](const char* key,bool v){frame.values[key]=v?1.0:0.0;frame.booleans.insert(key);};
        flag("Grind.IsGrinding",t.grinding);
        value("Grind.GetLastGrindLength",acc_.last_grind);value("Grind.GetMaxGrindLengthInSequence",(std::max)(acc_.max_grind_seq,t.grind_length));
        value("Grind.GetTotalGrindLengthInSequence",acc_.total_grind_seq+t.grind_length);value("Grind.GetTotalGrindLength",acc_.total_grind+t.grind_length);
        flag("ObjectiveAir.AirCompleted",t.air_finished);value("ObjectiveAir.GetDegreesOfSpin",acc_.air_spin);
        value("ObjectiveAir.GetCurrentDegreesOfSpin",t.current_spin_degrees);value("ObjectiveAir.GetNumBodyFlips",acc_.air_flips);value("ObjectiveAir.GetAirHeight",acc_.air_height);
        value("ObjectivePoints.GetSequencePoints",acc_.last_sequence_points);value("ObjectivePoints.GetFinishedSequenceScore",t.sequence_points.value_or(0.f));
        value("ObjectivePoints.GetAccumulatedPoints",acc_.accumulated_points);
        value("ObjectiveInfo.GetTotalNumCompletedObjectives",static_cast<double>(latched_.size()));
        value("ObjectiveInfo.NumUniqueTrickDone",static_cast<double>(std::set<std::string>(completed_names_.begin(),completed_names_.end()).size()));
        flag("ObjectiveGameInfo.IsOnlineGame",false);value("ObjectiveGameInfo.GetNumSkaters",1.0);
        flag("Manual.IsManualing",t.manualing);flag("Manual.IsNoseManualing",t.manualing&&t.nose_manual);flag("Manual.IsTailManualing",t.manualing&&!t.nose_manual);
        value("Manual.ManualDistance",t.manual_length);value("Manual.ManualTime",t.manual_time);
        value("Manual.NoseManualTime",t.nose_manual?t.manual_time:0.f);value("Manual.TailManualTime",t.nose_manual?0.f:t.manual_time);
        flag("ObjectiveLocomotion.IsOffBoard",t.off_board);flag("ObjectiveLocomotion.IsOnBoard",!t.off_board);flag("ObjectiveLocomotion.IsOnGround",t.on_ground);
        frame.memberships["Tricks.DidSpecificTrick"]=std::set<std::string>(completed_names_.begin(),completed_names_.end());
        frame.memberships["Tricks.DidSpecificTrickThisFrame"]=std::set<std::string>(t.completed_tricks.begin(),t.completed_tricks.end());
    }
    // Objective completion: an owned objective whose original predicate returns true is complete (latched, as a
    // cChallengeObjective leaves Active); the challenge completes when every owned objective is complete and its
    // points requirement is met (PointRequirement 0 for these). INFERRED from the S2 objective-group flow; the S3
    // challenge state graph / message handlers that also run on completion are not ported.
    void fail_follow(std::string_view reason){
        if(!runtime_)return;
        const auto& m=runtime_->mission();last_failed_id_=m.id;failed_message_=m.central_failed;++failures_;
        std::cout<<"MISSION_FAILED "<<m.id<<" ("<<reason<<")"<<'\n';
        runtime_.reset();entries_.leave();results_.clear();completed_groups_.clear();latched_.clear();follow_remaining_.reset();}
    void check_completion(){
        const auto& m=runtime_->mission();
        for(const auto& r:results_)if(r.error.empty()&&r.value.value_or(false))
            for(auto index:m.owned_objectives)if(index<m.objectives.size()&&m.objectives[index].name==r.objective&&latched_.insert(r.objective).second)
                std::cout<<"MISSION_OBJECTIVE complete "<<m.id<<" "<<r.objective<<" ("<<latched_.size()<<"/"<<m.owned_objectives.size()<<")\n";
        if(m.owned_objectives.empty()||latched_.size()<m.owned_objectives.size())return;
        const std::string id=m.id,title=m.title;
        const bool advanced=career_.complete(id);
        std::cout<<"MISSION_COMPLETE "<<id<<(advanced?" (career progression applied)":" (no career change: already completed or not admissible)")<<'\n';
        completed_title_=title;last_completed_id_=id;++completions_;follow_remaining_.reset();runtime_.reset();entries_.leave();results_.clear();completed_groups_.clear();latched_.clear();
    }
    std::string status()const{
        if(freeplay_)return "Free Play";
        if(modal())return definition().title+" | A accept | B decline";
        if(!runtime_&&teleport_nearby_&&!entries_.selected())return teleport_nearby_->title+" | D-pad Up travel";
        if(!runtime_&&!completed_title_.empty()&&!entries_.selected())return "COMPLETED: "+completed_title_;
        if(!runtime_)return entries_.selected()?definition().title+" | D-pad Up sign up":"Mission entries | skate to a start location";
        if(definition().family=="own_the_spots")return "OWN THE SPOT: "+definition().title+" | own "+std::to_string(definition().spot?int(definition().spot->own):0)+" / kill "+std::to_string(definition().spot?int(definition().spot->kill):0)+" | live scoring/admission pending";
        // Only owned objectives decide this challenge; bundled objectives of other missions (e.g. a shared Industrial
        // follow objective) may fail their own district checks without blocking it.
        const auto owned=[&](const std::string& name){const auto& m=definition();for(auto i:m.owned_objectives)if(i<m.objectives.size()&&m.objectives[i].name==name)return true;return false;};
        std::size_t blocked=0;std::string first;for(const auto& r:results_)if(!r.error.empty()&&owned(r.objective)){++blocked;if(first.empty())first=r.objective+": "+r.error;}
        return "MISSION: "+definition().title+" | objectives "+std::to_string(latched_.size())+"/"+std::to_string(definition().owned_objectives.size())
            +(blocked?" | missing gameplay APIs "+std::to_string(blocked)+" ("+first+")":"")+(error_.empty()?"":" | "+error_);
    }
    void draw(render::DebugDraw&)const{} // Original world-ribbon renderer not ported; no substitute marker art.
};
}
