#include "skate3/anim/input/controller.hpp"
#include "skate3/anim/input/native_math.hpp"
#include <algorithm>
#include <stdexcept>

namespace skate3::anim::input {

// ---- xbox.rs ----------------------------------------------------------------
namespace {
// fsel(-value, +0, value), including the native signed-zero selection.
float positive(float value) { return -value >= 0.0f ? 0.0f : value; }

std::array<float, 4> condition(std::array<std::int16_t, 2> stick) {
    const float x = static_cast<float>(stick[0]) * bits(0x38000000);
    const float y = static_cast<float>(stick[1]) * bits(0x38000000);
    const float squared = std::fma(y, y, x * x);
    const float length = magnitude(squared);
    float factor;
    if (length < bits(0x3a83126f)) {
        factor = 0.0f;
    } else {
        const float scaled = (length - 0.25f) * bits(0x3fb6db6e);
        const float bounded = scaled < 0.0f ? 0.0f : (scaled > 1.0f ? 1.0f : scaled);
        factor = bounded / length;
    }
    const float cx = factor * x;
    const float cy = factor * y;
    return {positive(cx), positive(-cx), positive(cy), positive(-cy)};
}
} // namespace

std::array<float, 24> player_input_round_trip(const std::array<float, 24>& buttons) {
    constexpr float one_127th = bits(0x3C010204u), one_255th = bits(0x3B808081u); // Unpack 0.007874016 / 0.003921569
    std::array<float, 24> out{};
    for (std::size_t slot = 0; slot < 16; ++slot)
        if (slot != 10 && slot != 11) out[slot] = buttons[slot] > 0.0f ? 1.0f : 0.0f;
    for (const std::size_t slot : {10u, 11u}) {
        const auto packed = static_cast<std::uint8_t>(static_cast<std::int64_t>(buttons[slot] * 255.0f));
        out[slot] = static_cast<float>(packed) * one_255th;
    }
    for (const auto& [positive, negative] : {std::pair<std::size_t, std::size_t>{16, 17}, {18, 19}, {20, 21}, {22, 23}}) {
        const auto packed = static_cast<std::int8_t>(static_cast<std::int32_t>((buttons[positive] - buttons[negative]) * 127.0f));
        out[positive] = packed > 0 ? static_cast<float>(packed) * one_127th : 0.0f;
        out[negative] = packed < 0 ? static_cast<float>(packed) * -one_127th : 0.0f;
    }
    return out;
}

std::array<float, 24> convert_xbox(const XboxState& state, std::uint8_t device_byte_13) {
    std::array<float, 24> result{};
    for (unsigned bit = 0; bit < 10; ++bit) result[bit] = (state.buttons & (1u << bit)) != 0 ? 1.0f : 0.0f;
    result[10] = static_cast<float>(state.triggers[0]) * bits(0x3b808081);
    result[11] = static_cast<float>(state.triggers[1]) * bits(0x3b808081);
    for (unsigned bit = 12; bit < 16; ++bit) result[bit] = (state.buttons & (1u << bit)) != 0 ? 1.0f : 0.0f;
    const auto left = condition(state.left);
    const auto right = condition(state.right);
    std::copy(left.begin(), left.end(), result.begin() + 16);
    std::copy(right.begin(), right.end(), result.begin() + 20);
    if (device_byte_13 != 0)
        for (const std::size_t slot : {10u, 11u, 21u, 22u}) result[slot] = 0.0f;
    return result;
}

// ---- pad.rs -----------------------------------------------------------------
Pad Pad::from_records(std::vector<std::array<std::uint32_t, 4>> records) {
    Pad pad;
    pad.count_ = records.size();
    pad.records_ = std::move(records);
    return pad;
}

Pad Pad::from_storage(std::vector<std::array<std::uint32_t, 4>> records, std::size_t count) {
    if (count > records.size()) throw std::invalid_argument("Pad count exceeds its record storage");
    Pad pad;
    pad.records_ = std::move(records);
    pad.count_ = count;
    return pad;
}

void Pad::update(std::span<const float> values) {
    if (values.size() > count_) {
        if (values.size() > records_.size()) records_.resize(values.size(), {0, 0, 0, 0});
        std::fill(records_.begin() + static_cast<std::ptrdiff_t>(count_),
                  records_.begin() + static_cast<std::ptrdiff_t>(values.size()), std::array<std::uint32_t, 4>{});
    }
    count_ = values.size();
    for (std::size_t i = 0; i < values.size() && i < records_.size(); ++i) {
        auto& record = records_[i];
        const float value = values[i];
        record[0] = word(value);
        const std::uint32_t down = value > 0.5f ? 1u : 0u;
        const std::uint32_t held = (record[1] >> 8) & 255u;
        if (static_cast<std::int32_t>(record[3]) < 3) {
            record[3] = record[3] + 1u;
            record[1] &= 0xffffu;
        } else if (down == held) {
            record[1] &= 0xffffu;
        } else {
            record[1] = (record[1] & 255u) | (down << 8) | (down != 0 ? (1u << 24) : (1u << 16));
            record[3] = 0;
        }
        if ((record[1] & 0xff00u) != 0) {
            if (record[2] == 0) {
                record[1] = (record[1] & ~255u) | 1u;
                record[2] = 24;
            } else {
                record[2] = record[2] - 1u;
                if (record[2] == 0) {
                    record[1] = (record[1] & ~255u) | 1u;
                    record[2] = 12;
                } else {
                    record[1] &= ~255u;
                }
            }
        } else {
            record[2] = 0;
            record[1] &= ~255u;
        }
    }
}

// ---- history.rs -------------------------------------------------------------
HistoryRecord::HistoryRecord(std::span<const float> values) {
    if (values.size() > max_pad_values) throw std::invalid_argument("History record holds at most 24 values");
    std::copy(values.begin(), values.end(), values_.begin());
    count_ = values.size();
}

void PadHistory::publish(std::span<const HistoryRecord> records) {
    if (records.size() > device_slots) throw std::invalid_argument("History batch holds at most four devices");
    std::copy(records.begin(), records.end(), batches_[write_].begin());
    write_ = (write_ + 1) % history_capacity;
}

bool PadHistory::drain_to_latest(std::array<Pad, device_slots>& pads) {
    if (empty()) return false;
    std::size_t latest = read_;
    while ((read_ + 1) % history_capacity != write_) {
        read_ = (read_ + 1) % history_capacity;
        latest = read_;
    }
    for (std::size_t device = 0; device < device_slots; ++device) pads[device].update(batches_[latest][device].values());
    return true;
}

// ---- gameplay_map.rs --------------------------------------------------------
namespace {
constexpr float axis_low = -1.0f, unit_low = 0.0f, high = 1.0f;
}
const std::array<ActionInfo, 18> gameplay_actions{{
    {64, "GP_LStickX", "LStickR-LStickL", "left_stick_x", axis_low, high},
    {65, "GP_LStickY", "LStickU-LStickD", "left_stick_y", axis_low, high},
    {66, "GP_LStickIn", "LStick", "left_stick_click", unit_low, high},
    {67, "GP_RStickX", "RStickR-RStickL", "right_stick_x", axis_low, high},
    {68, "GP_RStickY", "RStickU-RStickD", "right_stick_y", axis_low, high},
    {69, "GP_RStickIn", "RStick", "right_stick_click", unit_low, high},
    {70, "GP_LTrigger", "LTrigger", "left_trigger", unit_low, high},
    {71, "GP_RTrigger", "RTrigger", "right_trigger", unit_low, high},
    {72, "GP_LBumper", "LBumper", "left_bumper", unit_low, high},
    {73, "GP_RBumper", "RBumper", "right_bumper", unit_low, high},
    {74, "GP_UDPad", "DPadU", "dpad_up", unit_low, high},
    {75, "GP_DDPad", "DPadD", "dpad_down", unit_low, high},
    {76, "GP_LDPad", "DPadL", "dpad_left", unit_low, high},
    {77, "GP_RDPad", "DPadR", "dpad_right", unit_low, high},
    {78, "GP_XFace", "X", "x", unit_low, high},
    {79, "GP_YFace", "Y", "y", unit_low, high},
    {80, "GP_AFace", "A", "a", unit_low, high},
    {81, "GP_BFace", "B", "b", unit_low, high},
}};

const ActionInfo* action_by_key(std::string_view key) {
    for (const auto& action : gameplay_actions)
        if (action.key == key) return &action;
    return nullptr;
}

GameplayActions GameplayActions::from_pad(const Pad& pad) {
    const auto value = [&](std::size_t slot) {
        return pad.count() == 0 ? 0.0f : bits(pad.records().at(slot)[0]);
    };
    return GameplayActions(std::array<float, 18>{
        value(16) - value(17), value(18) - value(19), value(6), value(20) - value(21), value(22) - value(23), value(7),
        value(10), value(11), value(8), value(9), value(0), value(1), value(2), value(3), value(14), value(15),
        value(12), value(13)});
}

float GameplayActions::value(std::uint32_t action) {
    if (action < 64) throw std::out_of_range("gameplay action below 64");
    return values_.at(action - 64);
}

std::uint8_t GameplayActions::state(std::uint32_t action) { return value(action) != 0.0f ? 1 : 0; }

// ---- controller.rs ----------------------------------------------------------
void RawControllerInput::set_bit(unsigned bit, std::uint8_t value) {
    words_[6] = (words_[6] & ~(1u << bit)) | (static_cast<std::uint32_t>(value & 1u) << bit);
}

void RawControllerInput::update(const RawControllerInput& previous, ActionMap& map, bool state_502, bool state_104) {
    constexpr std::array<std::uint32_t, 6> axes{64, 65, 67, 68, 70, 71};
    for (std::size_t slot = 0; slot < axes.size(); ++slot) words_[slot] = word(map.value(axes[slot]));
    constexpr std::array<std::pair<std::uint32_t, unsigned>, 4> buttons{{{66, 31}, {69, 30}, {72, 29}, {73, 28}}};
    for (const auto& [action, bit] : buttons) set_bit(bit, map.state(action));
    constexpr std::uint32_t both = (1u << 29) | (1u << 28);
    if ((words_[6] & both) == both) {
        const std::uint32_t prior = previous.words_[6] & both;
        if ((prior == (1u << 29) || prior == (1u << 28)) && (state_502 || state_104))
            words_[6] = (words_[6] & ~both) | prior;
        else
            words_[6] &= ~(1u << 28);
    }
    for (std::uint32_t action = 74; action <= 81; ++action) set_bit(101 - action, map.state(action));
}

void DerivedControllerInput::initialize() {
    const std::uint32_t flags_last = words_[6] & 0x000f'ffffu;
    const std::uint32_t flags_current = words_[13] & 0x000f'ffffu;
    words_.fill(0);
    words_[6] = flags_last;
    words_[13] = flags_current;
    std::fill(words_.begin() + 16, words_.begin() + 20, 0x7eff'ffffu);
}

void DerivedControllerInput::advance_or_reset(std::size_t slot, bool advance, float timestep) {
    words_[slot] = advance ? word(bits(words_[slot]) + timestep) : 0u;
}

void DerivedControllerInput::update(ActionMap& map, float timestep, bool state_502, bool state_104,
                                    const MagnitudeHeldSettings& settings) {
    std::array<std::uint32_t, 7> previous_words{};
    std::copy(words_.begin() + 7, words_.begin() + 14, previous_words.begin());
    const RawControllerInput previous(previous_words);
    std::copy(previous_words.begin(), previous_words.end(), words_.begin());
    RawControllerInput current = previous;
    current.update(previous, map, state_502, state_104);
    std::copy(current.words().begin(), current.words().end(), words_.begin() + 7);
    for (const auto& [slot, axis] : {std::pair<std::size_t, std::size_t>{14, 4}, {15, 5}})
        advance_or_reset(slot, bits(current.words()[axis]) == 1.0f, timestep);
    const std::uint32_t before = previous.words()[6];
    const std::uint32_t now = current.words()[6];
    for (const auto& [bit, rise, fall] : {std::array<unsigned, 3>{31, 16, 17}, std::array<unsigned, 3>{30, 18, 19}}) {
        const bool was_down = (before & (1u << bit)) != 0;
        const bool is_down = (now & (1u << bit)) != 0;
        advance_or_reset(rise, !(!was_down && is_down), timestep);
        advance_or_reset(fall, !(was_down && !is_down), timestep);
    }
    for (const auto& [slot, action] : {std::pair<std::size_t, std::uint32_t>{20, 80}, {21, 81}, {22, 78}, {23, 79}})
        advance_or_reset(slot, map.state(action) != 0, timestep);
    // Native evaluates these actions again after the button timers.
    const float lx = map.value(64);
    const float ly = map.value(65);
    const float rx = map.value(67);
    const float ry = map.value(68);
    const float right = magnitude(std::fma(ry, ry, rx * rx));
    const float left = magnitude(std::fma(ly, ly, lx * lx));
    const float threshold = settings.attribute.value_or(settings.missing_attribute_value);
    // PPC ble treats unordered as false; retain that branch direction.
    advance_or_reset(24, !(left <= threshold), timestep);
    advance_or_reset(25, !(right <= threshold), timestep);
}

// ---- skate-game physics/controls.rs: PlayerUI 82898D20 ----------------------
namespace {
std::array<float, 3> cross_camera_axis(const std::array<float, 3>& a, const std::array<float, 3>& b) {
    return {std::fma(-a[2], b[1], a[1] * b[2]), std::fma(-a[0], b[2], a[2] * b[0]), std::fma(-a[1], b[0], a[0] * b[1])};
}
// Independent PC rsqrt seed with both native refinement iterations.
std::array<float, 3> normalize_camera_axis(const std::array<float, 3>& v) {
    const float squared = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    float inverse = 1.0f / std::sqrt(squared);
    for (int i = 0; i < 2; ++i) {
        const float correction = std::fma(-squared, inverse * inverse, 1.0f);
        inverse = std::fma(inverse * 0.5f, correction, inverse);
    }
    return {v[0] * inverse, v[1] * inverse, v[2] * inverse};
}
} // namespace

std::array<float, 2> offboard_camera_axes(std::array<float, 2> stick, const std::array<std::array<float, 3>, 3>& camera) {
    auto right = camera[0], up = camera[1], forward = camera[2];
    // 82898D98..DB4: |dot(world_up, camera_Z)| < literal 820ED5E8; near either
    // vertical pole the original camera axes are all retained.
    if (std::fabs(forward[1]) < bits(0x3f7d70a4)) {
        right = normalize_camera_axis(cross_camera_axis({0.0f, 1.0f, 0.0f}, forward));
        forward = normalize_camera_axis(cross_camera_axis(right, {0.0f, 1.0f, 0.0f}));
        up = normalize_camera_axis(cross_camera_axis(forward, right));
    }
    // 82898EE0..F0C: [-LeftAnalogStickLR, 0, LeftAnalogStickUD].
    const std::array<float, 3> local{-stick[0], 0.0f, stick[1]};
    std::array<float, 3> world{};
    for (std::size_t i = 0; i < 3; ++i)
        world[i] = std::fma(forward[i], local[2], std::fma(up[i], local[1], right[i] * local[0]));
    // 82898F44..FAC splits X/Z into positive/negative pad channels; stock
    // actions 64/65 subtract them again.
    const float negative_x = world[0] >= 0.0f ? 0.0f : -world[0];
    const float positive_x = world[0] > 0.0f ? world[0] : 0.0f;
    const float negative_z = world[2] >= 0.0f ? 0.0f : -world[2];
    const float positive_z = world[2] <= 0.0f ? 0.0f : world[2];
    return {positive_x - negative_x, positive_z - negative_z};
}

float OffboardActionMap::value(std::uint32_t action) {
    if (axes_) {
        if (action == 64) return (*axes_)[0];
        if (action == 65) return (*axes_)[1];
    }
    return source_.value(action);
}

std::uint8_t OffboardActionMap::state(std::uint32_t action) {
    if (axes_ && (action == 64 || action == 65)) return value(action) != 0.0f ? 1 : 0;
    return source_.state(action);
}

} // namespace skate3::anim::input
