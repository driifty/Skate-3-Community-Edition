// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== foreign cosmetics ==== (HOST, Community Edition) Where an item of Edit Skater's lists comes from: Skate 3's own data, the
// player's Skate 2 or Skate 1 (read from their own disc / data folder at run time, foreign_cosmetics.hpp), a custom cosmetics pack
// (custom_cosmetics.hpp) or ==== marquee items ==== the clothes and props Skate 3's own marquee characters wear (the pros, Cuz, Seb ...:
// data/content/marquee.big, user 2026-12-02: "add all of marquee from skate 3 too"). The Y filter popup toggles these five.
// research/CREATE_A_SKATER.md "Items from Skate 2 and Skate 1", "Marquee items".
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace skate3::assets {

enum class CosmeticSource : std::uint8_t { skate3 = 0, skate2 = 1, skate1 = 2, custom = 3, marquee = 4 };
inline constexpr std::size_t cosmetic_source_count = 5;
inline constexpr std::uint8_t cosmetic_sources_all = 0x1F;

constexpr const char* cosmetic_source_title(CosmeticSource s) {
    switch (s) {
    case CosmeticSource::skate3: return "Skate 3";
    case CosmeticSource::skate2: return "Skate 2";
    case CosmeticSource::skate1: return "Skate 1";
    case CosmeticSource::custom: return "Custom Cosmetics";
    case CosmeticSource::marquee: return "Marquee";
    }
    return "";
}
// The word config.ini's cosmetics_sources list uses
constexpr const char* cosmetic_source_key(CosmeticSource s) {
    switch (s) {
    case CosmeticSource::skate3: return "skate3";
    case CosmeticSource::skate2: return "skate2";
    case CosmeticSource::skate1: return "skate1";
    case CosmeticSource::custom: return "custom";
    case CosmeticSource::marquee: return "marquee";
    }
    return "";
}

// A set of sources: the ones the item lists show.
struct CosmeticSources {
    std::uint8_t bits = cosmetic_sources_all; // every source
    constexpr bool has(CosmeticSource s) const { return (bits >> static_cast<unsigned>(s)) & 1u; }
    constexpr void set(CosmeticSource s, bool on) {
        const auto bit = static_cast<std::uint8_t>(1u << static_cast<unsigned>(s));
        bits = on ? static_cast<std::uint8_t>(bits | bit) : static_cast<std::uint8_t>(bits & ~bit);
    }
    constexpr std::size_t count() const {
        std::size_t n = 0;
        for (std::size_t k = 0; k < cosmetic_source_count; ++k) n += has(static_cast<CosmeticSource>(k)) ? 1 : 0;
        return n;
    }
    constexpr bool operator==(const CosmeticSources&) const = default;
    // "skate3,skate2,custom": the sources that are on, in order ("none" when no one is)
    std::string text() const {
        std::string out;
        for (std::size_t k = 0; k < cosmetic_source_count; ++k) {
            const auto s = static_cast<CosmeticSource>(k);
            if (!has(s)) continue;
            out += out.empty() ? "" : ",";
            out += cosmetic_source_key(s);
        }
        return out.empty() ? "none" : out;
    }
    // The words of text() (commas and spaces between them, any case); unknown words are ignored; an empty text is every source.
    static CosmeticSources parse(std::string_view text) {
        CosmeticSources out;
        bool any = false;
        out.bits = 0;
        for (std::size_t at = 0; at < text.size();) {
            auto end = text.find_first_of(", \t", at);
            if (end == std::string_view::npos) end = text.size();
            std::string word(text.substr(at, end - at));
            for (auto& c : word) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
            for (std::size_t k = 0; k < cosmetic_source_count; ++k)
                if (word == cosmetic_source_key(static_cast<CosmeticSource>(k))) { out.set(static_cast<CosmeticSource>(k), true); any = true; }
            if (word == "none") any = true;
            at = end + 1;
        }
        if (!any) out.bits = cosmetic_sources_all;
        return out;
    }
};

} // namespace skate3::assets
