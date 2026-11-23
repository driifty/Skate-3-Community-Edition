// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== custom maps ==== (research/CUSTOM_MAPS.md "Challenge boxes") The AI lines of a custom map's challenges: the leader's
// route of a Follow the Leader and the racers' lines of a Death Race, made from the curves drawn in Blender
// (custom_challenges.hpp Route) in the form the game's own challenge lines have (living_world.hpp AiPath: a node about every
// tenth of a second with its position, velocity per frame, heading and corridor width). A line made here is ridden on the
// ground at one speed: no tricks, no airs. load_challenge_lines asks for it first (challenge_lines_hook).
#include "challenge_ai_lines.hpp"
#include "../../viewer/examples/custom_challenges.hpp"
#include <algorithm>
#include <cmath>
#include <span>

namespace skate3::viewer::living_world {

// `points` resampled every `node_frames` frames of riding at `speed` (m/s); corridor `half_width` metres each side. Over the
// last 8 m the line slows down to a fifth of the speed, so the skater who rides it comes to a roll at its end (the game's
// own lines end where the skater may ride on; a drawn one may end near the map's edge).
inline AiPath path_from_polyline(std::span<const std::array<float, 3>> points, float speed, float half_width = 2.f, unsigned node_frames = 6) {
    AiPath path;
    if (points.size() < 2 || !(speed > 0.f)) return path;
    const float step = speed * static_cast<float>(node_frames) / 60.f; // metres between nodes
    std::vector<std::array<float, 3>> s{points.front()};
    float next = step, run = 0.f;
    for (std::size_t i = 1; i < points.size(); ++i) {
        const auto& a = points[i - 1];
        const auto& b = points[i];
        const float length = std::hypot(b[0] - a[0], b[1] - a[1], b[2] - a[2]);
        while (length > 0.f && next <= run + length) {
            const float t = (next - run) / length;
            s.push_back({a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t});
            next += step;
        }
        run += length;
    }
    if (std::hypot(s.back()[0] - points.back()[0], s.back()[2] - points.back()[2]) > 0.05f) s.push_back(points.back());
    if (s.size() < 2) return path;
    const auto width = static_cast<std::uint16_t>(std::clamp(std::lround(half_width / 0.02f), 1l, 255l)); // 1/50 m, each side
    std::vector<float> pace(s.size(), speed); // the speed at each node
    {
        float remaining = 0.f;
        for (std::size_t i = s.size(); i-- > 0;) {
            if (i + 1 < s.size()) remaining += std::hypot(s[i + 1][0] - s[i][0], s[i + 1][1] - s[i][1], s[i + 1][2] - s[i][2]);
            pace[i] = speed * std::clamp(remaining / 8.f, 0.2f, 1.f);
        }
    }
    float seconds = 0.f;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const auto& a = s[i > 0 ? i - 1 : 0];
        const auto& b = s[i + 1 < s.size() ? i + 1 : i];
        std::array<float, 3> direction{b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        if (const float length = std::hypot(direction[0], direction[1], direction[2]); length > 0.f) for (auto& v : direction) v /= length;
        const float yaw = std::atan2(direction[0], direction[2]); // 0 = +Z
        AiPathNode node;
        node.position = s[i];
        for (std::size_t k = 0; k < 3; ++k) node.velocity[k] = direction[k] * pace[i] / 60.f; // metres per frame
        node.board = node.skater = {0.f, std::sin(yaw * 0.5f), 0.f, std::cos(yaw * 0.5f)};
        node.frames = i == 0 ? std::uint16_t{0}
                             : static_cast<std::uint16_t>(std::clamp(std::lround(60.f * std::hypot(s[i][0] - s[i - 1][0], s[i][1] - s[i - 1][1], s[i][2] - s[i - 1][2]) / (0.5f * (pace[i - 1] + pace[i]))), 1l, 600l));
        node.width = static_cast<std::uint16_t>(width | (width << 8));
        seconds += static_cast<float>(node.frames) / 60.f;
        path.nodes.push_back(node);
        path.time.push_back(seconds); // 0 at the first node
    }
    for (std::size_t k = 0; k < 3; ++k) {
        path.aabb_min[k] = path.aabb_max[k] = s.front()[k];
        for (const auto& p : s) { path.aabb_min[k] = std::min(path.aabb_min[k], p[k]); path.aabb_max[k] = std::max(path.aabb_max[k], p[k]); }
    }
    return path;
}

// The lines of a custom challenge: one path per route; rider k (1-based) takes route k. Only a Follow the Leader has the
// leader's chain (`route`): the game starts its follow leader on any challenge whose lines have one.
inline std::optional<ChallengeLines> custom_challenge_lines(const std::map<std::string, std::vector<host::custom_challenges::Route>, std::less<>>& routes, std::string_view challenge) {
    const auto it = routes.find(challenge);
    if (it == routes.end()) return std::nullopt;
    ChallengeLines out;
    out.entry = "custom:" + std::string(challenge);
    for (const auto& route : it->second) {
        auto path = path_from_polyline(route.points, route.speed);
        if (path.nodes.size() < 2) continue;
        out.routes.push_back({out.lines.paths.size()});
        out.lines.paths.push_back(std::move(path));
    }
    if (out.lines.paths.empty()) return std::nullopt;
    out.serials.assign(out.lines.paths.size(), std::uint16_t{0xFFFF});
    if (it->second.front().leader) out.route = out.routes.front();
    return out;
}

} // namespace skate3::viewer::living_world
