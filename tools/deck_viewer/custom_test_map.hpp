// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== custom maps ==== A custom map's markers made in code, for tests that must not need Blender: one challenge of every
// type the add-on can place (the same shapes and settings the exporter writes, research/CUSTOM_MAPS.md), on an empty map.
// skate3_challenge_bridge_check --custom-test-map runs them; their ids are cm_test_<object>.
#include "skate3/assets/custom_map.hpp"
#include <cmath>
#include <initializer_list>
#include <string>
#include <utility>

namespace skate3::assets::custom_map {

namespace test_detail {
using Props = std::initializer_list<std::pair<const char*, const char*>>;
// An object as the exporter writes it: `at` and the half sizes in the game's axes (x, up, z); `yaw` turns it about up
// (0: its local +Y, the way a marker faces, is the game's +Z).
inline Object object(const char* name, const char* role, const char* parent, std::array<float, 3> at, std::array<float, 3> half, float yaw, Props props) {
    Object o;
    o.name = name;
    o.role = role;
    o.parent = parent;
    o.kind = "EMPTY";
    o.origin = at;
    const float s = std::sin(yaw), c = std::cos(yaw);
    o.x = {c * half[0], 0.f, -s * half[0]}; // Blender's local x, y (forward), z (up) with the scale, in the game's axes
    o.y = {s * half[2], 0.f, c * half[2]};
    o.z = {0.f, half[1], 0.f};
    o.half = {1.f, 1.f, 1.f};
    for (const auto& [key, value] : props) o.props[key] = value;
    return o;
}
inline Object box(const char* name, const char* type, std::array<float, 3> at, std::array<float, 3> half, Props props) {
    auto o = object(name, "challenge", "", at, half, 0.f, props);
    o.props["s3_challenge"] = type;
    return o;
}
inline Object part(const char* name, const char* parent, const char* kind, std::array<float, 3> at, std::array<float, 3> half = {1.f, 1.f, 1.f}, float yaw = 0.f) {
    return object(name, "challenge_part", parent, at, half, yaw, {{"s3_part", kind}});
}
inline Object curve(const char* name, const char* type, std::vector<std::array<float, 3>> points, Props props) {
    auto o = object(name, "challenge", "", points.front(), {1.f, 1.f, 1.f}, 0.f, props);
    o.kind = "CURVE";
    o.props["s3_challenge"] = type;
    o.points = std::move(points);
    return o;
}
} // namespace test_detail

inline File test_map() {
    using namespace test_detail;
    File file;
    file.title = "Test";
    file.sky = "University";
    auto& o = file.objects;
    o.push_back(box("OwnTheSpot", "own_the_spot", {0.f, 1.f, -6.f}, {2.5f, 1.5f, 5.5f}, {{"s3_title", "Spot"}, {"s3_own_score", "500"}, {"s3_kill_score", "1500"}}));
    o.push_back(part("OwnTheSpot.Start", "OwnTheSpot", "start", {0.f, 0.f, 3.f}));
    o.push_back(part("OwnTheSpot.Area", "OwnTheSpot", "boundary", {0.f, 3.f, -4.f}, {9.f, 4.f, 13.f}));
    o.push_back(box("HallOfMeat", "hall_of_meat", {14.f, 2.f, 6.f}, {6.f, 3.f, 8.f}, {{"s3_title", "Meat"}, {"s3_own_score", "2000"}, {"s3_kill_score", "6000"}}));
    o.push_back(part("HallOfMeat.Start", "HallOfMeat", "start", {14.f, 0.9f, 11.f}));
    o.push_back(box("OwnTheLot", "own_the_lot", {0.f, 4.f, -4.f}, {26.f, 5.f, 24.f}, {{"s3_title", "Lot"}, {"s3_own_score", "3000"}, {"s3_time_limit", "180"}}));
    o.push_back(part("OwnTheLot.Start", "OwnTheLot", "start", {-10.f, 0.f, 14.f}));
    o.push_back(box("OneUp", "one_up", {-6.f, 1.5f, -4.f}, {4.f, 2.5f, 6.f}, {{"s3_title", "One Up"}, {"s3_time_limit", "25"}, {"s3_pro_score", "800"}}));
    o.push_back(part("OneUp.Start", "OneUp", "start", {-8.f, 0.f, 3.f}));
    o.push_back(box("Street", "street_contest", {2.f, 3.f, -5.f}, {12.f, 4.f, 10.f}, {{"s3_title", "Street"}, {"s3_round_time", "30"}, {"s3_own_score", "3000"}}));
    o.push_back(part("Street.Start", "Street", "start", {4.f, 0.f, 14.f}));
    o.push_back(box("Tranny", "tranny_contest", {0.f, 3.f, -17.f}, {7.f, 5.f, 6.f}, {{"s3_title", "Tranny"}, {"s3_round_time", "30"}}));
    o.push_back(part("Tranny.Start", "Tranny", "start", {2.5f, 0.f, -13.f}));
    o.push_back(box("Photo", "photo", {6.f, 1.2f, -5.f}, {1.5f, 1.5f, 4.f}, {{"s3_title", "Photo"}, {"s3_trick", "grinds, fliptricks"}}));
    o.push_back(part("Photo.Start", "Photo", "start", {7.5f, 0.f, 3.f}));
    o.push_back(part("Photo.Camera", "Photo", "camera", {11.f, 1.4f, -5.f}));
    o.push_back(box("Film", "film", {-12.f, 1.5f, -11.5f}, {4.f, 2.5f, 4.f}, {{"s3_title", "Film"}, {"s3_tricks", "grabs, manual_group"}}));
    o.push_back(part("Film.Start", "Film", "start", {-13.f, 0.f, -5.f}));
    o.push_back(curve("Follow", "follow_the_leader", {{-18.f, 0.f, 20.f}, {-18.f, 0.f, -20.f}, {-12.f, 0.f, -25.f}, {18.f, 0.f, -25.f}, {23.f, 0.f, -20.f}, {23.f, 0.f, 18.f}},
                      {{"s3_title", "Follow"}, {"s3_max_distance", "20"}, {"s3_speed", "7"}}));
    o.push_back(part("Follow.Start", "Follow", "start", {-18.f, 0.f, 22.f}, {1.f, 1.f, 1.f}, 3.14159265f));
    o.push_back(part("Follow.End", "Follow", "end", {23.f, 2.f, 18.f}, {4.f, 2.f, 4.f}));
    o.push_back(curve("Race", "death_race", {{-26.f, 0.f, 24.f}, {-26.f, 0.f, -22.f}, {-22.f, 0.f, -27.f}, {22.f, 0.f, -27.f}, {27.f, 0.f, -22.f}, {27.f, 0.f, 22.f}, {22.f, 0.f, 27.f}, {-14.f, 0.f, 27.f}},
                      {{"s3_title", "Race"}, {"s3_time_limit", "120"}, {"s3_kill_time", "45"}, {"s3_racers", "3"}, {"s3_ai_speed", "7"}}));
    o.push_back(part("Race.Start", "Race", "start", {-26.f, 0.f, 27.f}, {1.f, 1.f, 1.f}, 3.14159265f));
    o.push_back(part("Race.Gate.001", "Race", "gate", {-26.f, 2.5f, 0.f}, {4.f, 2.5f, 0.75f}));
    o.push_back(part("Race.Gate.002", "Race", "gate", {0.f, 2.5f, -27.f}, {0.75f, 2.5f, 4.f}));
    o.push_back(part("Race.Gate.003", "Race", "gate", {27.f, 2.5f, 0.f}, {4.f, 2.5f, 0.75f}));
    o.push_back(part("Race.Gate.004", "Race", "gate", {-14.f, 2.5f, 27.f}, {0.75f, 2.5f, 4.f}));
    o.push_back(box("Skate", "skate", {0.f, 3.f, -2.f}, {16.f, 4.f, 16.f}, {{"s3_title", "Skate"}}));
    o.push_back(part("Skate.Start", "Skate", "start", {0.f, 0.f, 16.f}, {1.f, 1.f, 1.f}, 3.14159265f));
    return file;
}

} // namespace skate3::assets::custom_map
