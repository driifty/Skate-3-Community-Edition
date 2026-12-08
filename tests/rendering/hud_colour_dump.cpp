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
    // a bitmap's own colour: the mean of its texels at least half opaque, with its hue / saturation (ui.frag's blue family: hue
    // 170..235, saturation >= 0.25), so the dump says which artwork is retail theme blue
    std::map<std::uint32_t, std::string> texel_colour;
    const auto texture_colour = [&](std::uint32_t slot) -> const std::string& {
        if (const auto it = texel_colour.find(slot); it != texel_colour.end()) return it->second;
        const auto* tex = host->ui_texture(slot & ~render::ui_recolour_mask);
        double sum[3]{}, n = 0;
        if (tex) for (std::size_t i = 0; i + 3 < tex->rgba.size(); i += 4) if (tex->rgba[i + 3] >= 128) { for (int k = 0; k < 3; ++k) sum[k] += tex->rgba[i + k]; ++n; }
        if (!n) return texel_colour[slot] = " tex (none opaque)";
        const float c[3] = {static_cast<float>(sum[0] / n / 255.), static_cast<float>(sum[1] / n / 255.), static_cast<float>(sum[2] / n / 255.)};
        const float hi = std::max({c[0], c[1], c[2]}), lo = std::min({c[0], c[1], c[2]}), chroma = hi - lo;
        float hue = 0.f;
        if (chroma > 0.f) {
            if (hi == c[0]) hue = 60.f * ((c[1] - c[2]) / chroma); else if (hi == c[1]) hue = 60.f * ((c[2] - c[0]) / chroma + 2.f); else hue = 60.f * ((c[0] - c[1]) / chroma + 4.f);
            if (hue < 0.f) hue += 360.f;
        }
        char out[96];
        std::snprintf(out, sizeof out, " tex %02X%02X%02X hue %.0f sat %.2f%s", int(c[0] * 255 + .5f), int(c[1] * 255 + .5f), int(c[2] * 255 + .5f), hue,
                      hi > 0.f ? chroma / hi : 0.f, (hi > 0.f && chroma / hi >= .25f && hue >= 170.f && hue <= 235.f) ? " BLUE" : "");
        return texel_colour[slot] = out;
    };
    assets::set_apt_draw_trace([&](const assets::AptDrawTraceItem& d) {
        if (!d.text && d.texture != 0xffffffffu && (path_of(d.instance).find("mcSwitch") != std::string::npos || path_of(d.instance).find("mArrowleft") != std::string::npos)) switch_slots.insert(d.texture);
        char colour[32];
        std::snprintf(colour, sizeof colour, "%02X%02X%02X a%.2f", int(d.rgba[0] * 255 + .5f), int(d.rgba[1] * 255 + .5f), int(d.rgba[2] * 255 + .5f), d.rgba[3]);
        std::string key = std::string(d.text ? "TEXT  " : "SHAPE ") + colour + (d.glow ? " glow " : "      ") +
                          (d.text ? "[" + d.font + "] '" + narrow(d.instance->text()) + "' " : (d.texture == 0xffffffffu ? "(solid) " : "(bitmap" + texture_colour(d.texture) + ") ")) + path_of(d.instance);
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
        // ==== Custom Font ==== the multiplier badge at each step (x1 / x1.5 / x2 / x3: which art draws the number), and with
        // SKATE3_DUMP_UI_TEXTURES every texture of the trick display movie as trickdisplay_<slot>.png
        for (const float step : {1.f, 1.5f, 2.f, 3.f}) {
            in.multiplier = step;
            hud->publish(in);
            for (int i = 0; i < 60; ++i) hud->update(1. / 60.);
            const std::string title = "multiplier x" + std::to_string(step).substr(0, step == 1.5f ? 3 : 1);
            dump(title.c_str(), [&](auto& v, auto& b) { hud->render(v, b); });
        }
        {
            char* e = nullptr; std::size_t n = 0; std::string dir;
            if (_dupenv_s(&e, &n, "SKATE3_DUMP_UI_TEXTURES") == 0 && e) dir = e;
            std::free(e);
            if (!dir.empty())
                for (const auto& [id, binding] : hud->player()->root().movie().texture_slots)
                    if (const auto* tex = host->ui_texture(binding.slot); tex && tex->width && tex->height) {
                        std::filesystem::create_directories(dir);
                        std::cout << "TRICKDISPLAY_TEXTURE id " << id << " slot " << binding.slot << ' ' << tex->width << 'x' << tex->height
                                  << (assets::write_png_file(std::filesystem::path(dir) / ("trickdisplay_" + std::to_string(binding.slot) + ".png"), *tex) ? " written" : "") << '\n';
                    }
        }
        in.multiplier = 3.f;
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
    // ==== the online / Party Play / Hall of Meat HUD movies ==== (user, 2026-12-06: "some ui elements missing from recolor, mostly the
    // online shi ... also the hall of meat screen"): the party leaderboard (Fun Track, Session Spot, one player), the bail score, the vote,
    // the event log, the 3-2-1, the score to beat
    const auto settle = [](auto* screen, int frames) { for (int i = 0; i < frames; ++i) screen->update(1. / 60.); };
    if (auto* board = host->hud_leaderboard_screen()) {
        assets::HudLeaderboardScreen::Data data;
        data.count = 2; data.title = "#Fun Track"; data.variant = "Session Spot";
        assets::HudLeaderboardScreen::Row me; me.name = "#S4M"; me.rank = 1; me.value = 1200; me.highlight = true; me.turn = true; me.index = 0;
        assets::HudLeaderboardScreen::Row other; other.name = "#Player 2"; other.rank = 2; other.value = 300; other.index = 1;
        data.rows = {me, other};
        board->set(data); board->show(true); settle(board, 120);
        dump("party leaderboard (hud2/leaderboardhud)", [&](auto& v, auto& b) { board->render(v, b); });
        data.teams = true; data.rows[0].team = 0; data.rows[1].team = 1; // two teams: the team colours must stay
        board->set(data); settle(board, 120);
        dump("party leaderboard, teams (hud2/leaderboardhud)", [&](auto& v, auto& b) { board->render(v, b); });
        board->show(false); settle(board, 60);
    }
    if (auto* letters = host->hud_throwmes_screen()) {
        letters->message(2, true, true); settle(letters, 30);
        dump("S.K.A.T.E. letters (hud2/hudthrowmes)", [&](auto& v, auto& b) { letters->render(v, b); });
    }
    if (auto* abd = host->hud_abd_screen()) {
        abd->show(true); abd->set_list({{"##Kickflip", "none", 0}, {"##Heelflip", "none", 180}}); abd->set_set_trick({"##Kickflip", "none", 0}); settle(abd, 90);
        dump("S.K.A.T.E. trick list (hud2/hudabd)", [&](auto& v, auto& b) { abd->render(v, b); });
    }
    if (auto* banner = host->hud_spotfound_screen()) {
        banner->show("#Fun Track", true); settle(banner, 90);
        dump("spot banner (challenge/spotfound)", [&](auto& v, auto& b) { banner->render(v, b); });
    }
    if (auto* hom = host->hud_homscoring_screen()) {
        assets::HudHomScoringScreen::Data data; data.score = 9094; data.bonus_scores = {2150, 1178, 766, 5000, 0}; data.bonus_data = {12., 10., 1.5, 6., 0.};
        hom->set(data); hom->show(true); settle(hom, 120);
        dump("Hall of Meat bail score (hud2/homscoring)", [&](auto& v, auto& b) { hom->render(v, b); });
    }
    if (auto* vote = host->hud_voting_screen()) {
        vote->show(true); vote->set_vote(2); settle(vote, 90);
        dump("online vote (hud2/hudonlinevoting)", [&](auto& v, auto& b) { vote->render(v, b); });
    }
    if (auto* log = host->hud_eventlog_screen()) {
        log->add("#S4M joined the game"); log->add("#Player 2: nice line"); settle(log, 90);
        dump("online event log (hud2/hud_online_eventlog2)", [&](auto& v, auto& b) { log->render(v, b); });
    }
    if (auto* count = host->hud_countdown_screen()) {
        count->show(3); settle(count, 20);
        dump("3-2-1 (hud2/hudcountdown)", [&](auto& v, auto& b) { count->render(v, b); });
    }
    if (auto* dpo = host->hud_dpo_screen()) {
        assets::HudDpoScreen::Data data; dpo->set(data); dpo->show(true); settle(dpo, 90);
        dump("score to beat (hud2/dpo)", [&](auto& v, auto& b) { dpo->render(v, b); });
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
