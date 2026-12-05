// SPDX-License-Identifier: GPL-3.0-only
// ==== Realistic Mod ==== the mod's request to the game, its built-in presets and the preset file text (realistic_mod.hpp; the page:
// builtin_mods.cpp).
#include "skate3/modding/realistic_mod.hpp"
#include <bit>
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

        // Krinsher Realistic: Krinsher's own Realistic set from his Reflipped table (user, 2026-12-04: "could you copy his like values
        // over too"): what his Ctrl+R hotkeys write (Ctrl+N writes his Vanilla ones) and the switches Ctrl+R turns on; the percentage
        // sliders stay the game's own. `k`: his number as it is (his Vanilla number is the port's stock, or the same kind of number:
        // a height, a speed). `r`: the port's slider counts something else than his number (a multiplier, a field his Vanilla number
        // does not match), so his change: the port's stock x his Realistic / his Vanilla. research/modding/REALISTIC_MOD.md
        // "Krinsher's values".
        RealisticTuning krinsher = stock;
        const auto k = [&](Tune id, float v) { krinsher.tunes[static_cast<std::size_t>(id)] = v; };
        const auto r = [&](Tune id, float realistic, float vanilla) {
            k(id, stock_tunes()[static_cast<std::size_t>(id)] * realistic / vanilla);
        };
        // On board / Pop height, Footplant, Hippy jump (heights in m, speeds in m/s)
        k(Tune::general_pop, -1.25f);
        k(Tune::high_pop, 1.65f);
        k(Tune::low_pop, 1.375f);
        k(Tune::manual_pop, 1.3f);
        k(Tune::lip_pop_out, 1.25f);
        k(Tune::grind_pop_out, 1.75f);
        k(Tune::tip_pop_out, 1.5f);
        k(Tune::side_ollie, 0.f);
        k(Tune::footplant_damage, 7.5f);
        k(Tune::nocomply_speed, 1.5f);
        k(Tune::nocomply_pop, 2.25f);
        k(Tune::hippy_damage, 8.f);
        k(Tune::hippy_height, 13.f);
        // On board / Grind
        r(Tune::grind_friction_1, 60.f, 40.f);
        r(Tune::grind_friction_2, 75.f, 50.f);
        r(Tune::pinch, 0.4f, 0.25f);
        r(Tune::center_5050, 300.f, 400.f);
        k(Tune::exit_grind_height, 250.f);
        r(Tune::fs_grind_spin, 1.f, 0.85f);
        r(Tune::bs_grind_spin, -1.f, -0.85f); // (his BS number is negative: the port's slider is the size)
        r(Tune::lock_in, 8.f, 90.f);
        r(Tune::foot_pressure, 0.75f, 90.f);
        // On board (General friction slow: his Vanilla is 0, so no change of the port's drag can be read from it: left stock)
        r(Tune::pump_force, 0.0135f, 0.016f);
        k(Tune::fall_damage, 4.5f);
        r(Tune::push_force, 0.4f, 0.6f);
        k(Tune::push_top_speed, 15.f);
        k(Tune::spin_speed, 1.2f);
        r(Tune::landing_helper, 0.025f, 0.018f);
        k(Tune::flip_speed, -4.f); // TU3's own clamp with a negative maximum: every active body flip turns at -4 rad/s, as in his game
        k(Tune::ramp_magnet, 0.0065f);
        k(Tune::vert_force, 0.f);
        // Gravity
        k(Tune::gravity, -12.5f);
        k(Tune::gravity_2, -12.5f);
        k(Tune::bail_gravity, -12.5f);
        k(Tune::hippy_gravity, -12.5f);
        k(Tune::jump_gravity, -12.5f);
        // On foot: his Movement Speeds script (Ctrl+R) writes Run 8.5 and switches Infinite Sprint on; his walk is 1 and his own jog
        // button script raises it ("Jogging Realistic" 4, a hotkey of its own). The port has no jog button: Jog Speed = his jog.
        k(Tune::jump_height, 12.5f);
        k(Tune::jump_forward, 1.4f);
        k(Tune::jog_speed, 4.f);
        k(Tune::run_speed, 8.5f);
        k(Tune::infinite_sprint, 1.f);
        // Ragdoll (Ctrl+R switches his "Remove Ragdoll Alignment" scripts OFF: off = his code patches in, the alignment removed; their
        // off state also blanks the two falling spin numbers, as Remove Ragdoll forces does)
        k(Tune::writhe, 1.f);
        k(Tune::no_alignment, 1.f);
        k(Tune::no_alignment_2, 1.f);
        k(Tune::fall_spin_fb, 0.f);
        k(Tune::fall_spin, 0.f);
        k(Tune::no_forces, 1.f);
        k(Tune::friction_upper, 0.6f);
        k(Tune::friction_mid, 0.6f);
        k(Tune::friction_lower, 0.6f);
        k(Tune::tweak_ud, 0.03f);
        k(Tune::tweak_lr, 0.03f);
        k(Tune::rebound_upper, 0.02f);
        k(Tune::rebound_legs, 0.02f);
        k(Tune::ragdoll_damping, 0.2f);
        k(Tune::tweak_damping, 10.f);
        k(Tune::self_preservation, 0.04f);
        k(Tune::bail_timer, 120.f); // his 9999 (never by itself): the slider's top, past his Hall of Meat Bail Timer, is the same
        k(Tune::bone_break, 1.f);
        k(Tune::no_bone_slowmo, 1.f);
        // Hall of Meat
        k(Tune::hom_bail_timer, 100.f);
        k(Tune::spread_back, 0.f);
        k(Tune::spread_fwd, 0.f);
        k(Tune::slow_fall_spread, 0.f);
        k(Tune::torpedo_spin, 0.f);
        k(Tune::cannon_back, 0.f);
        k(Tune::cannon_fwd, 0.f);
        // Animation
        r(Tune::ollie_n_start, 0.75f, 1.2f);
        k(Tune::ollie_n_end, 0.75f);
        k(Tune::ollie_s_start, 0.75f);
        k(Tune::ollie_s_end, 0.75f);
        k(Tune::landing_speed, 0.75f);
        k(Tune::spin_shoulder, -1.f);
        k(Tune::grind_shoulder, -1.f);
        r(Tune::stops_running, 0.75f, 1.f);
        k(Tune::stops_running_fast, 0.75f);
        k(Tune::arms_windmill, 2.5f);
        // Camera (both Hall of Meat camera switches on, as his Ctrl+R: the Low camera holds)
        k(Tune::hom_cam_low, 1.f);
        k(Tune::hom_cam_high, 1.f);
        k(Tune::no_speed_fx, 1.f);
        k(Tune::shake_mult, 5.f); // his 0.01 -> 0.75 (x75): the slider's top; the speed shake is off in his set anyway
        k(Tune::shake_speed, 0.75f);
        k(Tune::offboard_v_speed, 1.25f);
        k(Tune::no_fisheye, 1.f);
        // Graphics, Misc
        k(Tune::saturation, 0.6f);
        k(Tune::contrast, 1.4f);
        k(Tune::landing_particles, 0.f);
        r(Tune::back_to_marker, 0.25f, 0.2f);
        k(Tune::pedestrians, 18.f);
        out.push_back({"Krinsher Realistic", krinsher});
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
    // Krinsher's tunables: the ones changed, in the game's own numbers
    bool first = true;
    for (std::size_t i = 0; i < kTuneCount; ++i) {
        const auto& info = tune_info()[i];
        if (std::bit_cast<std::uint32_t>(tuning.tunes[i]) == std::bit_cast<std::uint32_t>(info.stock)) continue;
        if (first) out << "# Krinsher's tunables (his Reflipped table): the game's own numbers, switches on / off\n";
        first = false;
        out << "k." << info.key << '\t';
        if (info.toggle) out << (tuning.tunes[i] != 0.f ? "on" : "off");
        else {
            char text[32];
            std::snprintf(text, sizeof text, "%.9g", static_cast<double>(tuning.tunes[i]));
            out << text;
        }
        out << "\t# " << info.name << '\n';
    }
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
        if (key.starts_with("k."))
            for (std::size_t i = 0; i < kTuneCount; ++i) {
                const auto& info = tune_info()[i];
                if (key.compare(2, std::string::npos, info.key) != 0) continue;
                known = true;
                const auto v = lower(value);
                if (info.toggle) file.tuning.tunes[i] = v == "on" || v == "1" || v == "true" || v == "yes" ? 1.f : 0.f;
                else {
                    const std::string number(value);
                    char* stop = nullptr;
                    const double x = std::strtod(number.c_str(), &stop);
                    if (stop != number.c_str() && std::isfinite(x))
                        file.tuning.tunes[i] = static_cast<float>(std::clamp(x, static_cast<double>(info.min), static_cast<double>(info.max)));
                }
            }
        if (!known && unknown) unknown->push_back(key);
    }
    if (!format) return std::nullopt;
    return file;
}

} // namespace skate3::modding
