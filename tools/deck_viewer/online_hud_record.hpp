// SPDX-License-Identifier: GPL-3.0-only
// ==== online ==== the trick HUD record of a skater's frames (research/ONLINE.md "What a round shows"), on the Skate 2
// Rust port's format (its skate2-core online/hud_record.rs; NetFrame::hud, at most 64 words).
//
// Every tick's frame carries what the trick display shows of the skater at that tick: STATE, not events. The events (a
// trick begun, a sequence begun or completed, a landing ...) are wrapping byte counters, and a watching game finds them
// by comparing two records, so none is lost or doubled when ticks are. A game whose round's view is on another player
// (online_challenge.hpp view_player) feeds its trick display from that player's records instead of its own skater's.
//
// The trick is its 64-bit Vault key: the hash of the scoring_trick collection's lower-case name, 0 for "no valid trick"
// (shown as the air's own name). Not an index: that depends on each game's data.
//
// HOST: the context list (big tricks and cleared entities, words 16 on) is not sent, and a received one is checked but
// not shown.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <vector>

namespace online_hud {

inline constexpr std::size_t FIXED_WORDS = 16, MAX_WORDS = 64;
// The wrapping event counters, in the words' byte order (COUNTS, then MORE_COUNTS, most significant byte first).
enum Count : std::size_t { trick, sequence_begun, sequence_completed, landed, interrupted, wiped_out, reactivated, air_finished, count_kinds };

struct Record {
    std::uint64_t trick_key = 0;
    bool converted = false, aerial = false, switched = false, fakie = false, just_landed = false, sketchy = false;
    std::array<std::uint8_t, count_kinds> counts{};
    int spins = 0, flips = 0; // half turns, body flips
    float multiplier = 0.f;
    std::uint32_t hud_score = 0, line_score = 0;
    float line_seconds = 0.f;
    int line_points = 0;
    std::uint32_t finished_score = 0;
    std::uint16_t finished_tricks = 0, finished_taps = 0;
    float landed_height = 0.f, landed_drop = 0.f;
    bool operator==(const Record&) const = default;
};

// The bounds a sender holds its values to (hud_record.rs MAX_*); a record outside them is malformed.
inline constexpr int max_spins = 64, max_flips = 16, max_points = 10'000'000;
inline constexpr float max_multiplier = 16.f, max_seconds = 3600.f, max_distance = 100'000.f;

inline std::uint32_t bits_of(float v) { std::uint32_t w; std::memcpy(&w, &v, 4); return w; }
inline float float_of(std::uint32_t w) { float v; std::memcpy(&v, &w, 4); return v; }
inline float held(float v, float limit) { return std::isfinite(v) ? std::clamp(v, -limit, limit) : 0.f; }

// HudRecord::words.
inline std::vector<std::uint32_t> encode(const Record& r) {
    std::vector<std::uint32_t> w(FIXED_WORDS, 0u);
    w[0] = static_cast<std::uint32_t>(r.trick_key >> 32);
    w[1] = static_cast<std::uint32_t>(r.trick_key & 0xffffffffu);
    w[2] = std::uint32_t(r.counts[0]) << 24 | std::uint32_t(r.counts[1]) << 16 | std::uint32_t(r.counts[2]) << 8 | r.counts[3];
    w[3] = std::uint32_t(r.counts[4]) << 24 | std::uint32_t(r.counts[5]) << 16 | std::uint32_t(r.counts[6]) << 8 | r.counts[7];
    w[4] = (r.converted ? 1u : 0u) | (r.aerial ? 2u : 0u) | (r.switched ? 4u : 0u) | (r.fakie ? 8u : 0u) | (r.just_landed ? 16u : 0u) | (r.sketchy ? 32u : 0u);
    w[5] = static_cast<std::uint32_t>(std::clamp(r.spins, -max_spins, max_spins));
    w[6] = static_cast<std::uint32_t>(std::clamp(r.flips, -max_flips, max_flips));
    w[7] = bits_of(std::max(0.f, held(r.multiplier, max_multiplier)));
    w[8] = r.hud_score;
    w[9] = r.line_score;
    w[10] = bits_of(held(r.line_seconds, max_seconds));
    w[11] = static_cast<std::uint32_t>(std::clamp(r.line_points, -max_points, max_points));
    w[12] = r.finished_score;
    w[13] = std::uint32_t(r.finished_tricks) << 16 | std::min(r.finished_taps, r.finished_tricks);
    w[14] = bits_of(held(r.landed_height, max_distance));
    w[15] = bits_of(held(r.landed_drop, max_distance));
    return w;
}

// HudRecord::from_words: nullopt for a malformed record (dropped as a lost tick is).
inline std::optional<Record> decode(std::span<const std::uint32_t> w) {
    if (w.size() < FIXED_WORDS || w.size() > MAX_WORDS || (w.size() - FIXED_WORDS) % 2 != 0) return std::nullopt;
    if (w[4] & ~63u) return std::nullopt;
    Record r;
    r.trick_key = std::uint64_t(w[0]) << 32 | w[1];
    for (std::size_t k = 0; k < 4; ++k) {
        r.counts[k] = static_cast<std::uint8_t>(w[2] >> (24 - 8 * k));
        r.counts[4 + k] = static_cast<std::uint8_t>(w[3] >> (24 - 8 * k));
    }
    r.converted = w[4] & 1u; r.aerial = w[4] & 2u; r.switched = w[4] & 4u; r.fakie = w[4] & 8u; r.just_landed = w[4] & 16u; r.sketchy = w[4] & 32u;
    r.spins = static_cast<int>(w[5]);
    r.flips = static_cast<int>(w[6]);
    r.multiplier = float_of(w[7]);
    r.hud_score = w[8];
    r.line_score = w[9];
    r.line_seconds = float_of(w[10]);
    r.line_points = static_cast<int>(w[11]);
    r.finished_score = w[12];
    r.finished_tricks = static_cast<std::uint16_t>(w[13] >> 16);
    r.finished_taps = static_cast<std::uint16_t>(w[13] & 0xffffu);
    const auto within = [](float v, float limit) { return std::isfinite(v) && std::fabs(v) <= limit; };
    if (std::abs(r.spins) > max_spins || std::abs(r.flips) > max_flips || !std::isfinite(r.multiplier) || r.multiplier < 0.f || r.multiplier > max_multiplier ||
        !within(r.line_seconds, max_seconds) || std::abs(r.line_points) > max_points || r.finished_taps > r.finished_tricks ||
        !within(r.landed_height, max_distance) || !within(r.landed_drop, max_distance)) return std::nullopt;
    // The context pairs: BIG (0x80000000 | achievement << 8 | index, a measurement) or ENTITY (0x40000000 | type, 0).
    for (std::size_t k = FIXED_WORDS; k + 1 < w.size(); k += 2) {
        const std::uint32_t first = w[k], second = w[k + 1];
        if (first & 0x80000000u) {
            const std::uint32_t index = first & 0xffu, achievement = (first >> 8) & 0xffu;
            if ((first & 0x7fff0000u) || index > 14u || achievement > 1u || !within(float_of(second), 1'000'000.f)) return std::nullopt;
        } else if (first & 0x40000000u) {
            if ((first & 0x3fffffffu) > 67u || second != 0u) return std::nullopt;
        } else {
            return std::nullopt;
        }
    }
    return r;
}

// What happened between two of a skater's records (hud_record.rs Events::between): a counter that moved is one event.
struct Events {
    std::array<bool, count_kinds> happened{};
    bool any() const { for (const bool h : happened) if (h) return true; return false; }
    bool operator[](Count c) const { return happened[c]; }
};
inline Events between(const Record& before, const Record& after) {
    Events e;
    for (std::size_t k = 0; k < count_kinds; ++k) e.happened[k] = before.counts[k] != after.counts[k];
    return e;
}

// One tick of a watched skater: its record and the events since the record before it.
struct Step {
    Record record;
    Events events;
};

} // namespace online_hud
