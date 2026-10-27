// Intent identity/storage, intent handlers and NumericCondition. Provenance per
// declaration in graph_intents.hpp.
#include "skate3/anim/graph_intents.hpp"
#include <bit>
#include <cmath>
#include <utility>

namespace skate3::anim::graph {

EncodedName encode_name(std::span<const std::uint8_t> text) {
    EncodedName words{};
    std::size_t position = 0;
    while (position < 30 && position < text.size() && text[position] != 0) {
        std::uint32_t weight = 79'235'168u; // 38^5, exactly the native first weight.
        const std::size_t word = position / 6;
        unsigned count = 0;
        while (count < 6 && position < text.size() && text[position] != 0) {
            const std::int32_t byte = static_cast<std::int8_t>(text[position]);
            const std::int32_t digit = byte >= 97 ? byte - 86 : byte > 90 ? byte - 58 : byte > 57 ? byte - 54 : byte - 47;
            words[word] += static_cast<std::uint32_t>(digit) * weight; // wrapping word arithmetic
            weight /= 38;
            ++count;
            ++position;
        }
    }
    return words;
}

EncodedName encode_name(std::string_view text) {
    return encode_name(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
}

IntentKey intent_key(std::string_view text) {
    const std::span<const std::uint8_t> bytes(reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
    const EncodedName first = encode_name(bytes);
    std::uint32_t tail = 0;
    if (bytes.size() > 30) {
        bool nul = false;
        for (std::size_t i = 0; i < 30; ++i) nul = nul || bytes[i] == 0;
        if (!nul) tail = encode_name(bytes.subspan(30))[0];
    }
    return {first[0], first[1], first[2], first[3], first[4], tail};
}

std::optional<float> IntentMap::insert(std::string_view name, float value) {
    const auto [it, inserted] = values_.try_emplace(intent_key(name), value);
    if (inserted) return std::nullopt;
    const float previous = it->second;
    it->second = value;
    return previous;
}
std::optional<float> IntentMap::get(std::string_view name) const {
    const auto it = values_.find(intent_key(name));
    if (it == values_.end()) return std::nullopt;
    return it->second;
}
std::optional<float> IntentMap::remove(std::string_view name) {
    const auto it = values_.find(intent_key(name));
    if (it == values_.end()) return std::nullopt;
    const float previous = it->second;
    values_.erase(it);
    return previous;
}
bool IntentMap::contains(std::string_view name) const { return values_.contains(intent_key(name)); }

void apply(IntentMap& map, std::string_view name, IntentMutation mutation) {
    switch (mutation.kind) {
    case IntentMutation::Kind::None: break;
    case IntentMutation::Kind::Set: map.insert(name, mutation.value); break;
    case IntentMutation::Kind::Remove: map.remove(name); break;
    }
}

IntentMutation ConstMgIntent::begin() {
    created_ = true;
    return IntentMutation::set(value);
}

IntentMutation ConstMgIntent::update() {
    const IntentMutation mutation = on_update || created_ ? IntentMutation::none() : IntentMutation::remove();
    created_ = false;
    return mutation;
}

IntentMutation TimeMgIntent::update(std::optional<float> action_value, float dt) {
    if (action_value) {
        elapsed += dt;
        return IntentMutation::set(elapsed);
    }
    elapsed = 0.0f;
    return IntentMutation::remove();
}

bool NumericCondition::matches(float value) const {
    const float v = absolute ? std::fabs(value) : value;
    switch (comparison) {
    case Comparison::None: return false;
    case Comparison::Equal: return v == threshold;
    case Comparison::NotEqual: return v != threshold;
    case Comparison::Greater: return v > threshold;
    case Comparison::Less: return v < threshold;
    case Comparison::GreaterEqual: return !(v < threshold);
    case Comparison::LessEqual: return !(v > threshold);
    case Comparison::GreaterAbsolute: return std::fabs(v) > threshold;
    }
    return false; // 82C12AD8: ordinals above 7 return 0.
}

NumericCondition parse_numeric_condition(const Attributes& attributes) {
    NumericCondition result;
    result.absolute = attributes.boolean_byte("abs", 0) != 0;
    if (const auto value = attributes.text("comparison")) {
        result.comparison = *value == "NotEqual" ? Comparison::NotEqual
                          : *value == "GreaterThan" ? Comparison::Greater
                          : *value == "LessThan" ? Comparison::Less
                          : *value == "GreaterEqual" ? Comparison::GreaterEqual
                          : *value == "LessEqual" ? Comparison::LessEqual
                          : Comparison::Equal; // "Equals" and unrecognized keep the ctor's Equal
        result.threshold = std::bit_cast<float>(attributes.float_bits("value", 0));
        return result;
    }
    static constexpr std::pair<Comparison, std::string_view> fields[] = {
        {Comparison::Equal, "equal"},          {Comparison::NotEqual, "notEqual"},
        {Comparison::Greater, "greater"},      {Comparison::GreaterAbsolute, "greaterThanAbs"},
        {Comparison::Less, "less"},            {Comparison::GreaterEqual, "greaterEqual"},
        {Comparison::LessEqual, "lessEqual"},
    };
    for (const auto& [comparison, field] : fields) {
        if (attributes.get(field)) {
            result.comparison = comparison;
            result.threshold = std::bit_cast<float>(attributes.float_bits(field, 0));
            return result;
        }
    }
    result.comparison = Comparison::None;
    result.threshold = std::bit_cast<float>(std::uint32_t{0}); // .rdata 82165A10
    return result;
}

} // namespace skate3::anim::graph
