// SPDX-License-Identifier: GPL-3.0-only
// ==== saves ==== CharacterEntity::Pack's recipe rebuilt from a CAC record (skate3/assets/save_cac_recipe.hpp). The rules and
// their evidence: research/SAVE_RECIPE_REGEN.md (the prototype is its recipegen.py).
#include "skate3/assets/save_cac_recipe.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <map>
#include <set>

namespace skate3::assets {
namespace {
constexpr std::array<std::string_view, 26> kSlots{
    "Arm", "Leg", "Hair", "Rostral", "Torso", "Feet", "Accessory", "Equipment", "Skeleton", "Organ", "Misc", "SkateBoard",
    "SkateTruck", "SkateWheel", "Beard", "Pants", "Underwear", "Sock", "Hat", "Belt", "Glasses", "WristItem", "InnerTorso",
    "OuterTorso", "Piercings", "Jewellery"};
// The online-graphic placeholders: the decal textures of 23 blank logo materials, 0x186d03e38818 .. 0x188303e38818; a recipe
// numbers its online graphics in FNV-1/32 order of the list slot name (OuterTorso, Leg, Arm, Hat, SkateBoard).
constexpr std::uint64_t kPlaceholderBase = 0x186D03E38818ull;
constexpr std::array<std::string_view, 5> kPlaceholderOrder{"OuterTorso", "Leg", "Arm", "Hat", "SkateBoard"};
bool placeholder(std::uint64_t t) { return (t & 0xFFFFFFFFu) == 0x03E38818u && (t >> 32) >= 0x186D && (t >> 32) <= 0x1883; }

std::uint32_t fnv1_32(std::string_view s) { // multiply, then xor: the order the game's string-keyed texture map iterates
    std::uint32_t h = 0x811C9DC5u;
    for (const char c : s) h = (h * 0x01000193u) ^ static_cast<std::uint8_t>(c);
    return h;
}
bool used_in_game(const CasDbMaterial& m) {
    const auto v = m.attribute("IsUsedInGame");
    return v == "1" || v == "yes" || v == "true" || v == "True";
}
std::optional<std::uint64_t> texture(const CasDbMaterial& m, std::string_view channel) { // the last entry of that channel
    std::optional<std::uint64_t> out;
    for (const auto& [c, t] : m.textures) if (c == channel) out = t;
    return out;
}
const CasDbModel::Lod* lod(const CasDbModel& m, int index) {
    for (const auto& l : m.lods) if (l.index == index) return &l;
    return nullptr;
}
std::optional<std::uint64_t> first_variant(const CasDbModel& m) {
    const auto* l0 = lod(m, 0);
    if (!l0 || l0->instances.empty() || l0->instances[0].empty()) return std::nullopt;
    return l0->instances[0][0].first;
}
std::vector<std::string> split_list(const std::string& s) {
    std::vector<std::string> out;
    std::size_t a = 0;
    while (a <= s.size()) {
        auto b = s.find(',', a);
        if (b == std::string::npos) b = s.size();
        auto item = s.substr(a, b - a);
        item.erase(0, item.find_first_not_of(' '));
        item.erase(item.find_last_not_of(' ') + 1);
        if (!item.empty()) out.push_back(item);
        a = b + 1;
    }
    return out;
}

struct Writer {
    std::vector<std::uint8_t> b;
    void u8(std::uint8_t v) { b.push_back(v); }
    void u32(std::uint32_t v) { for (int s = 24; s >= 0; s -= 8) b.push_back(static_cast<std::uint8_t>(v >> s)); }
    void u64(std::uint64_t v) { u32(static_cast<std::uint32_t>(v >> 32)); u32(static_cast<std::uint32_t>(v)); }
    void str(std::string_view s) { u32(static_cast<std::uint32_t>(s.size())); b.insert(b.end(), s.begin(), s.end()); }
};
struct Reader {
    std::span<const std::uint8_t> b;
    std::size_t at = 0;
    void need(std::size_t n) const { if (b.size() - at < n) throw std::runtime_error("recipe: truncated"); }
    std::uint8_t u8() { need(1); return b[at++]; }
    std::uint32_t u32() { need(4); const auto v = std::uint32_t(b[at]) << 24 | std::uint32_t(b[at + 1]) << 16 | std::uint32_t(b[at + 2]) << 8 | b[at + 3]; at += 4; return v; }
    std::uint64_t u64() { const std::uint64_t hi = u32(); return hi << 32 | u32(); }
    std::string str() { const auto n = u32(); need(n); std::string s(b.begin() + static_cast<std::ptrdiff_t>(at), b.begin() + static_cast<std::ptrdiff_t>(at + n)); at += n; return s; }
};

struct Builder {
    const CasDb& db;
    using Part = std::pair<std::uint64_t, std::uint64_t>; // model, material
    const CasDbModel* model(std::uint64_t id) const { const auto m = db.models.find(id); return m == db.models.end() ? nullptr : &m->second; }
    const CasDbMaterial* material(std::uint64_t id) const { const auto m = db.materials.find(id); return m == db.materials.end() ? nullptr : &m->second; }

    // rule: a shop / unlock variant (not IsUsedInGame) renders with its AlternateMaterialName partner
    std::uint64_t rendered_material(std::uint64_t model_id, std::uint64_t material_id) const {
        const auto* m = material(material_id);
        if (!m || used_in_game(*m)) return material_id;
        const auto alt = m->attribute("AlternateMaterialName");
        const auto* mod = model(model_id);
        const auto* l0 = mod ? lod(*mod, 0) : nullptr;
        if (alt.empty() || !l0) return material_id;
        for (const auto& inst : l0->instances) // the model's first LOD 0 variant of that name
            for (const auto& [v, n] : inst)
                if (n == alt) { const auto* a = material(v); return a && used_in_game(*a) ? v : material_id; }
        return material_id;
    }
    // the hair with the same Gender and HairStyle whose HairModelType is `want` (hat / full)
    std::uint64_t hair_variant(std::uint64_t id, std::string_view want) const {
        const auto& m = *model(id);
        if (m.attribute("HairModelType") == want) return id;
        for (const auto k : db.model_order) {
            const auto& o = *model(k);
            if (o.slot == "Hair" && o.attribute("Gender") == m.attribute("Gender") && o.attribute("HairStyle") == m.attribute("HairStyle") &&
                o.attribute("HairModelType") == want)
                return k;
        }
        return id;
    }
    // the last Sock (database order) whose first material has SockStyle `style` (tiny: the female tiny sock, for both genders)
    std::optional<Part> sock_with_style(std::string_view style) const {
        std::optional<Part> best;
        for (const auto k : db.model_order) {
            const auto& o = *model(k);
            if (o.slot != "Sock") continue;
            const auto v = first_variant(o);
            if (const auto* mat = v ? material(*v) : nullptr; mat && mat->attribute("SockStyle") == style) best = Part{k, *v};
        }
        return best;
    }

    // slot name -> the part its asset list shows; nullopt when an installed part is not in the database
    std::optional<std::map<std::string, Part>> components(const CacRecordData& r) const {
        std::map<std::string, Part> inst;
        for (std::size_t s = 0; s < kSlots.size(); ++s) {
            const auto& p = r.installed[s];
            if (!p.valid()) continue;
            if (!model(p.model) || !material(p.material)) return std::nullopt;
            inst[std::string(kSlots[s])] = {p.model, p.material};
        }
        const auto attr = [&](const std::string& slot, std::string_view key) {
            const auto at = inst.find(slot);
            return at == inst.end() ? std::string() : model(at->second.first)->attribute(key);
        };
        std::set<std::string> removed;
        for (const std::string slot : {"OuterTorso", "Hat"}) // RequiresRemovalOfComponents: hood-up "Hat,Hair", hats "Glasses"
            for (auto& gone : split_list(attr(slot, "RequiresRemovalOfComponents"))) removed.insert(gone);
        const bool hat = inst.contains("Hat") && !removed.contains("Hat");
        if (const auto cut = attr("OuterTorso", "InnerCutTypeRequired"); !cut.empty()) {
            if (!inst.contains("InnerTorso")) // the inner torso of that cut is synthesized
                for (const auto k : db.model_order) {
                    const auto& o = *model(k);
                    if (o.slot == "InnerTorso" && o.attribute("InnerCutType") == cut) {
                        if (const auto v = first_variant(o)) { inst["InnerTorso"] = {k, *v}; break; }
                    }
                }
        } else if (inst.contains("InnerTorso")) removed.insert("InnerTorso");
        if (attr("OuterTorso", "IsNecklaceRemoved") == "yes" && inst.contains("Jewellery")) removed.insert("Jewellery");
        if (attr("Arm", "SupportsWristItem") == "no" && inst.contains("WristItem")) removed.insert("WristItem");
        if (inst.contains("Sock")) { // shown under a sock-style leg; tight pants always take the tiny sock; else hidden
            const auto leg = attr("Leg", "RequiresSockStyle");
            if (attr("Pants", "LegModelRequired") == "legs_tight" || attr("Pants", "RequiresSockStyle") == "tiny") {
                if (const auto tiny = sock_with_style("tiny")) inst["Sock"] = *tiny;
            } else if (leg != "short" && leg != "long" && leg != "tiny") removed.insert("Sock");
        }
        std::map<std::string, Part> out;
        for (auto [name, p] : inst) {
            if (removed.contains(name)) continue;
            if (name == "Hair") { // a hat asks for the hat hair or none; no hat: the full hair; hood-up: none
                const auto want = hat ? attr("Hat", "RequiresHairModelType") : std::string();
                if (attr("OuterTorso", "RequiresHairModelType") == "none" || want == "none") continue;
                const auto v = hair_variant(p.first, want == "hat" ? "hat" : "full");
                if (v != p.first) {
                    const auto first = first_variant(*model(v));
                    if (!first) return std::nullopt;
                    p = {v, *first};
                }
            }
            out[name] = {p.first, rendered_material(p.first, p.second)};
        }
        return out;
    }

    // list slot -> its stamp decal: a built-in stamp binds its material's decal, an online graphic a placeholder
    std::map<std::string, std::uint64_t> decals(const std::map<std::string, Part>& comp, const CacCustomizations& c, const CacRecipeHints& hints) const {
        auto stamps = c.stamps;
        std::stable_sort(stamps.begin(), stamps.end(), [](const auto& a, const auto& b) { return a.key < b.key; });
        std::map<std::string, std::optional<std::uint64_t>> bound; // nullopt: an online graphic (a placeholder below)
        for (const auto& st : stamps)
            for (const auto& [name, part] : comp) {
                if (st.part.model != part.first || part.first == kCacInvalidPart) continue; // by the stamp's part, not by key
                const auto* m = st.stamp_material != kCacInvalidPart ? material(st.stamp_material) : nullptr;
                if (st.user_gen) bound[name] = std::nullopt;
                else if (m) { if (const auto t = texture(*m, "decal")) bound[name] = *t; }
                else bound.erase(name); // an empty stamp
            }
        std::map<std::string, std::uint64_t> out;
        for (const auto& [name, t] : bound) if (t) out[name] = *t;
        std::uint64_t next = 0;
        for (const auto slot : kPlaceholderOrder) {
            const std::string name(slot);
            if (const auto at = bound.find(name); at == bound.end() || at->second) continue;
            const auto kept = hints.user_graphic_decals.find(name);
            out[name] = kept != hints.user_graphic_decals.end() ? kept->second : kPlaceholderBase + (next << 32);
            ++next;
        }
        return out;
    }

    bool emit(Writer& w, const std::string& slot, const Part& part, std::optional<std::uint64_t> decal, bool per_lod) const {
        const auto& m = *model(part.first);
        w.str(slot);
        w.u32(1);           // one asset
        w.u64(part.first);  // the (possibly substituted) model
        auto lods = m.lods;
        std::stable_sort(lods.begin(), lods.end(), [](const auto& a, const auto& b) { return a.index < b.index; });
        w.u32(static_cast<std::uint32_t>(lods.size()));
        const auto* rendered = material(part.second);
        if (!rendered) return false;
        for (const auto& l : lods) {
            w.u8(static_cast<std::uint8_t>(l.index));
            w.u64(l.id);
            w.u64(l.arena);
            w.u32(static_cast<std::uint32_t>(l.instances.size())); // one group per <matinst> (the female head's LOD 0 has two)
            std::uint64_t lod_material = part.second; // Pack: the same material in every LOD and group
            if (per_lod && l.index != 0 && !l.instances.empty()) { // a shipped recipe: LOD 2's own variant with the same diffuse
                const auto want = texture(*rendered, "diffuse");
                for (const auto& [v, n] : l.instances[0])
                    if (const auto* vm = material(v); vm && texture(*vm, "diffuse") == want) { lod_material = v; break; }
            }
            for (std::size_t g = 0; g < l.instances.size(); ++g) {
                const auto& inst = l.instances[g];
                const std::uint64_t gm = per_lod && g > 0 && !inst.empty() ? inst[0].first : lod_material;
                const auto* mat = material(gm);
                if (!mat) return false;
                w.u32(1);
                w.u64(gm);
                auto textures = mat->textures;
                std::stable_sort(textures.begin(), textures.end(), [](const auto& a, const auto& b) { return fnv1_32(a.first) < fnv1_32(b.first); });
                w.u32(static_cast<std::uint32_t>(textures.size()));
                const bool offers = std::any_of(inst.begin(), inst.end(), [&](const auto& v) { return v.first == gm; });
                for (auto [channel, t] : textures) {
                    if (channel == "decal" && decal && gm == part.second && offers) t = *decal; // only where this LOD offers it
                    w.str(channel);
                    w.u64(t);
                }
            }
        }
        return true;
    }
};
} // namespace

CacRecipeHints cac_recipe_hints(std::span<const std::uint8_t> recipe, const CasDb& db) {
    CacRecipeHints h;
    try {
        Reader r{recipe};
        r.u32();
        r.str();
        r.u32();
        r.u32();
        r.u32();
        const auto lists = r.u32();
        for (std::uint32_t i = 0; i < lists; ++i) {
            const auto slot = r.str();
            const auto assets = r.u32();
            for (std::uint32_t a = 0; a < assets; ++a) {
                const auto id = r.u64();
                const auto models = r.u32();
                std::vector<std::vector<std::uint64_t>> group_materials; // per model: each group's first material
                for (std::uint32_t m = 0; m < models; ++m) {
                    r.u8();
                    r.u64();
                    r.u64();
                    auto& groups = group_materials.emplace_back();
                    const auto n_groups = r.u32();
                    for (std::uint32_t g = 0; g < n_groups; ++g) {
                        const auto mats = r.u32();
                        for (std::uint32_t k = 0; k < mats; ++k) {
                            const auto mat = r.u64();
                            if (k == 0) groups.push_back(mat);
                            const auto tex = r.u32();
                            for (std::uint32_t t = 0; t < tex; ++t) {
                                const auto channel = r.str();
                                const auto id_t = r.u64();
                                if (m == 0 && channel == "decal" && placeholder(id_t)) h.user_graphic_decals[slot] = id_t;
                            }
                        }
                    }
                }
                const auto mod = db.models.find(id);
                if (mod != db.models.end() && group_materials.size() > 1 && !group_materials[0].empty() && !group_materials[1].empty()) {
                    const auto m0 = group_materials[0][0], m2 = group_materials[1][0];
                    const auto* l2 = lod(mod->second, 2);
                    if (m0 != m2 && l2 && !l2->instances.empty() &&
                        std::any_of(l2->instances[0].begin(), l2->instances[0].end(), [&](const auto& v) { return v.first == m2; }))
                        h.per_lod.insert(slot);
                }
                if (!group_materials.empty() && group_materials[0].size() > 1 && group_materials[0][1] != group_materials[0][0]) h.per_lod.insert(slot);
            }
        }
    } catch (const std::exception&) {
        return {};
    }
    return h;
}

std::optional<std::vector<std::uint8_t>> build_cac_recipe(const CacRecordData& r, const CasDb& db, const CacRecipeHints& hints) {
    const Builder b{db};
    const auto comp = b.components(r);
    if (!comp) return std::nullopt;
    Writer w;
    w.u32(7); // CharacterEntity::Pack: version, the entity name, type 3 (create-a-character), 25, 2
    w.str("cas_db");
    w.u32(3);
    w.u32(25);
    w.u32(2);
    w.u32(static_cast<std::uint32_t>(comp->size()));
    const auto decals = b.decals(*comp, r.custom, hints);
    for (const auto& [name, part] : *comp) { // ascending slot-name order
        const auto d = decals.find(name);
        if (!b.emit(w, name, part, d == decals.end() ? std::nullopt : std::optional<std::uint64_t>(d->second), hints.per_lod.contains(name)))
            return std::nullopt;
    }
    w.u8(1); // hasCustomizations: the record's own block, stamps in key order; no hair list clears the hair colour's part
    auto custom = r.custom;
    std::stable_sort(custom.stamps.begin(), custom.stamps.end(), [](const auto& a, const auto& b2) { return a.key < b2.key; });
    if (!comp->contains("Hair"))
        for (auto& c : custom.colours)
            if (c.slot == 1) c.part = {};
    const auto block = encode_cac_customizations(custom);
    w.b.insert(w.b.end(), block.begin(), block.end());
    while (w.b.size() % 4) w.u8(0);
    w.u32(static_cast<std::uint32_t>(w.b.size())); // the bytes before it
    return std::move(w.b);
}

} // namespace skate3::assets
