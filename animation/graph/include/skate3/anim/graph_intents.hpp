#pragma once
// Generic graph value boundaries shared by ActionGraph/MotionGraph hosts:
// intent identity and storage, the intent mutation protocol, the two
// source-backed intent handlers of skate-core graph/intent_handlers.rs, and the
// NumericCondition base used by numeric condition leaves. Concrete conditions
// and behaviours (HasAGIntent, PlayAnimation, ...) belong to the host module.
// Port of skate-core graph/{intents,intent_handlers,conditions}.rs,
// animation/skeleton_input/name.rs, animation/playback_parameters.rs
// (intent_key) and input/graph_intents.rs (IntentMutation).
#include "skate3/anim/state_graph.hpp"
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string_view>

namespace skate3::anim::graph {

// Native five-word text encoding 823C3C78 with six-character chunks 82382B50.
// Encodes up to 30 bytes, stopping at NUL. Signed bytes, no alphabet check;
// case folding, punctuation behaviour, wrapping word arithmetic and truncation
// are preserved. An encoded string, not a hash-table key. RECOVERED per
// reference (skeleton_input/name.rs).
using EncodedName = std::array<std::uint32_t, 5>;
EncodedName encode_name(std::span<const std::uint8_t> text);
EncodedName encode_name(std::string_view text);

// Six-word intent/animation identifier: the five-word encoding plus a sixth
// word encoding bytes 30.. when the first 30 bytes hold no NUL (36-byte
// FastString 823C3BF8). RECOVERED per reference (playback_parameters.rs).
using IntentKey = std::array<std::uint32_t, 6>;
IntentKey intent_key(std::string_view text);

// Canonical ActionGraph/MotionGraph intent map. Storage is ours; names that
// encode identically are aliases sharing one value, most recent write wins.
// Decoded names cannot bypass native case folding, NUL termination or the
// 36-byte limit on insert, read or removal.
class IntentMap {
public:
    std::optional<float> insert(std::string_view name, float value);
    std::optional<float> get(std::string_view name) const;
    std::optional<float> remove(std::string_view name);
    bool contains(std::string_view name) const;
    void clear() { values_.clear(); }
    std::size_t size() const { return values_.size(); }
    bool empty() const { return values_.empty(); }
    const std::map<IntentKey, float>& values() const { return values_; }
    bool operator==(const IntentMap&) const = default;

private:
    std::map<IntentKey, float> values_;
};

// Explicit intent-map write requested by an intent behaviour; the host stays
// the sole owner of the map (input/graph_intents.rs IntentMutation).
struct IntentMutation {
    enum class Kind : std::uint8_t { None, Remove, Set };
    Kind kind{Kind::None};
    float value{};
    static IntentMutation none() { return {Kind::None, 0.0f}; }
    static IntentMutation remove() { return {Kind::Remove, 0.0f}; }
    static IntentMutation set(float v) { return {Kind::Set, v}; }
    bool operator==(const IntentMutation&) const = default;
};
// Applies a mutation to `map` under `name` (Set inserts, Remove erases).
void apply(IntentMap& map, std::string_view name, IntentMutation mutation);

// TU3 CreateConstMGIntent (factory 82BC26D8, ctor 82BA1768, Begin 82BA18A0,
// Update 82BA1938, End 82BA1988/82BA1990). RECOVERED per reference.
class ConstMgIntent {
public:
    ConstMgIntent(float authored_value, bool republish_on_update) : value(authored_value), on_update(republish_on_update) {}
    // Begin publishes the authored constant and marks the instance alive.
    IntentMutation begin();
    // TU3 does not republish the constant when onUpdate is true; it keeps the
    // existing map value. A false onUpdate instance removes its value only
    // after the begin frame has elapsed.
    IntentMutation update();
    // End removes the owned intent unconditionally; instance state unchanged.
    IntentMutation end() const { return IntentMutation::remove(); }
    bool operator==(const ConstMgIntent&) const = default;

    float value;
    bool on_update;

private:
    bool created_{false};
};

// TU3 CreateMGTimeIntentFromAGIntent (factory 82BC2778, ctor 82BA3040,
// Update 82BA3158, End 82BA28B8). RECOVERED per reference.
struct TimeMgIntent {
    float elapsed{};
    // The AG lookup is an existence check only: any present value advances the
    // instance clock by dt (its amplitude is not consumed). An absent AG key
    // resets the clock and removes the MG entry.
    IntentMutation update(std::optional<float> action_value, float dt);
    // Native End removes the map entry and does not reset elapsed state.
    IntentMutation end() const { return IntentMutation::remove(); }
};

// NumericCondition ordinals as stored at condition+28 (82C126F0).
enum class Comparison : std::uint32_t {
    None = 0, Equal = 1, NotEqual = 2, Greater = 3, Less = 4, GreaterEqual = 5, LessEqual = 6, GreaterAbsolute = 7,
};

struct NumericCondition {
    Comparison comparison{Comparison::None};
    float threshold{};
    bool absolute{};

    // NumericCondition::Compare 82C12AB8 (VERIFIED). The bge/ble branches test
    // the absence of LT/GT, including unordered inputs; not >=/<=.
    bool matches(float value) const;
};

// NumericCondition constructor 82C126F0 (VERIFIED). The long `comparison`
// spelling (Equals/NotEqual/GreaterThan/LessThan/GreaterEqual/LessEqual, else
// the constructor's Equal) with threshold `value` takes precedence; otherwise
// the first present short field in native order equal, notEqual, greater,
// greaterThanAbs, less, greaterEqual, lessEqual supplies comparison and
// threshold; with none, comparison is None and the threshold stays at the
// .rdata 82165A10 word (0x00000000). `abs` is the boolean byte (default 0).
// The Rust reference reads the threshold of the field-less case from an
// attribute with an empty name, if any; the listing leaves the constant.
NumericCondition parse_numeric_condition(const Attributes& attributes);

} // namespace skate3::anim::graph
