// SPDX-License-Identifier: GPL-3.0-only
// ==== Custom Cosmetics ==== (custom_cosmetics.hpp) the modder's tool, on your own game's Create-A-Skater data:
//   skate3_cosmetics_tool aliases                       the aliases and the model each one is in your game
//   skate3_cosmetics_tool list [TEXT]                   every model (slot, name, 0x id, its variants); TEXT filters by slot / name
//   skate3_cosmetics_tool template MODEL OUT.png [0xMATERIAL]
//                                                       the diffuse texture an item of MODEL replaces, as a PNG to paint over (same
//                                                       size and layout: grip, graphic and edge of a deck; front, back and sleeves of
//                                                       a shirt). MODEL as in info.json: an alias, a model name or 0x<id>
//   skate3_cosmetics_tool check FOLDER                  a pack folder (info.json + mod/) or a folder of packs: what the game makes of it
//                                                       (each item's part, texture and shading: the game's, or PBR with its maps)
// Options before the command: --game-data DIR (the data folder holding content/createacharacter.big; default: your Skate 3 files
// as the game finds them), --dlc-dir DIR (the DLC packs; default as the game).
#include "skate3/assets/cas_parts.hpp"
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/create_skater.hpp"
#include "skate3/assets/custom_cosmetics.hpp"
#include "skate3/io/long_path.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace skate3::assets;

namespace {
std::string lower(std::string s) { for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
std::string hex16(std::uint64_t v) { char b[17]; std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(v)); return b; }

const CasDbModel* resolve(const CasDb& db, std::string spec, std::uint64_t* id) {
    spec = lower(spec);
    const bool hex_digits = spec.size() == 16 && spec.find_first_not_of("0123456789abcdef") == std::string::npos;
    if (spec.starts_with("0x") || hex_digits) {
        const auto v = std::strtoull(spec.c_str() + (spec.starts_with("0x") ? 2 : 0), nullptr, 16);
        if (const auto m = db.models.find(v); m != db.models.end()) { *id = v; return &m->second; }
        return nullptr;
    }
    std::vector<std::string_view> names{spec};
    for (const auto& a : custom_cosmetic_aliases()) if (a.alias == spec) names.assign(a.models.begin(), a.models.end());
    for (const auto name : names)
        for (const auto k : db.model_order)
            if (lower(db.models.at(k).name) == name) { *id = k; return &db.models.at(k); }
    return nullptr;
}

void variants(const CasDb& db, const CasDbModel& m) {
    for (const auto& l : m.lods) {
        if (l.index != 0) continue;
        for (std::size_t g = 0; g < l.instances.size(); ++g)
            for (const auto& [v, n] : l.instances[g]) {
                const auto mat = db.materials.find(v);
                std::printf("      variant 0x%s %-28s", hex16(v).c_str(), n.c_str());
                if (mat != db.materials.end()) {
                    const auto attr = [&](const char* k) { auto a = mat->second.attribute(k); return a.empty() ? m.attribute(k) : a; };
                    std::printf(" %-24s colourizable=%s in_game=%s maps:", mat->second.shader.c_str(), attr("IsColourizable").c_str(),
                                attr("IsUsedInGame").c_str());
                    for (const auto& [c, t] : mat->second.textures) std::printf(" %s", c.c_str());
                }
                std::printf("%s\n", g ? " (2nd material group)" : "");
            }
    }
}
} // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    fs::path data;
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--game-data" && i + 1 < argc) data = argv[++i];
        else if (a == "--dlc-dir" && i + 1 < argc) set_dlc_root(argv[++i]);
        else args.push_back(a);
    }
    if (args.empty()) {
        std::printf("usage: skate3_cosmetics_tool [--game-data DIR] [--dlc-dir DIR] aliases | list [TEXT] | template MODEL OUT.png [0xMATERIAL] | check FOLDER\n");
        return 2;
    }
    const auto cac = data.empty() ? find_createacharacter_big() : data / "content" / "createacharacter.big";
    std::error_code ec;
    if (cac.empty() || !skate3::io::exists(cac, ec)) { std::printf("no createacharacter.big (pass --game-data DIR)\n"); return 1; }
    try {
        if (args[0] == "check") {
            if (args.size() < 2) { std::printf("check FOLDER\n"); return 2; }
            const fs::path folder = args[1];
            set_custom_cosmetics_dir(skate3::io::exists(folder / "info.json", ec) ? folder.parent_path() : folder);
        }
        const auto sources = open_cas_sources(cac, find_dlc_bigs());
        const auto& db = *sources->db;
        if (args[0] == "aliases") {
            for (const auto& a : custom_cosmetic_aliases()) {
                std::uint64_t id = 0;
                const auto* m = resolve(db, std::string(a.alias), &id);
                std::printf("%-22s %-11s %-44s %s\n", std::string(a.alias).c_str(), std::string(a.slot).c_str(),
                            m ? (m->name + " 0x" + hex16(id)).c_str() : "MISSING", std::string(a.description).c_str());
            }
            return 0;
        }
        if (args[0] == "list") {
            const auto filter = args.size() > 1 ? lower(args[1]) : std::string();
            for (const auto k : db.model_order) {
                const auto& m = db.models.at(k);
                if (!filter.empty() && lower(m.slot).find(filter) == std::string::npos && lower(m.name).find(filter) == std::string::npos) continue;
                std::printf("%-11s %-44s 0x%s gender=%s top=%s\n", m.slot.c_str(), m.name.c_str(), hex16(k).c_str(), m.attribute("Gender").c_str(),
                            m.attribute("TopType").c_str());
                if (!filter.empty()) variants(db, m);
            }
            return 0;
        }
        if (args[0] == "template") {
            if (args.size() < 3) { std::printf("template MODEL OUT.png [0xMATERIAL]\n"); return 2; }
            std::uint64_t id = 0;
            const auto* m = resolve(db, args[1], &id);
            if (!m) { std::printf("no model %s\n", args[1].c_str()); return 1; }
            std::uint64_t material = args.size() > 3 ? std::strtoull(args[3].c_str() + (lower(args[3]).starts_with("0x") ? 2 : 0), nullptr, 16) : 0;
            if (!material) // the variant an item starts from (the same choice as apply_custom_cosmetics)
                for (const auto& l : m->lods)
                    if (l.index == 0 && !l.instances.empty()) {
                        int best = -1;
                        for (const auto& [v, n] : l.instances[0]) {
                            const auto mat = db.materials.find(v);
                            if (mat == db.materials.end() || mat->second.shader == "pedestrian_low") continue;
                            const bool diffuse = std::any_of(mat->second.textures.begin(), mat->second.textures.end(), [](const auto& t) { return t.first == "diffuse"; });
                            if (!diffuse) continue;
                            const auto yes = [&](const char* k) { auto a = mat->second.attribute(k); if (a.empty()) a = m->attribute(k); return a == "1" || a == "on" || a == "yes"; };
                            const int score = (yes("IsColourizable") ? 0 : 2) + (yes("IsUsedInGame") ? 0 : 1);
                            if (score > best) { best = score; material = v; }
                        }
                    }
            const auto mat = db.materials.find(material);
            if (mat == db.materials.end()) { std::printf("%s has no such variant\n", m->name.c_str()); return 1; }
            std::uint64_t texture = 0;
            for (const auto& [c, t] : mat->second.textures) if (c == "diffuse") texture = t;
            if (!texture) { std::printf("variant 0x%s has no diffuse map\n", hex16(material).c_str()); return 1; }
            const auto bytes = sources->read(cas_texture_path(texture));
            if (!bytes) { std::printf("texture 0x%s not found\n", hex16(texture).c_str()); return 1; }
            const auto image = decode_cas_texture(*bytes, "template");
            if (!write_png_file(args[2], image)) { std::printf("could not write %s\n", args[2].c_str()); return 1; }
            std::printf("%s (0x%s), variant 0x%s, diffuse 0x%s: %u x %u -> %s\n", m->name.c_str(), hex16(id).c_str(), hex16(material).c_str(),
                        hex16(texture).c_str(), image.width, image.height, args[2].c_str());
            return 0;
        }
        if (args[0] == "check") {
            cac::PartDb parts;
            if (sources->part_recipe) {
                std::vector<int> mounted;
                for (const auto& r : sources->recipes) mounted.push_back(r.version);
                parts.load_recipe(*sources->part_recipe, mounted, sources->version());
                add_custom_cosmetic_parts(parts);
            }
            int bad = 0;
            for (const auto& c : custom_cosmetics()) {
                const auto* p = parts.find(hex16(c.model), hex16(c.material));
                const auto texture = load_custom_cosmetic_texture(c.texture);
                std::string shading = "the game's shading";
                if (c.pbr) {
                    shading = "PBR (";
                    for (const auto& [map, label] : {std::pair{&c.maps.normal, "normal"}, std::pair{&c.maps.roughness, "roughness"},
                                                    std::pair{&c.maps.metallic, "metallic"}, std::pair{&c.maps.ao, "ao"},
                                                    std::pair{&c.maps.emissive, "emissive"}})
                        if (!map->empty()) shading += std::string(shading.back() == '(' ? "" : ", ") + label;
                    shading += shading.back() == '(' ? "base colour only)" : (c.maps.normal_opengl ? "; OpenGL normal)" : ")");
                }
                std::printf("%s \"%s\": %s %s, %s, texture %s, %s\n", c.pack.c_str(), c.name.c_str(), c.slot.c_str(), c.model_name.c_str(),
                            p ? "in Edit Skater" : "NOT in Edit Skater",
                            texture ? (std::to_string(texture->width) + " x " + std::to_string(texture->height)).c_str() : "UNREADABLE",
                            shading.c_str());
                bad += !p || !texture;
            }
            return bad ? 1 : 0;
        }
        std::printf("unknown command %s\n", args[0].c_str());
        return 2;
    } catch (const std::exception& e) {
        std::printf("error: %s\n", e.what());
        return 1;
    }
}
