// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::missions {
using Point = std::array<float,3>;
struct Volume {
    std::uint64_t id{};
    std::string name, unsupported_reason;
    bool supported{};
    Point center{}, half{};
    std::array<Point,3> axes{};
    bool contains(Point point) const; // HOST point-in-authored-box, not native skater overlap.
};
struct Objective { std::string id, name, label_hint, source, source_record; };
struct Mission {
    std::string id, title, description, family, district;
    std::optional<float> follow_max_distance_meters;
    // challenge_local_data fields retained from the user's retail db.big export.
    // Values are optional because different challenge families do not author every FTL field.
    std::optional<float> countdown_delay_seconds, team_introduction_delay_seconds;
    std::optional<float> out_of_bounds_seconds, replay_wait_seconds;
    bool spawn_offboard{}, reset_ai_lines_on_bail{}, reset_ai_lines_on_session_marker{};
    bool reset_objectives_on_session_marker{};
    std::string central_complete, central_failed, central_return_to_area, central_team_indication;
    std::string audio_player_restart, audio_player_failed, audio_player_quit, audio_player_succeed, audio_player_won;
    std::uint32_t challenge_type=0xffffffffu;
    std::vector<std::string> map_tags;
    struct SpotRequirements { float own{},kill{}; };
    std::optional<SpotRequirements> spot;
    float signup_half_extent{}; // Original global field8022BA64CB8E431D (native bbox generation).
    std::optional<std::array<float,16>> start;
    std::optional<std::array<float,16>> challenge_start;
    // S3MIS015: second authored mission-start spawn slot (FTL AI leader).
    std::optional<std::array<float,16>> leader_start;
    struct EndpointIndicator {
        std::uint64_t spline_guid;
        std::array<float,16> transform;
    };
    std::optional<EndpointIndicator> endpoint_indicator;
    // S3MIS016: every objective's spline VisualIndicators (ribbon_indicator / ribbon_spline, e.g. the glowing grind
    // spline of film_univ_05). `objective` indexes `objectives`.
    struct SplineIndicator { std::uint32_t objective{}; std::uint32_t source{}; /* 0: visual_indicators_sk82 shape at a locator; 1: world-space spline in the challenge arena (grind highlight) */ std::uint64_t spline_guid{}; std::array<float,16> transform{};
        std::vector<std::array<std::array<float,4>,4>> segments; /* source 1: the arena cubic (a,b,c,d), world space */ };
    std::vector<SplineIndicator> spline_indicators;
    // S3MIS013: challenge global data SignupCameraLocation / SignupCameraDirection / SignupCameraFOV (degrees), present
    // when SignupCameraEnabled (field names RECOVERED by attrib hash: B4F74CB7A94FC13B, D94A3802549310F3, 9BAF23F097645AB2,
    // A972EAEFC6C106B6).
    struct SignupCamera { std::array<float,3> location{}, direction{}; float fov_degrees{}; };
    std::optional<SignupCamera> signup_camera;
    // S3MIS014: challenge_local_data.FTLEndVolume reference, recovered from the retail vault.
    std::optional<std::uint64_t> follow_end_volume_id;
    std::vector<Volume> volumes;
    std::vector<Objective> objectives;
    std::vector<std::uint32_t> owned_objectives;
    // v9: a `teleports` challenge (ChallengeType 45) moves the skater to TeleportExitLocation: a world (collection name, e.g.
    // dist_megapark_full, and its WorldStream) and a locator of that world; entered through the TeleporterTrigger volume.
    struct TeleportExit { std::string world, stream, locator; std::array<float,16> transform{}; std::uint64_t volume{}; };
    std::optional<TeleportExit> teleport;
};
struct MapFilter { std::string id,label,helper,source; };
struct MapLocation { std::string id,title,description,locator; std::array<float,16> transform{}; };
struct MapDistrict { std::string world,title,helper; std::vector<MapLocation> locations; };
struct ProgressionOperation { std::string method,target; };
struct CompletionAction {
    std::string id,mission,source;
    std::vector<ProgressionOperation> operations;
};
class Catalog {
public:
    static Catalog read(const std::filesystem::path&);
    const Mission* find(std::string_view id) const;
    std::string district;
    std::vector<Mission> missions;
    std::vector<MapLocation> locations;
    std::vector<MapFilter> map_filters;
    std::string location_category_title;
    std::vector<MapDistrict> map_districts; // v8: Locations tab districts in the retail listing order
    std::vector<ProgressionOperation> career_start;
    std::vector<CompletionAction> completion_actions;
};
// Original startup calls and the supported single-completion Observatory actions.
// Only an authoritative completion event may advance this state; signup and
// objective-probe booleans are deliberately not completion events.
class CareerProgression {
public:
    explicit CareerProgression(const Catalog&);
    // Value-only session state: never retain pointers into a previous district's catalog.
    struct Snapshot { std::set<std::string> available,completed,actions,fired; };
    Snapshot snapshot() const { return {available_,completed_,actions_,fired_}; }
    void restore(const Snapshot& state) { available_=state.available; completed_=state.completed; actions_=state.actions; fired_=state.fired; }
    bool available(std::string_view) const;
    bool completed(std::string_view) const;
    bool complete(std::string_view);
    // SignUp.SetAutoSignUp from a completion action: the challenge whose sign-up opens next, taken once.
    std::optional<std::string> take_auto_signup() { auto s = std::move(auto_signup_); auto_signup_.reset(); return s; }
private:
    std::optional<std::string> auto_signup_;
    const Catalog& catalog_;
    std::set<std::string> available_,completed_,actions_,fired_;
    void apply(const std::vector<ProgressionOperation>&);
};
// Missing telemetry is an explicit gap, not false/success. Producers must supply
// semantic gameplay events, not infer scores/trick groups from controller buttons.
struct Frame {
    Point position{};
    std::optional<bool> in_sequence, sequence_completed, went_off_board, wiping_out, used_session_marker;
    std::optional<std::set<std::string>> trick_groups, trick_groups_this_frame;
    // Leader.GetDistanceToSkater / GetDistanceToNearestAISkater (follow-the-leader): need a leader AI skater.
    std::optional<float> distance_to_leader, distance_to_nearest_ai_skater;
    // Further natives by "Module.Function" (S2 objective_natives.rs names): a present entry is the native's
    // value; an absent one stays missing telemetry. `values` answer no-argument natives (booleans as 0/1, listed
    // in `booleans`); `memberships` answer one-string-argument natives such as Tricks.DidSpecificTrick(name).
    std::map<std::string, double> values;
    std::set<std::string> booleans;
    std::map<std::string, std::set<std::string>> memberships;
};
struct PredicateResult {
    std::string objective;
    std::optional<bool> value;
    std::string error;
};
PredicateResult evaluate_map_filter(const Mission&,const MapFilter&);
class ObjectiveRuntime {
public:
    explicit ObjectiveRuntime(const Mission&);
    ~ObjectiveRuntime();
    ObjectiveRuntime(ObjectiveRuntime&&) noexcept;
    ObjectiveRuntime& operator=(ObjectiveRuntime&&) noexcept;
    ObjectiveRuntime(const ObjectiveRuntime&)=delete;
    ObjectiveRuntime& operator=(const ObjectiveRuntime&)=delete;
    std::vector<PredicateResult> update(const Frame&);
    void reset();
    const Mission& mission() const;
    // Leader.AddFollowIndicator(n) / RemoveFollowIndicator(n) requests made by the objective scripts (host side
    // effect: the follow trail toward the leader). Empty when no indicator is requested.
    std::optional<int> follow_indicator() const;
    // ObjectiveGameInfo.SetFractionValue(n): the HUD fraction numerator the scripts publish (host side effect).
    std::optional<int> fraction_value() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace skate3::missions
