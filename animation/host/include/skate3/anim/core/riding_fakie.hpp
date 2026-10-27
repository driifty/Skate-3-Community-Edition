#pragma once
// skate-core animation/riding_fakie.rs: UpdateRidingFakie 82BB2330. The two
// persistent clocks belong to the graph instance, so re-entering another leaf
// does not restart them.
// Provenance: RECOVERED per reference (native_arithmetic dot3 host policy).
#include <array>
#include <cstdint>
#include <optional>

namespace skate3::anim::core::riding_fakie {

struct Settings {
    float high_speed{}, low_speed{}, slowly_backwards_seconds{}, after_teleport_seconds{};
    bool operator==(const Settings&) const = default;
};
struct Physical {
    std::uint32_t category{}, grind_state{};
    bool doing_trick{};
    // PhysOutSkeleton+0, as produced by Skeleton::GetData.
    std::array<float, 4> board_axis{};
    std::array<float, 4> deck_velocity{};
    // PhysOut bundle+36, used outside filtered Ground category.
    std::array<float, 4> external_velocity{};
    float ground_projected_speed{};
};
struct State {
    float slowly_backwards{}, after_teleport{};

    // None preserves the existing fakie flag during grounded/air trick execution.
    std::optional<bool> update(const Physical& physical, float dt, const Settings& settings);
};

} // namespace skate3::anim::core::riding_fakie
