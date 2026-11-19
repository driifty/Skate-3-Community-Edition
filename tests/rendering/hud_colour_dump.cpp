// HOST mod tool: lists the retail colour of every drawn shape / text pass of the trick HUD and Game Settings, with the
// clip path and font, so the HUD colour picker can target them. Run from the drop-in sandbox; no window.
#include "../../viewer/examples/pause_menu_host.hpp"
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/apt_renderer.hpp"
#include "skate3/assets/trick_display.hpp"
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <map>
using namespace skate3;
static std::string path_of(const assets::AptInstance* at) {
    std::string p;
    for (; at; at = at->parent()) p = (at->name().empty() ? std::string("?") : at->name()) + (p.empty() ? "" : "." + p);
    return p;
}
static std::string narrow(const std::u16string& s) { std::string o; for (auto c : s) o += c < 128 ? static_cast<char>(c) : '?'; return o.substr(0, 24); }
int main() {
    assets::set_apt_hud_palette({});
    viewer::host::PauseMenuOptions o;
    o.crossbar_mode = "FreePlay";
    // the game files from SETUP.cmd\'s "skate 3 files" (your ISO + TU3): db.big and the crossbar image mapped from default.xex + TU3
    o.game_big_dir = assets::find_cas_game_file("big/db.big").parent_path();
    o.mute_audio = true;
    auto host = viewer::host::PauseMenuHost::load(o);
    if (!host) { std::cerr << "no front end\n"; return 1; }
    std::map<std::string, int> seen;
    assets::set_apt_draw_trace([&](const assets::AptDrawTraceItem& d) {
        char colour[32];
        std::snprintf(colour, sizeof colour, "%02X%02X%02X a%.2f", int(d.rgba[0] * 255 + .5f), int(d.rgba[1] * 255 + .5f), int(d.rgba[2] * 255 + .5f), d.rgba[3]);
        std::string key = std::string(d.text ? "TEXT  " : "SHAPE ") + colour + (d.glow ? " glow " : "      ") +
                          (d.text ? "[" + d.font + "] '" + narrow(d.instance->text()) + "' " : (d.texture == 0xffffffffu ? "(solid) " : "(bitmap) ")) + path_of(d.instance);
        ++seen[key];
    });
    auto dump = [&](const char* title, auto&& render) {
        seen.clear();
        std::vector<render::UiVertex> v; std::vector<render::UiBatch> b;
        render(v, b);
        std::cout << "==== " << title << " (" << v.size() << " vertices)\n";
        for (const auto& [k, n] : seen) std::cout << k << (n > 1 ? "  x" + std::to_string(n) : "") << '\n';
    };
    if (auto* hud = host->trick_display_screen()) {
        assets::TrickDisplayInput in;
        in.available = true; in.sequence_score = 37; in.line_score = 1133; in.multiplier = 3.f; in.line_time = 1.f; in.line_capacity = 2.f;
        in.localized_trick_name = "360 Pop Shuvit";
        hud->publish(in, {.new_trick = true});
        for (int i = 0; i < 40; ++i) hud->update(1. / 60.);
        in.localized_trick_name = "Dark Late Heelflip";
        hud->publish(in, {.new_trick = true});
        for (int i = 0; i < 40; ++i) hud->update(1. / 60.);
        for (int i = 0; i < 180; ++i) { // a running line: timer, line points and the multiplier ring
            in.sequence_timer = 8; in.line_time = 1.f + i / 60.f; in.line_capacity = 6.f; in.line_score = 1133 + i; in.multiplier = 3.f; in.clean = true;
            hud->publish(in);
            hud->update(1. / 60.);
        }
        dump("trick HUD", [&](auto& v, auto& b) { hud->render(v, b); });
    }
    auto* options = host->options_screen();
    options->free_play = true;
    host->open_screen("GameSettings");
    auto tick = [&](int n) { for (int i = 0; i < n; ++i) host->update_for_test(1. / 60.); };
    tick(120);
    dump("Game Settings", [&](auto& v, auto& b) { options->render(v, b); });
    host->input(assets::FeInput::down); tick(20); host->input(assets::FeInput::down); tick(20); host->input(assets::FeInput::select); tick(90);
    dump("Video Settings", [&](auto& v, auto& b) { options->render(v, b); });
    assets::set_apt_draw_trace({});
    return 0;
}
