#pragma once
// ==== playtest ==== config.ini next to the playtest's run.bat (launch.bat passes --config "%ROOT%\config.ini"): the testers'
// settings, read once per launch at the --config argument's place (later command-line flags still override it). A missing
// file is written with the defaults so there is always one to edit.
//
//   max_fps = 300        frame-rate cap, 0 = uncapped (F3 still turns the cap off and on in play)
//   online_speed = off   on: the comp community's "online speed": the PS3 game's 60 Hz frame period global (BLUS30464
//                        0x0194FC94, 16666 us = 1e6 / 60) shortened, so the game runs faster than real time
//   [dev] (do not touch: testing settings, they can change between builds)
//   online_speed_percent = 3.17   how much faster online_speed runs: 3.17 = their S3Native comp menu (41 1A -> 3F 1A at
//                        0x0194FC96: 16154 us), 1.56 = their RPCS3 trainer byte (0x41 -> 0x40: 16410 us)
//   debug_camera = off   on: F2 flies a debug camera on the controller; B / Esc spawns the skater there (main.cpp)
//
// Lines are `key = value`; `#` / `;` start a comment; `[section]` lines are headings only. Unknown keys and bad values are
// reported (CONFIG lines) and ignored.
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

namespace playtest_config {

// The comp community's online speed as a percentage: the PS3 period 16666 us over their S3Native comp menu's 16154 us (3.17%;
// their RPCS3 trainer's 16410 us is 1.56%). The game-time scale is 1 + percent / 100.
inline constexpr double default_online_speed_percent = (16666.0 / 16154.0 - 1.0) * 100.0;

struct Config {
    std::optional<float> max_fps;
    std::optional<bool> online_speed;
    std::optional<float> online_speed_percent; // [dev]
    std::optional<bool> debug_camera;          // [dev]
};

inline const char* default_text =
    "# Skate 3 Native playtest settings. Save this file and restart the game to apply them.\n"
    "\n"
    "# Frame-rate cap (frames per second). 0 = uncapped. F3 turns the cap off and on while playing.\n"
    "max_fps = 300\n"
    "\n"
    "# Online speed (on / off): the game runs a bit faster, like the comp community's online speed mod.\n"
    "online_speed = off\n"
    "\n"
    "# ------------------------------------------------------------------------------------------------\n"
    "# DEV - DO NOT TOUCH. Testing settings: they can change or go away between builds.\n"
    "# ------------------------------------------------------------------------------------------------\n"
    "[dev]\n"
    "# How much faster online_speed runs the game, in percent. 3.17 = the S3Native comp menu (16154 us frame\n"
    "# period), 1.56 = the RPCS3 trainer byte (16410 us). The game's own 60 Hz period is 16666 us.\n"
    "online_speed_percent = 3.17\n"
    "# Debug camera (on / off): F2 flies a free camera with the controller (left stick moves, right stick looks,\n"
    "# RT / LT up / down, hold A faster, hold X slower). B or Esc puts you on your board there; F2 again goes back\n"
    "# without moving you.\n"
    "debug_camera = off\n";

inline std::string trim(std::string s) {
    const auto not_space = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), not_space));
    s.erase(std::find_if(s.rbegin(), s.rend(), not_space).base(), s.end());
    return s;
}

inline std::optional<bool> parse_bool(std::string v) {
    std::transform(v.begin(), v.end(), v.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (v == "on" || v == "true" || v == "yes" || v == "1") return true;
    if (v == "off" || v == "false" || v == "no" || v == "0") return false;
    return std::nullopt;
}

inline Config load(const std::filesystem::path& path) {
    Config config;
    std::ifstream in(path);
    if (!in) {
        std::ofstream out(path);
        if (out) out << default_text;
        std::cout << "CONFIG " << path.string() << (out ? " not found: written with the defaults\n" : " not found (and not writable): defaults\n");
        in.open(path);
        if (!in) return config;
    }
    std::string line;
    for (int number = 1; std::getline(in, line); ++number) {
        if (const auto comment = line.find_first_of("#;"); comment != std::string::npos) line.erase(comment);
        line = trim(line);
        if (line.empty() || line.front() == '[') continue; // [dev]: a heading only
        const auto equals = line.find('=');
        const std::string key = trim(line.substr(0, equals)), value = equals == std::string::npos ? "" : trim(line.substr(equals + 1));
        if (key == "max_fps") {
            try {
                std::size_t used = 0;
                const float fps = std::stof(value, &used);
                if (used != value.size() || fps < 0.f) throw std::invalid_argument(value);
                config.max_fps = fps;
            } catch (const std::exception&) {
                std::cout << "CONFIG line " << number << ": max_fps needs a number (0 = uncapped), got \"" << value << "\"\n";
            }
        } else if (key == "online_speed") {
            config.online_speed = parse_bool(value);
            if (!config.online_speed) std::cout << "CONFIG line " << number << ": online_speed needs on or off, got \"" << value << "\"\n";
        } else if (key == "online_speed_percent") {
            try {
                std::size_t used = 0;
                const float percent = std::stof(value, &used);
                if (used != value.size() || percent < 0.f || percent > 100.f) throw std::invalid_argument(value);
                config.online_speed_percent = percent;
            } catch (const std::exception&) {
                std::cout << "CONFIG line " << number << ": online_speed_percent needs a number from 0 to 100, got \"" << value << "\"\n";
            }
        } else if (key == "debug_camera") {
            config.debug_camera = parse_bool(value);
            if (!config.debug_camera) std::cout << "CONFIG line " << number << ": debug_camera needs on or off, got \"" << value << "\"\n";
        } else {
            std::cout << "CONFIG line " << number << ": unknown setting \"" << key << "\"\n";
        }
    }
    std::cout << "CONFIG " << path.string() << ": max_fps " << (config.max_fps ? std::to_string(static_cast<int>(*config.max_fps)) : "(unset)")
              << ", online_speed " << (config.online_speed ? (*config.online_speed ? "on" : "off") : "(unset)")
              << ", online_speed_percent " << (config.online_speed_percent ? std::to_string(*config.online_speed_percent) : "(unset)")
              << ", debug_camera " << (config.debug_camera ? (*config.debug_camera ? "on" : "off") : "(unset)") << '\n';
    return config;
}

} // namespace playtest_config
