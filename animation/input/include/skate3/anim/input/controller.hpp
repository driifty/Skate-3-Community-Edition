#pragma once
// TU3 pad -> history -> gameplay action map -> Raw/Derived controller input.
// Port of the Rust reference skate-core input/{xbox,pad,history,gameplay_map,
// tick,controller}.rs (read-only reference; addresses below are its citations).
// Provenance: RECOVERED per reference unless marked otherwise. Host arithmetic
// (see native_math.hpp); not hardware-verified Xbox arithmetic.
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace skate3::anim::input {

// ---- xbox.rs: complete TU3 Xbox pad conversion 8296D5F8 -------------------
// Fields of the native Xbox state passed by value to 8296D5F8.
struct XboxState {
    std::uint16_t buttons{};
    std::array<std::uint8_t, 2> triggers{};
    std::array<std::int16_t, 2> left{};
    std::array<std::int16_t, 2> right{};
    bool operator==(const XboxState&) const = default;
};
// All 24 native button values. `device_byte_13` is explicit: 8296D480 sets it
// only when capability SubType == 7; its meaning is not inferred here.
std::array<float, 24> convert_xbox(const XboxState& state, std::uint8_t device_byte_13);

// ==== skate3-phys ==== TU3 Sk8::PlayerInputData::Pack 828E1F98 then Unpack 828E2260 (RECOVERED from the listing; the
// Skate 2 port's Skate 3 player_input_data.rs round_trip): the local player's cache line reaches gameplay through this
// byte stream (PlayerUI::Update 82898920 packs, GameInputSK8::OnCommand 82695438 unpacks), so every consumer reads
// buttons as 0 / 1, triggers in 1/255 steps and each stick axis (positive - negative) in 1/127 steps, both truncated
// toward zero.
std::array<float, 24> player_input_round_trip(const std::array<float, 24>& buttons);

// ---- pad.rs: native pad publication 82966F30 -------------------------------
// Retained records use their big-endian words: [value bits, edge/held flags,
// repeat counter, settle counter].
class Pad {
public:
    // Empty native cInputPad: 8296D288/826986A8 initialise the count to zero.
    Pad() = default;
    // Existing initialised native records; the count is their length.
    static Pad from_records(std::vector<std::array<std::uint32_t, 4>> records);
    // Throws std::invalid_argument when count exceeds the storage.
    static Pad from_storage(std::vector<std::array<std::uint32_t, 4>> records, std::size_t count);
    std::size_t count() const { return count_; }
    const std::vector<std::array<std::uint32_t, 4>>& records() const { return records_; }
    // Complete update: growth reset, updated count on shorter polls, three-call
    // edge suppression and 24/12-call repeat intervals.
    void update(std::span<const float> values);
    bool operator==(const Pad&) const = default;

private:
    std::vector<std::array<std::uint32_t, 4>> records_;
    std::size_t count_{};
};

// ---- history.rs: controller history owner 8296D0D0 / 8296D1F0 / 82699230 ---
inline constexpr std::size_t history_capacity = 30;
inline constexpr std::size_t device_slots = 4;
inline constexpr std::size_t max_pad_values = 24;

class HistoryRecord {
public:
    HistoryRecord() = default;
    // Throws std::invalid_argument for more than 24 values.
    explicit HistoryRecord(std::span<const float> values);
    std::size_t count() const { return count_; }
    std::span<const float> values() const { return {values_.data(), count_}; }
    const std::array<float, max_pad_values>& storage() const { return values_; }
    // Failed device polls clear the publication count, retaining the words.
    void clear_count() { count_ = 0; }

private:
    std::array<float, max_pad_values> values_{};
    std::size_t count_{};
};

class PadHistory {
public:
    // 826986A8: zeroed storage, read index 0, write index 1.
    PadHistory() = default;
    std::size_t read_index() const { return read_; }
    std::size_t write_index() const { return write_; }
    // 8296D0D0 copies the registered-device prefix into one batch, then
    // advances the producer once; uncopied slots retain their contents and an
    // empty poll still advances. Throws for more than four records.
    void publish(std::span<const HistoryRecord> records);
    // 82699230 drains to the newest available batch and updates every Pad once
    // with that batch. Returns false when nothing was published.
    bool drain_to_latest(std::array<Pad, device_slots>& pads);
    // Direct batch access for the reference's retained-slot test.
    std::array<HistoryRecord, device_slots>& batch(std::size_t index) { return batches_.at(index); }

private:
    bool empty() const { return (read_ + 1) % history_capacity == write_; }
    std::array<std::array<HistoryRecord, device_slots>, history_capacity> batches_{};
    std::size_t read_{0};
    std::size_t write_{1};
};

// ---- controller.rs: evaluated native cInputMap actions ---------------------
// IDs are TU3 map indices (64..81), not XInput buttons. Implementations must
// preserve the call order; the stock expression evaluator 8296C350 and the
// loaded mapping still determine deadzones and scaling.
class ActionMap {
public:
    virtual ~ActionMap() = default;
    virtual float value(std::uint32_t action) = 0;
    virtual std::uint8_t state(std::uint32_t action) = 0;
};

// ---- gameplay_map.rs: the 18 stock gameplay expressions of 82697740 -------
struct ActionInfo {
    std::uint32_t id;            // cInputMap index
    std::string_view name;       // retail input.cfg name
    std::string_view expression; // retail expression over the 24 pad slots
    std::string_view key;        // stable snake_case key (reference SDK)
    float range_low, range_high;
};
extern const std::array<ActionInfo, 18> gameplay_actions;
const ActionInfo* action_by_key(std::string_view key);

class GameplayActions final : public ActionMap {
public:
    GameplayActions() = default;
    explicit GameplayActions(const std::array<float, 18>& values) : values_(values) {}
    // With a nonzero pad count the stock Button operands read their fixed slot
    // without a per-index check; the caller must provide the 24-slot storage
    // (throws std::out_of_range otherwise). A zero count reads 0.0 everywhere.
    static GameplayActions from_pad(const Pad& pad);
    const std::array<float, 18>& values() const { return values_; }
    // Throws std::out_of_range for an action outside 64..81.
    float value(std::uint32_t action) override;
    std::uint8_t state(std::uint32_t action) override;
    bool operator==(const GameplayActions&) const = default;

private:
    std::array<float, 18> values_{};
};

// ---- tick.rs: immutable fixed-tick input boundary --------------------------
struct TickInput {
    std::uint64_t tick{};
    GameplayActions actions;
    bool controller_available{};
};

// ---- controller.rs: RawControllerInput 82598FE0 ----------------------------
class RawControllerInput {
public:
    RawControllerInput() = default;
    explicit RawControllerInput(const std::array<std::uint32_t, 7>& words) : words_(words) {}
    const std::array<std::uint32_t, 7>& words() const { return words_; }
    // Complete 82598FE0, including simultaneous bumper arbitration and
    // retention of the low twenty bits of the destination flags word.
    void update(const RawControllerInput& previous, ActionMap& map, bool state_502, bool state_104);
    bool operator==(const RawControllerInput&) const = default;

private:
    void set_bit(unsigned bit, std::uint8_t value);
    std::array<std::uint32_t, 7> words_{}; // six binary32 axes/triggers, packed buttons
};

// Inputlistener attribute key 1F3C1C1C68AF4C23. A missing collection or
// attribute uses the live 830D0850 fallback, supplied by the caller.
struct MagnitudeHeldSettings {
    std::optional<float> attribute;
    float missing_attribute_value{};
};

// ---- controller.rs: DerivedControllerInput 825992D8 ------------------------
// Words 0..6 previous raw, 7..13 current raw (7 LX, 8 LY, 9 RX, 10 RY,
// 11 LT, 12 RT, 13 packed buttons), 14/15 full-trigger timers, 16..19 edge
// timers, 20..23 face-button held timers (A, B, X, Y), 24/25 left/right stick
// magnitude-held timers.
class DerivedControllerInput {
public:
    DerivedControllerInput() = default;
    // Requires native initialised state; no reset or inferred default.
    explicit DerivedControllerInput(const std::array<std::uint32_t, 26>& words) : words_(words) {}
    const std::array<std::uint32_t, 26>& words() const { return words_; }
    // Prefix construction 82599718: clears axes and timers, preserves the low
    // twenty flag bits of both packed raw words and seeds the four edge timers
    // from flt_822F8B34 (0x7effffff).
    void initialize();
    // Complete 825992D8: raw history, trigger/button edge timers and stick
    // magnitude-held timers. Timing uses the caller's dt without an imposed rate.
    void update(ActionMap& map, float timestep, bool state_502, bool state_104, const MagnitudeHeldSettings& settings);
    bool operator==(const DerivedControllerInput&) const = default;

private:
    void advance_or_reset(std::size_t slot, bool advance, float timestep);
    std::array<std::uint32_t, 26> words_{};
};

// ---- skate-game physics/controls.rs: PlayerUI 82898D20 offboard remap ------
// Complete numerical remap of the left stick into the native XYZ presentation
// camera basis (columns right, up, forward), used only on the off-board branch
// (category 500, no grabbed object, state != 503; the caller decides).
std::array<float, 2> offboard_camera_axes(std::array<float, 2> stick, const std::array<std::array<float, 3>, 3>& camera);

// Borrowed action map whose left-stick pair (64/65) is replaced by remapped
// off-board axes (skate-game SimulationActions). Without axes it forwards.
class OffboardActionMap final : public ActionMap {
public:
    OffboardActionMap(ActionMap& source, std::optional<std::array<float, 2>> axes) : source_(source), axes_(axes) {}
    float value(std::uint32_t action) override;
    std::uint8_t state(std::uint32_t action) override;

private:
    ActionMap& source_;
    std::optional<std::array<float, 2>> axes_;
};

} // namespace skate3::anim::input
