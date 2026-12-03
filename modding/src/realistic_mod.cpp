// SPDX-License-Identifier: GPL-3.0-only
// ==== Realistic Mod ==== the mod's request to the game, its built-in presets and the preset file text (realistic_mod.hpp; the page:
// builtin_mods.cpp).
#include "skate3/modding/realistic_mod.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace skate3::modding {
namespace {
RealisticTuning g_request;      // main thread only (the mod sets it, main.cpp reads it)
std::uint64_t g_revision = 0;

std::string_view trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return s;
}
std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}
} // namespace

const RealisticTuning& realistic_request() { return g_request; }
std::uint64_t realistic_request_revision() { return g_revision; }
void set_realistic_request(const RealisticTuning& t) {
    if (t == g_request) return;
    g_request = t;
    ++g_revision;
}

RealisticControl& realistic_control() {
    static RealisticControl control;
    return control;
}

const std::vector<RealisticPreset>& realistic_presets() {
    static const std::vector<RealisticPreset> list = [] {
        std::vector<RealisticPreset> out;
        RealisticTuning stock;
        stock.on = true;

        // Realistic: the mod's base (user, 2026-12-03: "aim to make a realistic base setting"). Real skating against what the hidden
        // runs measured of Skate 3 (research/modding/REALISTIC_MOD.md): Skate 3's ollie rises ~0.96 m over 0.73 s; a strong street
        // ollie is nearer 0.7 m over ~0.6 s, so the pop is 75 % and gravity 110 % (measured: 0.81 m over 0.6 s; the deck's rise
        // moves less than the launch). A push gains ~4.8 m/s and pushing tops out at 8.5 m/s in Skate 3; real pushes add ~1-1.5 m/s and cruise at 5-7 m/s:
        // push 80 %, top speed 85 % (~7.2 m/s). Good wheels on smooth ground roll on: rolling friction 70 %. Trucks answer a little
        // sooner (carve 115 %), spins are slower (air spin 80 %), landings must be cleaner (landing tolerance 80 %), a manual has to be
        // held (manual wobble 130 %), slides are a little longer (powerslide 90 %). The board is caught by hand (Manual Catch) and
        // the flick sets the trick's speed; grinds reach out less (60 %, the air assist kept); no auto revert, no auto push. Air
        // auto-align stays on: Skate 3's left-stick spin is coarse, and without it most landings off a spin bail. The camera sits
        // lower and wider, nearer a filmer's angle.
        RealisticTuning realistic = stock;
        realistic.gravity = 1.1f;
        realistic.pop = 0.75f;
        realistic.push = 0.8f;
        realistic.top_speed = 0.85f;
        realistic.rolling_friction = 0.7f;
        realistic.carve = 1.15f;
        realistic.air_spin = 0.8f;
        realistic.landing_tolerance = 0.8f;
        realistic.powerslide_friction = 0.9f;
        realistic.manual_wobble = 1.3f;
        realistic.flick_speed = true;
        realistic.manual_catch = true;
        realistic.grind_magnet = 0.6f;
        realistic.auto_revert = false;
        realistic.auto_push = false;
        realistic.camera_height = 0.8f;
        realistic.camera_distance = 0.9f;
        realistic.camera_fov = 1.1f;
        out.push_back({"Realistic", realistic});

        // Skate 3 Default: every value the game's own (the mod on, nothing changed).
        out.push_back({"Skate 3 Default", stock});
        return out;
    }();
    return list;
}

std::string realistic_preset_text(const std::string& name, const RealisticTuning& tuning) {
    std::ostringstream out;
    out << "# Realistic Mod preset (Skate 3 Community Edition). Numbers are percentages of Skate 3's own value (100 = the game's),\n"
           "# switches are on / off. A line left out is the game's own value. Put this file in the mod's presets folder to use it.\n";
    out << "format\t1\nname\t" << name << '\n';
    for (const auto& f : RealisticTuning::float_fields()) {
        char text[32];
        std::snprintf(text, sizeof text, "%g", std::round(static_cast<double>(tuning.*f.field) * 1000.0) / 10.0);
        out << f.key << '\t' << text << '\n';
    }
    for (const auto& f : RealisticTuning::flag_fields()) out << f.key << '\t' << (tuning.*f.field ? "on" : "off") << '\n';
    return out.str();
}

std::optional<RealisticPresetFile> realistic_preset_parse(std::string_view text, std::vector<std::string>* unknown) {
    RealisticPresetFile file;
    file.tuning.on = true;
    bool format = false;
    std::size_t at = 0;
    while (at < text.size()) {
        const auto end = text.find('\n', at);
        std::string_view line = text.substr(at, end == std::string_view::npos ? std::string_view::npos : end - at);
        at = end == std::string_view::npos ? text.size() : end + 1;
        if (const auto hash = line.find('#'); hash != std::string_view::npos) line = line.substr(0, hash);
        line = trim(line);
        if (line.empty()) continue;
        std::size_t split = line.find_first_of("\t=");
        if (split == std::string_view::npos) split = line.find(' ');
        if (split == std::string_view::npos) continue;
        const std::string key = lower(trim(line.substr(0, split)));
        const std::string_view value = trim(line.substr(split + 1));
        if (key == "format") { format = value == "1"; continue; }
        if (key == "name") { file.name = std::string(value); continue; }
        bool known = false;
        for (const auto& f : RealisticTuning::float_fields())
            if (key == f.key) {
                known = true;
                const std::string number(value);
                char* stop = nullptr;
                const double percent = std::strtod(number.c_str(), &stop);
                if (stop != number.c_str() && std::isfinite(percent)) file.tuning.*f.field = static_cast<float>(std::clamp(percent / 100.0, 0.0, 4.0));
            }
        for (const auto& f : RealisticTuning::flag_fields())
            if (key == f.key) {
                known = true;
                const auto v = lower(value);
                file.tuning.*f.field = v == "on" || v == "1" || v == "true" || v == "yes";
            }
        if (!known && unknown) unknown->push_back(key);
    }
    if (!format) return std::nullopt;
    return file;
}

} // namespace skate3::modding
