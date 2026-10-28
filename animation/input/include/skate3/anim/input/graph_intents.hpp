#pragma once
// Input-side graph intent boundaries: CreateMGIntentFromAGIntent filters and
// lifecycle, AttachIntent, and BodyFlippingSignal. Port of skate-core
// input/{graph_intents,body_flip_signal}.rs. The graph host owns the maps;
// these return explicit mutations. Provenance: RECOVERED per reference.
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>

namespace skate3::anim::input {

// Complete 82BA0C20. Ordinals from 82BA0A48 and the stock filter names
// (0 none, 1 negate, 2 abs, 3 one-minus, 4 clamp01, 5 pi-minus, 6 -half-pi
// wrap, 7+ +half-pi wrap).
float apply_filter(float value, std::uint32_t kind);
// Ordinals filter1, filter2, fakieFilter, mirrorFilter. A missing stance
// component (nullopt) bypasses every filter (82BA2930); kinds > 7 are skipped.
// `stance` = (fakie, mirrored).
float filter_chain(float value, const std::array<std::uint32_t, 4>& filters, std::optional<std::pair<bool, bool>> stance);

struct IntentMutation {
    enum class Kind : std::uint8_t { None, Remove, Set };
    Kind kind{Kind::None};
    float value{};
    static IntentMutation none() { return {Kind::None, 0.0f}; }
    static IntentMutation remove() { return {Kind::Remove, 0.0f}; }
    static IntentMutation set(float v) { return {Kind::Set, v}; }
    bool operator==(const IntentMutation&) const = default;
};

// CreateMGIntentFromAGIntent: emit 82BA2790, enter 82BA26F0, update 82BA2728,
// exit 82BA2788 -> 82BA28B8.
struct CreateMgIntent {
    bool on_update{};
    std::optional<float> default_value;
    float scale{};
    std::array<std::uint32_t, 4> filters{};

    IntentMutation emit(std::optional<float> action_value, std::optional<std::pair<bool, bool>> stance) const;
    IntentMutation enter(bool& created_this_frame, std::optional<float> action_value,
                         std::optional<std::pair<bool, bool>> stance) const;
    // onUpdate=false removes on subsequent updates.
    IntentMutation update(bool& created_this_frame, std::optional<float> action_value,
                          std::optional<std::pair<bool, bool>> stance) const;
    IntentMutation exit() const { return IntentMutation::remove(); }
};

// Complete 82BB5AE0 at resolved lookup/sink boundaries: the packet sink first,
// then the optional skeleton sink with the same value.
void attach_intent(std::optional<float> value, bool set_skeleton, const std::function<void(float)>& packet,
                   const std::function<void(float)>& skeleton);

// BodyFlippingSignal 82BA3380/33B8/35E0/3790. Both windows update on every
// call before deciding whether to create or remove the motion intent.
struct BodyFlipSettings {
    float gesture_window{};  // anim_motion.extend_bodyflip_gesture
    float takeoff_window{};  // anim_motion.extend_takeoff_point
};
class BodyFlipSignal {
public:
    void begin(BodyFlipSettings settings);
    // `present`: presence (not value) of keys 830C01B4 (FrontFlip) then
    // 830BE3A8 (BackFlip). Some(index) sets only that intent to 1; nullopt
    // removes both keys.
    std::optional<std::size_t> update(std::array<bool, 2> present, std::uint32_t filtered_category, float dt,
                                      BodyFlipSettings settings);

private:
    float gesture_time_{};
    float takeoff_time_{};
    std::optional<std::size_t> selected_;
};

} // namespace skate3::anim::input
