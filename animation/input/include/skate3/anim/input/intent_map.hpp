#pragma once
// ActionGraph intent identity and storage used by the input layer.
// Port of skate-core animation/skeleton_input/name.rs (`encode`),
// animation/playback_parameters.rs (`intent_key`) and graph/intents.rs
// (`IntentMap`). Kept local so this module stays independent of the graph
// module; the encoding is identical (both port the same reference).
// Provenance: RECOVERED per reference (FastString 823C3BF8, six words of the
// 82382B50 encoding; five-word text encoding 823C3C78).
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string_view>

namespace skate3::anim::input {

// Encodes up to 30 bytes, stopping at NUL; signed bytes, no alphabet check,
// native case folding and wrapping word arithmetic.
using EncodedName = std::array<std::uint32_t, 5>;
EncodedName encode_name(std::span<const std::uint8_t> text);
EncodedName encode_name(std::string_view text);

// Six-word identifier: the five-word encoding plus a sixth word encoding bytes
// 30.. when the first 30 bytes hold no NUL.
using IntentKey = std::array<std::uint32_t, 6>;
IntentKey intent_key(std::string_view text);

// Canonical intent map: names that encode identically are aliases sharing one
// value, most recent write wins (case-insensitive by construction).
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

} // namespace skate3::anim::input
