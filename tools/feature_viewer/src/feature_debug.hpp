#pragma once
#include "skate3/render/gizmos.hpp"
#include "skate3/triangle_feature.hpp"
#include <span>
#include <string>
#include <vector>

// Physics-owned diagnostic line geometry for the native triangle-feature
// candidates (decoded edge bytes, GP normals, FixUpTriangleResult outcomes).
// Consumes the renderer's public LineVertex type; no renderer code is changed.
//
// The probe applies FixUpTriangleResult with ONE caller-supplied normal to
// every nearby triangle. It visualizes feature gating on original geometry; it
// is NOT contact generation, a wheel query or retail behaviour.
namespace skate3::featureviz {

namespace colour { // RGBA8, R in the low byte
inline constexpr std::uint32_t convex = 0xff40ff40u, concave = 0xff2060ffu;
// Edges below DebugOptions::flat_degrees: same hue, dimmed (presentation only).
inline constexpr std::uint32_t flat_convex = 0xff208020u, flat_concave = 0xff103080u;
inline constexpr std::uint32_t disabled_vertex = 0xffff40ffu, gp_normal = 0xffffa040u;
inline constexpr std::uint32_t accepted = 0xff40ffffu, bent = 0xffffe000u, rejected = 0xff2020a0u; // yellow, cyan, dark red
inline constexpr std::uint32_t region = 0xffe0e0e0u, focus = 0xffffffffu, probe = 0xff00a0ffu;
}

struct ProbeSettings {
    bool enabled = false;
    Vec3 toward{0.f, 1.f, 0.f};              // tested direction (fixup reverse=false)
    research::FixupSettings fixup{};          // caller-supplied; NOT recovered Easy query values
};

struct DebugOptions {
    Vec3 focus{};
    float radius = 10.f;                      // centroid distance, authored units
    bool edges = true, vertices = true, normals = true;
    float normal_length = 0.35f;
    float flat_degrees = 1.f;                 // presentation only: grey below this edge angle
    ProbeSettings probe{};
};

struct DebugStats {
    std::uint32_t triangles{}, convex_edges{}, concave_edges{}, disabled_vertices{};
    std::uint32_t probed{}, accepted{}, bent{}, rejected{};
    std::array<std::uint32_t, 16> paths{};
};

// Lines are appended; existing contents (gizmos) are preserved.
DebugStats append_feature_lines(std::vector<render::LineVertex>&, std::span<const Triangle>,
                                std::span<const research::GpTriangle>, const DebugOptions&, research::FeatureOps);

// Probe normal from tilt (radians from +Y) and azimuth (radians about +Y).
Vec3 probe_direction(float tilt, float azimuth);

const char* path_name(research::FixupPath);
const char* region_name(research::TriangleRegion);
// Human-readable decoded features and (optionally) the probe result for one triangle.
std::string describe_triangle(const Triangle&, const research::GpTriangle&, const ProbeSettings&, research::FeatureOps);

} // namespace skate3::featureviz
