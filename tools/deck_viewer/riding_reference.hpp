#pragma once
// Reference producers of the riding observations the stock graphs read, ported
// for the deck viewer from the Rust reference (read only). Each one is computed
// from completed, read-only lab output and the graph's own previous attributes;
// nothing here is applied to the physics state (the push speed change is applied
// by the viewer through the existing lab.add_velocity HOST API, see README).
//   GroundNormalFilter    skate-core air/ground_normal.rs (82D8E0F8, 82D7A018)
//   GroundOrientation     skate-core riding/ground_orientation.rs (82D8C8F0)
//   ReckoningFrames       skate-core riding/reckoning_frames.rs (82D8D688/D930/C4F8)
//   BoardDynamicNormal    skate-core physics/board_dynamic_normal.rs (82C02388)
//   ground acceleration   skate-core animation/ground_acceleration.rs (82DF0508, 82BA7310)
//   Pumping               skate-core riding/pumping/{controller,geometry}.rs (82D8F228/F470)
//   CentreOfMassFilter    skate-core physics/centre_of_mass_filter.rs (82DE56B0/5978)
//   push speed change     skate-core riding/push.rs (82D948B8) + contact_events.rs push_contact
// Arithmetic follows the reference host policy (exact IEEE reciprocal and
// reciprocal-square-root stand-ins, std::fma exactly where it uses mul_add).
// Settings are read from db.big with the reference loaders' class/field names.
#include "skate3/anim/action/conditions.hpp"
#include "skate3/anim/core/board_motion_output.hpp"
#include "skate3/anim/input/native_math.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include "rust_parity.hpp"

namespace skate3::viewer::reference {

using V4 = std::array<float, 4>;
using Frame = std::array<V4, 4>; // native affine columns X, Y, Z, translation
using anim::input::PointGraph;

inline constexpr Frame kIdentity{{{1.f, 0.f, 0.f, 0.f}, {0.f, 1.f, 0.f, 0.f}, {0.f, 0.f, 1.f, 0.f}, {0.f, 0.f, 0.f, 0.f}}};
inline constexpr V4 kUp{0.f, 1.f, 0.f, 0.f};

inline float bits(std::uint32_t w) { return std::bit_cast<float>(w); }
inline float dot3(const V4& a, const V4& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline V4 add(const V4& a, const V4& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2], 0.f}; }
inline V4 sub(const V4& a, const V4& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], 0.f}; }
inline V4 scale(const V4& a, float s) { return {a[0] * s, a[1] * s, a[2] * s, 0.f}; }
// madd(v, factor, offset) = v * factor + offset (fused per lane).
inline V4 madd(const V4& v, float factor, const V4& offset) {
    return {std::fma(v[0], factor, offset[0]), std::fma(v[1], factor, offset[1]), std::fma(v[2], factor, offset[2]), 0.f};
}
inline V4 blend(const V4& from, const V4& to, float amount) { return madd(to, amount, scale(from, 1.f - amount)); }
inline V4 cross(const V4& a, const V4& b) {
    return {std::fma(-a[2], b[1], a[1] * b[2]), std::fma(-a[0], b[2], a[2] * b[0]), std::fma(-a[1], b[0], a[0] * b[1]), 0.f};
}
inline float inverse_length_squared(float squared, std::size_t refinements) {
    return anim::core::board_motion_output::inverse_length_squared(squared, refinements);
}
inline float length(const V4& v) {
    const float squared = dot3(v, v);
    return squared == 0.f ? 0.f : squared * inverse_length_squared(squared, 2);
}
inline float fsel(float test, float positive, float negative) { return test >= -0.f ? positive : negative; }
inline float unit(float value) {
    const float lower = -value >= 0.f ? 0.f : value;
    return 1.f - lower >= 0.f ? lower : 1.f;
}
// trigonometry.rs acos = half pi - the native inverse-sine polynomial.
inline float native_acos(float value) { return bits(0x40490FDBu) * 0.5f - anim::action::native_asin(value); }
// board_ground.rs angle_between (one refinement each, clamped cosine).
inline float angle_between(const V4& a, const V4& b) {
    const float as = dot3(a, a), bs = dot3(b, b);
    if (!(as > bits(0x38D1B717u) && bs > bits(0x38D1B717u))) return 0.f;
    const V4 an = scale(a, inverse_length_squared(as, 1)), bn = scale(b, inverse_length_squared(bs, 1));
    return native_acos(std::fmin(std::fmax(dot3(an, bn), -1.f), 1.f));
}
// collision_response.rs signed_angle.
inline float signed_angle(const V4& a, const V4& b, const V4& up) {
    const float as = dot3(a, a), bs = dot3(b, b);
    if (!(as > 0.0001f && bs > 0.0001f)) return 0.f;
    const float angle = angle_between(a, b);
    const V4 c = cross(scale(a, inverse_length_squared(as, 1)), scale(b, inverse_length_squared(bs, 1)));
    return dot3(c, up) < 0.f ? bits(0x40C90FDBu) - angle : angle;
}
inline float wrap_fraction(float angle) {
    const float turns = angle * bits(0x3E22F983u);
    float fraction = turns - std::floor(turns);
    fraction = fraction - (fraction > 0.5f ? 1.f : 0.f);
    return fraction * bits(0x40C90FDBu);
}
// ground_orientation.rs normalize_safe (epsilon 830BD350 = 1e-6 on the length).
inline V4 normalize_safe(const V4& v, const V4& fallback) {
    const float squared = dot3(v, v);
    const float inverse = inverse_length_squared(squared, 2);
    const float magnitude = squared == 0.f ? 0.f : squared * inverse;
    return magnitude > bits(0x358637BDu) ? scale(v, inverse) : fallback;
}
// reckoning_frames.rs normalize (two refinements, no epsilon).
inline V4 normalize(const V4& v) { return scale(v, inverse_length_squared(dot3(v, v), 2)); }
inline float reciprocal2(float value) {
    float inverse = anim::input::reciprocal_estimate(value);
    for (int i = 0; i < 2; ++i) inverse = std::fma(inverse, std::fma(-inverse, value, 1.f), inverse);
    return inverse;
}

// ---- settings loaders (reference class/field names) ----
template <std::size_t N>
inline std::array<float, N> floats(const anim::StockCollections& d, const char* c, const char* k, const char* f) {
    const auto w = d.words<N>(c, k, f);
    std::array<float, N> out{};
    for (std::size_t i = 0; i < N; ++i) out[i] = bits(w[i]);
    return out;
}
inline PointGraph<8> graph16(const anim::StockCollections& d, const char* c, const char* f) {
    const auto w = floats<16>(d, c, "default", f);
    PointGraph<8> g;
    for (std::size_t i = 0; i < 8; ++i) { g.x[i] = w[i]; g.y[i] = w[8 + i]; }
    return g;
}
// PointNegGraphData8: four header floats, then x and y.
inline PointGraph<8> graph20(const anim::StockCollections& d, const char* c, const char* f) {
    const auto w = floats<20>(d, c, "default", f);
    PointGraph<8> g;
    for (std::size_t i = 0; i < 8; ++i) { g.x[i] = w[4 + i]; g.y[i] = w[12 + i]; }
    return g;
}
// ground_runtime/settings.rs curve8: PointGraphData8 (16 words) or
// PointNegGraphData8 (20 words). The reference tests its converted data's
// hex length (128 / 160 characters); the vault stores 64 / 80 bytes.
inline PointGraph<8> curve8(const anim::StockCollections& d, const char* c, const char* f) {
    const auto size = d.field(c, "default", f).data.size();
    if (size == 64) return graph16(d, c, f);
    if (size == 80) return graph20(d, c, f);
    throw std::runtime_error(std::string("Invalid native eight-point graph ") + c + "/" + f + " (" + std::to_string(size) + " bytes)");
}

// ---- air/ground_normal.rs GroundNormalFilter ----
struct GroundNormalFilter {
    std::array<float, 24> w{};
    static GroundNormalFilter initialized(const V4& control, const V4& initial) {
        GroundNormalFilter g;
        for (int i = 0; i < 4; ++i) { g.w[i] = control[i]; g.w[4 + i] = initial[i]; g.w[8 + i] = initial[i]; }
        return g;
    }
    void publish_current(const V4& current) { for (int i = 0; i < 4; ++i) w[4 + i] = current[i]; }
    V4 filter(const V4& input) {
        const auto p = w;
        const float b = p[3], retained = 1.f - b;
        V4 out{};
        for (int lane = 0; lane < 4; ++lane) {
            const float error = input[lane] - p[4 + lane];
            const float error_blend = std::fma(p[12 + lane], retained, error * b);
            const float input_delta = input[lane] - p[8 + lane];
            const float input_blend = std::fma(p[20 + lane], retained, input_delta * b);
            float predicted = std::fma(error_blend, p[1], p[4 + lane]);
            predicted = std::fma(error, p[0], predicted);
            out[lane] = std::fma(input_blend - p[16 + lane], p[2], predicted);
            w[12 + lane] = error_blend;
            w[20 + lane] = input_blend;
            w[16 + lane] = out[lane] - p[4 + lane];
            w[4 + lane] = out[lane];
            w[8 + lane] = input[lane];
        }
        return out;
    }
    V4 filter_raw(const V4& control, const V4& input) {
        for (int i = 0; i < 4; ++i) w[i] = control[i];
        return filter(input);
    }
    V4 update(const V4& control, const V4& input) {
        for (int i = 0; i < 4; ++i) w[i] = control[i];
        const V4 filtered = filter(input);
        const float squared = filtered[0] * filtered[0] + filtered[1] * filtered[1] + filtered[2] * filtered[2];
        float inverse = anim::input::reciprocal_square_root_estimate(squared);
        for (int i = 0; i < 2; ++i) inverse = std::fma(inverse * 0.5f, std::fma(-squared, inverse * inverse, 1.f), inverse);
        V4 normal{filtered[0] * inverse, filtered[1] * inverse, filtered[2] * inverse, filtered[3] * inverse};
        for (int i = 0; i < 4; ++i) w[4 + i] = normal[i];
        return normal;
    }
};

// ---- riding/ground_orientation.rs ----
struct GroundOrientationSettings {
    V4 ground_normal_smoothing{}, up_vector_smoothing_slow{}, up_vector_smoothing_fast{};
    PointGraph<8> dynamic_up_vs_ground_y, ground_vector_blend, deck_angle_usage_vs_speed, up_vector_smoothing_vs_speed,
        up_vector_max_delta_vs_speed;
    float ground_blend_max_delta{}, up_vector_max_acceleration{}, anti_wobble_damping{}, extra_side_damping{};
    std::int32_t minimum_wheels_for_ground_blend{};
    static GroundOrientationSettings load(const anim::StockCollections& d) {
        const char* c = "physics_reckoning";
        GroundOrientationSettings s;
        s.ground_normal_smoothing = floats<4>(d, c, "default", "GroundNormalSmoothing");
        s.up_vector_smoothing_slow = floats<4>(d, c, "default", "UpVectorSmoothingSlow");
        s.up_vector_smoothing_fast = floats<4>(d, c, "default", "UpVectorSmoothingFast");
        s.dynamic_up_vs_ground_y = graph16(d, c, "DynamicUpVsGroundY");
        s.ground_vector_blend = graph16(d, c, "GroundVectorBlendGraph");
        s.deck_angle_usage_vs_speed = graph20(d, c, "DeckAngleUsageVsSpeed");
        s.up_vector_smoothing_vs_speed = graph16(d, c, "UpVectorSmoothingVsSpeed");
        s.up_vector_max_delta_vs_speed = graph16(d, c, "UpVectorMaxDeltaVsSpeed");
        s.ground_blend_max_delta = d.real(c, "default", "GroundVMaxBlendDelta");
        s.up_vector_max_acceleration = d.real(c, "default", "UpVectorMaxAcceleration");
        s.anti_wobble_damping = d.real(c, "default", "UpVectAntiWobbleDamping");
        s.extra_side_damping = d.real(c, "default", "ExtraSideDamping");
        s.minimum_wheels_for_ground_blend = static_cast<std::int32_t>(d.integer(c, "default", "MinWheelsToUseGroundVector"));
        return s;
    }
};
struct GroundOrientationInput {
    V4 com_to_deck{}, ground_normal{}, dynamic_up{};
    float speed{};
    std::int32_t wheel_contact_count{};
    float animation_balance{}, deck_angle_curve_input{};
    V4 board_up{}, board_forward{}, effective_board_forward{}, previous_reckoning_right{};
    bool prevent_up_behind_board{};
};
// 82BD3D90 ClampVectorWithinMaxLength.
inline V4 clamp_length(const V4& value, float maximum) {
    const float magnitude = length(value);
    if (magnitude < bits(0x37800000u)) return value;
    const float bounded = fsel(maximum - magnitude, magnitude, maximum);
    return scale(scale(value, bounded), reciprocal2(magnitude));
}
struct GroundOrientation {
    V4 dynamic_up = kUp, up = kUp, target = kUp, up_velocity{}, ground_normal = kUp;
    float ground_blend{};
    GroundNormalFilter ground_filter, slow_filter, fast_filter;
    explicit GroundOrientation(const GroundOrientationSettings& s)
        : ground_filter(GroundNormalFilter::initialized(s.ground_normal_smoothing, kUp)),
          slow_filter(GroundNormalFilter::initialized(s.up_vector_smoothing_slow, kUp)),
          fast_filter(GroundNormalFilter::initialized(s.up_vector_smoothing_fast, kUp)) {}
    void update(const GroundOrientationSettings& s, const GroundOrientationInput& in) {
        const V4 zero{};
        const V4 normalized_com = normalize_safe(in.com_to_deck, zero);
        const float amount = s.dynamic_up_vs_ground_y.evaluate(in.ground_normal[1]);
        const V4 prediction = normalize_safe(blend(ground_normal, add(kUp, sub(in.dynamic_up, normalized_com)), amount), zero);
        dynamic_up = in.dynamic_up;
        ground_normal = ground_filter.update(s.ground_normal_smoothing, in.ground_normal);
        ground_normal[3] = 0.f;
        const V4 horizontal_axis = cross(kUp, ground_normal);
        if (dot3(horizontal_axis, horizontal_axis) > bits(0x3A83126Fu)) {
            const V4 axis = scale(horizontal_axis, inverse_length_squared(dot3(horizontal_axis, horizontal_axis), 2));
            const V4 projected = sub(prediction, scale(axis, dot3(axis, prediction)));
            const float prediction_to_ground = angle_between(projected, ground_normal);
            const float prediction_to_up = angle_between(projected, kUp);
            const float ground_to_up = angle_between(ground_normal, kUp);
            const float old_up_to_up = angle_between(up, kUp);
            V4 candidate = prediction_to_ground < prediction_to_up ? ground_normal : kUp;
            if (prediction_to_ground < ground_to_up && prediction_to_up < ground_to_up) candidate = projected;
            const float alpha = (in.speed + 1.f) * bits(0x3A83126Fu);
            if (!(old_up_to_up > ground_to_up || prediction_to_up > old_up_to_up)) candidate = madd(up, 1.f - alpha, scale(candidate, alpha));
            const float slope = unit(ground_to_up * bits(0x3EA2F983u));
            float target_blend = s.ground_vector_blend.evaluate(slope);
            if (in.wheel_contact_count <= s.minimum_wheels_for_ground_blend) target_blend = 0.f;
            const float delta = target_blend - ground_blend;
            const float lower = fsel(-s.ground_blend_max_delta - delta, -s.ground_blend_max_delta, delta);
            ground_blend += fsel(s.ground_blend_max_delta - lower, lower, s.ground_blend_max_delta);
            target = normalize_safe(blend(candidate, ground_normal, ground_blend), zero);
        } else {
            target = ground_normal;
        }
        if (in.wheel_contact_count >= 2 && in.animation_balance == 0.f) {
            const float usage = s.deck_angle_usage_vs_speed.evaluate(in.deck_angle_curve_input);
            const V4 axis = normalize_safe(cross(in.board_forward, ground_normal), zero);
            const V4 deck_up = normalize_safe(sub(in.board_up, scale(axis, dot3(in.board_up, axis))), zero);
            target = normalize_safe(blend(target, deck_up, usage), zero);
        }
        const V4 slow = normalize_safe(slow_filter.filter_raw(s.up_vector_smoothing_slow, target), zero);
        const V4 fast = normalize_safe(fast_filter.filter_raw(s.up_vector_smoothing_fast, target), zero);
        const float speed_fraction = in.speed * bits(0x3DCCCCCDu);
        const float mix = s.up_vector_smoothing_vs_speed.evaluate(speed_fraction);
        const V4 filtered = normalize_safe(blend(slow, fast, mix), zero);
        const float max_delta = s.up_vector_max_delta_vs_speed.evaluate(speed_fraction) * bits(0x3E4CCCCDu);
        const V4 difference = sub(filtered, up);
        const float magnitude = length(difference);
        const float bounded = fsel(magnitude - max_delta, max_delta, magnitude);
        const V4 stepped = normalize_safe(madd(normalize_safe(difference, zero), bounded, up), zero);
        const V4 desired_velocity = sub(stepped, up);
        const V4 acceleration = clamp_length(sub(desired_velocity, up_velocity), s.up_vector_max_acceleration * bits(0x3C888889u));
        up_velocity = add(up_velocity, acceleration);
        const V4 side = scale(in.previous_reckoning_right, dot3(up_velocity, in.previous_reckoning_right));
        up_velocity = madd(side, s.extra_side_damping, sub(up_velocity, side));
        const V4 unnormalized = add(up, up_velocity);
        up = normalize_safe(unnormalized, unnormalized);
        if (0.f > dot3(up_velocity, desired_velocity)) up_velocity = scale(up_velocity, s.anti_wobble_damping);
        if (in.prevent_up_behind_board && dot3(up, in.effective_board_forward) < 0.f) {
            const V4 side_axis = cross(up, in.effective_board_forward);
            up = normalize_safe(cross(in.effective_board_forward, side_axis), up);
            up_velocity = scale(up_velocity, 0.5f);
        }
        slow_filter.publish_current(up);
        fast_filter.publish_current(up);
    }
};

// ---- riding/reckoning_frames.rs (body flip identity on the ground) ----
struct ReckoningFrames {
    Frame ground = kIdentity, system = kIdentity, unflipped = kIdentity;
    // 944 rigid inverse of the final system frame and 1008 body-flip transform
    // (UpdateBodyFlip 82D8EC70): written by the air reckoning's complete
    // CalculateTransform (air_reckoning.hpp calculate_flipped_transform); the
    // ground form below keeps the identity flip and leaves them untouched.
    Frame inverse_system = kIdentity, body_flip = kIdentity;
    V4 heading{1.f, 0.f, 0.f, 0.f};
    float target_lean_angle{};
    V4 lateral_tilt{};
    void calculate_transform(const V4& up, const V4& ground_normal) {
        const V4 right = cross(up, heading);
        const V4 forward = cross(right, up);
        heading = normalize(forward);
        system[0] = normalize(right);
        system[1] = up;
        system[2] = heading;
        unflipped = system; // body flip 1008 is identity outside air body flips
        const V4 ground_right = cross(ground_normal, heading);
        const V4 ground_forward = cross(ground_right, ground_normal);
        ground[0] = normalize(ground_right);
        ground[1] = ground_normal;
        ground[2] = normalize(ground_forward);
    }
    void calculate_dynamic_lean(const V4& up, const V4& dynamic_up) {
        const V4 axis = system[2];
        const auto project = [&](const V4& v) { return sub(v, scale(axis, dot3(v, axis))); };
        const V4 from = project(up), to = project(dynamic_up);
        const float threshold = bits(0x3727C5ACu);
        target_lean_angle = dot3(from, from) > threshold && dot3(to, to) > threshold ? wrap_fraction(signed_angle(from, to, axis)) : 0.f;
    }
    void calculate_tilt(bool reverse_stance, const PointGraph<8>& tilt_vs_angle, const PointGraph<8>& tilt_vs_up) {
        const V4 axis = unflipped[1];
        const float d = dot3(axis, kUp);
        const V4 parallel = scale(axis, d);
        const V4 projected = sub(kUp, parallel);
        if (dot3(projected, projected) <= bits(0x3A03126Fu)) return;
        const bool same = parallel[0] == kUp[0] && parallel[1] == kUp[1] && parallel[2] == kUp[2];
        const float angle = same ? 0.f : signed_angle(unflipped[2], normalize(projected), axis);
        const float half_pi = bits(0x3FC90FDBu), q = bits(0x3F22F983u);
        float normalized_angle = ((std::fabs(wrap_fraction(angle - half_pi)) - half_pi) * -1.f) * q;
        if (reverse_stance) normalized_angle = -normalized_angle;
        const float normalized_up_angle = (half_pi - anim::action::native_asin(axis[1])) * q;
        const float angle_tilt = tilt_vs_angle.evaluate(std::fabs(normalized_angle));
        const float up_tilt = tilt_vs_up.evaluate(std::fabs(normalized_up_angle));
        lateral_tilt = {up_tilt * (normalized_angle >= -0.f ? angle_tilt : -angle_tilt), 0.f, 0.f, 0.f};
    }
};

// ---- physics/board_dynamic_normal.rs (Ground64) ----
struct DynamicNormalSettings {
    float speed_damping{}, up_vector_damping{}, maximum_delta{}, speed_scale{};
    PointGraph<8> maximum_delta_vs_speed;
    static DynamicNormalSettings load(const anim::StockCollections& d) {
        const char* c = "physics_reckoning";
        return {d.real(c, "default", "DynamicSpeedDamping"), d.real(c, "default", "DynamicUpVectorDamping"),
                d.real(c, "default", "DynamicSpeedMaxDelta"), d.real(c, "default", "DynamicSpeedMaxDeltaXScale"),
                graph16(d, c, "DynamicSpeedMaxDeltaGraphZ")};
    }
};
struct BoardDynamicNormal {
    V4 normal = kUp, delta = kUp, acceleration{};
    // wheel_in_contact: CollisionInfo 780..782 (the first three wheels only).
    void update(std::int32_t wheel_contact_count, const std::array<bool, 3>& wheel_in_contact,
                const std::array<V4, 3>& wheel_accelerations, const V4& gravity, float previous_ground_speed,
                const DynamicNormalSettings& s) {
        if (wheel_contact_count == 0) { acceleration = {}; return; }
        V4 sum{};
        for (std::size_t i = 0; i < 3; ++i)
            if (wheel_in_contact[i]) sum = sub(add(sum, wheel_accelerations[i]), gravity);
        const auto normalize_length = [](const V4& v, float& len) {
            const float squared = dot3(v, v);
            const float inverse = inverse_length_squared(squared, 2);
            len = squared == 0.f ? 0.f : squared * inverse;
            return len > bits(0x358637BDu) ? scale(v, inverse) : V4{};
        };
        float target_length{};
        const V4 target = normalize_length(sum, target_length);
        delta = scale(delta, s.speed_damping);
        float magnitude{};
        const V4 direction = normalize_length(scale(sub(target, normal), s.up_vector_damping), magnitude);
        const float maximum = s.maximum_delta_vs_speed.evaluate(std::fabs(previous_ground_speed) / s.speed_scale) * s.maximum_delta;
        const float nonnegative = -magnitude >= -0.f ? 0.f : magnitude;
        const float amount = maximum - nonnegative >= -0.f ? nonnegative : maximum;
        delta = {std::fma(direction[0], amount, delta[0]), std::fma(direction[1], amount, delta[1]), std::fma(direction[2], amount, delta[2]), 0.f};
        float unused{};
        normal = normalize_length(add(normal, delta), unused);
    }
};

// ---- animation/ground_acceleration.rs ----
struct BumpSettings { float scale_x_acc{}, min_bump_mag{}; };
inline V4 inverse_rotate(const Frame& f, const V4& v) {
    V4 out{};
    for (int lane = 0; lane < 4; ++lane) out[lane] = std::fma(f[lane][2], v[2], std::fma(f[lane][1], v[1], f[lane][0] * v[0]));
    return out;
}
inline V4 rotate(const Frame& f, const V4& v) {
    V4 out{};
    for (int lane = 0; lane < 4; ++lane) out[lane] = std::fma(f[2][lane], v[2], std::fma(f[1][lane], v[1], f[0][lane] * v[0]));
    return out;
}
// 82DF0508: remove deck-local Y, back to world, ground-local, remove its Y.
inline V4 condition_acceleration(const Frame& deck, const Frame& ground, const V4& world_acceleration) {
    V4 deck_local = inverse_rotate(deck, world_acceleration);
    deck_local[1] = 0.f;
    V4 ground_local = inverse_rotate(ground, rotate(deck, deck_local));
    ground_local[1] = 0.f;
    return ground_local;
}
// 82BA7310.
inline bool is_bumped(V4 a, const BumpSettings& s) {
    a[0] *= s.scale_x_acc;
    const float squared = dot3(a, a);
    float r = anim::input::reciprocal_square_root_estimate(squared);
    for (int i = 0; i < 2; ++i) { const float sq = r * r, half = r * 0.5f; r = std::fma(half, std::fma(-squared, sq, 1.f), r); }
    const float magnitude = squared == 0.f ? 0.f : squared * r;
    return magnitude > s.min_bump_mag;
}

// ---- riding/pumping ----
struct PumpingSettings {
    PointGraph<8> pump_vs_speed, pump_vs_time, min_crouch_vs_ground_angle, compression_vs_ground_angle, compression_vs_deck_angle;
    float height_change_damping{}, minimum_height_change{}, maximum_height_change{}, ground_compression_scale{},
        deck_compression_scale{}, angular_speed_damping{};
    static PumpingSettings load(const anim::StockCollections& d) {
        const char* c = "physics_pumping";
        PumpingSettings s;
        s.pump_vs_speed = curve8(d, c, "PumpVsVel");
        s.pump_vs_time = curve8(d, c, "PumpVsTime");
        s.min_crouch_vs_ground_angle = curve8(d, c, "MinCrouchVsGroundAngle");
        s.compression_vs_ground_angle = curve8(d, c, "CompressionVsGroundAngle");
        s.compression_vs_deck_angle = curve8(d, c, "CompressionVsDeckAngle");
        s.height_change_damping = d.real(c, "default", "PumpEffectDamping");
        s.minimum_height_change = d.real(c, "default", "MinChangeInCOMBeforePumping");
        s.maximum_height_change = d.real(c, "default", "MaxDeltaHeightAllowedPerFrame");
        s.ground_compression_scale = d.real(c, "default", "CompressionGroundScalar");
        s.deck_compression_scale = d.real(c, "default", "CompressionDeckScalar");
        s.angular_speed_damping = d.real(c, "default", "AngularSpeedDamping");
        return s;
    }
};
struct PumpingMode {
    float maximum_absorption_per_second{}, maximum_acceleration_per_second{}, absorption_factor{}, acceleration_factor{};
    static PumpingMode load(const anim::StockCollections& d, const char* mode) {
        return {d.real("physics_mode", mode, "Hash_9D1AEE3D7D8A4A7"), d.real("physics_mode", mode, "Hash_D77AFD320B6241C5"),
                d.real("physics_mode", mode, "PumpEffectFactorAbsorption"), d.real("physics_mode", mode, "PumpEffectFactor")};
    }
};
struct PumpingSample {
    V4 position{}, normal{}, com_to_deck_world{};
    float deck_angle{};
    std::uint8_t intentional_pumping{};
};
struct PumpingState {
    V4 previous_position{}, previous_normal{};
    float smoothed_height_change{}, pumping_time{}, previous_height{}, pumping{}, pump_acceleration{}, angular_speed{},
        absorption{}, ground_normal_absorption{}, minimum_crouch{}, deck_angle_absorption{};
    bool record_valid{};
    std::uint8_t intentional_pumping{};
    // 82D8F470 Calculate with NativePumpingGeometry.
    float calculate(const PumpingSettings& s, const PumpingSample& sample, float timestep) {
        const float inverse_dt = reciprocal2(timestep);
        const V4 velocity = scale(sub(sample.position, previous_position), inverse_dt);
        const float vs = dot3(velocity, velocity);
        const float speed = vs == 0.f ? 0.f : vs * inverse_length_squared(vs, 2);
        const float speed_effect = s.pump_vs_speed.evaluate(speed);
        const V4 axis0 = cross(sub(sample.position, previous_position), sample.normal);
        const float as = dot3(axis0, axis0);
        const float ainv = inverse_length_squared(as, 2);
        const float alen = as == 0.f ? 0.f : as * ainv;
        const V4 axis = alen > bits(0x358637BDu) ? scale(axis0, ainv) : V4{};
        const V4 angular = scale(cross(previous_normal, sample.normal), inverse_dt);
        const float measured = dot3(angular, axis) * s.angular_speed_damping;
        angular_speed = std::fma(1.f - s.angular_speed_damping, angular_speed, measured);
        absorption = -(speed * angular_speed);
        const float inclination = native_acos(unit(previous_normal[1]));
        const float quarter = bits(0x3F22F983u);
        const float ground_angle = unit(quarter * inclination);
        ground_normal_absorption = s.compression_vs_ground_angle.evaluate(ground_angle) * s.ground_compression_scale;
        minimum_crouch = s.min_crouch_vs_ground_angle.evaluate(ground_angle);
        deck_angle_absorption = s.compression_vs_deck_angle.evaluate(sample.deck_angle * quarter);
        const float deck_compression = s.deck_compression_scale * deck_angle_absorption;
        const float result = angular_speed * speed_effect;
        if (deck_compression * deck_compression > ground_normal_absorption * ground_normal_absorption) ground_normal_absorption = deck_compression;
        return result;
    }
    // 82D8F228 Update (ground: literal timestep 0x3C888889).
    void update(const PumpingSettings& s, const PumpingMode& mode, const PumpingSample& sample) { update(s, mode, sample, bits(0x3C888889u)); }
    // controller.rs update with the caller's timestep (Revert 82D435FC..36A0 passes Processed2604).
    void update(const PumpingSettings& s, const PumpingMode& mode, const PumpingSample& sample, float timestep) {
        pump_acceleration = 0.f;
        const float height = dot3(sample.normal, sample.com_to_deck_world);
        if (record_valid) {
            intentional_pumping = sample.intentional_pumping;
            const float change = height - previous_height;
            const float rising = change >= 0.f ? change : 0.f;
            const float retained = (1.f - s.height_change_damping) * smoothed_height_change;
            smoothed_height_change = std::fma(rising, s.height_change_damping, retained);
            float effect = smoothed_height_change < s.minimum_height_change ? 0.f : smoothed_height_change;
            pumping_time = effect > 0.f ? pumping_time + timestep : 0.f;
            if (std::fabs(effect) > s.maximum_height_change) {
                const float sign = effect >= 0.f ? (effect > 0.f ? 1.f : 0.f) : -1.f;
                effect = sign * s.maximum_height_change;
            }
            effect = s.pump_vs_time.evaluate(pumping_time) * effect;
            const float p = calculate(s, sample, timestep);
            pumping = p;
            const float factor = p * effect > 0.f ? mode.acceleration_factor : mode.absorption_factor;
            const float raw = (p * factor) * effect;
            const float lower = -(mode.maximum_absorption_per_second * timestep);
            const float upper = mode.maximum_acceleration_per_second * timestep;
            const float lower_clamped = lower - raw >= 0.f ? lower : raw;
            pump_acceleration = upper - lower_clamped >= 0.f ? lower_clamped : upper;
        }
        previous_position = sample.position;
        previous_normal = sample.normal;
        record_valid = true;
        previous_height = height;
    }
};

// ---- physics/centre_of_mass_filter.rs (PhysOutSystemReckoning 0/32/80) ----
struct CentreOfMassFilter {
    V4 velocity{}, position{}, position_velocity{}, accumulated_error{};
    bool position_valid{};
    V4 update(const V4& com_position, const V4& com_velocity) { // returns the filtered velocity
        const float dt = bits(0x3C888889u);
        for (int i = 0; i < 4; ++i) velocity[i] = std::fma(velocity[i], 0.75f, com_velocity[i] * 0.25f);
        if (!position_valid) {
            position = com_position;
            position_velocity = {};
            position_valid = true;
        } else {
            const V4 coefficient{0.05f, 0.03f, 0.05f, 0.f}, unity{1.f, 1.f, 1.f, 0.f};
            V4 predicted{};
            for (int i = 0; i < 4; ++i) {
                position_velocity[i] = std::fma(unity[i] - coefficient[i], position_velocity[i], coefficient[i] * com_velocity[i]);
                predicted[i] = std::fma(position_velocity[i], dt, position[i]);
                position[i] = std::fma(unity[i] - coefficient[i], predicted[i], coefficient[i] * com_position[i]);
            }
            V4 error{};
            for (int i = 0; i < 4; ++i) error[i] = com_position[i] - position[i];
            if (dot3(error, accumulated_error) > 0.f)
                for (int i = 0; i < 4; ++i) position[i] = std::fma(accumulated_error[i], 0.08f, position[i]);
            for (int i = 0; i < 4; ++i) accumulated_error[i] = std::fma(accumulated_error[i], 0.95f, (com_position[i] - position[i]) * 0.05f);
        }
        return velocity;
    }
};

// ---- riding/push.rs Toolkit_CalcPushAcceleration 82D948B8 (speed change) ----
struct PushLimits {
    float maximum_pushable_speed{}, low_speed_change{}, high_speed_change{};
    static PushLimits load(const anim::StockCollections& d, const char* mode) {
        return {d.real("physics_push", "default", "MaxPushableSpeed"), d.real("physics_mode", mode, "MaxPushDVStart"),
                d.real("physics_mode", mode, "MaxPushDVEnd")};
    }
};
// The force law's speed change; the native force is scale * change / dt along
// the effective deck forward (tag-3 queue, deck inverse mass, 82C03718).
inline float push_speed_change(float target_speed, float current_speed, float absolute_body_speed, const PushLimits& l) {
    const float gap = target_speed - current_speed;
    float change = gap > 0.f ? gap : 0.f;
    const float speed_fraction = current_speed / l.maximum_pushable_speed;
    const float nonnegative = -speed_fraction >= 0.f ? 0.f : speed_fraction;
    const float fraction = 1.f - nonnegative >= 0.f ? nonnegative : 1.f;
    const float limit = std::fma(1.f - fraction, l.low_speed_change, fraction * l.high_speed_change);
    const bool below_lower = change < -limit;
    if (change > limit) change = limit;
    if (below_lower) change = -limit;
    if (absolute_body_speed + change > l.maximum_pushable_speed) {
        const float remaining = l.maximum_pushable_speed - absolute_body_speed;
        change = remaining >= 0.f ? remaining : 0.f;
    }
    return change;
}

} // namespace skate3::viewer::reference
