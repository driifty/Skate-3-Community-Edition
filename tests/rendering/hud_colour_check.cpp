// HOST check: the APT recolour behind the HUD Colours mod (game.hud.set_colours); its menu rows are skate3_mods_check.
// Run with SETUP.cmd's "skate 3 files" set up (SKATE3_FILES or a parent folder); needs no window or GPU.
#include "../../viewer/examples/pause_menu_host.hpp"
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/apt_renderer.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <filesystem>
#include <iostream>
#include <stdexcept>
using namespace skate3;
static void check(bool value, const std::string& message) { if (!value) throw std::runtime_error(message); std::cout << "ok  " << message << '\n'; }
static void texts(const assets::AptInstance& at, std::vector<std::u16string>& out) {
    if (!at.visible()) return;
    if (at.is_text() && !at.text().empty()) out.push_back(at.text());
    at.for_each_child([&](const assets::AptInstance& c) { texts(c, out); });
}
static std::string narrow(const std::u16string& s) { std::string o; for (auto c : s) o += c < 128 ? static_cast<char>(c) : '?'; return o; }
int main() {
    try {
        assets::set_apt_hud_palette({});
        viewer::host::PauseMenuOptions o;
        o.crossbar_mode = "FreePlay";
        // the game files from SETUP.cmd\'s "skate 3 files" (your ISO + TU3): db.big and the crossbar image mapped from default.xex + TU3
        o.game_big_dir = assets::find_cas_game_file("big/db.big").parent_path();
        o.mute_audio = true;
        o.boot_screens = true;
        auto host = viewer::host::PauseMenuHost::load(o);
        check(bool(host), "front end loaded");
        auto* options = host->options_screen();
        check(options != nullptr, "Game Settings screen exists");
        options->free_play = true;
        check(host->open_screen("GameSettings") || options->is_open(), "Game Settings opened");
        auto tick = [&](int n = 45) { for (int i = 0; i < n; ++i) host->update_for_test(1. / 60.); };
        auto press = [&](assets::FeInput in) { host->input(in); tick(20); };
        auto shown = [&] { std::vector<std::u16string> t; texts(options->player()->root(), t); return t; };
        auto has = [&](std::u16string_view w) { for (const auto& t : shown()) if (t.find(w) != std::u16string::npos) return true; return false; };
        tick(120);
        // Audio Settings (the second entry, with its volume sliders): the screen the recolour is checked on. The HUD Colours mod's
        // menu rows are skate3_mods_check; here the palette is set directly.
        press(assets::FeInput::down); press(assets::FeInput::select);
        tick(90);
        std::cout << "visible texts:";
        for (const auto& t : shown()) std::cout << " [" << narrow(t) << ']';
        std::cout << std::endl;
        check(has(u"Audio Settings"), "Audio Settings is open");

        // Recolour: retail render vs Red text / Cyan glow.
        std::vector<render::UiVertex> retail, tinted; std::vector<render::UiBatch> b1, b2;
        assets::set_apt_hud_palette({});
        options->render(retail, b1);
        const auto flagged = [](const std::vector<render::UiVertex>& v) { return std::count_if(v.begin(), v.end(), [](const auto& x) { return x.texture != 0xffffffffu && (x.texture & render::ui_recolour); }); };
        check(flagged(retail) == 0, "Retail draws exactly as before (no recolour flags)");
        assets::set_apt_hud_palette({0xFF2D2D, 0x2EF2FF, 10}); // Red text, Cyan glow (the HUD Colours mod's swatches)
        options->render(tinted, b2);
        check(retail.size() == tinted.size(), "recolouring keeps the geometry");
        // ui.frag on a white texel (font atlases): the vertex colour hue-swapped by the flags; untextured is done on the CPU.
        const auto shown_colour = [](const render::UiVertex& v) {
            std::array<float, 3> c{v.colour[0], v.colour[1], v.colour[2]};
            if (v.texture != 0xffffffffu && (v.texture & render::ui_recolour)) render::recolour_ui_colour(c.data(), v.texture & render::ui_recolour_mask);
            return c;
        };
        const auto hex = [](const float* c) { char t[8]; std::snprintf(t, sizeof t, "%02X%02X%02X", int(c[0] * 255 + .5f), int(c[1] * 255 + .5f), int(c[2] * 255 + .5f)); return std::string(t); };
        std::map<std::string, std::set<std::string>> mapping; // retail colour -> what it is drawn as now
        for (std::size_t i = 0; i < tinted.size(); ++i) { const auto c = shown_colour(tinted[i]); mapping[hex(retail[i].colour)].insert(hex(c.data())); }
        std::cout << "retail -> Red text / Cyan glow (white texel):\n";
        for (const auto& [from, to] : mapping) { std::cout << "  " << from << " ->"; for (const auto& t : to) std::cout << ' ' << t; std::cout << '\n'; }
        const auto all_to = [&](const char* from, auto&& ok) { auto it = mapping.find(from); if (it == mapping.end()) return false; for (const auto& t : it->second) { const auto v = std::stoul(t, nullptr, 16); if (!ok((v >> 16) & 255u, (v >> 8) & 255u, v & 255u)) return false; } return true; };
        // red hue, keeping retail's light / dark and muted / vivid structure (unselected 385570 is a muted blue -> muted red)
        const auto reddish = [](unsigned r, unsigned g, unsigned b) { return r > g + 40 && r > b + 40 && (g > b ? g - b : b - g) < 12; };
        check(all_to("385570", reddish), "unselected item text (retail 385570) turns red");
        check(all_to("70BBFF", [](unsigned r, unsigned g, unsigned b) { return r > g + 60 && r > b + 60; }), "the selected item (retail 70BBFF) turns light red");
        check(all_to("0F4670", reddish) && all_to("37A5FF", reddish), "values (retail 0F4670 / 37A5FF) turn red");
        check(all_to("22435C", [](unsigned r, unsigned g, unsigned b) { return r == 0x22 && g == 0x43 && b == 0x5C; }),
              "slider artwork keeps its authored colour");
        check(all_to("00CBFF", [](unsigned r, unsigned g, unsigned b) { return b > 200 && g > 200 && r < 80; }), "the outer glow (retail 00CBFF) turns cyan");
        check(all_to("C0B69E", reddish), "the cream title text turns red");
        check(all_to("212121", [](unsigned r, unsigned g, unsigned b) { return r == 0x21 && g == 0x21 && b == 0x21; }), "dark button-help text keeps its colour");
        check(!mapping.contains("555555") || all_to("555555", [](unsigned r, unsigned g, unsigned b) { return r == 0x55 && g == 0x55 && b == 0x55; }), "disabled grey text keeps its grey");
        check(all_to("FEEAC0", [](unsigned r, unsigned g, unsigned b) { return r == 0xFE && g == 0xEA && b == 0xC0; }), "the cream panel keeps its colour");
        auto* title = host->boot_screen(true);
        check(title != nullptr, "Press Start movie loaded");
        title->open();
        for (int i = 0; i < 300 && !title->ready(); ++i) title->update(1. / 60.);
        title->send_state(1);
        for (int i = 0; i < 90; ++i) title->update(1. / 60.);
        retail.clear();
        tinted.clear();
        b1.clear();
        b2.clear();
        assets::set_apt_hud_palette({});
        title->render(retail, b1);
        assets::set_apt_hud_palette({0xFFFFFF, 0xFF2D2D, 3});
        title->render(tinted, b2);
        check(!retail.empty() && retail.size() == tinted.size(), "Press Start draws with both palettes");
        check(std::equal(retail.begin(), retail.end(), tinted.begin(), [](const auto& a, const auto& b) {
            return a.texture == b.texture && std::equal(std::begin(a.colour), std::end(a.colour), std::begin(b.colour));
        }), "Press Start artwork and text keep the same colours with red glow and reduced strength");
        auto* hud = host->trick_display_screen();
        check(hud != nullptr, "Trick Display movie loaded");
        assets::TrickDisplayInput input;
        input.available = true;
        input.sequence_score = 3925;
        input.sequence_timer = 8;
        input.line_score = 3925;
        input.line_time = 1.f;
        input.line_capacity = 6.f;
        input.multiplier = 3.f;
        input.clean = true;
        input.localized_trick_name = "360 Flip";
        input.context_tricks = {assets::AptValue::of(1), assets::AptValue::of(true),
                                 assets::AptValue::of("#Manual Distance 124.9 ft")};
        hud->publish(input, {.new_trick = true, .context_changed = true});
        for (int i = 0; i < 180; ++i) {
            input.line_time = 1.f + i / 60.f;
            input.line_score = 3925 + i;
            hud->publish(input);
            hud->update(1. / 60.);
        }

        std::set<std::uint32_t> badge_face, badge_timer, badge_halo, metric_backing;
        assets::set_apt_draw_trace([&](const assets::AptDrawTraceItem& drawn) {
            if (drawn.text || drawn.texture == 0xffffffffu) return;
            for (const auto* at = drawn.instance; at; at = at->parent()) {
                if (at->character_id() == 82 && at->parent() && at->parent()->name() == "dmo1_mc")
                    metric_backing.insert(drawn.texture);
                if (at->name() == "multiBG_mc") badge_face.insert(drawn.texture);
                if (at->name() == "multiTimer_mc") badge_timer.insert(drawn.texture);
                if (at->name() == "mGlow" && at->parent() && at->parent()->name() == "multiplier_mc")
                    badge_halo.insert(drawn.texture);
            }
        });
        retail.clear();
        tinted.clear();
        b1.clear();
        b2.clear();
        assets::set_apt_hud_palette({});
        hud->render(retail, b1);
        assets::set_apt_draw_trace({});
        check(!badge_face.empty() && !badge_timer.empty() && !badge_halo.empty(), "x3 face, timer and halo all draw");
        assets::set_apt_hud_palette({0xFFFFFF, 0xFF2D2D, 0});
        hud->render(tinted, b2);
        check(retail.size() == tinted.size(), "x3 palette preserves the draw geometry");
        bool face_tinted = false, timer_tinted = false, halo_hidden = false, badge_opacity_preserved = true;
        bool metric_tinted = false, metric_opacity_preserved = true;
        const auto glow_flags = render::ui_recolour | render::ui_recolour_glow | render::ui_recolour_always;
        for (std::size_t i = 0; i < retail.size(); ++i) {
            const auto slot = retail[i].texture;
            if (slot == 0xffffffffu) continue;
            const bool uses_glow = (tinted[i].texture & render::ui_recolour_mask) == glow_flags;
            if ((badge_face.contains(slot) || badge_timer.contains(slot)) && !badge_halo.contains(slot)) {
                badge_opacity_preserved &= uses_glow && tinted[i].colour[3] == retail[i].colour[3];
                face_tinted |= badge_face.contains(slot);
                timer_tinted |= badge_timer.contains(slot);
            }
            if (badge_halo.contains(slot) && !badge_face.contains(slot) && !badge_timer.contains(slot))
                halo_hidden |= uses_glow && retail[i].colour[3] > 0.f && tinted[i].colour[3] == 0.f;
            if (metric_backing.contains(slot)) {
                metric_tinted |= uses_glow;
                metric_opacity_preserved &= tinted[i].colour[3] == retail[i].colour[3];
            }
        }
        check(face_tinted && timer_tinted && badge_opacity_preserved, "x3 face and timer use glow colour at authored opacity");
        check(halo_hidden, "zero glow strength hides the x3 halo");
        check(metric_tinted && metric_opacity_preserved, "Manual Distance backing takes the glow swatch at authored opacity");
        assets::set_apt_hud_palette({});
        std::cout << "PASS hud colour check\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << '\n';
        assets::set_apt_hud_palette({});
        return 1;
    }
}
