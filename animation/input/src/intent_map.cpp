#include "skate3/anim/input/intent_map.hpp"
#include <algorithm>

namespace skate3::anim::input {

EncodedName encode_name(std::span<const std::uint8_t> text) {
    EncodedName words{};
    std::size_t position = 0;
    while (position < 30 && position < text.size() && text[position] != 0) {
        std::uint32_t weight = 79'235'168u; // 38^5, the native first weight
        const std::size_t index = position / 6;
        unsigned count = 0;
        while (count < 6 && position < text.size() && text[position] != 0) {
            const std::int32_t byte = static_cast<std::int8_t>(text[position]);
            std::int32_t digit;
            if (byte >= 97) digit = byte - 86;
            else if (byte > 90) digit = byte - 58;
            else if (byte > 57) digit = byte - 54;
            else digit = byte - 47;
            words[index] += static_cast<std::uint32_t>(digit) * weight; // wrapping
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
    if (bytes.size() > 30 && std::find(bytes.begin(), bytes.begin() + 30, std::uint8_t{0}) == bytes.begin() + 30)
        tail = encode_name(bytes.subspan(30))[0];
    return {first[0], first[1], first[2], first[3], first[4], tail};
}

std::optional<float> IntentMap::insert(std::string_view name, float value) {
    const auto [it, inserted] = values_.try_emplace(intent_key(name), value);
    if (inserted) return std::nullopt;
    const float old = it->second;
    it->second = value;
    return old;
}

std::optional<float> IntentMap::get(std::string_view name) const {
    const auto it = values_.find(intent_key(name));
    if (it == values_.end()) return std::nullopt;
    return it->second;
}

std::optional<float> IntentMap::remove(std::string_view name) {
    const auto it = values_.find(intent_key(name));
    if (it == values_.end()) return std::nullopt;
    const float old = it->second;
    values_.erase(it);
    return old;
}

bool IntentMap::contains(std::string_view name) const { return values_.contains(intent_key(name)); }

} // namespace skate3::anim::input
