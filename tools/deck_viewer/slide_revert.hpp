#pragma once
// TU3 SlideGround 101 (power slide) and RevertGround 102 for the deck viewer, ported
// from the Rust reference (read only) with the arithmetic policy of ground_riding.hpp
// (exact IEEE reciprocal / reciprocal-square-root stand-ins with the recovered
// refinements, std::fma exactly where the reference uses mul_add, operation order and
// hex literals kept, every lane the reference computes):
//   revert          skate-game physics/revert_state.rs: RevertGround vtable 82327330 (Enter
//                   82D43488, Update 82D43518, the remaining-angle correction 82D43800, empty
//                   Exit, Fill 82D43B10 -> State66, Ground Post 82D4C070); stock layout
//                   018E8A2E5028AB3F
//   revert pumping  skate-game physics/ground_runtime/pumping.rs update_revert (82D435FC..36A0:
//                   skate-core riding/pumping/controller.rs Update with the processed timestep,
//                   the deck-to-reckoning-up angle, Processed2472 bit 16)
//   slide           skate-core player/slide_state/{mod,forces}.rs (PhysicsSlideGround 101, vtable
//                   823285B4: Enter 82D3A700, Exit 82D3A828, the angular correction
//                   82D3AB14..AE4C and the sliding force 82D925E0) and skate-game
//                   physics/slide_state{,/settings,/update}.rs (stock bindings 82D94EC8..4F48,
//                   82D3AB30 / AD3C / AE68; UpdateSkateboard 82D3A900 composition, Fill 82D3B010)
// The viewer glue (main.cpp `==== slide/revert ====`) supplies the lab services in the
// reference order; the steering prefix of 82D3A900 (SteeringTilt 82D92440 on the Slide
// state's own 2640 / 2644 pair, then the truck targets) and the revert pumping run in the
// graph skater, which owns the steering and pumping state (graph_skater.cpp).
#include "ground_riding.hpp"
#include "steering.hpp"
#include <array>
#include <cstdint>
#include <utility>

namespace skate3::viewer::reference::slide_revert {

namespace gr = ground;

// ---------------------------------------------------------------- lane helpers (all four lanes, as the reference)
namespace lanes {
inline V4 scale(const V4& v, float s) { return {v[0] * s, v[1] * s, v[2] * s, v[3] * s}; }
inline V4 madd(const V4& v, float s, const V4& b) {
    return {std::fma(v[0], s, b[0]), std::fma(v[1], s, b[1]), std::fma(v[2], s, b[2]), std::fma(v[3], s, b[3])};
}
inline V4 negate(const V4& v) { return {-v[0], -v[1], -v[2], -v[3]}; }
// forces.rs reject: v - n (v . n), the plain native_arithmetic dot3.
inline V4 reject(const V4& v, const V4& n) {
    const float d = dot3(v, n);
    return {v[0] - n[0] * d, v[1] - n[1] * d, v[2] - n[2] * d, v[3] - n[3] * d};
}
// forces.rs cross: the fused native cross product, lane 3 included.
inline V4 cross(const V4& a, const V4& b) {
    return {std::fma(-a[2], b[1], a[1] * b[2]), std::fma(-a[0], b[2], a[2] * b[0]), std::fma(-a[1], b[0], a[0] * b[1]),
            std::fma(-a[3], b[3], a[3] * b[3])};
}
// forces.rs normalize: two refinements, no epsilon.
inline V4 normalize(const V4& v) { return scale(v, inverse_length_squared(dot3(v, v), 2)); }
// forces.rs normalize_safe (830BD350 on the length).
inline V4 normalize_safe(const V4& v) {
    const float d = dot3(v, v);
    const float inverse = inverse_length_squared(d, 2);
    const float length = d == 0.f ? 0.f : d * inverse;
    return length > bits(0x358637BDu) ? scale(v, inverse) : V4{};
}
inline V4 xyz(const V4& v) { return {v[0], v[1], v[2], 0.f}; }
// trigonometry.rs cos (TU3 82473930: one turn reduction, the even power tree).
inline float cos(float angle) {
    const float turns = std::nearbyint(angle * bits(0x3E22F983u));
    const float x = std::fma(-bits(0x40C90FDBu), turns, angle);
    const float x2 = x * x, x4 = x2 * x2, x6 = x4 * x2, x8 = x4 * x4, x10 = x6 * x4, x12 = x6 * x6, x14 = x8 * x6;
    const float x16 = x8 * x8, x18 = x10 * x8, x22 = x12 * x10, x20 = x10 * x10;
    float value = std::fma(-0.5f, x2, 1.f);
    const std::pair<float, std::uint32_t> terms[] = {{x4, 0x3D2AAAABu},  {x6, 0xBAB60B61u},  {x8, 0x37D00D01u},  {x10, 0xB493F27Eu},
                                                     {x12, 0x310F76C8u}, {x14, 0xAD49CBA5u}, {x16, 0x29573F9Fu}, {x18, 0xA53413C3u},
                                                     {x20, 0x20F2A15Du}, {x22, 0x9C8671CBu}};
    for (const auto& [power, coefficient] : terms) value = std::fma(bits(coefficient), power, value);
    return value;
}
// trigonometry.rs sin (TU3 vector sine 824531C8).
inline float sin(float angle) { return anim::input::native_sin(angle); }
} // namespace lanes

// eight-point PointNegGraphData8 of a keyed collection (slide_state/settings.rs curve: words::<20>).
inline PointGraph<8> curve20(const anim::StockCollections& d, const char* c, const char* k, const char* f) {
    const auto w = d.words<20>(c, k, f);
    PointGraph<8> g;
    for (std::size_t i = 0; i < 8; ++i) { g.x[i] = bits(w[4 + i]); g.y[i] = bits(w[12 + i]); }
    return g;
}

// ================================================================ RevertGround 102 (revert_state.rs)
// revert_state.rs dot: the fused order fma(a2, b2, fma(a1, b1, a0 b0)).
inline float revert_dot(const V4& a, const V4& b) { return std::fma(a[2], b[2], std::fma(a[1], b[1], a[0] * b[0])); }

struct RevertSettings { // RevertState::load, class Hash_018E8A2E5028AB3F / default
    PointGraph<8> speed;     // Hash_DAA990E803A782A1 (PointNegGraphData8)
    PointGraph<4> tolerance; // Hash_3387562E9BEA0AF6 (four header floats, x[4], y[4])
    float gain{};            // Hash_0E5B939FD4ECDBAA
    float delay{};           // Hash_6BF6544475D2A5AD
    float duration{};        // Hash_035D9805EB9E2EE2
    static RevertSettings load(const anim::StockCollections& d) {
        const char* c = "Hash_018E8A2E5028AB3F";
        const auto a = d.words<20>(c, "default", "Hash_DAA990E803A782A1");
        const auto b = d.words<12>(c, "default", "Hash_3387562E9BEA0AF6");
        RevertSettings s;
        for (std::size_t i = 0; i < 8; ++i) { s.speed.x[i] = bits(a[4 + i]); s.speed.y[i] = bits(a[12 + i]); }
        for (std::size_t i = 0; i < 4; ++i) { s.tolerance.x[i] = bits(b[4 + i]); s.tolerance.y[i] = bits(b[8 + i]); }
        s.gain = d.real(c, "default", "Hash_0E5B939FD4ECDBAA");
        s.delay = d.real(c, "default", "Hash_6BF6544475D2A5AD");
        s.duration = d.real(c, "default", "Hash_035D9805EB9E2EE2");
        return s;
    }
};

struct RevertState {
    float direction{};          // Processed2744 at Enter (the RevertDir attribute, +-1)
    float travel_sign{1.f};
    V4 velocity{};              // Processed400 captured after the delay
    float elapsed{};
    bool captured{};
    bool active{};              // Fill 82D43B10 -> State66 (Processed2472 bit 21 next tick)
    // Enter 82D43488 (the state part; the caller disables the board animation and runs the
    // wipeout ground entry).
    void enter(float direction_2744) {
        direction = direction_2744;
        velocity = {};
        elapsed = 0.f;
        captured = false;
        active = true;
    }
    // Update 82D43518 prefix: the delayed velocity capture and its travel sign.
    void capture(const RevertSettings& s, const V4& velocity_400, const V4& deck_z_96) {
        if (!captured && elapsed >= s.delay) {
            captured = true;
            velocity = velocity_400;
            travel_sign = revert_dot(velocity, deck_z_96) > 0.f ? -1.f : 1.f;
        }
    }
    // 82D43800: the directed remaining angle, the stock speed curve and the rate damping.
    V4 correction(const RevertSettings& s, const V4& forward, const V4& normal, const V4& angular) {
        if (!captured) return {};
        const V4 desired = lanes::scale(forward, travel_sign);
        // The two native self-scaled projections 82D438B4..D0 (x - x (v . n)).
        const auto project = [&](const V4& v) {
            const float d = revert_dot(v, normal);
            return V4{v[0] - v[0] * d, v[1] - v[1] * d, v[2] - v[2] * d, v[3] - v[3] * d};
        };
        const V4 from = project(velocity), to = project(desired);
        if (revert_dot(from, from) * revert_dot(to, to) <= bits(0x37800000u)) return {};
        const auto normalize = [](const V4& v) {
            const float length = std::sqrt(revert_dot(v, v));
            return V4{v[0] / length, v[1] / length, v[2] / length, v[3] / length};
        };
        float angle = signed_angle(lanes::xyz(normalize(from)), lanes::xyz(normalize(to)), lanes::xyz(normal));
        const float pi = bits(0x40490FDBu), tau = bits(0x40C90FDBu);
        if (angle >= pi) angle -= tau; // 8258DB98 folds the helper's [0, 2 pi] output before the direction test
        if (angle * direction > 0.f) angle -= direction * tau;
        const float target = s.speed.evaluate(std::fabs(angle)) * direction;
        if (std::fabs(angle) < s.tolerance.evaluate(normal[1]) * bits(0x3C8EFA35u) || std::fabs(angle) > 4.5f) active = false;
        const float current = revert_dot(angular, normal);
        const float correction = current * target > 0.f && std::fabs(current) > std::fabs(target) ? 0.f : (target - current) * s.gain;
        return lanes::scale(normal, correction);
    }
    // Update suffix: elapsed += Processed2604, the duration ends the revert.
    void advance(const RevertSettings& s, float timestep_2604) {
        elapsed += timestep_2604;
        if (elapsed > s.duration) active = false;
    }
};

// pumping.rs update_revert's deck angle: |(|angle(deck Z, Reckoning up)|) - pi/2|, 0 with a balance.
inline float revert_pumping_deck_angle(float balance_2720, const V4& deck_z_96, const V4& reckoning_up) {
    if (balance_2720 != 0.f) return 0.f;
    return std::fabs(std::fabs(angle_between(lanes::xyz(deck_z_96), lanes::xyz(reckoning_up))) - bits(0x3FC90FDBu));
}

// The board part of Update 82D43518 after the reckoning, skeleton and pumping updates:
// correction 82D43800, AntiFlip 82D94190, CalcPumpForce 82D933D0 and CalcManualEffect
// 82C047F0 (powersliding false). The caller then, in order: zero linear drag on every
// board body (82C040F0(0)), 82C075B8 with `correction`, the manual displacement and
// `anti_flip`, and queues `pump` as tag 8; then RevertState::advance.
struct RevertBoardInput {
    V4 velocity_400{}, deck_z_96{}, normal_464{}, angular_720{};
    gr::AntiFlipInput anti_flip{};
    gr::PumpForceInput pump{};
    gr::manual::Input manual{};
};
struct RevertBoardOutput {
    V4 correction{}, anti_flip{};
    std::array<float, 8> pump{};
    gr::manual::Effect manual{};
};
template <class AngleBetween>
RevertBoardOutput revert_board(RevertState& state, const RevertSettings& s, const gr::AntiFlipSettings& anti_flip,
                               const gr::manual::Settings& manual_settings, const gr::manual::Mode& manual_mode,
                               gr::manual::State& manual, const RevertBoardInput& in, AngleBetween&& angle_between) {
    RevertBoardOutput out;
    state.capture(s, in.velocity_400, in.deck_z_96);
    out.correction = state.correction(s, in.deck_z_96, in.normal_464, in.angular_720);
    out.anti_flip = gr::anti_flip(anti_flip, in.anti_flip);
    out.pump = gr::pump_force(in.pump);
    gr::manual::Input manual_input = in.manual;
    manual_input.powersliding = false; // ground_settings.input default
    out.manual = gr::manual::calculate(manual, manual_settings, manual_mode, manual_input, angle_between);
    return out;
}

// ================================================================ SlideGround 101 (slide_state)
struct SlideSettings {
    PointGraph<8> input_remap, remap_vs_speed, force_vs_angle, force_vs_speed;
    float softest_wheel_force{}, softest_wheel_spin{}, angular_force{}, force_y_offset{};
};
struct SlideSurface {
    PointGraph<8> speed_to_force;
    float yaw_strength{}, yaw_damping{};
};
// slide_state/settings.rs SlideState::load (direct bindings 82D94EC8..4F48, 82D3AB30 / AD3C / AE68).
struct SlideStock {
    SlideSettings settings;
    std::array<SlideSurface, 5> surfaces{};                       // smooth, rough, slow, slippery, veryslow
    std::array<std::array<std::uint32_t, 3>, 5> materials{};      // static / dynamic friction, restitution words
    float manual_scalar{};                                        // physics_manual PowerSlideScalar
    static constexpr const char* surface_keys[5] = {"smooth", "rough", "slow", "slippery", "veryslow"};
    static SlideStock load(const anim::StockCollections& d) {
        SlideStock s;
        const auto word = [](float v) { return std::bit_cast<std::uint32_t>(v); };
        for (std::size_t i = 0; i < 5; ++i) {
            const char* key = surface_keys[i];
            s.surfaces[i].speed_to_force = curve20(d, "physics_surfaces", key, "Powerslide_SpeedToForce");
            s.surfaces[i].yaw_strength = d.real("physics_surfaces", key, "Powerslide_YawStrength");
            s.surfaces[i].yaw_damping = d.real("physics_surfaces", key, "Powerslide_YawDamping");
            s.materials[i] = {word(d.real("physics_surfaces", key, "WheelStaticFriction")),
                              word(d.real("physics_surfaces", key, "WheelDynamicFriction")),
                              word(d.real("physicswheels", "default", "WheelRestitution"))};
        }
        auto& t = s.settings;
        t.input_remap = curve20(d, "physics_slide", "default", "slide_input_remap");
        t.remap_vs_speed = curve20(d, "physics_slide", "default", "Hash_DE162591FD9D91D7");
        // Toolkit528 copies layout160; 608 copies layout80, not table order.
        t.force_vs_angle = curve20(d, "physics_slide", "default", "Hash_91282E2CC4252731");
        t.force_vs_speed = curve20(d, "physics_slide", "default", "Hash_2AD93E5ABA231D2");
        t.softest_wheel_force = d.real("physicswheels", "default", "SoftestWheelPowerslideFactor");
        t.softest_wheel_spin = d.real("physicswheels", "default", "SoftestWheelPowerslideSpinFactor");
        t.angular_force = d.real("physics_slide", "default", "AngularForceScalar");
        t.force_y_offset = d.real("physics_slide", "default", "PowerSlideForceYOffset");
        s.manual_scalar = d.real("physics_manual", "default", "PowerSlideScalar");
        return s;
    }
};

// slide_state/mod.rs SlideState.
struct SlideState {
    float start_speed{};
    float steering_push{1.f}; // the Slide state's own SteeringTilt 2640 / 2644 pair
    float damped_turn{};
    bool flag48{}, wall_riding{};
    void enter(float speed_2656) { // Enter 82D3A700 (state part)
        start_speed = speed_2656;
        exit();
    }
    void exit() { // Exit 82D3A828 (state part)
        flag48 = false;
        wall_riding = false;
        steering_push = 1.f;
        damped_turn = 0.f;
    }
};

struct SlideInput {
    V4 velocity{}, normal{}, side{}, effective_forward{}, reference_forward{}, angular_velocity{};
    float absolute_speed{}, surface_speed{}, slide{}, elapsed{}, wheel_hardness{};
};
// forces.rs angular_correction (82D3AB14..AE4C). No zero-velocity normalization fallback.
inline V4 angular_correction(const SlideSettings& s, const SlideSurface& surface, const SlideInput& p) {
    const float remap = s.input_remap.evaluate(std::fabs(p.slide));
    float age = p.elapsed - 0.5f;
    age = fsel(-age, 0.f, age);
    age = fsel(1.f - age, age, 1.f);
    const float weight = s.remap_vs_speed.evaluate(p.surface_speed) * age;
    const float pi = bits(0x40490FDBu);
    const float signed_remap = fsel(p.slide, remap, -remap);
    const float angle = std::fma(p.slide * pi, 1.f - weight, (signed_remap * pi) * weight);
    const V4 velocity = lanes::normalize(p.velocity);
    const V4 side = lanes::normalize(lanes::cross(p.normal, velocity));
    const V4 desired = lanes::madd(velocity, lanes::cos(angle), lanes::scale(side, lanes::sin(angle)));
    V4 error = lanes::cross(p.reference_forward, desired);
    if (dot3(p.reference_forward, desired) < 0.f) error = error[1] < 0.f ? lanes::negate(p.normal) : p.normal;
    const float strength = std::fma(1.f - s.softest_wheel_spin, p.wheel_hardness, s.softest_wheel_spin) * surface.yaw_strength;
    const V4 displacement = lanes::scale(lanes::madd(error, strength, lanes::scale(p.angular_velocity, surface.yaw_damping)), s.angular_force);
    return lanes::scale(p.normal, dot3(displacement, p.normal));
}
// forces.rs sliding_force (82D925E0, tag 9): the authored slip-angle response.
inline gr::QueuedForce sliding_force(const SlideSettings& s, const SlideSurface& surface, const SlideInput& p) {
    const V4 tangent = lanes::reject(p.velocity, p.normal);
    const V4 lateral = lanes::scale(p.side, dot3(tangent, p.side));
    const float response = surface.speed_to_force.evaluate(p.absolute_speed);
    const float hardness = response > 0.f ? p.wheel_hardness : 1.f; // ble is !GT: unordered takes the 1.0 path
    const float strength = std::fma(1.f - s.softest_wheel_force, hardness, s.softest_wheel_force) * response;
    const V4 side = lanes::normalize_safe(lanes::cross(p.normal, p.velocity));
    const V4 longitudinal = lanes::reject(lanes::scale(lateral, strength), lanes::normalize_safe(side));
    float angle = 0.f;
    if (dot3(p.velocity, p.velocity) * dot3(p.effective_forward, p.effective_forward) > bits(0x37800000u))
        angle = signed_angle(lanes::xyz(lanes::reject(p.velocity, p.normal)), lanes::xyz(lanes::reject(p.effective_forward, p.normal)),
                             lanes::xyz(p.normal));
    const float turns = angle * bits(0x3E22F983u);
    const float fraction = turns - std::floor(turns);
    const float wrapped = (fraction - (fraction > 0.5f ? 1.f : 0.f)) * bits(0x40C90FDBu);
    const float degrees = wrapped * bits(0x42652EE1u);
    const float sign = degrees > 0.f ? 1.f : -1.f;
    const V4 angular = lanes::scale(lanes::scale(side, s.force_vs_angle.evaluate(std::fabs(degrees))), s.force_vs_speed.evaluate(p.surface_speed));
    const V4 force = lanes::madd(angular, sign, longitudinal);
    const float y = dot3(force, p.velocity) < 0.f ? -s.force_y_offset : s.force_y_offset; // bge: unordered keeps the sign
    return {9u, {force[0], force[1], force[2]}, {0.f, y, 0.f}};
}
// update.rs 82D3AEC0..AF10: the strict balance branches and fsel signs of the two foot forces.
inline float slide_front_factor(float balance) { return balance > 0.f ? 0.f : fsel(balance, 1.f, 2.f); }
inline float slide_rear_factor(float balance) { return fsel(balance, balance > 0.f ? 2.f : 1.f, 0.f); }

// UpdateSkateboard 82D3A900 after its steering prefix, on the non-launch, no-collision path
// (HOST in the viewer: no BoardProbes wall-contact record, so 82D93DF0 returns the reset
// response and the wall launch 82D3AB10 is never taken; no Processed2472 bit 17 producer, so
// the collision response 82D944E8 returns nothing). CalcManualEffect with powersliding, the
// Slide angular correction, the manual displacement x PowerSlideScalar, the two foot forces
// (82D931E8, tags 4 / 5) and the sliding force (tag 9). The caller applies `angular` then
// `manual_scaled` with 82C075B8 and queues 4, 5, the contact response's tag-16 force, then 9.
struct SlideBoardInput {
    gr::manual::Input manual{};
    SlideInput slide{};
    gr::GroundForceFrame force{};
};
struct SlideBoardOutput {
    gr::manual::Effect manual{};
    V4 angular{}, manual_scaled{};
    std::array<float, 8> front{}, rear{};
    gr::QueuedForce sliding{};
};
template <class AngleBetween>
SlideBoardOutput slide_board(const SlideStock& stock, const SlideSurface& surface, const gr::GroundForceSettings& force_settings,
                             const gr::manual::Settings& manual_settings, const gr::manual::Mode& manual_mode, gr::manual::State& manual,
                             const SlideBoardInput& in, AngleBetween&& angle_between) {
    SlideBoardOutput out;
    gr::manual::Input manual_input = in.manual;
    manual_input.powersliding = true;
    out.manual = gr::manual::calculate(manual, manual_settings, manual_mode, manual_input, angle_between);
    out.angular = angular_correction(stock.settings, surface, in.slide);
    out.manual_scaled = lanes::scale(out.manual.angular_displacement, stock.manual_scalar);
    const auto& f = in.force;
    const float balance = f.balance_2720;
    const auto common = [&](float application_z, float argument_3, float argument_4) {
        return gr::GroundForceInput{f.argument_1_2752, application_z, argument_3, argument_4, balance, f.surface_speed_2656,
                                    f.axis_384, f.velocity_400, f.axis_544};
    };
    out.front = gr::ground_force(force_settings, common(f.ground_scalar_1216, 0.f, slide_front_factor(balance)));
    out.rear = gr::ground_force(force_settings, common(-f.ground_scalar_1240, f.ground_scalar_1236 * 0.f, slide_rear_factor(balance)));
    out.sliding = sliding_force(stock.settings, surface, in.slide);
    return out;
}

} // namespace skate3::viewer::reference::slide_revert
