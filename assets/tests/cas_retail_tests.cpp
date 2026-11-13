// SPDX-License-Identifier: GPL-3.0-only
// ==== Create-A-Skater ==== the screen's runtime inputs read straight from the game data, against the converted files they
// replace (when those are present):
//  - the cac_* / sponsor collections from db.big (AttribDb::load_db_big) == private/menu/cas/attrib.txt (tools/cas/cas_export.py from
//    collections.jsonl): every collection in order, its class, key, name, parent and every field's text;
//  - the character-creator set from miscload.big (cas_set.hpp, packer frames, RGBA textures) == private/cas/CreateSkater.skate
//    (tools/cas/pack_createskater.py): header, materials with their retail blocks, textures (sizes and texels), vertices, indices.
// Usage: skate3_cas_retail_tests <game data folder (big/db.big, big/miscload.big)> [repo root]
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/cas_set.hpp"
#include "skate3/assets/create_skater.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>

using namespace skate3::assets;
namespace fs = std::filesystem;

namespace {
int failures = 0;
int reported = 0;
void fail(const std::string& what) {
    ++failures;
    if (++reported <= 40) std::printf("FAIL %s\n", what.c_str());
}
double ms_since(std::chrono::steady_clock::time_point t) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
}

void attrib_test(const fs::path& data, const fs::path& repo) {
    const auto t = std::chrono::steady_clock::now();
    cac::AttribDb db;
    if (!db.load_db_big(data / "big" / "db.big")) { fail("db.big: no cac_* / sponsor collection"); return; }
    std::map<std::string, int> per_class;
    for (const auto& c : db.all()) ++per_class[c.cls];
    std::printf("ATTRIB db.big: %zu collections in %.1f ms;", db.all().size(), ms_since(t));
    for (const auto& [cls, n] : per_class) std::printf(" %s %d", cls.c_str(), n);
    std::printf("\n");
    for (const auto cls : cac::AttribDb::classes())
        if (!per_class.contains(std::string(cls))) fail("db.big: no collection of class " + std::string(cls));
    // the readers' fixed lookups resolve
    if (!db.find("cac_fe_morph_settings", "default") || !db.find("cac_tattoo_category_order", "default") || !db.find("cac_hidden_unlocks", "default"))
        fail("db.big: a default collection the screen reads is missing");
    if (!db.by_key("cac_camera", 0xAD454A0ECD0E2EDFull) || !db.by_key("cac_body", 0xAD454A0ECD0E2EDFull)) fail("db.big: no cac_camera / cac_body standing");
    const auto txt = repo / "private" / "menu" / "cas" / "attrib.txt";
    if (repo.empty() || !fs::exists(txt)) { std::printf("ATTRIB %s not present: comparison skipped\n", txt.string().c_str()); return; }
    cac::AttribDb old;
    if (!old.load(txt)) { fail("attrib.txt unreadable"); return; }
    if (old.all().size() != db.all().size())
        fail("collection count: attrib.txt " + std::to_string(old.all().size()) + ", db.big " + std::to_string(db.all().size()));
    std::size_t fields = 0, names = 0;
    for (std::size_t i = 0; i < std::min(old.all().size(), db.all().size()); ++i) {
        const auto& a = old.all()[i];
        const auto& b = db.all()[i];
        const std::string at = a.cls + " " + a.name + " (" + a.key + ")";
        if (a.cls != b.cls || a.key != b.key) { fail("collection " + std::to_string(i) + ": " + at + " vs " + b.cls + " " + b.name + " (" + b.key + ")"); continue; }
        if (a.name != b.name) fail(at + ": name " + b.name);
        if (a.parent != b.parent) fail(at + ": parent " + a.parent + " vs " + b.parent);
        names += a.name.starts_with("Hash_") ? 0 : 1;
        for (const auto& [k, v] : a.fields) {
            const auto o = b.fields.find(k);
            if (o == b.fields.end()) fail(at + ": field " + k + " missing from db.big");
            else if (o->second != v) fail(at + ": field " + k + " = '" + v.substr(0, 120) + "' vs '" + o->second.substr(0, 120) + "'");
            else ++fields;
        }
        for (const auto& [k, v] : b.fields)
            if (!a.fields.contains(k)) fail(at + ": field " + k + " only in db.big ('" + v.substr(0, 80) + "')");
    }
    std::printf("ATTRIB db.big == attrib.txt: %zu collections (%zu named), %zu fields identical\n", db.all().size(), names, fields);
}

std::string vtext(const SkateVertex& v) {
    char buf[400];
    std::snprintf(buf, sizeof buf, "p %g %g %g n %g %g %g uv %g %g lm %g %g dec %g %g mat %u fr %d %d %d %d", v.position[0], v.position[1], v.position[2],
                  v.normal[0], v.normal[1], v.normal[2], v.uv[0], v.uv[1], v.lightmap_uv[0], v.lightmap_uv[1], v.decal_uv[0], v.decal_uv[1], v.material,
                  v.tangent_frame[0], v.tangent_frame[1], v.tangent_frame[2], v.tangent_frame[3]);
    return buf;
}

void set_test(const fs::path& data, const fs::path& repo) {
    const auto big = data / "big";
    if (!cas_set_available(big)) { fail("miscload.big holds no DIST_CreateSakter model / texture set"); return; }
    auto t = std::chrono::steady_clock::now();
    const auto originals = load_cas_set(big, {.retail_frames = true});
    std::printf("SET miscload.big (stored textures, RX2 frames): %zu materials, %zu textures, %zu vertices, %zu triangles, %zu unresolved in %.1f ms\n",
                originals.map.materials.size(), originals.map.textures.size(), originals.map.geometry.vertices.size(), originals.map.geometry.indices.size() / 3,
                originals.unresolved, ms_since(t));
    if (originals.unresolved) fail("set: " + std::to_string(originals.unresolved) + " texture slots unresolved");
    for (const auto& tx : originals.map.textures) if (!tx.original) fail("set: texture " + tx.name + " has no stored data");
    const auto skate = repo / "private" / "cas" / "CreateSkater.skate";
    if (repo.empty() || !fs::exists(skate)) { std::printf("SET %s not present: comparison skipped\n", skate.string().c_str()); return; }
    t = std::chrono::steady_clock::now();
    const auto set = load_cas_set(big, {.retail_frames = false, .rgba = true});
    const double runtime_ms = ms_since(t);
    t = std::chrono::steady_clock::now();
    SkateLoadOptions o;
    o.render_only_collision = true;
    const auto old = load_skate_map(skate, o);
    std::printf("SET packed CreateSkater.skate read in %.1f ms; miscload.big (RGBA, packer frames) in %.1f ms\n", ms_since(t), runtime_ms);
    const auto& a = old;
    const auto& b = set.map;
    if (a.name != b.name) fail("name " + a.name + " vs " + b.name);
    if (a.spawn != b.spawn || a.heading != b.heading) fail("spawn / heading");
    if (a.environment != b.environment) fail("environment block");
    if (a.materials.size() != b.materials.size()) fail("material count " + std::to_string(a.materials.size()) + " vs " + std::to_string(b.materials.size()));
    for (std::size_t m = 0; m < std::min(a.materials.size(), b.materials.size()); ++m) {
        const auto& x = a.materials[m];
        const auto& y = b.materials[m];
        const auto at = "material " + std::to_string(m) + " (" + (x.retail ? x.retail->shader : x.name) + ")";
        if (x.name != y.name) fail(at + ": name " + x.name + " vs " + y.name);
        if (x.flags != y.flags || x.friction != y.friction || x.restitution != y.restitution || x.colour != y.colour || x.roughness != y.roughness ||
            x.emissive != y.emissive || x.indirect_strength != y.indirect_strength || x.alpha_mode != y.alpha_mode || x.alpha_cutoff != y.alpha_cutoff ||
            x.audio != y.audio || x.physics != y.physics || x.pattern != y.pattern || x.depth_layer != y.depth_layer)
            fail(at + ": scalar fields");
        for (std::size_t k = 0; k < 5; ++k) {
            const auto name = [](const SkateMap& map, std::uint32_t id) { return id && id <= map.textures.size() ? map.textures[id - 1].name : std::string("-"); };
            if (name(a, x.textures[k]) != name(b, y.textures[k])) fail(at + ": texture slot " + std::to_string(k) + " " + name(a, x.textures[k]) + " vs " + name(b, y.textures[k]));
        }
        if (x.retail.has_value() != y.retail.has_value()) { fail(at + ": retail block presence"); continue; }
        if (!x.retail) continue;
        const auto& r = *x.retail;
        const auto& s = *y.retail;
        if (r.guid != s.guid || r.handle != s.handle || r.group != s.group || r.shader != s.shader || r.family != s.family || r.render_flags != s.render_flags)
            fail(at + ": retail header (guid / handle / group / shader / family / flags)");
        if (r.bindings.size() != s.bindings.size()) fail(at + ": binding count");
        for (std::size_t k = 0; k < std::min(r.bindings.size(), s.bindings.size()); ++k) {
            const auto& p = r.bindings[k];
            const auto& q = s.bindings[k];
            const auto name = [](const SkateMap& map, std::uint32_t id) { return id && id <= map.textures.size() ? map.textures[id - 1].name : std::string("-"); };
            if (p.role != q.role || p.uv_set != q.uv_set || p.clamp_u != q.clamp_u || p.clamp_v != q.clamp_v || name(a, p.texture) != name(b, q.texture))
                fail(at + ": binding " + p.role + " " + name(a, p.texture) + " vs " + q.role + " " + name(b, q.texture));
        }
        if (r.parameters.size() != s.parameters.size()) fail(at + ": parameter count " + std::to_string(r.parameters.size()) + " vs " + std::to_string(s.parameters.size()));
        for (std::size_t k = 0; k < std::min(r.parameters.size(), s.parameters.size()); ++k)
            if (r.parameters[k].name != s.parameters[k].name || r.parameters[k].values != s.parameters[k].values)
                fail(at + ": parameter " + r.parameters[k].name + " (" + (r.parameters[k].values.empty() ? "" : r.parameters[k].values[0]) + ") vs " + s.parameters[k].name +
                     " (" + (s.parameters[k].values.empty() ? "" : s.parameters[k].values[0]) + ")");
        if (r.provenance_json != s.provenance_json) std::printf("SET %s: provenance %s vs %s (not compared)\n", at.c_str(), r.provenance_json.c_str(), s.provenance_json.c_str());
    }
    if (a.textures.size() != b.textures.size()) fail("texture count " + std::to_string(a.textures.size()) + " vs " + std::to_string(b.textures.size()));
    std::map<std::string, const SkateTexture*> by_name;
    for (const auto& tx : b.textures) by_name[tx.name] = &tx;
    std::size_t texels = 0;
    for (const auto& tx : a.textures) {
        const auto it = by_name.find(tx.name);
        if (it == by_name.end()) { fail("texture " + tx.name + " not read from miscload.big"); continue; }
        const auto& u = *it->second;
        if (tx.width != u.width || tx.height != u.height || tx.colour_space != u.colour_space)
            fail("texture " + tx.name + ": " + std::to_string(tx.width) + "x" + std::to_string(tx.height) + " cs " + std::to_string(tx.colour_space) + " vs " +
                 std::to_string(u.width) + "x" + std::to_string(u.height) + " cs " + std::to_string(u.colour_space));
        else if (tx.rgba != u.rgba) {
            std::size_t differ = 0, worst = 0;
            for (std::size_t k = 0; k < std::min(tx.rgba.size(), u.rgba.size()); ++k)
                if (tx.rgba[k] != u.rgba[k]) { ++differ; worst = std::max<std::size_t>(worst, static_cast<std::size_t>(std::abs(int(tx.rgba[k]) - int(u.rgba[k])))); }
            fail("texture " + tx.name + ": " + std::to_string(differ) + " bytes differ (max " + std::to_string(worst) + "), sizes " + std::to_string(tx.rgba.size()) + " / " +
                 std::to_string(u.rgba.size()));
        } else texels += tx.rgba.size() / 4;
    }
    const auto& va = a.geometry.vertices;
    const auto& vb = b.geometry.vertices;
    if (va.size() != vb.size()) fail("vertex count " + std::to_string(va.size()) + " vs " + std::to_string(vb.size()));
    std::size_t exact = 0;
    std::array<std::size_t, 7> differ{};
    std::array<float, 7> worst{};
    const auto d = [](const float* x, const float* y, int n) { float w = 0; for (int k = 0; k < n; ++k) w = std::max(w, std::abs(x[k] - y[k])); return w; };
    for (std::size_t i = 0; i < std::min(va.size(), vb.size()); ++i) {
        const auto& x = va[i];
        const auto& y = vb[i];
        if (std::memcmp(&x, &y, sizeof x) == 0) { ++exact; continue; }
        const float w[7] = {d(x.position, y.position, 3), d(x.normal, y.normal, 3), d(x.uv, y.uv, 2), d(x.lightmap_uv, y.lightmap_uv, 2), d(x.decal_uv, y.decal_uv, 2),
                            x.material == y.material ? 0.f : 1.f, std::memcmp(x.tangent_frame, y.tangent_frame, 4) ? 1.f : 0.f};
        for (std::size_t k = 0; k < 7; ++k) if (w[k] > 0) { ++differ[k]; worst[k] = std::max(worst[k], w[k]); }
        if (differ[0] + differ[1] + differ[2] + differ[3] + differ[4] + differ[5] + differ[6] <= 3)
            std::printf("SET vertex %zu: %s\n                vs %s\n", i, vtext(x).c_str(), vtext(y).c_str());
    }
    static constexpr const char* kField[7] = {"position", "normal", "uv", "lightmap uv", "decal uv", "material", "frame"};
    for (std::size_t k = 0; k < 7; ++k)
        if (differ[k]) fail("vertices: " + std::to_string(differ[k]) + " differ in " + kField[k] + " (max " + std::to_string(worst[k]) + ")");
    if (a.geometry.indices != b.geometry.indices) fail("indices differ");
    if (a.geometry.collision.size() != b.geometry.collision.size()) fail("collision triangle count");
    std::printf("SET miscload.big == CreateSkater.skate: %zu of %zu vertices bit-identical, %zu indices, %zu texels in %zu textures\n", exact, va.size(),
                b.geometry.indices.size(), texels, b.textures.size());
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: skate3_cas_retail_tests <game data folder> [repo root]\n");
        return 2;
    }
    const fs::path data = argv[1], repo = argc > 2 ? fs::path(argv[2]) : fs::path();
    if (!fs::exists(data / "big" / "db.big") || !fs::exists(data / "big" / "miscload.big")) {
        std::printf("SKIP cas_retail_tests: no big/db.big + big/miscload.big under %s\n", data.string().c_str());
        return 0;
    }
    try {
        attrib_test(data, repo);
        set_test(data, repo);
    } catch (const std::exception& e) {
        fail(std::string("exception: ") + e.what());
    }
    if (failures) { std::printf("cas_retail_tests: %d failures\n", failures); return 1; }
    std::printf("cas_retail_tests: PASS\n");
    return 0;
}
