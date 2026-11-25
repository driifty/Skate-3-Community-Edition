// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== demo files ==== A demo's inputs as text for people (the Replay Editor's View Inputs; the user: "opens the inputs that demo
// did with timestamps into the users default notepad so moderators can review inputs to flag macroing"). One line per tick where
// a button or a trigger changed (time from the map's load, the tick, what changed, what is held, the triggers and the sticks then),
// the clip's start and end marked, and a summary per button: presses, the shortest hold and the shortest gap between two presses
// (a macro shows itself as holds and gaps a hand cannot make, or the same ones over and over).
#include "skate3/replay/demo_file.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace skate3::replay::demo {

namespace inputs_detail {
struct Button { std::uint16_t bit; const char* name; };
inline constexpr std::array<Button, 14> kButtons{{{0x1000, "A"}, {0x2000, "B"}, {0x4000, "X"}, {0x8000, "Y"}, {0x0100, "LB"}, {0x0200, "RB"},
                                                  {0x0040, "LS"}, {0x0080, "RS"}, {0x0010, "Start"}, {0x0020, "Back"}, {0x0001, "Up"},
                                                  {0x0002, "Down"}, {0x0004, "Left"}, {0x0008, "Right"}}};
inline constexpr std::uint8_t kTriggerDown = 30; // a trigger counts as pressed past this (0..255)
inline std::string clock(std::uint64_t tick) { // m:ss.mmm at 60 ticks a second
    const std::uint64_t ms = tick * 1000 / 60;
    char b[32];
    std::snprintf(b, sizeof b, "%llu:%02llu.%03llu", static_cast<unsigned long long>(ms / 60000), static_cast<unsigned long long>(ms / 1000 % 60),
                  static_cast<unsigned long long>(ms % 1000));
    return b;
}
inline std::string held(const Row& r) {
    std::string s;
    for (const auto& b : kButtons) if (r.buttons & b.bit) s += (s.empty() ? "" : " ") + std::string(b.name);
    if (r.left_trigger > kTriggerDown) s += (s.empty() ? "" : " ") + std::string("LT");
    if (r.right_trigger > kTriggerDown) s += (s.empty() ? "" : " ") + std::string("RT");
    return s.empty() ? "-" : s;
}
inline double stick(std::int16_t v) { return std::max(-1.0, v / 32767.0); }
struct Stats { int presses = 0; std::uint64_t down_at = 0, last_down = 0, shortest_hold = std::numeric_limits<std::uint64_t>::max(), shortest_gap = std::numeric_limits<std::uint64_t>::max(); bool down = false, pressed_before = false; };
} // namespace inputs_detail

inline std::string inputs_text(const File& f, const std::string& name) {
    using namespace inputs_detail;
    std::ostringstream out;
    const auto ticks = static_cast<std::uint64_t>(f.rows.size());
    out << "Inputs of " << name << '\n';
    out << "Map " << f.header.map << ", " << f.header.physics << " physics, recorded by build " << f.header.build << ", " << ticks << " ticks (" << length_text(ticks)
        << ") from the map's load";
    if (f.header.clip) out << "; the clip: ticks " << f.header.clip->first << " to " << f.header.clip->second << " (" << clock(f.header.clip->first) << " to " << clock(f.header.clip->second) << ")";
    out << ".\n";
    if (!f.header.unverifiable.empty()) out << "Not verifiable: " << f.header.unverifiable << ".\n";
    out << "Times are from the map's load (m:ss.mmm, 60 ticks a second). Each line is a tick where a button or a trigger changed: + pressed,\n"
           "- released; then what is held, the triggers (0..255) and the sticks (-1..1) at that tick. LT / RT count as pressed past "
        << int(kTriggerDown) << ".\n\n";

    // the summary first: per button (and trigger) presses, shortest hold, shortest gap between two presses
    std::map<std::string, Stats> stats;
    std::vector<std::string> order;
    for (const auto& b : kButtons) order.push_back(b.name);
    order.push_back("LT");
    order.push_back("RT");
    const auto is_down = [](const Row& r, const std::string& n) {
        if (n == "LT") return r.left_trigger > kTriggerDown;
        if (n == "RT") return r.right_trigger > kTriggerDown;
        for (const auto& b : kButtons) if (n == b.name) return (r.buttons & b.bit) != 0;
        return false;
    };
    for (std::uint64_t t = 0; t < ticks; ++t) {
        const auto& r = f.rows[static_cast<std::size_t>(t)];
        for (const auto& n : order) {
            auto& s = stats[n];
            const bool d = is_down(r, n);
            if (d && !s.down) {
                ++s.presses;
                if (s.pressed_before) s.shortest_gap = std::min(s.shortest_gap, t - s.last_down);
                s.down_at = s.last_down = t;
                s.pressed_before = true;
            } else if (!d && s.down) s.shortest_hold = std::min(s.shortest_hold, t - s.down_at);
            s.down = d;
        }
    }
    out << "Summary (the whole run)\n";
    const auto ms = [](std::uint64_t t) { return std::to_string(t * 1000 / 60) + " ms"; };
    for (const auto& n : order) {
        const auto& s = stats[n];
        if (!s.presses) continue;
        out << "  " << n << ": " << s.presses << (s.presses == 1 ? " press" : " presses");
        if (s.shortest_hold != std::numeric_limits<std::uint64_t>::max()) out << ", shortest hold " << s.shortest_hold << " ticks (" << ms(s.shortest_hold) << ")";
        if (s.shortest_gap != std::numeric_limits<std::uint64_t>::max()) out << ", shortest gap between presses " << s.shortest_gap << " ticks (" << ms(s.shortest_gap) << ")";
        out << '\n';
    }
    out << "\n      time      tick  change                    held now                       LT   RT     LX     LY     RX     RY\n";
    const auto line = [&](std::uint64_t t, const std::string& change, const Row* r) {
        char b[256];
        if (r)
            std::snprintf(b, sizeof b, "%10s %9llu  %-24s  %-28s %4d %4d  %5.2f  %5.2f  %5.2f  %5.2f\n", clock(t).c_str(), static_cast<unsigned long long>(t),
                          change.c_str(), held(*r).c_str(), r->left_trigger, r->right_trigger, stick(r->left_x), stick(r->left_y), stick(r->right_x), stick(r->right_y));
        else std::snprintf(b, sizeof b, "%10s %9llu  %s\n", clock(t).c_str(), static_cast<unsigned long long>(t), change.c_str());
        out << b;
    };
    Row before{};
    for (std::uint64_t t = 0; t < ticks; ++t) {
        if (f.header.clip && t == f.header.clip->first) line(t, "--- the clip starts ---", nullptr);
        if (f.header.clip && t == f.header.clip->second) line(t, "--- the clip ends ---", nullptr);
        const auto& r = f.rows[static_cast<std::size_t>(t)];
        std::string change;
        for (const auto& n : order) {
            const bool now = is_down(r, n), was = is_down(before, n);
            if (now != was) change += (change.empty() ? "" : " ") + std::string(now ? "+" : "-") + n;
        }
        if (!change.empty()) line(t, change, &r);
        before = r;
    }
    if (f.header.clip && f.header.clip->second >= ticks) line(ticks, "--- the clip ends ---", nullptr);
    return out.str();
}

} // namespace skate3::replay::demo
