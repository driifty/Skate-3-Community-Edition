#pragma once
// Skate "Score2" trick scoring engine (gameplay -> rules -> combo state -> events).
//
// Evidence: research/SCORING_SPEC_SCORE2.md. The structure is ported from the Skate 1 source
// (score2/*) and the Skate 2 retail-parity rewrite; nothing here is yet verified against the Skate 3
// XEX. Every tunable lives in ScoringTuning and must come from the Skate 3 vault
// (research/SCORING_RETAIL_DATA_S3.md). ScoringTuning::provisional_for_tests() is NOT retail data.
//
// The module is deterministic and advances only in whole simulation ticks (60 Hz, kUpdateDelta).
// It never sees render time and has no dependency on HUD or renderer code.
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace skate3::scoring {

inline constexpr float kUpdateHz = 60.f;
inline constexpr float kUpdateDelta = 1.f / 60.f; // bits 0x3c888889 in the retail image
inline constexpr int kMaxScorableIds = 512;

using ScorableId = std::int16_t;
inline constexpr ScorableId kInvalidId = -1;

enum class Category : std::int8_t { invalid = -1, ground, grinds, grabs, flips, air, metric, handplant };
// Skate 3 ETrickType (values INFERRED from the scoring_trick *_class collections; differs from Skate 1).
enum class TrickType : std::uint8_t {
    none = 0, air = 1, flip = 2, fingerflip = 3, grab = 4, grind = 5, handplant = 6, nocomply = 7, manual = 8, slide = 9,
    hippyjump = 10, revert = 11, boneless = 12, footplant = 13
};

// Well-known ids. Metric ids follow the Skate 2 numbering (INFERRED for Skate 3).
namespace id {
inline constexpr ScorableId manual_nose = 2, manual_tail = 3, revert_fs = 4, revert_bs = 5;
inline constexpr ScorableId powerslide_fs = 0, powerslide_bs = 1;
inline constexpr ScorableId air_horizontal_distance = 129, air_height_to_peak = 130, air_total_height_gain = 131,
                            air_player_spin = 132, air_player_flip = 133, gap_or_context = 237, handplant_height = 253; // 129-133 are unused by S3 tricks
} // namespace id

// One entry of vault class scoring_trick.
struct TrickSettings {
    ScorableId id = kInvalidId;
    Category category = Category::invalid;
    TrickType type = TrickType::none;
    int base_score = 0;
    float min_trick_time = 0.f; // seconds
    std::string name;
    bool valid() const { return id != kInvalidId; }
};

// Piecewise-linear 8-point graph (PointNegGraphData8). Behaviour outside the x range is UNKNOWN
// in the evidence; this port clamps to the end values.
struct PointGraph {
    std::array<float, 8> x{}, y{};
    int count = 0; // number of used points
    float evaluate(float v) const;
    static PointGraph constant(float value);
    static PointGraph linear(float x0, float y0, float x1, float y1);
};

// scoring2_general + scoring2_states (field names as in the generated attribute classes).
struct ScoringTuning {
    // scoring2_general
    PointGraph DuplicateTrickPenalty = PointGraph::constant(1.f);
    PointGraph PointRateScalarVsBaseScore = PointGraph::constant(1.f);
    float MomentumMeterFirstMultiplier = 1.f, MomentumMeterSecondMultiplier = 1.f, MomentumMeterThirdMultiplier = 1.f;
    float MomentumMeterFirstMultiplierPointThreshold = 1e9f, MomentumMeterSecondMultiplierPointThreshold = 1e9f,
          MomentumMeterThirdMultiplierPointThreshold = 1e9f;
    float MomentumMeterMinSequenceScore = 0.f, MomentumMeterMaxPoints = 1.f, MomentumMeterPointsPerSecond = 1.f;
    float LineTimerPointsPerSecond = 1.f, LineTimerMaxPoints = 1.f;
    float TapTrickPointScalar = 1.f, WipeoutSequencePenalty = 1.f, ManualMinSpeed = 0.f;
    float MinSideSpeedForSketchyLanding = 0.f, TweakThreshold = 0.f;
    // scoring2_states
    PointGraph ManualTimeScore{}, ManualDistScore{}, PowerslideTimeScore{}, PoweslideDistScore{}, GrindTimeScore{},
        GrindLengthScore{}, AirHorizontalTravelScore{}, AirGrabTimeScore{}, AirPlayerSpinScore{},
        AirHeightToPeakScore{}, AirTotalHeightGainScore{};
    float AirFromManualBonusScale = 1.f, AirFromGrindBonusScale = 1.f, AirFromStationaryBonusScale = 1.f,
          AirFromSwitchBonusScale = 1.f, AirFromFakieBonusScale = 1.f;
    float AirToSwitchedBonusScale = 1.f, AirToFakieBonusScale = 1.f, AirToGrindBonusScale = 1.f,
          AirToManualBonusScale = 1.f, AirToSketchyLandingPointScale = 1.f;
    float AirPointsPerFlip = 0.f, AirThresholdFor180Spins = 0.f, AirLaunchMinGroundSpeedForNonStationary = 0.f,
          AdditionalMinTrickTimeForTappedGrabTransitions = 0.f;
    float AirLineCountdown = 1.f, AirMomentumCountdown = 1.f, GrindLineCountdown = 1.f, GrindMomentumCountdown = 1.f,
          GroundTrickLineCountdown = 1.f, GroundTrickMomentumCountdown = 1.f;
    float MaxSecondsGroundSequenceMaintainsLine = 0.f, RevertPoints = 0.f;
    // Handplant collector (S2 roles of Hash_9C9EFF9DB25BF70A, Hash_004A238881254FB5, Hash_AD14550EFF3920DE, Hash_04A1775CB52A8E4D).
    PointGraph HandplantTimeScore{}, HandplantHeightScore{};
    float HandplantLineCountdown = 1.f, HandplantMomentumCountdown = 1.f;
    // Gap trackers and over-entity bonus (Skate 2 roles of these vault hashes; INFERRED for Skate 3).
    float GapSmallDropHeight = 1e9f, GapLargeDropHeight = 1e9f;                 // Hash_0BA6F149F1462EB0 / Hash_44746535286E1613
    PointGraph GapGrassScore{}, GapStairsScore{}, GapSmallDropScore{}, GapLargeDropScore{};
    // Index: 0 pedestrians, 1 vehicles, 2 skaters, 3 world objects (DMOs).
    std::array<float, 4> OverEntityBonusScale{1.f, 1.f, 1.f, 1.f};
    std::array<float, 4> OverEntityPoints{0.f, 0.f, 0.f, 0.f};
    bool score_over_skaters = false;
    // Skate 2 behaviour: a bail loses every unbanked point of the current air (Skate 1: pending flips only).
    bool wipeout_loses_all_air = true;
    // Fill from vault classes (names as in ScoringVaultClass); unknown names are reported in `missing`.
    struct Fields { std::map<std::string, float> scalars; std::map<std::string, PointGraph> graphs; };
    static ScoringTuning from_vault(const Fields& general, const Fields& states, std::vector<std::string>* missing = nullptr);
    // Debug aid: neutral all-1x tuning is the default; this builds a recognisable test set.
    static ScoringTuning provisional_for_tests();
};

class TrickDatabase {
public:
    void add(TrickSettings t);
    // `from` becomes `to` without points for the old trick (e.g. kickflip -> kickflip-to-grab).
    void add_conversion(ScorableId from, ScorableId to) { conversions_[{from, to}] = true; }
    const TrickSettings* find(ScorableId id) const;
    bool converts(ScorableId from, ScorableId to) const { return conversions_.count({from, to}) != 0; }
    Category category(ScorableId id) const;
private:
    std::map<ScorableId, TrickSettings> tricks_;
    std::map<std::pair<ScorableId, ScorableId>, bool> conversions_;
};

// handplant: the Skate 2 Handplant collector (S2 handplant.rs; INFERRED for Skate 3, whose vault has its graphs).
enum class CollectorState : std::uint8_t { ground, air, grind, other, wipeout, handplant };

// Everything the scoring module needs from gameplay for ONE simulation tick.
struct FrameInput {
    CollectorState state = CollectorState::ground;
    // control flags (external input word)
    bool reset = false, manuals_are_connectors = true, multiplier_active = true, reset_sequence = false;
    // animation analysis
    ScorableId trick_id = kInvalidId; // air flip/grab or ground trick scorable being performed
    ScorableId grind_id = kInvalidId;
    bool anim_is_trick = false, riding_switch = false, riding_fakie = false;
    bool nose_manual = false, tail_manual = false;
    std::int8_t powerslide = 0;      // 0 none, 1 frontside, 2 backside
    bool revert_started = false, revert_backside = false, reverting = false;
    int wheels_in_contact = 4;
    float pumping_accel = 0.f;
    // kinematics (world units / metres, degrees)
    float deck_x = 0, deck_y = 0, deck_z = 0;
    float deck_speed = 0.f;           // used for manual eligibility
    float takeoff_tangential_speed = 0.f; // damped COM velocity minus its up component, sampled at takeoff
    float player_spin_delta_deg = 0.f, board_spin_delta_deg = 0.f; // signed rotation this tick
    int body_flip = 0;                // +/-1 while inverted during a grab (INFERRED), else 0
    float takeoff_nx = 0.f, takeoff_ny = 1.f, takeoff_nz = 0.f; // ground/grind up at takeoff (TotalHeightGain axis)
    bool landing_sketchy = false;     // evaluated by the adapter on the analysis tick after landing
    float side_speed = 0.f;
    // Context (adapter-detected): terrain under the deck while airborne and entities passed over.
    bool over_grass = false, over_stairs = false, took_off_from_grass = false;
    float height_above_ground = 0.f;      // deck height above the ground below (for drop gaps)
    std::uint8_t entities_under = 0;       // bit g set: an entity of group g is under the deck this tick
    std::uint8_t entities_at_takeoff = 0, entities_at_landing = 0; // contexts subtracted (S2 rule)
};

enum class EventType : std::uint8_t {
    trick_begun, trick_ended, trick_converted, sequence_began, sequence_finished, air_rewarded, bailed,
    multiplier_changed, line_finished, line_started, gap, entity_cleared,
    metrics_finished // value = MetricKind; the numbers are in ScoreState::finished
};
struct ScoreEvent {
    EventType type{};
    ScorableId id = kInvalidId;
    std::int32_t tick = 0;
    float value = 0.f;    // points / banked amount / multiplier depending on type
    float value2 = 0.f;
    bool tap = false;
};

// Finished-activity metrics (PhysOut AirPeriodData / finished lengths) for the HUD big-trick thresholds.
enum class MetricKind : std::uint8_t { air, manual, grind, powerslide, sequence, handplant };
struct FinishedMetrics {
    float air_horizontal = 0, air_height = 0, air_total_height_gain = 0, air_time = 0, grab_time = 0;
    std::array<float, 4> gaps{}; // grass, stairs, small drop, large drop: accumulated distance
    float manual_length = 0, grind_length = 0, powerslide_length = 0, handplant_height = 0;
    int sequence_size = 0;       // tricks minus taps in the finished sequence
};

struct ScoreState {
    float session_score = 0, line_score = 0, sequence_score = 0, trick_score = 0;
    float hud_sequence_score = 0;         // SequenceScore + TrickScore (pre-multiplier)
    float pre_multiplied_hud_score = 0;   // multiplier * hud_sequence_score
    float multiplier = 1.f;
    float momentum_points = 0, line_points = 0, line_seconds = 0;
    bool in_sequence = false;
    int trick_count = 0, tapped_trick_count = 0;
    CollectorState collector = CollectorState::ground;
    ScorableId current_trick = kInvalidId;
    bool current_trick_announced = false;
    int spin_180_count = 0;
    // Live tracker values (PhysOut mManualLength / mCurrentGrindLength; seconds in state).
    bool manualing = false, nose_manual = false, grinding = false;
    float manual_length = 0, manual_time = 0, grind_length = 0, air_spin_degrees = 0;
    FinishedMetrics finished;
};

// Converts variable render time into whole 60 Hz simulation ticks, so scoring never depends on FPS.
class FixedStepper {
public:
    // Returns the number of sim ticks to run for this render frame (bounded to avoid spiral of death).
    int advance(double render_seconds, int max_ticks = 8) {
        elapsed_ += render_seconds;
        const auto target = static_cast<std::int64_t>(elapsed_ * kUpdateHz + 1e-6);
        int n = static_cast<int>(target - done_);
        if (n > max_ticks) { done_ = target - 0; n = max_ticks; } else done_ = target;
        return n < 0 ? 0 : n;
    }
    std::int64_t ticks() const { return done_; }
private:
    double elapsed_ = 0; std::int64_t done_ = 0;
};

class ScoreModule {
public:
    ScoreModule(const TrickDatabase& db, const ScoringTuning& tuning);
    void reset();
    // Advance exactly one 60 Hz simulation tick. Events are valid until the next step().
    void step(const FrameInput& in);
    const std::vector<ScoreEvent>& events() const { return events_; }
    const ScoreState& state() const { return state_; }
    std::int32_t tick() const { return tick_; }
    // Recent finished scorables of the current / last combo (ring of 4, most recent last).
    const std::vector<TrickSettings>& recent_tricks() const { return recent_; }

    ~ScoreModule();
    ScoreModule(const ScoreModule&) = delete;
    ScoreModule& operator=(const ScoreModule&) = delete;

private:
    struct Impl;
    const TrickDatabase& db_;
    const ScoringTuning& t_;
    std::vector<ScoreEvent> events_;
    ScoreState state_;
    std::vector<TrickSettings> recent_;
    std::int32_t tick_ = 0;
    std::unique_ptr<Impl> impl_;
};

} // namespace skate3::scoring
