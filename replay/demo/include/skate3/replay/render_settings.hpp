#pragma once
// ==== demo render ==== the export settings of a render started inside the game (Community Edition, HOST; research/DEMO_FILES.md
// "Version 2"): the video's size, rate, quality, HUD on / off, sound on / off and file name, on a settings screen of the game's own
// Game Settings movie (host_settings.hpp rows: selectors, a slider, the file name typed through the text entry popup, "Render").
// The videos go to `videos\` beside the game's exe unless the name holds a folder.
#include "skate3/assets/host_settings.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace skate3::replay::demo {

struct RenderChoice {
    std::uint32_t width = 1920, height = 1080;
    std::uint32_t fps = 60;
    int quality = 60;          // 10..100 (video_writer.hpp Settings::quality)
    bool hud = true, sound = true;
    std::string name;          // the file's name without ".mp4"; empty: the demo's own name
};

inline const std::vector<std::array<std::uint32_t, 2>>& render_sizes() {
    static const std::vector<std::array<std::uint32_t, 2>> sizes{{1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}};
    return sizes;
}
inline const std::vector<std::uint32_t>& render_rates() {
    static const std::vector<std::uint32_t> rates{30, 60, 120, 144, 240};
    return rates;
}

// The characters a typed file name keeps (letters, digits, space and - _ . ( ) [ ]), trimmed, without trailing dots or spaces
// (Windows drops them), at most 64 characters, without the ".mp4" it may end with. Empty when nothing is left.
inline std::string clean_video_name(std::string typed) {
    std::string out;
    for (const char c : typed) {
        const auto u = static_cast<unsigned char>(c);
        if (std::isalnum(u) || c == ' ' || c == '-' || c == '_' || c == '.' || c == '(' || c == ')' || c == '[' || c == ']') out += c;
    }
    const auto lower_ends = [&](const char* ext) {
        const std::string e(ext);
        if (out.size() < e.size()) return false;
        for (std::size_t i = 0; i < e.size(); ++i)
            if (std::tolower(static_cast<unsigned char>(out[out.size() - e.size() + i])) != e[i]) return false;
        return true;
    };
    while (!out.empty() && out.back() == ' ') out.pop_back();
    if (lower_ends(".mp4")) out.resize(out.size() - 4);
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    if (out.size() > 64) out.resize(64);
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    return out;
}

// The video's path: `<folder>\<name>.mp4`, the demo's own name when none was typed, never over an existing file (" (2)", ...).
inline std::filesystem::path video_path(const std::filesystem::path& folder, const RenderChoice& c, const std::string& demo_name,
                                        const std::function<bool(const std::filesystem::path&)>& exists) {
    std::string base = clean_video_name(c.name);
    if (base.empty()) base = clean_video_name(demo_name);
    if (base.empty()) base = "demo";
    auto path = folder / (base + ".mp4");
    for (int n = 2; exists && exists(path) && n < 1000; ++n) path = folder / (base + " (" + std::to_string(n) + ").mp4");
    return path;
}

// The settings screen (owner "core:demo", id "render"): `render` runs on the Render row. The rows read and write `c`, which must
// outlive the screen's registration.
inline assets::HostSettingsScreen render_settings_screen(RenderChoice& c, std::function<void()> render, bool listed = false) {
    assets::HostSettingsScreen s;
    s.owner = "core:demo";
    s.id = "render";
    s.title = "Render Video";
    s.listed = listed;
    const auto step = [](auto& list, auto now, int direction) {
        std::size_t i = 0;
        while (i < list.size() && !(list[i] == now)) ++i;
        if (i == list.size()) return list[direction > 0 ? 0 : list.size() - 1];
        return list[(i + list.size() + (direction > 0 ? 1 : list.size() - 1)) % list.size()];
    };
    assets::HostSettingRow size;
    size.title = "Resolution";
    size.text = [&c] { return std::to_string(c.width) + " x " + std::to_string(c.height); };
    size.change = [&c, step](int d) { const auto v = step(render_sizes(), std::array<std::uint32_t, 2>{c.width, c.height}, d); c.width = v[0]; c.height = v[1]; };
    s.rows.push_back(size);
    assets::HostSettingRow rate;
    rate.title = "Frame Rate";
    rate.text = [&c] { return std::to_string(c.fps) + " fps"; };
    rate.change = [&c, step](int d) { c.fps = step(render_rates(), c.fps, d); };
    s.rows.push_back(rate);
    assets::HostSettingRow quality;
    quality.title = "Quality";
    quality.slider = true;
    quality.number = [&c] { return std::clamp(c.quality / 10, 1, 10); };
    quality.change = [&c](int d) { c.quality = std::clamp(c.quality + 10 * d, 10, 100); };
    s.rows.push_back(quality);
    const auto on_off = [](const char* title, bool& flag) {
        assets::HostSettingRow r;
        r.title = title;
        r.text = [&flag] { return std::string(flag ? "On" : "Off"); };
        r.change = [&flag](int) { flag = !flag; };
        return r;
    };
    s.rows.push_back(on_off("HUD", c.hud));
    s.rows.push_back(on_off("Sound", c.sound));
    assets::HostSettingRow name;
    name.title = "File Name";
    name.text = [&c] { return c.name.empty() ? std::string("(the demo's name)") : c.name; };
    name.typed = [&c](const std::string& t) { c.name = clean_video_name(t); };
    name.typed_initial = [&c] { return c.name; };
    name.max_length = 64;
    for (char ch = 'a'; ch <= 'z'; ++ch) name.valid_characters += ch;
    for (char ch = 'A'; ch <= 'Z'; ++ch) name.valid_characters += ch;
    name.valid_characters += "0123456789 -_.()[]";
    s.rows.push_back(name);
    assets::HostSettingRow where;
    where.title = "Videos go to the videos folder beside skate 3.exe";
    where.label = true;
    s.rows.push_back(where);
    assets::HostSettingRow go;
    go.title = "Render";
    go.activate = std::move(render);
    s.rows.push_back(go);
    return s;
}

} // namespace skate3::replay::demo
