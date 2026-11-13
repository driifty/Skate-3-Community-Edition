// HOST: keeps the deck viewer's console window readable. When stdout is an interactive console (not a redirected log) and
// SKATE3_VERBOSE is not set, lines whose leading tag is one of the per-tick / per-event diagnostics below are dropped; everything
// else (load summaries, warnings, errors) is shown. Redirected stdout (scripted runs, log files) is never filtered, so every log check
// keeps working. Lines that mention an error, a failure or a missing input are always shown. SKATE3_VERBOSE=1 shows everything.
// Writing to a Windows console is synchronous and slow; the dropped lines were hundreds per second near the open world's props.
#pragma once
#include <windows.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <streambuf>
#include <string>
#include <string_view>

namespace skate3::viewer::console_filter {

// Tags that repeat every tick or on every animation / audio / physics event (counted in 1200-frame University runs, 2026-11-11).
inline constexpr std::array<std::string_view, 37> kChatty{
    "DMO_FADE", "DMO_PHYSICS", "GESTURE", "ANIM", "COLLISION_AUDIO", "LOADING", "PLAYER_FOLEY", "EQ_BUS0", "EQ_BUS1",
    "BOARD_ROLLING_SURFACE", "FOOT_BOARD_SCUFF", "FOOT_BOARD_TAP", "PARK_GRINDS", "AEMS_FLIPS", "DROPPER", "GRAPH_SKATER",
    "SPLC_MEMBERS", "RESPAWN", "AEMS_TRICK_INPUT", "STATE", "STATE_SEQUENCE", "FORCE_PHYSICS", "AEMS_CLOTH_A", "AEMS_CLOTH_B",
    "MISSION_LEADER", "CONTACTS_DARK", "LIVING_WORLD", "TIME_TO_LAND", "DECK_WOBBLE", "AIR_SPIN", "SCORE", "DARK_END_SCRAPE",
    "OFFBOARD", "SURFACE", "GROUND_EPISODE", "GRIND_CONTACT", "WIPEOUT"};

inline bool important(std::string_view line) {
    std::string lower(line);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    // "failed", not "fail": routine counters such as LIVING_WORLD's "failures 0" must not count as a failure
    for (std::string_view w : {"error", "failed", "unavailable", "missing", "exception", "absent"})
        if (lower.find(w) != std::string::npos) return true;
    return false;
}
inline bool chatty(std::string_view line) {
    std::size_t n = 0;
    while (n < line.size() && ((line[n] >= 'A' && line[n] <= 'Z') || (line[n] >= '0' && line[n] <= '9') || line[n] == '_')) ++n;
    if (n < 3) return false;
    const auto tag = line.substr(0, n);
    return std::find(kChatty.begin(), kChatty.end(), tag) != kChatty.end();
}

class LineFilter final : public std::streambuf {
public:
    explicit LineFilter(std::streambuf* destination) : destination_(destination) {}
    ~LineFilter() override { flush_line(); }
    std::size_t dropped() const { return dropped_; }
    void finish() { flush_line(); destination_->pubsync(); } // the last, unterminated line at exit

protected:
    int overflow(int c) override {
        if (c == traits_type::eof()) return traits_type::not_eof(c);
        line_.push_back(static_cast<char>(c));
        if (c == '\n') flush_line();
        return c;
    }
    std::streamsize xsputn(const char* s, std::streamsize n) override {
        for (std::streamsize i = 0; i < n; ++i) overflow(static_cast<unsigned char>(s[i]));
        return n;
    }
    int sync() override { return destination_->pubsync(); } // a partial line waits for its newline

private:
    void flush_line() {
        if (line_.empty()) return;
        if (chatty(line_) && !important(line_)) ++dropped_;
        else destination_->sputn(line_.data(), static_cast<std::streamsize>(line_.size()));
        line_.clear();
    }
    std::streambuf* destination_;
    std::string line_;
    std::size_t dropped_ = 0;
};

// Installs the filter on std::cout when stdout is a console window and SKATE3_VERBOSE is unset. Call once at the start of main.
inline void install() {
    char* e = nullptr;
    std::size_t len = 0;
    bool verbose = false;
    if (_dupenv_s(&e, &len, "SKATE3_VERBOSE") == 0 && e != nullptr && std::string_view(e) != "0") verbose = true;
    std::free(e);
    DWORD mode = 0;
    const bool console = GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode) != 0;
    if (verbose || !console) return;
    static LineFilter* filter = new LineFilter(std::cout.rdbuf()); // never destroyed: std::cout may write during static destruction
    std::cout.rdbuf(filter);
    std::atexit([] { filter->finish(); });
    std::cout << "CONSOLE per-tick diagnostics hidden in this window (SKATE3_VERBOSE=1 shows them; redirected logs keep everything)\n";
}

} // namespace skate3::viewer::console_filter
