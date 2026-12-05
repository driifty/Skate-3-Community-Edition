// SPDX-License-Identifier: GPL-3.0-only
// ==== Realistic Mod ==== realistic_screen.hpp driven with a pretend mouse and keyboard over a pretend running mod: the sliders (a drag
// saved when let go, the wheel, right click back to 100 %), a switch, the tabs, the presets (Load, Save with a typed name, Replace, Delete),
// the mod switched off and on from the window, Esc.
#include "realistic_screen.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

using namespace skate3;
using viewer::host::RealisticScreen;
namespace rui = viewer::host::rui;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

struct FakeMod {
    RealisticTuning t = modding::realistic_presets().front().tuning;
    std::vector<modding::RealisticPresetFile> saved;
    int writes = 0;        // set(..., save = true)
    int sets = 0;          // set(...)
    bool last_replace = false;
    void install() {
        auto& c = modding::realistic_control();
        c.settings = [this] { return t; };
        c.set = [this](const RealisticTuning& v, bool save) { t = v; t.on = true; ++sets; if (save) ++writes; };
        c.saved_presets = [this] { return saved; };
        c.save_preset = [this](const std::string& name, bool replace) -> std::string {
            last_replace = replace;
            for (auto& p : saved)
                if (p.name == name) {
                    if (!replace) return "exists";
                    p.tuning = t;
                    return "";
                }
            saved.push_back({name, t});
            return "";
        };
        c.load_preset = [this](const std::string& name) -> std::string {
            for (const auto& p : modding::realistic_presets()) if (name == p.name) { t = p.tuning; return ""; }
            for (const auto& p : saved) if (name == p.name) { t = p.tuning; return ""; }
            return "no such preset";
        };
        c.delete_preset = [this](const std::string& name) -> std::string {
            for (auto it = saved.begin(); it != saved.end(); ++it) if (it->name == name) { saved.erase(it); return ""; }
            return "no such preset";
        };
        c.presets_folder = "presets";
    }
};

struct Driver {
    RealisticScreen& s;
    void frame(rui::Input in = {}) { s.frame(in, 1.0 / 60.0); }
    rui::Input at(const rui::Rect& r, float fx = .5f) const {
        rui::Input in;
        in.pointer = std::array<float, 2>{r.x + r.w * fx, r.y + r.h * .5f};
        return in;
    }
    // a left click: pressed this frame, let go the next (buttons act when let go, rows when pressed)
    void click(std::string_view place, float fx = .5f) {
        const auto r = s.test_rect(place);
        if (r.w <= 0.f) std::printf("     (no place %.*s)\n", static_cast<int>(place.size()), place.data());
        auto in = at(r, fx);
        in.left = in.left_pressed = true;
        frame(in);
        in.left = in.left_pressed = false;
        in.left_released = true;
        frame(in);
        frame(at(r, fx)); // a still frame between clicks (no double click)
        for (int k = 0; k < 25; ++k) frame();
    }
    void key(int vk, bool ctrl = false) {
        rui::Input in;
        in.pressed[static_cast<std::size_t>(vk)] = in.down[static_cast<std::size_t>(vk)] = true;
        in.ctrl = ctrl;
        frame(in);
        frame();
    }
    void type(const std::string& text) {
        std::vector<assets::TextKey> keys;
        for (const char c : text) keys.push_back({assets::TextKey::Kind::character, c, false});
        s.text_keys(std::move(keys), {});
        frame();
    }
};
} // namespace

int main() {
    FakeMod mod;
    mod.install();
    RealisticScreen s;
    bool mod_on = true;
    s.links.mod_on = [&] { return mod_on; };
    s.links.set_mod_on = [&](bool on) { mod_on = on; if (on) mod.install(); else modding::realistic_control() = {}; };
    Driver d{s};

    d.frame();
    check(!s.is_open() && s.test_rect("close").w == 0.f, "closed: nothing drawn");
    s.open();
    d.frame();
    check(s.test_rect("close").w > 0.f && s.test_rect("tab:4").w > 0.f && s.test_rect("row:10").w > 0.f && s.test_rect("row:11").w == 0.f,
          "open: the close box, five tabs, Physics' eleven rows");

    // Gravity's slider: pressed halfway along the track (0.5 .. 2.0: 125 %), asked at once, saved when let go
    {
        const auto track = s.test_rect("track:0");
        auto in = d.at(track, .5f);
        in.left = in.left_pressed = true;
        d.frame(in);
        check(std::fabs(mod.t.gravity - 1.25f) < 1e-5f && mod.writes == 0, "a press on Gravity's track: 125 % at once, not saved yet");
        in.left_pressed = false;
        in.pointer = std::array<float, 2>{track.x + track.w * .7f, track.y};
        d.frame(in);
        check(std::fabs(mod.t.gravity - 1.55f) < 1e-5f && mod.writes == 0, "dragged to 70 % of the track: 155 %");
        in.left = false;
        in.left_released = true;
        d.frame(in);
        check(mod.writes == 1, "let go: saved once");
        for (int k = 0; k < 30; ++k) d.frame();
    }
    { // right click: back to Skate 3's value
        auto in = d.at(s.test_rect("row:0"));
        in.right = in.right_pressed = true;
        d.frame(in);
        check(mod.t.gravity == 1.f && mod.writes == 2, "right click on Gravity: 100 % (Skate 3's), saved");
        d.frame();
    }
    { // the wheel: a step
        auto in = d.at(s.test_rect("row:1"));
        in.wheel = 1.f;
        d.frame(in);
        check(std::fabs(mod.t.pop - .8f) < 1e-5f, "the wheel over Pop Height: 75 % -> 80 %");
        in.wheel = -2.f;
        d.frame(in);
        check(std::fabs(mod.t.pop - .7f) < 1e-5f, "two notches back: 70 %");
    }
    // Assists: a switch row toggles
    d.click("tab:3");
    check(s.test_rect("row:3").w > 0.f && s.test_rect("row:4").w == 0.f, "Assists: four rows");
    const bool revert = mod.t.auto_revert;
    d.click("row:0");
    check(mod.t.auto_revert == !revert, "a click on Auto Revert switches it");

    // presets: Krinsher Realistic loaded (his values), then Skate 3 Default
    d.click("preset:2");
    d.click("load");
    check(mod.t == modding::realistic_presets()[2].tuning && mod.t.tune(skate3::Tune::gravity) == -12.5f,
          "Krinsher Realistic picked and loaded: his values (Gravity -12.5)");
    const std::string first_saved = "preset:" + std::to_string(modding::realistic_presets().size()); // after the built-in ones
    d.click("preset:1");
    d.click("load");
    check(mod.t == modding::realistic_presets()[1].tuning, "Skate 3 Default picked and loaded: every value stock");
    // Save with a typed name (Enter)
    d.click("name");
    d.type("My Setup");
    d.key(VK_RETURN);
    check(mod.saved.size() == 1 && mod.saved[0].name == "My Setup" && !mod.last_replace, "a name typed, Enter: saved as My Setup");
    // the same name again: Save asks, a second Save replaces
    mod.t.gravity = 1.5f;
    d.click("name");
    d.type("My Setup");
    d.click("save");
    check(mod.saved.size() == 1 && mod.saved[0].tuning.gravity == 1.f, "Save over a saved name: asked first, nothing written");
    d.click("save");
    check(mod.saved.size() == 1 && mod.saved[0].tuning.gravity == 1.5f && mod.last_replace, "Save again: replaced");
    // Save with the box empty and a saved preset picked: over it (asked first)
    d.click(first_saved);
    mod.t.gravity = 1.75f;
    d.click("save");
    d.click("save");
    check(mod.saved.size() == 1 && mod.saved[0].tuning.gravity == 1.75f, "the saved preset picked, Save twice: written over it");
    // Load the saved one after a change
    mod.t = modding::realistic_presets()[1].tuning;
    d.click(first_saved);
    d.click("load");
    check(mod.t.gravity == 1.75f, "Load: the saved preset's settings");
    // Delete: asked, then deleted
    d.click("delete");
    check(mod.saved.size() == 1, "Delete once: asked first");
    d.click("delete");
    check(mod.saved.empty(), "Delete again: the preset is gone");

    // the mod switched off from the window and on again
    d.click("power");
    check(!mod_on && s.test_rect("switch_on").w > 0.f && s.test_rect("save").w == 0.f, "Off: the window says so and offers Switch On");
    d.click("switch_on");
    check(mod_on && s.test_rect("save").w > 0.f, "Switch On: the mod's settings again");

    // Esc closes; F12 is the game's
    d.key(VK_ESCAPE);
    check(!s.is_open(), "Esc closes the window");
    s.open();
    d.frame();
    d.click("close");
    check(!s.is_open(), "the close box closes it");

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? 1 : 0;
}
