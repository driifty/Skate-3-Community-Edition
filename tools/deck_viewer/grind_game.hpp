#pragma once
// Grind acquisition owners (skate-game), ported for the deck viewer from the
// Rust reference (read only); arithmetic policy as grind_core.hpp:
//   physics/player_input/grind/world.rs   static grind line batches 82C20728 /
//                                         82E0AAD0 (nearest hit, zero triangle
//                                         fatness, face normal 82ACA4E0)
//   physics/air_trajectory/grind.rs       trajectory grind acquisition (82D69D68
//                                         nearest distance, 82D6A840 admission,
//                                         82D6AF58 landing publication, 82C21930)
//   physics/player_input/grind{,/settings,/history,/pre,/post,/publication}.rs
//                                         GrindManager PreUpdate 82D8A828 /
//                                         PostUpdate 82D8AB08, permission 82D8ABD8,
//                                         history 82D875A8, materials 82D89DC0,
//                                         investigation snapshot 82D87E80
#include "grind_core.hpp"
#include "grind_world.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <memory>

namespace skate3::viewer::reference::grind {

// ---- player_input/grind/world.rs over the viewer's collision world ----
// World-space static triangles in original order (BoardWorld with one Ground
// pool, matching group -1, null exclusion table); candidates come from the
// world's inclusive broadphase superset, the exact gates (probe/triangle AABB,
// triangle_segment with zero triangle fatness) decide.
std::optional<ProbeHit> grind_line(const trajectory::TrajectoryWorld& world, const Probe& probe);
std::optional<ProbeHit> surface_probe(const trajectory::TrajectoryWorld& world, std::size_t index, const Probe& probe);
std::optional<V> force_exit_line(const trajectory::TrajectoryWorld& world, const V& start, const V& end);

// ---- air_trajectory/grind.rs ----
struct GrindContext {
    V board_position{}; // BoardToolkit deck[3]
    V body_position{};  // Processed592
};
struct TrajectoryGrindSettings {
    GrindAssistLimits limits{};
    PointGraph<8> height{};
    float padding{}, maximum_adjust{}, velocity_scalar{}, max_angle{}, score{}, truck_distance{}, penalty_domain{};
    static TrajectoryGrindSettings load(const anim::StockCollections& data);
    // Settings::evaluate. `nearby` is the retained 82D69D68 query result.
    trajectory::GrindEvaluation evaluate(trajectory::Prediction& prediction, bool acquire, const trajectory::TrajectoryWorld& world,
                                         const StaticProvider& provider, std::vector<std::size_t>& nearby, float lock_distance,
                                         const GrindContext& context) const;
};
// The selector's pluggable evaluator: the real static provider and world. The
// caller updates `context` before every selector update (GrindContext::from_processed).
struct TrajectoryGrindEvaluator {
    TrajectoryGrindSettings settings;
    const StaticProvider* provider{};
    const trajectory::TrajectoryWorld* world{};
    std::vector<std::size_t> nearby;
    GrindContext context{};
    float lock_distance{};
    trajectory::GrindEvaluation operator()(trajectory::Prediction& prediction, bool acquire) {
        return settings.evaluate(prediction, acquire, *world, *provider, nearby, lock_distance, context);
    }
};

// ---- skate-core player/input_phase/grind_input.rs (Processed1104..1519) ----
struct GrindInvestigationFields {
    V tangent_1104{}, point_1120{}, direction_1136{}, normal_1152{}, target_up_1168{}, entry_velocity_1184{};
    V front_contact_1200{}, rear_contact_1216{}, vector_1232{};
    std::uint32_t family_1248{}, entry_kind_1252{};
    V primitive_start_1264{}, primitive_end_1280{};
    std::optional<std::uint64_t> owner_1296;
    std::uint32_t primitive_flags_1300{};
    V second_start_1312{}, second_end_1328{};
    std::optional<std::uint64_t> second_owner_1344;
    std::uint32_t second_flags_1348{};
    V center_1360{};
    std::array<V, 2> far_points_1376_1392{};
    V upmost_normal_1408{}, surface_direction_1424{}, high_side_1440{};
    std::array<float, 2> normal_limits_1456_1460{};
    std::uint32_t geometry_kind_1464{}, audio_surface_1468{}, physics_surface_1472{}, geometry_flags_1476{};
    bool valid_1488{};
    float impact_speed_1492{}, friction_1496{}, exit_lean_1500{}, yaw_1504{}, pitch_1508{}, gravity_relief_1512{};
    std::uint32_t flags_1516{};
};

// The ProcessedPhysIn fields the manager reads (and the flag words it writes).
struct ManagerProcessed {
    std::uint32_t state_2504{}, state_2508{}, category_2512{};
    std::uint32_t flags_2468{}, flags_2472{}, flags_2476{}, flags_2484{}, flags_2488{};
    float speed_2652{};          // SkateboardMotion 160
    V velocity_400{};            // vectors_400_416[0]
    std::int32_t wheel_count_2556{};
    std::array<std::uint32_t, 2> grind_words_2532_2536{0xFFFFFFFFu, 0u}; // PhysOut Grinds 136/140 of the completed tick
    float timestep_2604{}, state_timer_2664{};
    V ground_normal_464{};       // vectors_464_480_496_512_528[0]
    V up_544{};                  // vectors_544_560_592_608[0]
    V com_velocity_608{};        // vectors_544_560_592_608[3]
    GrindInvestigationFields grind{};
};

// physics/grind/observation.rs ManagerObservation.
struct ManagerObservation {
    struct Geometry {
        V point_1120{}, direction_1136{}, normal_1152{}, target_up_1168{}, primitive_start_1264{}, primitive_end_1280{};
        std::optional<std::array<std::uint64_t, 2>> spline_guids_1296;
        V upmost_normal_1408{}, high_side_1440{};
        std::uint32_t kind_1464{}, flags_1476{};
        float impact_speed_1492{};
    } geometry;
    struct Surface {
        std::uint32_t audio_surface_1468{}, material_1472{};
        float friction_vs_time_1496{}, reckon_blend_selector_1500{}, gravity_relief_1512{};
    } surface;
    struct ControlObs {
        std::uint32_t flags_1516{}, flags_2488{};
        float translation_2796{}, balance_2800{};
    } control;
    struct EngagementObs {
        std::uint32_t kind_1248{};
    } engagement;
};

enum class MaterialMode { Unchanged, Standard, Grind };

struct ManagerSettings {
    PointGraph<4> friction, slope_threshold, vertical_help, gravity_vertical, gravity_linear;
    PointGraph<8> exit_lean;
    float truck_to_wheel{}, deck_to_truck{}, test_above{}, test_below{}, max_impact{};
    static ManagerSettings load(const anim::StockCollections& data);
};
// Fresh physical / animation values read by 82D8A828 and 82D8AB08.
struct ManagerContext {
    Frame4 board{};               // physical Processed64..127 (the deck part frame)
    std::int32_t air_counter{};   // state selector post_grind_jump_counter (before this tick's update)
    std::uint32_t tip_state{};    // Processed2504
    bool air_targeting_grind_9653{};
    float balance_2720{}, translation_2796{}, stability_nudge_2800{}, up_down_2804{}, grab_min_height_2808{};
};
struct ManagerHost {
    std::function<void(MaterialMode)> apply_material_mode;
    std::function<std::optional<ProbeHit>(std::size_t index, const Probe& probe)> surface_probe;
    std::function<std::optional<V>(const V& start, const V& end)> force_exit_line;
};
struct ManagerPending {
    GrindInvestigationFields fields{};
    struct Work {
        InvestigationInput input{};
        std::optional<SurfacePlan> plan;
        HitArray hits{};
    };
    std::optional<Work> geometry;
    std::optional<std::array<std::uint64_t, 2>> spline_guids; // PrimitiveMetadata
};
struct ManagerPostResult {
    std::vector<std::size_t> wipeout_reasons;
    ManagerObservation observation{};
};

class GrindInputState {
public:
    explicit GrindInputState(ManagerSettings settings) : settings_(std::move(settings)) {}
    // 82D8A828: permission -> bounded static query -> materials -> investigator ->
    // directed tangent -> previous velocity -> friction -> geometry probes.
    ManagerPending pre_update(const ManagerProcessed& p, const StaticProvider& provider, const ManagerContext& context,
                              const ManagerHost& host);
    // 82D8AB08: geometry (pre-submitted hits), TweakGeometry, gravity relief,
    // balance, engagement, controls, jumper; publishes p.grind and ORs
    // 2476 / 2468 bit 18 like the Rust.
    ManagerPostResult post_update(ManagerProcessed& p, ManagerPending pending, const ManagerContext& context, const ManagerHost& host);
    const ManagerSettings& settings() const { return settings_; }
    Jumper jumper{};
    BalanceState balance{};
    Engagement engagement{};
    Control control{};
    GrindInvestigationFields investigation{};
    bool disabled{}, suppressed{};
    float elapsed{}, friction_vs_time{};
    std::uint32_t grind_history{}, secondary_history{}, grounded_frames{}, air_frames{}, low_wheel_frames{};
    // Every retained scalar in declaration order (reference comparison).
    std::vector<std::uint32_t> state_words() const;
private:
    void permission(const ManagerProcessed& p, std::int32_t air_counter);
    void advance_history(const ManagerProcessed& p);
    MaterialMode material_mode(const ManagerProcessed& p, bool nearby, bool targeting);
    std::uint32_t previous_state_{}, engagement_counter_{}, cooldown_{};
    V previous_velocity_{};
    bool previous_proximity_{}, previous_air_target_{};
    V previous_direction_{};
    float gravity_timer_{};
    ManagerSettings settings_;
};

// publication.rs observation (throws on an invalid published family).
ManagerObservation manager_observation(const ManagerProcessed& p, const ManagerContext& c,
                                       const std::optional<std::array<std::uint64_t, 2>>& spline_guids, const Jumper& jumper);

} // namespace skate3::viewer::reference::grind
