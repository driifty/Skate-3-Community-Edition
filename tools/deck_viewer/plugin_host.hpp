// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== plugins ==== The game's side of plugin mods (HOST, Community Edition; docs/MODDING.md "Plugin mods", research/modding/PLUGINS.md).
// A plugin mod is a .sce of type "plugin" whose code is mod/plugin.dll (the C ABI in skate3/modding/plugin_abi.h): the game carries
// only this loader and the hooks main.cpp gives it (the world's collision, the player's place and view), never the mod's own code
// (user, 2026-12-08: "pack as much code into the sce ... so were not wasting compile time on fun code"). Where plugins are found:
//   --plugins-dir DIR                the folders given (the playtest layout passes gamedata\plugins, where the launcher copies
//                                    each enabled plugin pack: launcher/backend/plugins.py; only signed ones)
//   else <exe folder>\plugins, local\plugins   a dev run (the build puts its plugins beside the exe)
// Each folder there (and a folder that is itself a pack) whose info.json says "type": "plugin" is loaded once a process, in folder
// order; a second pack with an id already loaded is skipped.
#include "skate3/modding/plugin_abi.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace skate3 {
class CollisionWorld;
}

namespace skate3::viewer::plugins {

struct Setting {
    std::string key, title;
    std::vector<std::string> values;
    int default_index = 0;
};

class Plugin {
public:
    ~Plugin();
    Plugin(const Plugin&) = delete;
    Plugin& operator=(const Plugin&) = delete;

    std::string id, name, version, author, description;
    bool default_on = false;
    std::filesystem::path folder;
    std::vector<Setting> settings;

    void set_setting(const std::string& key, int index);
    // One frame: the plugin's answer (all zero when it wants nothing).
    S3PluginOutput frame(const S3PluginFrame& in);

    struct Impl;
    explicit Plugin(std::unique_ptr<Impl>);

private:
    std::unique_ptr<Impl> impl_;
};

std::vector<std::filesystem::path> roots(const std::vector<std::filesystem::path>& given, const std::filesystem::path& exe_dir);
// Finds and loads the plugins once a process (the first call's folders count; data_root: local\, for each plugin's mod-data).
const std::vector<std::unique_ptr<Plugin>>& load(const std::vector<std::filesystem::path>& folders, const std::filesystem::path& data_root);
// The world the plugins' sweeps go through (this scene's collision; nullptr: none, every way is free).
void set_world(const CollisionWorld* world);

// The mouse held for a plugin (S3PluginOutput::capture_mouse): the cursor hidden and kept in the middle of the window, its motion read
// each frame. Let go when not wanted or when the window is not in front.
class MouseCapture {
public:
    ~MouseCapture();
    // The motion (window pixels) since the last frame; {0, 0} while not held.
    std::array<float, 2> update(void* hwnd, bool want);
    bool held() const { return held_; }

private:
    bool held_ = false;
    void release();
};

} // namespace skate3::viewer::plugins
