#pragma once
// Hand family: HandBusy / MaintainShove services (motion_hand_services.rs;
// HandBusy factory 82BC8B08, Begin 82BAB4D0, End 82BAB588; MaintainShove
// factory 82BCB1C8, Update 82BBD690, End 82BBD6E8) and Shove (motion_shove.rs;
// ctor 82BBCCF0, Begin 82BBCDD0, Update 82BBCDF0, End 82BBD540).
// RECOVERED per reference.
#include "skate3/anim/motion/common.hpp"

namespace skate3::anim::motion {
class MotionHost;
}

namespace skate3::anim::motion::hand {

enum class Hand : std::uint8_t { Backside, Frontside };

struct Operation {
    enum class Kind : std::uint8_t { HandBusy, MaintainShove };
    Kind kind{};
    Hand hand{}; // HandBusy: "hand" == "bs" (strcmp 82AE89B0) else Frontside; default "bs"
    bool operator==(const Operation&) const = default;
};
std::optional<Operation> parse(const graph::Attributes& a);

// One persistent owner shared by all graph instances and hand consumers.
struct HandServices {
    std::array<std::uint32_t, 2> busy_hands{};
    bool keep_shove_channels{};
    // Implemented (complete).
    void execute(const Operation& operation, Phase phase, MotionAnimation& animation);
    // The counter/latch half of execute; true when MaintainShove End asks for
    // the SkitchAntic premature end. Public so the reference unit tests
    // (motion_hand_services/tests.rs, a child module there) can drive it.
    bool apply(const Operation& operation, Phase phase);
};

// ---------------------------------------------------------------- Shove
struct ShoveOperation {
    std::string selection;          // Selection (required)
    std::string selection_board;    // SelectionBrd, default ""
    std::string anticipation;       // Antic (required)
    std::string anticipation_board; // AnticBrd, default ""
    bool operator==(const ShoveOperation&) const = default;
};
// Throws "Shove requires Selection" / "Shove requires Antic".
std::optional<ShoveOperation> parse_shove(const graph::Attributes& a);

struct ShovePhysical {
    bool interaction_trigger{};      // PhysOutInteraction (bundle52)+56
    std::array<float, 4> direction{}; // PhysOutGround 240
    bool in_biped_category{};        // PhysOutState 75
    bool board_on_ground{};          // PhysOutOffboard 311
    float animation_height{};        // PhysOutAnimation 72
};

struct ShoveState {
    float angle{};
    // Native instance 12 records the anticipation selection. Update does not
    // use this cache to replace the newly observed board state.
    bool board_anticipation{};

    // 82BBCDD0 clears both fields; this does not terminate any channel.
    void begin();
    // Update 82BBCDF0: SkitchAntic / Shove channels and ShoveDirection /
    // GstrDistToCog parameters; mirrored is the live animation stance.
    void update(const ShoveOperation& operation, MotionAnimation& animation, const ShovePhysical& physical,
                const std::array<std::uint32_t, 2>& busy_hands, bool mirrored);
    // End 82BBD540: SpecificMotionGraph virtual 212 = 8258FC30 (bit 18,
    // MaintainShove's retention flag); virtual 44 is EndChannelPrematurely
    // 82D1D6A8, preserving fade timing.
    void end(MotionAnimation& animation, bool keep_channels);
};

// 82BBD250..D390: original one-refinement reciprocal followed by 82473B98.
// Unlike the left-stick angle, a zero direction has no extra zero-vector guard.
float shove_direction_angle(const std::array<float, 4>& direction, bool mirrored);

// Shove lifecycle (motion_execute_leaf.rs Shove arm).
void execute_shove(MotionHost& host, const ShoveOperation& operation, ShoveState& state, Phase phase);

} // namespace skate3::anim::motion::hand
