// HOST check: the mod system (docs/MODDING.md). Copies the bundled example mods (mods/ in the source tree) and three broken test mods
// into a temporary folder and runs them against the real front end with no window or GPU:
//  - discovery, manifests, the sandbox (no io, an instruction budget) and the API version gate;
//  - Game Settings: Mods, the mods' screens after Video Settings, their rows in Control Settings;
//  - HUD Colours (rows -> game.hud.set_colours, storage), Graphics Overhaul (rows -> renderer, the .hdr drop import, the debug
//    camera combo), Custom Logos (the picker switch, the mouse lock, PNG drops outside Edit Skater);
//  - Game Settings > Mods: switching a mod off undoes what it set, on restores it from its storage;
//  - installing a mod .zip, and refusing an unsafe one.
// Run with the working directory set to the drop-in sandbox (the front end's game data); it writes only to its temporary folder.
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
static void check(bool value, const std::string& message) { if (!value) throw std::runtime_error(message); std::cout << "ok  " << message << '\n'; }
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
static std::string manifest(const std::string& id, int api = 1) {
    return "{\"id\": \"" + id + "\", \"name\": \"" + id + "\", \"version\": \"0.1\", \"api\": " + std::to_string(api) + ", \"main\": \"main.lua\"}";
}
// A stored (uncompressed) zip; the reader does not check CRCs.
static std::vector<std::uint8_t> make_zip(const std::vector<std::pair<std::string, std::string>>& files) {
    std::vector<std::uint8_t> out, central;
    const auto u16 = [](std::vector<std::uint8_t>& v, unsigned x) { v.push_back(static_cast<std::uint8_t>(x)); v.push_back(static_cast<std::uint8_t>(x >> 8)); };
    const auto u32 = [&](std::vector<std::uint8_t>& v, std::uint32_t x) { u16(v, x & 0xffffu); u16(v, x >> 16); };
    for (const auto& [name, data] : files) {
        const auto offset = static_cast<std::uint32_t>(out.size());
        u32(out, 0x04034b50u); u16(out, 20); u16(out, 0); u16(out, 0); u16(out, 0); u16(out, 0); u32(out, 0);
        u32(out, static_cast<std::uint32_t>(data.size())); u32(out, static_cast<std::uint32_t>(data.size()));
        u16(out, static_cast<unsigned>(name.size())); u16(out, 0);
        out.insert(out.end(), name.begin(), name.end());
        out.insert(out.end(), data.begin(), data.end());
        u32(central, 0x02014b50u); u16(central, 20); u16(central, 20); u16(central, 0); u16(central, 0); u16(central, 0); u16(central, 0);
        u32(central, 0); u32(central, static_cast<std::uint32_t>(data.size())); u32(central, static_cast<std::uint32_t>(data.size()));
        u16(central, static_cast<unsigned>(name.size())); u16(central, 0); u16(central, 0); u16(central, 0); u16(central, 0); u32(central, 0);
        u32(central, offset);
        central.insert(central.end(), name.begin(), name.end());
    }
    const auto at = static_cast<std::uint32_t>(out.size());
    out.insert(out.end(), central.begin(), central.end());
    u32(out, 0x06054b50u); u16(out, 0); u16(out, 0); u16(out, static_cast<unsigned>(files.size())); u16(out, static_cast<unsigned>(files.size()));
    u32(out, static_cast<std::uint32_t>(central.size())); u32(out, at); u16(out, 0);
    return out;
}
// A flat 8 x 4 Radiance .hdr: blue above, grey below.
static std::string make_hdr() {
    std::string s = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 8\n";
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 8; ++x) { const char px[4] = {y < 2 ? '\x40' : '\x60', y < 2 ? '\x60' : '\x60', y < 2 ? '\x7f' : '\x60', '\x81'}; s.append(px, 4); }
    return s;
}

int main(int argc, char** argv) {
    const fs::path root = fs::temp_directory_path() / "skate3_mods_check";
    std::error_code ec;
    fs::remove_all(root, ec);
    const fs::path mods = root / "mods", priv = root / "local";
    const auto cleanup = [&] {
        assets::set_apt_hud_palette({});
        assets::set_host_graphics({});
        assets::set_local_cas_graphics_enabled(false);
        assets::host_graphics_tick();
        fs::remove_all(root, ec);
    };
    try {
        fs::create_directories(mods);
        fs::copy(fs::path(SKATE3_SOURCE_DIR) / "mods", mods, fs::copy_options::recursive);
        write(mods / "bad-sandbox" / "mod.json", manifest("bad-sandbox"));
        write(mods / "bad-sandbox" / "main.lua", "local f = io.open('x', 'w')\n");
        write(mods / "runaway" / "mod.json", manifest("runaway"));
        write(mods / "runaway" / "main.lua", "while true do end\n");
        write(mods / "needs-api-9" / "mod.json", manifest("needs-api-9", 9));
        write(mods / "needs-api-9" / "main.lua", "game.log('should not run')\n");
        // the street lamp / files / world API (Graphics Overhaul's Lamp Editor uses it): write and read a data file, a lamp list
        write(mods / "zzz-api" / "mod.json", manifest("zzz-api"));
        write(mods / "zzz-api" / "lamps" / "Nowhere.txt", "# shipped\n1 2 3\n");
        write(mods / "zzz-api" / "main.lua",
              "assert(game.files.write('data:lamps/Test.txt', '10 20 30\\n40.5 -2 7\\n'))\n"
              "local t = assert(game.files.read('data:lamps/Test.txt'))\n"
              "assert(game.files.read('lamps/Nowhere.txt') == '# shipped\\n1 2 3\\n')\n"
              "assert(game.files.write('lamps/x.txt', 'no') == nil)\n"
              "assert(game.world.district() == '')\n"
              "assert(game.world.raycast(0, 10, 0, 0, -1, 0, 50) == nil)\n"
              "assert(game.camera.view() == nil)\n"
              "local list = {}\n"
              "for x, y, z in t:gmatch('(%S+) (%S+) (%S+)') do list[#list + 1] = {tonumber(x), tonumber(y), tonumber(z)} end\n"
              "game.renderer.set_lamps({{1, 2, 3}, {4, 5, 6, 0, -2, 0}, {7, 8, 9, 2}, {1, 1, 1, 1, 0, 0, 0.5}})\n"
              "local a = game.renderer.lamps()\n"
              "assert(#a == 4 and #a[1] == 3 and a[2][4] == 2 and #a[3] == 6 and a[3][5] == -1 and a[4][7] == 0.5)\n"
              "game.renderer.set_lamps(list)\n"
              "assert(#game.renderer.lamps() == 2 and game.renderer.lamps()[2][1] == 40.5)\n"
              "game.renderer.set_lamp_cursor(1, 2, 3)\n"
              "game.log('lamp api ok')\n");

        std::vector<fs::path> imported_logos;
        modding::ModManager mm(mods, priv);
        mm.set_host({[] { return false; }, [&](const fs::path& p) { imported_logos.push_back(p); return true; }});
        mm.load_all();
        for (const auto& line : mm.take_log()) std::cout << "    " << line << '\n';
        const auto info = [&](const std::string& id) -> const modding::ModInfo& {
            for (const auto& m : mm.mods()) if (m.id == id) return m;
            throw std::runtime_error("no mod " + id);
        };
        check(info("hud-colours").loaded && info("graphics-overhaul").loaded && info("custom-logos").loaded, "the three bundled mods load");
        check(!mm.regular_board_catch_aim_required(), "the regular board catch is stock without an opting-in mod");
        {
            const auto lamps = render::host_lamps();
            check(info("zzz-api").loaded && lamps && lamps->heads.size() == 2 && lamps->lights.size() == 2 && render::host_lamp_cursor().has_value() &&
                      read(priv / "mod-data" / "zzz-api" / "lamps" / "Test.txt") == "10 20 30\n40.5 -2 7\n",
                  "the lamp API: files.write / read (data: only for writing), set_lamps, lamps, set_lamp_cursor, world / camera without a map: " +
                      info("zzz-api").error);
            mm.set_enabled("zzz-api", false);
            mm.frame(0.0, {});
            check(!render::host_lamps() && !render::host_lamp_cursor(), "switching it off drops its lamp list and cursor");
        }
        check(!info("bad-sandbox").loaded && info("bad-sandbox").error.find("io") != std::string::npos, "a mod using io is stopped (no io in the sandbox): " + info("bad-sandbox").error);
        check(!info("runaway").loaded && info("runaway").error.find("too long") != std::string::npos, "an endless loop is stopped by the instruction budget");
        check(!info("needs-api-9").loaded && info("needs-api-9").error.find("newer") != std::string::npos, "a mod for a newer API is listed but not run");
        check(assets::local_cas_graphics_enabled() && assets::host_graphics().mouse_lock, "Custom Logos turns on the picker and the mouse lock");
        check(assets::apt_hud_palette() == assets::AptHudPalette{}, "HUD Colours starts at Retail (nothing stored yet)");

        // ---- the front end
        viewer::host::PauseMenuOptions o;
        o.crossbar_mode = "FreePlay";
        // the game files from SETUP.cmd\'s "skate 3 files" (your ISO + TU3): db.big and the crossbar image mapped from default.xex + TU3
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
        auto pump = [&] { mm.frame(1. / 60., {}); for (const auto& line : mm.take_log()) std::cout << "    " << line << '\n'; };

        // Mods' submenu rows: Enabled, the mod's own rows, Version (the author is text under it). The Mods list is sorted by id: bad-sandbox 0,
        // custom-logos 1, graphics-overhaul 2, hud-colours 3, needs-api-9 4, runaway 5.
        auto open_mod = [&](int index) { open_entry(3); for (int k = 0; k < index; ++k) press(assets::FeInput::down); press(assets::FeInput::select); tick(90); };
        auto count = [&](std::u16string_view w) { int n = 0; for (const auto& t : shown()) if (t == w) ++n; return n; };
        constexpr int kOwnRows = 1; // Enabled (Version is the last row)

        host->open_screen("GameSettings");
        tick(120);
        print_shown("in Game Settings");
        check(has(u"Mods") && !has(u"HUD Settings") && !has(u"Renderer Settings"), "Game Settings lists Mods after Video Settings (the mods' settings are inside it)");

        open_entry(3);
        print_shown("in Mods");
        check(has(u"HUD Colours") && has(u"Graphics Overhaul") && has(u"Custom Logos"), "Mods lists the installed mods by name");
        check(has(u"needs-api-9 (Needs update)") && has(u"runaway (Error)"), "Mods shows the broken and too-new mods' state in their names");

        open_mod(3);
        print_shown("in HUD Colours");
        check(has(u"Enabled") && has(u"Version") && has(u"1.0.0") && has(u"HUD Text Colour") && has(u"HUD Glow Strength"),
              "selecting HUD Colours opens its submenu: Enabled, its settings, Version");
        check(!has(u"Author") && has(u"By Skate 3 Community Edition"), "the author is plain text at the bottom (By ...), not a setting");
        for (int k = 0; k < kOwnRows; ++k) press(assets::FeInput::down);
        press(assets::FeInput::right);
        check(assets::apt_hud_palette().text == 0xFFFFFF, "Right on HUD Text Colour picks White (game.hud.set_colours)");
        check(read(priv / "mod-data" / "hud-colours" / "storage.txt").find("text\tn:2") != std::string::npos, "the choice is in the mod's storage");
        tick(30);
        check(has(u"White"), "the row shows White at once");

        open_mod(2);
        print_shown("in Graphics Overhaul");
        check(has(u"Enabled") && has(u"Dynamic Lighting") && has(u"Live Reflections") && has(u"Sky & Fog") && has(u"Night Lights") &&
                  has(u"Lamp Editor") && has(u"Version") && has(u"By Skate 3 Community Edition") && !has(u"Sky Brightness"),
              "Graphics Overhaul's page: the main switches and its submenus (Sky & Fog, Night Lights, Lamp Editor; their rows are not on it)");
        check(assets::host_graphics().fog == 1 && assets::host_graphics().light_bloom == 1.f,
              "the defaults reach the engine: Fog Light, Light Bloom On");
        std::vector<skate3::render::UiVertex> graphics_vertices;
        std::vector<skate3::render::UiBatch> graphics_batches;
        options->render(graphics_vertices, graphics_batches);
        check(!graphics_vertices.empty() && std::all_of(graphics_vertices.begin(), graphics_vertices.end(), [](const auto& v) {
            return std::abs(v.position[1]) <= 0.95f;
        }), "Graphics Overhaul's full panel fits within the viewport");
        for (int k = 0; k < kOwnRows; ++k) press(assets::FeInput::down);
        const int on_before = count(u"On");
        press(assets::FeInput::right);
        check(assets::host_graphics().dynamic_lighting, "Right on Dynamic Lighting turns it on (game.renderer.set_lighting)");
        check(count(u"On") == on_before + 1, "the toggle shows On at once");
        press(assets::FeInput::left);
        check(!assets::host_graphics().dynamic_lighting && count(u"On") == on_before, "Left turns it off again, and it shows Off");
        for (int k = 0; k < 3; ++k) press(assets::FeInput::down); // Sky & Fog (a submenu row)
        press(assets::FeInput::select);
        tick(90);
        print_shown("in Graphics Overhaul > Sky & Fog");
        check(has(u"Sky Rotation") && has(u"Sky Brightness") && has(u"Fog") && has(u"Light") && !has(u"Dynamic Lighting"),
              "selecting Sky & Fog opens its own page (type = \"submenu\")");
        for (int k = 0; k < 2; ++k) press(assets::FeInput::down); // Sky Rotation
        press(assets::FeInput::right);
        check(assets::host_graphics().sky_rotation == 15, "Sky Rotation steps 15 degrees");
        press(assets::FeInput::left);
        for (int k = 0; k < 2; ++k) press(assets::FeInput::down); // Fog
        press(assets::FeInput::right);
        check(assets::host_graphics().fog == 2 && has(u"Medium"), "Right on Fog picks Medium (game.renderer.set_lighting fog)");
        press(assets::FeInput::left);
        open_mod(2);
        for (int k = 0; k < 5; ++k) press(assets::FeInput::down); // Night Lights
        press(assets::FeInput::select);
        tick(90);
        print_shown("in Graphics Overhaul > Night Lights");
        check(has(u"Street Lamps") && has(u"Auto") && has(u"Light Bloom") && !has(u"Window Lights") && assets::host_graphics().street_lamps == 1,
              "Night Lights: Street Lamps shows Auto and reaches the engine (game.renderer.set_lighting street_lamps)");
        press(assets::FeInput::right); // Street Lamps
        check(assets::host_graphics().street_lamps == 2, "Right on Street Lamps turns them On");
        assets::host_graphics_tick();
        check(skate3::render::host_lighting().street_lamps == 2, "the renderer gets Street Lamps On");
        press(assets::FeInput::left);
        check(assets::host_graphics().street_lamps == 1, "Left goes back to Auto");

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

        // ---- Enabled: switching a mod off in its submenu
        open_mod(3);
        const int on_rows = count(u"On");
        press(assets::FeInput::right); // Enabled is the first row
        tick(10);
        check(count(u"Off") >= 1 && count(u"On") < on_rows + 1, "Right on Enabled shows Off at once");
        pump();
        tick(60);
        print_shown("in HUD Colours, switched off");
        check(assets::apt_hud_palette() == assets::AptHudPalette{}, "switching HUD Colours off puts the retail colours back");
        check(!has(u"HUD Text Colour") && has(u"Enabled"), "its settings leave the submenu (Enabled stays)");
        check(read(priv / "mods.txt").find("off hud-colours") != std::string::npos, "the choice is saved in local/mods.txt");
        press(assets::FeInput::right);
        pump();
        tick(60);
        check(assets::apt_hud_palette().text == 0xFFFFFF && has(u"HUD Text Colour"), "switching it on restores White from its storage, and its rows come back");
        mm.set_enabled("custom-logos", false);
        check(!assets::local_cas_graphics_enabled() && !assets::host_graphics().mouse_lock, "switching Custom Logos off hides the picker and frees the mouse");
        mm.set_enabled("custom-logos", true);

        // ---- installing a .zip
        const auto zip = make_zip({{"zz-test/mod.json", manifest("zz-test")},
                                   {"zz-test/main.lua", "game.settings.add_screen{id = 't', title = 'ZZ Test', rows = {{title = 'Thing', type = 'toggle', "
                                                        "get = function() return true end, set = function() end}}}\n"}});
        std::ofstream(root / "zz-test.zip", std::ios::binary).write(reinterpret_cast<const char*>(zip.data()), static_cast<std::streamsize>(zip.size()));
        check(mm.file_drop(root / "zz-test.zip"), "a dropped mod .zip installs");
        pump();
        bool zz = false;
        for (const auto& s : assets::host_settings().screens)
            if (s.key() == "core:mods/zz-test") for (const auto& r : s.rows) zz |= r.title == "Thing";
        check(info("zz-test").loaded && zz && fs::is_regular_file(mods / "zz-test" / "main.lua"), "it is unpacked into mods/zz-test and running (its row is in Mods > zz-test)");
        const auto evil = make_zip({{"mod.json", manifest("evil")}, {"../evil.lua", "x"}});
        std::ofstream(root / "evil.zip", std::ios::binary).write(reinterpret_cast<const char*>(evil.data()), static_cast<std::streamsize>(evil.size()));
        const auto refused = mm.install_zip(root / "evil.zip");
        check(!refused.ok && refused.message.find("unsafe") != std::string::npos && !fs::exists(root / "evil.lua"), "a zip with a path leaving the mod folder is refused: " + refused.message);

        // Extra zips given on the command line (e.g. the packaged mods, Deflate-compressed): each installs and runs.
        for (int k = 1; k < argc; ++k) {
            const auto r = mm.install_zip(argv[k]);
            pump();
            check(r.ok && info(r.id).loaded, std::string("installs and runs ") + argv[k] + (r.ok ? "" : ": " + r.message));
            if (r.id == "regular-board-catch") {
                check(mm.regular_board_catch_aim_required(), "the drop-in enables its regular board catch policy");
                mm.set_enabled(r.id, false);
                check(!mm.regular_board_catch_aim_required(), "disabling the drop-in restores stock behavior");
                mm.set_enabled(r.id, true);
                check(mm.regular_board_catch_aim_required(), "re-enabling the drop-in restores its policy");
            }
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
