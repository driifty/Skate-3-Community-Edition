// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// The mod system (docs/MODDING.md is the modders' guide; research/modding/MOD_SYSTEM.md the design). A mod is a folder under mods/
// with a mod.json manifest, Lua 5.1 scripts and assets. ModManager finds the installed mods, runs each enabled one in its own
// sandboxed Lua state with the `game` API, installs mod .zip files dropped on the window, and adds Game Settings > Mods (On / Off
// per mod). Everything runs on the main thread: construct it once the front end exists, call frame() once a frame and
// file_drop() for each file dropped on the window.
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace skate3::modding {

inline constexpr int api_version = 2; // the `game` API this build provides (mod.json "api" may not be higher)

struct ModInfo {
    std::string id, name, version, author, description, main = "main.lua";
    int api = 1;
    std::filesystem::path folder;
    bool enabled = true; // the player's choice (local/mods.txt lists the ones switched off)
    bool loaded = false; // running now
    std::string error;   // why it is not running (bad manifest, newer API, a script error)
};

// What the game itself provides to the API (main.cpp fills it; a missing function makes that call a no-op returning false).
struct ModHost {
    std::function<bool()> cas_open;                                       // game.cas.is_open
    std::function<bool(const std::filesystem::path&)> cas_import_logo;    // game.cas.import_logo
    // game.camera.view: the rendered camera's position and forward direction (x, y, z, fx, fy, fz); nullopt without a world.
    std::function<std::optional<std::array<float, 6>>()> camera_view;
    // game.world.raycast: the first collision hit along a ray (origin, normalized direction, max distance): point and normal.
    std::function<std::optional<std::array<float, 6>>(std::array<float, 3>, std::array<float, 3>, float)> raycast;
};

// One frame of controller input (XInput layout: wButtons bits, triggers 0..255).
struct ModPad {
    std::uint16_t buttons = 0;
    std::uint8_t left_trigger = 0, right_trigger = 0;
};

class ModManager {
public:
    // mods_dir: the installed mods; data_dir: the player's mod files (mods.txt, mod-data/<id>/, mods-backup/), local/ as the profile
    // and caches. On first use an old private/ copy (builds before local/) is copied into it; the old copy is left in place.
    explicit ModManager(std::filesystem::path mods_dir = "mods", std::filesystem::path data_dir = "local");
    ~ModManager();
    ModManager(const ModManager&) = delete;
    ModManager& operator=(const ModManager&) = delete;

    void set_host(ModHost);
    // Finds the installed mods (again) and loads every enabled one that is not running; registers Game Settings > Mods.
    void load_all();
    const std::vector<ModInfo>& mods() const;
    bool regular_board_catch_aim_required() const;
    // Switches a mod on (loads it now) or off (unloads it now) and saves the choice.
    void set_enabled(const std::string& id, bool enabled);
    // Once a frame: the "frame" event (dt seconds) with this frame's pad for game.input.
    void frame(double dt, const ModPad& pad);
    // A file dropped on the window: a .zip is installed as a mod (and loaded); anything else goes to the mods' "file_drop" handlers.
    // False when nothing took it.
    bool file_drop(const std::filesystem::path&);
    // Installs a mod .zip into mods/<id> (replacing an installed copy, which is moved to local/mods-backup/). Returns the id, or
    // the reason it was refused.
    struct InstallResult { bool ok = false; std::string id, message; };
    InstallResult install_zip(const std::filesystem::path&);
    // Lines for the game log since the last call (mod output, loads, errors).
    std::vector<std::string> take_log();

    struct Impl; // the implementation (named here so the Lua bindings in mod_manager.cpp can reach it)

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace skate3::modding
