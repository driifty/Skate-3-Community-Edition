#pragma once
// Gesture family: the TU3 gesture catalog used by HasGestureIntent
// (skate-game input/gesture_catalog.rs, 82BA10C0 -> 82BA07F0; catalog built by
// 82B98DB8 -> 82B98F70) and CharacterGesture / EndGesture
// (motion_character_gesture.rs: 82BAA320, instance 82BAADD0, helpers
// 82BAAFB0/82BAB080/82BAB258/82BAAED8). Allocation and channel names are owned
// here; the original entry/cycle/exit decisions and channel timing are kept.
// RECOVERED per reference.
#include "skate3/anim/motion/common.hpp"
#include <functional>

namespace skate3::anim::motion {
class MotionHost;
}

namespace skate3::anim::motion::gesture {

enum class Group : std::uint8_t { Square, Nose, Tail, Nose90, Tail90, NoseN90, TailN90 };
// 82BA0F78 case-sensitive: Square, Nose, Tail, 90Nose, 90Tail, N90Nose, N90Tail.
// Throws "HasGestureIntent has undefined group `<name>`".
Group parse_group(std::string_view name);
// 82BA07F0 tests key presence only: 30 common keys plus the rotated map's 15.
bool has_intent(Group group, const std::function<bool(std::string_view)>& has);

struct GesturePublication {
    std::uint32_t gesture{}; // 8258FB30: specific MotionGraph +CE4 (byte CE8 = 1)
    bool down{};             // 8258FB38: byte CE9 from direction == Down
    bool operator==(const GesturePublication&) const = default;
};

// motion_character_gesture.rs CharacterGestureInputs.
struct CharacterGestureInputs {
    // Actor 20 resolves IMotionGraph (8258F180); virtual 16 returns this map.
    const IntentMap& motion_intents;
    // Specific MotionGraph +C58/C5C. Nonzero counts make a hand busy.
    std::array<std::uint32_t, 2> busy_hands{};
    std::uint32_t filtered_state{};
    bool ground321{};
    bool board_held311{};
    bool state_offboard75{};
    // PhysOutAnimation +72, used only while a gesture is active.
    float distance_to_cog{};
    // ISkaterAnim virtual 56: Up, Down, Left, Right gesture catalog indices.
    std::optional<std::array<std::uint32_t, 4>> selections;
    // ISkaterAnim virtual 120, evaluated by 82B988B8.
    bool suppress_up{};
    // Actor +44 virtual 24. When true ForceBrake does not suppress a start.
    bool force_brake_bypass{};
};

// Allocation 82BAAE70/7C/88/8C: no channel is owned until a gesture starts.
struct CharacterGesture {
    bool active{};
    std::int32_t stage{-1};
    std::int32_t direction{-1};
    std::int32_t hands{-1};
    // EndGesture 82BAA320's explicit teardown path: end all gesture-owned
    // channels in reverse owner order and clear the persistent selection state.
    void end(MotionAnimation& animation);
    // CharacterGesture 82BAA320 Update. An empty result retires the previous
    // publication. Throws the reference's errors.
    std::optional<GesturePublication> update(MotionAnimation& animation, const CharacterGestureInputs& input);

private:
    void next_stage(MotionAnimation& animation, const CharacterGestureInputs& input, std::int32_t next);
    void clear_active();
};

// CharacterGesture Update (phase 1 builds CharacterGestureInputs from the host
// publications, motion_execute_leaf.rs); Begin/End are empty.
void execute_character_gesture(MotionHost& host, CharacterGesture& state, Phase phase);

} // namespace skate3::anim::motion::gesture
