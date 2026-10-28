// skate-core animation/landing_quality.rs (CalcLandingQuality 0x82DE61D0) and
// skate-game physics/landing_quality.rs (settings, 82DE6480).
#include "skate3/anim/core/landing_quality.hpp"
#include "skate3/anim/core/board_motion_output.hpp"
#include <bit>
#include <cmath>
#include <cstddef>

namespace skate3::anim::core::landing_quality {

namespace {
using Vector4 = std::array<float, 4>;

// native_arithmetic::dot3 (left to right over x, y, z).
float dot(const Vector4& a, const Vector4& b) {
    return board_motion_output::dot({a[0], a[1], a[2]}, {b[0], b[1], b[2]});
}
Vector4 scale(const Vector4& a, float b) { return {a[0] * b, a[1] * b, a[2] * b, a[3] * b}; }
Vector4 planar(const Vector4& a, const Vector4& normal) {
    const Vector4 projected = scale(normal, dot(normal, a));
    return {a[0] - projected[0], a[1] - projected[1], a[2] - projected[2], a[3] - projected[3]};
}
Vector4 cross(const Vector4& a, const Vector4& b) {
    return {
        std::fma(-a[2], b[1], a[1] * b[2]),
        std::fma(-a[0], b[2], a[2] * b[0]),
        std::fma(-a[1], b[0], a[0] * b[1]),
        0.0f,
    };
}
float length(const Vector4& a) {
    const float square = dot(a, a);
    const float value = square * board_motion_output::inverse_length_squared(square, 2);
    return square == 0.0f ? 0.0f : value;
}
float reciprocal(float value) {
    float estimate = input::reciprocal_estimate(value);
    for (int i = 0; i < 2; ++i) estimate = std::fma(estimate, std::fma(-estimate, value, 1.0f), estimate);
    return estimate;
}
float upper_one(float value) { return 1.0f - value >= -0.0f ? value : 1.0f; }
} // namespace

void Output::update(const Input& input, const Settings& settings) {
    if (input.previous_filtered_state == 1 || input.filtered_state != 1) return;
    const Vector4 velocity = planar(input.deck_velocity, input.ground_normal);
    const Vector4 forward = planar(input.reckoning_forward, input.ground_normal);
    const float speed = length(velocity);
    const float forward_length = length(forward);
    float forward_speed = std::fabs(dot(velocity, forward));
    float side_speed = std::fabs(dot(cross(forward, input.ground_normal), input.deck_velocity));
    std::uint32_t kind = 0;
    float spin = 0.0f;
    if (forward_length * speed < std::bit_cast<float>(0x3727c5acu)) {
        forward_speed = 0.0f;
        side_speed = 0.0f;
    } else {
        const Vector4 normalized_velocity = scale(velocity, reciprocal(speed));
        const Vector4 normalized_forward = scale(forward, reciprocal(forward_length));
        float orientation = cross(normalized_forward, normalized_velocity)[1];
        if (input.flipped) orientation = -orientation;
        const float angular_speed = -input.air_spin;
        const float spin_input = (std::fabs(angular_speed) - 0.1f) * 0.14492753f;
        const float spin_curve = settings.twist_spin.evaluate(upper_one(spin_input));
        const float side_input = (side_speed - 0.1f) * 0.1010101f;
        const float side_curve = settings.side_speed.evaluate(upper_one(side_input));
        if (speed >= 2.0f) {
            const Vector4 heading = input.flipped ? scale(normalized_forward, -1.0f) : normalized_forward;
            const bool toward = dot(heading, normalized_velocity) >= 0.0f;
            float magnitude;
            if (std::fabs(angular_speed) <= 0.1f) {
                kind = 1;
                magnitude = side_curve;
            } else {
                const float product = angular_speed * orientation;
                kind = (toward && product <= 0.0f) || (!toward && product > 0.0f) ? 2u : 1u;
                magnitude = spin_curve - side_curve >= -0.0f ? spin_curve : side_curve;
            }
            spin = angular_speed >= -0.0f ? magnitude : -magnitude;
            if (std::fabs(orientation) < 0.2f && (kind != 2 || !(std::fabs(spin) > 0.3f))) {
                kind = std::fabs(orientation) >= 0.05f ? 3u : 0u;
                spin = 0.0f;
            }
        }
    }
    *this = Output{spin, side_speed, forward_speed, spin, kind, true};
}

Settings load_settings(const StockCollections& data) {
    const auto graph = [&](const char* name) {
        const auto words = data.words<8>("physics_animation", "default", name);
        input::PointGraph<4> out;
        for (std::size_t i = 0; i < 4; ++i) {
            out.x[i] = std::bit_cast<float>(words[i]);
            out.y[i] = std::bit_cast<float>(words[4 + i]);
        }
        return out;
    };
    Settings settings;
    settings.twist_spin = graph("LandingSketchyTwistSpin");
    settings.side_speed = graph("LandingSketchySideSpeed");
    return settings;
}

} // namespace skate3::anim::core::landing_quality
