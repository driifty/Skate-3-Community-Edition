// HOST check: the built-in Community Edition mods (docs/MODDING.md) against the real front end, with no window or GPU:
//  - the built-in mods start with nothing on disk and their defaults reach the engine;
//  - Game Settings: Mods, each mod's page after Video Settings, their rows in Control Settings;
//  - HUD Colours (rows -> the HUD palette, saved values), Graphics Overhaul (rows -> the renderer, the .hdr drop import, the debug
//    camera combo, the street lamp lists built into the game and the player's own), Custom Logos (the picker switch, the mouse
//    lock, PNG drops outside Edit Skater);
//  - Game Settings > Mods > Enabled: switching a mod off undoes what it set, on restores it from its saved values;
//  - the launcher's word (config.ini [mods] / --mod) wins over the saved choice at start.
// Run with the working directory set to a folder with the front end's game data; it writes only to its temporary folder.
#include "../../viewer/examples/pause_menu_host.hpp"
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/apt_renderer.hpp"
#include "skate3/assets/host_graphics.hpp"
#include "skate3/assets/host_settings.hpp"
#include "skate3/assets/local_cas_graphics.hpp"
#include "skate3/modding/mod_manager.hpp"
#include "skate3/render/host_sky.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
using namespace skate3;
namespace fs = std::filesystem;
static void check(bool value, const std::string& message) { if (!value) throw std::runtime_error(message); std::cout << "ok  " << message << std::endl; }
static std::string narrow(const std::u16string& s) { std::string o; for (auto c : s) o += c < 128 ? static_cast<char>(c) : '?'; return o; }
static void texts(const assets::AptInstance& at, std::vector<std::u16string>& out) {
    if (!at.visible()) return;
    if (at.is_text() && !at.text().empty()) out.push_back(at.text());
    at.for_each_child([&](const assets::AptInstance& c) { texts(c, out); });
}
static void write(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}
static std::string read(const fs::path& p) { std::ifstream f(p, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); }
// A flat 8 x 4 Radiance .hdr: blue above, grey below.
static std::string make_hdr() {
    std::string s = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 8\n";
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 8; ++x) { const char px[4] = {y < 2 ? '\x40' : '\x60', y < 2 ? '\x60' : '\x60', y < 2 ? '\x7f' : '\x60', '\x81'}; s.append(px, 4); }
    return s;
}
// A loaded map called `district` with `heads` detected lamp heads (what debug_viewer.cpp publishes when a map loads).
static void load_district(const std::string& district, std::size_t heads) {
    auto lamps = std::make_shared<render::HostLamps>();
    lamps->district = district;
    for (std::size_t i = 0; i < heads; ++i) lamps->heads.push_back({static_cast<float>(i) * 10.f, 5.f, 0.f});
    lamps->lights = render::group_lamp_heads(lamps->heads);
    render::set_host_lamps(std::move(lamps));
}

int main() {
    const fs::path root = fs::temp_directory_path() / "skate3_mods_check";
    std::error_code ec;
    fs::remove_all(root, ec);
    const fs::path priv = root / "local";
    const auto cleanup = [&] {
        assets::set_apt_hud_palette({});
        assets::set_host_graphics({});
        assets::set_local_cas_graphics_enabled(false);
        render::set_host_lamps(nullptr);
        render::set_host_lamp_override(nullptr);
        assets::host_graphics_tick();
        fs::remove_all(root, ec);
    };
    try {
        fs::create_directories(root);
        {
            const auto all = modding::builtin_mods();
            check(all.size() == 6 && all[0].id == "clean-replays" && all[1].id == "custom-logos" &&
                      all[2].id == "graphics-overhaul" && all[3].id == "hud-colours" && all[4].id == "party-play-plus" &&
                      all[5].id == "regular-board-catch",
                  "the game has six built-in mods");
            check(all[0].config_key == "clean_replays" && all[1].config_key == "custom_logos" &&
                      all[2].config_key == "graphics_overhaul" && all[3].config_key == "hud_colours" &&
                      all[4].config_key == "party_play_plus" && all[5].config_key == "regular_board_catch",
                  "each has its on / off key for the launcher's config.ini");
            check(modding::mod_id("Graphics_Overhaul") == std::optional<std::string>("graphics-overhaul") && !modding::mod_id("nope"),
                  "--mod takes a mod's id or its config key, any case");
        }

        std::vector<fs::path> imported_logos;
        std::vector<std::pair<std::string, bool>> choices;
        bool hide_show_prompt = false;
        std::array<float, 6> editor_camera{0.f, 5.f, 0.f, 0.f, 0.f, 1.f};
        modding::ModManager mm(priv);
        mm.set_host({[] { return false; }, [&](const fs::path& p) { imported_logos.push_back(p); return true; },
                     [&] { return std::optional{editor_camera}; }, {},
                     [&](bool hidden) { hide_show_prompt = hidden; }});
        mm.on_choice([&](const modding::ModInfo& m) { choices.emplace_back(m.id, m.enabled); });
        mm.load_all();
        for (const auto& line : mm.take_log()) std::cout << "    " << line << '\n';
        const auto info = [&](const std::string& id) -> const modding::ModInfo& {
            for (const auto& m : mm.mods()) if (m.id == id) return m;
            throw std::runtime_error("no mod " + id);
        };
        auto pump = [&] { mm.frame(1. / 60., {}); for (const auto& line : mm.take_log()) std::cout << "    " << line << '\n'; };
        check(info("hud-colours").loaded && info("graphics-overhaul").loaded && info("custom-logos").loaded &&
              info("clean-replays").loaded && hide_show_prompt, "the built-in mods start with nothing saved");
        // ---- Regular Board Catch (Drifty's mount-assist): off by default, the game asks is_running
        check(!info("regular-board-catch").enabled && !info("regular-board-catch").loaded && !mm.is_running("regular-board-catch") &&
                  !info("regular-board-catch").default_on,
              "Regular Board Catch is off with nothing saved (the stock catch)");
        mm.set_enabled("regular-board-catch", true);
        check(mm.is_running("regular-board-catch") && read(priv / "mods.txt").find("on regular-board-catch") != std::string::npos,
              "switched on, it runs and the choice is saved as an on line");
        {
            modding::ModManager again(priv);
            again.load_all();
            (void)again.take_log();
            check(again.is_running("regular-board-catch"), "a saved on survives a new start");
        }
        mm.set_enabled("regular-board-catch", false);
        check(!mm.is_running("regular-board-catch") && read(priv / "mods.txt").find("regular-board-catch") == std::string::npos,
              "switched off again, it stops and mods.txt no longer names it (off is its default)");
        choices.clear(); // the checks below count their own reports
        check(assets::local_cas_graphics_enabled() && assets::host_graphics().mouse_lock, "Custom Logos turns on the picker and the mouse lock");
        check(assets::apt_hud_palette() == assets::AptHudPalette{}, "HUD Colours starts at Retail (nothing saved yet)");
        check(assets::host_graphics().fog == 1 && assets::host_graphics().light_bloom == 1.f && assets::host_graphics().street_lamps == 1 &&
                  assets::host_graphics().live_reflections && assets::host_graphics().subsurface_skin && !assets::host_graphics().dynamic_lighting,
              "Graphics Overhaul's defaults reach the engine: Fog Light, Light Bloom, Street Lamps Auto, Live Reflections, Subsurface Skin");

        // ---- street lamp lists: the ones built into the game, the player's own, "auto"
        {
            pump();
            check(!render::host_lamps_overridden(), "no map loaded: no lamp list");
            load_district("University", 3);
            pump();
            const auto lamps = render::host_lamps();
            check(render::host_lamps_overridden() && lamps && lamps->district == "University" && lamps->heads.size() + lamps->spots.size() > 400,
                  "University gets the lamp list built into the game (" + std::to_string(lamps ? lamps->heads.size() + lamps->spots.size() : 0) + " lights)");
            write(priv / "mod-data" / "graphics-overhaul" / "lamps" / "Nowhere.txt", "# mine\n10 20 30\n40.5 -2 7 2\n1 1 1 0 -2 0\n\nnot a light\n");
            load_district("Nowhere", 5);
            pump();
            const auto own = render::host_lamps();
            check(render::host_lamps_overridden() && own && own->heads.size() == 2 && own->spots.size() == 1 && own->head_sizes.size() == 2 &&
                      own->head_sizes[1] == 2.f && own->heads[1][0] == 40.5f && own->spots[0][4] == -1.f && own->spots[0][6] == 1.f,
                  "the player's own list wins: two lamps (one Large) and a spotlight with its direction normalized");
            write(priv / "mod-data" / "graphics-overhaul" / "lamps" / "Plain.txt", "auto\n");
            load_district("Plain", 4);
            pump();
            check(!render::host_lamps_overridden() && render::host_lamps() && render::host_lamps()->heads.size() == 4, "a list that says auto keeps the detected lamps");
            load_district("Unlisted", 2);
            pump();
            check(!render::host_lamps_overridden(), "a district without a list keeps the detected lamps");
            load_district("University", 3);
            pump();
            mm.set_enabled("graphics-overhaul", false);
            check(!render::host_lamps_overridden() && !render::host_lamp_cursor() && assets::host_graphics().fog == 0 && !assets::host_graphics().live_reflections &&
                      !assets::host_graphics().subsurface_skin,
                  "switching Graphics Overhaul off drops its lamp list and puts the retail renderer settings back");
            mm.set_enabled("graphics-overhaul", true);
            pump();
            check(render::host_lamps_overridden() && assets::host_graphics().fog == 1, "switching it on brings them back");
            check(choices.size() == 2 && choices[0] == std::pair<std::string, bool>("graphics-overhaul", false) && choices[1].second,
                  "each switch is reported for the launcher's config");
            render::set_host_lamps(nullptr);
            pump();
        }

        // ---- the front end
        viewer::host::PauseMenuOptions o;
        o.crossbar_mode = "FreePlay";
        // the game files from SETUP.cmd's "skate 3 files" (your ISO + TU3): db.big and the crossbar image mapped from default.xex + TU3
        o.game_big_dir = assets::find_cas_game_file("big/db.big").parent_path();
        o.mute_audio = true;
        auto host = viewer::host::PauseMenuHost::load(o);
        check(bool(host), "front end loaded");
        auto* options = host->options_screen();
        options->free_play = true;
        auto tick = [&](int n = 45) { for (int i = 0; i < n; ++i) host->update_for_test(1. / 60.); };
        auto press = [&](assets::FeInput in) { host->input(in); tick(20); };
        auto shown = [&] { std::vector<std::u16string> t; texts(options->player()->root(), t); return t; };
        auto has = [&](std::u16string_view w) { for (const auto& t : shown()) if (t.find(w) != std::u16string::npos) return true; return false; };
        auto print_shown = [&](const char* when) { std::cout << "visible texts " << when << ":"; for (const auto& t : shown()) std::cout << " [" << narrow(t) << ']'; std::cout << '\n'; };
        auto open_entry = [&](int downs) { // Game Settings from the top, `downs` entries down, A
            for (int k = 0; k < 4 && options->is_open(); ++k) press(assets::FeInput::back);
            tick(60);
            host->open_screen("GameSettings");
            tick(120);
            for (int k = 0; k < downs; ++k) press(assets::FeInput::down);
            press(assets::FeInput::select);
            tick(90);
        };

        // The Mods list: Clean Replays, Custom Logos, Graphics Overhaul, HUD Colours.
        auto open_mod = [&](int index) { open_entry(3); for (int k = 0; k < index; ++k) press(assets::FeInput::down); press(assets::FeInput::select); tick(90); };
        auto count = [&](std::u16string_view w) { int n = 0; for (const auto& t : shown()) if (t == w) ++n; return n; };
        constexpr int kOwnRows = 1; // Enabled (Version is the last row)

        host->open_screen("GameSettings");
        tick(120);
        print_shown("in Game Settings");
        check(has(u"Mods") && !has(u"HUD Settings") && !has(u"Renderer Settings"), "Game Settings lists Mods after Video Settings (the mods' settings are inside it)");

        open_entry(3);
        print_shown("in Mods");
        check(has(u"HUD Colours") && has(u"Graphics Overhaul") && has(u"Custom Logos") && has(u"Clean Replays"),
              "Mods lists the mods by name");

        open_mod(3);
        print_shown("in HUD Colours");
        check(has(u"Enabled") && has(u"Version") && has(u"1.0.0") && has(u"HUD Text Colour") && has(u"HUD Glow Strength"),
              "selecting HUD Colours opens its page: Enabled, its settings, Version");
        check(!has(u"Author") && has(u"By Skate 3 Community Edition"), "the author is plain text at the bottom (By ...), not a setting");
        for (int k = 0; k < kOwnRows; ++k) press(assets::FeInput::down);
        press(assets::FeInput::right);
        check(assets::apt_hud_palette().text == 0xFFFFFF, "Right on HUD Text Colour picks White");
        check(read(priv / "mod-data" / "hud-colours" / "storage.txt").find("text\tn:2") != std::string::npos, "the choice is in the mod's saved values");
        tick(30);
        check(has(u"White"), "the row shows White at once");

        open_mod(2);
        print_shown("in Graphics Overhaul");
        check(has(u"Enabled") && has(u"Dynamic Lighting") && has(u"Live Reflections") && has(u"Subsurface Skin") && has(u"Sky & Fog") && has(u"Night Lights") &&
                  has(u"Lamp Editor") && has(u"Version") && has(u"By Skate 3 Community Edition") && !has(u"Sky Brightness"),
              "Graphics Overhaul's page: the main switches and its pages (Sky & Fog, Night Lights, Lamp Editor; their rows are not on it)");
        std::vector<skate3::render::UiVertex> graphics_vertices;
        std::vector<skate3::render::UiBatch> graphics_batches;
        options->render(graphics_vertices, graphics_batches);
        check(!graphics_vertices.empty() && std::all_of(graphics_vertices.begin(), graphics_vertices.end(), [](const auto& v) {
            return std::abs(v.position[1]) <= 0.95f;
        }), "Graphics Overhaul's full panel fits within the viewport");
        for (int k = 0; k < kOwnRows; ++k) press(assets::FeInput::down);
        const int on_before = count(u"On");
        press(assets::FeInput::right);
        check(assets::host_graphics().dynamic_lighting, "Right on Dynamic Lighting turns it on");
        check(count(u"On") == on_before + 1, "the toggle shows On at once");
        press(assets::FeInput::left);
        check(!assets::host_graphics().dynamic_lighting && count(u"On") == on_before, "Left turns it off again, and it shows Off");
        for (int k = 0; k < 3; ++k) press(assets::FeInput::down); // Subsurface Skin
        press(assets::FeInput::left);
        assets::host_graphics_tick();
        check(!assets::host_graphics().subsurface_skin && skate3::render::host_lighting().skin_scatter == 0.f, "Left on Subsurface Skin turns it off, in the renderer too");
        press(assets::FeInput::right);
        assets::host_graphics_tick();
        check(assets::host_graphics().subsurface_skin && skate3::render::host_lighting().skin_scatter == 1.f, "Right turns it on again");
        press(assets::FeInput::down); // Surface Detail (Skater XL maps' normal / mask / height maps; on by default)
        assets::host_graphics_tick();
        check(assets::host_graphics().surface_detail && skate3::render::host_lighting().surface_detail, "Surface Detail is on by default, in the renderer too");
        press(assets::FeInput::left);
        assets::host_graphics_tick();
        check(!assets::host_graphics().surface_detail && !skate3::render::host_lighting().surface_detail, "Left on Surface Detail turns it off");
        press(assets::FeInput::right);
        assets::host_graphics_tick();
        check(assets::host_graphics().surface_detail, "Right turns Surface Detail on again");
        press(assets::FeInput::down); // Ambient Occlusion (the Skater XL maps' own; on by default)
        assets::host_graphics_tick();
        check(assets::host_graphics().ambient_occlusion && skate3::render::host_lighting().ambient_occlusion, "Ambient Occlusion is on by default, in the renderer too");
        press(assets::FeInput::left);
        assets::host_graphics_tick();
        check(!assets::host_graphics().ambient_occlusion && !skate3::render::host_lighting().ambient_occlusion, "Left on Ambient Occlusion turns it off");
        press(assets::FeInput::right);
        assets::host_graphics_tick();
        check(assets::host_graphics().ambient_occlusion, "Right turns Ambient Occlusion on again");
        press(assets::FeInput::down); // Sky & Fog (a row that opens a page)
        press(assets::FeInput::select);
        tick(90);
        print_shown("in Graphics Overhaul > Sky & Fog");
        check(has(u"Sky Rotation") && has(u"Sky Brightness") && has(u"Fog") && has(u"Light") && !has(u"Dynamic Lighting"),
              "selecting Sky & Fog opens its own page");
        for (int k = 0; k < 2; ++k) press(assets::FeInput::down); // Sky Rotation
        press(assets::FeInput::right);
        check(assets::host_graphics().sky_rotation == 15, "Sky Rotation steps 15 degrees");
        press(assets::FeInput::left);
        for (int k = 0; k < 2; ++k) press(assets::FeInput::down); // Fog
        press(assets::FeInput::right);
        check(assets::host_graphics().fog == 2 && has(u"Medium"), "Right on Fog picks Medium");
        press(assets::FeInput::left);
        open_mod(2);
        for (int k = 0; k < 8; ++k) press(assets::FeInput::down); // Night Lights (after Surface Detail, Ambient Occlusion and Sky & Fog)
        press(assets::FeInput::select);
        tick(90);
        print_shown("in Graphics Overhaul > Night Lights");
        check(has(u"Street Lamps") && has(u"Auto") && has(u"Light Bloom") && assets::host_graphics().street_lamps == 1,
              "Night Lights: Street Lamps shows Auto and reaches the engine");
        press(assets::FeInput::right); // Street Lamps
        check(assets::host_graphics().street_lamps == 2, "Right on Street Lamps turns them On");
        assets::host_graphics_tick();
        check(skate3::render::host_lighting().street_lamps == 2, "the renderer gets Street Lamps On");
        press(assets::FeInput::left);
        check(assets::host_graphics().street_lamps == 1, "Left goes back to Auto");

        open_mod(2);
        for (int k = 0; k < 9; ++k) press(assets::FeInput::down); // Lamp Editor (after Surface Detail, Ambient Occlusion, Sky & Fog, Night Lights)
        press(assets::FeInput::select);
        tick(90);
        press(assets::FeInput::right);
        check(assets::host_graphics().debug_camera && has(u"Lamp Size"), "Lamp Editor opens and makes Manual Cam available");
        load_district("EditorTest", 0);
        assets::set_debug_camera_active(true);
        pump();
        check(render::host_lamp_cursor().has_value(), "an unobstructed camera ray still gives a cursor");
        mm.frame(1. / 60., {0x1000, 0, 0}); // A
        check(render::host_lamps()->heads.size() == 1, "A adds a lamp at the cursor");
        pump();
        mm.frame(1. / 60., {0x4000, 0, 0}); // X
        check(render::host_lamps()->heads.empty(), "X removes the lamp at the cursor");
        pump();
        mm.frame(1. / 60., {0x8000, 0, 0}); // Y: spotlight origin
        editor_camera[0] = 8.f;
        pump();
        mm.frame(1. / 60., {0x8000, 0, 0}); // Y: spotlight aim
        check(render::host_lamps()->spots.size() == 1, "Y places the spotlight in two steps");
        press(assets::FeInput::left);
        assets::set_debug_camera_active(false);
        render::set_host_lamps(nullptr);
        pump();
        check(!render::host_lamp_cursor() && !assets::host_graphics().debug_camera, "leaving Lamp Editor clears the cursor");

        // the .hdr drop: imported into the mod's data folder and shown
        write(root / "drop" / "zz sky.hdr", make_hdr());
        check(mm.file_drop(root / "drop" / "zz sky.hdr"), "Graphics Overhaul takes a dropped .hdr");
        pump();
        check(fs::is_regular_file(priv / "mod-data" / "graphics-overhaul" / "skies" / "zz sky.hdr"), "the sky is copied into the mod's data folder");
        check(assets::host_graphics().sky.ends_with("zz sky.hdr"), "and selected");
        assets::host_graphics_settle();
        check(assets::host_sky_status() == "ready", "the sky decodes (status ready)");
        check(mm.file_drop(root / "drop" / "zz sky.hdr") && !fs::exists(priv / "mod-data" / "graphics-overhaul" / "skies" / "zz sky (2).hdr"),
              "dropping the same file again reuses the copy");
        write(root / "drop" / "logo.png", "not really a png");
        check(mm.file_drop(root / "drop" / "logo.png") && imported_logos.empty(), "a PNG outside Edit Skater is taken by Custom Logos but not imported");
        check(!mm.file_drop(root / "drop" / "notes.txt"), "a file no mod wants is left alone");

        open_entry(4);
        print_shown("in Control Settings");
        check(has(u"Debug Camera") && has(u"Mouse Lock"), "Control Settings has the mods' Debug Camera and Mouse Lock rows");
        check(!assets::host_graphics().debug_camera, "Debug Camera starts off");
        for (int k = 0; k < 12 && !assets::host_graphics().debug_camera; ++k) { press(assets::FeInput::right); if (!assets::host_graphics().debug_camera) { press(assets::FeInput::left); press(assets::FeInput::down); } }
        check(assets::host_graphics().debug_camera, "the Debug Camera row turns the camera tool on");
        assets::take_debug_camera_toggle();
        mm.frame(1. / 60., {0x0040 | 0x0080, 0, 0}); // both stick clicks
        check(assets::take_debug_camera_toggle(), "both stick clicks ask for the debug camera");
        mm.frame(1. / 60., {0x0040 | 0x0080, 0, 0});
        check(!assets::take_debug_camera_toggle(), "holding them does not toggle again");

        // ---- Enabled: switching a mod off on its page
        choices.clear();
        open_mod(3);
        const int on_rows = count(u"On");
        press(assets::FeInput::right); // Enabled is the first row
        tick(10);
        check(count(u"Off") >= 1 && count(u"On") < on_rows + 1, "Right on Enabled shows Off at once");
        pump();
        tick(60);
        print_shown("in HUD Colours, switched off");
        check(assets::apt_hud_palette() == assets::AptHudPalette{}, "switching HUD Colours off puts the retail colours back");
        check(!has(u"HUD Text Colour") && has(u"Enabled"), "its settings leave the page (Enabled stays)");
        check(read(priv / "mods.txt").find("off hud-colours") != std::string::npos, "the choice is saved in local/mods.txt");
        check(choices.size() == 1 && choices[0] == std::pair<std::string, bool>("hud-colours", false), "and reported for the launcher's config");
        press(assets::FeInput::right);
        pump();
        tick(60);
        check(assets::apt_hud_palette().text == 0xFFFFFF && has(u"HUD Text Colour"), "switching it on restores White from its saved values, and its rows come back");
        mm.set_enabled("custom-logos", false);
        check(!assets::local_cas_graphics_enabled() && !assets::host_graphics().mouse_lock, "switching Custom Logos off hides the picker and frees the mouse");
        mm.set_enabled("custom-logos", true);
        mm.set_enabled("clean-replays", false);
        check(!hide_show_prompt, "switching Clean Replays off restores the Show LS prompt policy");
        mm.set_enabled("clean-replays", true);

        // ---- the launcher's word at start
        mm.set_enabled("hud-colours", false);
        {
            modding::ModManager second(priv);
            second.set_launcher_choice("hud-colours", true);
            second.set_launcher_choice("custom-logos", false);
            second.load_all();
            bool hud = false, logos = true, graphics = false;
            for (const auto& m : second.mods()) { if (m.id == "hud-colours") hud = m.loaded; if (m.id == "custom-logos") logos = m.loaded; if (m.id == "graphics-overhaul") graphics = m.loaded; }
            for (const auto& line : second.take_log()) std::cout << "    " << line << '\n';
            check(hud && assets::apt_hud_palette().text == 0xFFFFFF, "the launcher's on wins over a saved off (HUD Colours runs, White again)");
            check(!logos && !assets::local_cas_graphics_enabled(), "the launcher's off wins over a saved on (Custom Logos does not run)");
            check(graphics, "a mod the launcher does not name follows the saved choice");
        }

        cleanup();
        std::cout << "PASS mods check\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL " << e.what() << '\n';
        cleanup();
        return 1;
    }
}
