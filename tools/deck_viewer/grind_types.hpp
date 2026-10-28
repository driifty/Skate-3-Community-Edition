#pragma once
// Grind value types shared by the trajectory selector (air_trajectory.hpp),
// the static edge provider (grind_world.hpp) and the grind owners
// (grind_core.hpp / grind_game.hpp). Rust reference (read only):
//   skate-core physics/grind_contact.rs Primitive
//   skate-core air/trajectory/grind_surface.rs GeometryType
//   skate-core air/trajectory/grind_surface/landing.rs LandingOrientation (82C21930)
#include <array>
#include <cstdint>

namespace skate3::viewer::reference::grind {

using G4 = std::array<float, 4>;

// Native query entry: endpoints plus a spline owner (map-local header handle,
// rail index + 1), not the GUID. Four lanes like the Rust [f32; 4].
struct Primitive {
    G4 start{}, end{};
    std::uint64_t owner{};
};

enum class GeometryType : std::uint32_t { ThinRail = 0, FatRail = 1, Ledge = 2, Impossible = 3 };

// 82C21930 PossibleGrindOrientations output offsets.
struct LandingOrientation {
    GeometryType kind = GeometryType::Impossible; // +0
    bool garbage{};                               // +4
    G4 boardslide_dir{};                          // +16
    G4 tipslide_dir{};                            // +32
    G4 backslash_dir{};                           // +48
    G4 high_side{};                               // +64
};

} // namespace skate3::viewer::reference::grind
