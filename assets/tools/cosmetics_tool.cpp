// SPDX-License-Identifier: GPL-3.0-only
// ==== Custom Cosmetics ==== (custom_cosmetics.hpp) the modder's tool, on your own game's Create-A-Skater data:
//   skate3_cosmetics_tool aliases                       the aliases and the model each one is in your game
//   skate3_cosmetics_tool list [TEXT]                   every model (slot, name, 0x id, its variants); TEXT filters by slot / name
//   skate3_cosmetics_tool template MODEL OUT.png [0xMATERIAL]
//                                                       the diffuse texture an item of MODEL replaces, as a PNG to paint over (same
//                                                       size and layout: grip, graphic and edge of a deck; front, back and sleeves of
//                                                       a shirt). MODEL as in info.json: an alias, a model name or 0x<id>
//   skate3_cosmetics_tool rig OUT.json MODEL...          the models composed on one skeleton (bones, bind matrices, skin weights,
//                                                       UVs) for modelling new garments in Blender (tools/blender/cosmetic_garments.py)
//   skate3_cosmetics_tool skater IN.s3skater OUT_DIR    a skater the game built (your own: gamedata/cache/files/private/cas/
//                                                       custom.s3skater, written when you finish Edit Skater) as OUT_DIR/skater.json
//                                                       in the rig's format, on its body shape, with each part's colour texture in
//                                                       OUT_DIR/textures (cosmetic_garments.py workspace)
//   skate3_cosmetics_tool check FOLDER                  a pack folder (info.json + mod/) or a folder of packs: what the game makes of it
//                                                       (each item's part, texture and shading: the game's, or PBR with its maps)
// Options before the command: --game-data DIR (the data folder holding content/createacharacter.big; default: your Skate 3 files
// as the game finds them), --dlc-dir DIR (the DLC packs; default as the game).
#include "skate3/assets/cas_parts.hpp"
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/create_skater.hpp"
#include "skate3/assets/custom_cosmetics.hpp"
#include "skate3/assets/foreign_cosmetics.hpp"
#include "skate3/assets/skater_model.hpp"
#include "skate3/io/long_path.hpp"

#include <algorithm>
#include <cmath>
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
// The rig as tools/blender/cosmetic_garments.py imports it: the skin's joints (names, parents, inverse binds), then one mesh
// per material, named by `names`: positions, normals (N = T x B of the native frame), UVs, joints, weights and triangles;
// `textures` (one per material, "" none): the image beside the JSON the mesh shows; a cut-out material its alpha cutoff.
std::string rig_json(const SkaterModel& skater, const std::vector<std::string>& names, const std::vector<std::string>& textures = {}) {
    const auto& skin = *skater.skin;
    std::string out = "{\"joints\":[";
    const auto num = [&](double v) { char b[32]; std::snprintf(b, sizeof b, "%.7g", v); out += b; };
    for (std::size_t j = 0; j < skin.joint_names.size(); ++j) {
        out += j ? ",{" : "{";
        out += "\"name\":\"" + skin.joint_names[j] + "\",\"parent\":" + std::to_string(skin.joint_parents[j]) + ",\"inverse_bind\":[";
        for (int k = 0; k < 16; ++k) { if (k) out += ','; num(skin.inverse_bind[j][static_cast<std::size_t>(k)]); }
        out += "]}";
    }
    out += "],\"meshes\":[";
    for (std::uint32_t mat = 1; mat <= skater.materials.size(); ++mat) { // one mesh per part (its material)
        std::vector<std::uint32_t> map(skater.vertices.size(), UINT32_MAX), used;
        for (std::size_t t = 0; t + 2 < skater.indices.size(); t += 3)
            if (skater.vertices[skater.indices[t]].material == mat)
                for (int c = 0; c < 3; ++c) {
                    const auto v = skater.indices[t + static_cast<std::size_t>(c)];
                    if (map[v] == UINT32_MAX) { map[v] = static_cast<std::uint32_t>(used.size()); used.push_back(v); }
                }
        out += mat > 1 ? ",{" : "{";
        out += "\"name\":\"" + names[mat - 1] + "\",";
        if (mat <= textures.size() && !textures[mat - 1].empty()) out += "\"texture\":\"" + textures[mat - 1] + "\",";
        if (skater.materials[mat - 1].alpha_mode) out += "\"alpha_cutoff\":" + std::to_string(skater.materials[mat - 1].alpha_cutoff) + ",";
        out += "\"positions\":[";
        for (std::size_t i = 0; i < used.size(); ++i) for (int k = 0; k < 3; ++k) { if (i || k) out += ','; num(skater.vertices[used[i]].position[k]); }
        out += "],\"normals\":["; // N = cross(T, B) of the native frame (normal = T, decal_uv + tangent_frame = B)
        for (std::size_t i = 0; i < used.size(); ++i) {
            const auto& v = skater.vertices[used[i]];
            if (!skater.native_frames) { for (int k = 0; k < 3; ++k) { if (i || k) out += ','; num(v.normal[k]); } continue; }
            float bz; std::memcpy(&bz, v.tangent_frame, sizeof bz);
            const float t[3] = {v.normal[0], v.normal[1], v.normal[2]}, b[3] = {v.decal_uv[0], v.decal_uv[1], bz};
            float n[3] = {t[1] * b[2] - t[2] * b[1], t[2] * b[0] - t[0] * b[2], t[0] * b[1] - t[1] * b[0]};
            const float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            for (int k = 0; k < 3; ++k) { if (i || k) out += ','; num(l > 1e-8f ? n[k] / l : 0.0); }
        }
        out += "],\"uvs\":[";
        for (std::size_t i = 0; i < used.size(); ++i) for (int k = 0; k < 2; ++k) { if (i || k) out += ','; num(skater.vertices[used[i]].uv[k]); }
        out += "],\"joints\":[";
        for (std::size_t i = 0; i < used.size(); ++i) for (int k = 0; k < 4; ++k) { if (i || k) out += ','; out += std::to_string(skin.joints[used[i]][static_cast<std::size_t>(k)]); }
        out += "],\"weights\":[";
        for (std::size_t i = 0; i < used.size(); ++i) for (int k = 0; k < 4; ++k) { if (i || k) out += ','; num(skin.weights[used[i]][static_cast<std::size_t>(k)]); }
        out += "],\"indices\":[";
        bool first = true;
        for (std::size_t t = 0; t + 2 < skater.indices.size(); t += 3)
            if (skater.vertices[skater.indices[t]].material == mat)
                for (int c = 0; c < 3; ++c) { if (!first) out += ','; first = false; out += std::to_string(map[skater.indices[t + static_cast<std::size_t>(c)]]); }
        out += "]}";
    }
    out += "]}";
    return out;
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
        std::printf("usage: skate3_cosmetics_tool [--game-data DIR] [--dlc-dir DIR] aliases | list [TEXT] | template MODEL OUT.png [0xMATERIAL] | check FOLDER | rig OUT.json MODEL... | skater IN.s3skater OUT_DIR\n");
        return 2;
    }
    // ==== custom meshes ==== (user 2026-11-29: "make a blender file that has my current skater ... with a collection called items")
    // a skater the game built, as the rig: its parts on its body shape, each part's colour texture (the tinted base colour the
    // game's approximate path draws) beside it. Needs no game data: the bundle has it all.
    if (args[0] == "skater") {
        if (args.size() < 3) { std::printf("skater IN.s3skater OUT_DIR\n"); return 2; }
        try {
            const auto skater = load_skater_model(fs::path(args[1]));
            if (!skater.skin) { std::printf("%s is not a skinned skater\n", args[1].c_str()); return 1; }
            const fs::path out = args[2];
            std::error_code made;
            skate3::io::create_directories(out / "textures", made);
            std::vector<std::string> names, textures;
            std::size_t images = 0;
            for (const auto& m : skater.materials) {
                auto slot = m.name.starts_with("Retail_") ? m.name.substr(7) : m.name; // the part's slot (CasLiveSkater names)
                textures.emplace_back();
                if (m.albedo && m.albedo <= skater.textures.size() && skater.textures[m.albedo - 1].width) {
                    const auto file = "textures/" + slot + ".png";
                    if (!write_png_file(out / file, skater.textures[m.albedo - 1])) { std::printf("could not write %s\n", (out / file).string().c_str()); return 1; }
                    textures.back() = file;
                    ++images;
                }
                names.push_back(std::move(slot));
            }
            const auto text = rig_json(skater, names, textures);
            skate3::io::ofstream file(out / "skater.json", std::ios::binary | std::ios::trunc);
            if (!file.write(text.data(), static_cast<std::streamsize>(text.size()))) { std::printf("could not write %s\n", (out / "skater.json").string().c_str()); return 1; }
            std::printf("%zu joints, %zu parts (%zu textured), %zu vertices -> %s\n", skater.skin->joint_names.size(), names.size(), images,
                        skater.vertices.size(), (out / "skater.json").string().c_str());
            for (const auto& n : names) std::printf("  %s\n", n.c_str());
            return 0;
        } catch (const std::exception& e) { std::printf("%s: %s\n", args[1].c_str(), e.what()); return 1; }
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
        // ==== item codes ==== (HOST, 2026-12-02) opened as the game opens it: the marquee items (marquee.big) and Skate 2 / Skate 1's (when
        // SKATE2_DATA / SKATE1_DATA or the config set them up) are listed and templated too, as a pack can name them by code
        const ForeignCasPaths foreign{};
        const auto sources = open_cas_sources(cac, find_dlc_bigs(), &foreign);
        const auto& db = *sources->db;
        // an item code from Edit Skater's Ctrl+C ("0x<model>:0x<variant>"): the model, and the variant for `template`
        for (std::size_t i = 1; i < args.size(); ++i)
            if (const auto colon = args[i].find(':'); colon != std::string::npos && lower(args[i]).starts_with("0x")) {
                const auto variant = args[i].substr(colon + 1);
                args[i].resize(colon);
                if (args[0] == "template" && i == 1 && args.size() == 3) args.push_back(variant);
            }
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
                const auto id_text = "0x" + hex16(k);
                if (!filter.empty() && lower(m.slot).find(filter) == std::string::npos && lower(m.name).find(filter) == std::string::npos &&
                    id_text.find(filter) == std::string::npos) continue;
                std::printf("%-11s %-44s 0x%s gender=%s top=%s", m.slot.c_str(), m.name.c_str(), hex16(k).c_str(), m.attribute("Gender").c_str(),
                            m.attribute("TopType").c_str());
                // which arms / legs a garment shows (the body part Edit Skater wears with it) and which kind a body part is
                for (const char* a : {"ArmModelRequired", "LegModelRequired", "ArmModelType", "LegModelType"})
                    if (const auto v = m.attribute(a); !v.empty()) std::printf(" %s=%s", a, v.c_str());
                std::printf("\n");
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
        if (args[0] == "rig") { // ==== custom meshes ==== the models composed on one skeleton, for modelling in Blender
            if (args.size() < 3) { std::printf("rig OUT.json MODEL...\n"); return 2; }
            std::vector<CasPartGeometry> geometry;
            std::vector<std::string> names;
            for (std::size_t a = 2; a < args.size(); ++a) {
                std::uint64_t id = 0;
                const auto* m = resolve(db, args[a], &id);
                if (!m) { std::printf("no model %s\n", args[a].c_str()); return 1; }
                const auto bytes = sources->read(cas_model_path(*m));
                if (!bytes) { std::printf("model %s not found in the game data\n", m->name.c_str()); return 1; }
                geometry.push_back(read_cas_part_geometry(*bytes, m->slot, false));
                names.push_back(m->slot + "/" + m->name);
            }
            std::vector<const CasPartGeometry*> parts;
            for (const auto& g : geometry) parts.push_back(&g);
            const auto skater = compose_cas_skater(parts, {});
            const auto out = rig_json(skater, names);
            skate3::io::ofstream file(fs::path(args[1]), std::ios::binary | std::ios::trunc);
            if (!file.write(out.data(), static_cast<std::streamsize>(out.size()))) { std::printf("could not write %s\n", args[1].c_str()); return 1; }
            std::printf("%zu joints, %zu models, %zu vertices -> %s\n", skater.skin->joint_names.size(), names.size(), skater.vertices.size(), args[1].c_str());
            return 0;
        }
        if (args[0] == "parts") { // Edit Skater's parts of a model: their wear-style group and the fields that decide it
            if (args.size() < 2) { std::printf("parts MODEL\n"); return 2; }
            std::uint64_t id = 0;
            const auto* m = resolve(db, args[1], &id);
            if (!m) { std::printf("no model %s\n", args[1].c_str()); return 1; }
            if (!sources->part_recipe) { std::printf("the game data has no part table\n"); return 1; }
            cac::PartDb parts;
            std::vector<int> mounted;
            for (const auto& r : sources->recipes) mounted.push_back(r.version);
            parts.load_recipe(*sources->part_recipe, mounted, sources->version());
            add_custom_cosmetic_parts(parts);
            const auto model = hex16(id);
            const auto flag = [](const cac::Part& p, cac::Flag f) { return p.flags[f] == cac::missing8 ? '-' : p.flag(f) ? '1' : '0'; };
            for (const auto& p : parts.parts) {
                if (p.model != model) continue;
                std::string group;
                for (const int g : parts.wear_style_parts(p)) {
                    const auto& q = parts.parts[static_cast<std::size_t>(g)];
                    if (g == p.index) continue;
                    const auto om = db.models.find(std::strtoull(q.model.c_str(), nullptr, 16));
                    group += std::string(group.empty() ? "" : ", ") + (om == db.models.end() ? q.model : om->second.name) + "/" + q.material +
                             (q.flag(cac::is_used_in_game) ? "(in game)" : "");
                }
                std::printf("%s ingame=%c defaultstyle=%c colour=%c logo=%c style=%s variant=%s alternate=%s | group: %s\n", p.material.c_str(),
                            flag(p, cac::is_used_in_game), flag(p, cac::is_default_wear_style), flag(p, cac::is_colourizable),
                            flag(p, cac::is_logoable), parts.text(p, cac::style_subcategory).c_str(), parts.text(p, cac::material_variant_name).c_str(),
                            parts.text(p, cac::alternate_material_name).c_str(), group.empty() ? "-" : group.c_str());
            }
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
            for (const auto& m : custom_cosmetic_models()) { // ==== mesh wear styles ====
                std::size_t n = 0;
                for (const auto& p : parts.parts) n += p.model == hex16(m.model);
                std::printf("%s \"%s\": a wear style of %s %s, %zu parts in Edit Skater, mesh %s%s\n", m.pack.c_str(), m.name.c_str(), m.slot.c_str(),
                            m.base_name.c_str(), n, m.mesh.filename().string().c_str(),
                            m.skin_mesh.empty() ? "" : (", torso skin " + m.skin_mesh.filename().string()).c_str());
                bad += n == 0;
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
