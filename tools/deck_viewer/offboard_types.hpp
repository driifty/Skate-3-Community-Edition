#pragma once
// Shared types of the deck viewer's off-board port (namespace
// skate3::viewer::reference::offboard). The Rust reference (read only) is
// skate-core player/offboard; every module keeps the reference's own four-lane
// arithmetic (std::fma exactly where the reference uses mul_add, the reference
// HOST estimate policy: reciprocal_estimate = 1/x, reciprocal_sqrt::estimate =
// 1/sqrt(x), each followed by the recovered refinement steps).
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

namespace skate3::viewer::reference::offboard {

using Vector = std::array<float, 4>;
using Frame = std::array<Vector, 4>; // native affine columns X, Y, Z, translation

// skate-core math.rs Vector3 {x, y, z}: the ground-query geometry type
// (ground_query::{Frame, Line, LineHit, ...}, shared by the Biped controller's
// consume side and the toolkit / world submission side).
struct Vector3 {
    float x{}, y{}, z{};
    bool operator==(const Vector3&) const = default;
};

inline constexpr Vector ZERO{0.f, 0.f, 0.f, 0.f};
inline constexpr Vector UP{0.f, 1.f, 0.f, 0.f};
inline constexpr Frame IDENTITY{{{1.f, 0.f, 0.f, 0.f}, {0.f, 1.f, 0.f, 0.f}, {0.f, 0.f, 1.f, 0.f}, {0.f, 0.f, 0.f, 0.f}}};

inline float from_bits(std::uint32_t w) { return std::bit_cast<float>(w); }
inline std::uint32_t to_bits(float f) { return std::bit_cast<std::uint32_t>(f); }
// physics/native_arithmetic.rs reciprocal_estimate / reciprocal_square_root_estimate
// (reciprocal_sqrt::estimate): the HOST policy of the reference.
inline float reciprocal_estimate(float v) { return 1.f / v; }
inline float rsqrt_estimate(float v) { return 1.f / std::sqrt(v); }
// physics/native_arithmetic.rs dot3: plain products and sums, left to right.
inline float dot3(const Vector& a, const Vector& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// skate-core player/offboard/contact_toolkit/prefix.rs: the 184-byte prefix
// copied by 82D31040 (the toolkit publishes it; the Ground job retains it).
struct ContactPrefix {
    Vector position{ZERO};          // 0
    Vector normal{UP};              // 16
    Frame support_frame{IDENTITY};  // 32..95
    Vector target_position{ZERO};   // 96
    Vector target_normal{UP};       // 112
    Vector edge_position{ZERO};     // 128
    Vector edge_normal{ZERO};       // 144 (82D2DDD0 resets it to ZERO, not world up)
    float scalar_160{};
    std::uint32_t kind_164{};
    float distance_168{1.0e10f};
    float distance_172{1.0e10f};
    std::uint32_t flags_176{};
    std::uint32_t support_180{};
    // 82D2DDD0
    static constexpr ContactPrefix reset() { return ContactPrefix{}; }
    bool operator==(const ContactPrefix&) const = default;
};

} // namespace skate3::viewer::reference::offboard
