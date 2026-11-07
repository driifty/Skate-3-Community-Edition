// SPDX-License-Identifier: GPL-3.0-only
// ==== skate.Park editor ==== the Feng Shui budget. See park_budget.hpp for the TU3 functions and labels.
#include "skate3/assets/park_budget.hpp"
#include <algorithm>
#include <cctype>
#include <set>
#include <stdexcept>

namespace skate3::assets {
namespace {

std::string lower(std::string_view s) {
    std::string out(s);
    for (auto& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::uint32_t be32(std::span<const std::uint8_t> b, std::size_t p) {
    return (std::uint32_t(b[p]) << 24) | (std::uint32_t(b[p + 1]) << 16) | (std::uint32_t(b[p + 2]) << 8) | b[p + 3];
}
std::uint64_t be64(std::span<const std::uint8_t> b, std::size_t p) { return (std::uint64_t(be32(b, p)) << 32) | be32(b, p + 4); }

// ---- choosing the cumulative recipe copy (sub_8257F9B8 via 0x82881428) ----
// kind 0: data/content/recipe/static/static_db*, kind 1: data/content/recipe/dynamic/dynamic_db*.
int recipe_kind(const std::string& lower_path) {
    const auto slash = lower_path.rfind('/');
    const std::string_view file = slash == std::string::npos ? std::string_view(lower_path) : std::string_view(lower_path).substr(slash + 1);
    if (lower_path.find("recipe/static/") != std::string::npos && file.starts_with("static_db")) return 0;
    if (lower_path.find("recipe/dynamic/") != std::string::npos && file.starts_with("dynamic_db")) return 1;
    return -1;
}
// "static_db_xbfdba595_015.recipe" -> 15 (the digits between the last '_' and the extension; 0 when they do not parse)
int recipe_number(const std::string& lower_path) {
    const auto dot = lower_path.rfind('.');
    const auto bar = lower_path.rfind('_', dot);
    if (dot == std::string::npos || bar == std::string::npos || bar + 1 >= dot) return 0;
    int n = 0;
    for (std::size_t i = bar + 1; i < dot; ++i) {
        if (!std::isdigit(static_cast<unsigned char>(lower_path[i]))) return 0;
        n = n * 10 + (lower_path[i] - '0');
        if (n > 1000000) return 0;
    }
    return n;
}
std::string extension_of(const std::string& lower_path) {
    const auto dot = lower_path.rfind('.');
    const auto slash = lower_path.rfind('/');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return {};
    return lower_path.substr(dot + 1);
}

struct Chosen {
    const BigArchive* archive = nullptr;
    const BigEntry* entry = nullptr;
    int number = -1;
};

// The newest file of each kind with extension `ext` (strictly greater number wins: an equal number keeps the earlier archive).
std::array<Chosen, 2> newest(std::span<const BigArchive* const> archives, std::string_view ext) {
    std::array<Chosen, 2> best{};
    for (const auto* a : archives) {
        if (!a) continue;
        for (const auto& e : a->entries()) {
            const auto p = lower(e.path);
            const int kind = recipe_kind(p);
            if (kind < 0 || extension_of(p) != ext) continue;
            const int number = recipe_number(p);
            auto& b = best[static_cast<std::size_t>(kind)];
            if (number > b.number) b = {a, &e, number};
        }
    }
    return best;
}

// The file beside the chosen .recipe with extension `ext` (0x82BF44F0: rfind('.') + ".toc"), else the newest `ext` file of that kind.
std::array<Chosen, 2> sibling_of_newest_recipe(std::span<const BigArchive* const> archives, std::string_view ext) {
    const auto recipes = newest(archives, "recipe");
    const auto fallback = newest(archives, ext);
    std::array<Chosen, 2> out{};
    for (std::size_t k = 0; k < 2; ++k) {
        const auto& r = recipes[k];
        if (!r.entry) { out[k] = fallback[k]; continue; }
        const auto dot = r.entry->path.rfind('.');
        const auto sibling = r.entry->path.substr(0, dot) + "." + std::string(ext);
        if (const auto* e = r.archive->find(sibling)) out[k] = {r.archive, e, r.number};
        else if (ext != "toc") out[k] = fallback[k]; // the XML twin is a stand-in for the .recipe; the TOC is TU3's own load
    }
    return out;
}

std::string archive_name(const BigArchive* a) { return a ? a->path().filename().string() : std::string(); }

// ---- the recipe XML (no entities, no CDATA in these files) ----
struct Tag {
    std::string_view name;
    std::vector<std::pair<std::string_view, std::string_view>> attributes;
    bool closing = false, self_closing = false;
    std::string_view attribute(std::string_view key) const {
        for (const auto& [k, v] : attributes)
            if (k == key) return v;
        return {};
    }
};

template <class F>
void scan_tags(std::string_view xml, F&& visit) {
    std::size_t at = 0;
    while ((at = xml.find('<', at)) != std::string_view::npos) {
        const auto end = xml.find('>', at);
        if (end == std::string_view::npos) break;
        std::string_view body = xml.substr(at + 1, end - at - 1);
        at = end + 1;
        if (body.empty() || body[0] == '?' || body[0] == '!') continue;
        Tag tag;
        if (body[0] == '/') { tag.closing = true; body.remove_prefix(1); }
        if (!body.empty() && body.back() == '/') { tag.self_closing = true; body.remove_suffix(1); }
        std::size_t i = 0;
        while (i < body.size() && !std::isspace(static_cast<unsigned char>(body[i]))) ++i;
        tag.name = body.substr(0, i);
        while (i < body.size()) {
            while (i < body.size() && std::isspace(static_cast<unsigned char>(body[i]))) ++i;
            const auto eq = body.find('=', i);
            if (eq == std::string_view::npos) break;
            const auto q1 = body.find('"', eq);
            const auto q2 = q1 == std::string_view::npos ? q1 : body.find('"', q1 + 1);
            if (q2 == std::string_view::npos) break;
            auto key = body.substr(i, eq - i);
            while (!key.empty() && std::isspace(static_cast<unsigned char>(key.back()))) key.remove_suffix(1);
            tag.attributes.emplace_back(key, body.substr(q1 + 1, q2 - q1 - 1));
            i = q2 + 1;
        }
        visit(tag);
    }
}

std::uint64_t hex_id(std::string_view text) {
    if (text.empty()) return 0;
    std::string s(text);
    std::size_t used = 0;
    const auto v = std::stoull(s, &used, 16);
    if (used != s.size()) throw std::runtime_error("skate.Park recipe: bad id \"" + s + "\"");
    return v;
}

// kInvalidAssetID (qword_830C13B8): zero in the TU3 image (.bss); an id the XML does not give is 0 here.
constexpr std::uint64_t kInvalidAssetId = 0;

// The u32 words as TU3 converts them: lwz (zero-extended) -> std/lfd -> fcfid -> frsp.
float f32(std::uint32_t v) { return static_cast<float>(v); }
// fsel fD, fA, fC, fB: fA >= 0 ? fC : fB; TU3 forms its maxima as fsel(c - b, c, b).
float fsel_max(float c, float b) {
    const float d = c - b;
    return d >= 0.0f ? c : b;
}
// 0x8288E860 / E8C8 / E930: f1 = gfx / limit B, f0 = main / limit A; fcmpu f0, f1; ble -> f1 (also when unordered).
float ratio_max(std::uint32_t main, std::uint32_t limit_a, std::uint32_t gfx, std::uint32_t limit_b) {
    const float f1 = f32(gfx) / f32(limit_b);
    const float f0 = f32(main) / f32(limit_a);
    return f0 > f1 ? f0 : f1;
}
constexpr float kOne = 1.0f;          // float at 0x8231A844
constexpr float kWarning = 0.75f;     // float at 0x821814A0

} // namespace

// ---- 1. TOC ----
const ParkAssetCost* ParkCostToc::find(std::uint64_t asset_id) const {
    for (const auto& e : entries)
        if (e.asset_id == asset_id) return &e;
    return nullptr;
}
std::uint64_t ParkCostToc::total_main() const {
    std::uint64_t t = 0;
    for (const auto& e : entries) t += e.main_bytes;
    return t;
}
std::uint64_t ParkCostToc::total_gfx() const {
    std::uint64_t t = 0;
    for (const auto& e : entries) t += e.gfx_bytes;
    return t;
}

ParkCostToc parse_park_cost_toc(std::span<const std::uint8_t> toc) {
    if (toc.size() < 16) throw std::runtime_error("skate.Park TOC: shorter than its 16-byte header");
    ParkCostToc out;
    out.magic = be32(toc, 0);
    out.version = be32(toc, 4);
    const std::uint32_t count = be32(toc, 8);
    if ((toc.size() - 16) / 16 < count) throw std::runtime_error("skate.Park TOC: " + std::to_string(count) + " entries do not fit");
    out.entries.resize(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::size_t p = 16 + std::size_t(16) * i;
        out.entries[i] = {be64(toc, p), be32(toc, p + 8), be32(toc, p + 12)};
    }
    return out;
}

bool ParkCostTable::lookup(std::uint64_t asset_id, std::uint32_t& main_bytes, std::uint32_t& gfx_bytes) const {
    main_bytes = gfx_bytes = 0;
    for (const auto* toc : {&static_toc, &dynamic_toc})
        if (const auto* e = toc->find(asset_id)) {
            main_bytes = e->main_bytes;
            gfx_bytes = e->gfx_bytes;
            return true;
        }
    return false;
}

ParkCostTable load_park_costs(std::span<const BigArchive* const> archives) {
    ParkCostTable table;
    const auto chosen = sibling_of_newest_recipe(archives, "toc");
    for (std::size_t k = 0; k < 2; ++k) {
        const auto& c = chosen[k];
        if (!c.entry) continue;
        auto& toc = k == 0 ? table.static_toc : table.dynamic_toc;
        toc = parse_park_cost_toc(c.archive->read(*c.entry));
        toc.archive = archive_name(c.archive);
        toc.path = c.entry->path;
        toc.number = c.number;
    }
    return table;
}

// ---- 2. recipe assets ----
const ParkRecipeAssets::Item* ParkRecipeAssets::find(std::uint64_t recipe_id) const {
    const auto it = items.find(recipe_id);
    return it == items.end() ? nullptr : &it->second;
}
bool ParkRecipeAssets::is_terrain(std::uint64_t recipe_id) const {
    const auto* i = find(recipe_id);
    return i && i->terrain;
}
std::span<const std::uint64_t> ParkRecipeAssets::assets_of(std::uint64_t recipe_id) const {
    const auto* i = find(recipe_id);
    return i ? std::span<const std::uint64_t>(i->assets) : std::span<const std::uint64_t>();
}

void add_park_recipe_assets(ParkRecipeAssets& into, std::string_view recipe_xml, bool terrain) {
    // Pass 1: every <mat id>'s samplers {chn, id} in order (one per channel: the sampler map is keyed by the channel).
    std::unordered_map<std::uint64_t, std::vector<std::pair<std::string_view, std::uint64_t>>> mats;
    {
        std::vector<std::pair<std::string_view, std::uint64_t>>* mat = nullptr;
        scan_tags(recipe_xml, [&](const Tag& t) {
            if (t.name == "mat") {
                if (t.closing) mat = nullptr;
                else if (!t.self_closing) mat = &mats[hex_id(t.attribute("id"))];
            } else if (t.name == "sp" && mat && !t.closing) {
                const auto chn = t.attribute("chn");
                const bool seen = std::any_of(mat->begin(), mat->end(), [&](const auto& s) { return s.first == chn; });
                if (!seen) mat->emplace_back(chn, hex_id(t.attribute("id")));
            }
        });
    }
    // Pass 2: <comp n> / <mod id n> / <lod idx arenaid> / <matinst> / <matvar id>.
    std::string_view component;
    ParkRecipeAssets::Item* item = nullptr;
    ParkRecipeAssets::Item scratch;           // a mod id already present (static wins) is parsed into this and dropped
    std::set<std::string_view> lods;          // the LOD map's keys of the current mod
    std::set<std::uint64_t> matvars;          // the current material instance's matvar map keys
    bool in_lod = false, in_matinst = false, lod_skipped = false;
    scan_tags(recipe_xml, [&](const Tag& t) {
        if (t.name == "comp") {
            component = t.closing ? std::string_view() : t.attribute("n");
        } else if (t.name == "mod") {
            if (t.closing) { item = nullptr; return; }
            const auto id = hex_id(t.attribute("id"));
            auto [it, inserted] = into.items.try_emplace(id);
            if (inserted) item = &it->second;
            else { scratch = {}; item = &scratch; }
            item->terrain = terrain;
            item->component = std::string(component);
            item->model_name = std::string(t.attribute("n"));
            lods.clear();
            if (t.self_closing) item = nullptr;
        } else if (t.name == "lod" && item) {
            if (t.closing) { in_lod = false; return; }
            in_lod = !t.self_closing;
            lod_skipped = !lods.insert(t.attribute("idx")).second; // a repeated LOD key keeps the first (map insert)
            if (lod_skipped) return;
            const auto arena = hex_id(t.attribute("arenaid"));
            if (arena != kInvalidAssetId) item->assets.push_back(arena);
        } else if (t.name == "matinst" && item && in_lod && !lod_skipped) {
            in_matinst = !t.closing && !t.self_closing;
            matvars.clear();
        } else if (t.name == "matvar" && item && in_matinst && !t.closing) {
            const auto id = hex_id(t.attribute("id"));
            if (!matvars.insert(id).second) return;
            if (const auto m = mats.find(id); m != mats.end())
                for (const auto& [chn, texture] : m->second)
                    if (texture != kInvalidAssetId) item->assets.push_back(texture);
        }
    });
}

ParkRecipeAssets load_park_recipe_assets(std::span<const BigArchive* const> archives) {
    const auto chosen = sibling_of_newest_recipe(archives, "xml");
    if (!chosen[0].entry) throw std::runtime_error("skate.Park: no recipe/static/static_db*.xml in the park archives");
    ParkRecipeAssets out;
    for (std::size_t k = 0; k < 2; ++k) {
        const auto& c = chosen[k];
        if (!c.entry) continue;
        const auto bytes = c.archive->read(*c.entry);
        add_park_recipe_assets(out, std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), k == 0);
        (k == 0 ? out.static_path : out.dynamic_path) = archive_name(c.archive) + ":" + c.entry->path;
    }
    return out;
}

ParkItemCost park_recipe_cost(const ParkCostTable& costs, const ParkRecipeAssets& recipes, std::uint64_t recipe_id) {
    ParkItemCost c;
    for (const auto a : recipes.assets_of(recipe_id)) {
        ++c.assets;
        std::uint32_t m = 0, g = 0;
        if (costs.lookup(a, m, g)) {
            ++c.found;
            c.main_bytes += m;
            c.gfx_bytes += g;
        }
    }
    return c;
}

// ---- 3. world limits ----
ParkMemoryLimits park_memory_limits(const AttribDatabase& db, std::uint64_t world_collection_key) {
    ParkMemoryLimits out;
    std::uint32_t words[2]{0, 0};
    if (world_collection_key != ~0ull) { // 0x8288E328: `cmpdi r4, -1; beq` skips the lookup
        const auto* c = db.find_collection(kParkWorldClass, world_collection_key);
        out.collection_found = c != nullptr;
        const std::uint64_t fields[2]{kParkMainMemoryLimitField, kParkGfxMemoryLimitField};
        for (int k = 0; k < 2; ++k) {
            const AttribValue* v = nullptr;
            // Attrib::Collection::GetData: the collection, then its parents (a missing parent ends the walk)
            for (const auto* at = c; at && !v; at = at->parent ? db.find_collection(at->class_key, at->parent) : nullptr)
                v = at->own(fields[k]);
            const std::uint32_t mb = v && v->raw.size() >= 4 ? v->as_u32() : 0u; // null -> flt_830D0850 (0)
            (k == 0 ? out.main_mb : out.gfx_mb) = mb;
            words[k] = mb << 20; // slwi r10, r11, 20
        }
    }
    out.main_bytes = words[0] ? words[0] : 31457280u;  // 0x8288E430: lis r11, 0x1E0
    out.gfx_bytes = words[1] ? words[1] : 104857600u;  // lis r11, 0x640
    return out;
}

ParkMemoryLimits park_memory_limits(const AttribDatabase& db, std::string_view world_collection_name) {
    return park_memory_limits(db, attrib_hash64(world_collection_name));
}

// ---- 4. the budget ----
float ParkBudget::existing_memory() const { return ratio_max(s1[2], s1[0], s1[3], s1[1]); }
float ParkBudget::new_terrain_memory() const { return ratio_max(s1[4], s1[0], s1[5], s1[1]); }
float ParkBudget::new_dmo_memory() const { return ratio_max(s1[6], s1[0], s1[7], s1[1]); }

ParkBudget park_budget_from_words(const std::array<std::uint32_t, 8>& s1, const std::array<std::uint32_t, 5>& s2,
                                  const std::array<std::uint32_t, 6>& s3) {
    ParkBudget b;
    b.s1 = s1;
    b.s2 = s2;
    b.s3 = s3;
    const float e8c8 = b.existing_memory(), e860 = b.new_terrain_memory(), e930 = b.new_dmo_memory();
    // 0x8288F1B8 (ASM 8288F264 .. 8288F450)
    b.bar_4c = fsel_max(e8c8, fsel_max(f32(s3[1]) / f32(s3[0]), f32(s3[4]) / f32(s3[3])));
    b.bar_50 = fsel_max(e860, fsel_max(f32(s3[2]) / f32(s3[0]), f32(s3[5]) / f32(s3[3])));
    b.bar_54 = fsel_max(e8c8, fsel_max(f32(s2[1]) / f32(s2[0]), f32(s2[4]) / f32(s2[3])));
    b.bar_58 = fsel_max(e930, fsel_max(f32(s2[2]) / f32(s2[0]), f32(s2[2]) / f32(s2[3])));
    b.warning = (b.bar_50 + b.bar_4c > kWarning) || (b.bar_58 + b.bar_54 > kWarning);
    // 0x8288EF58: 0x8288E998 (fcmpu + ble / bgt), 0x8288EB40, 0x8288ED40 (fadds; blelr -> 1)
    const bool memory = !(e8c8 + e860 > kOne) && !(e8c8 + e930 > kOne);
    const bool dmos = !(fsel_max(f32(s2[2]) / f32(s2[0]), f32(s2[2]) / f32(s2[3])) +
                            fsel_max(f32(s2[1]) / f32(s2[0]), f32(s2[4]) / f32(s2[3])) >
                        kOne);
    const bool terrain = !(fsel_max(f32(s3[2]) / f32(s3[0]), f32(s3[5]) / f32(s3[3])) +
                               fsel_max(f32(s3[1]) / f32(s3[0]), f32(s3[4]) / f32(s3[3])) >
                           kOne);
    b.can_place = memory && dmos && terrain;
    return b;
}

ParkBudget compute_park_budget(const ParkCostTable& costs, const ParkRecipeAssets& recipes, const ParkBudgetInput& in) {
    std::array<std::uint32_t, 8> s1{};
    std::array<std::uint32_t, 5> s2{};
    std::array<std::uint32_t, 6> s3{};

    // S1 (0x8288E430)
    s1[0] = in.limits.main_bytes ? in.limits.main_bytes : 31457280u;
    s1[1] = in.limits.gfx_bytes ? in.limits.gfx_bytes : 104857600u;
    std::set<std::uint64_t> park_assets; // 0x8287F360: each model id expanded (0x8287E898), every asset id inserted
    for (const auto id : in.park_models)
        for (const auto a : recipes.assets_of(id)) park_assets.insert(a);
    for (const auto a : park_assets) {
        std::uint32_t m = 0, g = 0;
        if (costs.lookup(a, m, g)) { s1[2] += m; s1[3] += g; }
    }
    std::vector<std::uint64_t> unique; // the candidates without repeats (linear search, 64-bit compare), first occurrence order
    for (const auto id : in.selection)
        if (std::find(unique.begin(), unique.end(), id) == unique.end()) unique.push_back(id);
    const auto add_new = [&](bool terrain, std::uint32_t& main, std::uint32_t& gfx) { // 0x8287F438
        for (const auto id : unique) {
            if (recipes.is_terrain(id) != terrain) continue;
            for (const auto a : recipes.assets_of(id)) {
                if (park_assets.count(a)) continue;
                std::uint32_t m = 0, g = 0;
                if (costs.lookup(a, m, g)) { main += m; gfx += g; }
            }
        }
    };
    add_new(true, s1[4], s1[5]);
    add_new(false, s1[6], s1[7]);

    // S2 (0x8288EA18)
    s2[0] = 47;
    s2[1] = in.dmo_count;
    for (const auto id : in.selection)
        if (!recipes.is_terrain(id)) ++s2[2];
    s2[3] = 48;
    s2[4] = in.movable_dmo_models + in.dmo_count;

    // S3 (0x8288EBE8)
    s3[0] = 200000;
    s3[1] = in.triangle_total;
    s3[3] = 748;
    s3[4] = in.piece_count;
    if (in.explicit_triangles) s3[2] = *in.explicit_triangles;
    else
        for (const auto id : in.selection)
            if (recipes.is_terrain(id) && in.triangle_cost) s3[2] += in.triangle_cost(id);
    for (const auto id : in.selection)
        if (recipes.is_terrain(id)) ++s3[5];

    return park_budget_from_words(s1, s2, s3);
}

bool park_can_place(const ParkCostTable& costs, const ParkRecipeAssets& recipes, const ParkBudgetInput& input) {
    return compute_park_budget(costs, recipes, input).can_place;
}

} // namespace skate3::assets
