#pragma once
// Stock gameplay family: the remaining authored MotionGraph gameplay
// operations (motion_stock_gameplay.rs), the stock predicates on completed
// physical publications (motion_stock_conditions.rs) and the physical-state
// condition leaves (motion_gameplay_conditions.rs). Executed through
// motion_execute_leaf.rs. RECOVERED per reference.
#include "skate3/anim/animation_metadata.hpp"
#include "skate3/anim/graph_intents.hpp"
#include "skate3/anim/motion/common.hpp"
#include <map>

namespace skate3::anim::motion {
class MotionHost;
}

namespace skate3::anim::motion::stock {

// "FS"/"BS"/"Nose"/"Tail"; throws "SetGrabType has unknown grab type ...".
GrabType parse_grab_type(std::string_view value);

// InitMovingObjects/MovingObject resources: '/' -> '\\', DJB2 (5381, *33).
class MovingObjectRegistry {
public:
    std::uint32_t register_path(std::string_view path);
    void begin(std::string_view path); // throws "MovingObject resource is not registered: <path>"
    bool update(std::string_view path); // throws "MovingObject update references unknown resource: <path>"
    void end() { active_.reset(); }
    bool active() const { return active_.has_value(); }

private:
    std::map<std::uint32_t, std::string> objects_;
    std::optional<std::uint32_t> active_;
};

struct Operation {
    enum class Kind : std::uint8_t {
        MatchAirTime, UpdateStandingOnCar, InitMovingObjects, MovingObject, SetGrabType, JumpInto,
        ScoringHandPlants, SetHandPlantAnticLength, ScoringGrabs, AirDismounting, TweakProject, FootPlantAbsorb,
        FingerFlipOut, EnterSkitchingBehaviour, SkitchingBehaviour, SkitchShimmyingBehaviour, SetManualAngle,
        HippyJumpAntic, LandOnBoard,
    };
    Kind kind{};
    std::string path;    // InitMovingObjects / MovingObject: path | object | nameToFind
    std::string grab;    // SetGrabType: grab, default ""
    AttributeName attribute{}; // JumpInto (attribute | attr, default "JumpInto"); SetManualAngle literal manual_angle
    // ScoringGrabs
    std::string grab_name;
    std::optional<std::string> up, left, down, right;
    std::string intent_x, intent_y;
    bool invert_y{}, polar{};
    // TweakProject (factory 82BC9510 binds TweakX/TweakY -> tweak_x/tweak_y)
    AttributeName attribute_x{}, attribute_y{};
    // FingerFlipOut: grabintent (factory 82BC7C18)
    std::string grab_intent;
    bool operator==(const Operation&) const = default;
};
bool recognizes(std::string_view name);
// Throws std::logic_error for an unrecognized name (reference unreachable!).
Operation parse(const graph::Attributes& a);
const char* kind_name(Operation::Kind kind);

// TU3 82BBF180..F2EC, constants at 820DDEA8..DEE4 (ScoringGrabs /
// ScoringHandPlants). `directions` are up, left, down, right. Sector windows
// expand when neighboring variants are absent; first matching window wins.
// The angle is y.atan2(x).rem_euclid(TAU) with the host CRT atan2f/fmodf (the
// reference's own host arithmetic); a radius <= 0.5 keeps `base`.
std::string_view select_grab_score(std::string_view base, const std::array<std::optional<std::string_view>, 4>& directions,
                                   float x, float y);

// motion_execute_leaf.rs StockGameplay arm (+ motion_stock_execute.rs), every
// kind the reference executes; the reference's own "not implemented" error for
// the producers it does not execute.
void execute(MotionHost& host, BehaviorId behavior, const Operation& operation, const Frame& frame, Phase phase);

// ---------------------------------------------------------------- stock conditions
struct Condition {
    enum class Kind : std::uint8_t {
        CanLandOnBoard, DistToEdge, IsDeckFree, IsBipedCommittedToMotion, EnoughDistToObstacle, CanBipedLand,
        IsCrouchedEnoughForBlendToGrabCycle, TrucksOrDeckInContact, PhysicsWantsManualExit, ApexReached,
    };
    Kind kind{};
    graph::NumericCondition numeric{}; // DistToEdge
    std::string database, animation;   // EnoughDistToObstacle: db, anim
};
bool recognizes_condition(std::string_view name);
Condition parse_condition(const graph::Attributes& a); // std::logic_error for an unrecognized name
bool evaluate(const Condition& condition, MotionHost& host);

// EnoughDistToObstacle 82BA7FF0: fadds; fcmpu; blt (unordered compares true).
bool enough_distance(float distance, float translation);
// Direct named-bank query 82D16680 (stock_clip_query.rs), not the currently
// playing tree/channel: AnimTransZ of `animation` when its bank's file stem
// equals `database` (ASCII case-insensitive), read at time 0 irrespective of
// the event's authored time range. A missing bank/clip/attribute leaves 0.
float stock_clip_translation_z(const AnimationMetadata& metadata, std::string_view database, std::string_view animation);

// ---------------------------------------------------------------- gameplay conditions
// The preceding completed physical publication (native output fields).
struct GameplayConditions {
    std::uint32_t state{};
    bool wants_runout{}, physics_wiping{}, body_flipping{}, wants_wipeout{}, bumped{}, grabbing_object{},
        retrieving_board{}, dropping_board{}, in_biped_air{}, hippy_hurdling{};
    std::uint32_t handplant_flags{};
    float handplant_time{};
    std::array<float, 3> handplant_thresholds{}; // anim_handplant/default out, into, antic
    bool footplant_active{};
    float footplant_duration{};
    float footplant_contact_time{};
    float time_to_skitch{};
    float skitch_transition_time{};
    float time_to_land{};          // PhysOutAir +184
    bool time_to_land_valid{};     // ... byte 437
    float offboard_time_to_land{}; // PhysOutOffBoard +32
    float offboard_air_scalar_92{};
    std::array<float, 4> offboard_air_translation{}; // OffBoard +96
    std::array<float, 4> offboard_landing_normal{};  // OffBoard +192
    bool offboard_committed_to_motion{};             // OffBoard byte 329
    float offboard_obstacle_distance{};              // OffBoard +112
    float offboard_edge_distance{};                  // OffBoard +116
    float offboard_trajectory_time{};                // OffBoard +120
    bool offboard_trajectory_valid{};                // ... byte 331
    bool reached_apex{};
    bool can_land_on_board{};
    bool landing_turning{};
    bool grind_contact{};
    bool wheel_contact{};
    bool trucks_or_deck_contact{};
    bool moving_object{};
    bool tricks_blocked_on_stairs{};
};

struct GameplayCondition {
    enum class Kind : std::uint8_t {
        RetrievingBoard, DroppingBoard, InBipedAir, HippyHurdling, WantsRunout, PhysicsWiping, BodyFlipping,
        WantsWipeout, Bumped, CanEnterSlide, GrabbingObject, Dark, UnderflipRequested, DarkCatchRequested,
        OkToDoTrickOnStairs, HandPlanting, FootPlanting, PrepareFootplant, NewHandplantPosition, PlayHandplant,
        EnteringSkitch, Skitching, IsMovingObject,
    };
    Kind kind{};
    bool right{};             // CanEnterSlide (82BC53F0, default true)
    std::uint8_t state{};     // HandPlanting: air 0, ground 1
    std::uint8_t direction{}; // HandPlanting: FS 1, BS 0, else 2
    std::size_t phase{};      // PlayHandplant: out 0, into 1, antic 2
    bool operator==(const GameplayCondition&) const = default;
};
bool recognizes_gameplay(std::string_view name);
GameplayCondition parse_gameplay(const graph::Attributes& a); // throws for unauthored values
// Leaves answered by the physical publication alone (shared by both graphs).
std::optional<bool> evaluate_physical(const GameplayCondition& condition, const GameplayConditions& physical);
bool evaluate(const GameplayCondition& condition, MotionHost& host);

} // namespace skate3::anim::motion::stock
