#pragma once
// ==== online ==== A Skate 2 Rust port player's skater, built from Skate 2's own game data at run time
// (research/ONLINE.md "Other players' skaters"). Its Recipe carries the game's own character recipe (online/remote_look.hpp
// Skate2Look): per component the model's LODs, each naming its mesh file and its material's textures by id, inside Skate 2's
// data/content/<category>.big (createacharacter or marquee; assets/skate2_data.hpp):
//   mesh     data\content\<category>\model\<schema>\<component>\0x<arena id>.rx2
//   texture  data\content\<category>\texture\0x<texture id>.rx2
// (Rust crates/skate2-formats/src/recipe.rs asset_requests). RECOVERED by reading every part file of both games (side-session
// notes online-skater-trace.md 2.7): Skate 2's part meshes and textures are the same RW4 format as Skate 3's, and every shader
// variant a Skate 2 skater part names exists in Skate 3's material_character class. So the parts go through this port's own
// part reader, texture decoder and native bank builder (assets/cas_parts.hpp), as a pro's do (marquee_skater.hpp).
// PROVISIONAL: a Skate 2 material is shaded by the effect SKATE 3's vault gives its variant; no cloth; the board parts are
// skipped (a puppet rides the shared board).
// The body shape of a created skater (RECOVERED from the Rust port's reconstruction of CACPresEntity's blend job,
// crates/skate2-core/src/rendering/character_morph.rs; not checked against a picture of the Rust game): the recipe carries 21
// weights; a mesh's morph targets are put in the order of the body zone their name starts with (Skate2Characters::morph_zones;
// "global_fat..." counts as "fat"; a target of no zone is left out), and the k-th target in that order takes the k-th weight
// (the game hands its sorted targets the weights in sequence, not by zone), added to the positions when above 0.001.
#include "cas_live_skater.hpp"
#include "skate3/assets/cas_parts.hpp"
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/skate2_data.hpp"
#include "skate3/online/remote_look.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

namespace skate3::viewer::host {

struct Skate2Skater {
    assets::SkaterModel model;
    std::vector<assets::MaterialMap> maps;
    std::size_t parts = 0, banks = 0, shaped = 0; // shaped: parts whose body morph targets were applied
    std::vector<std::string> notes; // a part or texture that was left out or fell back
};

// Throws when the data lacks the category's archive or no part could be read.
inline Skate2Skater build_skate2_skater(const skate3::online::Skate2Look& look, const assets::Skate2Characters& data, const assets::CasBankContext& banks) {
    if (!data.has(look.category)) throw std::runtime_error("the Skate 2 data has no " + look.category + ".big");
    const auto id_file = [](std::uint64_t id) {
        char hex[24];
        std::snprintf(hex, sizeof hex, "0x%016llx", static_cast<unsigned long long>(id));
        return std::string(hex) + ".rx2";
    };
    Skate2Skater out;
    // ==== online ==== a part from the Rust port's linked Skate 3 data (user 2026-11-24: a player "invis", a floating head;
    // the log: "Arm: not in the Skate 2 data (...cas_db\\Arm\\0x00000dca03e38811.rx2)"): its recipe names Skate 3's own
    // cas_db files under the same paths, which Skate 2's archives do not hold and this game's own character archives
    // (createacharacter.big and the DLC's, assets::cas_sources) do. Skate 2's first; `skate3` says where it came from.
    const auto skate3_parts = look.category == "createacharacter" ? assets::cas_sources() : nullptr;
    const auto read_part = [&](const std::string& path, bool& skate3) -> std::optional<std::vector<std::uint8_t>> {
        skate3 = false;
        if (auto bytes = data.read(look.category, path)) return bytes;
        if (!skate3_parts) return std::nullopt;
        std::string own = path;
        for (char& c : own) c = c == '\\' ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        auto bytes = skate3_parts->read(own);
        skate3 = bytes.has_value();
        return bytes;
    };
    std::vector<assets::CasPartGeometry> parts;
    std::vector<std::pair<std::string, assets::SkateTexture>> albedo;
    std::vector<std::string> masked; // Retail_<slot> whose material binds an alpha map: MASK at 0.5 (as CasLiveSkater)
    std::vector<const skate3::online::Skate2Look::Component*> order;
    for (const auto& component : look.components) order.push_back(&component);
    std::stable_sort(order.begin(), order.end(), [](const auto* a, const auto* b) { return a->name < b->name; }); // slot-name order, as Edit Skater composes
    for (const auto* component : order) {
        const std::string& slot = component->name;
        if (slot.starts_with("Skate")) continue; // SkateBoard / SkateTruck / SkateWheel
        if (std::any_of(parts.begin(), parts.end(), [&](const assets::CasPartGeometry& g) { return g.slot == slot; })) { out.notes.push_back(slot + ": a second part of the slot left out"); continue; }
        if (component->models.empty()) continue;
        const auto& model = component->models.front();
        const skate3::online::Skate2Look::Lod* lod = nullptr; // the highest detail the recipe lists (level 0)
        for (const auto& candidate : model.lods)
            if (!lod || candidate.level < lod->level) lod = &candidate;
        if (!lod) continue;
        const std::string mesh = "data\\content\\" + look.category + "\\model\\" + look.schema + "\\" + slot + "\\" + id_file(lod->arena);
        assets::CasPartGeometry g;
        try {
            bool skate3 = false;
            const auto bytes = read_part(mesh, skate3);
            if (!bytes) throw std::runtime_error("not in the Skate 2 data or this game's (" + mesh + ")");
            g = assets::read_cas_part_geometry(*bytes, slot, skate3); // a Skate 3 part: Skate 3's own hair UV rule
            if (skate3) out.notes.push_back(slot + ": Skate 3's own part (the player wears Skate 3 clothing)");
        } catch (const std::exception& e) { out.notes.push_back(slot + ": " + e.what()); continue; }
        if (look.morphs.size() == 21 && !g.morphs.empty()) {
            const auto& zones = data.morph_zones();
            std::vector<std::pair<std::size_t, const assets::CasMorphTarget*>> ordered; // (zone, target)
            for (const auto& target : g.morphs) {
                const std::string_view name = target.name.starts_with("global_fat") ? std::string_view("fat") : std::string_view(target.name);
                for (std::size_t zone = 0; zone < zones.size(); ++zone)
                    if (!zones[zone].empty() && name.starts_with(zones[zone])) { ordered.emplace_back(zone, &target); break; }
            }
            std::stable_sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            bool twice = false;
            for (std::size_t k = 1; k < ordered.size(); ++k) twice = twice || ordered[k].first == ordered[k - 1].first;
            if (twice) out.notes.push_back(slot + ": two morph targets of one body zone (shape left neutral)");
            else {
                std::size_t applied = 0;
                for (std::size_t k = 0; k < ordered.size(); ++k) {
                    const float weight = look.morphs[k];
                    const auto& delta = ordered[k].second->position;
                    if (!(weight > 0.001f) || delta.size() != g.model.vertices.size()) continue;
                    for (std::size_t i = 0; i < delta.size(); ++i)
                        for (unsigned axis = 0; axis < 3; ++axis) g.model.vertices[i].position[axis] += delta[i][axis] * weight;
                    ++applied;
                }
                if (applied) ++out.shaped;
            }
        }
        g.morphs.clear();
        const skate3::online::Skate2Look::Material* material = !lod->instances.empty() && !lod->instances.front().empty() ? &lod->instances.front().front() : nullptr;
        if (material) {
            assets::CasPartMaterialInput in;
            in.slot = slot;
            in.shader_variant = g.shader_variant;
            for (const auto& parameter : material->parameters) {
                const std::string& channel = parameter.channel;
                if (channel != "diffuse" && channel != "normal" && channel != "specular" && channel != "alpha" && channel != "decal" && channel != "decal2") continue;
                if (std::any_of(in.textures.begin(), in.textures.end(), [&](const auto& t) { return t.first == channel; })) continue;
                try {
                    bool skate3 = false;
                    const auto bytes = read_part("data\\content\\" + look.category + "\\texture\\" + id_file(parameter.texture), skate3);
                    if (!bytes) throw std::runtime_error("texture not in the Skate 2 data or this game's");
                    in.textures.emplace_back(channel, assets::decode_cas_texture(*bytes, "Retail_" + slot + "_" + channel));
                    if (channel == "alpha") masked.push_back("Retail_" + slot);
                } catch (const std::exception& e) { out.notes.push_back(slot + " " + channel + ": " + e.what()); }
            }
            // the colour the player gave the part: the customization bound to this model and material
            for (const auto& colour : look.colours)
                if (colour.model == model.asset && colour.material == material->asset) { in.tint = std::array<std::array<float, 3>, 2>{colour.base, colour.highlight}; break; }
            // A map Skate 3's effect for this variant samples and Skate 2's material does not have (its skin has no specular
            // map). PROVISIONAL: a flat one stands in (a dim specular, a flat normal, an opaque alpha), so the part keeps
            // its native bank, lit and shadowed like the rest, instead of falling to the approximate path.
            for (const auto& channel : assets::cas_part_missing_channels(in, banks)) {
                assets::SkateTexture flat;
                flat.name = "Retail_" + slot + "_" + channel;
                flat.width = flat.height = 1;
                if (channel == "normal") flat.rgba = {128, 128, 255, 128};
                else if (channel == "alpha") flat.rgba = {255, 255, 255, 255};
                else flat.rgba = {38, 38, 38, 255};
                in.textures.emplace_back(channel, std::move(flat));
                out.notes.push_back(slot + ": no " + channel + " map in Skate 2's material (a flat one stands in)");
            }
            const assets::SkateTexture* diffuse = nullptr;
            for (const auto& [channel, texture] : in.textures)
                if (channel == "diffuse") diffuse = &texture;
            try {
                auto built = assets::build_cas_part_material(in, banks);
                out.maps.insert(out.maps.end(), built.maps.begin(), built.maps.end());
                albedo.emplace_back("Retail_" + slot, std::move(built.albedo));
                ++out.banks;
            } catch (const std::exception& e) {
                out.notes.push_back(slot + " (" + g.shader_variant + "): " + e.what() + " (approximate shading)");
                if (diffuse) albedo.emplace_back("Retail_" + slot, *diffuse);
            }
        } else out.notes.push_back(slot + ": no material");
        parts.push_back(std::move(g));
    }
    if (parts.empty()) throw std::runtime_error("no part of the Skate 2 character could be read");
    std::vector<const assets::CasPartGeometry*> raw;
    for (const auto& p : parts) raw.push_back(&p);
    const std::vector<std::uint8_t> rigid(parts.size(), std::uint8_t{0}); // no cloth on a puppet
    out.model = assets::compose_cas_skater(raw, assets::CasMorphValues{}, {}, rigid);
    out.parts = parts.size();
    for (auto& mat : out.model.materials)
        if (std::find(masked.begin(), masked.end(), mat.name) != masked.end()) { mat.alpha_mode = 1; mat.alpha_cutoff = .5f; }
    for (auto& [name, texture] : albedo) // the approximate path's base colour (the native path reads the banks)
        for (auto& mat : out.model.materials)
            if (mat.name == name && texture.width) { out.model.textures.push_back(texture); mat.albedo = static_cast<std::uint32_t>(out.model.textures.size()); }
    return out;
}

} // namespace skate3::viewer::host
