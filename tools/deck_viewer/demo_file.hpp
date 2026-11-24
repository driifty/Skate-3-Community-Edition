#pragma once
// ==== demo files ==== HOST (Community Edition, research/DEMO_FILES.md): a recorded run that plays back by re-running it.
//
// A demo is everything the simulation took from outside itself, from a fresh load of the map on:
//   - where the map was loaded (--spawn / --spawn-yaw, as the very text the game was started with), the map, the play mode,
//     the skater (his Create-A-Skater profile text: the look and the stats) and the build that recorded it;
//   - one row per game tick (60 Hz): the pad the tick read, the push / steer / brake the host controls gave it, and the camera
//     basis the control code read that tick (off the board, and in a bail, the left stick is camera-relative, and the camera
//     moves per rendered frame, not per tick: measured, the one thing that broke a plain input replay);
//   - the teleports asked for from outside a tick (the session marker, a menu's "go there", the debug camera), with the tick
//     they were asked before;
//   - a checksum per tick of every physical body's words (the board's bodies and the skater's parts).
// Playing it back feeds the rows to the same simulation and compares the checksum every tick: equal to the end = the run is
// reproduced exactly ("verified"); the first tick that differs is reported otherwise.
//
// The file is text, one line per item. Floats are written as their 32-bit pattern in hex, so they come back exactly.
//   S3DEMO 1
//   build <id>                     the recording build ("dev" for a developer build)
//   map <file name>                University.skate, a custom map's .blend name ...
//   physics easy|normal|hardcore
//   living_world 0|1               pedestrians / traffic / ambient skaters were on (they do not replay: research/DEMO_FILES.md)
//   spawn <x,y,z>                  --spawn text
//   yaw <degrees>                  --spawn-yaw text
//   set <key> <value>              the set-up the recording applied and a playback must apply again instead of its own:
//                                  the skater's record (record, truck, wheel, custom, stance, style, animation_style,
//                                  posture, gestures) and the host settings that change physics (v10_bounce_pop,
//                                  speed_wobble_strength, speed_wobble_start). Floats as hex words.
//   profile <n>                    then n lines "| <text>": the skater's profile text (may be 0)
//   ticks
//   t <buttons hex> <lt> <rt> <lx> <ly> <rx> <ry> <subtype 0|1> <push> <steer> <brake> <camera> <hash hex>
//                                  camera: "-" none yet, "=" the previous row's, else nine hex floats (right, up, at)
//   e <tick> teleport <16 hex floats> <stance> <offboard 0|1> <score hex float> <on_board 0|1>
//                                  asked before that tick ran (ticks count from 0, the rows in order)
//   end <ticks>                    written when the recording was closed (a file without it was cut short)
#include "skate3/io/long_path.hpp"
#include <array>
#include <bit>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace skate3::viewer::demo {

inline constexpr int format_version = 1;
using Basis = std::array<std::array<float, 3>, 3>; // the camera's right, up, at

struct Row {
    std::uint16_t buttons{};
    std::uint8_t left_trigger{}, right_trigger{};
    std::int16_t left_x{}, left_y{}, right_x{}, right_y{};
    bool subtype_7{};
    float push{}, steer{}, brake{};
    std::optional<Basis> camera;
    std::uint64_t hash{};
    bool operator==(const Row&) const = default;
};
struct Teleport {
    std::uint64_t tick{};               // asked before this tick ran
    std::array<float, 16> transform{};  // columns Ri, Up, At, translation (rows of four)
    std::uint32_t stance{};
    bool offboard{};
    float score{};
    bool on_board{};                    // the host's manual on-board request that goes with it
    bool operator==(const Teleport&) const = default;
};
struct Header {
    std::string build = "dev", map, physics = "easy", spawn, yaw, profile;
    bool living_world = false;
    std::vector<std::pair<std::string, std::string>> settings; // the "set" lines, in order
    const std::string* setting(std::string_view key) const {
        for (const auto& [k, v] : settings) if (k == key) return &v;
        return nullptr;
    }
    void set(std::string key, std::string value) {
        for (auto& [k, v] : settings) if (k == key) { v = std::move(value); return; }
        settings.emplace_back(std::move(key), std::move(value));
    }
    bool operator==(const Header&) const = default;
};
struct File {
    Header header;
    std::vector<Row> rows;
    std::vector<Teleport> teleports;
    bool complete = false; // the "end" line was there
};

inline std::uint32_t bits(float v) { return std::bit_cast<std::uint32_t>(v); }
inline float from_bits(std::uint32_t v) { return std::bit_cast<float>(v); }

// FNV-1a 64 over 32-bit words: the per-tick checksum's mix, and the profile text's identity.
struct Checksum {
    std::uint64_t value = 1469598103934665603ull;
    void word(std::uint32_t w) { value = (value ^ w) * 1099511628211ull; }
};
inline std::uint64_t text_identity(std::string_view text) {
    Checksum c;
    for (const unsigned char ch : text) c.word(ch);
    return c.value;
}

class Writer {
public:
    bool open(const std::filesystem::path& path, const Header& header) {
        std::error_code ec;
        if (const auto dir = path.parent_path(); !dir.empty()) skate3::io::create_directories(dir, ec);
        out_.open(path, std::ios::binary);
        if (!out_) return false;
        path_ = path;
        std::size_t lines = 0;
        for (const char c : header.profile) lines += c == '\n';
        if (!header.profile.empty() && header.profile.back() != '\n') ++lines;
        out_ << "S3DEMO " << format_version << '\n'
             << "build " << header.build << '\n' << "map " << header.map << '\n' << "physics " << header.physics << '\n'
             << "living_world " << (header.living_world ? 1 : 0) << '\n' << "spawn " << header.spawn << '\n' << "yaw " << header.yaw << '\n';
        for (const auto& [key, value] : header.settings) out_ << "set " << key << ' ' << value << '\n';
        out_ << "profile " << lines << '\n';
        std::istringstream profile(header.profile);
        for (std::string line; std::getline(profile, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            out_ << "| " << line << '\n';
        }
        out_ << "ticks\n" << std::flush;
        return static_cast<bool>(out_);
    }
    bool is_open() const { return out_.is_open(); }
    const std::filesystem::path& path() const { return path_; }
    std::uint64_t ticks() const { return ticks_; }
    void row(const Row& r) {
        out_ << "t " << std::hex << r.buttons << std::dec << ' ' << int(r.left_trigger) << ' ' << int(r.right_trigger) << ' ' << r.left_x << ' ' << r.left_y << ' '
             << r.right_x << ' ' << r.right_y << ' ' << (r.subtype_7 ? 1 : 0) << std::hex << ' ' << bits(r.push) << ' ' << bits(r.steer) << ' ' << bits(r.brake) << ' ';
        if (!r.camera) out_ << '-';
        else if (last_camera_ && *last_camera_ == *r.camera) out_ << '=';
        else
            for (std::size_t a = 0; a < 3; ++a)
                for (std::size_t c = 0; c < 3; ++c) out_ << (a + c ? "," : "") << bits((*r.camera)[a][c]);
        out_ << ' ' << r.hash << std::dec << '\n';
        last_camera_ = r.camera;
        if (++ticks_ % 120 == 0) out_.flush(); // a crash keeps all but the last two seconds
    }
    void teleport(const Teleport& t) {
        out_ << "e " << t.tick << " teleport" << std::hex;
        for (const float v : t.transform) out_ << ' ' << bits(v);
        out_ << std::dec << ' ' << t.stance << ' ' << (t.offboard ? 1 : 0) << ' ' << std::hex << bits(t.score) << std::dec << ' ' << (t.on_board ? 1 : 0) << '\n';
    }
    void close() {
        if (!out_.is_open()) return;
        out_ << "end " << ticks_ << '\n';
        out_.close();
    }
    ~Writer() { close(); }

private:
    skate3::io::ofstream out_;
    std::filesystem::path path_;
    std::uint64_t ticks_ = 0;
    std::optional<Basis> last_camera_;
};

// Throws std::runtime_error ("demo file: ...") on a file that is not a demo or is damaged. `header_only`: stop at "ticks".
inline File read(const std::filesystem::path& path, bool header_only = false) {
    skate3::io::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("demo file: cannot open " + path.string());
    const auto fail = [&](std::size_t line, const std::string& what) -> void { throw std::runtime_error("demo file: " + path.filename().string() + " line " + std::to_string(line) + ": " + what); };
    File file;
    std::string line;
    std::size_t number = 0;
    const auto next = [&]() -> bool {
        if (!std::getline(in, line)) return false;
        ++number;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        return true;
    };
    if (!next() || line.rfind("S3DEMO ", 0) != 0) throw std::runtime_error("demo file: " + path.filename().string() + " is not a demo file");
    if (std::stoi(line.substr(7)) != format_version) throw std::runtime_error("demo file: " + path.filename().string() + " is format " + line.substr(7) + ", this build reads " + std::to_string(format_version));
    bool in_ticks = false;
    while (!in_ticks && next()) {
        const auto space = line.find(' ');
        const std::string key = line.substr(0, space), value = space == std::string::npos ? std::string() : line.substr(space + 1);
        if (key == "ticks") in_ticks = true;
        else if (key == "build") file.header.build = value;
        else if (key == "map") file.header.map = value;
        else if (key == "physics") file.header.physics = value;
        else if (key == "living_world") file.header.living_world = value == "1";
        else if (key == "spawn") file.header.spawn = value;
        else if (key == "yaw") file.header.yaw = value;
        else if (key == "set") {
            const auto split = value.find(' ');
            file.header.set(value.substr(0, split), split == std::string::npos ? std::string() : value.substr(split + 1));
        }
        else if (key == "profile") {
            const auto lines = std::stoull(value);
            for (std::uint64_t i = 0; i < lines; ++i) {
                if (!next() || line.rfind("| ", 0) != 0) fail(number, "the skater profile is cut short");
                file.header.profile += line.substr(2);
                file.header.profile += '\n';
            }
        } // an unknown header line is from a newer build: skipped
    }
    if (!in_ticks) fail(number, "no ticks section");
    if (header_only) return file;
    std::optional<Basis> last_camera;
    while (next()) {
        if (line.empty()) continue;
        std::istringstream row(line);
        std::string kind;
        row >> kind;
        if (kind == "t") {
            Row r;
            unsigned buttons{}, lt{}, rt{}, subtype{};
            int lx{}, ly{}, rx{}, ry{};
            std::uint32_t push{}, steer{}, brake{};
            std::string camera;
            row >> std::hex >> buttons >> std::dec >> lt >> rt >> lx >> ly >> rx >> ry >> subtype >> std::hex >> push >> steer >> brake >> camera >> r.hash;
            if (!row) fail(number, "a tick row is damaged");
            r.buttons = static_cast<std::uint16_t>(buttons);
            r.left_trigger = static_cast<std::uint8_t>(lt);
            r.right_trigger = static_cast<std::uint8_t>(rt);
            r.left_x = static_cast<std::int16_t>(lx);
            r.left_y = static_cast<std::int16_t>(ly);
            r.right_x = static_cast<std::int16_t>(rx);
            r.right_y = static_cast<std::int16_t>(ry);
            r.subtype_7 = subtype != 0;
            r.push = from_bits(push);
            r.steer = from_bits(steer);
            r.brake = from_bits(brake);
            if (camera == "=") r.camera = last_camera;
            else if (camera != "-") {
                Basis b{};
                std::istringstream words(camera);
                for (std::size_t i = 0; i < 9; ++i) {
                    std::string word;
                    if (!std::getline(words, word, ',')) fail(number, "a camera basis is damaged");
                    b[i / 3][i % 3] = from_bits(static_cast<std::uint32_t>(std::stoul(word, nullptr, 16)));
                }
                r.camera = b;
            }
            last_camera = r.camera;
            file.rows.push_back(r);
        } else if (kind == "e") {
            Teleport t;
            std::string what;
            row >> t.tick >> what;
            if (what != "teleport") continue; // a newer build's event
            row >> std::hex;
            for (float& v : t.transform) {
                std::uint32_t w{};
                row >> w;
                v = from_bits(w);
            }
            unsigned offboard{}, on_board{};
            std::uint32_t score{};
            row >> std::dec >> t.stance >> offboard >> std::hex >> score >> std::dec >> on_board;
            if (!row) fail(number, "a teleport event is damaged");
            t.offboard = offboard != 0;
            t.score = from_bits(score);
            t.on_board = on_board != 0;
            file.teleports.push_back(t);
        } else if (kind == "end") {
            std::uint64_t ticks{};
            row >> ticks;
            if (!row || ticks != file.rows.size()) fail(number, "the end line says " + std::to_string(ticks) + " ticks, the file has " + std::to_string(file.rows.size()));
            file.complete = true;
        } // anything else: a newer build's line
    }
    return file;
}

// "1 min 23 s" for the log and the on-screen notice.
inline std::string length_text(std::uint64_t ticks) {
    const std::uint64_t seconds = ticks / 60;
    return seconds >= 60 ? std::to_string(seconds / 60) + " min " + std::to_string(seconds % 60) + " s" : std::to_string(seconds) + " s";
}

} // namespace skate3::viewer::demo
