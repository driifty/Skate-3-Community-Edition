#pragma once
// ==== online ==== This game's skater as a Skate 2 Rust port game's character (online/remote_look.hpp encode_skate2_look,
// research/ONLINE.md "Our skater in a Skate 2 game"). HOST (user 2026-11-29: Skate 2 players see this game's player as their
// default skater). A Skate 2 game rebuilds a player from that player's recipe, skinning tables and rig, reading every part file
// the recipe names from its own mounts; with Skate 3's data linked those hold Skate 3's createacharacter.big, under the same paths
// Skate 3's recipes name. So a skater Skate 3 itself renders from a recipe (a created skater's CAC record, the default skater's
// SavedRecipeFallbackMale) goes as that recipe with Skate 2's customizations, and the skinning tables and rig are built the way
// the Rust game builds its own (Rust crates/skate2-core/src/assets/character.rs build_skinning_state_without, rendering/skater/
// skater_presentation_selected_runtime.rs submitted_frame), from the part models (assets::read_rx2_model_skin) and the wire's
// hierarchy (online_play::Rig: Skate 2's 148-bone presentation hierarchy in its own order, its RIG_TPOSE locals).
#include "cas_live_skater.hpp"
#include "online_play.hpp"
#include "skate3/assets/cas_parts.hpp"
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/create_skater.hpp"
#include "skate3/assets/save_cac.hpp"
#include "skate3/assets/save_cac_recipe.hpp"
#include "skate3/online/remote_look.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace skate3::viewer::host {

struct Skate2LookOut {
    skate3::online::Bytes bytes;         // the Recipe message (empty when it could not be built: `error`)
    std::string error;
    std::size_t parts = 0, fallback = 0; // skinned parts; model bones the hierarchy lacks (bound to the hips)
    bool recipe_rebuilt = false;         // the record's recipe held other parts than this game draws: rebuilt from the drawn ones
    std::size_t tints = 0;               // part colours sent
    bool tints_drawn = false;            // true: the tints this game draws (the profile's); false: the record's colour list
    std::size_t weights = 0;             // body weights sent (positions a part's target takes one from)
    std::size_t weight_conflicts = 0;    // positions where parts wanted different weights (the most parts' value went)
    std::size_t unshaped = 0;            // shaped targets (weight above 0.001 here) of no Skate 2 body zone: drawn unshaped there
    std::vector<std::string> trace;      // per part and per weight, for SKATE3_ONLINE_LOOK_TRACE
};

// `record`: a CAC record with its recipe (what Skate 3 renders). `profile_text`: the skater's profile text (what this game draws:
// its parts, the tint each takes and the body values, CasLiveSkater::parse). `skate2_zones`: Skate 2's 21 morph zone keywords
// (Skate2Characters::morph_zones; null without Skate 2's data: no body weights are sent). `own_look`: this game's own look
// (encode_skate3_look), carried along for this game's receivers.
inline Skate2LookOut build_skate2_look(const assets::CacRecordData& record, const online_play::Rig& rig, std::string_view profile_text,
                                       const std::array<std::string, 21>* skate2_zones, const skate3::online::Bytes& own_look) {
    namespace net = skate3::online;
    Skate2LookOut out;
    try {
        if (!rig.usable()) throw std::runtime_error("the wire's hierarchy is not known (" + rig.problem + ")");
        if (record.recipe.empty()) throw std::runtime_error("the record has no recipe");
        // the hierarchy in wire order (Skate 2's SkaterPresentationDB order)
        const std::size_t n = online_play::wire_bones;
        std::vector<std::string> names(n);
        net::Skate2LookWrite w;
        w.parents.assign(n, -1);
        w.bind.resize(n);
        std::vector<bool> placed(n, false);
        for (std::size_t b = 0; b < rig.names.size(); ++b) {
            const int wire = rig.wire[b];
            if (wire < 0) continue;
            const auto at = static_cast<std::size_t>(wire);
            if (at >= n) throw std::runtime_error("a wire index outside the hierarchy");
            names[at] = rig.names[b];
            const int parent = rig.parents[b];
            w.parents[at] = parent < 0 ? -1 : rig.wire[static_cast<std::size_t>(parent)];
            if (parent >= 0 && w.parents[at] < 0) throw std::runtime_error("bone " + rig.names[b] + " hangs from a helper bone");
            const auto& s = rig.bind[b];
            w.bind[at] = {s.scale[0], s.scale[1], s.scale[2], s.scale[3], s.rotation[0], s.rotation[1], s.rotation[2], s.rotation[3],
                          s.translation[0], s.translation[1], s.translation[2], s.translation[3]};
            placed[at] = true;
        }
        if (std::find(placed.begin(), placed.end(), false) != placed.end()) throw std::runtime_error("the wire's hierarchy has a gap");
        const auto bone = [&](std::string_view upper_name) -> std::uint64_t {
            for (std::size_t k = 0; k < n; ++k) if (names[k] == upper_name) return k;
            throw std::runtime_error("no " + std::string(upper_name) + " bone in the hierarchy");
        };
        w.hips = bone("HIPS");
        w.board = bone("SKATEBOARD_ROOT");
        static constexpr std::array<std::string_view, 14> kTwist{"LEFTARM", "LEFTARMTWIST", "LEFTFOREARM", "LEFTFOREARMTWIST", "LEFTFOREARMTWIST1",
                                                                  "LEFTUPLEG", "LEFTUPLEGTWIST", "RIGHTARM", "RIGHTARMTWIST", "RIGHTFOREARM",
                                                                  "RIGHTFOREARMTWIST", "RIGHTFOREARMTWIST1", "RIGHTUPLEG", "RIGHTUPLEGTWIST"};
        for (std::size_t k = 0; k < kTwist.size(); ++k) w.twist[k] = bone(kTwist[k]);
        // The recipe: the parts this game draws. The profile's parts are the record's after CASAssembler::Correct (the arms a
        // shirt's sleeves ask for, the legs the pants ask for ...), which Edit Skater's save does not write into the record, so
        // the record's recipe can hold others (user 2026-11-29: "shirt is clipping" in a Skate 2 game: the recipe kept a tank
        // top's bare arms under a tee). When the recipe's parts are not the drawn ones, it is rebuilt from them as Edit
        // Skater's Finish builds one (build_cac_recipe); a part the database lacks (a DLC part) keeps the record's.
        const auto drawn = CasLiveSkater::parse(profile_text);
        const auto sources = assets::cas_sources();
        if (!sources) throw std::runtime_error("this game's character archives are not open");
        std::vector<std::uint8_t> recipe = record.recipe;
        if (!drawn.parts.empty()) {
            const auto stored = net::recipe_components(record.recipe);
            bool same = stored.size() == drawn.parts.size();
            for (const auto& p : drawn.parts) {
                const auto c = std::find_if(stored.begin(), stored.end(), [&](const auto& s) { return s.name == p.slot; });
                if (c == stored.end() || c->models.empty() || c->models.front().asset != p.asset) {
                    same = false;
                    char t[64];
                    std::snprintf(t, sizeof t, " %016llx, drawn %016llx", c == stored.end() || c->models.empty() ? 0ull : static_cast<unsigned long long>(c->models.front().asset),
                                  static_cast<unsigned long long>(p.asset));
                    out.trace.push_back("recipe's " + p.slot + (c == stored.end() ? std::string(": none") : std::string(":") + t));
                }
            }
            if (!same) {
                assets::CacRecordData worn = record;
                worn.installed.fill(assets::CacPartId{});
                for (const auto& p : drawn.parts) {
                    int s = 0;
                    while (s < assets::cac::slot_count && p.slot != assets::cac::slot_name(s)) ++s;
                    if (s == assets::cac::slot_count) throw std::runtime_error("the profile names a slot this game lacks: " + p.slot);
                    worn.installed[static_cast<std::size_t>(s)] = {p.asset, p.material};
                }
                if (!sources->db) out.trace.push_back("recipe kept: no part database");
                else if (auto rebuilt = assets::build_cac_recipe(worn, *sources->db)) { recipe = std::move(*rebuilt); out.recipe_rebuilt = true; }
                else out.trace.push_back("recipe kept: a drawn part is not in the part database");
            }
        }
        // the recipe's parts at LOD 0: each model's skinning (build_skinning_state_without, level 0)
        std::string schema;
        const auto components = net::recipe_components(recipe, &schema);
        const auto upper = [](std::string s) { for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); return s; };
        const auto lower = [](std::string s) { for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; };
        // morph targets: the part model's (read_cas_part_geometry), empty with `targets_error` when it cannot be read
        struct Skinned { std::size_t component; assets::Rx2ModelSkin skin; std::vector<std::uint64_t> remap; std::vector<std::string> targets; std::string targets_error; };
        std::vector<Skinned> skinned;
        bool have_bounds = false;
        std::array<float, 3> lo{}, hi{};
        for (std::size_t c = 0; c < components.size(); ++c)
            for (std::size_t m = 0; m < components[c].models.size(); ++m)
                for (std::size_t l = 0; l < components[c].models[m].lods.size(); ++l) {
                    const auto& lod = components[c].models[m].lods[l];
                    if (lod.level != 0) continue;
                    char hex[24];
                    std::snprintf(hex, sizeof hex, "0x%016llx", static_cast<unsigned long long>(lod.arena));
                    const std::string path = lower("data/content/createacharacter/model/" + schema + "/" + components[c].name + "/" + hex + ".rx2");
                    const auto bytes = sources->read(path);
                    if (!bytes) throw std::runtime_error("no part file " + path);
                    Skinned s{c, assets::read_rx2_model_skin(*bytes), {}, {}, {}};
                    if (skate2_zones) try {
                        for (const auto& t : assets::read_cas_part_geometry(*bytes, components[c].name).morphs) s.targets.push_back(t.name);
                    } catch (const std::exception& e) { s.targets_error = e.what(); }
                    net::Skate2LookWrite::Part part{c, m, l, {}, 0, s.skin.total_bone_count};
                    for (const auto& name : s.skin.bones) {
                        const std::string u = upper(name);
                        std::optional<std::uint64_t> h;
                        for (std::size_t k = 0; k < n && !h; ++k) if (names[k] == u) h = k;
                        // Skate 3's helper bones stand in for their limbs (Rust skate3.rs, character.rs 396-403), else the hips
                        if (!h && (u == "LEFTSHOULDERHLP" || u == "RIGHTSHOULDERHLP" || u == "LEFTUPLEGHLP" || u == "RIGHTUPLEGHLP"))
                            h = bone(u == "LEFTSHOULDERHLP" ? "LEFTARM" : u == "RIGHTSHOULDERHLP" ? "RIGHTARM" : u == "LEFTUPLEGHLP" ? "LEFTUPLEG" : "RIGHTUPLEG");
                        if (!h) { h = w.hips; ++part.fallback; }
                        part.remap.push_back(*h);
                    }
                    out.fallback += part.fallback;
                    s.remap = part.remap;
                    w.parts.push_back(std::move(part));
                    for (unsigned k = 0; k < 3; ++k) {
                        if (!have_bounds || s.skin.minimum[k] < lo[k]) lo[k] = s.skin.minimum[k];
                        if (!have_bounds || s.skin.maximum[k] > hi[k]) hi[k] = s.skin.maximum[k];
                    }
                    have_bounds = true;
                    skinned.push_back(std::move(s));
                }
        if (skinned.empty()) throw std::runtime_error("the recipe has no part at LOD 0");
        out.parts = skinned.size();
        // FillInvBPBuffer: identity, then the parts in RwHash32 order of their component's name, each bone written where the
        // hierarchy bone has its name (the last part wins)
        constexpr net::Skate2LookWrite::Matrix identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        w.hierarchy_inverse_bind.assign(n, identity);
        const auto rw_hash32 = [](std::string_view s) { std::uint32_t h = 0x811C9DC5u; for (const unsigned char ch : s) h = (h * 0x01000193u) ^ ch; return h; };
        std::vector<const Skinned*> order;
        for (const auto& s : skinned) order.push_back(&s);
        std::stable_sort(order.begin(), order.end(), [&](const Skinned* a, const Skinned* b) {
            return rw_hash32(components[a->component].name) < rw_hash32(components[b->component].name); });
        for (const auto* s : order)
            for (std::size_t j = 0; j < s->skin.bones.size(); ++j) {
                const auto h = static_cast<std::size_t>(s->remap[j]);
                if (names[h] == upper(s->skin.bones[j])) w.hierarchy_inverse_bind[h] = s->skin.inverse_bind[j];
            }
        w.bounds = {lo[0], lo[1] - 1.f, lo[2], hi[0], hi[1] - 1.f, hi[2]};
        // Skate 2's customizations: the gender, the part tints, no stamps of its own (the recipe's parts already carry their
        // decals), and the body weights
        w.skate3_recipe = recipe;
        w.male = record.custom.male;
        const auto hex = [](std::uint64_t v) { char t[20]; std::snprintf(t, sizeof t, "%016llx", static_cast<unsigned long long>(v)); return std::string(t); };
        // A Skate 2 game tints a mesh with the colour whose model and material ids are the recipe model's and the mesh's LOD
        // material's (Rust character_material_admission.rs view), whatever the part. This game (CASAssembler::CorrectColours,
        // create_skater.cpp colour_target) tints a hat, top, socks or pants only when that part IsColourizable, and the record
        // keeps a zone's colour bound to whatever part the slot holds (user 2026-11-29: plain jeans showed red in a Skate 2
        // game). So the tints sent are the ones this game draws, the profile's, each bound to the recipe's part of its slot
        // (the component of that name: every model, every LOD 0 material). A profile without parts leaves the record's list.
        if (!drawn.parts.empty()) {
            out.tints_drawn = true;
            static constexpr std::array<std::pair<std::string_view, std::int32_t>, 9> kZone{{{"Hat", 0}, {"Hair", 1}, {"Rostral", 2}, {"Arm", 3}, {"Leg", 4},
                                                                                            {"InnerTorso", 5}, {"OuterTorso", 9}, {"Sock", 10}, {"Pants", 12}}};
            for (const auto& [slot, tint] : drawn.tints) {
                const auto comp = std::find_if(components.begin(), components.end(), [&](const auto& c) { return c.name == slot; });
                if (comp == components.end()) { out.trace.push_back("tint of " + slot + ": the recipe has no such part, not sent"); continue; }
                std::int32_t key = 0;
                for (const auto& [name, zone] : kZone) if (name == slot) key = zone;
                std::vector<std::pair<std::uint64_t, std::uint64_t>> bound; // (model, material)
                for (const auto& model : comp->models)
                    for (const auto& lod : model.lods)
                        if (lod.level == 0)
                            for (const auto& inst : lod.instances)
                                if (!inst.empty() && std::find(bound.begin(), bound.end(), std::pair{model.asset, inst.front().asset}) == bound.end())
                                    bound.emplace_back(model.asset, inst.front().asset);
                std::ostringstream line;
                line << "tint of " << slot << ": " << tint[0][0] << ',' << tint[0][1] << ',' << tint[0][2] << " on";
                for (const auto& [model, material] : bound) {
                    w.colours.push_back({key, tint[0], tint[1], model, material});
                    line << ' ' << hex(model) << '/' << hex(material);
                }
                if (bound.empty()) line << " no LOD 0 material: not sent";
                out.trace.push_back(line.str());
            }
        } else
            for (const auto& c : record.custom.colours)
                w.colours.push_back({static_cast<std::int32_t>(c.slot), c.base, c.highlight, c.part.model, c.part.material});
        out.tints = w.colours.size();
        // The body weights. A Skate 2 game's blend job (Rust rendering/character_morph.rs CharacterMorph::apply) orders a mesh's
        // targets by the zone keyword their name starts with ("global_fat..." counting as "fat"; a target of no zone is left
        // unshaped) and gives the k-th of them the k-th weight, not its zone's. A Skate 2 part carries every zone, so k is its
        // zone; a Skate 3 part carries a few (user 2026-11-29: the shirt clipped, the jeans looked baggy, when the weights went by
        // zone). So weight k is the one this game gives the k-th target of each part (cas_morph_weight with the profile's
        // values); where parts want different values at one k, the value the most parts want goes (ties: the smaller).
        if (skate2_zones) {
            const auto& zones = *skate2_zones;
            std::array<std::vector<float>, 21> wants;
            for (const auto& s : skinned) {
                const std::string& part_name = components[s.component].name;
                if (!s.targets_error.empty()) { out.trace.push_back(part_name + ": targets not read (" + s.targets_error + ")"); continue; }
                std::vector<std::pair<std::size_t, float>> ordered; // (zone, weight here)
                std::ostringstream line;
                line << part_name << ':';
                for (const auto& name : s.targets) {
                    const std::string_view as = name.starts_with("global_fat") ? std::string_view("fat") : std::string_view(name);
                    const float want = assets::cas_morph_weight(name, drawn.morphs);
                    std::optional<std::size_t> zone;
                    for (std::size_t z = 0; z < zones.size() && !zone; ++z) if (!zones[z].empty() && as.starts_with(zones[z])) zone = z;
                    line << ' ' << name << '=' << want << (zone ? "@" + std::to_string(*zone) : std::string("@none"));
                    if (!zone) { if (want > .001f) ++out.unshaped; continue; }
                    ordered.emplace_back(*zone, want);
                }
                std::stable_sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
                for (std::size_t k = 0; k < ordered.size() && k < wants.size(); ++k) wants[k].push_back(ordered[k].second);
                out.trace.push_back(line.str());
            }
            w.morphs.assign(21, 0.f);
            for (std::size_t k = 0; k < wants.size(); ++k) {
                if (wants[k].empty()) continue;
                ++out.weights;
                std::vector<std::pair<float, std::size_t>> votes; // (value, parts)
                for (const float v : wants[k]) {
                    const auto at = std::find_if(votes.begin(), votes.end(), [&](const auto& e) { return std::abs(e.first - v) < 1e-4f; });
                    if (at == votes.end()) votes.emplace_back(v, 1); else ++at->second;
                }
                std::sort(votes.begin(), votes.end(), [](const auto& a, const auto& b) { return a.second != b.second ? a.second > b.second : a.first < b.first; });
                w.morphs[k] = votes.front().first;
                if (votes.size() > 1) ++out.weight_conflicts;
                std::ostringstream line;
                line << "weight " << k << " = " << w.morphs[k] << " (" << wants[k].size() << " parts" << (votes.size() > 1 ? ", others wanted" : "");
                for (std::size_t v = 1; v < votes.size(); ++v) line << ' ' << votes[v].first << " x" << votes[v].second;
                line << ')';
                out.trace.push_back(line.str());
            }
        }
        w.embedded_look = own_look;
        std::string why;
        out.bytes = net::encode_skate2_look(w, &why);
        if (out.bytes.empty()) out.error = why;
    } catch (const std::exception& e) {
        out.bytes.clear();
        out.error = e.what();
    }
    return out;
}

} // namespace skate3::viewer::host
