#pragma once
// Native riding leaves (motion_native.rs): StoreLandingData 82BAFFF0, EndShimmy
// 82BBCC58, SetScoreAugmentation 82BBFB28, the score packet (82595D08) and the
// ScoringTrick operation (motion_scoring_trick.rs, 82BCC030/82BBFA88).
// RECOVERED per reference.
#include "skate3/anim/motion/common.hpp"
#include "skate3/anim/motion/riding.hpp"

namespace skate3::anim::motion::native {

struct Physical {
    std::array<float, 4> centre_of_mass_velocity{}; // PhysOutSystemReckoning 16
    std::array<float, 4> system_up{};               // ... 96
    std::array<float, 4> board_reckoning_z{};       // PhysOutGround 32
    std::array<std::array<float, 4>, 4> board_reckoning{}; // PhysOutGround 0/16/32/48
};

struct GesturePhysical {
    bool ground321{};
    bool state_offboard75{};
    std::optional<std::array<std::uint32_t, 4>> selections; // host gesture preferences
    bool suppress_up{};
    bool force_brake_bypass{};
};

struct Operation {
    enum class Kind : std::uint8_t { StoreLandingData, EndShimmy, Score };
    Kind kind{};
    float blend_time{};      // EndShimmy "blendtime", default 0x3e4ccccd
    std::uint32_t regular{}; // Score: augment
    std::uint32_t mirrored{}; // Score: mirrorAugment (absent inherits augment)
    bool operator==(const Operation&) const = default;
};
// Throws for an unknown augmentation and for mirrorAugment=Switching (82BBFE98
// leaves the mirror slot uninitialized).
std::optional<Operation> parse(const graph::Attributes& a);

// MotionGraph full-object 5924 and 5948 (motion_scoring_trick.rs Names).
struct ScoreNames {
    std::optional<AttributeName> first;
    std::optional<AttributeName> second;
};

struct ScorePacket {
    std::optional<std::pair<AttributeName, std::array<float, 2>>> handplant;
    std::optional<std::pair<AttributeName, std::array<float, 2>>> grab; // ScoringGrabs 82BBEF60
    ScoreNames trick_names;
    std::optional<std::uint32_t> name;
    std::uint32_t flags{};
    // Implemented (82595D08).
    void set(std::uint32_t value);
};

// CreateInstance 82BBAA98 seeds velocity 0 and prior-air false.
struct LandingData {
    float previous_velocity{};
    bool was_air{};
};
// StoreLandingData Update (LandingData::update): an air entry clears the last
// good landing velocity; a descending COM.up dot below the previous one stores
// its magnitude.
void store_landing_data(LandingData& state, std::uint32_t category, const Physical& physical, riding::RidingState& riding);

// EndShimmy 82BBCC58 (implemented).
void end_shimmy(MotionAnimation& animation, float seconds);

// ScoringTrick (motion_scoring_trick.rs): "trick" is required.
struct ScoringTrick {
    AttributeName trick{};
    bool operator==(const ScoringTrick&) const = default;
};
ScoringTrick parse_scoring_trick(const graph::Attributes& a);
// Vtable 823214D0: Update publishes both names and bit 24 (implemented).
void execute(const ScoringTrick& operation, ScoreNames& names, std::uint32_t& flags, Phase phase);

} // namespace skate3::anim::motion::native
