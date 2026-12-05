#pragma once
// TU3 grind leaves (skate-core), ported for the deck viewer from the Rust
// reference (read only). Arithmetic policy as air_trajectory.hpp: the host
// reciprocal / reciprocal-square-root estimates with the recovered refinement
// steps, std::fma exactly where the Rust uses mul_add, from_bits constants as
// hex words, four-lane vectors where the Rust keeps [f32; 4]. Not
// hardware-verified Xenon arithmetic.
//   physics/grind_contact.rs (+ arithmetic, admission, families, investigator,
//     manager, balance, entry, control): truck rectangles 82C1FDC0, deck 82C1FB98,
//     inverted deck 82C1F968, tips 82C20130, boardslide 82D889A8, 50-50 82D89150,
//     5-0 82D89898 / 82D89820, tipslide 82D89428, darkslide 82D88E88, admission
//     82D886B8 / 82D861D8 / 82D860F8 / 82D88518, upright normal 82D370F8,
//     investigator 82D875A8, directed tangent 82D87460, TweakGeometry 82D880D0,
//     gravity relief 82D8ACF0, jumper 82D739D8 / ctor 82D8A318, balance 82D86318 /
//     82D86808 / 82D86C88, engagement 82D86DE8 (82D86F00 / 82D872B8), control 82D89F58
//   air/trajectory/grind_surface.rs (+ classify, landing, orientation): 82C20728 /
//     82C20C08 / 82C20ED4..82C213F4 / 82C21930 / 82C21828 / 82C1E220
//   air/trajectory/grind.rs (+ admission, candidate): 82D6A840 / 82D6AF58 /
//     82D60C80 / 82D60B98 / 82D6A398 / 82D6A168 / 82C1F310
//   physics/grind_forces.rs (+ support, orientation, noise, slide, release, launch):
//     82D3FA18 / 82D3FD88 / 82D40080 / 82D3FFC0 / 82D40130 / 82D401F8 / 82D40290 /
//     82D40890 / 82D40580 / 82D419A0 / 82D41438 / 82D3F850 / 82D73AB0
//   animation/foot_ik/math.rs interpolate 82BD3150 (rotation_axis_angle 82BD2E60)
#include "air_trajectory.hpp"
#include "grind_types.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace skate3::viewer::reference::grind {

using V = std::array<float, 4>;
using Frame4 = std::array<V, 4>;
using anim::input::PointGraph;

// ---- shared native helpers ----
namespace math {
float dot3(const V& a, const V& b);               // native_arithmetic::dot3 (unfused, left to right)
V add(const V& a, const V& b);                     // four lanes
V sub(const V& a, const V& b);
V scale(const V& a, float s);
V madd(const V& a, float s, const V& b);           // a * s + b fused per lane
V cross(const V& a, const V& b);                   // lane 3 = 0 (grind_contact / trajectory math)
V cross4(const V& a, const V& b);                  // lane 3 = (-a3).mul_add(b3, a3*b3) (grind_forces / foot_ik)
float clamp_rs(float x, float lo, float hi);       // Rust f32::clamp (NaN passes through)
float native_cos(float angle);                     // trigonometry.rs cos
float native_acos(float value);                    // trigonometry.rs acos
std::pair<float, float> native_sin_cos(float angle); // trigonometry.rs sin_cos
// grind_contact/arithmetic.rs (82D861D8 refinement sequence)
float reciprocal(float value);
float inverse_square_root(float value);
float square_root(float value);
// air/trajectory/math.rs
float t_inverse_length(float square);
float t_length(const V& a);
V t_normalize(const V& a);
float t_angle_between(const V& a, const V& b);
} // namespace math

// ---- physics/grind_contact.rs ----
struct TruckContact {
    V position{};
    std::size_t primitive{};
};
struct FiftyFiftyCandidate {
    V direction{}, centre{}, front{}, rear{};
    std::size_t primitive{};
};
std::optional<V> segment_triangle(const V& start, const V& end, const std::array<V, 3>& triangle);
std::optional<TruckContact> deck_contact(const Frame4& board, std::uint32_t flags_2484, float above, float below,
                                         float deck_center_to_truck, const std::vector<Primitive>& primitives);
std::array<std::optional<TruckContact>, 2> truck_contacts(const Frame4& board, std::uint32_t flags_2484, float truck_to_wheel,
                                                          float deck_center_to_truck, const std::vector<Primitive>& primitives);
V upright_normal(const V& direction);
bool within_approach_angle(const V& direction, const V& velocity, float degrees);

// admission.rs
enum class EntryKind : std::uint32_t { RideFromAbove = 0, RideFromBelow = 1, RideIntoCoping = 2, StayInGrind = 3, ChangeGrind = 4, AirToGrind = 5, DropIn = 6 };
struct Decision {
    EntryKind kind{};
    bool allowed{};
};
struct Admission {
    std::uint32_t category{};
    std::uint32_t state{}; // the current processed state 2508
    float speed{};
    V velocity{};
    const PointGraph<4>* threshold_vs_slope{}; // physics_grinds DVEntryThreshScalarVsSinSlope
    Decision test(std::uint32_t requested_state, const V& tangent, bool allows_drop_in) const;
};
float approach_slope_sine(const V& tangent, const V& velocity);
float engagement_slope_sine(const V& tangent, const V& velocity);

std::optional<FiftyFiftyCandidate> boardslide_candidate(const Frame4& board, const TruckContact& contact, const Primitive& edge,
                                                        const V& velocity, std::uint32_t category, std::int32_t manager_frames,
                                                        std::uint32_t flags_2476, float deck_center_to_truck,
                                                        float truck_to_wheel, const Admission& admission);
std::optional<FiftyFiftyCandidate> fifty_fifty_candidate_on_splines(const Frame4& board, std::array<float, 2> balance,
                                                                    const std::array<std::optional<TruckContact>, 2>& contacts,
                                                                    const std::vector<Primitive>& primitives);

// families.rs
struct Contact {
    FiftyFiftyCandidate geometry{};
    bool front{};
    std::uint32_t kind{};
    EntryKind entry_kind{};
};
std::optional<TruckContact> inverted_contact(const Frame4& board, std::uint32_t flags, float epsilon, float depth,
                                             const std::vector<Primitive>& edges);
std::array<std::optional<TruckContact>, 2> tip_contacts(const Frame4& board, std::uint32_t flags_2484, std::uint32_t state,
                                                        std::uint32_t flags_2468, float truck_distance,
                                                        const std::vector<Primitive>& edges);
std::optional<Contact> darkslide(const Frame4& board, const TruckContact& hit, const Primitive& edge, const V& velocity,
                                 std::uint32_t category, std::uint32_t low_wheel_frames, const Admission& admission);
std::optional<Contact> five_o(const Frame4& board, const std::array<std::optional<TruckContact>, 2>& hits,
                              const std::vector<Primitive>& edges, const V& velocity, std::uint32_t flags_2476,
                              std::uint32_t flags_2472, std::uint32_t ground_frames, float translation, const Admission& admission);
std::optional<Contact> tipslide(const Frame4& board, const std::array<std::optional<TruckContact>, 2>& hits,
                                const std::vector<Primitive>& edges, const V& velocity, std::uint32_t category,
                                std::uint32_t flags_2476, std::uint32_t flags_2472, std::uint32_t ground_frames, float balance,
                                const V& reference_right, const Admission& admission);

// investigator.rs
struct InvestigatorQuery {
    Frame4 board{};
    Admission admission{};
    std::uint32_t flags_2468{}, flags_2472{}, flags_2476{}, flags_2484{};
    std::uint32_t tip_state{};
    float truck_to_wheel{}, deck_to_truck{}, test_above{}, test_below{};
    float translation{}, stability_nudge{}, balance{};
    V reference_right{};
    std::uint32_t ground_frames{}, low_wheel_frames{};
    bool forbidden{};
};
struct Proximity {
    TruckContact contact{};
    bool deck_contact{};
};
struct Investigation {
    std::optional<Contact> candidate;
    std::optional<Proximity> proximity;
};
Investigation investigate(const InvestigatorQuery& query, const std::vector<Primitive>& edges);

// manager.rs
V directed_tangent(const V& start, const V& end, const V& velocity, const V& previous);
struct GeometryInput {
    bool valid{};
    std::uint32_t family{}, current_state{}, category{}, air_frames{}, geometry_kind{}, geometry_flags{};
    std::array<V, 2> far_points{};
    V upmost{}, high_side{}, point{}, direction{}, board_position{}, board_forward{}, velocity{};
    float deck_to_truck{}, previous_exit_angle{};
    V previous_exit_direction{};
    std::uint32_t flags{};
};
struct GeometryOutput {
    bool valid{};
    std::uint32_t family{}, flags{};
};
GeometryOutput tweak_geometry(const GeometryInput& i, std::uint32_t& avoid_five_o_frames);
float gravity_relief(float& timer, bool valid, std::uint32_t category, const V& tangent, const V& velocity, float dt,
                     const PointGraph<4>& vertical, const PointGraph<4>& linear);
struct JumpGeometry {
    std::uint32_t geometry_kind{};
    V high_side{}, normal{}, direction{}, upmost{}, point{};
};
struct Jumper {
    bool launched{};
    std::uint32_t cooldown{};
    std::uint32_t family{3};
    float energy{1.f};
    JumpGeometry geometry{0u, {1.f, 0.f, 0.f, 0.f}, {0.f, 1.f, 0.f, 0.f}, {1.f, 0.f, 0.f, 0.f}, {0.f, 1.f, 0.f, 0.f}, {}};
    std::uint32_t update(const std::optional<JumpGeometry>& geometry, std::uint32_t published_family);
};

// grind_surface.rs
struct InvestigationInput {
    V start{}, end{}, reference{};
    std::optional<V> optional_probe;
    float deck_center_to_truck{};
};
struct Probe {
    V start{}, end{};
    float radius{};
};
struct ProbeHit {
    float fraction{};
    V position{}, normal{};
    std::uint32_t packed_surface{};
};
struct SurfacePlan {
    V center{}, upmost_normal{}, direction{};
    std::vector<Probe> probes;
};
struct GrindSurface {
    V center{};
    std::array<V, 2> far_points{};
    V upmost_normal{}, direction{}, high_side{};
    std::array<float, 2> normal_limits{};
    GeometryType kind{};
    std::uint32_t audio_surface{}, physics_surface{}, flags{};
    V tilted_upmost_normal{};
    static constexpr std::uint32_t INVALID = 0x80000000u, CURB = 0x40000000u, BLOCKED_CROSS_SECTION = 0x20000000u,
                                   STAIR = 0x10000000u, OPTIONAL_NORMAL_TEST = 0x08000000u, OPTIONAL_DROP_TEST = 0x04000000u;
    static GrindSurface not_submitted(const InvestigationInput& input);
};
using HitArray = std::array<std::optional<ProbeHit>, 7>;
std::optional<SurfacePlan> prepare_surface(const InvestigationInput& input);
GrindSurface resolve_surface(const SurfacePlan& plan, const HitArray& hits, std::uint32_t previous_flags);
using ProbeQuery = std::function<std::optional<ProbeHit>(std::size_t index, const Probe& probe)>;
GrindSurface investigate_surface(const InvestigationInput& input, const ProbeQuery& query);
V tilted_normal(const V& direction, const V& up, const std::array<float, 2>& limits);
V surface_rotate(const V& axis, const V& value, float angle);
void update_landing_orientation(const GrindSurface* surface, const V& takeoff_position, const V& grind_position, V& up,
                                LandingOrientation& out);

// balance.rs
struct BalanceState {
    float elapsed{};
    float exit_angle_degrees{};
    float entry_delay{2.f};
    std::int32_t frames_away{21};
    V previous_normal{0.f, 1.f, 0.f, 0.f};
    V exit_direction{1.f, 0.f, 0.f, 0.f};
};
struct BalanceContact {
    const GrindSurface* surface{};
    V primitive_direction{}, directed_grind_direction{};
    std::uint32_t kind{};
    EntryKind entry_kind{};
};
struct BalanceVectors {
    V grind_normal{}, target_up{};
};
struct TargetUpInput {
    std::uint32_t category{}, previous_state{};
    V board_up{};
};
struct ExitLeanInput {
    std::uint32_t category{}, current_state{}, grind_substate{};
    float timestep{};
};
void balance_update_target_up(BalanceState& s, const TargetUpInput& input, const BalanceContact* contact, BalanceVectors& vectors);
float balance_update_exit_lean(BalanceState& s, const ExitLeanInput& input, const BalanceContact* contact,
                               const PointGraph<8>& exit_lean_angle_vs_time, BalanceVectors& vectors);
// The callback runs the thin nearest world line 82E0AAD0 (start, end) and
// returns the hit normal.
using ForceExitLine = std::function<std::optional<V>(const V& start, const V& end)>;
void balance_update_force_exit(const BalanceState& s, const V& primitive_location, std::uint32_t& investigation_flags,
                               const ForceExitLine& world_line);

// entry.rs
struct EntryInput {
    bool valid{};
    std::uint32_t kind{}, category{}, previous_state_2504{};
    float speed{}, balance_2720{};
    V direction{}, normal{}, up{}, board_velocity{}, air_velocity{};
    std::uint32_t surface_kind{};
    V high_side{};
    const PointGraph<4>* vertical_help{};
    float max_delta{};
    std::uint32_t flags{};
    V previous_entry_velocity{};
};
struct EntryOutput {
    bool valid{};
    std::uint32_t flags{};
    V entry_velocity{};
    float impact_speed{};
    std::vector<std::size_t> wipeout_reasons;
};
struct Engagement {
    std::uint32_t tipslide_frames{};
    EntryOutput update(const EntryInput& input);
};
V grounded_velocity(std::uint32_t kind, const V& direction, const V& velocity, float balance, float speed,
                    const PointGraph<4>& vertical_help);
V airborne_velocity(std::uint32_t kind, const V& direction, const V& normal, const V& velocity);

// control.rs
struct Control {
    float yaw{}, pitch{};
    void update(std::uint32_t kind, const V& board_forward, const V& normal, bool front, bool switched, bool hanging_back,
                float translation, float nudge, float up_down, float grab_min_height);
};

// ---- air/trajectory/grind.rs ----
struct GrindTrajectoryCandidate {
    V point{}, trajectory_point{}, direction{}, approach{};
    float distance{}, time{}, angle{};
    std::int32_t frame{};
    std::size_t primitive{};
};
struct GrindSurfaceEvidence {
    std::uint32_t kind{};
    V side{};
};
struct GrindAssistLimits {
    float lock_distance{}, max_speed_squared_ledge{}, max_speed_squared_rail{}, max_downward_speed{};
    std::array<float, 4> ledge_scalars{};
    float tip_scalar{}, maximum_adjust_angle{};
    std::array<float, 2> deck_dimensions{};
};
std::vector<std::size_t> trajectory_box_filter(const std::vector<std::size_t>& indices, const std::vector<Primitive>& primitives,
                                               const V& takeoff);
std::optional<float> descending_plane_time(const trajectory::Trajectory& t, const V& point, const V& normal);
std::optional<GrindTrajectoryCandidate> consider_grind_primitive(const trajectory::Prediction& prediction, const Primitive& edge,
                                                                 std::size_t primitive, float padding);
std::optional<GrindTrajectoryCandidate> take_best_grind(std::vector<GrindTrajectoryCandidate>& candidates,
                                                        float difficulty_distance, const PointGraph<8>& height_penalty);
std::optional<V> admitted_displacement(const trajectory::Prediction& prediction, const GrindTrajectoryCandidate& candidate,
                                       const Primitive& edge, const V& reference_velocity, const V& processed_592,
                                       const GrindSurfaceEvidence& surface, const GrindAssistLimits& limits,
                                       std::optional<float>& effective_lock_distance);
V grind_landing_normal(const V& direction, const V& velocity, const V& support, float velocity_scalar, float maximum_angle_degrees);
void apply_admitted_target(trajectory::Prediction& prediction, const GrindTrajectoryCandidate& candidate, const V& correction,
                           const V& support_normal, const V& reference_velocity, float maximum_adjust,
                           float landing_velocity_scalar, float landing_max_angle);

// ---- physics/grind_forces.rs ----
namespace forces {
std::optional<V> lateral_pin(const Frame4& board, const V& point, const V& across, const V& velocity, float strength,
                             float forward_offset, float up_offset, bool forward_selected, float slope_multiplier);
V friction(const V& velocity, const V& grind_normal, const V& support, float time_multiplier, bool flagged_surface,
           float surface_multiplier, std::uint32_t geometry_kind, const std::array<float, 3>& strengths);
bool friction_applies(const V& velocity, const V& normal);
float material_multiplier(std::uint32_t material);
float pin_slope(const V& normal, const V& upmost_normal, float gravity_relief, const PointGraph<4>& pin_vs_slope);
std::optional<V> pin(const V& normal, float gravity_relief);
std::optional<V> coping(const V& upmost, const V& velocity, float gravity_relief);
std::optional<V> exit_lean(const V& high_side, float angle_1500, const PointGraph<4>& graph);
V truck_compensation(const V& normal, float pitch_1508);
struct OrientationInput {
    Frame4 board{};
    V direction{}, normal{}, point{};
    float yaw_1504{}, pitch_1508{};
    bool switched{};
};
struct OrientationTarget {
    Frame4 frame{};
    float noise_amount{};
};
OrientationTarget orientation_target(std::uint32_t family, const OrientationInput& i); // throws on an unknown family
Frame4 orientation_blend(const Frame4& current, const Frame4& target);                // 82D40890
std::array<float, 3> noise_angles(float speed, float amount, const std::array<std::uint32_t, 3>& samples);
Frame4 noise_apply(const Frame4& frame, float speed, float amount, const std::array<std::uint32_t, 3>& samples);
enum class Slide { Boardslide, Darkslide };
struct SlideInput {
    V position{}, point{}, direction{}, across{}, velocity{};
    float translation_2796{}, total_mass_2660{}, update_frequency{};
    bool preparing_jump{};
    std::uint32_t geometry_kind{};
    float inward_scale = 1.f; // ==== Realistic Mod ==== x the inward pulls (10, 201): Krinsher's "Grind/Slide Lock-In force"
};
std::vector<V> slide_control(Slide slide, const SlideInput& input);
struct ReleaseInput {
    V position{}, point{}, across{}, normal{}, velocity{};
    std::uint32_t geometry_kind{};
    V high_side{};
    bool force_across{}, enable_lift{};
    float strength{}, speed_limit{}, lift{};
};
std::optional<V> release_force(const ReleaseInput& input);
struct LaunchInput {
    V velocity_400{}, position_112{}, current_point_1120{};
    float balance_2800{}, geometry_side_jump{}, vertical_jump{};
};
struct LaunchOutput {
    V velocity{};
    Jumper jumper{};
    std::uint32_t flags_2476_to_or{};
};
LaunchOutput launch(Jumper jumper, const LaunchInput& input);
} // namespace forces

// animation/foot_ik/math.rs interpolate (82BD3150): blended frame and remaining angle.
std::pair<Frame4, float> interpolate_native(const Frame4& a, const Frame4& b, float weight);

} // namespace skate3::viewer::reference::grind
