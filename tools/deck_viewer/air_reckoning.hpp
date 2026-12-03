#pragma once
// The air reckoning for the deck viewer, ported from the Rust reference (read
// only), same arithmetic policy as riding_reference.hpp (exact IEEE reciprocal /
// reciprocal-square-root stand-ins, std::fma exactly where the reference uses
// mul_add, constants as their hex words, round_ties_even -> std::nearbyint):
//   air_reckoning_update  skate-core air/reckoning/mod.rs update
//                         (Reckoning::UpdateAirStates 82D8DBD8)
//   air_reckoning_plant   skate-core air/reckoning/mod.rs update_plant (82D8E1C0)
//   limit_angle           skate-core air/reckoning/math.rs (82BD3E78)
//   rotate_heading        skate-core air/reckoning/math.rs (82D8DFD4..E0B0)
//   BodySpin              skate-core air/body_spin.rs (BodySpin::Update 82D8BF58,
//                         history scan 82D8C2D8; ground caller 82D8C8F0)
//   body_flip_update      skate-core air/body_flip.rs (UpdateBodyFlip 82D8EC70)
//   AirState              skate-core air/reckoning/data.rs (Reckoning 1568..1597)
//   calculate_flipped_transform  skate-core riding/reckoning_frames.rs
//                         calculate_transform 82D8D688 with the body-flip
//                         composition (1008) and the rigid inverse (944)
//   AirPhaseSettings / air_phase_reckoning_inputs
//                         skate-game physics/air_phase.rs advance (82D346C0) and
//                         air_phase/input.rs AirSettings (physics_airstates)
// Settings: skate-game physics/air_reckoning/settings.rs class/field names
// (physics_reckoning, physics_bodyspin, physics_mode easy..test). Verified word
// for word against the reference (CTest air_reckoning_vs_rust).
#include "riding_reference.hpp"
#include "skeleton_root.hpp"
#include <optional>

namespace skate3::viewer::reference {

// ---- air/reckoning/math.rs and reckoning_frames.rs four-lane operations ----
// (riding_reference.hpp's cross / normalize clear W; these keep every lane.)
inline V4 cross4(const V4& a, const V4& b) {
    return {std::fma(-a[2], b[1], a[1] * b[2]), std::fma(-a[0], b[2], a[2] * b[0]), std::fma(-a[1], b[0], a[0] * b[1]),
            std::fma(-a[3], b[3], a[3] * b[3])};
}
inline V4 scale4(const V4& v, float s) { return {v[0] * s, v[1] * s, v[2] * s, v[3] * s}; }
inline V4 normalize4(const V4& v) { return scale4(v, inverse_length_squared(dot3(v, v), 2)); }
inline V4 normalize_safe4(const V4& v, const V4& fallback) {
    const float squared = dot3(v, v);
    const float inverse = inverse_length_squared(squared, 2);
    const float magnitude = squared == 0.f ? 0.f : squared * inverse;
    return magnitude > bits(0x358637BDu) ? scale4(v, inverse) : fallback;
}
inline V4 lanes3(const V4& v) { return {v[0], v[1], v[2], 0.f}; } // Vector3 <-> lanes()

// 82BD3E78. Keeps the source's original endpoint operands and the target's
// magnitude; the parallel-axis branch returns the target as is.
inline V4 limit_angle(const V4& target, const V4& from, float maximum) {
    const V4 normalized_from = normalize_safe4(from, V4{});
    const V4 normalized_target = normalize_safe4(target, V4{});
    const V4 axis = cross4(normalized_target, normalized_from);
    const float cosine = std::fmin(std::fmax(dot3(normalized_target, normalized_from), -1.f), 1.f);
    const float angle = native_acos(cosine);
    // floor(angle / tau + .5), unlike the caller's fraction wrap.
    const float turns = std::floor(std::fma(angle, bits(0x3E22F983u), 0.5f));
    const float closest_angle = std::fma(-turns, bits(0x40C90FDBu), angle);
    if (std::fabs(closest_angle) < maximum || dot3(axis, axis) < bits(0x37800000u)) return target;
    const V4 unit_axis = normalize4(axis);
    const auto [sin, cos] = sin_cos(-maximum * 0.5f);
    const V4 q = scale4(unit_axis, sin);
    const V4 first = cross4(q, from);
    V4 intermediate{};
    for (std::size_t i = 0; i < 4; ++i) intermediate[i] = std::fma(cos, from[i], first[i]);
    const V4 second = cross4(q, intermediate);
    V4 rotated{};
    for (std::size_t i = 0; i < 4; ++i) rotated[i] = std::fma(second[i], 2.f, from[i]);
    return scale4(rotated, length(target));
}

// Rodrigues columns of 822FB890: the native permute repeats each column's X in W.
inline std::array<V4, 3> rotation_columns(const V4& axis, float angle) {
    const float x = axis[0], y = axis[1], z = axis[2];
    const auto [s, c] = sin_cos(angle);
    const float t = 1.f - c;
    const float tx = t * x, ty = t * y, tz = t * z;
    const float sx = s * x, sy = s * y, sz = s * z;
    const float xx = std::fma(tx, x, c);
    const float yx = ty * x - sz;
    const float zx = std::fma(tz, x, sy);
    return {{{xx, std::fma(tx, y, sz), tx * z - sy, xx},
             {yx, std::fma(ty, y, c), std::fma(ty, z, sx), yx},
             {zx, tz * y - sx, std::fma(tz, z, c), zx}}};
}
// 82D8DFD4..E0B0: the columns applied with X, Y, Z ordered fused steps.
inline V4 rotate_heading(const V4& heading, const V4& up, float angle) {
    const auto columns = rotation_columns(up, angle);
    V4 out{};
    for (std::size_t i = 0; i < 4; ++i) {
        const float first = columns[0][i] * heading[0];
        const float second = std::fma(columns[1][i], heading[1], first);
        out[i] = std::fma(columns[2][i], heading[2], second);
    }
    return out;
}

// riding/reckoning_frames.rs calculate_transform 82D8D688, complete: four-lane
// cross products and normalization, system = body flip (1008) x unflipped, the
// rigid inverse (944). ReckoningFrames::calculate_transform keeps the ground
// path's identity-flip form (bit-identical ground behaviour of the viewer).
inline void calculate_flipped_transform(ReckoningFrames& f, const V4& up, const V4& ground_normal) {
    const V4 right = cross4(up, f.heading);
    const V4 forward = cross4(right, up);
    f.heading = normalize4(forward);
    f.system[0] = normalize4(right);
    f.system[1] = up;
    f.system[2] = f.heading;
    f.unflipped = f.system;
    f.system = compose_affine(f.body_flip, f.system);
    f.inverse_system = inverse_rigid(f.system);
    const V4 ground_right = cross4(ground_normal, f.heading);
    const V4 ground_forward = cross4(ground_right, ground_normal);
    f.ground[0] = normalize4(ground_right);
    f.ground[1] = ground_normal;
    f.ground[2] = normalize4(ground_forward);
}

// ---- air/body_spin.rs ----
// Native bytes +0..176 (the unused +136 word and the mode-byte padding kept).
struct BodySpinState {
    std::array<std::uint32_t, 44> words{}; // 82D8DA98..DAE0 zeroes every scalar and history entry
    float get(std::size_t offset) const { return std::bit_cast<float>(words[offset / 4]); }
    void set(std::size_t offset, float value) { words[offset / 4] = std::bit_cast<std::uint32_t>(value); }
    float speed() const { return get(140); } // +140, read by UpdateAirStates after BodySpin::Update
};
// Native cached inputs +176/+180, seven curves (+184..+664) and 830BD300.
struct BodySpinSettings {
    float derivative_floor{}, acceleration_limit{};
    std::array<PointGraph<8>, 7> curves{};
    V4 input_fade_threshold{};
};
namespace body_spin_detail {
inline float step() { return bits(0x3C888889u); } // 820849C8, fixed in these functions
inline float select(float test, float nonnegative, float negative) { return test >= 0.f ? nonnegative : negative; }
inline float native_clamp(float value, float lower, float upper) {
    const float bounded = select(lower - value, lower, value);
    return select(upper - bounded, bounded, upper);
}
inline void update_input(BodySpinState& s, float input, float auto_spin, std::uint8_t mode) {
    const float delta = input - s.get(120);
    const float derivative = std::fma(delta, 1.5f, s.get(124) * 0.f);
    s.set(164, auto_spin);
    s.set(120, input);
    s.words[43] = (s.words[43] & 0x00FF'FFFFu) | (static_cast<std::uint32_t>(mode) << 24);
    s.set(124, derivative);
    float filtered = derivative * input > 0.1f ? derivative : 0.f;
    filtered = native_clamp(filtered, -1.f, 1.f);
    s.set(128, filtered);
    const std::uint32_t index = s.words[42];
    s.set(static_cast<std::size_t>(index) * 4, filtered);
    s.words[42] = (index + 1) % 30;
}
inline void finish_ground(BodySpinState& s, float input) {
    s.set(152, 0.f);
    s.set(144, 0.f);
    s.set(140, 0.f);
    s.set(132, std::fma(s.get(132), 0.8f, input * 0.2f));
}
// 82D8C2D8: the 29 entries before the write position, newest at minus one step.
inline void calculate_history_derivative(BodySpinState& s, const PointGraph<8>& graph) {
    const std::uint32_t end = s.words[42];
    std::uint32_t index = (end + 29) % 30;
    float time = 0.f, peak = 0.f;
    s.set(148, 0.f);
    s.set(156, 0.f);
    while (index != end) {
        time -= step();
        const float candidate = graph.evaluate(time) * s.get(static_cast<std::size_t>(index) * 4);
        if (std::fabs(candidate) > std::fabs(peak)) {
            peak = candidate;
            s.set(156, time);
        }
        index = (index + 29) % 30;
    }
    s.set(148, peak);
}
inline void update_air(BodySpinState& s, const BodySpinSettings& settings, float input, float auto_spin, std::uint8_t mode) {
    const std::size_t alternate = mode == 0 ? 1 : 0;
    if (s.get(152) == 0.f) calculate_history_derivative(s, settings.curves[3 + alternate]);
    const float time = s.get(152);
    const float normal_acceleration = settings.curves[alternate].evaluate(time);
    const float auto_acceleration = settings.curves[2].evaluate(time);
    const float derivative_gain = settings.curves[3 + alternate].evaluate(time);
    const float candidate = derivative_gain * s.get(128);
    if (std::fabs(candidate) > std::fabs(s.get(148))) {
        s.set(148, candidate);
        s.set(156, time);
    }
    const float next_time = time + step();
    s.set(152, next_time);
    // vcmpgtfp128. with the CR6 all-lanes test, not a scalar dead zone.
    const float magnitude = std::fabs(s.get(120));
    bool all = true;
    for (const float v : settings.input_fade_threshold) all = all && v > magnitude;
    if (all) {
        const float faded = s.get(132) * 0.96f;
        s.set(132, faded);
        s.set(120, faded);
    } else {
        s.set(132, std::fma(s.get(132), 0.8f, input * 0.2f));
    }
    const float proportional = settings.curves[5 + alternate].evaluate(next_time) * s.get(120);
    s.set(144, proportional);
    if (proportional * s.get(148) < 0.f) s.set(148, 0.f);
    const float weight = std::fma(std::fabs(s.get(148)), 1.f - settings.derivative_floor, settings.derivative_floor);
    float target = -(weight * proportional);
    float acceleration = normal_acceleration;
    const float old_speed = s.get(140);
    if (std::fabs(auto_spin) > bits(0x37800000u) && (old_speed * auto_spin > 0.f || std::fabs(old_speed) < 0.02f)) {
        acceleration = auto_acceleration;
        target = native_clamp(auto_spin, -2.f, 2.f);
    }
    const float limited = select(settings.acceleration_limit - acceleration, acceleration, settings.acceleration_limit);
    const float lower = old_speed > 0.f ? -limited : -acceleration;
    const float upper = old_speed > 0.f ? acceleration : limited;
    const float change = native_clamp(target - old_speed, lower, upper);
    const float speed = old_speed + change;
    s.set(140, speed);
    s.set(160, (target - speed) - change); // both subtractions at 82D8C27C..284
}
} // namespace body_spin_detail
// BodySpin::Update 82D8BF58 (registers f1/f2/r6/r7, mode byte published).
inline void body_spin_update(BodySpinState& s, const BodySpinSettings& settings, float input, float auto_spin, bool in_air,
                             std::uint8_t mode) {
    body_spin_detail::update_input(s, input, auto_spin, mode);
    if (!in_air) {
        body_spin_detail::finish_ground(s, input);
        return;
    }
    body_spin_detail::update_air(s, settings, input, auto_spin, mode);
}
// Ground caller 82D8C8F0: auto spin 0, not in air, mode 0 (no airborne curves).
inline void body_spin_update_ground(BodySpinState& s, float input) {
    body_spin_detail::update_input(s, input, 0.f, 0);
    body_spin_detail::finish_ground(s, input);
}

// ---- air/body_flip.rs ----
struct BodyFlipState {
    float angle{}, speed{}, requested_speed{}; // Reckoning +1584, +1588, +1592
    Frame spin_transform = kIdentity;          // +1072
    Frame combined_transform = kIdentity;      // +1008
};
// Attrib::GetAttributePointer results (82B72420); absent -> the live 830D0850 value.
struct BodyFlipSettings {
    std::optional<float> smoothing;     // 26E7322CCDC3FE23 FlipSpeedSmoothingFactor
    std::optional<float> maximum_speed; // 3D95C06DC6E3A002 FlipMaxSpeed
    std::optional<float> spin_scale;    // 89763E47712871C3 FlipBodySpinScalar
    float missing_attribute_value{};
};
struct BodyFlipInput {
    float requested_speed{};
    float spin_angle{}; // Reckoning +1568
    V4 normal{};        // +1152
    V4 flip_axis{};     // +1232
    float timestep{};   // Processed +2604 (non-perfect branch only)
    bool perfect_body_flips{};
};
inline Frame body_flip_rotation(const V4& axis, float angle) {
    const auto c = rotation_columns(axis, angle);
    return {c[0], c[1], c[2], V4{}};
}
// UpdateBodyFlip 82D8EC70.
inline void body_flip_update(BodyFlipState& state, const BodyFlipSettings& settings, const BodyFlipInput& input) {
    const float fallback = settings.missing_attribute_value;
    const float smoothing = settings.smoothing.value_or(fallback);
    const float maximum = settings.maximum_speed.value_or(fallback);
    const float spin_scale = settings.spin_scale.value_or(fallback);
    const auto clamp = [](float value, float lower, float upper) {
        const float bounded = lower - value >= 0.f ? lower : value;
        return upper - bounded >= 0.f ? bounded : upper;
    };
    state.requested_speed = input.requested_speed;
    float speed = std::fma(input.requested_speed - state.speed, smoothing, state.speed);
    if (input.perfect_body_flips) {
        const float full_turn = bits(0x40C90FDBu);
        const float remaining_rate = (full_turn - std::fabs(state.angle)) * 12.f;
        const float sign = speed > 0.f ? 1.f : -1.f;
        if (!(std::fabs(speed) < remaining_rate)) speed = sign * remaining_rate;
        state.angle = clamp(std::fma(speed, bits(0x3C888889u), state.angle), -full_turn, full_turn);
    } else {
        speed = clamp(speed, -maximum, maximum);
        state.angle = std::fma(input.timestep, speed, state.angle);
    }
    state.speed = speed;
    state.spin_transform = body_flip_rotation(input.normal, input.spin_angle * spin_scale);
    // The native zero-angle branch leaves +1008 untouched.
    if (state.angle != 0.f) {
        const Frame flip = body_flip_rotation(input.flip_axis, state.angle);
        const Frame spin = state.spin_transform;
        for (std::size_t col = 0; col < 4; ++col)
            for (std::size_t lane = 0; lane < 4; ++lane) {
                const float first = col == 3 ? std::fma(spin[col][0], flip[0][lane], flip[3][lane]) : spin[col][0] * flip[0][lane];
                const float second = std::fma(spin[col][1], flip[1][lane], first);
                state.combined_transform[col][lane] = std::fma(spin[col][2], flip[2][lane], second);
            }
    }
}

// ---- air/reckoning/data.rs ----
struct AirState {
    float spin_angle{}, spin_speed{}; // 1568 / 1572, shared with Ground entry and PhysicsAir exit
    float secondary_lean_angle{};     // 1580, cleared by UpdateAirStates
    float flip_angle{}, flip_speed{}, flip_requested_speed{};
    Frame spin_transform = kIdentity; // 1072 (1008 lives in ReckoningFrames::body_flip)
    V4 flip_axis{1.f, 0.f, 0.f, 0.f}; // 1232 / 1596 (BeginBodyFlip 82D8EAB0, KnownAir)
    bool flip_active{}, flip_side{};  // published as Air 441 / 445 (82DB70D0)
    // Ground entry 82D37538 / PhysicsAir exit 82D346A0 reset exactly this pair.
    void reset_spin() { spin_angle = spin_speed = 0.f; }
};
struct PhysicsModeFlags {
    bool easy_body_spins{}, perfect_body_flips{}; // physics_mode layout 108 / 28
};
struct AirReckoningSettings {
    V4 ground_normal_smoothing{};
    PointGraph<8> max_up_angle_delta, tilt_vs_rotation, tilt_vs_slope;
    BodySpinSettings body_spin;
    BodyFlipSettings body_flip;
    std::array<PhysicsModeFlags, 5> modes{}; // physics_mode easy, normal, hardcore, motorized, test (82DB1B08..1B78)
    // ==== Realistic Mod ==== HOST: x the air states' body spin speed (Reckoning1572) the heading turns by; 1 = TU3 (untouched)
    float host_spin_scale{1.f};
    // skate-game physics/air_reckoning/settings.rs (physics_reckoning 7CE1B6B581709C6F,
    // physics_bodyspin 05EC9CB03A5B2EEE).
    static AirReckoningSettings load(const anim::StockCollections& d) {
        AirReckoningSettings s;
        s.ground_normal_smoothing = floats<4>(d, "physics_reckoning", "default", "GroundNormalSmoothing");
        s.max_up_angle_delta = graph20(d, "physics_reckoning", "Air_MaxUpVectAngleDelta");
        s.tilt_vs_rotation = graph16(d, "physics_reckoning", "TiltVsRotAir");
        s.tilt_vs_slope = graph16(d, "physics_reckoning", "TiltVsSlopeAir");
        s.body_spin.derivative_floor = d.real("physics_bodyspin", "default", "MinDerivativeScalar");
        s.body_spin.acceleration_limit = d.real("physics_bodyspin", "default", "MaxDeltaOppositeDirection");
        // 82D8BE38 copies layouts 160, 240, 320, 480, 400, 80, 0.
        const char* curves[7] = {"Hash_BEA30B5DC6AFF26A", "MaxDeltaVsTime", "MaxDeltaForAutoVsTime", "Hash_3974F0228331EB22",
                                 "DerivativeBodySpinVsTime", "Hash_D7C6855B7814D048", "PropBodySpinVsTime"};
        for (std::size_t i = 0; i < 7; ++i) s.body_spin.curves[i] = graph20(d, "physics_bodyspin", curves[i]);
        s.body_spin.input_fade_threshold = {bits(0x37800000u), bits(0x37800000u), bits(0x37800000u), bits(0x37800000u)}; // 82F82690 splat of 821647E0
        s.body_flip.smoothing = d.real("physics_reckoning", "default", "FlipSpeedSmoothingFactor");
        s.body_flip.maximum_speed = d.real("physics_reckoning", "default", "FlipMaxSpeed");
        s.body_flip.spin_scale = d.real("physics_reckoning", "default", "FlipBodySpinScalar");
        s.body_flip.missing_attribute_value = 0.f; // all three are mandatory in this loader
        const char* modes[5] = {"easy", "normal", "hardcore", "motorized", "test"};
        for (std::size_t i = 0; i < 5; ++i)
            s.modes[i] = {d.boolean("physics_mode", modes[i], "EasyBodySpins"), d.boolean("physics_mode", modes[i], "PerfectBodyFlips")};
        return s;
    }
};
struct AirReckoningInput {
    V4 landing_normal{};
    float normal_blend{}, target_spin{}, flip_request{};
    V4 com_to_deck{};               // Processed752 (Skeleton COM-to-deck)
    float timestep{};               // Processed2604
    float physical_body_spin{};     // Processed2812, PhysBodySpin attribute
    float grind_adjusted_body_spin{}; // Processed2644 (used only with 2484 bit 15)
    bool additive_spin{};           // Processed2484 bit 15
    bool direct_spin{};             // Processed2472 bit 28
    bool reverse_stance{};          // Processed2468 bit 20
    bool easy_body_spins{}, perfect_body_flips{}; // selected physics_mode
};

// Reckoning::UpdateAirStates 82D8DBD8 on the shared ground filters and frames.
inline void air_reckoning_update(GroundOrientation& orientation, ReckoningFrames& frames, BodySpinState& body_spin, AirState& state,
                                 const AirReckoningSettings& settings, const AirReckoningInput& input) {
    const V4 old_up = lanes3(orientation.up);
    orientation.dynamic_up = orientation.up;
    frames.target_lean_angle = 0.f;
    state.secondary_lean_angle = 0.f;
    // Reckoning+1580 is one float: the air states' secondary lean (zeroed at 82D8DC24) is the ground update's blend
    // accumulator (82D8C8F0: lfs 0x62C 82D8CDA8, stfs 0x62C 82D8CDF0), so the first ground tick after air ramps from 0.
    if (!::skate3::viewer::reference::rust_parity::keep_ground_blend_in_air) orientation.ground_blend = 0.f;
    const V4 ground_normal = orientation.ground_filter.update(settings.ground_normal_smoothing, input.landing_normal);
    orientation.ground_normal = lanes3(ground_normal);
    if (input.additive_spin) {
        state.spin_speed = input.grind_adjusted_body_spin + input.target_spin;
    } else if (input.direct_spin) {
        state.spin_speed = input.target_spin;
    } else {
        body_spin_update(body_spin, settings.body_spin, input.physical_body_spin, input.target_spin, true,
                         static_cast<std::uint8_t>(input.easy_body_spins ? 1 : 0));
        state.spin_speed = body_spin.speed();
    }
    if (settings.host_spin_scale != 1.f) state.spin_speed *= settings.host_spin_scale; // ==== Realistic Mod ==== Air Spin Speed
    state.spin_angle = std::fma(state.spin_speed, bits(0x3C888889u), state.spin_angle);
    if (state.flip_active) {
        // A call-boundary view, not a second retained owner of 1008.
        BodyFlipState flip{state.flip_angle, state.flip_speed, state.flip_requested_speed, state.spin_transform, frames.body_flip};
        body_flip_update(flip, settings.body_flip,
                         {input.flip_request, state.spin_angle, old_up, state.flip_axis, input.timestep, input.perfect_body_flips});
        state.flip_angle = flip.angle;
        state.flip_speed = flip.speed;
        state.flip_requested_speed = flip.requested_speed;
        state.spin_transform = flip.spin_transform;
        frames.body_flip = flip.combined_transform;
    }
    const float wrapped = wrap_fraction(angle_between(old_up, ground_normal));
    const float maximum = wrapped * input.normal_blend;
    V4 target = ground_normal;
    if (std::fabs(wrapped) >= bits(0x40C8F61Eu))
        target = std::fabs(old_up[1]) < bits(0x3F7D70A4u) ? V4{0.f, 1.f, 0.f, 0.f} : V4{1.f, 0.f, 0.f, 0.f};
    const V4 candidate = normalize4(limit_angle(target, old_up, maximum));
    const float max_delta = settings.max_up_angle_delta.evaluate(length(input.com_to_deck));
    const V4 selected = std::fabs(wrap_fraction(angle_between(candidate, old_up))) > max_delta ? limit_angle(candidate, old_up, max_delta) : candidate;
    const V4 up = normalize_safe4(selected, old_up);
    orientation.up_velocity = {up[0] - old_up[0], up[1] - old_up[1], up[2] - old_up[2], 0.f};
    orientation.up = lanes3(up);
    orientation.target = orientation.up;
    if (!state.flip_active) frames.heading = rotate_heading(frames.heading, up, input.timestep * state.spin_speed);
    // 82D8C868: histories advance with the retained control words, then the
    // chosen up is published into each current-position slot.
    orientation.slow_filter.filter(up);
    orientation.fast_filter.filter(up);
    orientation.slow_filter.publish_current(up);
    orientation.fast_filter.publish_current(up);
    calculate_flipped_transform(frames, up, ground_normal);
    frames.calculate_tilt(input.reverse_stance, settings.tilt_vs_rotation, settings.tilt_vs_slope);
}

// Handplant Reckoning 82D8E1C0 (the ordinary persistent normal filters).
inline void air_reckoning_plant(GroundOrientation& orientation, ReckoningFrames& frames, BodySpinState& body_spin, AirState& state,
                                const AirReckoningSettings& settings, const V4& plant_up, const V4& heading, bool reverse) {
    frames.heading = heading;
    body_spin_update(body_spin, settings.body_spin, 0.f, 0.f, true, 0);
    const V4 previous = lanes3(orientation.up);
    orientation.dynamic_up = orientation.up;
    frames.target_lean_angle = 0.f;
    state.secondary_lean_angle = 0.f;
    if (!::skate3::viewer::reference::rust_parity::keep_ground_blend_in_air) orientation.ground_blend = 0.f; // Reckoning+1580 (82D8E234), the ground blend accumulator (see air_reckoning_update)
    const V4 normal = normalize4(orientation.ground_filter.update(settings.ground_normal_smoothing, plant_up));
    orientation.ground_normal = lanes3(normal);
    const V4 up = normalize_safe4(limit_angle(normal, previous, 1.f), previous);
    orientation.up_velocity = {up[0] - previous[0], up[1] - previous[1], up[2] - previous[2], 0.f};
    orientation.up = lanes3(up);
    orientation.target = orientation.up;
    orientation.slow_filter.filter(up);
    orientation.fast_filter.filter(up);
    orientation.slow_filter.publish_current(up);
    orientation.fast_filter.publish_current(up);
    calculate_flipped_transform(frames, up, normal);
    frames.calculate_tilt(reverse, settings.tilt_vs_rotation, settings.tilt_vs_slope);
}

// ---- skate-game physics/air_phase.rs: the PhysicsAir caller's reckoning inputs ----
struct AirPhaseSettings {
    PointGraph<8> body_spin_over_time_320;  // BodySpinInputFilter
    float landing_normal_blend_388{};       // SpeedToAlignToGround_PhysAir
    float body_spin_scale_428{};            // MaxSpinSpeed (degrees / s)
    float landing_normal_angle_limit_444{}; // DontAlignAnglePhysicsAir
    static AirPhaseSettings load(const anim::StockCollections& d) {
        const char* c = "physics_airstates";
        AirPhaseSettings s;
        s.body_spin_over_time_320 = graph16(d, c, "BodySpinInputFilter");
        s.landing_normal_blend_388 = d.real(c, "default", "SpeedToAlignToGround_PhysAir");
        s.body_spin_scale_428 = d.real(c, "default", "MaxSpinSpeed");
        s.landing_normal_angle_limit_444 = d.real(c, "default", "DontAlignAnglePhysicsAir");
        return s;
    }
};
struct AirPhaseReckoningInputs {
    V4 landing_normal{};
    float normal_blend{}, target_spin{};
};
// 82D346C0: the trajectory selector's suggested normal (else the current
// landing normal 1152 = reckoning up), the blend gate (0 on the state's first
// tick, Processed2664 <= 0) and the input spin target. flip_request is 0 here.
inline AirPhaseReckoningInputs air_phase_reckoning_inputs(const AirPhaseSettings& s, const V4& current_landing_normal,
                                                          const std::optional<V4>& suggested_normal, float state_timer_2664,
                                                          float body_spin_input_2640, float time_in_state) {
    const V4 normal = suggested_normal.value_or(current_landing_normal);
    float blend = wrap_fraction(angle_between(normal, current_landing_normal)) <= s.landing_normal_angle_limit_444 ? s.landing_normal_blend_388 : 0.f;
    if (state_timer_2664 <= 0.f) blend = 0.f;
    const float spin = (body_spin_input_2640 * s.body_spin_scale_428) * bits(0x3C8EFA35u);
    return {normal, blend, s.body_spin_over_time_320.evaluate(time_in_state * 2.f) * spin};
}

} // namespace skate3::viewer::reference
