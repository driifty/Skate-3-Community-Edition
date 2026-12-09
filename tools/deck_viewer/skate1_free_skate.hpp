// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== Skate 1 free skates ==== Skate 1's free skate locations in San Van as online free skates between Community Edition players
// (user 2026-12-07: "also add the skate 1 freeskate locations aswell"; research/ONLINE.md "Skate School and San Van free skates").
// The places are the Spots of the offline Locations tab's San Van (skate1_teleport_groups: BAM.loc's Z_ locators, which Skate 1's own
// Free Skate menu names too). Not the `freeskate` challenges' locators (skate1_free_skate_starts): Elementary School's has no ground
// under it and X Games' hangs over an out-of-bounds surface, so a skater put there fell and was sent back (RUN 2026-12-07).
// An online place is named "skate1_free_<the locator in lower case>".
#include "skate3/assets/skate1_world.hpp"
#include "skate3/collision.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace online_play {

inline constexpr std::string_view skate1_free_prefix = "skate1_free_";

struct Skate1FreeSkate {
    std::string name, title; // the online place's name; the Locations tab's title
    std::array<float, 16> transform{};
};

// The places of the player's Skate 1, read once; empty without it.
inline const std::vector<Skate1FreeSkate>& skate1_free_skates() {
    static const auto places = [] {
        std::vector<Skate1FreeSkate> out;
        if (const auto data = skate3::assets::find_skate1_data()) try {
            const auto locations = skate3::assets::read_skate1_locations(*data);
            for (const auto& group : skate3::assets::skate1_teleport_groups(locations))
                if (group.title == "Spots")
                    for (const auto& place : group.places)
                        if (const auto* at = skate3::assets::find_skate2_location(locations, place.locator))
                            out.push_back({std::string(skate1_free_prefix) + place.name, place.title, at->transform});
        } catch (const std::exception& e) { std::printf("ONLINE no Skate 1 free skate locations: %s\n", e.what()); }
        return out;
    }();
    return places;
}

// An online place's Skate 1 location; nullptr when it is not one, or this player's Skate 1 does not have it.
inline const Skate1FreeSkate* skate1_free_skate(std::string_view place) {
    if (!place.starts_with(skate1_free_prefix)) return nullptr;
    const auto& places = skate1_free_skates();
    const auto found = std::find_if(places.begin(), places.end(), [&](const auto& p) { return p.name == place; });
    return found == places.end() ? nullptr : &*found;
}

// Where a player slot stands at one of these places (HOST, no retail source: Skate 1's locators are for one skater). Slot 0 on the
// locator, the others on a 1.2 m grid around it, beside it first, then behind and in front. A grid point counts when its ground and
// the ground a board's length around it lie level with the locator's (or on its slope), and nothing stands between the two. Every player's game
// has the same world, so all come to the same points. A fixed step to the right put slot 1 into Zen's wall (it bailed at once)
// and onto Joel's bench (RUN 2026-12-07). With no point left for a slot: the locator itself.
inline std::array<float, 16> skate1_free_spawn(const skate3::CollisionWorld& world, const std::array<float, 16>& at, std::size_t slot) {
    using skate3::Vec3;
    if (!slot) return at;
    const auto ground = [&](float x, float y, float z) -> std::optional<float> {
        const auto hit = world.debug_raycast({x, y + 1.f, z}, {0.f, -1.f, 0.f}, 3.f, false);
        return hit ? std::optional<float>(hit->point.y) : std::nullopt;
    };
    const auto floor = ground(at[12], at[13], at[14]);
    const float length = std::hypot(at[0], at[2]);
    if (!floor || length < .01f) return at;
    const float rx = at[0] / length, rz = at[2] / length, fx = -rz, fz = rx; // the locator's right, and level across it
    const float ahead = fx * at[8] + fz * at[10] < 0.f ? -1.f : 1.f;
    for (const int row : {0, -1, 1, -2, 2, -3, 3})
        for (const int column : {0, 1, -1, 2, -2, 3, -3}) {
            if (!row && !column) continue;
            const float a = 1.2f * static_cast<float>(column), b = 1.2f * ahead * static_cast<float>(row), distance = std::hypot(a, b);
            const float x = at[12] + rx * a + fx * b, z = at[14] + rz * a + fz * b;
            const auto here = ground(x, *floor, z);
            if (!here || std::abs(*here - *floor) > .25f * distance) continue;
            bool clear = true;
            for (const auto& [u, v] : {std::array{.45f, 0.f}, std::array{-.45f, 0.f}, std::array{0.f, .45f}, std::array{0.f, -.45f}}) {
                const auto around = ground(x + u, *here, z + v);
                clear = clear && around && std::abs(*around - *here) < .15f;
            }
            const float dy = *here - *floor, full = std::hypot(distance, dy);
            const Vec3 direction{(x - at[12]) / full, dy / full, (z - at[14]) / full};
            for (const auto& [height, radius] : {std::array{.55f, .3f}, std::array{1.2f, .4f}})
                clear = clear && !world.sphere_cast({at[12], *floor + height, at[14]}, direction, full, radius, false);
            if (clear && !--slot) {
                auto out = at;
                out[12] = x, out[13] += dy, out[14] = z;
                return out;
            }
        }
    return at;
}

} // namespace online_play
