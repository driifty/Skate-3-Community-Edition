// SPDX-License-Identifier: GPL-3.0-only
// ==== First Person Bhop ==== The plugin mod (mod/plugin.dll of Bhop.sce; research/modding/FIRST_PERSON_BHOP.md, docs/MODDING.md).
// Switched on, it takes the player's skater over: first person, on foot, moving like a Source game, with bunny hopping in the style
// picked on its page: Half-Life 2 / Portal (back hopping speeds up) or CS:GO (air strafing gains speed). The game holds the skater
// still and hidden meanwhile and puts him where the player stands when the mod is switched off (plugin_abi.h).
#include "skate3/modding/plugin_abi.h"
#include "source_movement.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {

using bhop::V3;
using bhop::kUnit;
using bhop::kPi;

// The rows of Game Settings > Mods > First Person Bhop (after Enabled).
const S3PluginSetting kSettings[] = {
    {"style", "Movement", "Half-Life 2\nCS:GO\nPortal", 1}, // (1.0.2: Portal its own; the old picks keep their places)
    {"auto_hop", "Auto Hop", "Off\nOn", 1},
    {"air_accelerate", "Air Accelerate", "Movement's Own\n10\n12\n100\n150\n1000", 0},
    {"mouse_sensitivity", "Mouse Sensitivity", "0.5\n1\n1.5\n2\n2.5\n3\n3.5\n4\n5\n6\n7\n8\n9\n10\n11\n12\n13\n14\n15", 3}, // (1.0.1: up to 15; the old picks keep their places)
    {"stick_sensitivity", "Stick Sensitivity", "1\n2\n3\n4\n5\n6\n7\n8\n9\n10", 4},
    {"fov", "Field of View", "70\n75\n80\n85\n90\n95\n100\n105\n110", 4},
    {"speedometer", "Speedometer", "Off\nOn", 1},
    {"crosshair", "Crosshair", "Off\nOn", 1},
    {"height", "Player Height", "40%\n50%\n60%\n75%\n100%", 1}, // (1.0.1, user: "i should be about half as tall")
};
constexpr float kAirAccelerate[] = {0.f, 10.f, 12.f, 100.f, 150.f, 1000.f};
constexpr float kHeight[] = {0.4f, 0.5f, 0.6f, 0.75f, 1.f}; // of Source's player: the hull, the eye and the ducked ones
constexpr float kMouseSensitivity[] = {0.5f, 1.f, 1.5f, 2.f, 2.5f, 3.f, 3.5f, 4.f, 5.f, 6.f, 7.f, 8.f, 9.f, 10.f, 11.f, 12.f, 13.f, 14.f, 15.f};

// XInput buttons, virtual keys
constexpr std::uint16_t kPadA = 0x1000, kPadB = 0x2000, kPadLb = 0x0100, kPadRb = 0x0200, kPadRightThumb = 0x0080;
constexpr int kVkSpace = 0x20, kVkShift = 0x10, kVkControl = 0x11, kVkAlt = 0x12;

std::filesystem::path from_utf8(const char* s) {
    if (!s) return {};
    const std::string t(s);
    return std::filesystem::path(std::u8string(t.begin(), t.end()));
}

class Plugin {
public:
    explicit Plugin(const S3PluginHost& host) : host_(host), mover_(bhop::csgo_style(), [this](V3 a, V3 b, float r) { return sweep(a, b, r); }) {
        styles_[0] = bhop::half_life_2_style();
        styles_[1] = bhop::csgo_style();
        styles_[2] = bhop::portal_style();
        const auto dir = from_utf8(host_.pack_dir) / "mod" / "styles";
        read_cfg(styles_[0], dir / "hl2.cfg");
        read_cfg(styles_[1], dir / "csgo.cfg");
        read_cfg(styles_[2], dir / "portal.cfg");
        test_ = host_.test ? host_.test : "";
        if (!test_.empty()) {
            std::istringstream words(test_);
            for (std::string w; words >> w;) {
                if (w == "strafe" || w == "abh" || w == "afh" || w == "hop" || w == "walk") bot_mode_ = w;
                else if (w == "hl2") test_style_ = 0;
                else if (w == "csgo") test_style_ = 1;
                else if (w == "portal") test_style_ = 2;
                else if (w.rfind("aa=", 0) == 0) test_air_accelerate_ = std::strtof(w.c_str() + 3, nullptr);
                else if (w.rfind("yaw=", 0) == 0) test_yaw_ = std::strtof(w.c_str() + 4, nullptr) * kPi / 180.f;
            }
            if (!bot_mode_.empty()) say("test bot \"" + bot_mode_ + "\"");
        }
        apply_style();
    }

    void set_setting(const char* key, std::uint32_t index) {
        const std::string k = key ? key : "";
        if (k == "style") style_ = std::min<std::uint32_t>(index, 2);
        else if (k == "auto_hop") auto_hop_ = index != 0;
        else if (k == "air_accelerate") air_accelerate_ = kAirAccelerate[std::min<std::uint32_t>(index, std::size(kAirAccelerate) - 1)];
        else if (k == "mouse_sensitivity") mouse_sensitivity_ = kMouseSensitivity[std::min<std::uint32_t>(index, std::size(kMouseSensitivity) - 1)];
        else if (k == "stick_sensitivity") stick_sensitivity_ = static_cast<float>(std::min<std::uint32_t>(index, 9) + 1);
        else if (k == "fov") fov_ = 70.f + 5.f * static_cast<float>(std::min<std::uint32_t>(index, 8));
        else if (k == "speedometer") speedometer_ = index != 0;
        else if (k == "crosshair") crosshair_ = index != 0;
        else if (k == "height") height_ = kHeight[std::min<std::uint32_t>(index, std::size(kHeight) - 1)];
        apply_style();
    }

    void frame(const S3PluginFrame& in, S3PluginOutput& out) {
        if (in.scene != scene_) { scene_ = in.scene; possessing_ = false; } // a new scene: the skater is somewhere new
        const bool want = in.enabled && in.allowed;
        if (!want) {
            if (possessing_) release(out);
            return;
        }
        if (!possessing_) take(in);
        const float dt = mover_.tick_seconds();
        if (!in.held) {
            look(in);
            gather(in);
            clock_ += in.seconds;
            acc_ += in.seconds;
            int ticks = 0;
            while (acc_ >= dt && ticks < 16) {
                previous_ = state_;
                step();
                acc_ -= dt;
                ++ticks;
            }
            if (acc_ >= dt) acc_ = std::fmod(acc_, static_cast<double>(dt)); // far behind (a hitch): drop the rest
            keep_place(out);
            if (!bot_mode_.empty()) report();
        }
        const float alpha = static_cast<float>(std::clamp(acc_ / dt, 0.0, 1.0));
        const V3 feet = previous_.origin + (state_.origin - previous_.origin) * alpha;
        const float eye = previous_.eye + (state_.eye - previous_.eye) * alpha;
        out.possess = 1;
        out.eye[0] = feet.x; out.eye[1] = feet.y + eye; out.eye[2] = feet.z;
        const float cp = std::cos(pitch_);
        out.forward[0] = std::sin(yaw_) * cp; out.forward[1] = std::sin(pitch_); out.forward[2] = std::cos(yaw_) * cp;
        // the Field of View is Source's: horizontal at 4:3
        out.fov_y_degrees = 2.f * std::atan(std::tan(fov_ * 0.5f * kPi / 180.f) * 0.75f) * 180.f / kPi;
        out.focus[0] = feet.x; out.focus[1] = feet.y; out.focus[2] = feet.z;
        out.capture_mouse = !in.held && !in.hidden;
        out.crosshair = crosshair_;
        if (speedometer_) std::snprintf(out.hud, sizeof out.hud, "%d u/s", static_cast<int>(std::lround(bhop::length_2d(state_.velocity) / kUnit)));
    }

private:
    S3PluginHost host_;
    bhop::Style styles_[3]; // Half-Life 2, CS:GO, Portal (the Movement row's order)
    bhop::Mover mover_;
    bhop::State state_, previous_;
    std::uint32_t scene_ = ~0u;
    bool possessing_ = false;
    double acc_ = 0.0, clock_ = 0.0;
    float yaw_ = 0.f, pitch_ = 0.f;
    // settings
    std::uint32_t style_ = 1;
    bool auto_hop_ = true, speedometer_ = true, crosshair_ = true;
    float height_ = 0.5f; // Player Height: Source's player at this size (speeds and jumps stay)
    float air_accelerate_ = 0.f, mouse_sensitivity_ = 2.f, stick_sensitivity_ = 5.f, fov_ = 90.f;
    // this frame's input, for the ticks it runs
    bhop::Command held_;
    bool jump_latch_ = false, jump_key_ = false;
    int wheel_jumps_ = 0;
    bool wheel_down_ = false;
    // the skater's place, the way back to the ground
    V3 last_place_, last_ground_;
    double last_place_time_ = 0.0, air_time_ = 0.0;
    float start_y_ = 0.f;
    // test aid
    std::string test_, bot_mode_;
    int test_style_ = -1;
    float test_air_accelerate_ = 0.f;
    std::optional<float> test_yaw_; // yaw=DEG: the bot's heading (else the most open one: probe)
    bhop::Bot bot_;
    double next_report_ = 0.0;

    void say(const std::string& line) const { if (host_.log) host_.log(host_.context, line.c_str()); }

    std::optional<bhop::Hit> sweep(V3 a, V3 b, float r) const {
        if (!host_.sweep) return std::nullopt;
        const float fa[3] = {a.x, a.y, a.z}, fb[3] = {b.x, b.y, b.z};
        S3PluginHit hit{};
        if (!host_.sweep(host_.context, fa, fb, r, &hit)) return std::nullopt;
        return bhop::Hit{hit.fraction, V3{hit.normal[0], hit.normal[1], hit.normal[2]}};
    }

    void read_cfg(bhop::Style& s, const std::filesystem::path& file) const {
        std::ifstream f(file);
        if (!f) return;
        int set = 0;
        for (std::string line; std::getline(f, line);) {
            if (const auto c = line.find("//"); c != std::string::npos) line.erase(c);
            std::istringstream words(line);
            std::string name, value;
            if (!(words >> name >> value)) continue;
            if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
            char* end = nullptr;
            const float v = std::strtof(value.c_str(), &end);
            if (end == value.c_str() || !bhop::set_cvar(s, name, v)) say(file.filename().string() + ": unknown setting \"" + name + "\"");
            else ++set;
        }
        say(file.filename().string() + ": " + std::to_string(set) + " settings");
    }

    void apply_style() {
        const int which = test_style_ >= 0 ? test_style_ : static_cast<int>(style_);
        bhop::Style s = styles_[which];
        const float aa = test_air_accelerate_ > 0.f ? test_air_accelerate_ : air_accelerate_;
        if (aa > 0.f) s.air_accelerate = aa;
        // Player Height: the body smaller (or Source's own at 100 %); how fast and how high he goes stays. The step he walks up stays too
        // (curbs and stairs are the world's size).
        for (float* f : {&s.hull_radius, &s.hull_height, &s.duck_hull_height, &s.eye_height, &s.duck_eye_height}) *f *= height_;
        mover_.set_style(s);
    }

    void take(const S3PluginFrame& in) {
        possessing_ = true;
        const V3 feet{in.player[0], in.player[1] + 0.05f, in.player[2]};
        mover_.reset(state_, feet);
        previous_ = state_;
        acc_ = 0.0;
        const float fx = in.camera_forward[0], fz = in.camera_forward[2];
        yaw_ = (fx * fx + fz * fz) > 1e-6f ? std::atan2(fx, fz) : 0.f;
        pitch_ = 0.f;
        last_place_ = last_ground_ = feet;
        last_place_time_ = clock_;
        air_time_ = 0.0;
        start_y_ = feet.y;
        bot_ = bhop::Bot{};
        bot_.mode = bot_mode_;
        if (!bot_mode_.empty()) {
            const float travel = test_yaw_ ? *test_yaw_ : probe(feet);
            yaw_ = bot_mode_ == "abh" || bot_mode_ == "afh" ? travel + kPi : travel; // (back hopping goes the way the view's back faces)
        }
        say("first person at " + std::to_string(feet.x) + "," + std::to_string(feet.y) + "," + std::to_string(feet.z) + ", movement " +
            mover_.style().name + ", air accelerate " + std::to_string(static_cast<int>(mover_.style().air_accelerate)) +
            (auto_hop_ ? ", auto hop" : "") + ", height " + std::to_string(static_cast<int>(std::lround(height_ * 100.f))) + "% (eye " +
            std::to_string(mover_.style().eye_height * kUnit).substr(0, 4) + " m)");
    }
    void release(S3PluginOutput& out) {
        possessing_ = false;
        place(out);
        say("back to the skater at " + std::to_string(state_.origin.x) + "," + std::to_string(state_.origin.y) + "," + std::to_string(state_.origin.z));
    }
    void place(S3PluginOutput& out) {
        out.place = 1;
        out.place_at[0] = state_.origin.x; out.place_at[1] = state_.origin.y; out.place_at[2] = state_.origin.z;
        out.place_forward[0] = std::sin(yaw_); out.place_forward[1] = 0.f; out.place_forward[2] = std::cos(yaw_);
        last_place_ = state_.origin;
        last_place_time_ = clock_;
    }
    // The hidden skater follows on the ground every so often (the people and props around him follow him), and on landing far away.
    void keep_place(S3PluginOutput& out) {
        if (!state_.on_ground) return;
        const V3 d = state_.origin - last_place_;
        if (d.x * d.x + d.z * d.z > 20.f * 20.f && clock_ - last_place_time_ > 1.5) place(out);
    }

    // ==== test aid ==== the heading of the 16 that a hopper gets furthest along in 20 s (simulated here), for the bot's runs
    float probe(V3 feet) {
        float best_yaw = yaw_, best = -1.f;
        std::string line = "probe (heading: metres made good):";
        for (int i = 0; i < 16; ++i) {
            const float yaw = static_cast<float>(i) * kPi / 8.f;
            bhop::State s;
            mover_.reset(s, feet);
            bhop::Bot hop;
            hop.mode = "hop";
            for (int t = 0; t < static_cast<int>(20.f * mover_.style().tick_rate); ++t) mover_.tick(s, hop.next(s, mover_, yaw), true);
            const V3 d = s.origin - feet;
            const float along = d.x * std::sin(yaw) + d.z * std::cos(yaw);
            line += " " + std::to_string(static_cast<int>(yaw * 180.f / kPi)) + ":" + std::to_string(static_cast<int>(along));
            if (along > best && std::fabs(d.y) < 6.f) { best = along; best_yaw = yaw; }
        }
        say(line + " -> " + std::to_string(static_cast<int>(best_yaw * 180.f / kPi)));
        return best_yaw;
    }

    static float stick(std::int16_t v, float dead) {
        const float x = std::clamp(static_cast<float>(v) / 32767.f, -1.f, 1.f);
        const float m = std::fabs(x);
        if (m <= dead) return 0.f;
        return std::copysign((m - dead) / (1.f - dead), x);
    }
    void look(const S3PluginFrame& in) {
        const float degree = kPi / 180.f;
        // the mouse: Source's m_yaw / m_pitch 0.022 degrees a count
        yaw_ -= in.mouse_dx * mouse_sensitivity_ * 0.022f * degree;
        pitch_ -= in.mouse_dy * mouse_sensitivity_ * 0.022f * degree;
        if (in.pad_connected) {
            const float rx = stick(in.rx, 0.2f), ry = stick(in.ry, 0.2f);
            const float rate = 40.f * stick_sensitivity_ * degree * static_cast<float>(in.seconds); // 200 deg/s at 5, full over
            yaw_ -= std::copysign(rx * rx, rx) * rate;
            pitch_ += std::copysign(ry * ry, ry) * rate * 0.75f;
        }
        yaw_ = std::remainder(yaw_, 2.f * kPi);
        pitch_ = std::clamp(pitch_, -89.f * degree, 89.f * degree);
    }
    void gather(const S3PluginFrame& in) {
        const auto key = [&](int vk) { return in.keys[vk & 0xFF] != 0; };
        const bool hl2 = mover_.style().jump_boost; // Half-Life 2: Shift sprints, Alt walks; CS:GO: Shift walks
        bhop::Command c;
        const float f = static_cast<float>(key('W')) - static_cast<float>(key('S'));
        const float s = static_cast<float>(key('D')) - static_cast<float>(key('A'));
        const auto& st = mover_.style();
        if (f != 0.f || s != 0.f) { c.forward_move = f * st.forward_speed; c.side_move = s * st.side_speed; }
        else if (in.pad_connected) {
            c.forward_move = stick(in.ly, 0.24f) * st.forward_speed;
            c.side_move = stick(in.lx, 0.24f) * st.side_speed;
        }
        const bool shift = key(kVkShift) || (in.pad_connected && (in.buttons & kPadLb));
        c.sprint = hl2 && shift;
        c.walk = hl2 ? key(kVkAlt) : shift;
        c.duck = key(kVkControl) || key('C') || (in.pad_connected && (in.buttons & (kPadB | kPadRightThumb)));
        jump_key_ = key(kVkSpace) || (in.pad_connected && (in.buttons & (kPadA | kPadRb)));
        if (jump_key_) jump_latch_ = true; // a tap shorter than a tick still jumps
        if (in.wheel != 0.f) wheel_jumps_ = std::min(wheel_jumps_ + static_cast<int>(std::ceil(std::fabs(in.wheel))), 4);
        held_ = c;
    }
    void step() {
        bhop::Command c = held_;
        c.yaw = yaw_;
        c.pitch = pitch_;
        bool auto_hop = auto_hop_;
        if (!bot_mode_.empty()) {
            c = bot_.next(state_, mover_, yaw_);
            yaw_ = c.yaw;
            auto_hop = true;
        } else {
            bool wheel = false;
            if (wheel_jumps_ > 0 && !wheel_down_) { wheel = true; --wheel_jumps_; } // a notch: down one tick, up the next
            wheel_down_ = wheel;
            c.jump = jump_latch_ || wheel;
            if (!jump_key_) jump_latch_ = false;
        }
        mover_.tick(state_, c, auto_hop);
        // lost: back to the last ground stood on
        air_time_ = state_.on_ground ? 0.0 : air_time_ + mover_.tick_seconds();
        if (state_.on_ground) last_ground_ = state_.origin;
        if (air_time_ > 12.0 || state_.origin.y < start_y_ - 250.f) {
            say("fell out of the world: back to the last ground");
            mover_.reset(state_, last_ground_ + V3{0.f, 0.1f, 0.f});
            previous_ = state_;
            air_time_ = 0.0;
        }
    }
    void report() {
        if (clock_ < next_report_) return;
        next_report_ = clock_ + 0.5;
        char line[200];
        std::snprintf(line, sizeof line, "t %.1f speed %.0f u/s (%.2f m/s) ground %d jumps %u at %.2f,%.2f,%.2f yaw %.1f", clock_,
                      bhop::length_2d(state_.velocity) / kUnit, bhop::length_2d(state_.velocity), state_.on_ground ? 1 : 0, state_.jumps,
                      state_.origin.x, state_.origin.y, state_.origin.z, yaw_ * 180.f / kPi);
        say(line);
    }
};

void* create(const S3PluginHost* host) {
    if (!host || host->abi_version != S3PLUGIN_ABI_VERSION || host->size < sizeof(S3PluginHost)) return nullptr;
    try { return new Plugin(*host); } catch (...) { return nullptr; }
}
void destroy(void* plugin) { delete static_cast<Plugin*>(plugin); }
void set_setting(void* plugin, const char* key, std::uint32_t index) {
    try { if (plugin) static_cast<Plugin*>(plugin)->set_setting(key, index); } catch (...) {}
}
void frame(void* plugin, const S3PluginFrame* in, S3PluginOutput* out) {
    if (!plugin || !in || !out || in->size < sizeof(S3PluginFrame)) return;
    try { static_cast<Plugin*>(plugin)->frame(*in, *out); } catch (...) { *out = S3PluginOutput{}; }
}

const S3PluginApi kApi = {
    S3PLUGIN_ABI_VERSION, sizeof(S3PluginApi), "1.0.2", static_cast<std::uint32_t>(std::size(kSettings)), kSettings,
    create, destroy, set_setting, frame,
};

} // namespace

extern "C" __declspec(dllexport) const S3PluginApi* s3_plugin_api(std::uint32_t host_abi_version) {
    return host_abi_version == S3PLUGIN_ABI_VERSION ? &kApi : nullptr;
}
