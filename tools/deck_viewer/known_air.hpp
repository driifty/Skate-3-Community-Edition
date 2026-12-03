#pragma once
// TU3 PhysState_KnownAir (201) for the deck viewer, ported from the Rust
// reference (read only):
//   skate-core air/known/data.rs        KnownAirState / Frame / settings
//   skate-core air/known/trajectory.rs  InitTrajectoryInfo 82D35508,
//                                       UpdateTrajectoryFollow 82D36460
//   skate-core air/known/body.rs        CalculateBodyFlipSpeed 82D35F40,
//                                       CalculateBodySpinSpeed 82D360B0
//   skate-core air/known/lifecycle.rs   Enter 82D352D0, Exit 82D35920
//   skate-core air/known/update.rs      Update 82D35C58
//   skate-core air/known/output.rs      FillPhysOut 82D36880 (Air 184 / 437 / 32 / 144)
//   skate-game physics/known_air/{settings,math,runtime}.rs: the stock reads,
//                                       the Xenon math adapters (dot3,
//                                       normalize, signed angle 8286CD88,
//                                       wrap 8258DB98) and the selector reads.
// Update returns its Reckoning::UpdateAirStates call (landing normal, alignment
// weight 1 / frames, body spin speed, body flip speed) and any BeginBodyFlip
// 82D8EAB0 request; the deck viewer's graph skater performs that reckoning call
// (air_reckoning.hpp) with ResetBodyFlip 82D8E9E0 / BeginBodyFlip on its own
// Reckoning state (graph_skater.cpp). The deck viewer's main.cpp runs the
// COM-following skeleton (82BDE7B8), Exit's RestoreVelocity 82D35998, the apex
// latch (82D36590), the foot plants (plants.hpp) and the grind air assist
// (GrindAirAdjust start / activation / reset and the targeting-grind foot
// collision disable, grind_air_adjust.hpp). Not run: the air collision update,
// head tracking, the skateboard-error flag. Replay test: known_air_tests.cpp
// (CTest known_air_vs_rust) against the Rust functions.
#include "air_trajectory.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>

namespace skate3::viewer::reference::known_air {

// ---- data.rs ----
struct Settings {
    PointGraph<8> max_heading_adjust_vs_up_y_160, landing_speed_scalar_vs_ground_normal_y_240,
        flip_start_collision_time_vs_normal_y; // Hash_AA79C93673533C5B
    float trajectory_error_blend_away_time_384{}, min_target_heading_velocity_420{}, min_auto_body_speed_424{},
        max_spin_speed_428{}, frames_for_grind_air_assist_436{}, body_flip_min_grab_time_fraction_456{};
    float flip_scalar{}; // physics_reckoning FlipScalar
    // ==== Realistic Mod ==== HOST: false = no automatic heading spin to the landing heading (the body turns only as the stick
    // spins it: Air Auto-Align off). true = TU3.
    bool host_auto_heading{true};
    // skate-game physics/known_air/settings.rs load.
    static Settings load(const anim::StockCollections& d) {
        const char* c = "physics_airstates";
        Settings s;
        s.max_heading_adjust_vs_up_y_160 = graph20(d, c, "MaxHeadingAdjustVsUpY");
        s.landing_speed_scalar_vs_ground_normal_y_240 = graph20(d, c, "LandingSpeedScalarVsGroundNormalY");
        s.flip_start_collision_time_vs_normal_y = graph20(d, c, "Hash_AA79C93673533C5B");
        s.trajectory_error_blend_away_time_384 = d.real(c, "default", "TrajErrorBlendAwayTime");
        s.min_target_heading_velocity_420 = d.real(c, "default", "MinTargetHeadingVel");
        s.min_auto_body_speed_424 = d.real(c, "default", "MinAutoBodySpeed");
        s.max_spin_speed_428 = d.real(c, "default", "MaxSpinSpeed");
        s.frames_for_grind_air_assist_436 = d.real(c, "default", "FramesForGrindAirAssist");
        s.body_flip_min_grab_time_fraction_456 = d.real(c, "default", "BodyFlipMinGrabTimeFraction");
        s.flip_scalar = d.real("physics_reckoning", "default", "FlipScalar");
        return s;
    }
};
struct ModeSettings {
    bool upside_down_falling_wipeout_enabled_2{}, perfect_body_flips_28{};
    float body_spin_speed_limit_56{};
    static ModeSettings load(const anim::StockCollections& d, const char* mode) {
        return {d.boolean("physics_mode", mode, "Hash_2B913C786BEFF4CD"), d.boolean("physics_mode", mode, "PerfectBodyFlips"),
                d.real("physics_mode", mode, "MaxAutoBodySpinSpeed")};
    }
};
struct State {
    V4 landing_normal_64{0.f, 1.f, 0.f, 0.f}, landing_heading_80{}, trajectory_apex_96{}, collision_position_112{},
        selector_vector_128{}, trajectory_follow_offset_144{}, target_com_position_160{};
    float collision_normal_speed_176{}, time_in_state_180{}, start_y_184{}, max_y_188{}, com_max_y_192{},
        collision_time_196{}, time_to_apex_200{}, body_flip_target_speed_204{};
    bool reached_apex_208{}, landing_heading_valid_209{}, start_flipped_210{}, body_flipping_211{},
        grind_air_adjust_activated_212{}, targeting_grind_213{};
    std::int32_t trajectory_index_216{};
};
// The ProcessedPhysIn fields the ported routines read (skate-game known_air.rs frame()).
struct Frame {
    V4 start_flip_reference_96{};       // BoardToolkit deck[2]
    V4 velocity_400{};                  // Processed400
    float start_height_484{};           // Processed480 lane 1
    V4 skater_up_544{};                 // Processed544 (Reckoning96)
    std::uint32_t flags_2468{}, flags_2472{}, flags_2484{}, flags_2488{};
    float delta_time_2604{};
    float body_spin_input_2640{};       // Processed2640 (-BodySpin attribute)
    V4 selector_landing_normal_2656{};  // the selection's landing normal (2656)
};
struct ReckoningFields {
    V4 landing_normal_1152{};  // Reckoning up
    V4 heading_axis_1200{};    // ReckoningFrames heading
    float body_spin_angle_1568{}, body_spin_speed_1572{};
};
// The winning selection the routines read through the selector (runtime.rs).
struct SelectionView {
    trajectory::Trajectory prediction{};       // result trajectory (selector+1680+144)
    float contact_time{};                      // result +48
    std::int32_t contact_frame{};              // result +128
    V4 contact_position{}, landing_normal{};   // contact position, 2656
    trajectory::Trajectory com_trajectory{};   // selector 2704
    V4 board_position_2848{};
    bool just_changed{}, targeting_grind{};
    static SelectionView of(const trajectory::TrajectorySelector& s) {
        if (!s.selection() || !s.batch()) throw std::runtime_error("KnownAir requires a completed selected trajectory");
        const auto& sel = *s.selection();
        return {sel.prediction.request.trajectory, sel.prediction.result.contact_time, sel.prediction.result.contact_frame,
                sel.prediction.result.contact_position, sel.landing_normal, sel.com_trajectory, s.batch()->board_position,
                s.just_changed(), s.grind_locked_to_middle()};
    }
};

// ---- skate-game physics/known_air/math.rs (the reference adapters) ----
namespace math {
inline float dot(const V4& a, const V4& b) { return (a[0] * b[0] + a[1] * b[1]) + a[2] * b[2]; }
inline V4 sub4(const V4& a, const V4& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3]}; }
inline V4 add4(const V4& a, const V4& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2], a[3] + b[3]}; }
inline V4 scale4(const V4& a, float s) { return {a[0] * s, a[1] * s, a[2] * s, a[3] * s}; }
inline V4 divide_vector_by_scalar(const V4& v, float s) {
    float r = 1.f / s;
    for (int i = 0; i < 2; ++i) r = std::fma(std::fma(-s, r, 1.f), r, r);
    return scale4(v, r);
}
inline std::pair<V4, float> normalized(const V4& v) {
    const float s = dot(v, v);
    float r = 1.f / std::sqrt(s);
    for (int i = 0; i < 2; ++i) r = std::fma(r * 0.5f, std::fma(-s, r * r, 1.f), r);
    const float l = s == 0.f ? 0.f : s * r;
    return {l > bits(0x358637BDu) ? scale4(v, r) : V4{}, l};
}
// Rust `as i32`: truncation, saturating, NaN -> 0.
inline std::int32_t as_i32(float v) {
    if (std::isnan(v)) return 0;
    if (v >= 2147483648.f) return std::numeric_limits<std::int32_t>::max();
    if (v <= -2147483648.f) return std::numeric_limits<std::int32_t>::min();
    return static_cast<std::int32_t>(v);
}
// 8286CD88 through the reference's collision_response.rs signed_angle.
inline float signed_angle_about_axis(const V4& a, const V4& b, const V4& axis) {
    if (!(dot(a, a) * dot(b, b) > bits(0x37800000u))) return 0.f;
    const V4 pa = sub4(a, scale4(axis, dot(axis, a)));
    const V4 pb = sub4(b, scale4(axis, dot(axis, b)));
    return signed_angle({pa[0], pa[1], pa[2], 0.f}, {pb[0], pb[1], pb[2], 0.f}, {axis[0], axis[1], axis[2], 0.f});
}
inline float wrap_angle_8258db98(float a) {
    const float pi = bits(0x40490FDBu), tau = bits(0x40C90FDBu);
    if (a < -pi || !(a < pi)) {
        const std::int32_t n = as_i32(a * bits(0x3E22F983u));
        a = std::fma(-static_cast<float>(n), tau, a);
        if (!(a < pi)) a -= tau;
        else if (a < -pi) a += tau;
    }
    return a;
}
} // namespace math

namespace detail {
inline float select(float test, float nonnegative, float negative) { return test >= 0.f ? nonnegative : negative; }
// Diagnostic (clean-landing parity): env SKATE3_SELECTOR_TRACE=1 also prints KNOWN_ALIGN lines.
inline bool alignment_trace() {
    static const bool on = [] {
#if defined(_MSC_VER)
        char* value = nullptr; std::size_t size = 0;
        const bool set = _dupenv_s(&value, &size, "SKATE3_SELECTOR_TRACE") == 0 && value != nullptr;
        std::free(value); return set;
#else
        return std::getenv("SKATE3_SELECTOR_TRACE") != nullptr;
#endif
    }();
    return on;
}
inline float native_clamp(float value, float lower, float upper) {
    value = select(lower - value, lower, value);
    return select(upper - value, value, upper);
}
inline V4 flip_sign_bits(const V4& v) {
    V4 out{};
    for (std::size_t i = 0; i < 4; ++i) out[i] = std::bit_cast<float>(std::bit_cast<std::uint32_t>(v[i]) ^ 0x8000'0000u);
    return out;
}
inline V4 trajectory_position(const trajectory::Trajectory& t, float time) {
    const float squared = time * time;
    V4 out{};
    for (std::size_t i = 0; i < 4; ++i) {
        const float linear = std::fma(t.velocity[i], time, t.position[i]);
        out[i] = std::fma(t.acceleration[i] * bits(0x3F000000u), squared, linear);
    }
    return out;
}
inline constexpr float kFixedStep = std::bit_cast<float>(0x3C888889u);
} // namespace detail

// ---- trajectory.rs ----
inline void init_trajectory_info(State& s, const Frame& f, const Settings& settings, const ModeSettings& mode,
                                 const SelectionView& sel) {
    using namespace math;
    s.landing_normal_64 = f.selector_landing_normal_2656;
    const auto [apex, time_to_apex] = sel.prediction.highest_position();
    s.time_to_apex_200 = time_to_apex;
    s.trajectory_apex_96 = apex;
    s.collision_position_112 = sel.contact_position;
    s.collision_time_196 = sel.contact_time;
    s.body_flip_target_speed_204 = mode.perfect_body_flips_28 ? bits(0xC0F1463Bu) / s.collision_time_196
                                                               : (settings.flip_scalar / s.collision_time_196) * bits(0xC0C90FDBu);
    s.selector_vector_128 = sel.board_position_2848;
    V4 heading{};
    bool heading_valid = false;
    s.collision_normal_speed_176 = 0.f;
    if (s.collision_time_196 >= 0.f) {
        const std::int32_t frame = sel.contact_frame;
        const float previous_time = static_cast<float>(static_cast<std::int32_t>(static_cast<std::uint32_t>(frame) - 2u)) * detail::kFixedStep;
        const float collision_time = static_cast<float>(static_cast<std::int32_t>(static_cast<std::uint32_t>(frame) - 1u)) * detail::kFixedStep;
        const V4 previous = detail::trajectory_position(sel.prediction, previous_time);
        const V4 collision = detail::trajectory_position(sel.prediction, collision_time);
        const V4 velocity = divide_vector_by_scalar(sub4(collision, previous), detail::kFixedStep);
        s.collision_normal_speed_176 = dot(s.landing_normal_64, velocity);
        const V4 tangent = sub4(velocity, scale4(s.landing_normal_64, s.collision_normal_speed_176));
        const auto [unit, length] = normalized(tangent);
        if (!(settings.min_target_heading_velocity_420 > length)) {
            heading = unit;
            heading_valid = true;
        }
    }
    s.landing_heading_80 = heading;
    s.landing_heading_valid_209 = heading_valid;
    if (bits(0x3DCCCCCDu) > dot(heading, heading)) s.landing_heading_valid_209 = false;
}
inline void update_trajectory_follow(State& s, const Frame& f, const Settings& settings, const SelectionView& sel) {
    s.trajectory_index_216 = static_cast<std::int32_t>(static_cast<std::uint32_t>(s.trajectory_index_216) + 1u);
    const float ratio = (settings.trajectory_error_blend_away_time_384 - s.time_in_state_180) / settings.trajectory_error_blend_away_time_384;
    const float lower = detail::select(-ratio, 0.f, ratio);
    const float blend = detail::select(1.f - lower, lower, 1.f);
    const V4 position = detail::trajectory_position(sel.com_trajectory, static_cast<float>(s.trajectory_index_216) * detail::kFixedStep);
    for (std::size_t i = 0; i < 4; ++i) s.target_com_position_160[i] = std::fma(s.trajectory_follow_offset_144[i], blend, position[i]);
    if ((f.flags_2468 & 0x8u) != 0u) s.trajectory_index_216 = static_cast<std::int32_t>(static_cast<std::uint32_t>(s.trajectory_index_216) - 1u);
}

// PhysState_KnownAir::RestoreVelocity 82D35998, from the TU3 listing: KnownAir Exit 82D35920 runs it when the
// next state (Processed2500) is PhysicsGround 100, after ResetBodyFlip and before the selector Reset. The selected
// prediction's velocity at the follow index (index 0 taken as 1; t = index x 820849C8), its part along the board
// normal (Processed464) removed, is scaled by LandingSpeedScalarVsGroundNormalY at the normal's y as far as it
// points down the slope (cross(N, cross(N, 82139A20 up)), both units guarded by the 830BD350 epsilon 1e-6 from
// 82181A88); the deck keeps its own velocity along the normal. The result goes to Skateboard::SetVelocity 82C04168
// (Processed2612 = its dot with the effective Z, GetEffectiveTransform 82C01BF8: the board toolkit's forward).
inline V4 restore_velocity(State& s, const Settings& settings, const trajectory::Trajectory& prediction, const V4& normal_464,
                           const V4& deck_velocity) {
    using namespace math;
    if (s.trajectory_index_216 == 0) s.trajectory_index_216 = 1;
    const float t = static_cast<float>(s.trajectory_index_216) * detail::kFixedStep;
    V4 velocity{};
    for (std::size_t i = 0; i < 4; ++i) velocity[i] = std::fma(prediction.acceleration[i], t, prediction.velocity[i]);
    const V4& n = normal_464;
    // 82D35A18..AA4: the two lane-permuted cross products with up (0, 1, 0), lane by lane.
    const V4 downhill{n[1] * n[0], std::fma(-n[0], n[0], n[2] * -n[2]), std::fma(-n[1], -n[2], n[0] * 0.f), 0.f};
    const V4 tangent = sub4(velocity, scale4(n, dot(velocity, n)));
    const float alignment = dot(normalized(downhill).first, normalized(tangent).first);
    const float downhill_part = detail::select(-alignment, 0.f, alignment);
    const float curve = settings.landing_speed_scalar_vs_ground_normal_y_240.evaluate(n[1]);
    const float scale = std::fma(curve - 1.f, detail::select(1.f - downhill_part, downhill_part, 1.f), 1.f);
    const float deck_along = dot(deck_velocity, n);
    V4 out{};
    for (std::size_t i = 0; i < 4; ++i) out[i] = std::fma(deck_along, n[i], tangent[i] * scale); // vmaddcfp128
    return out;
}

// ---- body.rs ----
// begin_flip receives the BeginBodyFlip side (2468 bit 7) when a flip starts.
inline float calculate_body_flip_speed(State& s, const Frame& f, const Settings& settings, const ModeSettings& mode,
                                       const ReckoningFields& r, std::optional<bool>& begin_flip) {
    if (!s.body_flipping_211) {
        const std::uint32_t flags = f.flags_2468;
        const bool has_flip = (flags & 0x20u) != 0u || (flags & 0x10u) != 0u;
        const bool has_grab = (flags & 0x80u) != 0u || (flags & 0x40u) != 0u;
        if (has_flip && has_grab && (f.flags_2488 & 0x0200'0000u) == 0u) {
            const float threshold = settings.flip_start_collision_time_vs_normal_y.evaluate(r.landing_normal_1152[1]);
            if (s.collision_time_196 > threshold) {
                begin_flip = ((flags >> 7) & 1u) != 0u;
                s.body_flipping_211 = true;
            }
        }
    }
    if (mode.perfect_body_flips_28) return s.body_flip_target_speed_204;
    const std::uint32_t flags = f.flags_2468;
    return (flags & 0x20u) != 0u || (flags & 0x10u) != 0u || s.time_in_state_180 < settings.body_flip_min_grab_time_fraction_456
               ? s.body_flip_target_speed_204
               : 0.f;
}
inline float calculate_body_spin_speed(const State& s, const Frame& f, const Settings& settings, const ModeSettings& mode,
                                       const ReckoningFields& r) {
    using namespace math;
    const float kDegreesToRadians = bits(0x3C8EFA35u), kRadiansToDegrees = bits(0x42652EE1u), kEpsilon = bits(0x3A83126Fu),
                kPi = bits(0x40490FDBu), kAlignmentDelay = bits(0x3D03126Fu), kAutoSpinScale = bits(0x3F99999Au),
                kFortyFive = bits(0x42340000u), kHalf = bits(0x3F000000u), kReverse = bits(0x3BA3D70Au), kDecelerate = bits(0x3F400000u);
    const float scaled_input = f.body_spin_input_2640 * settings.max_spin_speed_428;
    const float manual_spin = scaled_input * kDegreesToRadians;
    float result = (f.flags_2472 & 0x1000'0000u) != 0u ? manual_spin : 0.f;
    // Native tests the unmasked manual value, not `result`.
    if (manual_spin == 0.f && s.landing_heading_valid_209 && (f.flags_2484 & 0x8000u) == 0u && settings.host_auto_heading) {
        V4 heading_axis = r.heading_axis_1200;
        if ((((f.flags_2468 >> 20) & 1u) != 0u) != s.start_flipped_210) heading_axis = detail::flip_sign_bits(heading_axis);
        float unwrapped = 0.f;
        if (dot(r.landing_normal_1152, s.landing_normal_64) > kEpsilon) {
            unwrapped = signed_angle_about_axis(heading_axis, s.landing_heading_80, r.landing_normal_1152);
            if ((f.flags_2468 & 0x0010'0000u) != 0u) unwrapped += kPi;
        }
        float corrected = wrap_angle_8258db98(unwrapped);
        const float heading_degrees = corrected * kRadiansToDegrees;
        const float max_adjust = settings.max_heading_adjust_vs_up_y_160.evaluate(f.skater_up_544[1]);
        if (std::fabs(heading_degrees) > max_adjust) {
            const float wrapped_pi = wrap_angle_8258db98(kPi);
            corrected = wrap_angle_8258db98(wrapped_pi + corrected);
        }
        float current_speed = r.body_spin_speed_1572;
        const float remaining = s.collision_time_196 - s.time_in_state_180;
        const float alignment_time = detail::select(remaining - kAlignmentDelay, remaining, kAlignmentDelay);
        const float reciprocal_time = 1.f / alignment_time;
        float target = (reciprocal_time * corrected) * kAutoSpinScale;
        if (std::fabs(current_speed) < kEpsilon) current_speed = 0.f;
        if (current_speed * target < 0.f) {
            const float alternate = wrap_angle_8258db98(unwrapped + kPi);
            if (kFortyFive * kDegreesToRadians > std::fabs(alternate) && (reciprocal_time * alternate) * current_speed > 0.f)
                target = reciprocal_time * alternate;
        }
        result = detail::native_clamp(target, -mode.body_spin_speed_limit_56, mode.body_spin_speed_limit_56);
        if (std::fabs(result) < settings.min_auto_body_speed_424) result *= kHalf;
        if (std::fabs(unwrapped) < settings.min_auto_body_speed_424) result = (unwrapped / f.delta_time_2604) * kHalf;
        if (result * current_speed < 0.f) result *= kReverse;
        else if (std::fabs(current_speed) > std::fabs(result)) result *= kDecelerate;
    }
    if (detail::alignment_trace()) // Diagnostic (clean-landing parity): the KnownAir auto heading alignment inputs
        std::printf("KNOWN_ALIGN t %.3f valid %d manual %.3f f2484 %X axis %.3f,%.3f,%.3f lh %.3f,%.3f,%.3f ln1152 %.3f,%.3f,%.3f ln64 %.3f,%.3f,%.3f up544y %.3f spin %.3f result %.3f\n",
                    s.time_in_state_180, s.landing_heading_valid_209 ? 1 : 0, manual_spin, f.flags_2484, r.heading_axis_1200[0],
                    r.heading_axis_1200[1], r.heading_axis_1200[2], s.landing_heading_80[0], s.landing_heading_80[1], s.landing_heading_80[2],
                    r.landing_normal_1152[0], r.landing_normal_1152[1], r.landing_normal_1152[2], s.landing_normal_64[0],
                    s.landing_normal_64[1], s.landing_normal_64[2], f.skater_up_544[1], r.body_spin_speed_1572, result);
    return result;
}

// ---- lifecycle.rs ----
// Enter 82D352D0 for the ported fields. The caller enables the angular-only hook
// and performs ResetBodyFlip 82D8E9E0 (`reset_reckoning_flipping`) first.
inline void enter(State& s, const Frame& f, const Settings& settings, const ModeSettings& mode, const SelectionView& sel,
                  float board_height, const V4& skeleton_com) {
    s.body_flipping_211 = false;
    s.grind_air_adjust_activated_212 = false;
    s.targeting_grind_213 = false;
    s.reached_apex_208 = false;
    s.time_in_state_180 = 0.f;
    s.start_y_184 = f.start_height_484;
    s.max_y_188 = board_height;
    s.com_max_y_192 = skeleton_com[1];
    init_trajectory_info(s, f, settings, mode, sel);
    // 82D353A0..3450: a grind lock (selector 9653) starts the GrindAirAdjust 82D34FE8 (the caller) and sets +213.
    if (sel.targeting_grind) s.targeting_grind_213 = true;
    // selector_closest_trajectory_point (runtime.rs) on the selection's COM trajectory.
    {
        float best = 100000000.f;
        V4 offset{};
        std::int32_t index = 0;
        V4 found_offset{};
        bool found = false;
        for (std::int32_t i = 0; i < 100; ++i) {
            const V4 d = math::sub4(skeleton_com, sel.com_trajectory.position_at(static_cast<float>(i) * detail::kFixedStep));
            const float squared = math::dot(d, d);
            if (squared > best) {
                index = i - 1;
                found_offset = offset;
                found = true;
                break;
            }
            best = squared;
            offset = d;
        }
        s.trajectory_index_216 = found ? index : 0;
        s.trajectory_follow_offset_144 = found ? found_offset : V4{};
    }
    s.start_flipped_210 = 0.f > math::dot(f.velocity_400, f.start_flip_reference_96);
}

// Update 82D35C58: the Reckoning::UpdateAirStates call it makes.
struct ReckoningCall {
    V4 landing_normal{};
    float alignment_weight{}, body_spin_speed{}, body_flip_speed{};
    std::optional<bool> begin_flip; // BeginBodyFlip side (returns early while a flip is active)
    bool grind_air_adjust_activated{}; // 82D35D28 this tick: GrindAirAdjust+289 = +288 (grind_air_adjust.hpp, the caller)
};
inline ReckoningCall update(State& s, const Frame& f, const Settings& settings, const ModeSettings& mode,
                            const ReckoningFields& r, const SelectionView& sel, float board_height, const V4& skeleton_com) {
    // update_footplant 82D36728: Processed2480 bit 26 is never set in the viewer -> reset (no owner).
    if (sel.just_changed) init_trajectory_info(s, f, settings, mode, sel);
    // update_air_collision: skeleton collision owner (not run).
    ReckoningCall call;
    call.body_flip_speed = calculate_body_flip_speed(s, f, settings, mode, r, call.begin_flip);
    call.body_spin_speed = calculate_body_spin_speed(s, f, settings, mode, r);
    const float remaining_frames = (s.collision_time_196 - s.time_in_state_180) / f.delta_time_2604;
    const float after_lead = remaining_frames - bits(0x40400000u);
    const float alignment_frames = detail::select(after_lead - bits(0x40000000u), after_lead, bits(0x40000000u));
    if (!s.grind_air_adjust_activated_212 && (s.reached_apex_208 || alignment_frames < settings.frames_for_grind_air_assist_436)) {
        // 82D35D28: GrindAirAdjust+289 = +288 (started by Enter's grind lock); the caller owns the GrindAirAdjust.
        call.grind_air_adjust_activated = true;
        s.grind_air_adjust_activated_212 = true;
    }
    // 82D35D38: targeting a grind, activated and GrindAirAdjust+290 -> the foot collision disable (the caller).
    call.landing_normal = s.landing_normal_64;
    call.alignment_weight = bits(0x3F800000u) / alignment_frames;
    update_trajectory_follow(s, f, settings, sel);
    // update_known_air_skeleton / skateboard error / head tracking: skeleton owners (not run);
    // update_board_steering_tilt(0): the graph skater's zero air tilt.
    if (!(s.max_y_188 > board_height)) s.max_y_188 = board_height;
    if ((f.flags_2468 & 0x8u) == 0u) s.time_in_state_180 += f.delta_time_2604;
    s.com_max_y_192 = detail::select(s.com_max_y_192 - skeleton_com[1], s.com_max_y_192, skeleton_com[1]);
    return call;
}

// ---- output.rs: the air fields of FillPhysOut 82D36880 the graphs read ----
inline float time_until_collision_184(const State& s, std::uint32_t flags_2468) {
    return (flags_2468 & 0x8u) != 0u ? bits(0x7F7FFFFFu) : s.collision_time_196 - s.time_in_state_180;
}

} // namespace skate3::viewer::reference::known_air
