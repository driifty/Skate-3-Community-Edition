// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== Realistic Mod ==== (docs/MODDING.md "Realistic Mod"): what the mod asks of the game. builtin_mods.cpp sets it while the
// mod runs (its page's rows, its saved settings); main.cpp reads it and decides what the simulation uses each tick (the
// request in free play; a demo's or TAS run's own header in a playback; stock online). Main thread only.
#include "skate3/realistic_tuning.hpp"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::modding {

// The player's request: off (stock) while the mod is switched off.
const RealisticTuning& realistic_request();
// Bumped on every change of the request (a row moved, the mod switched on or off): main.cpp notes a change mid-run.
std::uint64_t realistic_request_revision();
void set_realistic_request(const RealisticTuning&);

// The presets built into the game, in order: "Realistic" (the mod's base: what it starts with when nothing is saved) and
// "Skate 3 Default" (every value the game's own). `on` is set in both.
struct RealisticPreset {
    const char* name;
    RealisticTuning tuning;
};
const std::vector<RealisticPreset>& realistic_presets();

// ---- preset files (the mod's presets\ folder, one .txt each, to share and edit by hand)
// The text: comment lines (#), then `key<TAB>value` (or `key = value`) lines: `format 1`, `name <the name>`, every float field as a
// percentage of the game's own value (100 = stock: "gravity 115"), every switch as on / off. A field the file leaves out is the
// game's own value; a key this build does not know goes to `unknown` (a newer build's field).
std::string realistic_preset_text(const std::string& name, const RealisticTuning& tuning);
struct RealisticPresetFile {
    std::string name;
    RealisticTuning tuning; // `on` set
};
std::optional<RealisticPresetFile> realistic_preset_parse(std::string_view text, std::vector<std::string>* unknown = nullptr);

// ---- the Realistic Mod window (tools/deck_viewer/realistic_screen.hpp; user, 2026-12-03: "a custom UI popup would be better like the
// advanced replay editor or tas tool, rework it, add a save and load button too"): what the running mod offers it. Set by the mod in
// start(), emptied in stop() (empty functions: the mod is off). Main thread only.
struct RealisticControl {
    std::function<RealisticTuning()> settings;                      // the mod's settings now (`on` set)
    std::function<void(const RealisticTuning&, bool save)> set;     // asked of the game at once; written to the mod's saved values with `save`
    std::function<std::vector<RealisticPresetFile>()> saved_presets; // the preset files, as the mod read them (sorted by name)
    // The settings as a preset file under `name` (letters, digits and spaces, 24 at most). "" = saved; "exists" = a preset of that name is
    // there and `replace` is false; anything else = why not.
    std::function<std::string(const std::string& name, bool replace)> save_preset;
    std::function<std::string(const std::string& name)> load_preset;   // a built-in or saved preset by name: "" = loaded, else why not
    std::function<std::string(const std::string& name)> delete_preset; // a saved preset's file: "" = deleted, else why not
    std::filesystem::path presets_folder;
    bool open_requested = false; // the mod page's Open Settings Window: the game closes the pause menu and opens the window
    bool running() const { return static_cast<bool>(settings); }
};
RealisticControl& realistic_control();

} // namespace skate3::modding
