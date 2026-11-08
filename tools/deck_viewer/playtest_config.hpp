#pragma once
// ==== playtest ==== config.ini next to the playtest's run.bat (launch.bat passes --config "%ROOT%\config.ini"): the testers'
// settings, read once per launch at the --config argument's place (later command-line flags still override it). A missing
// file is written with the defaults so there is always one to edit.
//
//   max_fps = 300        frame-rate cap, 0 = uncapped (F3 still turns the cap off and on in play)
//   online_speed = off   on: the comp community's "online speed": the PS3 game's 60 Hz frame period global (BLUS30464
//                        0x0194FC94, 16666 us = 1e6 / 60) set to 16410 us, so the game runs 16666 / 16410 = 1.56% faster
//                        than real time (their RPCS3 trainer writes the byte 0x41 -> 0x40 at 0x0194FC96).
//
// Lines are `key = value`; `#` / `;` start a comment. Unknown keys and bad values are reported (CONFIG lines) and ignored.
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

namespace playtest_config {

// The comp community's online speed as a game-time scale: TU3 / PS3 period 16666 us over the trainer's 16410 us.
inline constexpr double online_speed_scale = 16666.0 / 16410.0;

struct Config {
    std::optional<float> max_fps;
    std::optional<bool> online_speed;
};

inline const char* default_text =
    "# Skate 3 Native playtest settings. Save this file and restart the game to apply them.\n"
    "\n"
    "# Frame-rate cap (frames per second). 0 = uncapped. F3 turns the cap off and on while playing.\n"
    "max_fps = 300\n"
    "\n"
    "# Online speed (on / off): the game runs about 1.6% faster, like the comp community's RPCS3 online speed mod.\n"
    "online_speed = off\n";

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
        if (line.empty()) continue;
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
        } else {
            std::cout << "CONFIG line " << number << ": unknown setting \"" << key << "\"\n";
        }
    }
    std::cout << "CONFIG " << path.string() << ": max_fps " << (config.max_fps ? std::to_string(static_cast<int>(*config.max_fps)) : "(unset)")
              << ", online_speed " << (config.online_speed ? (*config.online_speed ? "on" : "off") : "(unset)") << '\n';
    return config;
}

} // namespace playtest_config
