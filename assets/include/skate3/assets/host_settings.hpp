// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// HOST (mod system, docs/MODDING.md): Game Settings screens and rows added at run time. OptionsScreen (pause_submenus.cpp) shows each
// `listed` screen as an entry after Video Settings in the Game Settings list (the mod system lists one: Mods), a row with `opens`
// as a retail `option` row that opens that screen (Mods > a mod's own screen), other rows with the retail `selector` / `slider`
// widgets, and each control row after Control Settings' own rows. Changed on the main thread only, and never from inside a row's
// callbacks (the menu is running one): ModManager rebuilds it between frames.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace skate3::assets {

struct HostSettingRow {
    std::string title;
    bool slider = false;                   // retail `slider` (shown 0..10 as 0..100 %), else `selector`
    std::string opens;                     // "owner/id" of a screen: the row is an `option` that opens it (no value)
    bool label = false;                    // plain text: drawn greyed out (the menu's disabled-item look), cannot be highlighted
    std::function<std::string()> text;     // selector: the shown value
    std::function<int()> number;           // slider: 0..10
    std::function<void(int direction)> change; // left (-1) / right (+1)
};
struct HostSettingsScreen {
    std::string owner, id, title;
    bool listed = true; // an entry in the Game Settings list; false = opened only from an `opens` row
    std::vector<HostSettingRow> rows;
    std::string key() const { return owner + "/" + id; }
};
struct HostSettingsRegistry {
    std::vector<HostSettingsScreen> screens;
    struct ControlRow { std::string owner; HostSettingRow row; };
    std::vector<ControlRow> control_rows;
    std::uint64_t revision = 0; // bumped on every change: an open menu redraws its rows
    void remove_owner(const std::string& owner) {
        std::erase_if(screens, [&](const HostSettingsScreen& s) { return s.owner == owner; });
        std::erase_if(control_rows, [&](const ControlRow& r) { return r.owner == owner; });
        ++revision;
    }
    int find(const std::string& key) const {
        for (std::size_t i = 0; i < screens.size(); ++i) if (screens[i].key() == key) return static_cast<int>(i);
        return -1;
    }
};
inline HostSettingsRegistry& host_settings() { static HostSettingsRegistry r; return r; }

} // namespace skate3::assets
