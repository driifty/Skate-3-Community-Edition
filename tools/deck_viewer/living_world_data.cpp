// SPDX-License-Identifier: GPL-3.0-only
// See living_world_data.hpp. Every layout below is the one tools/livingworld reads (rain_data.py, navmesh_data.py, aipath_data.py,
// extract_living_world.py, the old recomp project's audio_formats.region_layers), all big-endian, offsets from the record.
#include "living_world_data.hpp"

#include "challenge_ai_lines.hpp" // living_world::AiPaths, load_scorables / apply_scorables (pack_aipaths.py trick_bytes)
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/rx2_world.hpp"
#include "skate3/assets/skate2_world.hpp"
#include "skate3/assets/skate2_data.hpp"
#include "skate2_world_palette.hpp"
#include "skate1_world_palette.hpp" // ==== classic worlds ====
#include "skate3/assets/skate1_world.hpp"
#include "skate3/io/long_path.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <ostream>
#include <regex>
#include <set>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace skate3::viewer::living_world_data {
namespace {
namespace fs = std::filesystem;
namespace lw = skate3::viewer::living_world;

constexpr std::uint32_t kLayer = 0x00EB000F, kQuadTree = 0x00EB0010, kKeyTable = 0x00EB0011, kRain = 0x00EB0013, kAiPath = 0x00EB0014,
                        kNavMesh = 0x00EB0027, kNavMesh2 = 0x00EB0022, // NavPower (Skate 3), NavMesh2 (Skate 2: Wispp's arena plan)
                        kNavMesh1 = 0x00EB0012; // ==== classic worlds ==== Skate 1's pegasus::tNavMeshData (its source, pegasus/navmeshdata.h)
constexpr std::uint16_t kNoKey = 0xFFFF;

struct Bytes {
    std::span<const std::uint8_t> d;
    void need(std::size_t at, std::size_t n) const {
        if (at > d.size() || n > d.size() - at) throw std::runtime_error("living world data: read outside a record");
    }
    std::uint8_t u8(std::size_t at) const { need(at, 1); return d[at]; }
    std::uint16_t u16(std::size_t at) const { need(at, 2); return static_cast<std::uint16_t>(d[at] << 8 | d[at + 1]); }
    std::uint32_t u32(std::size_t at) const {
        need(at, 4);
        return std::uint32_t(d[at]) << 24 | std::uint32_t(d[at + 1]) << 16 | std::uint32_t(d[at + 2]) << 8 | d[at + 3];
    }
    std::uint64_t u64(std::size_t at) const { return std::uint64_t(u32(at)) << 32 | u32(at + 4); }
    float f32(std::uint64_t at) const { return std::bit_cast<float>(u32(static_cast<std::size_t>(at))); }
};

// Python round(x, n) for the values the converters rounded before packing (ties to even on the scaled value: close enough;
// the loaders only read the numbers).
double rnd(double x, int digits) {
    const double s = std::pow(10.0, digits);
    return std::nearbyint(x * s) / s;
}
std::string hex16(std::uint64_t v) {
    char b[17];
    std::snprintf(b, sizeof b, "%016llX", static_cast<unsigned long long>(v));
    return b;
}
std::string num(double v) { // repr-like: enough digits to round-trip a float
    char b[40];
    std::snprintf(b, sizeof b, "%.9g", v);
    return b;
}

// One arena record of a Sim asset, kept with its asset id and cell (arena_streams.iter_records).
struct Record {
    std::uint64_t asset{};
    std::string cell;
    std::uint32_t type{};
    std::vector<std::uint8_t> bytes;
};
// A census layer tile (region_layers): box (centre x, z, half x, z), nodes (4 children + value), keys.
struct Tile {
    std::array<float, 4> box{};
    std::vector<std::array<std::uint16_t, 5>> nodes;
    std::vector<std::uint64_t> keys;
};

// ---------------------------------------------------------------------------------------------------------------- census
// extract_living_world.tile_leaves / layer_rects / merge_rects: every keyed leaf on the 2 m grid, merged by row runs then by equal
// runs of consecutive rows, sorted by (z0, x0).
std::map<std::uint64_t, std::vector<std::array<double, 4>>> layer_rects(const std::vector<Tile>& tiles) {
    constexpr double step = 2.0;
    static constexpr int signs[4][2]{{-1, -1}, {-1, 1}, {1, -1}, {1, 1}};
    std::map<std::uint64_t, std::set<std::pair<long, long>>> cells; // key -> (iz, ix): rows first
    for (const auto& t : tiles) {
        if (t.nodes.empty()) continue;
        const std::function<void(std::size_t, double, double, double, double, int)> rec = [&](std::size_t i, double cx, double cz, double hx, double hz, int depth) {
            if (i >= t.nodes.size() || depth > 32) return;
            const auto& n = t.nodes[i];
            if (n[0] == kNoKey) {
                if (n[4] == kNoKey || n[4] >= t.keys.size()) return;
                const double x0 = cx - hx, z0 = cz - hz, x1 = cx + hx, z1 = cz + hz;
                const long nx = static_cast<long>(std::nearbyint((x1 - x0) / step)), nz = static_cast<long>(std::nearbyint((z1 - z0) / step));
                const long ix0 = static_cast<long>(std::nearbyint(x0 / step)), iz0 = static_cast<long>(std::nearbyint(z0 / step));
                auto& s = cells[t.keys[n[4]]];
                for (long dx = 0; dx < nx; ++dx)
                    for (long dz = 0; dz < nz; ++dz) s.insert({iz0 + dz, ix0 + dx});
                return;
            }
            for (int c = 0; c < 4; ++c) rec(n[c], cx + signs[c][0] * hx / 2, cz + signs[c][1] * hz / 2, hx / 2, hz / 2, depth + 1);
        };
        rec(0, t.box[0], t.box[1], t.box[2], t.box[3], 0);
    }
    std::map<std::uint64_t, std::vector<std::array<double, 4>>> out;
    for (const auto& [key, set] : cells) {
        std::map<std::pair<long, long>, std::vector<long>> runs; // (x0, x1) -> rows
        for (auto it = set.begin(); it != set.end();) {
            const long iz = it->first;
            long start = it->second, prev = it->second;
            for (++it; it != set.end() && it->first == iz; ++it) {
                if (it->second != prev + 1) { runs[{start, prev}].push_back(iz); start = it->second; }
                prev = it->second;
            }
            runs[{start, prev}].push_back(iz);
        }
        std::vector<std::array<long, 4>> rects;
        for (auto& [x, zs] : runs) {
            std::sort(zs.begin(), zs.end());
            long s = zs[0], p = zs[0];
            for (std::size_t k = 1; k < zs.size(); ++k) {
                if (zs[k] != p + 1) { rects.push_back({x.first, s, x.second, p}); s = zs[k]; }
                p = zs[k];
            }
            rects.push_back({x.first, s, x.second, p});
        }
        std::sort(rects.begin(), rects.end(), [](const auto& a, const auto& b) { return a[1] != b[1] ? a[1] < b[1] : a[0] < b[0]; });
        auto& list = out[key];
        for (const auto& r : rects)
            list.push_back({rnd(r[0] * step, 3), rnd(r[1] * step, 3), rnd((r[2] + 1) * step, 3), rnd((r[3] + 1) * step, 3)});
    }
    return out;
}

// The db.big half: resolve_census / resolve_entity / model_presentation of extract_living_world.py.
struct CensusText {
    std::vector<std::string> keys;   // the `key` blocks of one layer
    std::vector<std::string> models; // `model` (+ `collision`) lines, once per recipe, in first-seen order
    std::set<std::string> seen;
};
const assets::AttribValue* field(const assets::AttribDatabase& db, const assets::AttribCollection* c, std::uint64_t key) {
    if (!c) return nullptr;
    try {
        if (const auto f = db.resolve_field(*c, key)) return f->value;
    } catch (const std::exception&) {
        return c->own(key);
    }
    return nullptr;
}
std::uint64_t ref_key(std::span<const std::uint8_t> raw) { return raw.size() >= 16 ? Bytes{raw}.u64(8) : 0; } // RefSpec {class, key, extra}

// `used`: census keys an earlier layer took (extract_living_world.py census_keys.setdefault: a key both layers paint is the npc
// layer's; pack_population.py then finds no vehicle census for it).
// ==== classic worlds ==== `linear_colours` (Skate 1): its pedcharacterspec.psh / vehiclematerial.psh colour a mask texel R * red + B * blue
// (RECOVERED, Skate 1 Shaders/Source/xbox2), where Skate 3's livingworld_stamp_defaultPS takes sqrt(R^2 * red + B^2 * blue): each colour
// is written squared, so the port's shader (Skate 3's form) gives Skate 1's R * colour.
void census_layer(const assets::AttribDatabase& db, const std::vector<Tile>& tiles, bool vehicle, bool classic, CensusText& text,
                  std::set<std::uint64_t>& used, std::ostream& log, bool linear_colours = false) {
    const auto cls = [](const char* n) { return assets::attrib_hash64(n); };
    const auto c_census = cls("livingworld_census"), c_groups = cls("livingworld_categorygroups"), c_categories = cls("livingworld_entitycategories"),
               c_entities = cls("livingworld_entities"), c_models = cls("livingworld_models"), f_model = cls("Model");
    constexpr std::uint64_t f_entry = 0x98F6489E23ED2661ull, f_list = 0xD5E1267E2D715124ull, f_recipe = 0x62F7C585686F3371ull,
                            f_red = 0xDF76D7D773857EDBull, f_blue = 0x12026E2EED18CC8Dull, f_opacity_low = 0x73B6874C7B46C7C6ull,
                            f_opacity_high = 0x9FCFDBEA56BA4733ull, f_category = 0xF6897CC7B637850Cull, f_collision_main = 0xB470A93464F84774ull,
                            f_collision_arm = 0xE8DEC58645CB5EAFull;
    const auto rects = layer_rects(tiles);
    std::set<std::uint64_t> keys;
    for (const auto& t : tiles) keys.insert(t.keys.begin(), t.keys.end());
    std::size_t unresolved = 0;
    // Skate 2 (and Skate 1): an entity's Model is a group, not a recipe. RecipeMan::InitRecipeMappings files every loadable leaf
    // model under the collection it inherits from, and GetRandomSubModelKey picks one of that group (Wispp's
    // living_world_recipe_manager.rs / _runtime.rs); a model with no group is used as it is. Leaves, ascending key.
    std::map<std::uint64_t, std::vector<std::uint64_t>> groups;
    if (classic) {
        constexpr std::uint64_t f_load_model = 0xA75AF7F3CFABE6E1ull;
        std::set<std::uint64_t> parents;
        for (const auto& c : db.collections()) if (c.class_key == c_models && c.parent) parents.insert(c.parent);
        for (const auto& c : db.collections()) {
            if (c.class_key != c_models || !c.parent || parents.contains(c.key)) continue;
            const auto* load = field(db, &c, f_load_model);
            if (load && !load->raw.empty() && load->raw[0] != 0) groups[c.parent].push_back(c.key);
        }
        for (auto& [parent, leaves] : groups) std::sort(leaves.begin(), leaves.end());
    }
    for (const auto key : keys) { // keys_total = sorted(...)
        const auto* census = db.find_collection(c_census, key);
        const auto* entry = field(db, census, f_entry);
        // ==== classic worlds ==== Skate 1's record has one tLWCensusEntry per kind (its generated livingworld_census.h: Vehicles, Pedestrians)
        if (!entry && classic) entry = field(db, census, assets::attrib_hash64(vehicle ? "Vehicles" : "Pedestrians"));
        if (!census || !entry || entry->raw.size() < 28) { ++unresolved; continue; }
        if (!used.insert(key).second) continue;
        const Bytes e{entry->raw};
        const auto count = e.u32(24);
        const auto* group = db.find_collection(c_groups, ref_key(entry->raw));
        std::vector<std::string> categories;
        if (const auto* list = field(db, group, f_list); list && list->array)
            for (const auto& item : list->array->items) { // tLWGroupEntry: RefSpec + f32 probability + pad
                if (item.size() < 28) continue;
                const double probability = rnd(Bytes{item}.f32(24), 6);
                const auto* category = db.find_collection(c_categories, ref_key(item));
                std::vector<std::string> recipes;
                if (const auto* ents = field(db, category, f_list); ents && ents->array)
                    for (const auto& ref : ents->array->items) {
                        const auto* entity = db.find_collection(c_entities, ref_key(ref));
                        const auto* model_ref = field(db, entity, f_model);
                        if (!model_ref || model_ref->array) continue;
                        const auto model_key = ref_key(model_ref->raw);
                        const auto sub = groups.find(model_key);
                        const std::vector<std::uint64_t> one{model_key};
                        for (const auto pick : sub == groups.end() ? one : sub->second) {
                        const auto* model = db.find_collection(c_models, pick);
                        const auto* recipe_v = field(db, model, f_recipe);
                        const std::string recipe = recipe_v && recipe_v->is_text() && !recipe_v->array ? recipe_v->text() : std::string();
                        if (recipe.empty()) continue;
                        recipes.push_back(recipe);
                        // the model's presentation, once per recipe, from its first entity that has colours_red (pack_population.py)
                        const auto* red = field(db, model, f_red);
                        if (!red || !red->array || text.seen.contains(recipe)) continue;
                        text.seen.insert(recipe);
                        const auto colours = [&](const assets::AttribValue* v) {
                            std::string s;
                            const auto list = v && v->array ? v->vector4_array() : std::vector<std::array<float, 4>>{};
                            s += std::to_string(list.size());
                            const auto in_form = [&](float x) { return linear_colours ? x * x : x; };
                            for (const auto& c : list) s += ' ' + num(rnd(in_form(c[0]), 6)) + ' ' + num(rnd(in_form(c[1]), 6)) + ' ' + num(rnd(in_form(c[2]), 6));
                            return s;
                        };
                        const auto three = [&](std::uint64_t f) -> std::optional<std::array<double, 3>> {
                            const auto* v = field(db, model, f);
                            if (!v || v->array || v->raw.size() < 12) return std::nullopt;
                            const Bytes b{v->raw};
                            return std::array<double, 3>{rnd(b.f32(0), 6), rnd(b.f32(4), 6), rnd(b.f32(8), 6)};
                        };
                        std::uint64_t model_category = 0;
                        if (const auto* v = field(db, model, f_category); v && !v->array)
                            for (const auto byte : v->raw.first(std::min<std::size_t>(v->raw.size(), 8))) model_category = model_category << 8 | byte;
                        const auto low = three(f_opacity_low).value_or(std::array<double, 3>{}), high = three(f_opacity_high).value_or(std::array<double, 3>{});
                        std::string line = "model " + recipe + ' ' + std::to_string(model_category);
                        for (const auto v : low) line += ' ' + num(v);
                        for (const auto v : high) line += ' ' + num(v);
                        line += ' ' + colours(red) + ' ' + colours(field(db, model, f_blue));
                        text.models.push_back(std::move(line));
                        if (const auto main = three(f_collision_main), arm = three(f_collision_arm); main && arm) {
                            std::string c = "collision " + recipe;
                            for (const auto v : *main) c += ' ' + num(v);
                            for (const auto v : *arm) c += ' ' + num(v);
                            text.models.push_back(std::move(c));
                        }
                        }
                    }
                if (!recipes.empty()) {
                    std::string line = "category " + num(probability) + ' ' + std::to_string(recipes.size());
                    for (const auto& r : recipes) line += ' ' + r;
                    categories.push_back(std::move(line));
                }
            }
        const auto r = rects.find(key);
        const auto rect_count = r == rects.end() ? 0 : r->second.size();
        std::string block = "key " + std::string(vehicle ? "vehicle" : "npc") + ' ' + db.name(key) + ' ' + std::to_string(count) + ' ' +
                            std::to_string(rect_count) + ' ' + std::to_string(categories.size());
        if (r != rects.end())
            for (const auto& box : r->second) block += "\nrect " + num(box[0]) + ' ' + num(box[1]) + ' ' + num(box[2]) + ' ' + num(box[3]);
        for (const auto& c : categories) block += '\n' + c;
        text.keys.push_back(std::move(block));
    }
    if (unresolved) log << "LIVING_WORLD_DATA " << (vehicle ? "vehicle" : "npc") << " census: " << unresolved << " key(s) without a livingworld_census record\n";
}

// ---------------------------------------------------------------------------------------------------------------- RAIN
struct Curve { std::array<double, 3> p0{}, p1{}, t0{}, t1{}; double length{}; std::array<double, 16> arc{}; };
Curve curve(const Bytes& b, std::size_t at) { // rain_data.parse_curve + arc_table, rounded as the JSON was
    Curve c;
    for (unsigned k = 0; k < 3; ++k) {
        c.p0[k] = rnd(b.f32(at + 4 * k), 4); c.p1[k] = rnd(b.f32(at + 16 + 4 * k), 4);
        c.t0[k] = rnd(b.f32(at + 32 + 4 * k), 4); c.t1[k] = rnd(b.f32(at + 48 + 4 * k), 4);
    }
    c.length = rnd(b.f32(at + 0x40), 4);
    if (b.u32(at + 0x44) == 16) {
        const auto table = at + b.u32(at + 0x48);
        for (unsigned k = 0; k < 16; ++k) c.arc[k] = rnd(b.f32(table + 4 * k), 4);
    }
    return c;
}
std::string curve_numbers(const Curve& c) {
    std::string s;
    for (const auto* v : {&c.p0, &c.p1, &c.t0, &c.t1}) for (const auto x : *v) s += ' ' + num(x);
    s += ' ' + num(c.length);
    for (const auto a : c.arc) s += ' ' + num(a);
    return s;
}

// ---------------------------------------------------------------------------------------------------------------- navmesh
struct NavPoly { int cls{}; std::vector<std::array<double, 3>> v; std::vector<int> nb; };
struct NavTile { long cx{}, cz{}; std::vector<NavPoly> polys; double half = 50.0; }; // half: half the tile's side (Skate 3: 100 m tiles)

void nav_graphs(const Bytes& rec, std::size_t t, long cx, long cz, std::vector<NavTile>& out) {
    if (rec.u32(t) != 0xFFFFFFFFu || rec.u32(t + 4) != 2) return; // not a tile header
    if (rec.u32(t + 8) == 0) return;                                // an empty tile stub
    const std::size_t q = t + 24 + 12; // the navmesh chunk {0xFFFFFFFF, 23, graph count}: parsed whatever its marker (navmesh_data.py only notes it)
    std::size_t e = q + 12;
    for (std::uint32_t g = 0, n = rec.u32(q + 8); g < n; ++g) {
        const auto pbytes = rec.u32(e + 8);
        const std::size_t base = e + 312;
        NavTile tile{cx, cz, {}};
        std::unordered_map<std::uint32_t, int> by_offset;
        std::vector<std::vector<std::uint32_t>> links;
        for (std::uint32_t off = 0; off < pbytes;) {
            const std::size_t p = base + off;
            const auto count = rec.u32(p + 40) & 0x7F;
            const auto w44 = rec.u32(p + 44);
            NavPoly poly;
            poly.cls = static_cast<int>(std::max((w44 >> 8) & 0xF, (w44 >> 12) & 0xF));
            auto& l = links.emplace_back();
            for (std::uint32_t i = 0; i < count; ++i) {
                const std::size_t vo = p + 52 + 24 * i;
                l.push_back(rec.u32(vo));
                poly.v.push_back({rec.f32(vo + 4), rec.f32(vo + 8), rec.f32(vo + 12)});
            }
            by_offset[off] = static_cast<int>(tile.polys.size());
            tile.polys.push_back(std::move(poly));
            off += 52 + 24 * count;
        }
        for (std::size_t i = 0; i < tile.polys.size(); ++i)
            for (const auto link : links[i]) {
                if (link == 0) { tile.polys[i].nb.push_back(-1); continue; }
                const auto it = link >= 312 ? by_offset.find(link - 312) : by_offset.end();
                tile.polys[i].nb.push_back(it == by_offset.end() ? -2 : it->second);
            }
        out.push_back(std::move(tile));
        e += rec.u32(e + 12);
    }
}

// navmesh_data.stitch: the DERIVED cross-tile links and their portals.
struct Portal { int ta, pa, ea, tb, pb, eb; std::array<double, 3> a{}, b{}; };

// ==== classic worlds ==== Skate 2's NavMesh2 tile (0xEB0022; Wispp's living_world_nav_mesh_asset.rs, NavMesh2 Fixup 0x829c7a20): triangles.
// Header: five asset ids (the tile's own, then the four beside it), bounds at 0x30 / 0x40, point / edge / cell counts at 0x50 / 0x54 /
// 0x58 and their offsets at 0x5C / 0x60 / 0x64 (12, 44 and 56 byte records). A cell: three point indices, three edges, centroid at 0x24,
// fixed cost at 0x30; an edge: two point indices and its two cells. A cell reference is slot << 29 | index, slot 0 this tile, 1-4 the
// header's neighbours (pathogen ResolveCell: all ones, slot 7 or index 0x1FFFFFFF is none).
struct ClassicNavTile {
    std::array<std::uint64_t, 5> ids{};
    std::uint64_t asset{}; // the stream asset it came in
    NavTile tile;
    std::vector<std::array<std::uint32_t, 3>> cross; // poly, edge, a reference into another tile
};
ClassicNavTile classic_nav_tile(const Bytes& b) {
    ClassicNavTile out;
    for (std::size_t i = 0; i < 5; ++i) out.ids[i] = b.u64(i * 8);
    const auto points = b.u32(0x50), edges = b.u32(0x54), cells = b.u32(0x58);
    const auto points_at = b.u32(0x5C), edges_at = b.u32(0x60), cells_at = b.u32(0x64);
    b.need(points_at, std::size_t(points) * 12);
    b.need(edges_at, std::size_t(edges) * 44);
    b.need(cells_at, std::size_t(cells) * 56);
    const auto point = [&](std::uint32_t id) -> std::array<double, 3> {
        if (id >= points) throw std::runtime_error("navmesh2 point index");
        const std::size_t at = points_at + 12 * std::size_t(id);
        return {b.f32(at), b.f32(at + 4), b.f32(at + 8)};
    };
    out.tile.cx = static_cast<long>(std::nearbyint((b.f32(0x30) + b.f32(0x40)) / 2));
    out.tile.cz = static_cast<long>(std::nearbyint((b.f32(0x38) + b.f32(0x48)) / 2));
    for (std::uint32_t c = 0; c < cells; ++c) {
        const std::size_t at = cells_at + 56 * std::size_t(c);
        const std::array<std::uint32_t, 3> pt{b.u32(at), b.u32(at + 4), b.u32(at + 8)};
        NavPoly poly;
        poly.cls = std::clamp(static_cast<int>(std::nearbyint(b.f32(at + 0x30))), 1, 15);
        for (const auto p : pt) poly.v.push_back(point(p));
        poly.nb.assign(3, -1);
        for (std::size_t j = 0; j < 3; ++j) {
            const auto e = b.u32(at + 12 + 4 * j);
            if (e >= edges) continue;
            const std::size_t ea = edges_at + 44 * std::size_t(e);
            const auto pa = b.u32(ea), pb = b.u32(ea + 4), c0 = b.u32(ea + 8), c1 = b.u32(ea + 12);
            int side = -1; // the polygon edge (v[i], v[i + 1]) this edge is
            for (int i = 0; i < 3; ++i)
                if ((pt[i] == pa && pt[(i + 1) % 3] == pb) || (pt[i] == pb && pt[(i + 1) % 3] == pa)) side = i;
            if (side < 0) continue;
            const auto self = [&](std::uint32_t r) { return r >> 29 == 0 && (r & 0x1FFFFFFF) == c; };
            const auto other = self(c0) ? c1 : c0;
            const auto slot = other >> 29, index = other & 0x1FFFFFFF;
            if (other == 0xFFFFFFFFu || slot == 7 || index == 0x1FFFFFFF || self(other)) continue;
            if (slot == 0) { if (index < cells) poly.nb[static_cast<std::size_t>(side)] = static_cast<int>(index); }
            else if (slot < 5) out.cross.push_back({c, static_cast<std::uint32_t>(side), other});
        }
        out.tile.polys.push_back(std::move(poly));
    }
    return out;
}

// ==== classic worlds ==== Skate 1's navmesh tile (pegasus::tNavMeshData 0xEB0012; the Skate 1 source's pegasus/navmeshdata.h and its
// Fixup, the lists' offsets at +24 / +28 / +32): a square grid n edges a side (+20), (n + 1)^2 points, (3n + 2) n edges, 2 n^2 cells.
// A cell (36 B): three u16 point ids, three u16 edge ids, three u16 neighbour ids, centroid at +20, cost at +32; an edge (36 B): two
// u16 point ids and the two u16 cells beside it (0xFFFF none: the tile's border). The tiles are stitched by their borders.
NavTile skate1_nav_tile(const Bytes& b) {
    const std::size_t n = b.u32(20);
    if (n == 0 || n > 1024) throw std::runtime_error("navmesh1 grid size " + std::to_string(n));
    const std::size_t points = (n + 1) * (n + 1), edges = (3 * n + 2) * n, cells = 2 * n * n;
    const auto points_at = b.u32(24), edges_at = b.u32(28), cells_at = b.u32(32);
    b.need(points_at, points * 12);
    b.need(edges_at, edges * 36);
    b.need(cells_at, cells * 36);
    const auto point = [&](std::size_t id) -> std::array<double, 3> {
        if (id >= points) throw std::runtime_error("navmesh1 point index");
        const std::size_t at = points_at + 12 * id;
        return {b.f32(at), b.f32(at + 4), b.f32(at + 8)};
    };
    NavTile tile;
    double lo_x = 1e30, hi_x = -1e30, lo_z = 1e30, hi_z = -1e30;
    for (std::size_t i = 0; i < points; ++i) {
        const auto p = point(i);
        lo_x = std::min(lo_x, p[0]); hi_x = std::max(hi_x, p[0]); lo_z = std::min(lo_z, p[2]); hi_z = std::max(hi_z, p[2]);
    }
    tile.cx = std::lround((lo_x + hi_x) / 2);
    tile.cz = std::lround((lo_z + hi_z) / 2);
    tile.half = std::round(std::max(hi_x - lo_x, hi_z - lo_z)) / 2;
    for (std::size_t c = 0; c < cells; ++c) {
        const std::size_t at = cells_at + 36 * c;
        const std::array<std::uint16_t, 3> pt{b.u16(at), b.u16(at + 2), b.u16(at + 4)};
        NavPoly poly;
        poly.cls = std::clamp(static_cast<int>(std::nearbyint(b.f32(at + 32))), 1, 15);
        for (const auto p : pt) poly.v.push_back(point(p));
        poly.nb.assign(3, -1);
        for (std::size_t j = 0; j < 3; ++j) {
            const std::size_t e = b.u16(at + 6 + 2 * j);
            if (e >= edges) continue;
            const std::size_t ea = edges_at + 36 * e;
            const auto pa = b.u16(ea), pb = b.u16(ea + 2), c0 = b.u16(ea + 4), c1 = b.u16(ea + 6);
            int side = -1;
            for (int i = 0; i < 3; ++i)
                if ((pt[i] == pa && pt[(i + 1) % 3] == pb) || (pt[i] == pb && pt[(i + 1) % 3] == pa)) side = i;
            const std::size_t other = c0 == c ? c1 : c0;
            if (side >= 0 && other != 0xFFFF && other < cells && other != c) poly.nb[static_cast<std::size_t>(side)] = static_cast<int>(other);
        }
        tile.polys.push_back(std::move(poly));
    }
    return tile;
}
std::vector<Portal> stitch(const std::vector<NavTile>& tiles) {
    std::map<std::pair<long, long>, int> by_cell;
    for (std::size_t i = 0; i < tiles.size(); ++i) by_cell[{tiles[i].cx, tiles[i].cz}] = static_cast<int>(i); // last wins (dict)
    struct Edge { double lo, hi, y; int poly, edge; std::array<double, 3> a, b; int lax; };
    struct Side { int ax, sign; long dx, dz; int opposite; };
    static constexpr Side sides[4]{{0, 1, 100, 0, 1}, {0, -1, -100, 0, 0}, {2, 1, 0, 100, 3}, {2, -1, 0, -100, 2}}; // E W N S
    std::map<std::pair<int, int>, std::vector<Edge>> edges;
    for (std::size_t ti = 0; ti < tiles.size(); ++ti) {
        const auto& t = tiles[ti];
        for (std::size_t pi = 0; pi < t.polys.size(); ++pi) {
            const auto& p = t.polys[pi];
            const auto n = p.v.size();
            for (std::size_t i = 0; i < n; ++i) {
                if (p.nb[i] != -1) continue;
                const auto& a = p.v[i];
                const auto& b = p.v[(i + 1) % n];
                for (int s = 0; s < 4; ++s) {
                    const auto& side = sides[s];
                    const double bound = static_cast<double>(side.ax == 0 ? t.cx : t.cz) + side.sign * t.half;
                    if (std::abs(a[side.ax] - bound) < 0.5 && std::abs(b[side.ax] - bound) < 0.5 && std::abs(a[side.ax] - b[side.ax]) < 0.05) {
                        const int lax = side.ax == 0 ? 2 : 0;
                        edges[{static_cast<int>(ti), s}].push_back({std::min(a[lax], b[lax]), std::max(a[lax], b[lax]), (a[1] + b[1]) / 2,
                                                                   static_cast<int>(pi), static_cast<int>(i), a, b, lax});
                    }
                }
            }
        }
    }
    std::map<std::array<int, 6>, Portal> portals;
    for (const auto& [where, list] : edges) {
        const auto [ti, s] = where;
        const auto& side = sides[s];
        const long step = std::lround(2 * tiles[ti].half); // Skate 3: 100, as side.dx / dz
        const auto nb = by_cell.find({tiles[ti].cx + (side.dx > 0 ? step : side.dx < 0 ? -step : 0), tiles[ti].cz + (side.dz > 0 ? step : side.dz < 0 ? -step : 0)});
        if (nb == by_cell.end()) continue;
        const auto other = edges.find({nb->second, side.opposite});
        if (other == edges.end()) continue;
        for (const auto& e : list)
            for (const auto& o : other->second) {
                if (!(std::min(e.hi, o.hi) - std::max(e.lo, o.lo) > 0.05 && std::abs(e.y - o.y) < 1.5)) continue;
                std::array<int, 3> mine{ti, e.poly, e.edge}, theirs{nb->second, o.poly, o.edge};
                const auto first = std::min(mine, theirs), second = std::max(mine, theirs);
                const std::array<int, 6> key{first[0], first[1], first[2], second[0], second[1], second[2]};
                if (portals.contains(key)) continue;
                std::array<std::array<double, 3>, 2> ends{};
                const double along[2]{std::max(e.lo, o.lo), std::min(e.hi, o.hi)};
                for (int k = 0; k < 2; ++k) {
                    std::array<double, 3> pt[2]{};
                    const std::array<double, 3>* ab[2][2]{{&e.a, &e.b}, {&o.a, &o.b}};
                    for (int j = 0; j < 2; ++j) {
                        const auto& e0 = *ab[j][0];
                        const auto& e1 = *ab[j][1];
                        const double u = e1[e.lax] != e0[e.lax] ? (along[k] - e0[e.lax]) / (e1[e.lax] - e0[e.lax]) : 0.0;
                        for (int c = 0; c < 3; ++c) pt[j][c] = e0[c] + (e1[c] - e0[c]) * u;
                    }
                    for (int c = 0; c < 3; ++c) ends[k][c] = rnd((pt[0][c] + pt[1][c]) / 2, 3);
                }
                portals[key] = {key[0], key[1], key[2], key[3], key[4], key[5], ends[0], ends[1]};
            }
    }
    std::vector<Portal> out;
    for (const auto& [key, p] : portals) out.push_back(p);
    return out;
}

// ---------------------------------------------------------------------------------------------------------------- files
void write_file(const fs::path& path, const std::string& bytes) {
    const auto tmp = fs::path(path.string() + ".tmp");
    {
        skate3::io::ofstream out(tmp, std::ios::binary);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        if (!out) throw std::runtime_error("cannot write " + tmp.string());
    }
    std::error_code ec;
    skate3::io::remove(path, ec);
    skate3::io::rename(tmp, path, ec);
    if (ec) throw std::runtime_error("cannot write " + path.string() + ": " + ec.message());
}
template <class T> void put(std::string& s, T v) { s.append(reinterpret_cast<const char*>(&v), sizeof v); } // little-endian (x64)

std::string stamp(const fs::path& p) {
    std::error_code ec;
    std::ostringstream o;
    o << fs::absolute(p, ec).string() << ' ' << skate3::io::file_size(p, ec) << ' ' << skate3::io::last_write_time(p, ec).time_since_epoch().count();
    return o.str();
}
std::string read_text(const fs::path& p) {
    skate3::io::ifstream in(p, std::ios::binary);
    std::ostringstream o;
    o << in.rdbuf();
    return o.str();
}

// ==== classic worlds ==== Skate 1's one vault (data/db/skater.vlt + .bin, loose on its disc: classes and collections, as Skate 2's)
std::shared_ptr<const assets::AttribDatabase> skate1_vault(const fs::path& data) {
    struct Owned { std::vector<std::uint8_t> vlt, bin; std::optional<assets::AttribDatabase> db; };
    auto owned = std::make_shared<Owned>();
    const auto bytes = [](const fs::path& p) { // (as skate1_world.cpp reads it: a disc image's files come through skate3::io)
        skate3::io::ifstream in(p, std::ios::binary);
        return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    };
    owned->vlt = bytes(data / "db" / "skater.vlt");
    owned->bin = bytes(data / "db" / "skater.bin");
    if (owned->vlt.empty() || owned->bin.empty()) throw std::runtime_error("no db/skater.vlt + .bin in " + data.string());
    owned->db.emplace(assets::AttribDatabase::load(owned->vlt, owned->bin, owned->vlt, owned->bin));
    return std::shared_ptr<const assets::AttribDatabase>(owned, &*owned->db);
}

std::unique_ptr<assets::WorldArchive> open_world(const Inputs& in, const std::string& world) {
    std::error_code ec;
    // ==== classic worlds ==== (2026-12-07, user: "pull all skate 1 and 2 peds and traffic and make them work") Skate 2's San Vanelona: its one
    // world stream BAM in content/worldbam.big, the same stream stack as a Skate 3 district (skate2_world.hpp)
    if (assets::is_skate2_world(world))
        if (const auto data = assets::find_skate2_data()) return std::make_unique<assets::WorldArchive>(assets::skate2_world_location(*data));
    if (skate3::io::exists(in.data_dir / "content" / ("worldDIST_" + world + ".big"), ec)) return std::make_unique<assets::WorldArchive>(in.data_dir, world);
    for (const auto& pack : in.dlc_bigs)
        for (const auto& stream : {"DIST_" + world, world})
            try { return std::make_unique<assets::WorldArchive>(assets::WorldStreamLocation{pack, stream}); }
            catch (const std::exception&) {}
    return nullptr;
}

} // namespace

Files ensure(const Inputs& in, const std::string& world, const fs::path& cache_dir, std::ostream& log) {
    Files files;
    try {
        const auto began = std::chrono::steady_clock::now();
        // ==== classic worlds ==== Skate 1's San Vanelona is one loose BAM stream on its disc (skate1_world.hpp), not an archive
        const auto skate1_data = world == assets::kSkate1WorldStem ? assets::find_skate1_data() : std::nullopt;
        const auto skate1_stream = skate1_data ? *skate1_data / "content" / "world" / "stream" / "BAM.xsf" : fs::path();
        std::unique_ptr<assets::WorldArchive> archive;
        if (!skate1_data) archive = open_world(in, world);
        if (!archive && !skate1_data) { log << "LIVING_WORLD_DATA " << world << ": no world stream in the game data\n"; return files; }
        // ==== classic worlds ==== Skate 2's census chain is in its own attribute database (data/db/db.big), Skate 1's in data/db/skater.vlt
        const auto skate2_data = assets::is_skate2_world(world) ? assets::find_skate2_data() : std::nullopt;
        const auto db_big = skate2_data ? *skate2_data / "db" / "db.big" : skate1_data ? *skate1_data / "db" / "skater.vlt" : in.data_dir / "big" / "db.big";
        const auto stream_path = archive ? archive->big_path() : skate1_stream;
        const std::string key = "living-world-data 1\n" + std::string(skate2_data ? "classic 1\n" : skate1_data ? "skate1 2\n" : "") + // ==== classic worlds ==== their build's version (skate1 2: colours squared)
                                stamp(stream_path) + '\n' + (archive ? archive->stream_directory() : std::string()) + '\n' + stamp(db_big) + '\n' +
                                (in.tu3_image.empty() ? "no tu3\n" : "tu3 " + std::to_string(in.tu3_image.size()) + '\n');
        const auto base = cache_dir / world;
        const auto path = [&](const char* ext) { return fs::path(base.string() + ext); };
        const auto key_path = path(".lwkey");
        const auto have = read_text(key_path);
        std::error_code ec;
        if (have.starts_with(key)) { // the key, then the kinds built
            const auto kinds = have.substr(key.size());
            const auto take = [&](const char* ext, fs::path& out) { if (kinds.find(ext) != std::string::npos && skate3::io::exists(path(ext), ec)) out = path(ext); };
            take(".s3census", files.census); take(".s3rain", files.rain); take(".s3navmesh", files.navmesh); take(".s3roads", files.roads); take(".s3aipath", files.aipath);
            bool complete = true;
            for (const char* ext : {".s3census", ".s3rain", ".s3navmesh", ".s3roads", ".s3aipath"})
                complete = complete && (kinds.find(ext) == std::string::npos || skate3::io::exists(path(ext), ec));
            if (complete) return files;
            files = {};
        }
        log << "LIVING_WORLD_DATA building " << world << " from " << stream_path.string()
            << (!archive || archive->stream_directory().empty() ? std::string() : " (" + archive->stream_directory() + ")") << " ...\n" << std::flush;

        // One pass over the Sim stream: the records the five files need (arena_streams.iter_records: by asset id).
        std::vector<Record> records;
        // ==== classic worlds ==== Skate 1 / Skate 2 know a painted layer by a GUID whose high word is its layer number (Skate 2 sLayerData
        // 0x83024690, Rust world_painter_layer.rs LAYER_GUIDS; Skate 1 worldpaintertypes.h: eNPC_Census 2, eVehicle_Census 5), Skate 3 by the
        // hash of its name
        const bool classic = skate2_data.has_value() || skate1_data.has_value();
        // their palettes (region word -> name) and where a key table keeps its count (Skate 2's dictionary +0; Skate 1 +4 as Skate 3:
        // research/SKATE1_WORLD.md "Colour grade")
        const std::span<const Skate2Region> palette = skate1_data ? std::span<const Skate2Region>(kSkate1PaletteToc) : std::span<const Skate2Region>(kSkate2PaletteToc);
        const std::size_t key_count_at = skate2_data ? 0 : 4;
        const auto npc_layer = classic ? 0x0000000203e387c2ull : assets::attrib_hash64("livingworld_npc_census");
        const auto vehicle_layer = classic ? 0x0000000503e387c2ull : assets::attrib_hash64("livingworld_vehicle_census");
        std::vector<Tile> npc_tiles, vehicle_tiles;
        std::vector<std::pair<std::uint64_t, std::pair<bool, Tile>>> layer_tiles;
        const auto scan = [&](std::uint64_t asset_id, const std::string& cell, std::span<const std::uint8_t> a) {
            if (a.size() < 0x40 || a[0] != 0x89 || a[1] != 'R' || a[2] != 'W' || a[3] != '4') return;
            try {
                const Bytes b{a};
                const auto count = b.u32(0x20), directory = b.u32(0x30);
                std::vector<std::array<std::uint32_t, 3>> dir(count); // offset, size, type
                for (std::uint32_t i = 0; i < count; ++i) dir[i] = {b.u32(directory + 24 * i), b.u32(directory + 24 * i + 8), b.u32(directory + 24 * i + 20)};
                for (const auto& [offset, size, type] : dir) {
                    // (==== classic worlds ==== Skate 1's AI paths are left out: their trick ids are not the TU3 table's)
                    if (type == kRain || (type == kAiPath && !skate1_data) || type == kNavMesh || (classic && type == kNavMesh2) || (skate1_data && type == kNavMesh1)) {
                        b.need(offset, size);
                        records.push_back({asset_id, cell, type, std::vector<std::uint8_t>(a.begin() + offset, a.begin() + offset + size)});
                    } else if (type == kLayer) { // region_layers
                        const auto layer = b.u64(offset + 8);
                        if (layer != npc_layer && layer != vehicle_layer) continue;
                        const auto tree_index = b.u32(offset), table_index = b.u32(offset + 4);
                        if (tree_index >= count || table_index >= count) continue;
                        const std::size_t tree = dir[tree_index][0], table = dir[table_index][0];
                        Tile t;
                        t.box = {b.f32(tree), b.f32(tree + 4), b.f32(tree + 16), b.f32(tree + 20)};
                        const auto nodes = b.u32(tree + 32), nodes_at = b.u32(tree + 36);
                        for (std::uint32_t i = 0; i < nodes; ++i) {
                            std::array<std::uint16_t, 5> n{};
                            for (unsigned k = 0; k < 5; ++k) n[k] = b.u16(tree + nodes_at + 10 * i + 2 * k);
                            t.nodes.push_back(n);
                        }
                        // ==== classic worlds ==== Skate 2 / Skate 1: the entry's first word is a region of the palette (kSkate2PaletteToc,
                        // GetTOCEntry 0x82ceae30: the dictionary's count at +0), the census key the hash of its name; Skate 3 stores the key itself
                        const auto keys = b.u32(table + (classic ? key_count_at : 4)), keys_at = b.u32(table + 12);
                        for (std::uint32_t i = 0; i < keys; ++i) {
                            const auto at = b.u32(table + keys_at + 8 * i);
                            if (classic) {
                                const auto region = b.u32(table + at);
                                const auto named = std::find_if(palette.begin(), palette.end(), [&](const auto& r) { return r.guid_high == region; });
                                t.keys.push_back(named == palette.end() ? 0 : assets::attrib_hash64(named->name));
                            } else t.keys.push_back(std::uint64_t(b.u32(table + at + 4)) << 32 | b.u32(table + at)); // stored low word first
                        }
                        layer_tiles.push_back({asset_id, {layer == vehicle_layer, std::move(t)}});
                    }
                }
            } catch (const std::exception& e) {
                log << "LIVING_WORLD_DATA " << world << " arena " << hex16(asset_id) << ": " << e.what() << '\n';
            }
        };
        if (archive) archive->for_each_asset("Sim", 0, [&](const assets::StreamAsset& asset) { scan(asset.asset_id, asset.cell, asset.data); }, false);
        else { // ==== classic worlds ==== Skate 1: every near-cell asset of its one stream (models and textures too: built once, then cached)
            const auto stats = assets::visit_skate1_world(*skate1_data, [&](const assets::AtocRecord& r, std::span<const std::uint8_t> bytes) { scan(r.asset_id, "BAM", bytes); });
            log << "LIVING_WORLD_DATA " << world << ": Skate 1 stream, " << stats.unique_assets << " assets, " << stats.bytes_read / (1024 * 1024) << " MB read\n";
        }
        // ==== classic worlds ==== Skate 2 carries its pedestrian navmesh in the Presentation stream, not Sim (BAM_Pres: about a hundred
        // NavMesh2 arenas; Wispp's docs/evidence/pedestrian-pres-navigation-registration-2026-10-01.md, ProcessNavMesh2Data 0x82d5f230
        // registers them with the simulation from a Pres collection). Read from the slot index, only each asset's CPU section (their
        // arenas are typed as models: the navmesh is CPU data, the GPU halves of the models and textures are not read).
        if (skate2_data && archive) try {
            const auto index = archive->index_slots("Pres");
            std::vector<std::pair<std::uint64_t, const assets::StreamSlotRef*>> refs;
            for (const auto& [id, ref] : index.first) refs.push_back({id, &ref});
            std::sort(refs.begin(), refs.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            std::map<std::uint32_t, std::size_t> types_read, types_nav;
            for (const auto& [id, ref] : refs) {
                const auto a = archive->read_asset(index, *ref, true);
                ++types_read[ref->asset_type];
                if (a.size() < 0x40 || a[0] != 0x89 || a[1] != 'R' || a[2] != 'W' || a[3] != '4') continue;
                const Bytes b{a};
                const auto count = b.u32(0x20), directory = b.u32(0x30);
                for (std::uint32_t i = 0; i < count; ++i) {
                    const auto offset = b.u32(directory + 24 * i), size = b.u32(directory + 24 * i + 8), type = b.u32(directory + 24 * i + 20);
                    if (type != kNavMesh2) continue;
                    b.need(offset, size);
                    records.push_back({id, index.cells[ref->cell].stem, type, std::vector<std::uint8_t>(a.begin() + offset, a.begin() + offset + size)});
                    ++types_nav[ref->asset_type];
                }
            }
            log << "LIVING_WORLD_DATA " << world << " Pres stream: " << refs.size() << " assets (CPU sections) read for NavMesh2 (types";
            for (const auto& [t, n] : types_read) log << ' ' << std::hex << t << std::dec << ':' << n << (types_nav.contains(t) ? " nav " + std::to_string(types_nav[t]) : std::string());
            log << ")\n";
        } catch (const std::exception& e) {
            log << "LIVING_WORLD_DATA " << world << " Pres stream: " << e.what() << '\n';
        }
        std::stable_sort(records.begin(), records.end(), [](const Record& a, const Record& b) { return a.asset < b.asset; });
        std::stable_sort(layer_tiles.begin(), layer_tiles.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (auto& [id, t] : layer_tiles) (t.first ? vehicle_tiles : npc_tiles).push_back(std::move(t.second));
        skate3::io::create_directories(cache_dir, ec);
        std::string kinds;
        const auto publish = [&](const char* ext, const std::string& bytes, fs::path& out) { write_file(path(ext), bytes); out = path(ext); kinds += ext; kinds += '\n'; };

        // ---- census (extract_living_world.py + pack_population.py)
        if (!npc_tiles.empty() || !vehicle_tiles.empty()) try { // (a census that cannot be read leaves the roads and the navmesh)
            // ==== classic worlds ==== Skate 2's one vault (skater.vlt + .bin in its db.big: skate2_data.hpp skate2_vault)
            const auto db = skate2_data ? assets::skate2_vault(*skate2_data) : skate1_data ? skate1_vault(*skate1_data) : assets::shared_attrib_database(db_big);
            CensusText npc, vehicle;
            std::set<std::uint64_t> used;
            census_layer(*db, npc_tiles, false, classic, npc, used, log, skate1_data.has_value());
            vehicle.seen = npc.seen;
            census_layer(*db, vehicle_tiles, true, classic, vehicle, used, log, skate1_data.has_value());
            std::string text = "S3CENSUS3\n";
            for (const auto* c : {&npc, &vehicle}) for (const auto& k : c->keys) text += k + '\n';
            for (const auto* c : {&npc, &vehicle}) for (const auto& m : c->models) text += m + '\n';
            if (!npc.keys.empty() || !vehicle.keys.empty()) publish(".s3census", text, files.census);
        } catch (const std::exception& e) {
            log << "LIVING_WORLD_DATA " << world << " census not built: " << e.what() << '\n';
        }

        // ---- RAIN roads, passages and the camera's road surface (rain_data.py, pack_population.py, pack_road_edges.py)
        {
            struct RoadOut { std::string line; std::vector<std::string> segs; std::vector<std::string> edges; };
            std::vector<std::pair<std::uint64_t, RoadOut>> roads;
            std::unordered_set<std::uint64_t> road_ids, intersection_ids;
            std::vector<std::string> passages;
            struct Pending { std::uint64_t intersection; std::uint64_t in, out; std::string numbers; };
            std::vector<Pending> pending;
            for (const auto& r : records) {
                if (r.type != kRain) continue;
                const Bytes b{r.bytes};
                const auto ni = b.u32(0x20), nr = b.u32(0x24), pi = b.u32(0x2C), pr = b.u32(0x30);
                for (std::uint32_t i = 0; i < nr; ++i) {
                    const std::size_t o = pr + 160ull * i;
                    const auto id = b.u64(o);
                    if (!road_ids.insert(id).second) continue;
                    RoadOut road;
                    const auto nseg = b.u32(o + 0x78), segptr = b.u32(o + 0x7C);
                    road.line = "road " + hex16(id) + ' ' + hex16(b.u64(o + 8)) + ' ' + hex16(b.u64(o + 64)) + ' ' + num(rnd(b.f32(o + 0x80), 4)) + ' ' +
                                std::to_string(b.u32(o + 0x84)) + ' ' + num(rnd(b.f32(o + 0x88), 3)) + ' ' + std::to_string(nseg);
                    for (std::uint32_t k = 0; k < nseg; ++k) {
                        const std::size_t so = o + segptr + 224ull * k;
                        road.segs.push_back("seg" + curve_numbers(curve(b, so)));
                        char line[160];
                        std::snprintf(line, sizeof line, "%.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f", rnd(b.f32(so + 0x50), 4), rnd(b.f32(so + 0x58), 4),
                                      rnd(b.f32(so + 0x60), 4), rnd(b.f32(so + 0x68), 4), rnd(b.f32(so + 0x70), 4), rnd(b.f32(so + 0x78), 4),
                                      rnd(b.f32(so + 0x80), 4), rnd(b.f32(so + 0x88), 4));
                        road.edges.push_back(line);
                    }
                    roads.push_back({id, std::move(road)});
                }
                for (std::uint32_t i = 0; i < ni; ++i) {
                    const std::size_t o = pi + 608ull * i;
                    const auto id = b.u64(o + 0x248);
                    if (!intersection_ids.insert(id).second) continue;
                    const auto npass = b.u32(o + 0x254), passptr = b.u32(o + 0x250);
                    for (std::uint32_t k = 0; k < npass; ++k) {
                        const std::size_t po = o + passptr + 112ull * k;
                        const auto w0 = b.u32(po + 0x54), w2 = b.u32(po + 0x5C);
                        if (w0 >= 4 || w2 >= 4) continue;
                        pending.push_back({id, b.u64(o + 0x80 + 56ull * w0), b.u64(o + 0x160 + 56ull * w2),
                                           ' ' + num(rnd(b.f32(po + 0x50), 4)) + curve_numbers(curve(b, po))});
                    }
                }
            }
            if (!roads.empty()) {
                std::string rain = "S3RAIN2 " + std::to_string(roads.size()) + '\n', surface;
                std::size_t segments = 0;
                for (const auto& [id, r] : roads) {
                    rain += r.line + '\n';
                    for (const auto& s : r.segs) rain += s + '\n';
                    for (const auto& e : r.edges) surface += e + '\n';
                    segments += r.edges.size();
                }
                for (const auto& p : pending)
                    if (road_ids.contains(p.in) && road_ids.contains(p.out))
                        rain += "passage " + hex16(p.intersection) + ' ' + hex16(p.in) + ' ' + hex16(p.out) + p.numbers + '\n';
                publish(".s3rain", rain, files.rain);
                publish(".s3roads", "S3ROADS1 " + std::to_string(segments) + '\n' + surface, files.roads);
            }
        }

        // ---- navmesh (navmesh_data.py build + stitch, pack_population.py)
        {
            std::vector<NavTile> tiles;
            static const std::regex cell_name(R"(cSim_(-?\d+)_(-?\d+)_high(\.xsf)?)", std::regex::icase);
            for (const auto& r : records) {
                if (r.type != kNavMesh) continue;
                std::smatch m;
                if (!std::regex_match(r.cell, m, cell_name)) continue; // cSim_Global holds none
                const long cx = std::stol(m[1].str()), cz = std::stol(m[2].str());
                const Bytes b{r.bytes};
                const auto count = b.u32(4), ptrs = b.u32(8);
                for (std::uint32_t i = 0; i < count; ++i)
                    try { nav_graphs(b, b.u32(ptrs + 4 * i), cx, cz, tiles); }
                    catch (const std::exception& e) { log << "LIVING_WORLD_DATA " << world << " navmesh tile " << r.cell << '#' << i << ": " << e.what() << '\n'; }
            }
            std::stable_sort(tiles.begin(), tiles.end(), [](const NavTile& a, const NavTile& b) { return a.cx != b.cx ? a.cx < b.cx : a.cz < b.cz; });
            // ==== classic worlds ==== Skate 2's NavMesh2 tiles name the tiles beside them: their cross-tile links are authored, not stitched
            for (const auto& r : records) // ==== classic worlds ==== Skate 1's grid tiles, stitched by their borders as Skate 3's
                if (r.type == kNavMesh1)
                    try { tiles.push_back(skate1_nav_tile(Bytes{r.bytes})); }
                    catch (const std::exception& e) { log << "LIVING_WORLD_DATA " << world << " navmesh1 " << hex16(r.asset) << ": " << e.what() << '\n'; }
            std::vector<Portal> classic_portals;
            if (skate2_data) {
                std::vector<ClassicNavTile> nav;
                for (const auto& r : records) {
                    if (r.type != kNavMesh2) continue;
                    try { nav.push_back(classic_nav_tile(Bytes{r.bytes})); nav.back().asset = r.asset; }
                    catch (const std::exception& e) { log << "LIVING_WORLD_DATA " << world << " navmesh2 " << r.cell << ": " << e.what() << '\n'; }
                }
                std::unordered_map<std::uint64_t, int> by_id; // low word only, as the game tests (mesh store AddTile)
                for (std::size_t i = 0; i < nav.size(); ++i) { // its own id, and (when the header names none) the asset it came in
                    by_id.emplace(static_cast<std::uint32_t>(nav[i].ids[0]), static_cast<int>(i));
                    by_id.emplace(static_cast<std::uint32_t>(nav[i].asset), static_cast<int>(i));
                }
                for (std::size_t ti = 0; ti < nav.size(); ++ti)
                    for (const auto& [poly, edge, ref] : nav[ti].cross) {
                        const auto named = static_cast<std::uint32_t>(nav[ti].ids[ref >> 29]);
                        const auto there = named ? by_id.find(named) : by_id.end(); // (native tests the low word; 0 = none)
                        if (there == by_id.end()) continue;
                        const int tb = there->second, pb = static_cast<int>(ref & 0x1FFFFFFF);
                        if (static_cast<std::size_t>(pb) >= nav[static_cast<std::size_t>(tb)].tile.polys.size()) continue;
                        const int ta = static_cast<int>(ti), pa = static_cast<int>(poly);
                        if (std::pair{tb, pb} < std::pair{ta, pa}) continue; // once, from the lower end (the other tile names it back)
                        const auto& v = nav[ti].tile.polys[poly].v;
                        const int first = static_cast<int>(tiles.size()); // after any NavPower tiles
                        classic_portals.push_back({first + ta, pa, static_cast<int>(edge), first + tb, pb, -1, v[edge], v[(edge + 1) % v.size()]});
                    }
                for (auto& n : nav) tiles.push_back(std::move(n.tile));
            }
            if (!tiles.empty()) {
                const auto portals = skate2_data ? classic_portals : stitch(tiles);
                std::vector<std::uint32_t> tile_base;
                std::string polys, verts, links;
                std::uint32_t poly_count = 0, vert_count = 0, link_count = 0;
                const auto rounded = [](const std::array<double, 3>& v) { return std::array<float, 3>{float(rnd(v[0], 3)), float(rnd(v[1], 3)), float(rnd(v[2], 3))}; };
                for (const auto& t : tiles) {
                    tile_base.push_back(poly_count);
                    for (const auto& p : t.polys) {
                        put(polys, vert_count);
                        put(polys, static_cast<std::uint32_t>(p.v.size() | static_cast<std::size_t>(p.cls) << 8));
                        for (const auto& v : p.v) for (const auto c : rounded(v)) put(verts, c);
                        vert_count += static_cast<std::uint32_t>(p.v.size());
                        ++poly_count;
                    }
                }
                for (std::size_t ti = 0; ti < tiles.size(); ++ti)
                    for (std::size_t pi = 0; pi < tiles[ti].polys.size(); ++pi) {
                        const auto& p = tiles[ti].polys[pi];
                        for (std::size_t e = 0; e < p.nb.size(); ++e)
                            if (p.nb[e] > static_cast<int>(pi)) {
                                put(links, tile_base[ti] + static_cast<std::uint32_t>(pi));
                                put(links, tile_base[ti] + static_cast<std::uint32_t>(p.nb[e]));
                                for (const auto c : rounded(p.v[e])) put(links, c);
                                for (const auto c : rounded(p.v[(e + 1) % p.v.size()])) put(links, c);
                                ++link_count;
                            }
                    }
                for (const auto& x : portals) {
                    put(links, tile_base[static_cast<std::size_t>(x.ta)] + static_cast<std::uint32_t>(x.pa));
                    put(links, tile_base[static_cast<std::size_t>(x.tb)] + static_cast<std::uint32_t>(x.pb));
                    for (const auto c : x.a) put(links, static_cast<float>(c));
                    for (const auto c : x.b) put(links, static_cast<float>(c));
                    ++link_count;
                }
                std::string blob = "S3NAVM01";
                put(blob, poly_count); put(blob, vert_count); put(blob, link_count);
                publish(".s3navmesh", blob + polys + verts + links, files.navmesh);
                log << "LIVING_WORLD_DATA " << world << " navmesh: " << tiles.size() << " tiles, " << poly_count << " polygons, " << link_count << " links ("
                    << portals.size() << " across tiles)\n";
            }
        }

        // ---- AI skater paths (aipath_data.py + pack_aipaths.py), every copy kept
        {
            lw::ChallengeLines lines;
            for (const auto& r : records) {
                if (r.type != kAiPath) continue;
                const Bytes b{r.bytes};
                const auto path_count = b.u32(0), paths = b.u32(4);
                for (std::uint32_t pi = 0; pi < path_count; ++pi) {
                    const std::size_t pb = paths + 96ull * pi;
                    lw::AiPath p;
                    for (unsigned k = 0; k < 3; ++k) { p.aabb_min[k] = b.f32(pb + 4 * k); p.aabb_max[k] = b.f32(pb + 16 + 4 * k); }
                    const std::size_t nodes = pb + b.u32(pb + 0x30);
                    const auto node_count = static_cast<std::int32_t>(b.u32(pb + 0x34));
                    for (std::int32_t ni = 0; ni < node_count; ++ni) {
                        const std::size_t nb = nodes + 44ull * static_cast<std::size_t>(ni);
                        lw::AiPathNode n;
                        for (unsigned k = 0; k < 3; ++k) { n.position[k] = b.f32(nb + 4 * k); n.velocity[k] = b.f32(nb + 12 + 4 * k); }
                        const auto quat = [&](std::size_t at) { // CompressedQuaternion: byte / 127.5 - 1, normalised
                            std::array<float, 4> q{};
                            float len = 0.f;
                            for (unsigned k = 0; k < 4; ++k) { q[k] = static_cast<float>(b.u8(at + k)) * (1.f / 127.5f) - 1.f; len += q[k] * q[k]; }
                            len = len > 0.f ? 1.f / std::sqrt(len) : 1.f;
                            for (auto& v : q) v *= len;
                            return q;
                        };
                        n.board = quat(nb + 24);
                        n.skater = quat(nb + 28);
                        const auto ext = b.u32(nb + 32);
                        n.frames = b.u8(nb + 36);
                        n.width = b.u8(nb + 37); // width_a (pack_aipaths.py), 1/50 m
                        n.event = b.u8(nb + 39);
                        n.flags = b.u8(nb + 40);
                        if (ext) n.trick = static_cast<std::int16_t>(b.u16(nb + ext + 36));
                        p.nodes.push_back(n);
                    }
                    lines.lines.paths.push_back(std::move(p));
                }
            }
            if (!lines.lines.paths.empty()) {
                std::size_t resolved = 0;
                if (!in.tu3_image.empty()) if (const auto scorables = lw::load_scorables(in.tu3_image); !scorables.empty()) resolved = lw::apply_scorables(lines, scorables);
                std::string blob = "S3AIPTH2";
                put(blob, static_cast<std::uint32_t>(lines.lines.paths.size()));
                std::size_t node_total = 0;
                for (const auto& p : lines.lines.paths) {
                    put(blob, static_cast<std::uint32_t>(p.nodes.size()));
                    for (const auto v : p.aabb_min) put(blob, v);
                    for (const auto v : p.aabb_max) put(blob, v);
                    for (const auto& n : p.nodes) {
                        for (const auto* a : {&n.position, &n.velocity}) for (const auto v : *a) put(blob, v);
                        for (const auto* a : {&n.board, &n.skater}) for (const auto v : *a) put(blob, v);
                        put(blob, static_cast<std::uint16_t>(n.frames));
                        put(blob, n.event);
                        put(blob, n.flags);
                        put(blob, n.trick);
                        put(blob, n.width);
                        put(blob, n.trick_class);
                        put(blob, n.trick_variant);
                    }
                    node_total += p.nodes.size();
                }
                publish(".s3aipath", blob, files.aipath);
                log << "LIVING_WORLD_DATA " << world << " AI paths: " << lines.lines.paths.size() << " path copies, " << node_total << " nodes, "
                    << resolved << " trick nodes named from the TU3 scorable table\n";
            }
        }
        write_file(key_path, key + kinds);
        log << "LIVING_WORLD_DATA " << world << " built in " << std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count()
            << " s:" << (files.census.empty() ? "" : " census") << (files.rain.empty() ? "" : " roads") << (files.navmesh.empty() ? "" : " navmesh")
            << (files.aipath.empty() ? "" : " AI paths") << " (" << cache_dir.string() << ")\n";
    } catch (const std::exception& e) {
        log << "LIVING_WORLD_DATA " << world << " not built: " << e.what() << '\n';
        return {};
    }
    return files;
}

} // namespace skate3::viewer::living_world_data
