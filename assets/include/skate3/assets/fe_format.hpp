// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// EA::Localizer::LocalizerManager::FormatString (the subset the challenge / Party Play messages use): "{N}" or "{N:type}" is
// replaced by argument N. RECOVERED placeholder forms from the retail strings ("{0:s}, your turn!", "{0:s} is Leading the Round:
// {1:points} pts", "Round {0:s}"). A "points" / "d" argument is read as atoi reads it and printed grouped (FormatNumber, English
// "," every three digits): ProcessPoints 0x8255a468 / FormatStringExplicit's integer token, as the Skate 2 Rust port's localizer
// (marker_ui/localizer.rs format_int) recovered them. So such an argument must be the plain number: a grouped "15,902" reads as
// 15 (the online score bar showed "15,902 / 15", 2026-11-17). An argument that is missing prints nothing.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets {

// atoi: leading spaces, a sign, then digits up to the first other character ("15,902" -> 15, "" -> 0).
inline long long fe_atoi(std::string_view text) {
    std::size_t i = 0;
    while (i < text.size() && (text[i] == ' ' || text[i] == '\t')) ++i;
    bool negative = false;
    if (i < text.size() && (text[i] == '-' || text[i] == '+')) negative = text[i++] == '-';
    long long value = 0;
    for (; i < text.size() && text[i] >= '0' && text[i] <= '9' && value < 100000000000LL; ++i) value = value * 10 + (text[i] - '0');
    return negative ? -value : value;
}
// FormatNumber's English grouping: "-15,902".
inline std::string fe_group_int(long long value) {
    const std::string digits = std::to_string(value < 0 ? -value : value);
    std::string out = value < 0 ? "-" : "";
    for (std::size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += ',';
        out += digits[i];
    }
    return out;
}

inline std::string fe_format(std::string_view text, const std::vector<std::string>& args) {
    std::string out;
    out.reserve(text.size() + 16);
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '{') {
            const auto close = text.find('}', i);
            if (close != std::string_view::npos) {
                const auto inner = text.substr(i + 1, close - i - 1);
                const auto colon = inner.find(':');
                const auto index_text = inner.substr(0, colon);
                bool digits = !index_text.empty();
                for (const char c : index_text) digits = digits && c >= '0' && c <= '9';
                if (digits) {
                    const auto index = static_cast<std::size_t>(std::stoul(std::string(index_text)));
                    const auto type = colon == std::string_view::npos ? std::string_view{} : inner.substr(colon + 1);
                    if (index < args.size()) {
                        std::string a = args[index];
                        if (type == "points" || type == "d") a = fe_group_int(fe_atoi(a));
                        out += a;
                    }
                    i = close;
                    continue;
                }
            }
        }
        out += text[i];
    }
    return out;
}

// UTF-16 (the localization tables) to UTF-8.
inline std::string fe_utf8(std::u16string_view text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        std::uint32_t c = text[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < text.size()) c = 0x10000 + ((c - 0xD800) << 10) + (text[++i] - 0xDC00);
        if (c < 0x80) out += static_cast<char>(c);
        else if (c < 0x800) { out += static_cast<char>(0xC0 | (c >> 6)); out += static_cast<char>(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { out += static_cast<char>(0xE0 | (c >> 12)); out += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); out += static_cast<char>(0x80 | (c & 0x3F)); }
        else { out += static_cast<char>(0xF0 | (c >> 18)); out += static_cast<char>(0x80 | ((c >> 12) & 0x3F)); out += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); out += static_cast<char>(0x80 | (c & 0x3F)); }
    }
    return out;
}

} // namespace skate3::assets
