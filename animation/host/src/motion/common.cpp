// Shared helpers of the MotionGraph host port (motion/common.hpp).
#include "skate3/anim/motion/common.hpp"
#include <bit>
#include <charconv>
#include <cmath>
#include <limits>

namespace skate3::anim::motion {

void not_ported(std::string_view family, std::string_view operation) {
    throw std::runtime_error("MotionGraph " + std::string(family) + " execution not yet ported: " + std::string(operation));
}

void condition_not_ported(std::string_view family, std::string_view condition) {
    throw std::runtime_error("MotionGraph " + std::string(family) + " condition not yet ported: " + std::string(condition));
}

void set_parameter(MotionAnimation& animation, const AttributeName& name, float value) {
    animation.set_attribute({name, value, false, -1});
}

float float_attribute(const graph::Attributes& a, std::string_view name, float fallback) {
    return std::bit_cast<float>(a.float_bits(name, std::bit_cast<std::uint32_t>(fallback)));
}

float float_attribute_bits(const graph::Attributes& a, std::string_view name, std::uint32_t fallback_bits) {
    return std::bit_cast<float>(a.float_bits(name, fallback_bits));
}

std::optional<float> optional_float(const graph::Attributes& a, std::string_view name) {
    const auto* attribute = a.get(name);
    if (!attribute) return std::nullopt;
    return std::bit_cast<float>(attribute->float_bits);
}

AttributeName name_attribute(const graph::Attributes& a, std::string_view name, std::string_view fallback) {
    return encode_name(a.text(name).value_or(fallback));
}

std::string text_attribute(const graph::Attributes& a, std::string_view name, std::string_view fallback) {
    return std::string(a.text(name).value_or(fallback));
}

std::optional<std::string> optional_text(const graph::Attributes& a, std::string_view name) {
    const auto text = a.text(name);
    if (!text) return std::nullopt;
    return std::string(*text);
}

std::optional<std::string_view> operation_name(const graph::Attributes& a) { return a.text("name"); }

namespace {
// Rust char::is_whitespace (Unicode White_Space) or NUL.
bool trimmed(std::uint32_t c) {
    return c == 0 || (c >= 0x09 && c <= 0x0d) || c == 0x20 || c == 0x85 || c == 0xa0 || c == 0x1680 ||
           (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
}
// Decodes one UTF-8 sequence of `length` bytes at `p`; invalid input decodes
// to a non-whitespace sentinel so it is never trimmed.
std::uint32_t decode(const unsigned char* p, std::size_t length) {
    if (length == 1) return p[0];
    std::uint32_t c = p[0] & (0x7fu >> length);
    for (std::size_t i = 1; i < length; ++i) {
        if ((p[i] & 0xc0u) != 0x80u) return 0xffffffffu;
        c = (c << 6) | (p[i] & 0x3fu);
    }
    return c;
}
std::size_t sequence_length(unsigned char lead) {
    if (lead < 0x80u) return 1;
    if ((lead & 0xe0u) == 0xc0u) return 2;
    if ((lead & 0xf0u) == 0xe0u) return 3;
    if ((lead & 0xf8u) == 0xf0u) return 4;
    return 0;
}
} // namespace

std::string_view trim_name(std::string_view text) {
    const auto* bytes = reinterpret_cast<const unsigned char*>(text.data());
    std::size_t begin = 0, end = text.size();
    while (begin < end) {
        const std::size_t length = sequence_length(bytes[begin]);
        if (length == 0 || begin + length > end || !trimmed(decode(bytes + begin, length))) break;
        begin += length;
    }
    while (end > begin) {
        std::size_t start = end - 1;
        while (start > begin && (bytes[start] & 0xc0u) == 0x80u) --start;
        const std::size_t length = sequence_length(bytes[start]);
        if (length == 0 || start + length != end || !trimmed(decode(bytes + start, length))) break;
        end = start;
    }
    return text.substr(begin, end - begin);
}

std::int32_t saturating_i32(float value) {
    if (std::isnan(value)) return 0;
    if (value >= 2147483648.0f) return std::numeric_limits<std::int32_t>::max();
    if (value <= -2147483648.0f) return std::numeric_limits<std::int32_t>::min();
    return static_cast<std::int32_t>(value);
}

std::string display_f32(float value) {
    if (std::isnan(value)) return "NaN";
    if (std::isinf(value)) return value > 0.f ? "inf" : "-inf";
    char buffer[64];
    const auto result = std::to_chars(buffer, buffer + sizeof buffer, value, std::chars_format::fixed);
    return std::string(buffer, result.ptr);
}

} // namespace skate3::anim::motion
