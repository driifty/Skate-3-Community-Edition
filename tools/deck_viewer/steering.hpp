#pragma once
// Ground truck steering for the deck viewer, ported from the Rust reference
// (read only), same arithmetic policy as riding_reference.hpp:
//   calculate_tilt      skate-core riding/steering.rs (SteeringTilt 82D92440)
//   TruckSteeringState  skate-core riding/steering.rs (truck targets 82C040F0)
//   SteeringSettings    skate-game physics/ground_runtime/settings.rs (physics_steering,
//                       physics_manual Tilt_TiltScalar)
// The game steers from the animation's Turn / HardTurn / Balance attributes
// (Processed2676.., produced through the input module and the stock graphs, so
// fakie and switch are already resolved there) times the BoardToolkit control
// sign (-1 while Processed2468 bit 20, the board flipped under the skater), not
// from the raw stick. Each truck follows the deck tilt only while its own wheels
// touch (Processed2472 bits 27/26, the stance-relative tail/nose wheel pairs).
#include "riding_reference.hpp"
#include <algorithm>

namespace skate3::viewer::reference {

struct SteeringSettings {
    float hard_turn_increase{}, damping{}, speed_graph_max_speed{}, push_scalar_increment{}, push_scalar_decrement{},
        push_scalar_min{}, manual_scalar{}, general_scalar{}, tight_trucks_scalar{};
    PointGraph<8> speed_graph, input_graph;
    float tilt_blending{};
    static SteeringSettings load(const anim::StockCollections& d) {
        const auto f = [&](const char* c, const char* n) { return d.real(c, "default", n); };
        SteeringSettings s;
        s.hard_turn_increase = f("physics_steering", "HardTurnIncrease");
        s.damping = f("physics_steering", "Damping");
        s.speed_graph_max_speed = f("physics_steering", "SteeringVsSpeedMaxSpeed");
        s.push_scalar_increment = f("physics_steering", "PushScalarIncriment");
        s.push_scalar_decrement = f("physics_steering", "PushScalarDecriment");
        s.push_scalar_min = f("physics_steering", "PushScalarMin");
        s.manual_scalar = f("physics_manual", "Tilt_TiltScalar");
        s.general_scalar = f("physics_steering", "GeneralScalar");
        s.tight_trucks_scalar = f("physics_steering", "SteeringScalar_TightTrucks");
        s.speed_graph = curve8(d, "physics_steering", "SteeringVsSpeed");
        s.input_graph = curve8(d, "physics_steering", "SteeringVsInput");
        s.tilt_blending = f("physics_steering", "SteeringTiltBlending");
        return s;
    }
};

struct SteeringInput {
    float turn{}, hard_turn{}, absolute_body_speed{}, flipped_controls_scalar{}, balance{}, truck_tightness{};
    bool pushing{}; // Processed2468 bit 27 (push_contact event)
};

// 82D92440. PhysicsGround passes its push scalar 2640 and damped turn 2644.
inline float calculate_tilt(const SteeringSettings& s, const SteeringInput& in, float* push_scalar, float* damped_turn) {
    const float hard_scalar = std::fma(std::fabs(in.hard_turn), s.hard_turn_increase, 1.f);
    float turn = in.turn;
    if (in.hard_turn != 0.f) turn = turn >= 0.f ? 1.f : -1.f;
    if (damped_turn) {
        turn = std::fma(1.f - s.damping, *damped_turn, s.damping * turn);
        *damped_turn = turn;
    }
    const float speed_scalar = s.speed_graph.evaluate(std::clamp(in.absolute_body_speed / s.speed_graph_max_speed, 0.f, 1.f));
    const float input_scalar = s.input_graph.evaluate(std::fabs(turn));
    float push = 1.f;
    if (push_scalar) {
        const float next = in.pushing ? *push_scalar - s.push_scalar_decrement : s.push_scalar_increment + *push_scalar;
        *push_scalar = std::clamp(next, s.push_scalar_min, 1.f);
        push = *push_scalar;
    }
    const float manual = in.balance != 0.f ? s.manual_scalar : 1.f;
    const float tightness = std::fma(s.tight_trucks_scalar, in.truck_tightness, 1.f) - in.truck_tightness;
    return in.flipped_controls_scalar * s.general_scalar * manual * tightness * push * input_scalar * speed_scalar * hard_scalar * turn;
}

// 82C040F0: native SkateboardBody+7680/+7684 order.
struct TruckSteeringState {
    float deck_tilt{};
    std::array<float, 2> targets{}, activation_time{};
    void update(float target, float blend, std::uint32_t flags_2468, std::uint32_t flags_2472) {
        deck_tilt = std::fma(1.f - blend, deck_tilt, blend * target);
        std::array<bool, 2> active{(flags_2472 & (1u << 27)) != 0, (flags_2472 & (1u << 26)) != 0};
        if (flags_2468 & (1u << 20)) std::swap(active[0], active[1]);
        for (std::size_t i = 0; i < 2; ++i) {
            float& timer = activation_time[i];
            float& angle = targets[i];
            if (active[i]) {
                if (timer <= 0.16500001f) {
                    timer += bits(0x3C888889u);
                    const float fraction = std::clamp(timer * 6.060606f, 0.f, 1.f);
                    angle = std::fma(1.f - fraction, angle, fraction * deck_tilt);
                } else {
                    angle = deck_tilt;
                }
            } else {
                // The first inactive frame holds the angle; subsequent frames decay.
                if (timer == 0.f) angle *= 0.983f;
                timer = 0.f;
            }
        }
    }
};

// input_phase/publication.rs publish_wheel_contacts: Processed2472 bits 27/26
// from the solver's wheel reports (wheels 0/1 nose, 2/3 tail), stance-relative.
inline std::uint32_t wheel_contact_bits_2472(const std::array<bool, 4>& wheel, bool switched) {
    const bool outer_tail = wheel[2] || wheel[3], outer_nose = wheel[0] || wheel[1];
    return ((switched ? outer_nose : outer_tail) ? 1u << 27 : 0u) | ((switched ? outer_tail : outer_nose) ? 1u << 26 : 0u);
}

} // namespace skate3::viewer::reference
