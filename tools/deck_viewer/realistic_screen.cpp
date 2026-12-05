// SPDX-License-Identifier: GPL-3.0-only
// ==== Realistic Mod ==== realistic_screen.hpp: the Realistic Mod's settings window (HOST, Community Edition).
#include "realistic_screen.hpp"

#include "skate3/assets/apt_renderer.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <bit>
#include <cctype>
#include <cstdio>
#include <cmath>
#include <iostream>
#include <sstream>

namespace skate3::viewer::host {
namespace {

using rui::Colour;
using skate3::RealisticTuning;

// the Advanced Editor's / TAS tools' colours (replay/studio theme.hpp)
constexpr Colour kPanel{.055f, .066f, .078f, .94f};
constexpr Colour kPanelDark{.035f, .043f, .05f, .96f};
constexpr Colour kLane{.085f, .1f, .115f, .9f};
constexpr Colour kEdge{.17f, .2f, .23f, 1.f};
constexpr Colour kButton{.14f, .165f, .18f, 1.f};
constexpr Colour kButtonHot{.2f, .235f, .255f, 1.f};
constexpr Colour kButtonDown{.25f, .29f, .31f, 1.f};
constexpr Colour kText{.93f, .94f, .95f, 1.f};
constexpr Colour kTextDim{.6f, .64f, .68f, 1.f};
constexpr Colour kTextFaint{.4f, .44f, .48f, 1.f};
constexpr Colour kAccent{1.f, .455f, 0.f, 1.f};
constexpr Colour kAccentText{.063f, .075f, .082f, 1.f};
constexpr Colour kWarning{.94f, .55f, .4f, 1.f};
constexpr Colour kGood{.45f, .85f, .58f, 1.f};
constexpr float kText1 = 15.f, kSmall = 12.5f, kTiny = 11.f;
constexpr float kPanelWidth = 430.f, kRow = 30.f, kPresetRow = 22.f;
constexpr int kPresetRowsShown = 5;

// A row of a tab: a slider (a percentage `value`, or one of Krinsher's tunables `tune` in the game's own units), a switch (`flag`,
// or a toggle tunable), or a section title (`section`: no control).
struct Row {
    const char* label;
    float RealisticTuning::*value;
    bool RealisticTuning::*flag;
    float min, max, step;
    const char* hint;
    int tune = -1;          // index into skate3::tune_info()
    bool section = false;   // a title line over the rows under it
};
constexpr Row slider(const char* label, float RealisticTuning::*value, float min, float max, float step, const char* hint) {
    return {label, value, nullptr, min, max, step, hint};
}
constexpr Row toggle(const char* label, bool RealisticTuning::*flag, const char* hint) { return {label, nullptr, flag, 0.f, 0.f, 0.f, hint}; }

bool is_switch(const Row& r) { return r.flag || (r.tune >= 0 && skate3::tune_info()[static_cast<std::size_t>(r.tune)].toggle); }
float stock_of(const Row& r) { return r.tune >= 0 ? skate3::tune_info()[static_cast<std::size_t>(r.tune)].stock : 1.f; }
float value_of(const RealisticTuning& t, const Row& r) { return r.tune >= 0 ? t.tunes[static_cast<std::size_t>(r.tune)] : t.*r.value; }
void set_value(RealisticTuning& t, const Row& r, float v) {
    if (r.tune >= 0) t.tunes[static_cast<std::size_t>(r.tune)] = v;
    else t.*r.value = v;
}
bool switch_of(const RealisticTuning& t, const Row& r) { return r.tune >= 0 ? t.tunes[static_cast<std::size_t>(r.tune)] != 0.f : t.*r.flag; }
void set_switch(RealisticTuning& t, const Row& r, bool on) {
    if (r.tune >= 0) t.tunes[static_cast<std::size_t>(r.tune)] = on ? 1.f : 0.f;
    else t.*r.flag = on;
}
// "85 %" (a percentage), or the value in the game's units with as many decimals as the step has ("1.70", "-9.8", "6")
std::string shown(const Row& r, float v) {
    if (r.tune < 0) return std::to_string(static_cast<int>(std::lround(static_cast<double>(v) * 100.0))) + " %";
    int decimals = 0;
    for (double s = r.step; decimals < 4 && std::fabs(s - std::round(s)) > 1e-6; s *= 10.0) ++decimals;
    char text[32];
    std::snprintf(text, sizeof text, "%.*f", decimals, static_cast<double>(v));
    return text;
}

// The tabs (the same values, ranges and steps as the mod page's rows: modding/src/builtin_mods.cpp RealisticMod), then "Tunables":
// Krinsher's (his Reflipped table's Tunables group, by name), one group a sub-tab.
const std::array<const char*, 6> kTabNames{"Physics", "Tricks", "Grinds", "Assists", "Camera", "Tunables"};
constexpr int kTunablesTab = 5;
// Krinsher's groups, in the table's order, and each group's rows (a section title where his sub-group changes).
const std::vector<std::pair<std::string, std::vector<Row>>>& tunable_groups() {
    static const auto groups = [] {
        std::vector<std::pair<std::string, std::vector<Row>>> out;
        const auto& info = skate3::tune_info();
        std::string section;
        for (std::size_t i = 0; i < info.size(); ++i) {
            const auto& t = info[i];
            if (out.empty() || out.back().first != t.tab) {
                out.push_back({t.tab, {}});
                section.clear();
            }
            auto& rows = out.back().second;
            if (t.section[0] && section != t.section) {
                section = t.section;
                Row title{t.section, nullptr, nullptr, 0.f, 0.f, 0.f, ""};
                title.section = true;
                rows.push_back(title);
            }
            Row row{t.name, nullptr, nullptr, t.min, t.max, t.step, t.hint};
            row.tune = static_cast<int>(i);
            rows.push_back(row);
        }
        return out;
    }();
    return groups;
}
const std::array<std::vector<Row>, 5>& tabs() {
    static const std::array<std::vector<Row>, 5> t{{
        {
            slider("Gravity", &RealisticTuning::gravity, .5f, 2.f, .05f, "How hard you come down. An ollie keeps its height, the air time changes."),
            slider("Pop Height", &RealisticTuning::pop, .5f, 2.f, .05f, "How high an ollie lifts you."),
            slider("Push Strength", &RealisticTuning::push, .25f, 3.f, .05f, "How much speed each push adds."),
            slider("Top Speed", &RealisticTuning::top_speed, .5f, 2.f, .05f, "The fastest pushing takes you."),
            slider("Rolling Friction", &RealisticTuning::rolling_friction, 0.f, 3.f, .1f, "How quickly rolling slows you down."),
            slider("Carve Response", &RealisticTuning::carve, .25f, 2.f, .05f, "How sharply the trucks turn."),
            slider("Air Spin Speed", &RealisticTuning::air_spin, .25f, 2.f, .05f, "How fast the left stick spins you in the air."),
            slider("Board Weight", &RealisticTuning::board_weight, .5f, 2.f, .05f, "A heavier board flips and spins slower."),
            slider("Landing Tolerance", &RealisticTuning::landing_tolerance, .25f, 2.f, .05f, "How crooked a landing you can ride away from."),
            slider("Powerslide Friction", &RealisticTuning::powerslide_friction, .25f, 3.f, .05f, "How quickly a powerslide stops you."),
            slider("Manual Wobble", &RealisticTuning::manual_wobble, 0.f, 3.f, .1f, "How much a manual rocks: more is harder to hold."),
        },
        {
            slider("Trick Speed", &RealisticTuning::trick_speed, .25f, 2.f, .05f, "How fast flip tricks turn."),
            toggle("Flick Sets Trick Speed", &RealisticTuning::flick_speed, "A slower flick turns the board slower (too slow and you bail)."),
            slider("Flick Sensitivity", &RealisticTuning::flick_sensitivity, .25f, 2.f, .05f, "How much the flick's speed changes the trick's."),
            toggle("Manual Catch", &RealisticTuning::manual_catch, "The board keeps flipping while the flick is held: let go to catch."),
        },
        {
            slider("Grind Magnetism", &RealisticTuning::grind_magnet, 0.f, 2.f, .05f, "How far a grind reaches out to pull you onto it."),
        },
        {
            toggle("Auto Revert", &RealisticTuning::auto_revert, "Off: a crooked landing slides until you sort it out."),
            toggle("Air Auto-Align", &RealisticTuning::air_align, "Off: only the left stick turns you to line up a landing."),
            toggle("Grind Air Assist", &RealisticTuning::grind_assist, "Off: no steering onto a grind in the air."),
            toggle("Auto Push", &RealisticTuning::auto_push, "Off: no automatic pushing (Easy has it)."),
        },
        {
            slider("Camera Height", &RealisticTuning::camera_height, .25f, 2.f, .05f, "How high the follow camera sits."),
            slider("Camera Distance", &RealisticTuning::camera_distance, .5f, 2.f, .05f, "How far behind you it follows."),
            slider("Field of View", &RealisticTuning::camera_fov, .6f, 1.5f, .05f, "How wide it sees."),
        },
    }};
    return t;
}

float snapped(float v, const Row& r) {
    const double stock = stock_of(r);
    double s = std::round(static_cast<double>(v) / r.step) * r.step;
    s = std::clamp(s, static_cast<double>(r.min), static_cast<double>(r.max));
    if (std::fabs(s - stock) < r.step * 0.5) return stock_of(r); // the step nearest the game's value is exactly the game's value
    return static_cast<float>(s);
}
std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string trimmed(const std::string& s) {
    const auto first = s.find_first_not_of(' ');
    return first == std::string::npos ? std::string() : s.substr(first, s.find_last_not_of(' ') - first + 1);
}
std::vector<float> numbers(const std::string& s) {
    std::vector<float> out;
    std::istringstream in(s);
    for (std::string part; std::getline(in, part, ',');) try { out.push_back(std::stof(part)); } catch (const std::exception&) {}
    return out;
}

} // namespace

void RealisticScreen::open() {
    if (open_) return;
    open_ = true;
    drag_row_ = -1;
    active_ = 0;
    naming_ = false;
    confirm_ = Confirm::none;
    std::cout << "REALISTIC_WINDOW open\n";
}

void RealisticScreen::close() {
    if (!open_) return;
    open_ = false;
    naming_ = false;
    drag_row_ = -1;
    std::cout << "REALISTIC_WINDOW closed\n";
}

void RealisticScreen::message(std::string text, double seconds) {
    if (text.empty()) return;
    std::cout << "REALISTIC_WINDOW " << text << '\n';
    message_ = std::move(text);
    message_warn_ = false;
    message_until_ = clock_ + seconds;
}

std::uint32_t RealisticScreen::wid(std::string_view id) const {
    std::uint32_t h = 2166136261u;
    for (const char c : id) { h ^= static_cast<unsigned char>(c); h *= 16777619u; }
    return h | 1u;
}

bool RealisticScreen::button(std::string_view id, const rui::Rect& r, std::string_view label, bool on, bool enabled) {
    const auto i = wid(id);
    const bool hot = enabled && r.contains(in_.pointer);
    if (hot && in_.left_pressed && drag_row_ < 0) active_ = i;
    bool clicked = false;
    if (active_ == i && in_.left_released) { clicked = hot; active_ = 0; }
    Colour bg = on ? kAccent : (active_ == i && hot ? kButtonDown : hot ? kButtonHot : kButton);
    if (!enabled) bg = rui::with_alpha(bg, .45f);
    canvas_.rect(r, bg);
    canvas_.text_fit(label, r.x + r.w * .5f, r.y + (r.h - kSmall) * .5f, kSmall, r.w - 6.f, on ? kAccentText : enabled ? kText : kTextFaint, rui::Align::centre);
    return clicked;
}

void RealisticScreen::remember(std::string_view what, const rui::Rect& r) { places_.emplace_back(std::string(what), r); }

rui::Rect RealisticScreen::test_rect(std::string_view what) const {
    for (const auto& [name, r] : places_)
        if (name == what) return r;
    return {};
}

void RealisticScreen::layout() {
    panel_ = {w_ - kPanelWidth - 14.f, 14.f, kPanelWidth, 692.f};
    rui::Rect r = panel_;
    header_ = r.take_top(48.f);
    tabs_ = r.inset(10.f, 0.f).take_top(28.f);
    r.take_top(34.f);
    footer_ = r.take_bottom(46.f);
    presets_ = r.take_bottom(214.f);
    groups_ = {};
    if (tab_ == kTunablesTab) { // Krinsher's groups: two lines of chips over the rows
        groups_ = r.inset(10.f, 0.f).take_top(48.f);
        r.take_top(54.f);
    }
    body_ = r;
}

// ------------------------------------------------------------------ the frame
void RealisticScreen::frame(const rui::Input& in, double seconds, bool visible) {
    clock_ += seconds;
    in_ = in;
    if (!script_.empty()) apply_script(in_);
    if (in_.left_pressed && in_.pointer) { // a double click: two presses within 0.35 s a few units apart (the host does not say)
        const auto p = *in_.pointer;
        in_.double_click = in_.double_click || (clock_ - last_press_ < .35 && std::fabs(p[0] - last_at_[0]) < 5.f && std::fabs(p[1] - last_at_[1]) < 5.f);
        last_press_ = in_.double_click ? -10.0 : clock_;
        last_at_ = p;
    }
    const auto stage = assets::apt_screen();
    w_ = stage.height ? 720.f * static_cast<float>(stage.width) / static_cast<float>(stage.height) : 1280.f;
    canvas_.begin(w_, font);
    places_.clear();
    if (!open_ || !visible) {
        if (in_.left_released) active_ = 0;
        return;
    }
    auto& ctl = modding::realistic_control();
    layout();
    hint_.clear();
    handle_keys(ctl);
    if (!open_) return; // Esc
    // the panel
    canvas_.rect(panel_, kPanel);
    canvas_.rect({panel_.x, panel_.y, panel_.w, 3.f}, kAccent);
    canvas_.frame(panel_, kEdge);
    draw_header(ctl);
    if (!open_) return; // the close box
    if (ctl.running()) {
        draw_tabs();
        draw_rows(ctl);
        draw_presets(ctl);
    } else draw_off();
    draw_footer();
    if (in_.left_released) {
        if (drag_row_ >= 0 && drag_changed_ && ctl.running()) ctl.set(ctl.settings(), true); // the drag's value saved when let go
        drag_row_ = -1;
        active_ = 0;
    }
}

void RealisticScreen::render(std::vector<render::UiVertex>& v, std::vector<render::UiBatch>& b) const { canvas_.emit(v, b); }

void RealisticScreen::handle_keys(modding::RealisticControl& ctl) {
    if (naming_) {
        for (const auto& k : keys_) name_.apply(k, clip_);
        keys_.clear();
        if (in_.hit(VK_RETURN)) do_save(ctl);
        else if (in_.hit(VK_ESCAPE)) naming_ = false;
        return;
    }
    keys_.clear();
    if (in_.hit(VK_ESCAPE)) { close(); return; }
    if (in_.ctrl && in_.hit('S') && ctl.running()) do_save(ctl);
}

void RealisticScreen::draw_header(modding::RealisticControl& ctl) {
    const auto& h = header_;
    canvas_.text("Realistic Mod", h.x + 14.f, h.y + 10.f, 18.f, kText);
    const bool online = links.online && links.online();
    const bool on = ctl.running();
    if (online) canvas_.text_fit("Online: everyone plays stock Skate 3", h.x + 14.f, h.y + 30.f, kTiny, 250.f, kWarning);
    else if (on && tab_ == kTunablesTab) canvas_.text_fit("Tunables: Krinsher's Reflipped table. Changes are felt at once", h.x + 14.f, h.y + 30.f, kTiny, 250.f, kTextDim);
    else canvas_.text(on ? "Changes are felt at once" : "Switched off", h.x + 14.f, h.y + 30.f, kTiny, on ? kTextDim : kTextFaint);
    // the close box
    const rui::Rect x{h.right() - 34.f, h.y + 12.f, 22.f, 22.f};
    remember("close", x);
    const bool hot = x.contains(in_.pointer);
    canvas_.rect(x, hot ? kButtonHot : kButton);
    canvas_.line(x.x + 6.f, x.y + 6.f, x.right() - 6.f, x.bottom() - 6.f, hot ? kText : kTextDim, 2.f);
    canvas_.line(x.right() - 6.f, x.y + 6.f, x.x + 6.f, x.bottom() - 6.f, hot ? kText : kTextDim, 2.f);
    if (hot && in_.left_pressed) { close(); return; }
    // the mod On / Off (Game Settings > Mods > Realistic Mod > Enabled)
    const rui::Rect p{x.x - 72.f, h.y + 12.f, 64.f, 22.f};
    remember("power", p);
    if (button("power", p, on ? "On" : "Off", on) && links.set_mod_on) {
        links.set_mod_on(!on);
        message(on ? "Realistic Mod off: Skate 3's own physics" : "Realistic Mod on");
    }
    if (p.contains(in_.pointer)) hint_ = "The Realistic Mod on or off (also in Game Settings > Mods).";
}

void RealisticScreen::draw_tabs() {
    const int n = static_cast<int>(kTabNames.size());
    const float w = (tabs_.w - 4.f * static_cast<float>(n - 1)) / static_cast<float>(n);
    for (int i = 0; i < n; ++i) {
        const rui::Rect r{tabs_.x + static_cast<float>(i) * (w + 4.f), tabs_.y, w, tabs_.h};
        remember("tab:" + std::to_string(i), r);
        if (button("tab" + std::to_string(i), r, kTabNames[static_cast<std::size_t>(i)], tab_ == i)) {
            tab_ = i;
            drag_row_ = -1;
        }
        if (i == kTunablesTab && r.contains(in_.pointer)) hint_ = "Krinsher's tunables (his Reflipped table), in the game's own numbers.";
    }
    if (tab_ != kTunablesTab) return;
    // Krinsher's groups: two lines of chips
    const auto& groups = tunable_groups();
    const int per_line = static_cast<int>((groups.size() + 1) / 2);
    const float cw = (groups_.w - 4.f * static_cast<float>(per_line - 1)) / static_cast<float>(std::max(per_line, 1));
    for (int i = 0; i < static_cast<int>(groups.size()); ++i) {
        const int line = i / std::max(per_line, 1), col = i % std::max(per_line, 1);
        const rui::Rect r{groups_.x + static_cast<float>(col) * (cw + 4.f), groups_.y + static_cast<float>(line) * 25.f, cw, 21.f};
        remember("group:" + std::to_string(i), r);
        if (button("group" + std::to_string(i), r, groups[static_cast<std::size_t>(i)].first, group_ == i)) {
            group_ = i;
            drag_row_ = -1;
        }
    }
}

namespace {
const std::vector<Row>& rows_for(int tab, int group) {
    if (tab == kTunablesTab) {
        const auto& groups = tunable_groups();
        static const std::vector<Row> none;
        return groups.empty() ? none : groups[static_cast<std::size_t>(std::clamp(group, 0, static_cast<int>(groups.size()) - 1))].second;
    }
    return tabs()[static_cast<std::size_t>(tab)];
}
} // namespace

void RealisticScreen::draw_rows(modding::RealisticControl& ctl) {
    const auto& rows = rows_for(tab_, group_);
    RealisticTuning t = ctl.settings();
    // the list scrolls (the wheel over it, away from a slider's track; the bar on the right shows where)
    const std::string list_key = tab_ == kTunablesTab ? "g" + std::to_string(group_) : "t" + std::to_string(tab_);
    float& scroll = scroll_[list_key];
    const float content = static_cast<float>(rows.size()) * kRow + 8.f;
    const float max_scroll = std::max(0.f, content - body_.h);
    bool wheel_used = false; // a slider took the wheel this frame
    canvas_.push_clip(body_);
    float y = body_.y + 4.f - scroll;
    int lane = 0;
    for (std::size_t i = 0; i < rows.size(); ++i, y += kRow) {
        const auto& row = rows[i];
        const rui::Rect r{body_.x + 8.f, y, body_.w - 20.f, kRow - 2.f};
        if (row.section) { // a title: his sub-group's name
            canvas_.text_fit(row.label, r.x + 4.f, r.y + kRow - 20.f, kSmall, r.w - 8.f, kAccent);
            canvas_.rect({r.x + 4.f, r.y + kRow - 4.f, r.w - 8.f, 1.f}, kEdge);
            lane = 0;
            continue;
        }
        const bool visible = r.bottom() > body_.y && r.y < body_.bottom();
        if (visible) remember("row:" + std::to_string(i), r);
        const bool hot = visible && r.contains(in_.pointer) && body_.contains(in_.pointer) && drag_row_ < 0;
        if (hot || drag_row_ == static_cast<int>(i)) hint_ = row.hint;
        canvas_.rect(r, lane++ % 2 ? kLane : rui::with_alpha(kLane, .55f));
        if (hot) canvas_.rect(r, rui::with_alpha(kButtonHot, .5f));
        const float label_w = row.tune >= 0 ? 222.f : 158.f; // his names are long: a wider label, a shorter track
        canvas_.text_fit(row.label, r.x + 8.f, r.y + (r.h - 14.f) * .5f, row.tune >= 0 ? 13.f : 14.f, label_w, kText);
        if (is_switch(row)) { // a switch: the row toggles it
            const bool v = switch_of(t, row);
            const bool stock = row.tune >= 0 ? v == (stock_of(row) != 0.f) : v == (RealisticTuning{}.*row.flag);
            const rui::Rect pill{r.right() - 62.f, r.y + 4.f, 54.f, r.h - 8.f};
            if (visible) remember("track:" + std::to_string(i), pill);
            canvas_.rect(pill, v ? kAccent : kButton);
            if (!stock) canvas_.frame(pill, kText);
            canvas_.text(v ? "On" : "Off", pill.x + pill.w * .5f, pill.y + (pill.h - kSmall) * .5f, kSmall, v ? kAccentText : kTextDim, rui::Align::centre);
            if (hot && in_.left_pressed) {
                set_switch(t, row, !v);
                ctl.set(t, true);
            }
            continue;
        }
        // a slider: Skate 3's own value (100 %, or the game's number) marked on the track
        float value = value_of(t, row);
        const float stock_value = stock_of(row);
        const float track_x = label_w + 12.f;
        const rui::Rect track{r.x + track_x, r.y + r.h * .5f - 2.f, r.w - track_x - 62.f, 4.f};
        const rui::Rect grab{track.x - 6.f, r.y, track.w + 12.f, r.h};
        if (visible) remember("track:" + std::to_string(i), track);
        const auto x_of = [&](float v) { return track.x + (std::clamp(v, row.min, row.max) - row.min) / std::max(row.max - row.min, 1e-6f) * track.w; };
        const bool stock = std::bit_cast<std::uint32_t>(value) == std::bit_cast<std::uint32_t>(stock_value);
        canvas_.rect(track, kButton);
        canvas_.rect({track.x, track.y, std::max(0.f, x_of(value) - track.x), track.h}, stock ? kTextFaint : kAccent);
        if (stock_value >= row.min && stock_value <= row.max) canvas_.rect({x_of(stock_value) - .5f, track.y - 5.f, 1.5f, track.h + 10.f}, kTextDim);
        const bool dragging = drag_row_ == static_cast<int>(i);
        const rui::Rect knob{x_of(value) - 4.f, r.y + r.h * .5f - 8.f, 8.f, 16.f};
        canvas_.rect(knob, dragging ? kAccent : hot ? kText : kTextDim);
        canvas_.text(shown(row, value), r.right() - 8.f, r.y + (r.h - 14.f) * .5f, 14.f, stock ? kTextDim : kAccent, rui::Align::right);
        // the mouse: press / drag on the track, the wheel over the track a step, right click or a double click back to the game's value
        bool changed = false, save = false;
        if (hot && in_.left_pressed && grab.contains(in_.pointer) && !in_.double_click) {
            drag_row_ = static_cast<int>(i);
            drag_changed_ = false;
        }
        if (drag_row_ == static_cast<int>(i) && in_.left && in_.pointer) {
            const float v = snapped(row.min + (in_.x() - track.x) / std::max(track.w, 1.f) * (row.max - row.min), row);
            if (v != value) { value = v; changed = true; drag_changed_ = true; }
        }
        if (hot && (in_.right_pressed || in_.double_click) && !stock) { value = stock_value; changed = save = true; }
        if (hot && in_.wheel != 0.f && grab.contains(in_.pointer)) {
            wheel_used = true;
            const float steps = std::fabs(in_.wheel) < 1.f ? (in_.wheel > 0.f ? 1.f : -1.f) : std::round(in_.wheel);
            const float v = snapped(value + steps * row.step, row);
            if (v != value) { value = v; changed = save = true; }
        }
        if (changed) {
            set_value(t, row, value);
            ctl.set(t, save);
        }
    }
    canvas_.pop_clip();
    if (!wheel_used && body_.contains(in_.pointer) && in_.wheel != 0.f) scroll -= in_.wheel * kRow * 2.f;
    scroll = std::clamp(scroll, 0.f, max_scroll);
    if (max_scroll > 0.f) { // the scroll bar
        const rui::Rect bar{body_.right() - 9.f, body_.y + 2.f, 4.f, body_.h - 4.f};
        canvas_.rect(bar, kPanelDark);
        const float h = std::max(20.f, bar.h * body_.h / content);
        canvas_.rect({bar.x, bar.y + (bar.h - h) * scroll / max_scroll, bar.w, h}, kTextFaint);
    }
}

void RealisticScreen::draw_off() {
    const rui::Rect r{body_.x + 16.f, body_.y + 30.f, body_.w - 32.f, 200.f};
    canvas_.text("The Realistic Mod is switched off.", r.x, r.y, kText1, kText);
    canvas_.text("Skate 3 plays with its own physics.", r.x, r.y + 24.f, kSmall, kTextDim);
    const rui::Rect b{r.x, r.y + 60.f, 160.f, 30.f};
    remember("switch_on", b);
    if (button("switch_on", b, "Switch On") && links.set_mod_on) {
        links.set_mod_on(true);
        message("Realistic Mod on");
    }
}

void RealisticScreen::draw_presets(modding::RealisticControl& ctl) {
    rui::Rect r = presets_.inset(10.f, 0.f);
    canvas_.rect({presets_.x + 10.f, presets_.y, presets_.w - 20.f, 1.f}, kEdge);
    r.take_top(8.f);
    const rui::Rect title = r.take_top(22.f);
    canvas_.text("Presets", title.x, title.y + 2.f, kText1, kText);
    const rui::Rect folder{title.right() - 70.f, title.y, 70.f, 20.f};
    remember("folder", folder);
    if (button("folder", folder, "Folder") && links.open_folder) links.open_folder(ctl.presets_folder);
    if (folder.contains(in_.pointer)) hint_ = "The presets folder: share a preset by sending its .txt file.";
    r.take_top(6.f);
    // the list: the built-in two, then the saved files; the one the settings match is marked
    const RealisticTuning now = ctl.settings();
    const std::string selected_name = selected_ >= 0 && selected_ < static_cast<int>(items_.size()) ? items_[static_cast<std::size_t>(selected_)].name : std::string();
    const bool selected_built_in = selected_ >= 0 && selected_ < static_cast<int>(items_.size()) && items_[static_cast<std::size_t>(selected_)].built_in;
    items_.clear();
    for (const auto& p : modding::realistic_presets()) items_.push_back({p.name, true, p.tuning == now});
    for (const auto& p : ctl.saved_presets()) items_.push_back({p.name, false, p.tuning == now});
    selected_ = -1;
    for (std::size_t i = 0; i < items_.size(); ++i)
        if (!selected_name.empty() && lower(items_[i].name) == lower(selected_name) && items_[i].built_in == selected_built_in) selected_ = static_cast<int>(i);
    const rui::Rect list = r.take_top(kPresetRow * kPresetRowsShown);
    canvas_.rect(list, kPanelDark);
    const float max_scroll = std::max(0.f, static_cast<float>(items_.size()) * kPresetRow - list.h);
    if (list.contains(in_.pointer) && in_.wheel != 0.f) preset_scroll_ -= in_.wheel * kPresetRow;
    preset_scroll_ = std::clamp(preset_scroll_, 0.f, max_scroll);
    canvas_.push_clip(list);
    for (std::size_t i = 0; i < items_.size(); ++i) {
        const auto& item = items_[i];
        const rui::Rect row{list.x, list.y + static_cast<float>(i) * kPresetRow - preset_scroll_, list.w, kPresetRow};
        if (row.bottom() < list.y || row.y > list.bottom()) continue;
        remember("preset:" + std::to_string(i), row);
        const bool hot = row.contains(in_.pointer) && list.contains(in_.pointer);
        const bool sel = selected_ == static_cast<int>(i);
        if (sel) {
            canvas_.rect(row, kButtonHot);
            canvas_.rect({row.x, row.y, 3.f, row.h}, kAccent);
        } else if (hot) canvas_.rect(row, rui::with_alpha(kButtonHot, .5f));
        canvas_.text_fit(item.name, row.x + 10.f, row.y + (row.h - 14.f) * .5f, 14.f, row.w - 120.f, kText);
        const char* tag = item.current ? "current" : item.built_in ? "built in" : "saved";
        canvas_.text(tag, row.right() - 10.f, row.y + (row.h - kTiny) * .5f, kTiny, item.current ? kAccent : kTextFaint, rui::Align::right);
        if (hot && in_.left_pressed) {
            selected_ = static_cast<int>(i);
            confirm_ = Confirm::none;
            if (in_.double_click) do_load(ctl);
        }
        if (hot) hint_ = item.built_in ? "Built into the game. Double click or Load to use it." : "A preset file. Double click or Load to use it.";
    }
    canvas_.pop_clip();
    r.take_top(8.f);
    // the name box
    const rui::Rect box = r.take_top(26.f);
    remember("name", box);
    if (in_.left_pressed && in_.pointer) {
        if (box.contains(in_.pointer)) {
            if (!naming_) { naming_ = true; name_.max_length = 24; name_.valid_characters.clear(); }
        } else if (naming_) naming_ = false;
    }
    canvas_.rect(box, kPanelDark);
    canvas_.frame(box, naming_ ? kAccent : kEdge);
    if (naming_) canvas_.text_fit(name_.display(), box.x + 8.f, box.y + (box.h - 14.f) * .5f, 14.f, box.w - 16.f, kText);
    else if (!name_.text().empty()) canvas_.text_fit(name_.text(), box.x + 8.f, box.y + (box.h - 14.f) * .5f, 14.f, box.w - 16.f, kText);
    else canvas_.text("Name to save as (or pick a saved preset)", box.x + 8.f, box.y + (box.h - kSmall) * .5f, kSmall, kTextFaint);
    if (box.contains(in_.pointer)) hint_ = "Type a name, then Save (Enter). Letters, digits and spaces.";
    r.take_top(8.f);
    // Load / Save / Delete
    const rui::Rect buttons = r.take_top(28.f);
    const float bw = (buttons.w - 12.f) / 3.f;
    const rui::Rect load{buttons.x, buttons.y, bw, buttons.h}, save{buttons.x + bw + 6.f, buttons.y, bw, buttons.h},
        del{buttons.x + 2.f * (bw + 6.f), buttons.y, bw, buttons.h};
    remember("load", load);
    remember("save", save);
    remember("delete", del);
    const bool have = selected_ >= 0;
    const bool saved_pick = have && !items_[static_cast<std::size_t>(selected_)].built_in;
    if (button("load", load, "Load", false, have)) do_load(ctl);
    if (button("save", save, confirm_ == Confirm::replace && clock_ < confirm_until_ ? "Replace" : "Save")) do_save(ctl);
    if (button("delete", del, confirm_ == Confirm::remove && clock_ < confirm_until_ ? "Really delete" : "Delete", false, saved_pick)) do_delete(ctl);
    if (load.contains(in_.pointer)) hint_ = "Use the picked preset's settings.";
    if (save.contains(in_.pointer)) hint_ = "Save these settings under the name typed, or over the saved preset picked.";
    if (del.contains(in_.pointer)) hint_ = "Delete the picked saved preset's file.";
}

void RealisticScreen::draw_footer() {
    const auto& f = footer_;
    canvas_.rect({f.x + 10.f, f.y, f.w - 20.f, 1.f}, kEdge);
    const bool show_message = !message_.empty() && clock_ < message_until_;
    const std::string line = show_message ? message_ : hint_;
    canvas_.text_fit(line, f.x + 12.f, f.y + 8.f, kSmall, f.w - 24.f, show_message ? (message_warn_ ? kWarning : kGood) : kTextDim);
    canvas_.text_fit("F12 or Esc closes    right click: Skate 3's value    wheel: a step", f.x + 12.f, f.y + 27.f, kTiny, f.w - 24.f, kTextFaint);
}

// ------------------------------------------------------------------ presets
void RealisticScreen::do_save(modding::RealisticControl& ctl) {
    if (!ctl.save_preset) return;
    std::string name = trimmed(name_.text());
    if (name.empty()) {
        if (selected_ >= 0 && !items_[static_cast<std::size_t>(selected_)].built_in) name = items_[static_cast<std::size_t>(selected_)].name;
        else {
            message("Type a name for the preset, then Save");
            message_warn_ = true;
            naming_ = true;
            name_.max_length = 24;
            return;
        }
    }
    const bool replace = confirm_ == Confirm::replace && clock_ < confirm_until_ && lower(confirm_name_) == lower(name);
    const auto why = ctl.save_preset(name, replace);
    if (why == "exists") {
        confirm_ = Confirm::replace;
        confirm_name_ = name;
        confirm_until_ = clock_ + 4.0;
        message("\"" + name + "\" is saved already: Replace to write over it", 4.0);
        message_warn_ = true;
        return;
    }
    confirm_ = Confirm::none;
    if (!why.empty()) {
        message(why);
        message_warn_ = true;
        return;
    }
    message("Saved \"" + name + "\"");
    name_.set("");
    naming_ = false;
    // pick the saved preset (the list is read again next frame)
    items_.push_back({name, false, true});
    selected_ = static_cast<int>(items_.size()) - 1;
}

void RealisticScreen::do_load(modding::RealisticControl& ctl) {
    if (selected_ < 0 || !ctl.load_preset) return;
    const auto& item = items_[static_cast<std::size_t>(selected_)];
    const auto why = ctl.load_preset(item.name);
    confirm_ = Confirm::none;
    if (!why.empty()) { message(why); message_warn_ = true; return; }
    message("Loaded \"" + item.name + "\"");
}

void RealisticScreen::do_delete(modding::RealisticControl& ctl) {
    if (selected_ < 0 || items_[static_cast<std::size_t>(selected_)].built_in || !ctl.delete_preset) return;
    const auto name = items_[static_cast<std::size_t>(selected_)].name;
    if (!(confirm_ == Confirm::remove && clock_ < confirm_until_ && confirm_name_ == name)) {
        confirm_ = Confirm::remove;
        confirm_name_ = name;
        confirm_until_ = clock_ + 4.0;
        message("Delete \"" + name + "\"? Click again to delete its file", 4.0);
        message_warn_ = true;
        return;
    }
    confirm_ = Confirm::none;
    const auto why = ctl.delete_preset(name);
    if (!why.empty()) { message(why); message_warn_ = true; return; }
    message("Deleted \"" + name + "\"");
    selected_ = -1;
}

// ------------------------------------------------------------------ the test script
void RealisticScreen::set_script(std::string script) {
    script_.clear();
    std::istringstream in(script);
    for (std::string item; std::getline(in, item, ';');) {
        const auto colon = item.find(':');
        if (colon == std::string::npos) continue;
        try { script_.push_back({std::stoull(item.substr(0, colon)), item.substr(colon + 1)}); } catch (const std::exception&) {}
    }
}

void RealisticScreen::apply_script(rui::Input& in) {
    const auto f = ++script_frame_;
    const auto click_at = [&](float x, float y, bool right, bool dbl) {
        script_pointer_ = std::array<float, 2>{x, y};
        if (right) { in.right = in.right_pressed = true; }
        else { in.left = in.left_pressed = true; in.double_click = dbl; script_release_ = f + 1; }
    };
    for (const auto& e : script_) {
        if (e.frame != f) continue;
        std::cout << "REALISTIC_WINDOW_INPUT " << f << ' ' << e.command << '\n';
        const auto eq = e.command.find('=');
        const std::string what = e.command.substr(0, eq), arg = eq == std::string::npos ? std::string() : e.command.substr(eq + 1);
        const auto v = numbers(arg);
        if (what == "open") open();
        else if (what == "close") close();
        else if (what == "tab" && !v.empty()) tab_ = std::clamp(static_cast<int>(v[0]), 0, static_cast<int>(kTabNames.size()) - 1);
        else if (what == "group" && !v.empty()) { tab_ = kTunablesTab; group_ = std::clamp(static_cast<int>(v[0]), 0, static_cast<int>(tunable_groups().size()) - 1); }
        else if (what == "scroll" && !v.empty()) in.wheel -= v[0]; // + = down the list (the wheel's opposite)
        else if ((what == "click" || what == "rclick" || what == "dclick") && v.size() >= 2) click_at(v[0], v[1], what == "rclick", what == "dclick");
        else if (what == "tap") { // the centre of a named place (test_rect, the frame before)
            const auto r = test_rect(arg);
            if (r.w > 0.f) click_at(r.x + r.w * .5f, r.y + r.h * .5f, false, false);
            else std::cout << "REALISTIC_WINDOW_INPUT no place " << arg << '\n';
        } else if (what == "drag" && v.size() >= 5) script_drags_.push_back({v[0], v[1], v[2], v[3], f, f + static_cast<std::uint64_t>(std::max(1.f, v[4]))});
        else if (what == "move" && v.size() >= 2) script_pointer_ = std::array<float, 2>{v[0], v[1]};
        else if (what == "wheel" && !v.empty()) in.wheel += v[0];
        else if (what == "type") { for (const char c : arg) keys_.push_back({assets::TextKey::Kind::character, c}); }
        else if (what == "key") {
            int vk = 0;
            std::string k = arg;
            if (k.starts_with("CTRL+")) { in.ctrl = true; in.down[VK_CONTROL] = true; k = k.substr(5); }
            if (k == "ESC") vk = VK_ESCAPE;
            else if (k == "RETURN") vk = VK_RETURN;
            else if (k.size() == 1) vk = std::toupper(static_cast<unsigned char>(k[0]));
            if (vk > 0 && vk < 256) in.down[static_cast<std::size_t>(vk)] = in.pressed[static_cast<std::size_t>(vk)] = true;
        }
    }
    for (auto it = script_drags_.begin(); it != script_drags_.end();) {
        auto& d = *it;
        const float u = std::min(1.f, static_cast<float>(f - d.from) / static_cast<float>(std::max<std::uint64_t>(d.to - d.from, 1)));
        script_pointer_ = std::array<float, 2>{d.x0 + (d.x1 - d.x0) * u, d.y0 + (d.y1 - d.y0) * u};
        in.left = f < d.to;
        in.left_pressed = f == d.from;
        in.left_released = f == d.to;
        if (f >= d.to) { it = script_drags_.erase(it); continue; }
        ++it;
    }
    if (script_release_ == f) { in.left = false; in.left_released = true; }
    if (script_pointer_) in.pointer = script_pointer_;
}

std::string RealisticScreen::trace_line() const {
    std::ostringstream o;
    o << "REALISTIC_WINDOW_STATE open=" << open_ << " tab=" << kTabNames[static_cast<std::size_t>(tab_)]
      << (tab_ == kTunablesTab ? "/" + tunable_groups()[static_cast<std::size_t>(group_)].first : std::string()) << " selected=" << selected_
      << (selected_ >= 0 && selected_ < static_cast<int>(items_.size()) ? " (" + items_[static_cast<std::size_t>(selected_)].name + ")" : std::string())
      << " naming=" << naming_ << " name='" << name_.text() << "' drag=" << drag_row_;
    return o.str();
}

} // namespace skate3::viewer::host
