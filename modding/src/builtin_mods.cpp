// SPDX-License-Identifier: GPL-3.0-only
// The Community Edition mods, built into the game (docs/MODDING.md, research/modding/MOD_SYSTEM.md): HUD Colours, Graphics
// Overhaul and Custom Logos, the manager that runs them, their saved settings and Game Settings > Mods.
// They were Lua scripts under mods/ until 2026-11-23; the ids, names, menus, saved keys and log lines are the same, so a
// player's settings carry over.
#include "skate3/modding/mod_manager.hpp"
#include "lamp_lists.hpp"
#include "skate3/assets/apt_renderer.hpp"
#include "skate3/assets/host_graphics.hpp"
#include "skate3/assets/host_settings.hpp"
#include "skate3/assets/local_cas_graphics.hpp"
#include "skate3/io/long_path.hpp"
#include "skate3/render/host_sky.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <sstream>
#include <utility>

namespace fs = std::filesystem;

namespace skate3::modding {
namespace {

// UTF-8 strings <-> paths (std::filesystem::u8path is deprecated in C++20 and u8string() returns std::u8string).
fs::path from_utf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
std::string to_utf8(const fs::path& p) { const auto u = p.u8string(); return std::string(u.begin(), u.end()); }
std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string read_text(const fs::path& p) {
    io::ifstream f(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}
// "hdr" for "C:/skies/Dusk.HDR" (the characters after the last dot, when they are all letters or digits).
std::string extension_of(const fs::path& p) {
    const std::string name = lower(to_utf8(p));
    const auto dot = name.find_last_of('.');
    if (dot == std::string::npos || dot + 1 == name.size()) return {};
    const std::string ext = name.substr(dot + 1);
    for (const char c : ext) if (!std::isalnum(static_cast<unsigned char>(c))) return {};
    return ext;
}
std::string number_text(double v) { // a number as the saved lists write it ("%.14g": 0.5, 2)
    char text[40];
    std::snprintf(text, sizeof text, "%.14g", v);
    return text;
}

// XInput buttons (ModPad::buttons).
constexpr std::uint16_t kBack = 0x0020, kLeftStick = 0x0040, kRightStick = 0x0080, kLeftBumper = 0x0100, kA = 0x1000,
                        kX = 0x4000, kY = 0x8000;

// ---- a mod's saved values: local/mod-data/<id>/storage.txt, one "key<TAB>s:text" / "n:number" / "b:0|1" per line
struct Storage {
    fs::path file;
    std::map<std::string, std::string> values;
    void load() {
        values.clear();
        io::ifstream f(file);
        for (std::string line; std::getline(f, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const auto tab = line.find('\t');
            if (tab == std::string::npos || line.size() < tab + 3) continue;
            values[line.substr(0, tab)] = line.substr(tab + 1);
        }
    }
    void save() const {
        std::error_code ec;
        io::create_directories(file.parent_path(), ec);
        io::ofstream f(file);
        for (const auto& [k, v] : values) f << k << '\t' << v << '\n';
    }
    const std::string* find(const std::string& key, char type) const {
        const auto it = values.find(key);
        return it != values.end() && it->second.size() >= 2 && it->second[0] == type && it->second[1] == ':' ? &it->second : nullptr;
    }
    bool flag(const std::string& key, bool fallback) const { const auto* v = find(key, 'b'); return v ? v->size() > 2 && (*v)[2] == '1' : fallback; }
    double number(const std::string& key, double fallback) const { const auto* v = find(key, 'n'); return v ? std::strtod(v->c_str() + 2, nullptr) : fallback; }
    std::string text(const std::string& key, const std::string& fallback) const { const auto* v = find(key, 's'); return v ? v->substr(2) : fallback; }
    void set(const std::string& key, bool v) { values[key] = std::string("b:") + (v ? "1" : "0"); }
    void set(const std::string& key, double v) { std::ostringstream o; o.precision(17); o << v; values[key] = "n:" + o.str(); }
    void set(const std::string& key, const std::string& v) { values[key] = "s:" + v; }
};

// What a running mod sees of the game.
struct Context {
    ModHost host;
    ModPad pad, previous_pad;
    std::vector<std::string> log;
    bool down(std::uint16_t bit) const { return (pad.buttons & bit) != 0; }
    bool pressed(std::uint16_t bit) const { return (pad.buttons & bit) != 0 && (previous_pad.buttons & bit) == 0; }
};

// One built-in mod: what it is, and what it does while it is switched on.
class Mod {
public:
    virtual ~Mod() = default;
    Context* game = nullptr;
    std::string id;
    fs::path data_dir; // local/mod-data/<id>
    Storage storage;
    std::vector<assets::HostSettingsScreen> screens;  // shown under Game Settings > Mods > this mod
    std::vector<assets::HostSettingRow> control_rows; // appended to Control Settings
    virtual void start() = 0;                          // reads the saved settings, applies them and builds the rows
    virtual void stop() = 0;                           // undoes what it changed in the engine: back to retail
    virtual void frame(double) {}
    virtual bool file_drop(const fs::path&) { return false; } // true when the mod took the file

protected:
    void say(const std::string& text) { game->log.push_back("MOD " + id + ": " + text); }
    // The game's own widgets: an On / Off selector, a selector over names (1-based index), a 0..100 % slider, a row that opens a page.
    static assets::HostSettingRow toggle_row(std::string title, std::function<bool()> get, std::function<void(bool)> set) {
        assets::HostSettingRow row;
        row.title = std::move(title);
        row.text = [get] { return std::string(get() ? "On" : "Off"); };
        row.number = [] { return 0; };
        row.change = [get, set](int) { set(!get()); };
        return row;
    }
    static assets::HostSettingRow selector_row(std::string title, std::function<std::vector<std::string>()> values, std::function<int()> get,
                                               std::function<void(int)> set) {
        assets::HostSettingRow row;
        row.title = std::move(title);
        row.text = [values, get]() -> std::string {
            const auto v = values();
            const int i = get();
            return i >= 1 && i <= static_cast<int>(v.size()) ? v[static_cast<std::size_t>(i - 1)] : std::string();
        };
        row.number = [] { return 0; };
        row.change = [values, get, set](int direction) {
            const int n = static_cast<int>(values().size());
            if (n > 0) set(((get() - 1 + direction) % n + n) % n + 1);
        };
        return row;
    }
    static assets::HostSettingRow slider_row(std::string title, double min, double max, double step, std::function<double()> get,
                                             std::function<void(double)> set) {
        assets::HostSettingRow row;
        row.title = std::move(title);
        row.slider = true;
        row.text = [] { return std::string(); };
        row.number = [min, max, get] { return static_cast<int>(std::lround((get() - min) / (max - min) * 10.0)); };
        row.change = [min, max, step, get, set](int direction) { set(std::clamp(get() + step * direction, min, max)); };
        return row;
    }
    assets::HostSettingRow submenu_row(std::string title, const std::string& screen) const {
        assets::HostSettingRow row;
        row.title = std::move(title);
        row.opens = "core:mods/" + id + "." + screen;
        return row;
    }
    static assets::HostSettingsScreen screen(std::string screen_id, std::string title, std::vector<assets::HostSettingRow> rows) {
        assets::HostSettingsScreen s;
        s.id = std::move(screen_id);
        s.title = std::move(title);
        s.rows = std::move(rows);
        return s;
    }
};

// ==== HUD Colours ==== recolours the HUD and every menu. The game draws them in one family of blues; the palette swaps that blue
// for any colour while keeping each shade's lightness (assets::set_apt_hud_palette). -1 = the game's own colour.
class HudColours final : public Mod {
    struct Swatch { const char* name; std::int64_t colour; };
    static constexpr Swatch kSwatches[] = {
        {"Retail", -1},        {"White", 0xFFFFFF},  {"Silver", 0xB8C0CC}, {"Red", 0xFF2D2D},      {"Crimson", 0xC8102E},
        {"Orange", 0xFF8A1F},  {"Gold", 0xFFC425},   {"Yellow", 0xFFF03A}, {"Lime", 0xA8FF2E},     {"Green", 0x2EE85A},
        {"Mint", 0x4DFFC3},    {"Teal", 0x16C2B0},   {"Cyan", 0x2EF2FF},   {"Sky Blue", 0x4AB2FF}, {"Blue", 0x2E5BFF},
        {"Indigo", 0x5B3DF5},  {"Purple", 0x9B3DFF}, {"Violet", 0xD24DFF}, {"Magenta", 0xFF2EE6},  {"Pink", 0xFF7AC2},
        {"Black", 0x000000},
    };
    static constexpr int kCount = static_cast<int>(std::size(kSwatches));
    int text_ = 1, glow_ = 1; // 1-based swatch numbers
    double strength_ = 10;    // 0..10, 10 = the game's own glow

    void apply() const {
        assets::AptHudPalette p;
        p.text = kSwatches[text_ - 1].colour;
        p.glow = kSwatches[glow_ - 1].colour;
        p.glow_strength = static_cast<int>(strength_);
        assets::set_apt_hud_palette(p);
    }
    static std::vector<std::string> names() {
        std::vector<std::string> out;
        for (const auto& s : kSwatches) out.emplace_back(s.name);
        return out;
    }

public:
    void start() override {
        const auto swatch = [](double v) { const int i = static_cast<int>(v); return i >= 1 && i <= kCount && static_cast<double>(i) == v ? i : 1; };
        text_ = swatch(storage.number("text", 1));
        glow_ = swatch(storage.number("glow", 1));
        strength_ = storage.number("glow_strength", 10);
        apply();
        screens.push_back(screen("hud", "HUD Settings", {
            selector_row("HUD Text Colour", names, [this] { return text_; },
                         [this](int i) { text_ = i; storage.set("text", static_cast<double>(i)); storage.save(); apply(); }),
            selector_row("HUD Glow Colour", names, [this] { return glow_; },
                         [this](int i) { glow_ = i; storage.set("glow", static_cast<double>(i)); storage.save(); apply(); }),
            slider_row("HUD Glow Strength", 0, 10, 1, [this] { return strength_; },
                       [this](double n) { strength_ = n; storage.set("glow_strength", n); storage.save(); apply(); }),
        }));
    }
    void stop() override { assets::set_apt_hud_palette({}); }
};

// ==== Custom Logos ==== your own graphics in Edit Skater.
//  * Turns on the Custom Logos picker (Edit Skater > Merchandise > Add Team Logo > Custom Logos). X deletes a graphic, Y toggles
//    Unlimited scaling.
//  * PNG, JPEG or MP4 files dropped on the game window while Edit Skater is open are added to Custom Logos.
//  * Control Settings > Mouse Lock: click in the game to keep the cursor inside it (Alt+Tab releases it).
class CustomLogos final : public Mod {
    bool mouse_lock_ = true;
    static void set_mouse_lock(bool on) {
        auto g = assets::host_graphics();
        g.mouse_lock = on;
        assets::set_host_graphics(g);
    }

public:
    void start() override {
        assets::set_local_cas_graphics_enabled(true);
        mouse_lock_ = storage.flag("mouse_lock", true);
        set_mouse_lock(mouse_lock_);
        control_rows.push_back(toggle_row("Mouse Lock", [this] { return mouse_lock_; }, [this](bool on) {
            mouse_lock_ = on;
            storage.set("mouse_lock", on);
            storage.save();
            set_mouse_lock(on);
        }));
    }
    void stop() override {
        assets::set_local_cas_graphics_enabled(false);
        set_mouse_lock(false);
    }
    bool file_drop(const fs::path& path) override {
        const std::string ext = extension_of(path);
        if (ext != "png" && ext != "jpg" && ext != "jpeg" && ext != "mp4") return false;
        if (!(game->host.cas_open && game->host.cas_open())) {
            say("open Edit Skater to add " + to_utf8(path) + " to Custom Logos");
            return true;
        }
        if (!(game->host.cas_import_logo && game->host.cas_import_logo(path)))
            say("could not add " + to_utf8(path) + " (a PNG / JPEG up to 4096 x 4096 and 32 MiB, an MP4 up to 128 MiB, at most 128 graphics)");
        return true;
    }
};

// ==== Graphics Overhaul ==== dynamic lighting, dynamic shadows, custom HDRI skies, street lamps and a debug camera.
//  * Game Settings > Mods > Graphics Overhaul: Dynamic Lighting, Dynamic Shadows, Live Reflections, Subsurface Skin (the skater's
//    skin scatters light: a soft, red-tinged terminator and a glow through thin edges lit from behind), and three pages:
//      Sky & Fog     Sky, Sky Lighting, Sky Rotation, Sky Brightness, Fog
//      Night Lights  Street Lamps (Auto: lit when a custom sky is dark; On; Off), Lamp Brightness, Light Bloom
//      Lamp Editor   Lamp Editor, Lamp Size
//  * Control Settings > Debug Camera: when On, clicking both sticks together (or F2) flies the free camera (TU3's Manual Cam).
//  * An .hdr or .exr panorama dropped on the game window is copied into local/mod-data/graphics-overhaul/skies and shown at once.
//  * Street lamp lists per district: the game finds street lamps by shape when a map loads; a list replaces them. The player's own
//    (local/mod-data/graphics-overhaul/lamps/<District>.txt, written by the Lamp Editor) wins over the one built into the game
//    (modding/data/lamps/<District>.txt). A list is one light per line: "x y z" a lamp (world metres, the light just under the
//    lamp's head, shining all round), or "x y z dx dy dz" a spotlight shining along (dx, dy, dz) (a 35 degree cone, about 70 m);
//    either may end with a size (0.5 Small, 1 Medium (the default), 2 Large: the reach x size, the strength x size^2); "#"
//    starts a comment; a file whose only content is "auto" means "use the detected lamps".
//  * Lamp Editor: lamps are lit and, while the debug camera flies, a small glowing cursor shows where the camera looks. The
//    editor's buttons work only then, on the buttons the Manual Cam leaves free (it uses the sticks, the D-pad for height /
//    zoom, RT for speed and B to drop the skater):
//      A          adds a lamp at the cursor
//      X          removes the light nearest the cursor (within 3 m), or cancels a spotlight being placed
//      Y          a spotlight in two steps: aim at the light and press Y (it is fixed there), then aim where its beam should
//                 land (the beam follows the cursor) and press Y again
//      LB         cycles Lamp Size (Small / Medium / Large) for the lights you add
//      Back + X   throws this district's list away (back to the detected lamps)
//    Every change is saved at once.
class GraphicsOverhaul final : public Mod {
    // One light of a list: 3 numbers a lamp, 4 a lamp and its size, 6 a spotlight, 7 a spotlight and its size.
    struct Light {
        std::array<double, 7> v{};
        int n = 3;
        double size() const { return n == 4 ? v[3] : n == 7 ? v[6] : 1.0; }
    };
    using Point = std::array<double, 3>;
    using Lights = std::vector<Light>;

    struct Settings {
        bool lighting = false, shadows = true, sky_lighting = true, debug_camera = false, reflections = true;
        bool skin = true;            // Subsurface Skin: the skater's skin scatters light (map.frag host_skin_scatter)
        bool neon = true;            // Neon Indicators: the location ribbons (challenge arrows) as glowing tubes (ribbon_tube.vert)
        std::string sky;             // a file in skies/, "" = the game's sky
        double rotation = 0;         // degrees
        double brightness = 0;       // -8..2 stops, 0 = automatic
        std::string lamps = "auto";  // "auto", "on" or "off"
        double lamp_level = 5;       // 0..10, 5 = the default light (0 = dark lamps that still glow)
        bool lamp_editor = false;    // not saved: off at every start
        int lamp_size = 2;           // the Lamp Editor's size for new lights: 1 Small, 2 Medium, 3 Large
        std::string fog = "light";   // "off", "light", "medium" or "heavy"
        double bloom = 5;            // the halo around lit lamps at night: 0 (off) .. 10, 5 = the default
    } cfg_;
    static constexpr double kLampSizes[] = {0.5, 1.0, 2.0};
    static constexpr const char* kLampSizeNames[] = {"Small", "Medium", "Large"};
    static constexpr const char* kLampModes[] = {"auto", "on", "off"};
    static constexpr const char* kFogModes[] = {"off", "light", "medium", "heavy"};

    std::optional<std::string> district_; // the map the lamps below belong to (nullopt: not looked at yet)
    std::optional<Lights> lamps_;         // this district's list, nullopt = the detected lamps
    std::optional<Point> cursor_;         // where the camera looks (the editor's cursor)
    std::optional<Point> spot_from_;      // a spotlight being placed: its position (the first Y)
    bool editor_was_on_ = false;
    double check_clock_ = 0;

    void save() {
        storage.set("dynamic_lighting", cfg_.lighting); storage.set("dynamic_shadows", cfg_.shadows); storage.set("sky", cfg_.sky);
        storage.set("sky_lighting", cfg_.sky_lighting); storage.set("sky_rotation", cfg_.rotation); storage.set("sky_brightness", cfg_.brightness);
        storage.set("debug_camera", cfg_.debug_camera);
        storage.set("street_lamps", cfg_.lamps); storage.set("lamp_brightness", cfg_.lamp_level); storage.set("live_reflections", cfg_.reflections);
        storage.set("lamp_size", static_cast<double>(cfg_.lamp_size));
        storage.set("fog", cfg_.fog); storage.set("bloom_level", cfg_.bloom);
        storage.set("subsurface_skin", cfg_.skin);
        storage.set("neon_indicators", cfg_.neon);
        storage.save();
    }
    template <std::size_t N> static int index_of(const char* const (&names)[N], const std::string& value, int fallback) {
        for (std::size_t i = 0; i < N; ++i) if (value == names[i]) return static_cast<int>(i);
        return fallback;
    }
    void apply() const {
        auto g = assets::host_graphics();
        g.dynamic_lighting = cfg_.lighting;
        g.dynamic_shadows = cfg_.shadows;
        g.sky_lighting = cfg_.sky_lighting;
        g.live_reflections = cfg_.reflections;
        g.subsurface_skin = cfg_.skin;
        g.neon_indicators = cfg_.neon;
        g.light_bloom = static_cast<float>(std::clamp(cfg_.bloom / 5.0, 0.0, 2.0));
        g.fog = index_of(kFogModes, cfg_.fog, g.fog);
        const int mode = cfg_.lamp_editor ? 1 : index_of(kLampModes, cfg_.lamps, 0); // kLampModes order -> street_lamps 1 auto, 2 on, 0 off
        g.street_lamps = mode == 0 ? 1 : mode == 1 ? 2 : 0;
        g.lamp_brightness = static_cast<float>(std::clamp(cfg_.lamp_level / 5.0, 0.0, 4.0));
        const fs::path sky = cfg_.sky.empty() ? fs::path{} : data_dir / "skies" / from_utf8(cfg_.sky);
        if (!sky.empty() && assets::is_custom_sky_file(sky)) g.sky = to_utf8(sky);
        else g.sky.clear();
        g.sky_rotation = static_cast<int>(std::lround(cfg_.rotation));
        g.sky_brightness = std::clamp(static_cast<int>(std::lround(cfg_.brightness)), -10, 4);
        g.debug_camera = cfg_.debug_camera || cfg_.lamp_editor;
        assets::set_host_graphics(g);
    }

    // ---- skies: the .hdr / .exr files in the mod's data folder
    std::vector<std::string> sky_files() const {
        std::vector<std::string> names;
        std::error_code ec;
        for (io::directory_iterator it(data_dir / "skies", ec), end; !ec && it != end; it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            const auto ext = lower(it->path().extension().string());
            if (ext == ".hdr" || ext == ".exr") names.push_back(to_utf8(it->path().filename()));
        }
        std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return lower(a) < lower(b); });
        return names;
    }
    // What the Sky row shows for a file: its name without the extension, underscores as spaces, shortened.
    static std::string label(std::string name) {
        if (const auto dot = name.find_last_of('.'); dot != std::string::npos && dot + 1 < name.size()) name.erase(dot);
        std::replace(name.begin(), name.end(), '_', ' ');
        if (name.size() > 18) name = name.substr(0, 16) + "...";
        return name;
    }
    // Keeps a copy of a dropped sky in skies/ (a file that is already there, byte for byte, is reused). Its name there, or why not.
    std::optional<std::string> import_sky(const fs::path& src, std::string& error) const {
        const fs::path dir = data_dir / "skies";
        std::error_code ec;
        if (!io::is_regular_file(src, ec) || io::file_size(src, ec) > (1ull << 30)) { error = "not a file (or over 1 GiB)"; return std::nullopt; }
        io::create_directories(dir, ec);
        std::string stem;
        for (const char c : to_utf8(src.stem()))
            stem += (std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '-' || c == '_' || c == '.' || c == '(' || c == ')' ||
                     static_cast<unsigned char>(c) >= 0x80) ? c : '_';
        if (stem.empty()) stem = "file";
        const std::string ext = lower(to_utf8(src.extension()));
        std::string name = stem + ext;
        for (int k = 2; io::exists(dir / from_utf8(name), ec); ++k) {
            if (io::file_size(dir / from_utf8(name), ec) == io::file_size(src, ec) && read_text(dir / from_utf8(name)) == read_text(src)) break; // already there
            name = stem + " (" + std::to_string(k) + ")" + ext;
            if (k > 999) { error = "no free name"; return std::nullopt; }
        }
        ec.clear();
        if (!io::exists(dir / from_utf8(name), ec)) { ec.clear(); io::copy_file(src, dir / from_utf8(name), ec); }
        if (ec) { error = ec.message(); return std::nullopt; }
        return name;
    }

    // ---- street lamp lists
    static std::optional<Lights> parse_lamps(const std::string& text) {
        Lights list;
        bool automatic = false;
        std::istringstream in(text);
        for (std::string line; std::getline(in, line);) {
            if (const auto hash = line.find('#'); hash != std::string::npos) line.erase(hash);
            std::istringstream words(line);
            std::vector<double> n;
            std::string word, only;
            int count = 0;
            while (words >> word) {
                if (++count == 1) only = word;
                char* end = nullptr;
                const double value = std::strtod(word.c_str(), &end);
                if (end != word.c_str() && *end == '\0') n.push_back(value);
            }
            if (count == 1 && only == "auto") { automatic = true; continue; }
            if (n.size() == 3 || n.size() == 4 || n.size() == 6 || n.size() == 7) {
                Light light;
                light.n = static_cast<int>(n.size());
                std::copy(n.begin(), n.end(), light.v.begin());
                list.push_back(light);
            }
        }
        if (automatic) return std::nullopt;
        return list;
    }
    fs::path lamp_file(const std::string& district) const { return data_dir / "lamps" / from_utf8(district + ".txt"); }
    // The list for a district: the player's own file, else the one built into the game.
    static std::optional<std::string> builtin_lamps(const std::string& district) {
        for (unsigned i = 0; i < data::lamp_list_count; ++i) {
            const auto& list = data::lamp_lists[i];
            if (lower(list.district) != lower(district)) continue;
            std::string text;
            for (unsigned k = 0; k < list.count; ++k) { text += list.lines[k]; text += '\n'; }
            return text;
        }
        return std::nullopt;
    }
    // Hands a list to the renderer (nullopt: back to the detected lamps).
    static void show_lamps(const std::optional<Lights>& list) {
        if (!list) { render::set_host_lamp_override(nullptr); return; }
        const auto detected = render::host_detected_lamps();
        auto lamps = std::make_shared<render::HostLamps>();
        lamps->district = detected ? detected->district : std::string();
        for (const auto& light : *list) {
            std::array<float, 7> p{};
            for (int k = 0; k < light.n; ++k) p[static_cast<std::size_t>(k)] = static_cast<float>(light.v[static_cast<std::size_t>(k)]);
            const float size = std::clamp(static_cast<float>(light.size()), 0.1f, 4.f);
            if (light.n >= 6) {
                const float len = std::sqrt(p[3] * p[3] + p[4] * p[4] + p[5] * p[5]);
                if (len < 1e-6f) continue; // a spotlight with no direction
                for (std::size_t k = 3; k < 6; ++k) p[k] /= len;
                p[6] = size;
                lamps->spots.push_back(p);
            } else {
                lamps->heads.push_back({p[0], p[1], p[2]});
                lamps->head_sizes.push_back(size);
            }
        }
        lamps->lights = render::group_lamp_heads(lamps->heads, lamps->head_sizes, &lamps->light_sizes);
        render::set_host_lamp_override(std::move(lamps));
    }
    // The lights in use (the list, else the detected lamps): the lamps, then the spotlights.
    static Lights active_lamps() {
        Lights out;
        const auto lamps = render::host_lamps();
        if (!lamps) return out;
        for (std::size_t i = 0; i < lamps->heads.size(); ++i) {
            Light light;
            for (std::size_t k = 0; k < 3; ++k) light.v[k] = lamps->heads[i][k];
            const float size = i < lamps->head_sizes.size() ? lamps->head_sizes[i] : 1.f;
            if (size != 1.f) { light.v[3] = size; light.n = 4; }
            out.push_back(light);
        }
        for (const auto& spot : lamps->spots) {
            Light light;
            for (std::size_t k = 0; k < 6; ++k) light.v[k] = spot[k];
            light.n = 6;
            if (spot[6] != 1.f) { light.v[6] = spot[6]; light.n = 7; }
            out.push_back(light);
        }
        return out;
    }
    void load_lamps(const std::string& district) {
        std::optional<std::string> text;
        std::error_code ec;
        if (const auto own = lamp_file(district); io::is_regular_file(own, ec) && io::file_size(own, ec) <= (4u << 20)) text = read_text(own);
        if (!text) text = builtin_lamps(district);
        lamps_ = text ? parse_lamps(*text) : std::nullopt;
        show_lamps(lamps_);
        if (lamps_) say("street lamps for " + district + ": " + std::to_string(lamps_->size()) + " from the lamp list");
    }
    void save_lamps() {
        const std::string& district = district_ ? *district_ : std::string();
        std::string out;
        if (lamps_) {
            out = "# Street lamp lights for " + district + " (Graphics Overhaul Lamp Editor): x y z per line\n";
            for (const auto& p : *lamps_) {
                char line[160];
                if (p.n >= 6) std::snprintf(line, sizeof line, "%.2f %.2f %.2f %.3f %.3f %.3f", p.v[0], p.v[1], p.v[2], p.v[3], p.v[4], p.v[5]);
                else std::snprintf(line, sizeof line, "%.2f %.2f %.2f", p.v[0], p.v[1], p.v[2]);
                out += line;
                if (p.size() != 1.0) out += " " + number_text(p.size());
                out += '\n';
            }
        } else out = "auto\n";
        std::error_code ec;
        io::create_directories(lamp_file(district).parent_path(), ec);
        io::ofstream file(lamp_file(district), std::ios::binary | std::ios::trunc);
        file.write(out.data(), static_cast<std::streamsize>(out.size()));
        show_lamps(lamps_);
    }
    static std::optional<std::size_t> nearest(const Lights& list, const Point& p, double within) {
        std::optional<std::size_t> best;
        double best_d = within * within;
        for (std::size_t i = 0; i < list.size(); ++i) {
            const double dx = list[i].v[0] - p[0], dy = list[i].v[1] - p[1], dz = list[i].v[2] - p[2];
            const double d2 = dx * dx + dy * dy + dz * dz;
            if (d2 < best_d) { best = i; best_d = d2; }
        }
        return best;
    }
    static std::optional<Light> spot_entry(const Point& from, const Point& to, double size) {
        const double dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2];
        if (dx * dx + dy * dy + dz * dz < 0.01) return std::nullopt;
        Light e;
        e.v = {from[0], from[1], from[2], dx, dy, dz, 0.0};
        e.n = 6;
        if (size != 1.0) { e.v[6] = size; e.n = 7; }
        return e;
    }
    static void show_cursor(const std::optional<Point>& at, double size) {
        if (!at) { render::set_host_lamp_cursor(std::nullopt); return; }
        render::set_host_lamp_cursor(std::array<float, 4>{static_cast<float>((*at)[0]), static_cast<float>((*at)[1]), static_cast<float>((*at)[2]),
                                                          std::clamp(static_cast<float>(size), 0.1f, 4.f)});
    }
    double lamp_size() const { return cfg_.lamp_size >= 1 && cfg_.lamp_size <= 3 ? kLampSizes[cfg_.lamp_size - 1] : 1.0; }

    void editor_frame() {
        const std::string& district = *district_;
        if (!assets::debug_camera_active()) { // the editor works in the debug camera only (its buttons are skate moves otherwise)
            if (cursor_ || spot_from_) {
                cursor_.reset();
                spot_from_.reset();
                show_cursor(std::nullopt, 1.0);
                show_lamps(lamps_);
            }
            return;
        }
        cursor_.reset();
        if (const auto view = game->host.camera_view ? game->host.camera_view() : std::nullopt; view) {
            std::array<float, 3> origin{(*view)[0], (*view)[1], (*view)[2]}, direction{(*view)[3], (*view)[4], (*view)[5]};
            const float len = std::sqrt(direction[0] * direction[0] + direction[1] * direction[1] + direction[2] * direction[2]);
            if (len >= 1e-6f) {
                for (float& c : direction) c /= len;
                // With no surface under the crosshair, keep a cursor in front of the camera for lamps placed in the air.
                const auto hit = game->host.raycast ? game->host.raycast(origin, direction, 150.f) : std::nullopt;
                Point at{};
                for (int i = 0; i < 3; ++i)
                    at[i] = hit ? (*hit)[i] - direction[i] * 0.25 : origin[i] + direction[i] * 6.0;
                cursor_ = at;
            }
        }
        const double size = lamp_size();
        show_cursor(cursor_, size);
        const auto start = [&] { if (!lamps_) lamps_ = active_lamps(); }; // the first edit starts from what is lit
        if (spot_from_ && cursor_) { // the spotlight being placed: shown aimed at the cursor
            Lights preview = lamps_ ? *lamps_ : active_lamps();
            if (const auto e = spot_entry(*spot_from_, *cursor_, size)) preview.push_back(*e);
            show_lamps(preview);
        }
        if (game->down(kBack) && game->pressed(kX)) {
            lamps_.reset();
            spot_from_.reset();
            save_lamps();
            say("lamp list for " + district + " cleared: the detected lamps are back");
        } else if (game->pressed(kY) && cursor_) {
            if (!spot_from_) {
                spot_from_ = cursor_;
                say("spotlight fixed here: aim where its beam should land and press Y again");
            } else if (const auto e = spot_entry(*spot_from_, *cursor_, size)) {
                start();
                lamps_->push_back(*e);
                spot_from_.reset();
                save_lamps();
                say("spotlight added (" + std::to_string(lamps_->size()) + " lights in " + district + ")");
            }
        } else if (game->pressed(kX)) {
            if (spot_from_) {
                spot_from_.reset();
                show_lamps(lamps_);
                say("spotlight cancelled");
            } else if (cursor_) {
                start();
                if (const auto i = nearest(*lamps_, *cursor_, 3)) {
                    lamps_->erase(lamps_->begin() + static_cast<std::ptrdiff_t>(*i));
                    save_lamps();
                    say("light removed (" + std::to_string(lamps_->size()) + " left in " + district + ")");
                }
            }
        } else if (game->pressed(kA) && cursor_) {
            start();
            Light lamp;
            lamp.v = {(*cursor_)[0], (*cursor_)[1], (*cursor_)[2], 0.0, 0.0, 0.0, 0.0};
            if (size != 1.0) { lamp.v[3] = size; lamp.n = 4; }
            lamps_->push_back(lamp);
            save_lamps();
            char text[160];
            std::snprintf(text, sizeof text, "lamp added at %.1f %.1f %.1f (%d in %s)", (*cursor_)[0], (*cursor_)[1], (*cursor_)[2],
                          static_cast<int>(lamps_->size()), district.c_str());
            say(text);
        } else if (game->pressed(kLeftBumper)) {
            cfg_.lamp_size = cfg_.lamp_size % 3 + 1;
            save();
            say(std::string("lamp size: ") + kLampSizeNames[cfg_.lamp_size - 1]);
        }
    }

    assets::HostSettingRow toggle(std::string title, bool Settings::*field) {
        return toggle_row(std::move(title), [this, field] { return cfg_.*field; }, [this, field](bool on) { cfg_.*field = on; save(); apply(); });
    }
    template <std::size_t N>
    assets::HostSettingRow mode_row(std::string title, std::string Settings::*field, const char* const (&modes)[N], std::vector<std::string> names) {
        const char* const* list = modes;
        return selector_row(std::move(title), [names] { return names; },
                            [this, field, list] { for (std::size_t i = 0; i < N; ++i) if (cfg_.*field == list[i]) return static_cast<int>(i) + 1; return 1; },
                            [this, field, list](int i) { if (i >= 1 && i <= static_cast<int>(N)) { cfg_.*field = list[i - 1]; save(); apply(); } });
    }

public:
    void start() override {
        cfg_ = {};
        cfg_.lighting = storage.flag("dynamic_lighting", false);
        cfg_.shadows = storage.flag("dynamic_shadows", true);
        cfg_.sky = storage.text("sky", "");
        cfg_.sky_lighting = storage.flag("sky_lighting", true);
        cfg_.rotation = storage.number("sky_rotation", 0);
        cfg_.brightness = storage.number("sky_brightness", 0);
        cfg_.debug_camera = storage.flag("debug_camera", false);
        cfg_.lamps = storage.text("street_lamps", "auto");
        cfg_.reflections = storage.flag("live_reflections", true);
        cfg_.lamp_level = storage.number("lamp_brightness", 5);
        cfg_.lamp_size = static_cast<int>(storage.number("lamp_size", 2));
        cfg_.fog = storage.text("fog", "light");
        cfg_.bloom = storage.number("bloom_level", 5);
        cfg_.skin = storage.flag("subsurface_skin", true);
        cfg_.neon = storage.flag("neon_indicators", true);
        apply();

        std::vector<std::string> rotations;
        for (int i = 0; i < 24; ++i) rotations.push_back(std::to_string(i * 15) + "\xC2\xB0"); // "0°", "15°", ...
        // The mod's page: the main switches, then a page per group (each opened by its row).
        screens.push_back(screen("renderer", "Renderer Settings", {
            toggle("Dynamic Lighting", &Settings::lighting),
            toggle("Dynamic Shadows", &Settings::shadows),
            toggle("Live Reflections", &Settings::reflections),
            toggle("Subsurface Skin", &Settings::skin),
            toggle("Neon Indicators", &Settings::neon),
            submenu_row("Sky & Fog", "sky"),
            submenu_row("Night Lights", "night"),
            submenu_row("Lamp Editor", "editor"),
        }));
        screens.push_back(screen("sky", "Sky & Fog", {
            selector_row("Sky", // "Retail" then each installed sky
                         [this] { std::vector<std::string> values{"Retail"}; for (const auto& file : sky_files()) values.push_back(label(file)); return values; },
                         [this] { const auto files = sky_files(); for (std::size_t i = 0; i < files.size(); ++i) if (files[i] == cfg_.sky) return static_cast<int>(i) + 2; return 1; },
                         [this](int i) { const auto files = sky_files(); cfg_.sky = i >= 2 && i - 2 < static_cast<int>(files.size()) ? files[static_cast<std::size_t>(i - 2)] : std::string(); save(); apply(); }),
            toggle("Sky Lighting", &Settings::sky_lighting),
            selector_row("Sky Rotation", [rotations] { return rotations; },
                         [this] { return static_cast<int>(std::floor(cfg_.rotation / 15.0)) % 24 + 1; },
                         [this](int i) { cfg_.rotation = (i - 1) * 15; save(); apply(); }),
            slider_row("Sky Brightness", -8, 2, 1, [this] { return cfg_.brightness; }, // 0 (automatic) at 80 %: above it was blinding
                       [this](double n) { cfg_.brightness = n; save(); apply(); }),
            mode_row("Fog", &Settings::fog, kFogModes, {"Off", "Light", "Medium", "Heavy"}),
        }));
        screens.push_back(screen("night", "Night Lights", {
            mode_row("Street Lamps", &Settings::lamps, kLampModes, {"Auto", "On", "Off"}),
            slider_row("Lamp Brightness", 0, 10, 1, [this] { return cfg_.lamp_level; }, [this](double n) { cfg_.lamp_level = n; save(); apply(); }),
            slider_row("Light Bloom", 0, 10, 1, [this] { return cfg_.bloom; }, [this](double n) { cfg_.bloom = n; save(); apply(); }),
        }));
        screens.push_back(screen("editor", "Lamp Editor", {
            toggle("Lamp Editor", &Settings::lamp_editor),
            selector_row("Lamp Size", [] { return std::vector<std::string>(std::begin(kLampSizeNames), std::end(kLampSizeNames)); },
                         [this] { return cfg_.lamp_size; }, [this](int i) { cfg_.lamp_size = i; save(); }),
        }));
        control_rows.push_back(toggle("Debug Camera", &Settings::debug_camera));
    }
    void stop() override {
        render::set_host_lamp_override(nullptr);
        render::set_host_lamp_cursor(std::nullopt);
        auto g = assets::host_graphics();
        const assets::HostGraphics retail;
        g.dynamic_lighting = retail.dynamic_lighting; g.dynamic_shadows = retail.dynamic_shadows; g.sky.clear();
        g.sky_lighting = retail.sky_lighting; g.sky_rotation = retail.sky_rotation; g.sky_brightness = retail.sky_brightness;
        g.street_lamps = retail.street_lamps; g.lamp_brightness = retail.lamp_brightness;
        g.live_reflections = retail.live_reflections; g.subsurface_skin = retail.subsurface_skin; g.neon_indicators = retail.neon_indicators;
        g.fog = retail.fog; g.light_bloom = retail.light_bloom;
        g.debug_camera = false;
        assets::set_host_graphics(g);
    }
    bool file_drop(const fs::path& path) override { // an .hdr / .exr: keep a copy in skies/ and show it
        const std::string ext = extension_of(path);
        if (ext != "hdr" && ext != "exr") return false;
        std::string error;
        const auto name = import_sky(path, error);
        if (!name) { say("could not add the sky: " + error); return true; }
        cfg_.sky = *name;
        save();
        apply();
        say("sky " + *name + " added and shown");
        return true;
    }
    void frame(double dt) override {
        // Both stick clicks (pressed together) toggle the debug camera while it is enabled (the D-pad is the Manual Cam's height / zoom).
        if ((cfg_.debug_camera || cfg_.lamp_editor) && game->down(kLeftStick) && game->down(kRightStick) &&
            (game->pressed(kLeftStick) || game->pressed(kRightStick)))
            assets::request_debug_camera_toggle();
        // ---- street lamp lists and the Lamp Editor
        const auto detected = render::host_detected_lamps();
        const std::string district = detected ? detected->district : std::string();
        if (!district_ || *district_ != district) {
            district_ = district;
            if (!district.empty()) load_lamps(district);
            else lamps_.reset();
        }
        // About once a second: the list really is the one in use (a map reload must never bring the detected lamps back over it).
        check_clock_ += dt;
        if (check_clock_ > 1 && lamps_ && !spot_from_) {
            check_clock_ = 0;
            if (active_lamps().size() != lamps_->size()) show_lamps(lamps_);
        }
        if (cfg_.lamp_editor && !district.empty()) {
            editor_frame();
            editor_was_on_ = true;
        } else if (editor_was_on_) {
            show_cursor(std::nullopt, 1.0);
            if (spot_from_) { spot_from_.reset(); show_lamps(lamps_); }
            editor_was_on_ = false;
        }
    }
};

// ==== Skater Trail ==== a neon light trail behind your own board, like the follow-the-leader trail behind a leader
// (assets::host_skater_trail; main.cpp records the board's path and draws it as a neon path: render/ui.hpp NeonPath, its bloom and its
// light). A mod of its own (the user: "have a seperate mod thing not in the graphic things"); it starts off.
class SkaterTrail final : public Mod {
    struct Swatch { const char* name; std::int64_t colour; };
    static constexpr Swatch kColours[] = {
        {"HUD Colour", -2},   {"Blue", -1},          {"White", 0xFFFFFF},  {"Red", 0xFF2D2D},     {"Orange", 0xFF8A1F},  {"Gold", 0xFFC425},
        {"Yellow", 0xFFF03A}, {"Lime", 0xA8FF2E},    {"Green", 0x2EE85A},  {"Mint", 0x4DFFC3},    {"Cyan", 0x2EF2FF},    {"Sky Blue", 0x4AB2FF},
        {"Indigo", 0x5B3DF5}, {"Purple", 0x9B3DFF},  {"Violet", 0xD24DFF}, {"Magenta", 0xFF2EE6}, {"Pink", 0xFF7AC2},
    };
    static constexpr int kColourCount = static_cast<int>(std::size(kColours));
    static constexpr const char* kSizes[] = {"Thin", "Medium", "Thick"};
    static constexpr float kRadii[] = {0.02f, 0.035f, 0.055f}; // m
    int colour_ = 1, size_ = 2; // 1-based
    double length_ = 6;         // m
    bool light_ = true;

    void apply() const {
        assets::HostSkaterTrail t;
        t.on = true;
        t.colour = kColours[colour_ - 1].colour;
        t.length = static_cast<float>(length_);
        t.radius = kRadii[size_ - 1];
        t.light = light_;
        assets::set_host_skater_trail(t);
    }
    void save() {
        storage.set("colour", static_cast<double>(colour_));
        storage.set("length", length_);
        storage.set("thickness", static_cast<double>(size_));
        storage.set("light", light_);
        storage.save();
    }

public:
    void start() override {
        const auto pick = [](double v, int count, int fallback) { const int i = static_cast<int>(v); return i >= 1 && i <= count && static_cast<double>(i) == v ? i : fallback; };
        colour_ = pick(storage.number("colour", 1), kColourCount, 1);
        size_ = pick(storage.number("thickness", 2), 3, 2);
        length_ = std::clamp(storage.number("length", 6), 2.0, 20.0);
        light_ = storage.flag("light", true);
        apply();
        screens.push_back(screen("trail", "Trail Settings", {
            selector_row("Trail Colour", [] { std::vector<std::string> out; for (const auto& s : kColours) out.emplace_back(s.name); return out; },
                         [this] { return colour_; }, [this](int i) { colour_ = i; save(); apply(); }),
            slider_row("Trail Length", 2, 20, 1, [this] { return length_; }, [this](double n) { length_ = n; save(); apply(); }),
            selector_row("Trail Thickness", [] { return std::vector<std::string>(std::begin(kSizes), std::end(kSizes)); },
                         [this] { return size_; }, [this](int i) { size_ = i; save(); apply(); }),
            toggle_row("Trail Light", [this] { return light_; }, [this](bool on) { light_ = on; save(); apply(); }),
        }));
    }
    void stop() override { assets::set_host_skater_trail({}); }
};

class CleanReplays final : public Mod {
public:
    void start() override { if (game->host.hide_replay_show_prompt) game->host.hide_replay_show_prompt(true); }
    void stop() override { if (game->host.hide_replay_show_prompt) game->host.hide_replay_show_prompt(false); }
};

struct Entry {
    ModInfo info;
    std::unique_ptr<Mod> (*make)();
};
template <class T> std::unique_ptr<Mod> make_mod() { return std::make_unique<T>(); }
// In menu order (by id, as the installed folders were listed).
const std::vector<Entry>& entries() {
    static const std::vector<Entry> list = [] {
        std::vector<Entry> out;
        const auto add = [&](const char* id, const char* key, const char* name, const char* version, const char* description, std::unique_ptr<Mod> (*make)()) {
            ModInfo info;
            info.id = id;
            info.config_key = key;
            info.name = name;
            info.version = version;
            info.author = "Skate 3 Community Edition";
            info.description = description;
            out.push_back({std::move(info), make});
        };
        add("clean-replays", "clean_replays", "Clean Replays", "1.0.0",
            "Hides the Show LS prompt when the replay interface is hidden. Click the left stick to bring the controls back.",
            make_mod<CleanReplays>);
        add("custom-logos", "custom_logos", "Custom Logos", "1.0.0",
            "Your own PNG, JPEG and MP4 graphics on shirts, decks and hats: drop them on the game while Edit Skater is open, then pick them "
            "under Custom Logos. Also adds Control Settings > Mouse Lock.",
            make_mod<CustomLogos>);
        add("graphics-overhaul", "graphics_overhaul", "Graphics Overhaul", "1.11.0",
            "Dynamic lighting and shadows, custom HDRI skies (drop an .hdr or .exr on the game), street lamps that light up at night, live "
            "reflections, skin that scatters light, challenge arrows as glowing neon tubes, a street lamp and spotlight editor, fog and light "
            "bloom and a free debug camera. Game "
            "Settings > Mods > Graphics Overhaul and Control Settings > Debug Camera.",
            make_mod<GraphicsOverhaul>);
        add("hud-colours", "hud_colours", "HUD Colours", "1.0.0",
            "Recolour the HUD and every menu: text colour, glow colour and glow strength (Game Settings > Mods > HUD Colours).", make_mod<HudColours>);
        add("skater-trail", "skater_trail", "Skater Trail", "1.0.0",
            "A glowing neon trail behind your board, like the trail behind a leader you follow: its colour (your HUD colour by default), "
            "length and thickness, and whether it lights the ground (Game Settings > Mods > Skater Trail). Starts off.",
            make_mod<SkaterTrail>);
        out.back().info.default_on = false;
        return out;
    }();
    return list;
}

} // namespace

std::vector<ModInfo> builtin_mods() {
    std::vector<ModInfo> out;
    for (const auto& e : entries()) out.push_back(e.info);
    return out;
}
std::optional<std::string> mod_id(const std::string& name) {
    std::string wanted = lower(name);
    std::replace(wanted.begin(), wanted.end(), '_', '-');
    for (const auto& e : entries()) if (e.info.id == wanted) return e.info.id;
    return std::nullopt;
}

struct ModManager::Impl {
    fs::path data_dir;
    Context game;
    std::vector<ModInfo> mods;
    std::vector<std::unique_ptr<Mod>> running; // in the order of `mods`
    std::map<std::string, bool> launcher;      // the launcher's word per mod id
    std::function<void(const ModInfo&)> on_choice;
    std::vector<std::pair<std::string, bool>> pending; // switches made in the menu, applied at the next frame

    ModInfo* info(const std::string& id) {
        for (auto& m : mods) if (m.id == id) return &m;
        return nullptr;
    }
    Mod* mod(const std::string& id) {
        for (auto& m : running) if (m->id == id) return m.get();
        return nullptr;
    }
    void say(const std::string& s) { game.log.push_back(s); }

    // ---- the player's choices: local/mods.txt lists the mods switched off; the launcher's word (config.ini / --mod) wins over it
    fs::path choices_file() const { return data_dir / "mods.txt"; }
    // "off <id>": a mod switched off; "on <id>": one that starts off (ModInfo::default_on false) switched on
    std::set<std::string> switched(const char* word) const {
        std::set<std::string> ids;
        const std::string prefix = std::string(word) + " ";
        io::ifstream f(choices_file());
        for (std::string line; std::getline(f, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind(prefix, 0) == 0) ids.insert(line.substr(prefix.size()));
        }
        return ids;
    }
    void save_choices() {
        std::error_code ec;
        io::create_directories(data_dir, ec);
        io::ofstream f(choices_file());
        f << "# Mods switched off in Game Settings > Mods (one per line), and mods that start off switched on. Every other mod keeps its default.\n";
        for (const auto& m : mods) {
            if (m.default_on && !m.enabled) f << "off " << m.id << '\n';
            if (!m.default_on && m.enabled) f << "on " << m.id << '\n';
        }
    }

    void start(ModInfo& info) {
        if (mod(info.id)) return;
        for (const auto& e : entries()) {
            if (e.info.id != info.id) continue;
            auto m = e.make();
            m->game = &game;
            m->id = info.id;
            m->data_dir = data_dir / "mod-data" / info.id;
            m->storage.file = m->data_dir / "storage.txt";
            m->storage.load();
            m->start();
            for (auto& s : m->screens) s.owner = info.id;
            // kept in the order of `mods`
            const auto at = std::find_if(running.begin(), running.end(), [&](const auto& r) { return r->id > info.id; });
            running.insert(at, std::move(m));
            info.loaded = true;
            say("MOD " + info.id + " " + info.version + " loaded");
            return;
        }
    }
    void stop(std::string id, bool reset_engine = true) { // by value: the caller may pass the id of the mod being destroyed
        const auto it = std::find_if(running.begin(), running.end(), [&](const auto& m) { return m->id == id; });
        if (it == running.end()) return;
        if (reset_engine) (*it)->stop();
        running.erase(it);
        if (auto* i = info(id)) i->loaded = false;
    }
    std::string state(const ModInfo& m) const {
        for (auto it = pending.rbegin(); it != pending.rend(); ++it) if (it->first == m.id) return it->second ? "On" : "Off"; // switched this frame
        return m.enabled && m.loaded ? "On" : "Off";
    }

    // Game Settings > Mods (listed after Video Settings): one `option` row per mod, opening that mod's page (not listed): Enabled
    // (On / Off), the rows of the mod's own screens, Version, and "By <author>" as plain text at the bottom. A screen of the mod that
    // one of its rows opens is a page of its own. Control Settings gets the running mods' control rows. Rebuilt whenever a mod
    // starts or stops, between frames (never from inside a row's callback: the menu is running it).
    void register_mods_screen() {
        auto& reg = assets::host_settings();
        reg.screens.clear();
        reg.control_rows.clear();
        assets::HostSettingsScreen list;
        list.owner = "core:mods";
        list.id = "mods";
        list.title = "Mods";
        std::vector<assets::HostSettingsScreen> screens;
        for (const auto& m : mods) {
            const std::string id = m.id;
            assets::HostSettingRow entry;
            entry.title = state(m) == "On" ? m.name : m.name + " (Off)";
            entry.opens = "core:mods/" + id;
            list.rows.push_back(std::move(entry));
            assets::HostSettingsScreen page;
            page.owner = "core:mods";
            page.id = id;
            page.title = m.name;
            page.listed = false;
            assets::HostSettingRow enabled;
            enabled.title = "Enabled";
            enabled.text = [this, id]() -> std::string { const auto* i = info(id); return i ? state(*i) : "Off"; };
            enabled.change = [this, id](int) {
                const auto* i = info(id);
                if (!i) return;
                bool on = i->enabled;
                for (const auto& [pid, pon] : pending) if (pid == id) on = pon;
                pending.emplace_back(id, !on); // applied at the next frame, outside the menu's callback
            };
            page.rows.push_back(std::move(enabled));
            std::vector<assets::HostSettingsScreen> subs;
            if (const auto* r = mod(id)) {
                const std::string prefix = "core:mods/" + id + ".";
                std::set<std::string> targets;
                for (const auto& own : r->screens)
                    for (const auto& row : own.rows)
                        if (row.opens.rfind(prefix, 0) == 0) targets.insert(row.opens.substr(prefix.size()));
                for (const auto& own : r->screens) {
                    if (targets.contains(own.id)) {
                        assets::HostSettingsScreen sub;
                        sub.owner = "core:mods";
                        sub.id = id + "." + own.id;
                        sub.title = own.title;
                        sub.listed = false;
                        sub.rows = own.rows;
                        subs.push_back(std::move(sub));
                    } else for (const auto& row : own.rows) page.rows.push_back(row); // the others: on the mod's own page
                }
                for (const auto& row : r->control_rows) reg.control_rows.push_back({id, row});
            }
            assets::HostSettingRow version;
            version.title = "Version";
            version.text = [v = m.version] { return v; };
            page.rows.push_back(std::move(version));
            assets::HostSettingRow by; // a label row: greyed out, not selectable
            by.title = "By " + m.author;
            by.label = true;
            page.rows.push_back(std::move(by));
            screens.push_back(std::move(page));
            for (auto& sub : subs) screens.push_back(std::move(sub));
        }
        reg.screens.push_back(std::move(list));
        for (auto& s : screens) reg.screens.push_back(std::move(s));
        ++reg.revision;
    }
};

ModManager::ModManager(fs::path data_dir) : impl_(std::make_unique<Impl>()) {
    impl_->data_dir = std::move(data_dir);
    impl_->mods = builtin_mods();
    // The player's mod files moved from private/ to local/ (the profile and caches' folder): copy an old copy over once.
    if (impl_->data_dir == fs::path("local")) {
        std::error_code ec;
        const fs::path old = "private";
        for (const char* name : {"mods.txt", "mod-data"})
            if (fs::exists(old / name, ec) && !fs::exists(impl_->data_dir / name, ec)) {
                fs::create_directories(impl_->data_dir, ec);
                fs::copy(old / name, impl_->data_dir / name, fs::copy_options::recursive, ec);
                impl_->say(std::string("MODS copied ") + (old / name).generic_string() + " to " + (impl_->data_dir / name).generic_string() +
                           (ec ? " (failed: " + ec.message() + ")" : ""));
            }
    }
}
ModManager::~ModManager() {
    // The engine keeps what the mods set: the next scene's manager applies the same settings again (no flash of the retail look).
    while (!impl_->running.empty()) impl_->stop(impl_->running.back()->id, false);
    auto& reg = assets::host_settings();
    reg.screens.clear();
    reg.control_rows.clear();
    ++reg.revision;
}
void ModManager::set_host(ModHost host) { impl_->game.host = std::move(host); }
void ModManager::set_launcher_choice(const std::string& id, bool enabled) { impl_->launcher[id] = enabled; }
void ModManager::on_choice(std::function<void(const ModInfo&)> saved) { impl_->on_choice = std::move(saved); }
const std::vector<ModInfo>& ModManager::mods() const { return impl_->mods; }
std::vector<std::string> ModManager::take_log() { return std::exchange(impl_->game.log, {}); }

void ModManager::load_all() {
    const auto off = impl_->switched("off"), on = impl_->switched("on");
    for (auto& m : impl_->mods) {
        const auto word = impl_->launcher.find(m.id);
        m.enabled = word != impl_->launcher.end() ? word->second : m.default_on ? !off.contains(m.id) : on.contains(m.id);
        if (m.enabled) impl_->start(m);
        else {
            impl_->stop(m.id);
            // Off at start: the engine is at retail for what the mod owns (nothing is left over from a scene where it was on).
            for (const auto& e : entries())
                if (e.info.id == m.id) { auto idle = e.make(); idle->game = &impl_->game; idle->id = m.id; idle->stop(); }
            impl_->say("MOD " + m.id + " is switched off" + (word != impl_->launcher.end() ? " (the launcher's setting)" : ""));
        }
    }
    impl_->register_mods_screen();
}

void ModManager::set_enabled(const std::string& id, bool enabled) {
    auto* m = impl_->info(id);
    if (!m) return;
    m->enabled = enabled;
    impl_->launcher.erase(id); // the player's own switch replaces the launcher's word from here on
    impl_->save_choices();
    if (enabled) impl_->start(*m);
    else impl_->stop(id);
    impl_->say(std::string("MOD ") + id + (enabled ? " switched on" : " switched off"));
    if (impl_->on_choice) impl_->on_choice(*m);
    impl_->register_mods_screen();
}

void ModManager::frame(double dt, const ModPad& pad) {
    // switches made in the menu (applied here, outside its callbacks; the last one for a mod wins)
    for (const auto pending = std::exchange(impl_->pending, {}); const auto& [id, on] : pending)
        if (const auto* i = impl_->info(id); i && i->enabled != on) set_enabled(id, on);
    impl_->game.pad = pad;
    for (const auto& m : impl_->running) m->frame(dt);
    impl_->game.previous_pad = pad;
}

bool ModManager::file_drop(const fs::path& path) {
    for (const auto& m : impl_->running)
        if (m->file_drop(path)) return true;
    return false;
}

} // namespace skate3::modding
