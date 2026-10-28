#include "skate3/anim/input/graph_intents.hpp"
#include "skate3/anim/input/native_math.hpp"

namespace skate3::anim::input {

float apply_filter(float value, std::uint32_t kind) {
    const float pi = bits(0x40490fdb);
    const float half_pi = bits(0x3fc90fdb);
    switch (kind) {
    case 0: return value;
    case 1: return value * -1.0f;
    case 2: return std::fabs(value);
    case 3: return value >= 0.0f ? 1.0f - value : -1.0f - value;
    case 4: {
        const float lower = -value >= 0.0f ? 0.0f : value;
        return 1.0f - lower >= 0.0f ? lower : 1.0f;
    }
    case 5: return value >= 0.0f ? pi - value : -pi - value;
    case 6: {
        const float rotated = value - half_pi;
        return rotated < -pi ? rotated + bits(0x40c90fdb) : rotated;
    }
    default: {
        const float rotated = value + half_pi;
        return rotated > pi ? rotated - bits(0x40c90fdb) : rotated;
    }
    }
}

float filter_chain(float value, const std::array<std::uint32_t, 4>& filters, std::optional<std::pair<bool, bool>> stance) {
    if (stance) {
        const std::array<bool, 4> enabled{true, true, stance->first, stance->second};
        for (std::size_t i = 0; i < 4; ++i)
            if (enabled[i] && filters[i] <= 7) value = apply_filter(value, filters[i]);
    }
    return value;
}

IntentMutation CreateMgIntent::emit(std::optional<float> action_value, std::optional<std::pair<bool, bool>> stance) const {
    const std::optional<float> value = action_value ? action_value : default_value;
    if (!value) return IntentMutation::remove();
    return IntentMutation::set(filter_chain(scale * *value, filters, stance));
}

IntentMutation CreateMgIntent::enter(bool& created_this_frame, std::optional<float> action_value,
                                     std::optional<std::pair<bool, bool>> stance) const {
    const IntentMutation result = emit(action_value, stance);
    created_this_frame = true;
    return result;
}

IntentMutation CreateMgIntent::update(bool& created_this_frame, std::optional<float> action_value,
                                      std::optional<std::pair<bool, bool>> stance) const {
    IntentMutation result;
    if (on_update) result = emit(action_value, stance);
    else if (!created_this_frame) result = IntentMutation::remove();
    else result = IntentMutation::none();
    created_this_frame = false;
    return result;
}

void attach_intent(std::optional<float> value, bool set_skeleton, const std::function<void(float)>& packet,
                   const std::function<void(float)>& skeleton) {
    if (!value) return;
    packet(*value);
    if (set_skeleton) skeleton(*value);
}

namespace {
float cap(float value, float limit) { return value - limit >= 0.0f ? limit : value; }
} // namespace

void BodyFlipSignal::begin(BodyFlipSettings settings) {
    gesture_time_ = settings.gesture_window;
    takeoff_time_ = settings.takeoff_window;
}

std::optional<std::size_t> BodyFlipSignal::update(std::array<bool, 2> present, std::uint32_t filtered_category, float dt,
                                                  BodyFlipSettings settings) {
    std::optional<std::size_t> index;
    for (std::size_t i = 0; i < present.size(); ++i)
        if (present[i]) {
            index = i;
            break;
        }
    if (index) {
        gesture_time_ = 0.0f;
        selected_ = index;
    } else {
        gesture_time_ = cap(gesture_time_ + dt, settings.gesture_window);
    }
    const bool gesture = gesture_time_ < settings.gesture_window;
    takeoff_time_ = filtered_category == 2 ? cap(takeoff_time_ + dt, settings.takeoff_window) : 0.0f;
    const bool takeoff = !(takeoff_time_ <= 0.0f) && takeoff_time_ < settings.takeoff_window;
    return gesture && takeoff ? selected_ : std::nullopt;
}

} // namespace skate3::anim::input
