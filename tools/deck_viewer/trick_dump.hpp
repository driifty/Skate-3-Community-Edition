// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== custom maps ==== `--dump-tricks FILE [GAME_BIG_DIR]` (research/CUSTOM_MAPS.md "The trick picker"): the trick groups and
// tricks of the player's own game, read from db.big at run time and written as JSON for the Blender add-on's trick picker
// (tools/blender/skate3_map_tools/tricks.py). A trick group's name is what a challenge objective names
// (Tricks.DidSpecificTrickGroup("grinds")); its members are scoring_trick collections. Nothing here is a converted game file:
// the list is made on the player's PC from the player's game, for the player's own maps.
//   {"groups": [{"name": "...", "parent": "...", "members": ["..."]}], "tricks": [{"id": "...", "label": "...", "type": n}]}
// A trick's label is its collection name with underscores as spaces; `name_key` (the game's localisation key) rides along.
#include "skate3/assets/scoring_vault.hpp"
#include "skate3/io/long_path.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <set>
#include <string>

namespace trick_dump {

inline std::string json_string(const std::string& text) {
    std::string out = "\"";
    for (const unsigned char c : text) {
        if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); }
        else if (c < 0x20) { char u[8]; std::snprintf(u, sizeof u, "\\u%04x", c); out += u; }
        else out += static_cast<char>(c);
    }
    return out + "\"";
}
inline std::string label_of(std::string name) {
    std::replace(name.begin(), name.end(), '_', ' ');
    bool start = true;
    for (char& c : name) {
        if (start && std::isalpha(static_cast<unsigned char>(c))) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        start = c == ' ';
    }
    return name;
}

// Writes the file. Returns the number of groups (0 = nothing written: `error` says why).
inline std::size_t write(const std::filesystem::path& db_big, const std::filesystem::path& out_file, std::string& error) {
    skate3::assets::ScoringVault vault;
    try { vault = skate3::assets::load_scoring_vault(db_big); }
    catch (const std::exception& e) { error = std::string("the game's db.big could not be read: ") + e.what(); return 0; }
    if (vault.trick_groups.empty()) { error = "db.big has no trick groups"; return 0; }
    // A group's members include its descendants' (a parent group names every trick of the groups under it).
    const auto members_of = [&](const std::string& group) {
        std::set<std::string> all;
        std::set<std::string> seen;
        std::vector<std::string> todo{group};
        while (!todo.empty()) {
            const std::string g = todo.back();
            todo.pop_back();
            if (!seen.insert(g).second) continue;
            const auto it = vault.trick_groups.find(g);
            if (it == vault.trick_groups.end()) continue;
            all.insert(it->second.members.begin(), it->second.members.end());
            for (const auto& [name, other] : vault.trick_groups) if (other.parent == g) todo.push_back(name);
        }
        return all;
    };
    std::string text = "{\n  \"source\": \"db.big scoring vault (read by the game at run time)\",\n  \"groups\": [\n";
    bool first = true;
    for (const auto& [name, group] : vault.trick_groups) {
        text += first ? "" : ",\n";
        first = false;
        text += "    {\"name\": " + json_string(name) + ", \"parent\": " + json_string(group.parent) + ", \"members\": [";
        bool first_member = true;
        for (const auto& member : members_of(name)) { text += (first_member ? "" : ", ") + json_string(member); first_member = false; }
        text += "]}";
    }
    text += "\n  ],\n  \"tricks\": [\n";
    first = true;
    for (const auto& trick : vault.tricks) {
        text += first ? "" : ",\n";
        first = false;
        text += "    {\"id\": " + json_string(trick.collection) + ", \"label\": " + json_string(label_of(trick.collection)) + ", \"name_key\": " +
                json_string(trick.name_key) + ", \"type\": " + std::to_string(trick.trick_type) + ", \"score\": " + std::to_string(trick.base_score) + "}";
    }
    text += "\n  ]\n}\n";
    std::error_code ec;
    if (out_file.has_parent_path()) skate3::io::create_directories(out_file.parent_path(), ec);
    skate3::io::ofstream out(out_file, std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out) { error = "could not write " + out_file.string(); return 0; }
    return vault.trick_groups.size();
}

} // namespace trick_dump
