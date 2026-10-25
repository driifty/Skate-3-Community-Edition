#pragma once
#include "skate3/render/gizmos.hpp"
#include <array>
#include <cstdint>
#include <span>
#include <vector>

// Immediate-mode debug drawing for physics/gameplay testing. Shapes are
// recorded as world-space line segments (authored space, see COORDINATES.md)
// and rendered once; call clear() each frame (DebugViewer does this for you).
// This is presentation only: nothing here feeds back into simulation.
namespace skate3::render {

enum class DebugDepth : std::uint8_t {
    tested, // hidden behind map/collision geometry
    on_top  // always visible (x-ray)
};

// Packed R in the low byte, as LineVertex::rgba.
constexpr std::uint32_t debug_rgba(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a = 255) {
    return std::uint32_t{r} | std::uint32_t{g} << 8 | std::uint32_t{b} << 16 | std::uint32_t{a} << 24;
}
namespace debug_colour {
inline constexpr std::uint32_t red = debug_rgba(255, 60, 60), green = debug_rgba(60, 255, 60),
                               blue = debug_rgba(70, 120, 255), yellow = debug_rgba(255, 220, 0),
                               cyan = debug_rgba(0, 230, 255), magenta = debug_rgba(255, 60, 255),
                               white = debug_rgba(255, 255, 255), orange = debug_rgba(255, 150, 30),
                               grey = debug_rgba(150, 150, 150);
}

// Orthonormal basis as world-space axis vectors (x = right, y = up, z = forward
// in the body's local frame). See quaternion_to_basis() in snapshot.hpp.
using Basis = std::array<Vec3, 3>;
inline constexpr Basis identity_basis{Vec3{1.f, 0.f, 0.f}, Vec3{0.f, 1.f, 0.f}, Vec3{0.f, 0.f, 1.f}};

class DebugDraw {
public:
    void line(Vec3 a, Vec3 b, std::uint32_t rgba, DebugDepth = DebugDepth::tested);
    void arrow(Vec3 from, Vec3 to, std::uint32_t rgba, DebugDepth = DebugDepth::tested);
    void point(Vec3 p, float size, std::uint32_t rgba, DebugDepth = DebugDepth::on_top); // 3-axis cross
    void sphere(Vec3 centre, float radius, std::uint32_t rgba, DebugDepth = DebugDepth::tested, int segments = 24);
    void box(Vec3 centre, Vec3 half_extents, const Basis&, std::uint32_t rgba, DebugDepth = DebugDepth::tested);
    void capsule(Vec3 a, Vec3 b, float radius, std::uint32_t rgba, DebugDepth = DebugDepth::tested, int segments = 16);
    void axes(Vec3 origin, const Basis&, float length, DebugDepth = DebugDepth::on_top); // X red, Y green, Z blue
    void circle(Vec3 centre, Vec3 normal, float radius, std::uint32_t rgba, DebugDepth = DebugDepth::tested, int segments = 24);

    void clear();
    std::span<const LineVertex> tested() const { return tested_; }
    std::span<const LineVertex> on_top() const { return on_top_; }
    std::size_t segment_count() const { return (tested_.size() + on_top_.size()) / 2; }

private:
    std::vector<LineVertex> tested_, on_top_;
};

} // namespace skate3::render
