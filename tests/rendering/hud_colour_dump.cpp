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
#include <set>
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
    std::set<std::uint32_t> switch_slots; // textures the stance word's art draws with (written as PNG when SKATE3_DUMP_UI_TEXTURES is set)
    assets::set_apt_draw_trace([&](const assets::AptDrawTraceItem& d) {
        if (!d.text && d.texture != 0xffffffffu && (path_of(d.instance).find("mcSwitch") != std::string::npos || path_of(d.instance).find("mArrowleft") != std::string::npos)) switch_slots.insert(d.texture);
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
        // the stance word (root.mcSwitch.mcTextSwitch): UpdateStance reads Tricks.GetCurrentTrickStance() = [A, B, -, C]
        for (int mask = 0; mask < 8; ++mask) { // every (A, B, C): the frame mcTextSwitch jumps to (0 switch, 9 fakie, 20 empty)
            in.stance = {bool(mask & 1), bool(mask & 2), false, bool(mask & 4)};
            hud->publish(in);
            auto* t = hud->player()->root().find("mcSwitch.mcTextSwitch");
            std::cout << "STANCE A=" << (mask & 1) << " B=" << ((mask >> 1) & 1) << " C=" << ((mask >> 2) & 1) << " -> frame " << t->current_frame()
                      << " vis " << t->parent()->visible() << '\n';
            for (int i = 0; i < 40; ++i) hud->update(1. / 60.);
        }
        const std::pair<const char*, std::array<bool, 4>> stances[] = {{"trick HUD, switch", {true, false, false, false}},
                                                                        {"trick HUD, fakie", {false, true, false, false}}};
        for (const auto& [title, stance] : stances) {
            in.stance = stance;
            hud->publish(in, {.new_trick = true});
            for (int i = 0; i < 60; ++i) {
                if (auto* t = hud->player()->root().find("mcSwitch.mcTextSwitch"); t && i < 12)
                    std::cout << title << " tick " << i << " frame " << t->current_frame() << " playing " << t->playing() << " vis " << t->parent()->visible() << '\n';
                hud->update(1. / 60.);
            }
            switch_slots.clear();
            dump(title, [&](auto& v, auto& b) { hud->render(v, b); });
            const std::string dir = [] { char* e = nullptr; std::size_t n = 0; std::string out; if (_dupenv_s(&e, &n, "SKATE3_DUMP_UI_TEXTURES") == 0 && e) out = e; std::free(e); return out; }();
            if (!dir.empty())
                for (const auto slot : switch_slots) {
                    const auto* tex = host->ui_texture(slot);
                    std::cout << "STANCE_TEXTURE slot " << slot << (tex ? "" : " (none)") << '\n';
                    if (!tex || !tex->width || !tex->height) continue;
                    std::filesystem::create_directories(dir);
                    const auto file = std::filesystem::path(dir) / (std::string(title[11] == 's' ? "switch" : "fakie") + "_" + std::to_string(slot) + ".png");
                    std::cout << "STANCE_TEXTURE " << tex->width << 'x' << tex->height << (assets::write_png_file(file, *tex) ? " written" : " not written") << '\n';
                }
            // the clip's own state: visible, frame, children (to see why it draws or not)
            std::function<void(const assets::AptInstance&, int)> walk = [&](const assets::AptInstance& at, int depth) {
                const auto* ch = at.character();
                std::cout << std::string(depth * 2, ' ') << (at.name().empty() ? "?" : at.name()) << " id=" << at.character_id()
                          << " vis=" << at.visible() << " frame=" << at.current_frame() << '/' << at.frame_count()
                          << " alpha=" << at.alpha() << " kind=" << (ch ? static_cast<int>(ch->kind) : -1) << '\n';
                at.for_each_child([&](const assets::AptInstance& c) { walk(c, depth + 1); });
            };
            if (auto* sw = hud->player()->root().child("mcSwitch")) walk(*sw, 1);
            else std::cout << "  (no mcSwitch)\n";
        }
    }
    auto* options = host->options_screen();
    options->free_play = true;
    host->open_screen("GameSettings");
    auto tick = [&](int n) { for (int i = 0; i < n; ++i) host->update_for_test(1. / 60.); };
    tick(120);
    dump("Game Settings", [&](auto& v, auto& b) { options->render(v, b); });
    host->input(assets::FeInput::down); tick(20); host->input(assets::FeInput::down); tick(20); host->input(assets::FeInput::select); tick(90);
    switch_slots.clear();
    dump("Video Settings", [&](auto& v, auto& b) { options->render(v, b); });
    {
        char* e = nullptr; std::size_t n = 0; std::string dir;
        if (_dupenv_s(&e, &n, "SKATE3_DUMP_UI_TEXTURES") == 0 && e) dir = e;
        std::free(e);
        if (!dir.empty())
            for (const auto slot : switch_slots)
                if (const auto* tex = host->ui_texture(slot); tex && tex->width && tex->height) {
                    std::filesystem::create_directories(dir);
                    std::cout << "ARROW_TEXTURE " << slot << ' ' << tex->width << 'x' << tex->height
                              << (assets::write_png_file(std::filesystem::path(dir) / ("arrow_" + std::to_string(slot) + ".png"), *tex) ? " written" : " not written") << '\n';
                }
    }
    assets::set_apt_draw_trace({});
    return 0;
}
