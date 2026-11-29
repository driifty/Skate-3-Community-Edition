#pragma once
// ==== online ==== Sk8::Challenge::InvisibleBoundaryManager (challengeinvisibleboundary.cpp): the play-area polygons an online game
// keeps its skaters in. Skate 2's executable as the Skate 2 Rust port follows it (crates/skate2-core/src/challenge/
// invisible_boundary.rs: LoadBoundary 0x82db0e78, Update 0x82da72f0, IsPositionOk 0x82da4d30, DistanceSquared 0x82da3110,
// IsInside 0x82da3220); TU3 ships the same files (miscload.big data/boundary/<challenge or free skate location>.xml, 822 of
// them: every online challenge and free skate place of Skate 3, Skate 2's too) and posts the same cMsgOutOfBoundaryAmount
// 0xA5BE2E3B to the teleport static's noise pass (research/SESSION_MARKER.md). INFERRED: TU3's manager is Skate 2's (the
// thresholds and rules below are Skate 2's; TU3's code was not traced).
// - Update: within kBoundaryMinWarningDistance (13 m) of an edge the screen's static rises from kBoundaryMinWarningAmount (0.1)
//   to kBoundaryMaxWarningAmount (0.5) at kBoundaryMaxWarningDistance (5 m) and nearer (outside too).
// - IsPositionOk: inside every polygon and at least `radius` from its edges (a negative radius = 13 m). The network game's
//   collision constraint (Simulation::TestForNetworkGameCollisionConstraints 0x8289e510) sends a skater that is not OK back to
//   a breadcrumb, and a breadcrumb is kept only at an OK position 13 m inside.
// A file is `<Boundary><Point>x, z</Point>...</Boundary>`; a missing one, or one with fewer than three points, is no boundary.

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::viewer::online_boundary {

constexpr float kMinWarningDistance = 13.f, kMaxWarningDistance = 5.f, kMinWarningAmount = 0.1f, kMaxWarningAmount = 0.5f;

using Point = std::array<float, 2>; // x, z
using Polygon = std::vector<Point>;

// The points of one boundary file, nullopt when it has fewer than three.
inline std::optional<Polygon> parse(std::string_view xml) {
    Polygon out;
    std::size_t at = 0;
    while ((at = xml.find("<Point>", at)) != std::string_view::npos) {
        at += 7;
        const auto end = xml.find("</Point>", at);
        if (end == std::string_view::npos) break;
        const auto text = xml.substr(at, end - at);
        const auto comma = text.find(',');
        if (comma != std::string_view::npos) {
            const auto number = [](std::string_view s, float& v) {
                while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
                while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);
                return !s.empty() && std::from_chars(s.data(), s.data() + s.size(), v).ec == std::errc{};
            };
            float x = 0.f, z = 0.f;
            if (number(text.substr(0, comma), x) && number(text.substr(comma + 1), z)) out.push_back({x, z});
        }
        at = end + 8;
    }
    if (out.size() < 3) return std::nullopt;
    return out;
}

// DistanceSquared: to the nearest edge (the last closing back to the first); a degenerate edge measures to its point.
inline float distance_squared(Point p, const Polygon& poly) {
    float nearest = 3.4e38f;
    for (std::size_t i = 0; i < poly.size(); ++i) {
        const Point a = poly[i], b = poly[(i + 1) % poly.size()];
        const float ex = b[0] - a[0], ez = b[1] - a[1], ox = p[0] - a[0], oz = p[1] - a[1];
        const float len2 = ex * ex + ez * ez;
        const float t = len2 > 0.f ? std::clamp((ox * ex + oz * ez) / len2, 0.f, 1.f) : 0.f;
        const float dx = p[0] - (a[0] + ex * t), dz = p[1] - (a[1] + ez * t);
        nearest = std::min(nearest, dx * dx + dz * dz);
    }
    return nearest;
}

// IsInside: crossings of a ray towards +x, each edge over its z range (open below, closed above), counted where the point lies
// left of the crossing.
inline bool is_inside(Point p, const Polygon& poly) {
    bool inside = false;
    for (std::size_t i = 0; i < poly.size(); ++i) {
        const Point a = poly[i], b = poly[(i + 1) % poly.size()];
        if (p[1] > std::min(a[1], b[1]) && p[1] <= std::max(a[1], b[1]) && p[0] <= std::max(a[0], b[0]) && a[1] != b[1]) {
            const float crossing = (p[1] - a[1]) * (b[0] - a[0]) / (b[1] - a[1]) + a[0];
            if (a[0] == b[0] || p[0] <= crossing) inside = !inside;
        }
    }
    return inside;
}

struct Boundaries {
    std::vector<Polygon> polygons;
    bool empty() const { return polygons.empty(); }
    // IsPositionOk (no boundary holds no one).
    bool is_position_ok(float x, float z, float radius) const {
        const float r2 = radius < 0.f ? kMinWarningDistance * kMinWarningDistance : radius * radius;
        float nearest = 3.4e38f;
        for (const auto& poly : polygons) {
            if (!is_inside({x, z}, poly)) return false;
            nearest = std::min(nearest, distance_squared({x, z}, poly));
        }
        return nearest >= r2;
    }
    // Update's static for the local skater: none farther than 13 m from every edge.
    std::optional<float> warning_amount(float x, float z) const {
        float nearest = 3.4e38f;
        for (const auto& poly : polygons) nearest = std::min(nearest, distance_squared({x, z}, poly));
        if (polygons.empty() || nearest >= kMinWarningDistance * kMinWarningDistance) return std::nullopt;
        const float d = std::sqrt(nearest);
        if (d <= kMaxWarningDistance) return kMaxWarningAmount;
        const float along = (d - kMaxWarningDistance) / (kMinWarningDistance - kMaxWarningDistance);
        return kMaxWarningAmount - along * (kMaxWarningAmount - kMinWarningAmount);
    }
};

} // namespace skate3::viewer::online_boundary
