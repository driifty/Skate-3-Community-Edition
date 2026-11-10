#pragma once
// TU3 SkateboardController (board possession) and the Ground grab-spline manager for the deck
// viewer, ported one to one from the Rust reference (read only):
//   player_lifecycle        skate-core player/lifecycle.rs: SkateboardControllerFields (controller
//                           +444/+448/+452) and SetPhysicsState 82DB8540's controller branch
//                           (prepare_skateboard_controller, StopController 82D75EA0)
//   board_possession        skate-core player/offboard/board_possession.rs + board_possession/
//                           {lifecycle,motion,angular,manager,math}.rs: State (HoldSkateboard
//                           82D75370, LetGoOfSkateboard 82D75440, StopController 82D75EA0, hide,
//                           retrieve, UpdateState 82D75F00, update 82DB6150..61B0, drive frames
//                           82D751D8), Fill 82D76D20, throw velocity 82D764F0 / torques 82D767D0,
//                           angular request 82C07328, the Ground state56 hand manager 82D77168 /
//                           82D770D8
//   board_possession_game   skate-game physics/offboard/board_possession.rs (the Effects
//                           implementation over the live board: VolumeFlags, Materials, Effects<Board>)
//                           + board_possession/settings.rs (constructor 82D74DD8 stock loads) and
//                           board_possession/drives.rs (82D74FD8 hand drives: frame / parameter
//                           construction only)
//   board_manager           skate-game physics/offboard/board_manager.rs (Owner, Transition) and
//                           board_manager/runtime.rs (LiveState, observe as a pure function of
//                           explicit inputs, the 82C08818 surface vote, publish 82C0837C..8428)
//   ground_board            skate-game physics/biped_ground/ground_board.rs (82D31D1C..DB0)
//   grab_scene              skate-core player/offboard/grab_scene.rs + grab_scene/{record,registry,
//                           query,math,qualify{,/math,/polyline,/selection}}.rs (82585DD8/82585F58,
//                           82760508, 82E08DB8/82E08EE8, 82D2CFE8/82D2D2B0, 82D4D150/82E09D28)
//   grab_scene_game         skate-game physics/offboard/grab_scene.rs + grab_scene/collision.rs
//                           (Scene over explicit registered objects; the world triangle sweep is
//                           the caller's World::grab_line_sweep, see below)
//   grab_runtime            skate-game physics/biped_ground/grab_runtime.rs (+ selection.rs):
//                           PlayerGrabSpline 82D73FC0/82D74270/82D740F8/82D749D0, 82760060
//   grab                    skate-game physics/biped_ground/grab.rs (Ground decision 82D324B0)
// Arithmetic: every module keeps its own Rust helpers (four-lane VMX arithmetic, W kept where the
// reference keeps it, std::fma exactly where the reference uses mul_add, reference HOST estimate
// policy reciprocal_estimate = 1/x and reciprocal_sqrt::estimate = 1/sqrt(x) followed by the
// recovered refinements). Trigonometry: trigonometry.rs sin_cos / acos through the verified
// existing ports reference::sin_cos (skeleton_root.hpp) and reference::native_acos
// (riding_reference.hpp); input/angle.rs atan through anim::input::native_atan (same operation tree);
// foot_ik/math.rs interpolate_affine through foot_ik::interpolate_affine; physics/drive_frames.rs
// retail_quaternion_from_basis through reference::quaternion_from_basis (board_animation.hpp);
// skeleton_animation_record.rs compose_affine through reference::compose_affine.
// Errors: the Rust `Result` early returns are std::runtime_error exceptions carrying the
// reference's message, thrown after the same side effects. A Rust index panic (the possession
// State's hands[selected_hand_424] with selected 2) is std::out_of_range (std::array::at).
// The Effects of the native SkateboardController (Rust trait lifecycle::Effects) is a template
// parameter E; the call order is the reference's (see board_possession::lifecycle).
// Differential test: offboard_possession_vs_rust.cpp (CTest offboard_possession_vs_rust)
// against research/private/offboard-ref-stage/possession.
#include "offboard_types.hpp"
#include "offboard_controller.hpp" // ground_entry::State, ground_sync::{BoardSettings,Bounds,BoardLimits,board_bounds}, ground_query::QueryContext
#include "board_animation.hpp"     // reference::quaternion_from_basis (retail_quaternion_from_basis)
#include "foot_ik.hpp"             // foot_ik::interpolate_affine
#include "riding_reference.hpp"    // reference::native_acos
#include "skeleton_root.hpp"       // reference::sin_cos, reference::compose_affine
#include "state_selector.hpp"      // reference::PhysicalStateId
#include "skate3/anim/input/native_math.hpp"
#include "skate3/anim/stock_collections.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace skate3::viewer::reference::offboard {

// ================================================================ player/lifecycle.rs
// The controller branch of PhysicalPlayerHiLOD::SetPhysicsState 82DB8540. The rest of
// SetPhysicsState (Player1312/1344, Processed2500..2520/2564/2664 publication, Exit, Enter) is the
// caller's; it validates the requested id first (unknown ids reject before any write).
namespace player_lifecycle {
// Fields at PhysicalPlayer+1844's SkateboardController.
struct SkateboardControllerFields {
    std::uint32_t word_444{};   // Controller+444: the throw countdown (LetGo writes 8)
    std::uint32_t state_448{};  // Controller+448: 0 stopped, 1 held, 2 free, 3 hiding, 4 returning, 5 carried (Ground)
    bool system_on_452{};       // Controller+452: system on
    bool operator==(const SkateboardControllerFields&) const = default;
};

// SkateboardControllerActions: a type C with `void hold_skateboard(); void let_go_of_skateboard();`
// (HoldSkateboard 82D75370 / LetGoOfSkateboard 82D75440; board_manager::Transition is the
// reference implementation).

// StopController 82D75EA0, called by SetPhysicsState for every requested state outside 500..502.
template <class C>
void stop_skateboard_controller(SkateboardControllerFields& controller, C& actions) {
    if (!controller.system_on_452) return;
    const std::uint32_t previous_state = controller.state_448;
    controller.word_444 = 0;
    if (previous_state != 0) {
        actions.let_go_of_skateboard();
        controller.state_448 = 0;
    }
    controller.system_on_452 = false;
}

// SetPhysicsState's first step (before any other field write). `requested` is a valid id.
template <class C>
void prepare_skateboard_controller(PhysicalStateId requested, SkateboardControllerFields& controller, std::uint32_t processed_flags_2480,
                                   C& actions) {
    if (!(requested == PhysicalStateId::BipedGround || requested == PhysicalStateId::BipedAir ||
          requested == PhysicalStateId::OffBoardPushing)) {
        stop_skateboard_controller(controller, actions);
        return;
    }
    if (controller.system_on_452) return;
    controller.word_444 = 0;
    if ((processed_flags_2480 & (0x80u | 0x100u)) != 0) {
        if (controller.state_448 != 2) {
            actions.let_go_of_skateboard();
            controller.state_448 = 2;
        }
    } else if (controller.state_448 != 1) {
        actions.hold_skateboard();
        controller.state_448 = 1;
    }
    controller.system_on_452 = true;
}
} // namespace player_lifecycle

// ================================================================ board_possession.rs (skate-core)
// Original TU3 SkateboardController. Lifecycle state448 remains in SkateboardControllerFields;
// this module owns only its additional data.
namespace board_possession {
using player_lifecycle::SkateboardControllerFields;

struct Retrieval {
    Frame initial_0{IDENTITY};
    Frame target_64{IDENTITY};
    Frame current_128{IDENTITY};
    float elapsed_192{};
    float duration_196{};
    float progress_200{};
    float weight_204{};
    bool operator==(const Retrieval&) const = default;
};
struct HandDrive {
    // Native child frame224/288, parent frame256/320.
    Frame child{IDENTITY};
    Frame parent{IDENTITY};
    // Linear then angular spring/maxvelocity, damping, strength, type.
    std::array<std::array<std::uint32_t, 4>, 2> dynamics{{{0u, 0u, 0u, 2u}, {0u, 0u, 0u, 2u}}};
    bool operator==(const HandDrive&) const = default;
};
struct Processed {
    Frame board_frame_64{};
    Frame player_frame_192{};
    Vector position_592{};
    Vector velocity_912{};
    Vector direction_400{};
    Vector hide_direction_464{};
    std::uint32_t flags_2476{};
    std::uint32_t flags_2480{};
    std::uint32_t flags_2488{};
};
struct Fill {
    float angle_36{};
    float angle_40{};
    bool held_311{};
    bool free_312{};
    bool returning_313{};
    bool hiding_321{};
    bool flag_322{};
    bool flag_323{};
    bool flag_324{};
};

// ---------------------------------------------------------------- math.rs
// VMX arithmetic shared by the possession stages. Four stored lanes, xyz dot.
namespace math {
inline float dot(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline Vector sub(const Vector& a, const Vector& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3]}; }
inline Vector scale(const Vector& a, float s) { return {a[0] * s, a[1] * s, a[2] * s, a[3] * s}; }
inline Vector madd(const Vector& a, float s, const Vector& b) {
    return {std::fma(a[0], s, b[0]), std::fma(a[1], s, b[1]), std::fma(a[2], s, b[2]), std::fma(a[3], s, b[3])};
}
inline Vector cross(const Vector& a, const Vector& b) {
    return {std::fma(-a[2], b[1], a[1] * b[2]), std::fma(-a[0], b[2], a[2] * b[0]), std::fma(-a[1], b[0], a[0] * b[1]),
            std::fma(-a[3], b[3], a[3] * b[3])};
}
inline float inverse_sqrt(float s) {
    float r = rsqrt_estimate(s);
    for (int i = 0; i < 2; ++i) r = std::fma(r * 0.5f, std::fma(-s, r * r, 1.f), r);
    return r;
}
inline float length(const Vector& a) {
    const float s = dot(a, a);
    const float n = s * inverse_sqrt(s);
    return s == 0.f ? 0.f : n;
}
inline Vector unit(const Vector& a, const Vector& fallback) {
    const float s = dot(a, a);
    const float r = inverse_sqrt(s);
    const float n = s == 0.f ? 0.f : s * r;
    return n > from_bits(0x358637bdu) ? scale(a, r) : fallback;
}
inline float reciprocal(float x, std::size_t steps) {
    float r = reciprocal_estimate(x);
    for (std::size_t i = 0; i < steps; ++i) r = std::fma(r, std::fma(-r, x, 1.f), r);
    return r;
}
// 76D20 differs from atan2 at zero, including its signed-zero half-pi result.
inline float quadrant_angle(float y, float x) {
    const float basic = anim::input::native_atan(std::fma(y, reciprocal(x, 1), 0.f));
    const std::uint32_t sign = to_bits(y) & 0x8000'0000u;
    const float result = 0.f > x ? from_bits(0x40490fdbu | sign) + basic : basic;
    return x == 0.f ? from_bits(0x3fc90fdbu | sign) : result;
}
inline Vector transform_direction(const Frame& frame, const Vector& v) {
    return madd(frame[2], v[2], madd(frame[1], v[1], scale(frame[0], v[0])));
}
inline float projected_angle(const Vector& a0, const Vector& b0, const Vector& axis) {
    if (!(dot(a0, a0) * dot(b0, b0) > from_bits(0x37800000u))) return 0.f;
    const Vector a1 = sub(a0, scale(axis, dot(axis, a0)));
    const Vector b1 = sub(b0, scale(axis, dot(axis, b0)));
    const float aa = dot(a1, a1);
    const float bb = dot(b1, b1);
    const float gate = from_bits(0x38d1b717u);
    if (!(aa > gate && bb > gate)) return 0.f;
    const auto one = [](float x) {
        const float r = rsqrt_estimate(x);
        return std::fma(r * 0.5f, std::fma(-x, r * r, 1.f), r);
    };
    const Vector a = scale(a1, one(aa));
    const Vector b = scale(b1, one(bb));
    const float angle = reference::native_acos(std::fmin(std::fmax(dot(a, b), -1.f), 1.f));
    return dot(cross(a, b), axis) < 0.f ? from_bits(0x40c90fdbu) - angle : angle;
}
inline float wrap(float angle) {
    const float t = angle * from_bits(0x3e22f983u);
    const float fraction = t - std::floor(t);
    return (fraction - (fraction > 0.5f ? 1.f : 0.f)) * from_bits(0x40c90fdbu);
}
} // namespace math

// ---------------------------------------------------------------- lifecycle.rs (data)
namespace lifecycle {
struct Settings {
    float hide_distance{};
    float hide_offset{};
    float return_distance{};
    float mounted_return_distance{};
    float mounting_time{};
    PointGraph<8> retrieval_time{};
    PointGraph<8> retrieval_weight{};
    float throw_pitch{};
    PointGraph<8> throw_velocity{};
    float throw_target_pitch{};
    float throw_pitch_scalar{};
    float throw_roll_scalar{};
    float throw_yaw_scalar{};
};
// Actual completed physical and evaluated skeleton observations (board_manager::runtime::observe).
struct Observation {
    Processed processed{};
    std::uint32_t board_collision_flags_872{};
    std::uint32_t board_state_840{};
    std::array<bool, 2> hand_contacts{};
    std::array<Vector, 2> physical_hand_positions{};
    Frame animation_board_frame_12624{};
    std::array<Frame, 2> animation_hand_frames{};
    Frame attachment_frame_0{};
};
struct Alignment {
    Vector first_1008{};
    Vector second_1024{};
    float factor_1040{};
    bool flag_1044{};
    bool operator==(const Alignment&) const = default;
};
// Effects (Rust trait lifecycle::Effects): each call mutates the actual board/solver owner. E has
//   void enable_animation_soft();          void enable_animation_angular_only();
//   void disable_animation();              void disable_linear_drive();
//   void standard_board();    // 82C03AF8 clears 8384 bit7, executes 091F8/090C0, enables selected volumes
//   void released_board();    // 7549C..54D0 sets 8384 bit7, deck drag literal 416FFFFF, 09160, enables volumes
//   void collision_volumes(bool enabled);  void clear_alignment();
//   void alignment(const Alignment&);      void velocity(const Vector&);
//   void position(const Vector&);          void hook_frame(const Frame&);
//   void target_position_velocity(const Vector&);  void torque(const Vector&);
// board_possession_game::Effects<Board> is the skate-game implementation.
} // namespace lifecycle

// ---------------------------------------------------------------- angular.rs
// 82C07328: requested angular displacement becomes deck angular acceleration. Keep both
// inverse-inertia transforms: cancellation would change rounding and singular-matrix behaviour.
namespace angular {
inline Vector acceleration_delta(const Vector& request, const Vector& omega, const std::array<Vector, 3>& inverse_inertia) {
    using namespace math;
    const Vector& a = inverse_inertia[0];
    const Vector& b = inverse_inertia[1];
    const Vector& c = inverse_inertia[2];
    const std::array<Vector, 3> cofactor{cross(b, c), cross(c, a), cross(a, b)};
    const float determinant = dot(a, cofactor[0]);
    const float inv_det = reciprocal(determinant, 2);
    std::array<Vector, 3> inverse{};
    for (std::size_t i = 0; i < 3; ++i)
        inverse[i] = {cofactor[0][i] * inv_det, cofactor[1][i] * inv_det, cofactor[2][i] * inv_det, 0.f};
    const float dt = from_bits(0x3c888889u);
    const Vector axis = unit(request, ZERO);
    const Vector residual = sub(request, scale(axis, dot(axis, scale(omega, dt))));
    const Vector local = transform_direction(Frame{inverse[0], inverse[1], inverse[2], ZERO}, scale(residual, reciprocal(dt, 2)));
    return transform_direction(Frame{a, b, c, ZERO}, scale(local, reciprocal(dt, 2)));
}
} // namespace angular

// ---------------------------------------------------------------- motion.rs (free functions)
namespace motion {
inline constexpr std::uint32_t DT_BITS = 0x3c888889u;
inline constexpr std::uint32_t RADIANS_BITS = 0x3c8efa35u;
// 764F0 retains even the initial zero-yaw construction and all fused products.
inline Vector throw_velocity(const Processed& p, const lifecycle::Settings& s) {
    using namespace math;
    const float radians = from_bits(RADIANS_BITS);
    const auto [sin0, cos0] = reference::sin_cos(0.f * radians);
    const Frame yaw{{{cos0, 0.f, -sin0, cos0}, {0.f, 1.f, 0.f, 0.f}, {sin0, 0.f, cos0, sin0}, ZERO}};
    const auto [sin, cos] = reference::sin_cos(-s.throw_pitch * radians);
    const Vector local = transform_direction(yaw, {0.f, -sin, cos, 0.f});
    const Vector direction = transform_direction(p.player_frame_192, local);
    const float speed = length(p.velocity_912);
    return scale(direction, speed + s.throw_velocity.evaluate(speed));
}
// 767D0: yaw, pitch, roll torque outputs in source append order.
inline std::array<Vector, 3> throw_torques(const Processed& p, const lifecycle::Settings& s) {
    using namespace math;
    const float radians = from_bits(RADIANS_BITS);
    Vector flat_board = p.board_frame_64[2];
    flat_board[1] = 0.f;
    Vector flat_direction = p.direction_400;
    flat_direction[1] = 0.f;
    const Vector heading = unit(flat_direction, unit(flat_board, {0.f, 0.f, 1.f, 0.f}));
    const Vector up{0.f, 1.f, 0.f, 0.f};
    const Vector right0 = cross(up, heading);
    const Frame basis{right0, up, heading, ZERO};
    const auto [sin, cos] = reference::sin_cos(-s.throw_target_pitch * radians);
    const Vector target_right = transform_direction(basis, {1.f, 0.f, 0.f, 1.f});
    const Vector target_up = transform_direction(basis, {0.f, cos, sin, 0.f});
    const Vector target_forward = transform_direction(basis, {0.f, -sin, cos, 0.f});
    Vector forward = p.board_frame_64[2];
    Vector right = p.board_frame_64[0];
    if (0.f > dot(forward, target_forward)) {
        for (auto& v : forward) v = -v;
        for (auto& v : right) v = -v;
    }
    return {scale(scale(target_up, wrap(projected_angle(forward, target_forward, target_up))), s.throw_yaw_scalar),
            scale(scale(target_right, wrap(projected_angle(forward, target_forward, target_right))), s.throw_pitch_scalar),
            scale(scale(target_forward, wrap(projected_angle(right, target_right, target_forward))), s.throw_roll_scalar)};
}
} // namespace motion

// ---------------------------------------------------------------- board_possession.rs State
struct State {
    Retrieval retrieval{};
    std::array<HandDrive, 2> hands{};
    std::uint32_t selected_hand_424{2};
    bool operator==(const State&) const = default;

    // ---- lifecycle.rs
    // 75EA0 retains the optional throw's word444 write made inside LetGo.
    template <class E>
    void stop(SkateboardControllerFields& f, const lifecycle::Observation& o, const lifecycle::Settings& s, E& e) {
        if (f.system_on_452) {
            f.word_444 = 0;
            if (f.state_448 != 0) {
                let_go(f, o, s, e);
                f.state_448 = 0;
            }
            f.system_on_452 = false;
        }
    }
    // 75370 writes held state BEFORE selecting/arming the hand and drive frames.
    template <class E>
    void hold(SkateboardControllerFields& fields, const lifecycle::Observation& o, E& e) {
        e.enable_animation_soft();
        e.standard_board();
        e.collision_volumes(true);
        fields.state_448 = 1;
        selected_hand_424 = ((~o.processed.flags_2476) >> 2) & 1u;
        hands.at(selected_hand_424).dynamics = {{{0x4395ffffu, 0u, 0x468c9fffu, 2u}, {0x4395ffffu, 0u, 0x468c9fffu, 2u}}};
        update_drive_frames(o);
    }
    void disable_hand() {
        if (selected_hand_424 != 2) {
            hands.at(selected_hand_424).dynamics = {{{0u, 0u, 0u, 2u}, {0u, 0u, 0u, 2u}}};
            selected_hand_424 = 2;
        }
    }
    // ==== drop-in ==== 82D75AC8 (RECOVERED, TU3 listing; its only caller is the Ground update's possession step
    // 82D31D1C..D44 for BipedBoardOnGround): the animation puts the board down. It is NOT StopController 82D75EA0:
    // Controller+452 (system on) stays set, so the SetPhysicsState out of 500..502 that follows still lets go of the board.
    // Order: the selected hand's two drive records {0, 0, 0, 2} and 424 = 2 (82D75AE0..B34), the animated byte +290 = 1 and
    // the hook's linear words {Globals+12, 0, Globals+912, 2} (82D75B38..B64), HookEnableAngularDriveSoft 82C0D5C0,
    // SetStandard 82C03AF8, EnableCollisionVolumes 82C06ED8, 424 = 2, 448 = 5.
    template <class E>
    void put_on_ground(SkateboardControllerFields& fields, E& e) {
        disable_hand();
        e.enable_animation_ground();
        e.standard_board();
        e.collision_volumes(true);
        selected_hand_424 = 2;
        fields.state_448 = 5;
    }
    // 75440 does not itself change 448. Caller transitions after all actions.
    template <class E>
    void let_go(SkateboardControllerFields& fields, const lifecycle::Observation& o, const lifecycle::Settings& s, E& e) {
        e.disable_animation();
        e.released_board();
        e.collision_volumes(true);
        e.clear_alignment();
        disable_hand();
        if (fields.state_448 == 4) e.velocity(ZERO);
        fields.word_444 = 0;
        if ((o.processed.flags_2476 & 0x1000u) != 0) {
            fields.word_444 = 8;
            e.velocity(motion::throw_velocity(o.processed, s));
        }
    }
    template <class E>
    void hide(const lifecycle::Observation& o, E& e) {
        e.collision_volumes(false);
        e.disable_linear_drive();
        e.clear_alignment();
        disable_hand();
        retrieval = Retrieval{};
        retrieval.initial_0 = o.processed.board_frame_64;
        retrieval.elapsed_192 = 0.f;
        e.enable_animation_angular_only();
    }
    template <class E>
    void retrieve(const SkateboardControllerFields& fields, const lifecycle::Observation& o, const lifecycle::Settings& s, E& e) {
        using namespace math;
        e.collision_volumes(false);
        e.clear_alignment();
        e.enable_animation_angular_only();
        const Vector old = retrieval.initial_0[3];
        retrieval = Retrieval{};
        retrieval.initial_0 = o.processed.board_frame_64;
        if (fields.state_448 == 3) retrieval.initial_0[3] = old;
        retrieval.target_64 = o.attachment_frame_0;
        Vector delta = sub(retrieval.initial_0[3], retrieval.target_64[3]);
        float distance = length(delta);
        const float tiny = from_bits(0x3a83126fu);
        if (!(distance >= tiny)) {
            distance = tiny;
            delta = scale(o.processed.player_frame_192[2], tiny);
        }
        const bool mounting = (o.processed.flags_2480 & 0x80000u) != 0;
        const float maximum = mounting ? s.mounted_return_distance : s.return_distance;
        if (distance > maximum || fields.state_448 == 3) {
            retrieval.initial_0[3] = madd(scale(delta, maximum), reciprocal(distance, 2), retrieval.target_64[3]);
            e.position(retrieval.initial_0[3]);
            distance = maximum;
        }
        retrieval.duration_196 = s.retrieval_time.evaluate(distance);
        retrieval.elapsed_192 = 0.f;
        if (mounting) {
            const float d = retrieval.duration_196;
            retrieval.duration_196 = s.mounting_time - d >= 0.f ? d : s.mounting_time;
        }
    }
    // 75F00. Fields are borrowed from the single existing controller owner.
    template <class E>
    void update_state(SkateboardControllerFields& f, const lifecycle::Observation& o, const lifecycle::Settings& s, E& e) {
        using namespace math;
        const Processed& p = o.processed;
        switch (f.state_448) {
        case 1: {
            const bool free_allowed = (p.flags_2480 & 0x80000u) == 0 && (p.flags_2488 & 0x8000000u) == 0;
            if ((p.flags_2476 & 0x2000u) != 0 || (free_allowed && (o.board_collision_flags_872 & 0x4000000u) != 0)) {
                f.word_444 = 0;
                let_go(f, o, s, e);
                f.state_448 = 2;
            } else {
                const std::size_t hand = selected_hand_424 == 0 ? 0 : 1;
                e.alignment(lifecycle::Alignment{unit(sub(o.physical_hand_positions[hand], p.board_frame_64[3]), ZERO),
                                                 unit(sub(p.position_592, p.board_frame_64[3]), ZERO), from_bits(0x3f4ccccdu), true});
            }
            break;
        }
        case 2: {
            const Vector delta = sub(p.board_frame_64[3], p.position_592);
            const bool distant = dot(delta, delta) > s.hide_distance * s.hide_distance;
            if ((p.flags_2480 & 0x80000u) != 0 || (p.flags_2476 & 0x800u) != 0) {
                f.word_444 = 0;
                retrieve(f, o, s, e);
                f.state_448 = 4;
            } else if (distant || o.board_state_840 == 6) {
                f.word_444 = 0;
                hide(o, e);
                f.state_448 = 3;
            }
            break;
        }
        case 3:
            if ((p.flags_2480 & 0x80000u) != 0 || (p.flags_2476 & 0x800u) != 0) {
                f.word_444 = 0;
                retrieve(f, o, s, e);
                f.state_448 = 4;
            }
            break;
        case 4: {
            const std::size_t hand = ((~p.flags_2476) >> 2) & 1u;
            if ((p.flags_2480 & 0x80000u) == 0 && o.hand_contacts[hand]) {
                f.word_444 = 0;
                let_go(f, o, s, e);
                f.state_448 = 2;
            } else if (!(retrieval.progress_200 < 1.f)) {
                e.velocity(ZERO);
                f.word_444 = 0;
                hold(f, o, e);
                f.state_448 = 1;
            }
            break;
        }
        case 5:
            if ((o.board_collision_flags_872 & 0x4000000u) != 0) {
                f.word_444 = 0;
                let_go(f, o, s, e);
                f.state_448 = 2;
            } else {
                e.alignment(lifecycle::Alignment{p.board_frame_64[2], p.board_frame_64[2], from_bits(0x3f733333u), false});
            }
            break;
        default:
            break;
        }
    }

    // ---- motion.rs
    // 751D8: inverse board rotation and inverse translation are evaluated separately before
    // composing the selected hand. Preserve z/y/x order.
    void update_drive_frames(const lifecycle::Observation& o) {
        using namespace math;
        const std::size_t hand = selected_hand_424 == 0 ? 0 : 1;
        const Frame& a = o.animation_board_frame_12624;
        const Frame& b = o.animation_hand_frames[hand];
        Frame inverse{};
        for (std::size_t column = 0; column < 3; ++column) inverse[column] = {a[0][column], a[1][column], a[2][column], 0.f};
        inverse[3] = ZERO;
        const Vector negative = sub(ZERO, a[3]);
        const Vector translation = madd(inverse[0], negative[0], madd(inverse[1], negative[1], scale(inverse[2], negative[2])));
        Frame parent = IDENTITY;
        for (std::size_t i = 0; i < 3; ++i) parent[i] = transform_direction(inverse, b[i]);
        parent[3] = madd(inverse[2], b[3][2], madd(inverse[1], b[3][1], madd(inverse[0], b[3][0], translation)));
        hands.at(selected_hand_424).child = IDENTITY;
        hands.at(selected_hand_424).parent = parent;
    }
    // Controller block 82DB6150..61B0, after the physical state's update callback.
    template <class E>
    void update(SkateboardControllerFields& f, const lifecycle::Observation& o, const lifecycle::Settings& s, E& e) {
        using namespace math;
        if (!f.system_on_452) return;
        update_state(f, o, s, e);
        const float dt = from_bits(motion::DT_BITS);
        switch (f.state_448) {
        case 1:
            update_drive_frames(o);
            break;
        case 2:
            if (static_cast<std::int32_t>(f.word_444) > 0) {
                f.word_444 = f.word_444 - 1u;
                for (const Vector& torque : motion::throw_torques(o.processed, s)) e.torque(torque);
            }
            break;
        case 3:
            retrieval.elapsed_192 += dt;
            retrieval.progress_200 = 0.5f;
            retrieval.weight_204 = 0.5f;
            retrieval.target_64 = retrieval.initial_0;
            retrieval.target_64[3] = madd(o.processed.hide_direction_464, s.hide_offset, o.processed.player_frame_192[3]);
            retrieval.current_128 = retrieval.target_64;
            e.hook_frame(retrieval.current_128);
            e.position(retrieval.current_128[3]);
            e.velocity(ZERO);
            break;
        case 4: {
            retrieval.elapsed_192 += dt;
            const float fraction = retrieval.elapsed_192 / retrieval.duration_196;
            retrieval.progress_200 = 1.f - fraction >= 0.f ? fraction : 1.f;
            retrieval.weight_204 = s.retrieval_weight.evaluate(retrieval.progress_200);
            retrieval.target_64 = o.attachment_frame_0;
            retrieval.current_128 = foot_ik::interpolate_affine(retrieval.initial_0, retrieval.target_64, retrieval.weight_204);
            e.hook_frame(retrieval.current_128);
            e.target_position_velocity(retrieval.current_128[3]);
            break;
        }
        default:
            break;
        }
    }
};

// Complete 82D76D20 numerical/byte publication, given the actual 82BE3170 bone11.
inline Fill fill(const SkateboardControllerFields& fields, const State& state, const Processed& p, const Frame& bone11) {
    using namespace math;
    const Frame& frame = p.player_frame_192;
    const Vector on_axis = madd(frame[1], dot(sub(bone11[3], frame[3]), frame[1]), frame[3]);
    const Vector position = fields.state_448 == 3 ? state.retrieval.initial_0[3] : p.board_frame_64[3];
    const Vector delta = sub(position, on_axis);
    const float angle = quadrant_angle(dot(delta, frame[0]), dot(delta, frame[2]));
    const std::uint32_t s = fields.state_448;
    const std::uint32_t bits = p.flags_2476;
    Fill out;
    out.angle_36 = angle;
    out.angle_40 = 0.f;
    out.held_311 = s == 1;
    out.free_312 = s == 2 || s == 3 || s == 4;
    out.returning_313 = s == 4;
    out.hiding_321 = s == 3;
    out.flag_322 = (bits & 0x200u) != 0;
    out.flag_323 = (bits & 0x400u) != 0 || s == 4;
    out.flag_324 = (bits & 0x400u) != 0 || ((bits & 0x800u) != 0 && s == 4);
    return out;
}

// ---------------------------------------------------------------- manager.rs
// Ground state56's hand manager, distinct from SkateboardController448.
namespace manager {
struct Hand {
    std::array<Vector, 5> vectors_0_to_64{{ZERO, ZERO, {0.f, 1.f, 0.f, 0.f}, ZERO, ZERO}};
    std::uint32_t word_80{};
    bool flag_84{};
    std::array<float, 2> scalars_96_100{};
    std::array<bool, 4> flags_104_to_107{};
    bool operator==(const Hand&) const = default;
};
// Actual skeleton 16432 object's reset fields; all other fields survive.
struct SkeletonReset {
    bool& enabled_464;
    std::array<float, 4>& values_468;
    std::array<float, 4>& values_484;
    std::array<std::uint32_t, 4>& words_500;
};
struct State {
    std::array<Hand, 2> hands{};
    std::array<Vector, 4> vectors_224_to_272{};
    std::array<float, 3> scalars_288_to_296{};
    std::uint32_t word_300{2};
    std::array<bool, 4> flags_304_to_307{};
    std::array<std::uint32_t, 3> words_308_to_316{};
    bool operator==(const State&) const = default;
    // 82D77168 writes only the represented fields, not pointer fields 320 onward or unwritten
    // gaps 88..95 in each hand record.
    void reset() { *this = State{}; }
    // 82D770D8 preserves hand state across 500/501/502 and always publishes 304.
    void enter(std::uint32_t previous_2504, std::uint32_t current_2508, const SkeletonReset& skeleton) {
        if (!(previous_2504 == 500 || previous_2504 == 501 || previous_2504 == 502)) {
            reset();
            skeleton.values_468 = {};
            skeleton.values_484 = {};
            skeleton.words_500 = {};
            skeleton.enabled_464 = false;
        }
        flags_304_to_307[0] = current_2508 == 502;
    }
};
} // namespace manager
} // namespace board_possession

// ================================================================ skate-game physics/offboard/board_possession.rs
// Live board controller adapter. The caller borrows the existing board and state448 owners; this
// module never advances a second physics island.
namespace board_possession_game {
using board_possession::lifecycle::Alignment;

// physics/contact.rs RetailContactMaterial.
struct ContactMaterial {
    float static_friction{};
    float dynamic_friction{};
    float restitution{};
    bool operator==(const ContactMaterial&) const = default;
};
// physics/drive_frames.rs RetailAffineTransform: basis columns (Ri, Up, At) and translation.
struct AffineTransform {
    std::array<std::array<float, 3>, 3> columns{};
    Vector3 translation{};
    bool operator==(const AffineTransform&) const = default;
};
inline constexpr std::size_t BODY_COUNT = 7; // board parts; the deck is body 6
inline constexpr std::size_t DECK = 6;

// Three shared shapes: deck aggregate A064, truck capsule A87C used by both trucks A8B0/A8FC,
// wheel sphere AB94 assigned to all four wheels AC44. Initialize from the actual authored shape
// flags; collision generation then reads these live flags instead of construction settings.
struct VolumeFlags {
    bool deck{};
    bool trucks{};
    bool wheels{};
    std::vector<bool> deck_children;
    void set_enabled(bool enabled) {
        deck = enabled;
        trucks = enabled;
        wheels = enabled;
        std::fill(deck_children.begin(), deck_children.end(), enabled);
    }
    bool operator==(const VolumeFlags&) const = default;
};
// The actual three material slots read by the colliders (wheels, trucks, deck).
struct Materials {
    ContactMaterial* wheels{};
    ContactMaterial* trucks{};
    ContactMaterial* deck{};
    void set(const std::array<ContactMaterial, 3>& values) {
        *wheels = values[0];
        *trucks = values[1];
        *deck = values[2];
    }
};
inline Vector3 xyz(const Vector& v) { return {v[0], v[1], v[2]}; }
inline Vector vector(const Vector3& v) { return {v.x, v.y, v.z, 0.f}; }
inline AffineTransform affine(const Frame& v) {
    AffineTransform t;
    for (std::size_t i = 0; i < 3; ++i) t.columns[i] = {v[i][0], v[i][1], v[i][2]};
    t.translation = xyz(v[3]);
    return t;
}

// The Effects implementation over the live board. Board is the caller's adapter onto its board
// owner (skate-core BoardRuntime semantics), with:
//   void hook_enable_animation_soft(std::uint8_t& animated);  // HookDriveState::enable_animation_soft 82C04708
//                                                             // (animated = 1, linear soft 5000 + 82C0D5C0 angular soft)
//   void hook_enable_angular_only(std::uint8_t& animated);    // 82C05658 (animated = 1, angular soft, linear (0,0,0,2))
//   void hook_disable_animation(std::uint8_t& animated);      // animated = 0, both halves (0,0,0,2)
//   void hook_disable_linear();                               // linear half (0,0,0,2)
//   void set_angular_drag(std::size_t body, float drag);      // bodies_mut()[body].inertia.angular_drag
//   void set_collision_group(std::uint32_t group);
//   void set_linear_velocity(std::size_t body, const Vector3&); // bodies_mut()[body].rates.linear_velocity
//   AffineTransform part_transform(std::size_t part) const;   // part_transforms()[part]
//   void set_transform(const AffineTransform& target);        // BoardRuntime::set_transform (whole board + hook moved
//                                                             // so the deck part lands on target; world inverse inertias refreshed)
//   void set_hook_transform(const AffineTransform& target);   // the hook target body's pose (zero response)
//   Vector3 position(std::size_t body) const;                 // rates.position (centre of mass)
//   Vector3 angular_velocity(std::size_t body) const;
//   std::array<std::array<float, 3>, 3> world_inverse_inertia(std::size_t body) const; // rates.world_inverse_inertia.columns
//   Vector3 torque_acceleration(std::size_t body) const;
//   void set_torque_acceleration(std::size_t body, const Vector3&);
//   void set_cool_down(std::size_t body, std::uint32_t);
template <class Board>
struct Effects {
    Board& board;
    std::uint8_t& animated_290;
    bool& wiping_out;
    bool& alignment_active;
    Alignment& alignment_value;
    VolumeFlags& volumes;
    Materials materials;
    // Wheels, trucks, deck, from their original standard-material settings.
    std::array<ContactMaterial, 3> standard_materials{};
    ContactMaterial released_material{};
    // 091F8: actual 8D3065CED858A7DF field multiplied by 822F860C.
    float standard_angular_drag{};
    float processed_dt_2604{};

    void enable_animation_soft() { board.hook_enable_animation_soft(animated_290); }
    // ==== drop-in ==== 82D75B38..B6C (put_on_ground): the animated byte, the hook's linear HardDrive words (Globals+12, 0,
    // Globals+912, mode 2; the same words Boneless Enter 82D4C900 writes) and the soft angular drive 82C0D5C0.
    void enable_animation_ground() { board.hook_enable_linear_and_angular_soft(animated_290, {0x426FFFFFu, 0u, 0x4560FFFEu, 2u}); }
    void enable_animation_angular_only() { board.hook_enable_angular_only(animated_290); }
    void disable_animation() { board.hook_disable_animation(animated_290); }
    void disable_linear_drive() { board.hook_disable_linear(); }
    void standard_board() {
        wiping_out = false;
        board.set_angular_drag(DECK, standard_angular_drag);
        board.set_collision_group(4);
        materials.set(standard_materials);
        collision_volumes(true);
    }
    void released_board() {
        wiping_out = true;
        board.set_angular_drag(DECK, from_bits(0x416fffffu));
        board.set_collision_group(7);
        materials.set({released_material, released_material, released_material});
        collision_volumes(true);
    }
    void collision_volumes(bool enabled) { volumes.set_enabled(enabled); }
    void clear_alignment() { alignment_active = false; }
    void alignment(const Alignment& value) {
        alignment_value = value;
        alignment_active = true;
    }
    void velocity(const Vector& value) {
        for (std::size_t body = 0; body < BODY_COUNT; ++body) board.set_linear_velocity(body, xyz(value));
    }
    void position(const Vector& value) {
        AffineTransform target = board.part_transform(DECK);
        target.translation = xyz(value);
        board.set_transform(target);
    }
    void hook_frame(const Frame& value) { board.set_hook_transform(affine(value)); }
    void target_position_velocity(const Vector& value) {
        const Vector3 center = board.position(DECK);
        const Vector delta{value[0] - center.x, value[1] - center.y, value[2] - center.z, 0.f};
        Vector scaled{};
        for (std::size_t i = 0; i < 4; ++i) scaled[i] = delta[i] * (1.f / processed_dt_2604);
        velocity(scaled);
    }
    void torque(const Vector& value) {
        const auto columns = board.world_inverse_inertia(DECK);
        std::array<Vector, 3> tensor{};
        for (std::size_t i = 0; i < 3; ++i) tensor[i] = {columns[i][0], columns[i][1], columns[i][2], 0.f};
        const Vector delta = board_possession::angular::acceleration_delta(value, vector(board.angular_velocity(DECK)), tensor);
        const Vector3 a = board.torque_acceleration(DECK);
        board.set_torque_acceleration(DECK, Vector3{a.x + delta[0], a.y + delta[1], a.z + delta[2]});
        board.set_cool_down(DECK, 0);
    }
};

// ---------------------------------------------------------------- settings.rs
// Constructor 74DD8, class 7DEA05DC70A1ED7D / default D7EDBD362D7D2152.
namespace settings {
// 091F8 full hash 8D3065CED858A7DF, literal 822F860C = 426FFFFF.
inline float standard_angular_drag(const anim::StockCollections& data) {
    return data.real("physicsdeck", "default", "DeckAngularDrag") * from_bits(0x426fffffu);
}
inline PointGraph<8> curve(const anim::StockCollections& data, const char* name) {
    const auto field = data.field("physics_skatecontroller", "default", name);
    if (field.type != assets::attrib_hash64("Sk8::PointNegGraphData8"))
        throw std::runtime_error(std::string(name) + ": expected PointNegGraphData8");
    const auto words = data.words<20>("physics_skatecontroller", "default", name);
    std::array<float, 20> values{};
    for (std::size_t i = 0; i < 20; ++i) values[i] = from_bits(words[i]);
    for (const float v : values)
        if (!std::isfinite(v)) throw std::runtime_error(std::string(name) + ": nonfinite stock graph");
    PointGraph<8> graph;
    for (std::size_t i = 0; i < 8; ++i) graph.x[i] = values[4 + i];
    for (std::size_t i = 0; i + 1 < 8; ++i)
        if (graph.x[i] > graph.x[i + 1]) throw std::runtime_error(std::string(name) + ": unordered stock knots");
    for (std::size_t i = 0; i < 8; ++i) graph.y[i] = values[12 + i];
    return graph;
}
inline board_possession::lifecycle::Settings load(const anim::StockCollections& data) {
    const auto real = [&](const char* name) { return data.real("physics_skatecontroller", "default", name); };
    board_possession::lifecycle::Settings s;
    s.hide_distance = real("MaxDistance");
    s.hide_offset = real("DistanceToHideSkateboard");
    s.return_distance = real("DistanceForBoardReturn");
    s.mounted_return_distance = real("DistanceForMountedReturn");
    s.mounting_time = real("MinTimeToRetrieveBoardWhileMounting");
    s.retrieval_time = curve(data, "RetrievalTimeVsDist");
    s.retrieval_weight = curve(data, "RetrievalSpeedCurve");
    s.throw_pitch = real("ThrownSkateboardLaunchPitch");
    s.throw_velocity = curve(data, "ThrownSkateboardVelocity");
    s.throw_target_pitch = real("ThrownSkateboardPitchTarget");
    s.throw_pitch_scalar = real("ThrownSkateboardPitchScalar");
    s.throw_roll_scalar = real("ThrownSkateboardRollScalar");
    s.throw_yaw_scalar = real("ThrownSkateboardYawScalar");
    return s;
}
} // namespace settings

// ---------------------------------------------------------------- drives.rs
// 74FD8 creates both persistent hand drives. AddDrive reverses argument bodies: child/internal A
// is skeleton part 3/7 (hand i), parent/internal B is deck 6. This returns, per hand, what
// drives.rs append() passes to build_drive_rows: the drive frames and the HardDrive dynamics. The
// caller builds the rows with its own drive builder: body A = hands[i] (reaction index of skeleton
// part 3 for i = 0, part 7 for i = 1), body B = the deck (reaction index of deck 6), the island's dt.
namespace drives {
struct DriveParams {
    float spring_or_max_velocity{};
    float damping{};
    float max_strength{};
    std::uint32_t drive_type{}; // RetailDriveType: always HardDrive = 2 here
};
struct HandDriveDescription {
    // retail_quaternion_from_basis + translation, words [qx qy qz qw px py pz 0] for body A (child)
    // then body B (parent), BEFORE prepare_bone_drive_frames' quaternion normalization...
    std::array<std::uint32_t, 16> raw_frames{};
    // ...and after it (82763BC4..3C44 normalize_drive_frames): the frames build_drive_rows receives.
    std::array<std::uint32_t, 16> frames{};
    DriveParams linear{};
    DriveParams angular{};
};
// drive_preparation/mod.rs normalize_drive_frames.
inline void normalize_drive_frames(std::array<std::uint32_t, 16>& frames) {
    for (const std::size_t offset : {std::size_t{0}, std::size_t{8}}) {
        std::array<float, 4> q{};
        for (std::size_t i = 0; i < 4; ++i) q[i] = from_bits(frames[offset + i]);
        const float d = (q[0] * q[0] + q[1] * q[1] + q[2] * q[2]) + q[3] * q[3];
        float e = rsqrt_estimate(d);
        for (int k = 0; k < 2; ++k) {
            const float squared = e * e;
            const float half = e * 0.5f;
            e = std::fma(half, std::fma(-d, squared, 1.f), e);
        }
        for (std::size_t i = 0; i < 4; ++i) frames[offset + i] = to_bits(q[i] * e);
    }
}
// Rust append(state, deck, hands, ...): a hand is skipped when (deck.state_flags |
// hands[i].state_flags) & 4 == 0.
inline std::array<std::optional<HandDriveDescription>, 2> append(const board_possession::State& state, std::uint32_t deck_state_flags,
                                                                 const std::array<std::uint32_t, 2>& hand_state_flags) {
    std::array<std::optional<HandDriveDescription>, 2> out{};
    for (std::size_t i = 0; i < 2; ++i) {
        if (((deck_state_flags | hand_state_flags[i]) & 4u) == 0) continue;
        const board_possession::HandDrive& drive = state.hands[i];
        HandDriveDescription d;
        std::size_t offset = 0;
        for (const Frame* f : {&drive.child, &drive.parent}) {
            const V4 q = reference::quaternion_from_basis(*f);
            const std::array<float, 8> words{q[0], q[1], q[2], q[3], (*f)[3][0], (*f)[3][1], (*f)[3][2], 0.f};
            for (std::size_t k = 0; k < 8; ++k) d.raw_frames[offset + k] = to_bits(words[k]);
            offset += 8;
        }
        d.frames = d.raw_frames;
        normalize_drive_frames(d.frames);
        const auto params = [](const std::array<std::uint32_t, 4>& v) {
            return DriveParams{from_bits(v[0]), from_bits(v[1]), from_bits(v[2]), 2u};
        };
        d.linear = params(drive.dynamics[0]);
        d.angular = params(drive.dynamics[1]);
        out[i] = d;
    }
    return out;
}
} // namespace drives
} // namespace board_possession_game

// ================================================================ skate-game physics/offboard/board_manager.rs
// Persistent SkateboardController adapter, not the grab-spline query manager. TU3 82D74FD8 creates
// two hand/deck drives; 82DB6150 updates possession after the physical state's Update and before the
// common board update. State448/word444/system452 are borrowed from the existing controller.
namespace board_manager {
using board_possession::lifecycle::Observation;
using board_possession::lifecycle::Settings;
using player_lifecycle::SkateboardControllerFields;

struct Owner {
    board_possession::State state{};
    Settings settings{};

    static Owner load(const anim::StockCollections& data) { return Owner{board_possession::State{}, board_possession_game::settings::load(data)}; }
    // Call once after the selected physical state Update. Observations must come from the
    // evaluated skeleton and completed contact publications.
    template <class E>
    void update(SkateboardControllerFields& fields, const Observation& observation, E& effects) {
        state.update(fields, observation, settings, effects);
    }
    template <class E>
    void hold(SkateboardControllerFields& fields, const Observation& observation, E& effects) {
        state.hold(fields, observation, effects);
    }
    // LetGo does not assign state448: the physical-state lifecycle or UpdateState caller does that
    // after disabling the physical drives.
    template <class E>
    void let_go(SkateboardControllerFields& fields, const Observation& observation, E& effects) {
        state.let_go(fields, observation, settings, effects);
    }
    template <class E>
    void stop(SkateboardControllerFields& fields, const Observation& observation, E& effects) {
        state.stop(fields, observation, settings, effects);
    }
    // 82DB8CE4..8D1C and 82DB8D6C..8DA4: clear the countdown even when already off, Stop, then
    // 74D30 resets retrieval only (not hand frames).
    template <class E>
    void reset_for_teleport(SkateboardControllerFields& fields, const Observation& observation, E& effects) {
        fields.word_444 = 0;
        stop(fields, observation, effects);
        state.retrieval = board_possession::Retrieval{};
        // The second pass (82DB8D6C..8DA4, after the skeleton teleport) zeroes 444 again unconditionally, so a LetGo
        // throw countdown (444 = 8) written by the first pass's Stop does not survive the teleport.
        if (!::skate3::viewer::reference::rust_parity::teleport_keeps_throw_countdown) fields.word_444 = 0;
    }
    // append_drives: the frames/parameters of the two hand drives (see board_possession_game::drives).
    std::array<std::optional<board_possession_game::drives::HandDriveDescription>, 2> append_drives(
        std::uint32_t deck_state_flags, const std::array<std::uint32_t, 2>& hand_state_flags) const {
        return board_possession_game::drives::append(state, deck_state_flags, hand_state_flags);
    }
    // 82D76D20: pass the real Skeleton::GetBoneTransform(11), not a hand, root, deck frame or
    // bind-pose substitute.
    board_possession::Fill fill(const SkateboardControllerFields& fields, const board_possession::Processed& processed, const Frame& bone_11) const {
        return board_possession::fill(fields, state, processed, bone_11);
    }
};

// SetPhysicsState owns a mutable StateChangeData while invoking callbacks. This short-lived adapter
// borrows the real physical owners and retains only the pre-transition controller fields needed by
// LetGo (notably RETURNING). It executes effects immediately; it is not a deferred event queue.
// It is the SkateboardControllerActions passed to player_lifecycle::prepare_skateboard_controller.
template <class E>
struct Transition {
    Owner& owner;
    const Observation& observation;
    E& effects;
    SkateboardControllerFields previous;
    bool changed{};

    Transition(Owner& owner_, const Observation& observation_, E& effects_, SkateboardControllerFields previous_)
        : owner(owner_), observation(observation_), effects(effects_), previous(previous_) {}
    // Merge only the throw countdown. The caller's state448/system452 writes must survive. LetGo
    // sets word444 = 8 for the TU3 throw bit; discarding it would lose the subsequent eight
    // UpdateFreeBoard torque applications.
    void finish(SkateboardControllerFields& fields) const {
        if (changed) fields.word_444 = previous.word_444;
    }
    void hold_skateboard() {
        previous.word_444 = 0;
        owner.hold(previous, observation, effects);
        changed = true;
    }
    void let_go_of_skateboard() {
        previous.word_444 = 0;
        owner.let_go(previous, observation, effects);
        changed = true;
    }
};

// ---------------------------------------------------------------- board_manager/runtime.rs
// Live bindings for TU3 SkateboardController, 82DB6150 and 82D76D20.
namespace runtime {
using board_possession::lifecycle::Alignment;
using board_possession_game::ContactMaterial;
using board_possession_game::VolumeFlags;

// The physics settings LiveState::load reads (GamePhysics::settings).
struct PhysicsSettingsView {
    bool truck_collisions{};                         // settings.truck_collisions
    std::vector<bool> deck_children_collision;       // settings.deck_geometry.children[].collision_enabled
    ContactMaterial standard_wheel_material{};       // settings.standard_wheel_material
    ContactMaterial truck_material{};                // settings.truck_material (its value at load)
    ContactMaterial deck_material{};                 // settings.deck_material (its value at load)
};
// collision body classes of LiveState::volume_enabled (board_step::CollisionBody).
enum class CollisionBody { deck, front_truck, back_truck, other_board_part, not_board };

struct LiveState {
    VolumeFlags volumes{};
    Alignment alignment{};
    bool alignment_active{};
    std::array<ContactMaterial, 3> standard_materials{};
    ContactMaterial released_material{};
    float standard_drag{};
    std::optional<board_possession::Fill> output;

    static LiveState load(const anim::StockCollections& data, const PhysicsSettingsView& s) {
        const float friction = data.real("physics_wipeout", "default", "SkateboardFriction");
        LiveState live;
        live.volumes.deck = true;
        live.volumes.trucks = s.truck_collisions;
        live.volumes.wheels = true;
        live.volumes.deck_children = s.deck_children_collision;
        live.alignment = Alignment{ZERO, ZERO, 0.f, false};
        live.alignment_active = false;
        live.standard_materials = {s.standard_wheel_material, s.truck_material, s.deck_material};
        live.released_material = ContactMaterial{friction, friction, data.real("physics_wipeout", "default", "SkateboardRestitution")};
        live.standard_drag = board_possession_game::settings::standard_angular_drag(data);
        live.output.reset();
        return live;
    }
    // Rust effects(physics, animated, dt): borrow the board, the three live material slots
    // (settings.wheel_material / truck_material / deck_material), physics.board_wiping_out and the
    // Ground lifecycle's board_animated_290; dt is Processed timestep_2604.
    template <class Board>
    board_possession_game::Effects<Board> effects(Board& board, ContactMaterial& wheel_material, ContactMaterial& truck_material,
                                                  ContactMaterial& deck_material, bool& board_wiping_out, std::uint8_t& animated, float dt) {
        return board_possession_game::Effects<Board>{board,
                                                     animated,
                                                     board_wiping_out,
                                                     alignment_active,
                                                     alignment,
                                                     volumes,
                                                     board_possession_game::Materials{&wheel_material, &truck_material, &deck_material},
                                                     standard_materials,
                                                     released_material,
                                                     standard_drag,
                                                     dt};
    }
    // The compound children and shared truck shape are the actual fields the world colliders
    // consume (settings.truck_collisions, settings.deck_geometry.children[].collision_enabled).
    void publish_volumes(bool& truck_collisions, std::vector<bool>& deck_children_collision) const {
        truck_collisions = volumes.trucks;
        const std::size_t n = std::min(deck_children_collision.size(), volumes.deck_children.size());
        for (std::size_t i = 0; i < n; ++i) deck_children_collision[i] = volumes.deck_children[i];
    }
    bool volume_enabled(CollisionBody body) const {
        switch (body) {
        case CollisionBody::deck: return volumes.deck;
        case CollisionBody::front_truck:
        case CollisionBody::back_truck: return volumes.trucks;
        case CollisionBody::other_board_part: return volumes.wheels;
        case CollisionBody::not_board: return true;
        }
        return true;
    }
};

// observe(physics, skater) as a pure function of the fields it reads.
struct ObserveInput {
    std::optional<Frame> toolkit_deck;      // skater.player_input.toolkit.deck (82C01440..60: Processed64)
    Frame deck_frame{};                     // solve::deck_frame(&physics.board), used when no toolkit
    Frame effective_anim_transform_192{};   // processed.effective_anim_transform_192
    Vector position_592{};                  // processed.vectors_544_560_592_608[2]
    Vector velocity_912{};                  // processed.vectors_880_896_912_928_944[2]
    Vector direction_400{};                 // processed.vectors_400_416[0]
    Vector hide_direction_464{};            // processed.vectors_464_480_496_512_528[0]
    std::uint32_t flags_2476{};
    std::uint32_t flags_2480{};
    std::uint32_t flags_2488{};
    std::uint32_t collision_flags{};        // physics.riding.ground.collision_flags (board 872)
    std::array<std::uint32_t, 4> physics_surfaces{}; // physics.riding.wheel_lines.physics_surfaces
    std::array<bool, 4> wheel_in_contact{};  // physics.riding.ground.parts[0..4].in_contact
    std::array<bool, 2> hand_group_3{};      // collision_feedback.bones[3 / 7].groups[3] (82D761F0: Collision1232 + part*112 + 99)
    std::array<Vector, 2> hand_pose_translation{}; // skeleton.record.pose[3][3], pose[7][3]
    std::array<Frame, 3> drive_frames_0_3_7{};     // skeleton_input.drive_frames[0], [3], [7]
    Frame animation_to_world{};             // animated_skeleton.roots.animation_to_world
};

// 82C08818 votes only four wheel surfaces; physical contact counts four, line-only support counts
// one. Ties retain the lowest nonzero surface.
inline std::uint32_t surface(std::uint32_t collision_flags, const std::array<std::uint32_t, 4>& physics_surfaces,
                             const std::array<bool, 4>& wheel_in_contact) {
    if ((collision_flags & 0x0200'0000u) != 0) return 12;
    std::array<std::int32_t, 32> counts{};
    for (std::size_t i = 0; i < 4; ++i) {
        const std::size_t s = physics_surfaces[i];
        if (s != 0) counts.at(s) += wheel_in_contact[i] ? 4 : 1;
    }
    std::size_t best = 1;
    std::int32_t count = 0;
    for (std::size_t i = 1; i <= 13; ++i) {
        if (counts[i] > count) {
            best = i;
            count = counts[i];
        }
    }
    return static_cast<std::uint32_t>(best);
}

inline Observation observe(const ObserveInput& in) {
    Observation o;
    // 82C01440..60: Processed64 is the unmodified deck part transform.
    o.processed.board_frame_64 = in.toolkit_deck ? *in.toolkit_deck : in.deck_frame;
    o.processed.player_frame_192 = in.effective_anim_transform_192;
    o.processed.position_592 = in.position_592;
    o.processed.velocity_912 = in.velocity_912;
    o.processed.direction_400 = in.direction_400;
    o.processed.hide_direction_464 = in.hide_direction_464;
    o.processed.flags_2476 = in.flags_2476;
    o.processed.flags_2480 = in.flags_2480;
    o.processed.flags_2488 = in.flags_2488;
    o.board_collision_flags_872 = in.collision_flags;
    o.board_state_840 = surface(in.collision_flags, in.physics_surfaces, in.wheel_in_contact);
    o.hand_contacts = in.hand_group_3;
    o.physical_hand_positions = in.hand_pose_translation;
    o.animation_board_frame_12624 = in.drive_frames_0_3_7[0];
    o.animation_hand_frames = {in.drive_frames_0_3_7[1], in.drive_frames_0_3_7[2]};
    // 82BE3170 composes Skeleton11920 with current 12624; not the physical pose.
    o.attachment_frame_0 = reference::compose_affine(in.animation_to_world, in.drive_frames_0_3_7[0]);
    return o;
}

// physics.riding.ground.parts[] (all seven board parts) as publish reads them.
struct PartContact {
    bool in_contact{};
    Vector3 normal{};
};
// player_input.physical.off_board fields publish writes.
struct OffBoardPublication {
    float angle_36{};
    float angle_40{};
    std::uint8_t flag_311{};
    std::uint8_t free_board_312{};
    std::uint8_t returning_board_313{};
    std::uint8_t hiding_board_321{};
    std::uint8_t dropping_board_322{};
    std::uint8_t retrieving_board_323{};
    std::uint8_t flag_324{};
};
// Insert after finish_skater (completed contacts), before the next input. The alignment test is
// 82C0837C..8428 and publishes the actual release bit 872 (written to collision_flags, which the
// caller owns: physics.riding.ground.collision_flags). `input.collision_flags` is replaced by the
// updated value before observing. drive_frame_11 = skeleton_input.drive_frames[11].
inline board_possession::Fill publish(LiveState& live, std::uint32_t& collision_flags,
                                      const std::array<PartContact, board_possession_game::BODY_COUNT>& parts,
                                      const SkateboardControllerFields& fields, const Owner& owner, ObserveInput input,
                                      const Frame& drive_frame_11, OffBoardPublication& physical) {
    using board_possession::math::dot;
    if (live.alignment_active) {
        Vector first_negated{};
        Vector second_negated{};
        for (std::size_t i = 0; i < 4; ++i) {
            first_negated[i] = -live.alignment.first_1008[i];
            second_negated[i] = -live.alignment.second_1024[i];
        }
        for (const PartContact& part : parts) {
            if (part.in_contact && (dot(board_possession_game::vector(part.normal), first_negated) > live.alignment.factor_1040 ||
                                    dot(board_possession_game::vector(part.normal), second_negated) > live.alignment.factor_1040))
                collision_flags |= 0x0400'0000u;
        }
    }
    input.collision_flags = collision_flags;
    const Observation observation = observe(input);
    const Frame bone = reference::compose_affine(input.animation_to_world, drive_frame_11);
    const board_possession::Fill out = owner.fill(fields, observation.processed, bone);
    physical.angle_36 = out.angle_36;
    physical.angle_40 = out.angle_40;
    physical.flag_311 = out.held_311 ? 1 : 0;
    physical.free_board_312 = out.free_312 ? 1 : 0;
    physical.returning_board_313 = out.returning_313 ? 1 : 0;
    physical.hiding_board_321 = out.hiding_321 ? 1 : 0;
    physical.dropping_board_322 = out.flag_322 ? 1 : 0;
    physical.retrieving_board_323 = out.flag_323 ? 1 : 0;
    physical.flag_324 = out.flag_324 ? 1 : 0;
    live.output = out;
    return out;
}
// Call sequences of the other runtime.rs entry points (the caller owns observe's inputs, the
// effects' borrowed owners and the volume publication):
//   update (82DB6150..61B0; frame.rs after the selected state's Update, before solve):
//     if (!fields.system_on_452) return; o = observe(...); owner.update(fields, o, effects);
//     live.publish_volumes(...)
//   reset_for_teleport (82DB8998 brackets the teleport: before board.reset_physical, again after
//     the skeleton teleport): o = observe(...); owner.reset_for_teleport(fields, o, effects);
//     live.output.reset(); live.publish_volumes(...)
//   finish_teleport (82DB8E10..8E24, after teleport's SetPhysicsState(Ground)):
//     effects.standard_board(); live.publish_volumes(...)
} // namespace runtime
} // namespace board_manager

// ================================================================ skate-game physics/biped_ground/ground_board.rs
// Ground carried-board Update 82D31D1C..DB0. State60 is the SkateboardController; state52 in Sync
// 82D324B0 is a DIFFERENT grab-spline manager. Executes the original Stop/Hold effects on the
// existing possession/solver owner; does not run its common per-frame Update a second time.
// `observe` is a callable returning the Observation (board_manager::runtime::observe of the live
// inputs; evaluated only when an action runs). Returns true when Stop/Hold ran: the caller then
// publishes the volumes (live.publish_volumes), as the reference does.
namespace ground_board {
// ==== drop-in ==== RustReferenceStop = true replays the Rust reference (offboard_possession_vs_rust only): BipedBoardOnGround
// through StopController (system off), which TU3 does not do; the default is TU3's 82D75AC8 (board_possession::State::put_on_ground).
template <bool RustReferenceStop = false, class ObserveFn, class E>
bool update_possession(std::uint32_t processed_flags_2484, player_lifecycle::SkateboardControllerFields& fields,
                       board_manager::Owner& owner, ObserveFn&& observe, E& effects) {
    const std::uint32_t flags = processed_flags_2484;
    const std::uint32_t state = fields.state_448;
    std::uint32_t target = 0;
    if ((flags & 1u) != 0) {
        if (state == 2 || state == 3 || state == 4) return false;
        target = 5;
    } else {
        if (state != 5) return false;
        target = 1;
    }
    fields.word_444 = 0;
    if (state == target) return false;
    if constexpr (!RustReferenceStop) {
        if (target == 5) {
            owner.state.put_on_ground(fields, effects); // 82D75AC8
            return true;
        }
    }
    const board_possession::lifecycle::Observation observation = observe();
    if (target == 5)
        owner.stop(fields, observation, effects);
    else
        owner.hold(fields, observation, effects);
    // 82D31D80/DB0 assigns state only AFTER the physical action.
    fields.state_448 = target;
    return true;
}
} // namespace ground_board

// ================================================================ PhysState_OffBoard_Pushing::Enter's board drop
// TU3 82D44300..82D44364, inlined in Enter 82D442D0 (RECOVERED from the listing; neither Rust reference ports 502's Enter: the
// Skate 2 port's pushing Enter makes the same RequestDropBoard call). On the SkateboardController the state links at +76
// (ctor 82D43C50), a mtctr / bdzf switch on 448:
//   0 / 1 / 5 (stopped / held / carried): word444 = 0, LetGoOfSkateboard 82D75440, then 448 = 2;
//   4 (returning): word444 = 0, 82D755E0 (= State::hide: volumes off, linear drive off, alignment cleared, the hand drive
//                  off, retrieval reset to the board frame, angular-only), then 448 = 3;
//   2 / 3 (free / hiding) and anything above 5: nothing, word444 kept.
// `observe` returns the Observation (evaluated only when an action runs). Returns true when an action ran: the caller then
// publishes the volumes, as for ground_board.
namespace pushing_board {
template <class ObserveFn, class E>
bool enter(player_lifecycle::SkateboardControllerFields& fields, board_manager::Owner& owner, ObserveFn&& observe, E& effects) {
    const std::uint32_t state = fields.state_448;
    if (state == 2 || state == 3 || state > 5) return false;
    const board_possession::lifecycle::Observation observation = observe();
    fields.word_444 = 0;
    if (state == 4) {
        owner.state.hide(observation, effects);
        fields.state_448 = 3;
    } else {
        owner.let_go(fields, observation, effects);
        fields.state_448 = 2;
    }
    return true;
}
} // namespace pushing_board

// ================================================================ grab_scene.rs (skate-core)
// Original S3 grab-scene records and execution, separate from pending queries. Ground owns request
// readiness, validation, selection and binding.
namespace grab_scene {
struct Descriptor {
    std::uint32_t kind{};
    std::uint32_t id{};
    bool operator==(const Descriptor&) const = default;
};
// ---- record.rs
struct Geometry {
    std::uint32_t id{};
    std::vector<Vector> points;
    std::vector<Vector> approach_vectors;
    std::uint32_t word_60{};
    bool operator==(const Geometry&) const = default;
};
struct RatesData {
    std::uint32_t identity{};
    Vector vector_48{};
    Vector transform_position_48{};
};
struct PartData {
    std::uint32_t identity{};
    std::optional<RatesData> rates;
    std::array<float, 10> coefficients_0_to_36{};
};
// Actual first-part data. nullopt is native assembly with no first part; the native default
// coefficients apply only to that proven branch.
struct AssemblyData {
    std::uint32_t identity{};
    std::optional<PartData> first_part;
};
struct Record;
struct RecordInput {
    Descriptor descriptor{};
    std::shared_ptr<const Geometry> geometry;
    Frame frame{};
    Vector object_vector_128{};
    const AssemblyData* assembly{};
    std::uint32_t word_272{};
};
namespace math {
inline float dot(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline Vector sub(const Vector& a, const Vector& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3]}; }
inline Vector madd(const Vector& a, float k, const Vector& b) {
    return {std::fma(a[0], k, b[0]), std::fma(a[1], k, b[1]), std::fma(a[2], k, b[2]), std::fma(a[3], k, b[3])};
}
inline float length(const Vector& v) {
    const float d = dot(v, v);
    float r = 1.f / std::sqrt(d); // d.sqrt().recip()
    for (int i = 0; i < 2; ++i) r = std::fma(r * 0.5f, std::fma(-d, r * r, 1.f), r);
    return d == 0.f ? 0.f : d * r;
}
inline float reciprocal(float v) {
    float r = 1.f / v; // v.recip()
    for (int i = 0; i < 2; ++i) r = std::fma(r, std::fma(-r, v, 1.f), r);
    return r;
}
inline Vector point(const Frame& f, const Vector& v) { return madd(f[2], v[2], madd(f[1], v[1], madd(f[0], v[0], f[3]))); }
inline Vector direction(const Frame& f, const Vector& v) {
    return madd(f[2], v[2], madd(f[1], v[1], Vector{f[0][0] * v[0], f[0][1] * v[0], f[0][2] * v[0], f[0][3] * v[0]}));
}
// 82ADD910 -> 82ADDB48 positive-result branch, fatness zero.
inline bool sphere_segment(const Vector& center, float radius, const Vector& start, const Vector& end) {
    const Vector c = sub(center, start);
    const float rr = radius * radius;
    if (dot(c, c) < rr) return true;
    const Vector d = sub(end, start);
    const float projection = dot(c, d);
    if (!(projection > 0.f)) return false;
    const float dd = dot(d, d);
    const Vector cross{std::fma(-c[2], d[1], c[1] * d[2]), std::fma(-c[0], d[2], c[2] * d[0]), std::fma(-c[1], d[0], c[0] * d[1]), 0.f};
    const float discriminant = dd * rr - dot(cross, cross);
    const float beyond = projection - dd;
    return !(discriminant < 0.f || (beyond > 0.f && beyond * beyond > discriminant));
}
} // namespace math

// Lossless native 288-byte value. Word196 is a geometry identity, not readiness.
struct Record {
    std::array<std::uint32_t, 72> words{}; // Rust .0
    std::shared_ptr<const Geometry> geometry; // Rust .1
    Descriptor descriptor() const { return {words[47], words[48]}; }
    std::array<Vector, 2> endpoints() const { return {vector(64), vector(80)}; }
    std::optional<std::uint32_t> assembly() const {
        if (words[52] != 0) return words[52];
        return std::nullopt;
    }
    bool valid() const { return words[49] != 0; }
    const std::vector<Vector>& points() const { return geometry->points; }
    Vector vector(std::size_t offset) const {
        return {from_bits(words[offset / 4]), from_bits(words[offset / 4 + 1]), from_bits(words[offset / 4 + 2]), from_bits(words[offset / 4 + 3])};
    }
    float scalar(std::size_t offset) const { return from_bits(words[offset / 4]); }
    // to_be_bytes()[offset % 4]
    std::uint8_t byte(std::size_t offset) const {
        return static_cast<std::uint8_t>((words[offset / 4] >> (24 - 8 * (offset % 4))) & 0xffu);
    }
    void set_vector(std::size_t offset, const Vector& value) {
        for (std::size_t i = 0; i < 4; ++i) words[offset / 4 + i] = to_bits(value[i]);
    }
    // 82585DD8 / 82585F58 authored spline initialization, not a raw guest pointer.
    static Record from_geometry(const RecordInput& in) {
        using namespace math;
        const Geometry& g = *in.geometry;
        if (g.id == 0 || g.points.empty() || g.points.size() > 255 || g.approach_vectors.size() > 255)
            throw std::runtime_error("Grab geometry needs a real identity and native byte-sized point counts");
        const auto nonfinite = [](const Vector& v) {
            for (const float x : v)
                if (!std::isfinite(x)) return true;
            return false;
        };
        bool bad = false;
        for (const Vector& v : g.points) bad = bad || nonfinite(v);
        for (const Vector& v : g.approach_vectors) bad = bad || nonfinite(v);
        for (const Vector& v : in.frame) bad = bad || nonfinite(v);
        bad = bad || nonfinite(in.object_vector_128);
        if (bad) throw std::runtime_error("Nonfinite authored grab geometry/frame");
        Record r;
        r.geometry = in.geometry;
        for (std::size_t j = 0; j < 4; ++j) r.set_vector(j * 16, in.frame[j]);
        r.words[47] = in.descriptor.kind;
        r.words[48] = in.descriptor.id;
        r.words[49] = g.id;
        r.words[50] = 0x8000'0000u;
        r.words[51] = g.word_60;
        r.words[68] = in.word_272;
        const Vector start = point(in.frame, g.points.front());
        const Vector end = point(in.frame, g.points.back());
        const Vector approach = g.approach_vectors.empty() ? Vector{0.f, 1.f, 0.f, 0.f} : g.approach_vectors.front();
        r.set_vector(64, start);
        r.set_vector(80, end);
        r.set_vector(96, direction(in.frame, approach));
        r.set_vector(128, in.object_vector_128);
        r.set_vector(224, {1.f, 1.f, 1.f, 1.f});
        r.words[240 / 4] = to_bits(1.f);
        r.words[244 / 4] = to_bits(1.f);
        r.words[248 / 4] = to_bits(std::numeric_limits<float>::max());
        r.words[252 / 4] = to_bits(std::numeric_limits<float>::max());
        if (in.assembly) {
            const AssemblyData& a = *in.assembly;
            if (a.identity == 0) throw std::runtime_error("Zero assembly identity is reserved for native null");
            r.words[52] = a.identity;
            if (a.first_part) {
                const PartData& p = *a.first_part;
                if (p.identity == 0) throw std::runtime_error("Zero part identity is reserved for native null");
                r.words[53] = p.identity;
                for (std::size_t j = 0; j < 10; ++j) r.words[56 + j] = to_bits(p.coefficients_0_to_36[j]);
                if (p.rates) {
                    if (p.rates->identity == 0) throw std::runtime_error("Zero rates identity is reserved for native null");
                    r.words[54] = p.rates->identity;
                    r.words[50] |= 0x4000'0000u;
                    r.set_vector(144, p.rates->vector_48);
                    r.set_vector(160, p.rates->transform_position_48);
                }
            }
        }
        const Vector delta = sub(end, start);
        const float straight = length(delta);
        const float inv = reciprocal(straight);
        r.set_vector(112, {delta[0] * inv, delta[1] * inv, delta[2] * inv, delta[3] * inv});
        r.words[45] = to_bits(straight * 0.5f);
        float total = 0.f;
        for (std::size_t i = 0; i + 1 < g.points.size(); ++i) total += length(sub(g.points[i + 1], g.points[i]));
        r.words[44] = to_bits(total);
        return r;
    }
};

struct Query {
    Vector position{};
    // 82760508 sorts at +96, distinct from the provider position +80.
    Vector sort_position{};
    ground_sync::Bounds bounds{};
    ground_sync::BoardLimits limits{};
    std::uint32_t mode{};
    std::size_t capacity{};
    ground_query::QueryContext context{};
};
struct Line {
    Vector start{};
    Vector end{};
    float radius{};
    std::int32_t group{};
    std::uint32_t reject_flags{};
    // Batch source pools: validation 82D744F8 uses 7; interactable 8275FD00 uses 2.
    std::uint8_t source_pool_mask{};
    // Actor virtual56: NOT a collision-mesh rejection mask.
    std::uint32_t selection_flags{};
};
struct Hit {
    float fraction{};
    std::optional<std::uint32_t> assembly;
    bool operator==(const Hit&) const = default;
};

// ---- registry.rs
// Explicit authored objects and physical identities. Query meshes do not imply interactability,
// spline descriptors, or assembly identities.
struct Dmo { // 82589130: selected record 44/48, flag52 and matching assembly 40.
    std::uint8_t selection_variant{};
    std::int32_t matching_group{};
    bool record_enabled{};
};
struct LivingWorld {}; // 82C4BE80: actual dynamic-object provider, no actor matching gate.
using Provider = std::variant<Dmo, LivingWorld>;
struct Spline {
    Descriptor descriptor{};
    std::shared_ptr<const Geometry> geometry;
    std::uint32_t word_272{};
};
struct Object {
    std::uint32_t id{};
    Provider provider{};
    // Real provider exclusion: Dmo record92 / LW virtual108.
    bool disabled{};
    bool assembly_ready{};
    std::optional<AssemblyData> assembly;
    Frame frame{};
    Vector object_vector_128{};
    std::vector<Spline> splines;
    Record record(const Spline& spline) const {
        return Record::from_geometry(RecordInput{spline.descriptor, spline.geometry, frame, object_vector_128,
                                                 assembly ? &*assembly : nullptr, spline.word_272});
    }
};
struct Registry {
    std::vector<Object> objects;
    // Rust Registry::new.
    static Registry create(std::vector<Object> objects) {
        for (std::size_t index = 0; index < objects.size(); ++index) {
            const Object& object = objects[index];
            if (object.id == 0) throw std::runtime_error("Interactable object ID zero is reserved for none");
            if (const Dmo* dmo = std::get_if<Dmo>(&object.provider); dmo && dmo->selection_variant > 1)
                throw std::runtime_error("Dmo body selection is a single bit");
            for (const Spline& spline : object.splines) {
                if (!(spline.descriptor.kind == 1 || spline.descriptor.kind == 2)) throw std::runtime_error("Unknown native grab descriptor kind");
                (void)object.record(spline);
            }
            for (std::size_t prior = 0; prior < index; ++prior)
                if (objects[prior].id == object.id) throw std::runtime_error("Duplicate authored interactable object ID");
        }
        return Registry{std::move(objects)};
    }
    std::optional<std::uint32_t> eligible_object(const Hit& hit) const {
        // 82760368 rejects zero distance and missing assembly BEFORE lookup.
        if (hit.fraction == 0.f) return std::nullopt;
        if (!hit.assembly) return std::nullopt;
        const std::uint32_t assembly = *hit.assembly;
        for (const Object& object : objects)
            if (!object.disabled && object.assembly && object.assembly->identity == assembly) return object.id;
        return std::nullopt;
    }
};

// ---- qualify/math.rs: scalar forms of the original VMX steps.
namespace qualify_math {
inline float dot(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline Vector sub(const Vector& a, const Vector& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3]}; }
inline Vector flatten(Vector a) {
    a[1] = 0.f;
    return a;
}
inline Vector cross(const Vector& a, const Vector& b) {
    return {std::fma(-a[2], b[1], a[1] * b[2]), std::fma(-a[0], b[2], a[2] * b[0]), std::fma(-a[1], b[0], a[0] * b[1]),
            std::fma(-a[3], b[3], a[3] * b[3])};
}
inline float inv_sqrt(float value, std::size_t steps) {
    float r = rsqrt_estimate(value);
    for (std::size_t i = 0; i < steps; ++i) r = std::fma(r * 0.5f, std::fma(-value, r * r, 1.f), r);
    return r;
}
inline float reciprocal(float value) {
    float r = 1.f / value;
    for (int i = 0; i < 2; ++i) r = std::fma(r, std::fma(-value, r, 1.f), r);
    return r;
}
inline float length(const Vector& v) {
    const float squared = dot(v, v);
    const float result = squared * inv_sqrt(squared, 2);
    return squared == 0.f ? 0.f : result;
}
inline Vector normalize(const Vector& v) {
    const float squared = dot(v, v);
    const float r = inv_sqrt(squared, 2);
    const float len = squared == 0.f ? 0.f : squared * r;
    if (len > from_bits(0x358637bdu)) return {v[0] * r, v[1] * r, v[2] * r, v[3] * r};
    return ZERO;
}
// 8296EBB0: separate squared-length guards and ONE refinement before acos.
inline float angle(const Vector& a0, const Vector& b0) {
    const float aa = dot(a0, a0);
    const float bb = dot(b0, b0);
    if (!(aa > from_bits(0x38d1b717u) && bb > from_bits(0x38d1b717u))) return 0.f;
    const float ia = inv_sqrt(aa, 1);
    const float ib = inv_sqrt(bb, 1);
    const Vector a{a0[0] * ia, a0[1] * ia, a0[2] * ia, a0[3] * ia};
    const Vector b{b0[0] * ib, b0[1] * ib, b0[2] * ib, b0[3] * ib};
    return reference::native_acos(std::fmin(std::fmax(dot(a, b), -1.f), 1.f));
}
// 82E09D28 retains the unnormalized direction below its native LENGTH threshold.
inline Vector closest_point(const Vector& position, const std::array<Vector, 2>& segment) {
    const Vector& a = segment[0];
    const Vector& b = segment[1];
    Vector direction = sub(b, a);
    const float len = length(direction);
    if (len > from_bits(0x37800000u)) {
        const float r = reciprocal(len);
        for (auto& v : direction) v *= r;
    }
    const float along = std::fmax(std::fmin(dot(direction, sub(position, a)), len), 0.f);
    return {std::fma(direction[0], along, a[0]), std::fma(direction[1], along, a[1]), std::fma(direction[2], along, a[2]),
            std::fma(direction[3], along, a[3])};
}
inline Vector transform(const Frame& frame, const Vector& p) {
    Vector out{};
    for (std::size_t i = 0; i < 4; ++i)
        out[i] = std::fma(frame[2][i], p[2], std::fma(frame[1][i], p[1], std::fma(frame[0][i], p[0], frame[3][i])));
    return out;
}
inline Vector inverse_point(const Frame& frame, const Vector& p) {
    Vector result{};
    for (std::size_t i = 0; i < 3; ++i) {
        const float translation = std::fma(frame[i][0], -frame[3][0], std::fma(frame[i][1], -frame[3][1], frame[i][2] * -frame[3][2]));
        result[i] = std::fma(frame[i][2], p[2], std::fma(frame[i][1], p[1], std::fma(frame[i][0], p[0], translation)));
    }
    return result;
}
} // namespace qualify_math
using qualify_math::closest_point;

// ---- qualify/polyline.rs: original 82D2CFE8 nearest distance and 82D2D2B0 arc-length evaluation.
namespace polyline {
inline Frame frame(const Record& r) { return {r.vector(0), r.vector(16), r.vector(32), r.vector(48)}; }
inline std::size_t index(const Record& r, std::size_t i) {
    const std::size_t count = r.points().size();
    const bool reverse = (r.byte(200) & 0x20u) != 0;
    return reverse ? count - 1 - i : i;
}
inline float nearest_distance(const Record& r, const Vector& world) {
    using namespace qualify_math;
    const std::size_t count = r.points().size();
    if (count <= 1) return 0.f;
    const Vector local = inverse_point(frame(r), world);
    Vector a = r.points()[index(r, 0)];
    float accumulated = 0.f;
    float best = std::numeric_limits<float>::max();
    float distance = 0.f;
    for (std::size_t i = 1; i < count; ++i) {
        const Vector b = r.points()[index(r, i)];
        const Vector nearest = closest_point(local, {a, b});
        const Vector error = sub(local, nearest);
        const float squared = dot(error, error);
        if (best > squared) {
            best = squared;
            const Vector partial = sub(nearest, a);
            // 82D2D204 zero mask applies AFTER adding the accumulated distance.
            distance = dot(partial, partial) == 0.f ? 0.f : accumulated + length(partial);
        }
        const Vector segment = sub(b, a);
        // 82D2D260 has the same post-add zero selection.
        accumulated = dot(segment, segment) == 0.f ? 0.f : accumulated + length(segment);
        a = b;
    }
    return distance;
}
inline Vector at_distance(const Record& r, float distance) {
    using namespace qualify_math;
    const auto endpoints = r.endpoints();
    const std::size_t count = r.points().size();
    if (count <= 1 || 0.f >= distance) return endpoints[0];
    Vector a = r.points()[index(r, 0)];
    float accumulated = 0.f;
    for (std::size_t i = 1; i < count; ++i) {
        const Vector b = r.points()[index(r, i)];
        const Vector direction = sub(b, a);
        const float len = length(direction);
        accumulated += len;
        if (accumulated > distance) {
            if (0.f >= len) return transform(frame(r), b);
            const float remaining = reciprocal(len) * (accumulated - distance);
            Vector local{};
            for (std::size_t k = 0; k < 4; ++k) local[k] = b[k] - direction[k] * remaining;
            return transform(frame(r), local);
        }
        a = b;
    }
    return endpoints[1];
}
} // namespace polyline

// ---- qualify.rs: S3 CanGrabSpline 82E08DB8/82E08EE8 and the actual polyline callees.
inline bool qualify(const Record& record, const Vector& position, const ground_sync::Bounds& bounds, const ground_sync::BoardLimits& limits) {
    using namespace qualify_math;
    const float length_ = record.scalar(176);
    float margin = limits.margin;
    if (margin > length_ * 0.5f) margin = length_ * 0.5f;
    const float distance = std::fmin(std::fmax(polyline::nearest_distance(record, position), margin), length_ - margin);
    const Vector point = polyline::at_distance(record, distance);
    const auto endpoints = record.endpoints();
    const Vector direction = sub(endpoints[0], endpoints[1]);
    const Vector forward = bounds.frame[2];
    const float facing = std::fabs(dot(normalize(flatten(forward)), normalize(flatten(direction))));
    const Vector side = normalize(cross({0.f, 1.f, 0.f, 0.f}, direction));
    const Vector approach = record.vector(96);
    const float approach_side = dot(side, approach);
    // 82E0915C/16C scalar skip branches, followed by the ordered angular test.
    if (std::fabs(approach_side) <= 0.1f || dot(forward, side) * approach_side >= 0.f || !(facing < 0.8f)) return false;
    const Vector reach = flatten(sub(point, position));
    if (!(dot(reach, reach) > 0.f)) return false;
    const Vector negated{-approach[0], -approach[1], -approach[2], -approach[3]};
    if (!(limits.angle_a > angle(reach, negated))) return false;
    // 82E09228..2A0 chooses a real neighbouring point along the full polyline.
    float step = length_ * 0.5f;
    if (step > from_bits(0x3c23d70au)) step = from_bits(0x3c23d70au);
    const float next_distance = distance + step > length_ ? distance - step : distance + step;
    const Vector tangent = sub(polyline::at_distance(record, next_distance), point);
    const Vector horizontal = flatten(tangent);
    if (!(dot(horizontal, horizontal) > from_bits(0x37800000u))) return false;
    const float turns = angle(tangent, horizontal) * from_bits(0x3e22f983u);
    const float fraction = turns - std::floor(turns);
    float slope = std::fabs((fraction - (fraction > 0.5f ? 1.f : 0.f)) * from_bits(0x40c90fdbu));
    if (slope > from_bits(0x3fc90fdbu)) slope = from_bits(0x40490fdbu) - slope;
    if (!(limits.angle_b > slope)) return false;
    // 82E093E8 rigid inverse followed by inclusive bounds on all XYZ axes.
    const Vector local = inverse_point(bounds.frame, point);
    for (std::size_t i = 0; i < 3; ++i)
        if (!(local[i] >= -bounds.extents[i] && local[i] <= bounds.extents[i])) return false;
    return true;
}

// ---- qualify/selection.rs: original S3 82D4D150 / 82E09D28.
namespace selection {
inline float dot(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline Vector sub(const Vector& a, const Vector& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3]}; }
inline Vector scale(const Vector& a, float s) { return {a[0] * s, a[1] * s, a[2] * s, a[3] * s}; }
inline float inverse_length(float squared) {
    float r = rsqrt_estimate(squared);
    for (int i = 0; i < 2; ++i) r = std::fma(r * 0.5f, std::fma(-squared, r * r, 1.f), r);
    return r;
}
inline Vector horizontal(Vector v) {
    v[1] = 0.f;
    const float squared = dot(v, v);
    const float r = inverse_length(squared);
    const float length = squared == 0.f ? 0.f : squared * r;
    // 82F826F8 initializes 830BD350 from 82181A88, a LENGTH threshold.
    return length > from_bits(0x358637bdu) ? scale(v, r) : ZERO;
}
} // namespace selection
// Select the nearest record FIRST, then return that record's eligibility. An ineligible nearer
// record suppresses a farther eligible record.
inline std::optional<Record> best_spline(const std::vector<Record>& records, const Vector& position) {
    using namespace selection;
    float distance = from_bits(0x47c34ff3u); // 822F8FF0
    std::optional<Record> best;
    for (const Record& record : records) {
        const auto endpoints = record.endpoints();
        const Vector delta = sub(closest_point(position, endpoints), position);
        const Vector direction = horizontal(sub(endpoints[0], endpoints[1]));
        const Vector approach = horizontal(delta);
        const bool eligible = delta[1] > from_bits(0xbf19999au) && delta[1] < from_bits(0x3f19999au) &&
                              std::fabs(dot(direction, approach)) < from_bits(0x3f4ccccdu);
        const float candidate_distance = dot(delta, delta);
        // 82D4D39C is bge: unordered does not take the skip branch.
        if (!(candidate_distance >= distance)) {
            distance = candidate_distance;
            if (eligible)
                best = record;
            else
                best.reset();
        }
    }
    return best;
}

// ---- query.rs: 82760508 mode 4, actual provider enumeration, cap 32 BEFORE the distance sort.
inline std::vector<Record> query(const Registry& registry, const Query& q) {
    using namespace math;
    if (q.mode != 4) throw std::runtime_error("This offboard provider implements native bounded mode4 only");
    if (q.capacity > 32) throw std::runtime_error("Native grab query buffer capacity is32");
    {
        bool bad = false;
        for (const float v : q.position) bad = bad || !std::isfinite(v);
        for (const float v : q.sort_position) bad = bad || !std::isfinite(v);
        for (const float v : q.bounds.extents) bad = bad || !std::isfinite(v);
        for (const Vector& c : q.bounds.frame)
            for (const float v : c) bad = bad || !std::isfinite(v);
        if (bad) throw std::runtime_error("Nonfinite grab query");
    }
    const float radius = length(q.bounds.extents);
    const Vector center = q.bounds.frame[3];
    std::vector<Record> out;
    for (const Object& object : registry.objects) {
        if (object.disabled || !object.assembly_ready || !object.assembly) continue;
        if (const Dmo* dmo = std::get_if<Dmo>(&object.provider)) {
            if (!dmo->record_enabled || static_cast<std::uint32_t>(dmo->selection_variant) != ((q.context.selection_flags_2948 >> 1) & 1u) ||
                !(q.context.matching_id_2952 == -1 || dmo->matching_group == -1 || dmo->matching_group == q.context.matching_id_2952))
                continue;
        } else {
            const Vector d = sub(object.frame[3], center);
            const float limit = radius + 15.f;
            if (dot(d, d) >= limit * limit) continue;
        }
        for (const Spline& spline : object.splines) {
            if (spline.descriptor.kind != 2 || spline.geometry->points.size() < 2 || spline.geometry->approach_vectors.empty()) continue;
            bool intersects = false;
            const auto& points = spline.geometry->points;
            for (std::size_t i = 0; i + 1 < points.size() && !intersects; ++i) {
                const Vector delta = sub(points[i + 1], points[i]);
                intersects = dot(delta, delta) > from_bits(0x3727c5acu) &&
                             sphere_segment(center, radius, point(object.frame, points[i]), point(object.frame, points[i + 1]));
            }
            if (!intersects || out.size() == 32) continue;
            Record record = object.record(spline);
            if (qualify(record, q.position, q.bounds, q.limits)) out.push_back(std::move(record));
        }
    }
    // 82761C58 stores the squared closest-segment distance at 184. Since count <= 32, 82762178
    // always dispatches stable insertion sort 827629D8 (strict shifts).
    for (Record& r : out) {
        const Vector delta = sub(q.sort_position, closest_point(q.sort_position, r.endpoints()));
        r.words[46] = to_bits(dot(delta, delta));
    }
    for (std::size_t i = 1; i < out.size(); ++i) {
        std::size_t j = i;
        while (j > 0 && out[j].scalar(184) < out[j - 1].scalar(184)) {
            std::swap(out[j], out[j - 1]);
            --j;
        }
    }
    if (out.size() > q.capacity) out.resize(q.capacity);
    return out;
}
} // namespace grab_scene

// ================================================================ skate-game physics/offboard/grab_scene.rs
// Stateless offboard grab-scene execution over explicitly authored objects. Ground owns
// pending/completion, validation and selection; this owns no ticks.
namespace grab_scene_game {
// Explicit collision mesh -> physical assembly relation, not identity guessing.
struct MeshAssembly {
    std::uint32_t mesh{};
    std::uint32_t assembly{};
};
struct Registry {
    grab_scene::Registry objects;
    std::vector<MeshAssembly> mesh_assemblies;
    // Rust Registry::new(world, objects, mesh_assemblies). world_meshes = the world's query-metadata
    // mesh geometry ids (metadata.meshes[].geometry).
    static Registry create(std::span<const std::uint32_t> world_meshes, std::vector<grab_scene::Object> objects,
                           std::vector<MeshAssembly> mesh_assemblies) {
        grab_scene::Registry native = grab_scene::Registry::create(std::move(objects));
        for (std::size_t index = 0; index < mesh_assemblies.size(); ++index) {
            const MeshAssembly& binding = mesh_assemblies[index];
            if (binding.assembly == 0 || std::find(world_meshes.begin(), world_meshes.end(), binding.mesh) == world_meshes.end())
                throw std::runtime_error("Grab collision binding must name an existing mesh and nonzero physical assembly");
            for (std::size_t prior = 0; prior < index; ++prior)
                if (mesh_assemblies[prior].mesh == binding.mesh) throw std::runtime_error("One canonical collision mesh cannot name two assemblies");
        }
        return Registry{std::move(native), std::move(mesh_assemblies)};
    }
    std::optional<std::uint32_t> assembly(std::uint32_t mesh) const {
        for (const MeshAssembly& b : mesh_assemblies)
            if (b.mesh == mesh) return b.assembly;
        return std::nullopt;
    }
};
// What World::grab_line_sweep returns: the nearest swept-triangle hit of collision.rs lines 29..100
// (fraction already clamped to [0, 1] as `lower`/`fraction` there; strictly nearer hits replace
// earlier ones in pool order Ground(1) / Island(2) / Conditional(4, only when island_flags == 3),
// mesh candidate order, triangle candidate order; meshes filtered by pool, rejection_flags &
// line.reject_flags, and the -1-wildcard matching group) and that hit mesh's geometry id.
struct SweepHit {
    float fraction{};
    std::uint32_t mesh{};
};
// World: a type with `std::optional<SweepHit> grab_line_sweep(const grab_scene::Line& line,
// const Vector& delta) const` (delta = end - start, all four lanes), errors thrown.
template <class World>
struct Scene {
    const World& world;
    const Registry& registry;
    std::vector<grab_scene::Record> query(const grab_scene::Query& q) const { return grab_scene::query(registry.objects, q); }
    // 8275F8D8 dispatches ONLY descriptor kinds 1/2. Resolve the actual authored spline geometry and
    // CURRENT physical transform, not an old query result.
    std::optional<grab_scene::Record> resolve(const grab_scene::Descriptor& descriptor) const {
        if (!(descriptor.kind == 1 || descriptor.kind == 2)) return std::nullopt;
        for (const grab_scene::Object& object : registry.objects.objects)
            for (const grab_scene::Spline& spline : object.splines)
                if (spline.descriptor == descriptor) return object.record(spline);
        return std::nullopt;
    }
    std::optional<grab_scene::Hit> line(const grab_scene::Line& l) const;
    std::optional<std::uint32_t> eligible_object(const grab_scene::Hit& hit) const { return registry.objects.eligible_object(hit); }
};
// ---- grab_scene/collision.rs: actual static scene swept triangles. Assembly identity comes
// exclusively from registered physical associations, never the mesh/triangle numeric id.
namespace collision {
template <class World>
std::optional<grab_scene::Hit> line(const Scene<World>& scene, const grab_scene::Line& line) {
    bool bad = line.radius < 0.f || !std::isfinite(line.radius);
    for (const float v : line.start) bad = bad || !std::isfinite(v);
    for (const float v : line.end) bad = bad || !std::isfinite(v);
    if (bad) throw std::runtime_error("Invalid grab validation swept line");
    Vector delta{};
    for (std::size_t i = 0; i < 4; ++i) delta[i] = line.end[i] - line.start[i];
    bool any = false;
    for (std::size_t i = 0; i < 3; ++i) any = any || std::fabs(delta[i]) > from_bits(0x37800000u);
    if (!any) return std::nullopt;
    const std::optional<SweepHit> hit = scene.world.grab_line_sweep(line, delta);
    if (!hit) return std::nullopt;
    return grab_scene::Hit{hit->fraction, scene.registry.assembly(hit->mesh)};
}
} // namespace collision
template <class World>
std::optional<grab_scene::Hit> Scene<World>::line(const grab_scene::Line& l) const {
    return collision::line(*this, l);
}
} // namespace grab_scene_game

// ================================================================ skate-game physics/biped_ground/grab_runtime.rs
// PlayerGrabSpline 82D73FC0/74270/740F8/749D0, distinct from possession. Scene execution is
// concrete; retained results become visible only at Sync. (Rust fields are private; public here.)
namespace grab_runtime {
using grab_scene::Record;
// None for a record means clear its publication bit, retaining the previous payload. The nested
// object optional distinguishes no completion from a completed no-object.
struct Publication {
    std::array<std::optional<Record>, 2> records;
    std::optional<std::optional<std::uint32_t>> object;
};

// 82D74740, raw 747B8/747F4/7481C..74874. S2 has an extra outer hit-index increment at 82DCC0FC;
// S3 does not. Do not group hits into chunks of three.
inline void validate(std::vector<Record>& records, const std::vector<std::optional<grab_scene::Hit>>& hits) {
    std::size_t record_index = 0;
    std::size_t hit_index = 0;
    while (record_index < records.size()) {
        const std::optional<std::uint32_t> assembly = records[record_index].assembly();
        bool obstructed = false;
        for (int k = 0; k < 3; ++k) {
            const std::optional<grab_scene::Hit>& hit = hits.at(hit_index);
            if (hit) obstructed = !hit->assembly || (assembly && hit->assembly != assembly);
            ++hit_index;
            if (obstructed) break;
        }
        if (obstructed) {
            // Vec::swap_remove
            records[record_index] = records.back();
            records.pop_back();
        } else {
            ++record_index;
        }
    }
}
// selection.rs: Ground mode 0 consumer of the original core 82D4D150 implementation.
namespace selection {
inline std::optional<Record> best(const std::vector<Record>& records, const Vector& position) {
    return grab_scene::best_spline(records, position);
}
} // namespace selection

struct Owner {
    std::vector<grab_scene::Query> queries;
    std::optional<std::vector<Record>> query_result;
    std::vector<Record> pending;
    std::vector<Record> validated;
    std::optional<std::vector<std::optional<grab_scene::Hit>>> validation;
    std::array<std::optional<grab_scene::Descriptor>, 2> requests{};
    std::array<std::optional<Record>, 2> data{};
    std::array<bool, 2> data_ready{};
    std::optional<std::array<grab_scene::Line, 5>> interactable_request;
    std::optional<std::optional<std::uint32_t>> interactable_result;
    bool interactable_latched{};
    std::uint8_t flags_12836{};
    Vector query_position{};
    Vector validation_position{};

    void query(const grab_scene::Query& q) {
        query_position = q.position;
        query_result.reset(); // 8275FA78 clears ready before enqueue
        queries.push_back(q);
    }
    void request_primary(const grab_scene::Descriptor& descriptor) {
        requests[0] = descriptor;
        data[0].reset();
        data_ready[0] = false;
    }
    // 8275FD00 captures five actual forward lines; query execution is deferred.
    void request_interactable(const Frame& frame, const ground_query::QueryContext& context) {
        std::array<grab_scene::Line, 5> lines{};
        for (std::size_t i = 0; i < 5; ++i) {
            Vector start = frame[3];
            start[1] += static_cast<float>(i) * from_bits(0x3eb851ebu);
            Vector end{};
            for (std::size_t axis = 0; axis < 4; ++axis) end[axis] = std::fma(frame[2][axis], 2.f, start[axis]);
            lines[i] = grab_scene::Line{start, end, 0.2f, context.matching_id_2952, 0u, 2u, context.selection_flags_2948};
        }
        // The native manager keeps only its first outstanding interactable batch.
        if (!interactable_request) interactable_request = lines;
        interactable_result.reset();
    }
    // 82760060: bounded queries, requested data, then interactable results.
    template <class World>
    void execute_queries(const grab_scene_game::Scene<World>& scene) {
        for (const grab_scene::Query& q : queries) query_result = scene.query(q);
        queries.clear();
        for (std::size_t i = 0; i < 2; ++i) {
            if (requests[i]) {
                const grab_scene::Descriptor descriptor = *requests[i];
                requests[i].reset();
                data[i] = scene.resolve(descriptor);
                data_ready[i] = true;
            }
        }
        if (interactable_request) {
            const std::array<grab_scene::Line, 5> lines = *interactable_request;
            interactable_request.reset();
            float nearest = std::numeric_limits<float>::max();
            std::optional<std::uint32_t> object;
            for (const grab_scene::Line& l : lines) {
                if (const std::optional<grab_scene::Hit> hit = scene.line(l)) {
                    if (hit->fraction != 0.f && hit->fraction < nearest && hit->assembly) {
                        if (const std::optional<std::uint32_t> id = scene.eligible_object(*hit)) {
                            nearest = hit->fraction;
                            object = id;
                        }
                    }
                }
            }
            interactable_result = object;
        }
    }
    // 82D74270: old validation is consumed BEFORE new query results spawn lines.
    template <class World>
    void sync(const grab_scene_game::Scene<World>& scene, const ground_query::QueryContext& context) {
        flags_12836 = static_cast<std::uint8_t>(flags_12836 & ~0x40u);
        if (validation) {
            const std::vector<std::optional<grab_scene::Hit>> hits = std::move(*validation);
            validation.reset();
            if ((flags_12836 & 0x80u) != 0) {
                validate(pending, hits);
                // 82D74888 refreshes geometry by descriptor from the newest results.
                if (query_result) {
                    for (Record& old : pending) {
                        for (const Record& r : *query_result) {
                            if (r.descriptor().kind == old.descriptor().kind && r.descriptor().id == old.descriptor().id) {
                                old = r;
                                break;
                            }
                        }
                    }
                }
            }
            validated = pending;
            flags_12836 = static_cast<std::uint8_t>(((flags_12836 >> 1) & 0x40u) | (flags_12836 & 0x3fu));
            validation_position = ZERO;
        }
        if (query_result) {
            std::vector<Record> results = std::move(*query_result);
            query_result.reset();
            if (results.size() > 5) results.resize(5);
            pending = std::move(results);
            validation_position = query_position;
            query_position = ZERO;
            flags_12836 = static_cast<std::uint8_t>(flags_12836 | 0x80u);
            std::vector<std::optional<grab_scene::Hit>> hits;
            hits.reserve(pending.size() * 3);
            for (const Record& record : pending) {
                Vector end = grab_scene::closest_point(validation_position, record.endpoints());
                Vector start = validation_position;
                float height = start[1] - from_bits(0x3ecccccdu);
                for (int k = 0; k < 3; ++k) {
                    start[1] = height;
                    end[1] = height;
                    hits.push_back(scene.line(grab_scene::Line{start, end, 0.2f, context.matching_id_2952, 0u, 7u, context.selection_flags_2948}));
                    height += from_bits(0x3ecccccdu);
                }
            }
            // Even an empty real query creates a completed empty batch.
            validation = std::move(hits);
        }
    }
    std::optional<Record> best(const Vector& position) const { return selection::best(validated, position); }
    // 82D749D0 cancels spline queries/validation and clears only native readiness. Scene lines
    // have already completed; dropping them does not publish results.
    void invalidate() {
        queries.clear();
        query_result.reset();
        validation.reset();
        data_ready = {false, false};
        flags_12836 = static_cast<std::uint8_t>(flags_12836 & 0x3fu);
    }
    // GroundEnter 82D30B64 additionally clears interactable publication readiness.
    void enter_reset() {
        invalidate();
        interactable_result.reset();
    }
    // 82D740F8 consumes completion, not retained candidate existence.
    Publication publish() {
        Publication p;
        for (std::size_t i = 0; i < 2; ++i) {
            std::optional<Record> record;
            if (data_ready[i] && data[i] && data[i]->valid()) record = data[i];
            data_ready[i] = false;
            p.records[i] = std::move(record);
        }
        p.object = interactable_result;
        interactable_result.reset();
        if (p.object) interactable_latched = p.object->has_value();
        return p;
    }
};
} // namespace grab_runtime

// ================================================================ skate-game physics/biped_ground/grab.rs
// Concrete Ground grab decision 82D324B0. Query readiness belongs to ONE owner.
namespace grab {
struct Input {
    Frame frame{};              // processed effective_anim_transform_192
    Vector position{};          // processed vectors_544_560_592_608[2]
    Vector bone{};              // compose_affine(animation_to_world, record.pose[23])[3]
    std::uint32_t flags_2476{};
    std::uint32_t flags_2480{};
    std::uint32_t flags_2484{};
    float elapsed{};            // processed state_timer_2664
    float timer_2852{};         // processed secondary_ground_timer_2852
    ground_query::QueryContext context{}; // actor_query_2948 / (i32) actor_query_2952
};
inline ground_sync::BoardLimits limits(float margin, float a, float b) {
    const float radians = from_bits(0x3c8efa35u);
    return ground_sync::BoardLimits{margin, a * radians, b * radians};
}
inline void sync(ground_entry::State& state, grab_runtime::Owner& owner, const ground_sync::BoardSettings& settings, const Input& p, bool debug = false) {
    if ((p.flags_2484 & 0x20000000u) != 0 || (p.flags_2480 & 0x40000u) != 0 || p.timer_2852 > 0.f) return;
    if ((p.flags_2476 & 0x400000u) == 0) {
        owner.invalidate();
        return;
    }
    if (state.flags_144_to_150[4]) {
        if (!(p.elapsed <= 0.5f)) state.flags_144_to_150[4] = false;
        return;
    }
    const ground_sync::Bounds bounds = ground_sync::board_bounds(p.frame, settings.offset_32, settings.extent_16);
    if ((owner.flags_12836 & 0x40u) != 0) {
        if (const std::optional<grab_scene::Record> candidate = owner.best(p.position)) {
            Vector extent{};
            for (std::size_t i = 0; i < 4; ++i) extent[i] = settings.extent_0[i] * from_bits(0x3f733333u);
            const ground_sync::Bounds inner = ground_sync::board_bounds(p.frame, settings.offset_32, extent);
            state.flags_144_to_150[0] = grab_scene::qualify(*candidate, p.bone, inner, limits(settings.margin_444, settings.angle_452, settings.angle_436));
            if (debug) { // HOST diagnostic (SKATE3_PUSH_TRACE): the qualification inputs
                const auto e = candidate->endpoints();
                const auto a = candidate->vector(96);
                const auto local = grab_scene::qualify_math::inverse_point(inner.frame, grab_scene::closest_point(p.bone, e));
                std::printf("GRAB_QUALIFY %d | ends %.3f,%.3f,%.3f -> %.3f,%.3f,%.3f approach %.3f,%.3f,%.3f | bone %.3f,%.3f,%.3f | box at %.3f,%.3f,%.3f fwd %.3f,%.3f,%.3f ext %.3f,%.3f,%.3f | local %.3f,%.3f,%.3f | limits %.3f %.3f %.3f\n",
                            int(state.flags_144_to_150[0]), e[0][0], e[0][1], e[0][2], e[1][0], e[1][1], e[1][2], a[0], a[1], a[2], p.bone[0], p.bone[1], p.bone[2],
                            inner.frame[3][0], inner.frame[3][1], inner.frame[3][2], inner.frame[2][0], inner.frame[2][1], inner.frame[2][2], inner.extents[0], inner.extents[1],
                            inner.extents[2], local[0], local[1], local[2], settings.margin_444, settings.angle_452, settings.angle_436);
            }
            if (state.flags_144_to_150[0]) {
                const grab_scene::Descriptor key = candidate->descriptor();
                state.counter_152 = key.kind;
                state.counter_156 = key.id;
            }
        }
    }
    // Query always submits, even when the previous result was rejected.
    owner.query(grab_scene::Query{p.position, p.position, bounds, limits(settings.margin_444, settings.angle_456, settings.angle_440), 4u, 5u,
                                  p.context});
    if (state.flags_144_to_150[0]) {
        // 82585DD8 descriptor initialization followed by 827602E0 actual data request.
        owner.request_primary(grab_scene::Descriptor{state.counter_152, state.counter_156});
    } else {
        owner.request_interactable(p.frame, p.context);
    }
}
} // namespace grab

} // namespace skate3::viewer::reference::offboard
