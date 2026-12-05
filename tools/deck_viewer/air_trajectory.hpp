#pragma once
// TU3 air trajectory selector (KnownAir landing prediction), ported for the
// deck viewer from the Rust reference (read only):
//   skate-core air/trajectory/{math,launch,prediction,query,scoring,selector,types}.rs
//     TrajectorySelector::Launch 82D67848, InitTrajectoryInfo 82D67D08,
//     velocity adjust 82D67320, batch 82D682E8, max time 82D68698,
//     Update 82D68800, scoring 82D68FE8 / 82D68AF0 / 82D69790, Reset 82D67228,
//     tTrajectory 8276C9D8 / highest position 82D2CCA0 / AdjustTrajectory 82D609E0,
//     trajectory walk 82770910, result writer 8276DBE0, time at contact
//     8276C558, landing-normal average 82771018, GetLandingNormal 82D2D9E8
//   skate-core physics/triangle_query.rs + triangle_sweep*.rs + triangle_closest.rs
//     (thin 82AC7858, dispatcher 82ADF5D8, rounded 82ADEB70, closest 82ADE8B8,
//     walk 82ADF008..82ADF5BC, roots 82ADDB48 / 82ADA3E0)
//   skate-core physics/world_contact/primitive_geometry.rs triangle normal (82AC75B8)
//   skate-game physics/air_trajectory/{mod,settings,world}.rs (82E099A0 query,
//     82771D08 line leaf, 82772028 nearby collector, 82761698 triangle/box SAT)
//   skate-game physics/air_phase.rs + air_phase/input.rs (PhysicsAir 82D34388 /
//     82D346C0 launch scheduling, COM helper 82D34570, jump correction 82D34BC0,
//     COM step 82D349B8)
//   skate-core air/known/{lifecycle,update,output,trajectory}.rs (KnownAir
//     82D352D0 / 82D35C58 / 82D35508 / 82D36880: Air 184 and 437)
// Arithmetic follows the reference host policy used by riding_reference.hpp:
// exact IEEE reciprocal / reciprocal-square-root stand-ins with the recovered
// refinement steps, std::fma exactly where the Rust uses mul_add, from_bits
// constants as hex words. Vectors keep all four lanes like the Rust [f32; 4].
// Nothing here is hardware-verified Xenon arithmetic.
//
// The grind evaluator is pluggable: the default GrindEvaluator returns exactly
// what the Rust evaluator returns for a provider with no edges; the deck viewer
// installs the real static-provider evaluator (grind_game.hpp
// TrajectoryGrindEvaluator, skate-game air_trajectory/grind.rs over the map's
// grind splines, grind_world.hpp). External (moving) query geometry of
// BoardWorld is absent in the viewer and is not queried.
#include "grind_types.hpp"
#include "riding_reference.hpp"
#include "skate3/collision.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace skate3::viewer::reference::trajectory {

using reference::Frame;
using reference::PointGraph;
using reference::V4;

// ---- types.rs ----
struct LaunchInfo {
    Frame reckoning_transform = kIdentity;  // 0   Reckoning816
    Frame reckoning_inverse = kIdentity;    // 64  Reckoning944
    V4 start_velocity{};                    // 128 Processed400 m/s
    V4 com_velocity{};                      // 144 Processed704 m/s
    V4 skeleton_vector_160{};               // 160 Skeleton16208
    V4 skeleton_vector_176{};               // 176 Skeleton16240
    V4 board_position{};                    // 192 Processed112 (BoardToolkit deck[3])
    V4 animation_com_position{};            // 208 Processed592
    V4 start_position_override{};           // 224
    V4 board_position_override{};           // 240
    float cone_angle_x{};                   // 256 degrees
    float cone_angle_z{};                   // 260 degrees
    float timestep{};                       // 264 seconds
    bool player_jumped{};                   // 268
    bool use_position_override{};           // 269
    std::uint16_t trajectory_count{};       // 270 GetLaunchInfo: 1 or 7
};
struct SelectorInput {
    V4 gravity{};                        // PhysicsWorld32 m/s^2 (world gravity)
    V4 ground_normal{};                  // Processed464
    V4 contact_position{};               // Processed496
    V4 heading_direction{};              // Processed512
    V4 reference_up{};                   // Processed544
    float board_vertical_velocity{};     // Processed404 (velocity 400 lane 1)
    float directional_input{};           // Processed2636
    std::uint32_t previous_physics_state{}; // Processed2504
    std::uint32_t flags_2472{};
    std::uint32_t flags_2476{};
    std::uint32_t offboard_flags_1776{}; // Processed external physics 1616 flags
    float grind_lock_distance{};         // physics_mode GrindLockDist of the active mode
};
// Stock skater collection values (skate-game air_trajectory/settings.rs).
struct SelectorSettings {
    float cone_x{}, cone_z{}, trajectory_max_time{}, trajectory_max_drop{}, trajectory_error_start{},
        trajectory_error_end{}, speed_factor_min{}, speed_factor_max{};
    PointGraph<8> cone_angle_z_vs_speed;
    float cone_x_second_pass{}, cone_z_second_pass{};
    float host_cone_scale = 1.f; // ==== Realistic Mod ==== x the cones' degrees-to-radians (Krinsher's "Ramp/Grind Magnet": 0.01745 = 1)
    PointGraph<8> landing_time_bonus, landing_com_scalar_vs_slope, landing_force_scalar, grind_penalty_vs_distance;
    float score_middle_bonus{}, score_landing_force{}, score_landing_direction{}, score_transition{},
        surface_unrideable_score{}, surface_dont_align_score{}, natural_air_off_verts_scalar{}, minimum_valid_time{},
        minimum_time_after_apex{}, minimum_normal_delta_second_pass{}, maximum_trajectory_adjust{},
        wall_ride_test_distance{}, wall_ride_minimum_height{}, wall_ride_angle_allow_landing{}, wall_ride_height_score{};
    PointGraph<4> wall_ride_boost;
    float wall_ride_normal_dot_limit{};
    PointGraph<8> displacement_vs_speed, displacement_vs_ground_normal;
    float trajectory_radius{}, trajectory_displacement{};
    std::int32_t minimum_trajectory_frames{};
    float vert_jump_align_factor{}, vert_jump_align_max_ground_normal_y{}, vert_jump_align_min_direction_y{},
        vert_jump_align_max_angle{};
    // skate-game air_trajectory/grind.rs Settings::penalty_domain
    // (GrindPenaltyVsDistToGrind word 2), consumed by GrindEvaluation::penalty_input.
    float grind_penalty_domain{};
    static SelectorSettings load(const anim::StockCollections&);
    // Every value in load order (graphs x then y), for the reference comparison.
    std::vector<std::uint32_t> words() const;
};
// physics_mode <mode> GrindLockDist (air_phase/input.rs AirSettings, the
// SelectorInput grind_lock_distance of that mode: easy/normal/hardcore/motorized/test).
float grind_lock_distance(const anim::StockCollections&, const char* mode);

// ---- prediction.rs ----
struct Trajectory {
    V4 position{};      // 0 metres
    V4 velocity{};      // 16 m/s
    V4 acceleration{};  // 32 m/s^2
    float duration{};   // 48 seconds; -1 unbounded
    V4 position_at(float time) const;
    V4 velocity_at(float time) const;
    std::pair<V4, float> highest_position() const; // 82D2CCA0
};
struct QueryRequest {
    Trajectory trajectory{};
    float radius{}, start_error{}, end_error{};
};
struct QueryResult {
    V4 contact_position{};
    V4 contact_normal{};              // first hit face normal
    V4 landing_normal{};              // velocity-qualified nearby-face average
    float contact_time{};             // -1 is no contact
    Frame contact_transform = kIdentity;
    std::int32_t contact_frame{};
    std::uint32_t surface{};          // packed surface of the hit triangle
    std::uint32_t geometry{};         // host triangle index
    static QueryResult miss();
    bool valid() const { return contact_time >= 0.f; }
    V4 suggested_normal() const;      // 82D2D9E8
};
struct Prediction {
    QueryResult result{};
    QueryRequest request{};
    V4 collision_position() const;
    V4 collision_velocity() const;
};
// launch.rs adjust_trajectory (AdjustTrajectory 82D609E0).
void adjust_trajectory_82d609e0(Trajectory& trajectory, std::int32_t frame, const V4& adjustment, float maximum);
// ---- query.rs ----
struct SurfaceHit {
    V4 position{}, normal{};
    Frame transform = kIdentity;
    std::uint32_t surface{}, geometry{};
};
using LineQuery = std::function<std::optional<SurfaceHit>(const V4& start, const V4& end, float radius)>;
using NearbyQuery = std::function<std::vector<std::array<V4, 3>>(const V4& center, float radius)>;
QueryResult query_trajectory(const QueryRequest&, const LineQuery&, const NearbyQuery&);

// ---- grind.rs GrindTarget (skate-core air/trajectory/grind.rs) ----
struct GrindTarget {
    grind::Primitive edge{};
    std::size_t provider_index{};
    std::uint32_t primitive_flags{};
    grind::LandingOrientation orientation{};
    V4 point{};
    V4 vertical_normal{};    // selector 2896, distinct from the landing contact normal
};
struct GrindEvaluation {
    std::optional<GrindTarget> target;
    float score{}, distance{};
    std::optional<float> effective_lock_distance; // 9663/9664
    float penalty_domain{};
    float penalty_input() const;
};
// (prediction, acquire) -> evaluation; may adjust the prediction like the Rust.
using GrindEvaluator = std::function<GrindEvaluation(Prediction&, bool acquire)>;
// skate-game Settings::evaluate for a static provider with no primitives:
// no target, score 0, distance 1000, no effective lock distance.
GrindEvaluation no_grind_edges_evaluation(const SelectorSettings&);

// ---- skate-game air_trajectory/world.rs over the viewer's collision world ----
// Static world-space triangles: geometry transform identity, surface = the
// triangle's packed surface, geometry = triangle index. Candidates are the
// world's broadphase superset (CollisionWorld::query_bounds) of the Rust
// conservative line bounds, in ascending triangle order; the narrow phase is the
// exact triangle_query.rs triangle_segment / the 82761698 triangle-box SAT.
class TrajectoryWorld {
public:
    explicit TrajectoryWorld(const CollisionWorld& world);
    std::optional<SurfaceHit> line(const V4& start, const V4& end, float radius) const;
    // board_world.rs query_thin_line (the zero-radius wheel line queries 82C07788):
    // the nearest triangle_segment fraction, unclamped, static triangles' fatness 0.
    std::optional<float> thin_line_fraction(const V4& start, const V4& end) const;
    // The same nearest hit with its triangle_segment normal and the triangle's packed
    // surface (riding_outputs.rs WheelLineHit: geometry.fraction / normal, entry tag);
    // position = geometry.position (the wall probe's BoardProbeHit point, wallride.hpp).
    struct ThinLineHit { float fraction{}; V4 normal{}; std::uint32_t surface{}; V4 position{}; };
    std::optional<ThinLineHit> thin_line_hit(const V4& start, const V4& end) const;
    std::vector<std::array<V4, 3>> nearby(const V4& center, float radius) const;
    QueryResult query(const QueryRequest& request) const; // 82E099A0
    const CollisionWorld& world() const { return *world_; }
private:
    std::vector<std::uint32_t> candidates(const V4& start, const V4& end, float radius) const;
    const CollisionWorld* world_;
    float maximum_triangle_margin_{};
};
// triangle_query.rs triangle_segment (dispatcher 82ADF5D8): `direction` is
// end minus start. Fields not written by a branch keep the caller's values.
struct TriangleLineHit {
    std::array<float, 3> position{}, normal{};
    float fraction{};
    std::array<float, 3> volume_parameter{};
};
bool triangle_segment(TriangleLineHit& result, const std::array<float, 3>& start, const std::array<float, 3>& direction,
                      const std::array<std::array<float, 3>, 3>& vertices, float line_radius, float triangle_fatness);
// primitive_geometry.rs triangle_from_volume normal (one refinement, 2^-23 gate).
std::array<float, 3> triangle_feature_normal(const std::array<std::array<float, 3>, 3>& vertices);

// ---- selector.rs ----
struct Selection {
    std::size_t candidate_index{};   // 9636
    Prediction prediction{};         // 1696
    V4 start_velocity{};             // 2640
    V4 landing_normal{};             // 2656
    V4 collision_velocity{};         // 2672
    V4 collision_position{};         // 2688
    Trajectory com_trajectory{};     // 2704
    std::uint32_t surface_category{};// 9640
    bool wall_ride{};                // 9661
    std::optional<GrindTarget> grind;
};
struct LaunchBatch {
    std::vector<QueryRequest> requests;
    std::vector<V4> velocities;
    V4 origin{};               // 2864
    V4 board_position{};       // 2848
    V4 local_board_position{}; // 2832
    V4 local_com_position{};   // 2784
    V4 com_displacement{};     // 2768
};
class TrajectorySelector {
public:
    bool pending() const { return pending_; }                       // 9657
    bool valid() const { return valid_; }                           // 9658
    bool just_changed() const { return just_changed_; }             // 9660
    bool all_predictions_missed() const { return all_predictions_missed_; } // 9662
    const std::optional<V4>& suggested_normal() const { return suggested_normal_; } // 9655/2880
    const std::optional<Selection>& selection() const { return selection_; }
    const std::optional<std::size_t>& selected_index() const { return selected_index_; }
    bool grind_locked_to_middle() const { return grind_locked_to_middle_; } // 9653
    const std::optional<V4>& grind_normal() const { return grind_normal_; }
    const std::optional<LaunchInfo>& launch_info() const { return launch_info_; }
    const std::optional<LaunchBatch>& batch() const { return batch_; }
    const std::vector<QueryRequest>& requests() const;
    // Update 82D68800 always clears 9660 even if no batch is ready.
    bool update_without_completion() { just_changed_ = false; return valid_; }
    // Ground's explicit cancellation writes 9657 only.
    void cancel_pending() { pending_ = false; }
    void reset(); // 82D67228 (KnownAir exit)
    // Launch 82D67848; throws on zero candidates like the Rust Err.
    bool launch(LaunchInfo info, const SelectorInput& input, const SelectorSettings& s);
    // Completes a query batch in order (results.size() == requests().size()).
    bool complete_batch(const std::vector<QueryResult>& results, const SelectorInput& input, const SelectorSettings& s,
                        const GrindEvaluator& grind, const LineQuery& line);
private:
    struct Candidate {
        Prediction prediction{};
        V4 start_velocity{}, normal{}, collision_velocity{}, collision_position{};
        float score{}, wall_score{};
        bool wall_ride{};
        std::optional<GrindTarget> grind;
    };
    void launch_pass(const SelectorInput& input, const SelectorSettings& s);
    Trajectory com_trajectory(const Selection& selection, const SelectorInput& input, const SelectorSettings& s) const;
    bool score(std::size_t count, const SelectorInput& input, const SelectorSettings& s, const GrindEvaluator& grind,
               const LineQuery& line);
    std::optional<LaunchInfo> launch_info_;
    std::optional<LaunchBatch> batch_;
    std::vector<Candidate> candidates_;
    std::optional<Selection> selection_;
    std::optional<std::size_t> selected_index_;
    bool grind_locked_to_middle_{};
    bool grind_acquired_9652_{}; // set by a successful centre CalculateGrindScore 82D69D38; cleared by Launch 82D679E4 / the vert case 82D69590
    std::optional<V4> grind_normal_;
    std::uint16_t pass_{};
    bool adjusted_on_vert_{};
    bool pending_{};
    bool valid_{};
    bool just_changed_{};
    bool all_predictions_missed_{};
    std::optional<V4> suggested_normal_;
};

// ---- skate-game air_trajectory/mod.rs AirTrajectoryRuntime ----
// launch() submits the batch to the world immediately; update() completes it
// (Update 82D68800) and submits a second pass when the selector asks for one.
class AirTrajectoryRuntime {
public:
    explicit AirTrajectoryRuntime(SelectorSettings settings);
    AirTrajectoryRuntime(SelectorSettings settings, GrindEvaluator grind);
    bool launch(const LaunchInfo& info, const SelectorInput& input, const TrajectoryWorld& world);
    bool update(const SelectorInput& input, const TrajectoryWorld& world);
    // ==== skate3-phys ==== the physics tick about to run (Skate 2 port's Skate 3 air_trajectory/mod.rs begin_tick).
    // TU3's predictor queries resolve in the world step after their launch (TrajectorySelector::Update 82D68800 tests
    // mPhysicsPredictorQuery mIsReady / mFutureResult), so a batch completes on a later tick, never the one that
    // submitted it. Callers stamp the tick before launch / update; a runtime that is never stamped (the Rust-reference
    // trace replay, air_trajectory_tests) keeps the reference's same-call completion.
    void begin_tick(std::uint64_t tick) { tick_ = tick; ticked_ = true; }
    TrajectorySelector& selector() { return selector_; }
    const TrajectorySelector& selector() const { return selector_; }
    const SelectorSettings& settings() const { return settings_; }
    void set_host_cone_scale(float k) { settings_.host_cone_scale = k; } // ==== Realistic Mod ==== the player's runtime only
    // Results waiting for the next update (host-synchronous submission).
    const std::optional<std::vector<QueryResult>>& pending_results() const { return pending_results_; }
    std::uint32_t submissions() const { return submissions_; }
    // Called after every world submission with the selector (its requests()
    // and batch()) and the results, e.g. to draw the predicted arcs.
    using SubmitObserver = std::function<void(const TrajectorySelector&, const std::vector<QueryResult>&)>;
    void set_submit_observer(SubmitObserver observer) { observer_ = std::move(observer); }
    // Convenience accessors for the viewer's consumers.
    bool pending() const { return selector_.pending(); }
    bool all_predictions_missed() const { return selector_.all_predictions_missed(); }
    const std::optional<V4>& suggested_normal() const { return selector_.suggested_normal(); }
private:
    void submit(const TrajectoryWorld& world);
    TrajectorySelector selector_;
    SelectorSettings settings_;
    GrindEvaluator grind_;
    std::optional<std::vector<QueryResult>> pending_results_;
    std::uint32_t submissions_{};
    std::uint64_t tick_{}, submitted_tick_{}; // ==== skate3-phys ==== begin_tick / submit
    bool ticked_{};
    SubmitObserver observer_;
};

// ---- skate-game air_phase.rs: the PhysicsAir trajectory owner ----
// air::state::AirTrajectory (the COM trajectory, +48 = -1 unbounded).
struct ComTrajectory {
    V4 position{}, velocity{}, acceleration{};
    float scalar_48{};
};
// air::state::PhysicsAirFrame (air_phase/input.rs frame()).
struct PhysicsAirFrame {
    V4 current_velocity_400{};
    float ground_position_y_500{};
    V4 trajectory_position_592{};
    V4 trajectory_velocity_608{};
    V4 jump_velocity_848{};             // PostInput jump reference 1264
    std::uint32_t flags_2468{};
    std::int32_t previous_physics_state_2504{};
    std::int32_t previous_physics_category_2516{};
    std::int32_t frames_since_jump_correction_2576{}; // PostInput jump_fix_frames 1308
    float delta_time_2604{};
    float gravity_y_2648{};
    float state_timer_2664{};
};
// air_phase/input.rs launch_info(): the PhysicsAir GetLaunchInfo fill.
LaunchInfo physics_air_launch_info(const Frame& reckoning_system, const Frame& reckoning_inverse_system,
                                   const V4& velocity_400, const V4& prepared_jump_704, const V4& skeleton_local_com_16208,
                                   const V4& skeleton_local_board_16240, const V4& board_position_deck3,
                                   const V4& animation_com_592, float timestep_2604, std::uint32_t flags_2468,
                                   const SelectorSettings& s);
// air::state calculate_velocity_from_jump 82D34BC0 with the AirMath adapter.
V4 calculate_velocity_from_jump(const PhysicsAirFrame& frame, std::int32_t frames);
// air::state integrate_trajectory_fixed_step 82D349B8..82D34A20.
void integrate_trajectory_fixed_step(ComTrajectory& trajectory);

class PhysicsAirTrajectory {
public:
    // The trajectory fields of PhysicsAir Enter 82D34388 (air_phase.rs enter).
    void enter(const PhysicsAirFrame& frame);
    // The trajectory part of PhysicsAir Update 82D346C0 (air_phase.rs advance):
    // countdown, launch (jump correction / COM helper 82D34570), Update,
    // landing normal, all-missed COM latch, flag 0x4000 release and the COM
    // fixed step. `base_info` is physics_air_launch_info() for this tick;
    // `current_landing_normal_1152` is the air reckoning's landing normal (used
    // when the selector has no suggested normal). Returns whether it launched.
    bool advance(const PhysicsAirFrame& frame, const LaunchInfo& base_info, const SelectorInput& input,
                 const V4& current_landing_normal_1152, AirTrajectoryRuntime& runtime, const TrajectoryWorld& world);
    const V4& landing_normal() const { return landing_normal_; }         // PhysOut Air 144 (Fill 82D34E90)
    std::optional<float> air_184_write() const;                           // Fill 82D34E90: 4.0 while latched
    bool selector_latch_174() const { return selector_latch_174_; }
    std::int32_t trajectory_query_countdown() const { return trajectory_query_countdown_; }
    bool use_centre_of_mass_velocity() const { return use_centre_of_mass_velocity_; }
    const ComTrajectory& centre_of_mass_trajectory() const { return centre_of_mass_trajectory_; }
    const std::optional<LaunchInfo>& last_launch_info() const { return last_launch_info_; }
    // ==== Realistic Mod ==== HOST: the player's gravity scale on the COM trajectory's acceleration (1 = TU3's 822F8B40 word).
    void set_gravity_scale(float scale);
private:
    V4 com_acceleration_{};      // the scaled COM acceleration, used only while com_acceleration_set_ (else TU3's kComAcceleration)
    bool com_acceleration_set_{};
    const V4& com_acceleration() const;
    bool selector_latch_174_{};
    std::int32_t trajectory_query_countdown_{};
    V4 landing_normal_{0.f, 1.f, 0.f, 0.f};
    bool use_centre_of_mass_velocity_{};
    ComTrajectory centre_of_mass_trajectory_{};
    std::optional<LaunchInfo> last_launch_info_;
};

// ---- KnownAir (201) publication of the selected trajectory ----
// collision_time_196 / landing_normal_64 from InitTrajectoryInfo 82D35508 (on
// Enter 82D352D0 and whenever the selector just changed in Update 82D35C58),
// time_in_state_180 advanced by Update unless Processed2468 bit 3, and
// FillPhysOut 82D36880: Air 184 = collision time - time in state (FLT_MAX
// under bit 3), Air 437 = true. Exit 82D35920 resets the selector.
class KnownAirLandingClock {
public:
    void enter(const TrajectorySelector& selector);
    void update(const TrajectorySelector& selector, std::uint32_t flags_2468, float delta_time_2604);
    void exit(TrajectorySelector& selector) { selector.reset(); }
    float time_until_collision_184(std::uint32_t flags_2468) const;
    bool valid_437() const { return true; }
    float collision_time_196() const { return collision_time_196_; }
    float time_in_state_180() const { return time_in_state_180_; }
    const V4& landing_normal_64() const { return landing_normal_64_; } // PhysOut Air 32 / 144
private:
    void init(const TrajectorySelector& selector);
    float collision_time_196_{};
    float time_in_state_180_{};
    V4 landing_normal_64_{0.f, 1.f, 0.f, 0.f};
};

} // namespace skate3::viewer::reference::trajectory
