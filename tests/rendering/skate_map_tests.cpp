// SKATE package reader tests: a synthetic SKATE14 package built in memory, its
// failure modes, and (if present locally) the installed University package.
#include "skate3/assets/skate_map.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace skate3::assets;

namespace {
unsigned checks = 0;
void require(bool condition, const char* label) { ++checks; if (!condition) throw std::runtime_error(label); }
template <class F> void rejects(F action, const char* label) {
    bool rejected = false;
    try { action(); } catch (const std::exception&) { rejected = true; }
    require(rejected, label);
}

struct Writer {
    std::vector<std::uint8_t> b;
    void u(std::uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>(v >> (8 * i))); }
    void f(float v) { u(std::bit_cast<std::uint32_t>(v)); }
    void s(const std::string& v) { u(static_cast<std::uint32_t>(v.size())); b.insert(b.end(), v.begin(), v.end()); }
    void raw(const std::vector<std::uint8_t>& v) { b.insert(b.end(), v.begin(), v.end()); }
    void stored(std::uint32_t method, const std::vector<std::uint8_t>& v) { u(method); u(static_cast<std::uint32_t>(v.size())); raw(v); }
};

// zlib.compress(bytes([10, 20, 30, 255])) from Python's zlib.
const std::vector<std::uint8_t> zlib_texel{0x78, 0x9c, 0xe3, 0x12, 0x91, 0xfb, 0x0f, 0x00, 0x01, 0xa3, 0x01, 0x3c};

struct Options {
    char version_digit = '4';
    std::uint32_t vertex_material = 1;
    bool trailing = false, zlib_texture = true, rwcm = true, retail = false;
    std::uint32_t retail_texture = 1;
};

std::vector<std::uint8_t> make_package(const Options& o = {}) {
    Writer w;
    const char magic[8] = {'S', 'K', 'A', 'T', 'E', '1', o.version_digit, 0};
    w.b.insert(w.b.end(), magic, magic + 8);
    w.u(0x12345678u);
    w.s("Synthetic");
    w.f(1.f), w.f(2.f), w.f(3.f), w.f(0.5f);
    for (int i = 0; i < 45; ++i) w.f(static_cast<float>(i));
    for (std::uint32_t c : {1u, 1u, 3u, 3u, 0u, 0u, 0u, 0u, 0u}) w.u(c); // materials, textures, verts, indices, ...
    // Material (v14 layout).
    w.s("mat"); w.u(1); w.f(0.8f); w.f(0.f); w.f(0.8f), w.f(0.8f), w.f(0.8f); w.f(0.68f); w.f(0.f);
    w.u(1); w.u(0); w.f(0.25f); w.u(0); w.u(0); w.u(0);
    w.u(1); w.f(0.5f); w.u(3); w.u(1); w.u(0); w.u(0); // alpha mode 1, cutoff, audio, physics, pattern, layer
    w.u(o.retail ? 1 : 0);
    if (o.retail) { // map_writer.py retail block layout
        w.u(0x89abcdefu), w.u(0x01234567u); // guid lo, hi
        w.u(77); w.u(0xffffffffu);          // handle, group -1
        w.s("environment.decal");
        w.u(3); w.u(0x10);                  // family, render flags (inferred by the writer)
        w.u(2);
        w.s("decal"); w.u(o.retail_texture); w.u(2); w.u(1); w.u(1);
        w.s("diffuse"); w.u(1); w.u(0); w.u(0); w.u(0);
        w.u(2);
        w.s("macroOverlayUVScale"); w.u(1); w.s("0.3");
        w.s("embeddedDecal"); w.u(0);
        w.s("{\"asset_id\": \"0x1\"}");
    }
    // Texture: 1x1.
    w.s("tex"); w.u(1); w.u(1); w.u(1);
    if (o.zlib_texture) w.stored(1, zlib_texel); else w.stored(0, {10, 20, 30, 255});
    // Geometry: 3 vertices (56 bytes each), 3 indices, no triangle collision.
    Writer v;
    for (int i = 0; i < 3; ++i) {
        v.f(static_cast<float>(i)), v.f(-0.f), v.f(static_cast<float>(10 * i)); // position (keeps -0.0)
        v.f(0.f), v.f(1.f), v.f(0.f);                                          // normal
        v.f(0.25f * static_cast<float>(i)), v.f(0.75f);                         // uv
        v.f(-0.5f), v.f(0.5f);                                                  // lightmap uv (sign kept)
        v.u(o.vertex_material);
        v.f(0.f), v.f(0.f);
        v.b.insert(v.b.end(), {1, 2, 3, 4});
    }
    w.stored(0, v.b);
    Writer idx;
    for (std::uint32_t i : {0u, 1u, 2u}) idx.u(i);
    w.stored(0, idx.b);
    w.stored(0, {});
    // Extensions (v12+): one RWCM archive placeholder.
    w.u(o.rwcm ? 1 : 0);
    if (o.rwcm) { w.b.insert(w.b.end(), {'R', 'W', 'C', 'M'}); w.u(1); w.u(3); w.stored(0, {1, 2, 3}); }
    if (o.trailing) w.b.push_back(0);
    return w.b;
}

void synthetic() {
    const SkateMap m = parse_skate_map(make_package());
    require(m.version == 14 && m.name == "Synthetic", "Version and name");
    require(m.spawn[0] == 1.f && m.spawn[2] == 3.f && m.heading == 0.5f, "Spawn and heading");
    require(m.environment.size() == 45 && m.environment[44] == 44.f, "45 environment floats for v6+");
    require(m.materials.size() == 1 && m.materials[0].alpha_mode == 1 && m.materials[0].textures[0] == 1, "Material fields");
    require(m.materials[0].depth_layer && *m.materials[0].depth_layer == 0, "v13+ depth layer");
    require(m.textures.size() == 1 && m.textures[0].rgba == std::vector<std::uint8_t>({10, 20, 30, 255}), "zlib texture decoded");
    require(parse_skate_map(make_package({.zlib_texture = false})).textures[0].rgba[3] == 255, "Raw texture decoded");
    require(m.geometry.vertices.size() == 3 && m.geometry.indices.size() == 3, "Geometry counts");
    const SkateVertex& v = m.geometry.vertices[2];
    require(v.position[0] == 2.f && std::bit_cast<std::uint32_t>(v.position[1]) == 0x80000000u && v.position[2] == 20.f,
            "Positions bit-exact (incl. -0.0)");
    require(v.uv[0] == 0.5f && v.uv[1] == 0.75f && v.lightmap_uv[0] == -0.5f, "UVs as stored, lightmap sign kept");
    require(v.material == 1 && v.tangent_frame[3] == 4, "Material id and tangent bytes");
    require(m.extensions.size() == 1 && std::string(m.extensions[0].tag.data(), 4) == "RWCM", "RWCM extension kept");

    require(!m.materials[0].retail && m.materials[0].retail_definition.empty(), "No retail block when flag is 0");
    const SkateMap r = parse_skate_map(make_package({.retail = true}));
    require(r.materials[0].retail.has_value(), "Retail block decoded");
    const RetailMaterial& rm = *r.materials[0].retail;
    require(rm.guid == 0x0123456789abcdefull && rm.handle == 77 && rm.group == -1, "Retail GUID/handle/group");
    require(rm.shader == "environment.decal" && rm.family == 3 && rm.render_flags == 0x10, "Retail shader and inferred fields");
    require(rm.bindings.size() == 2 && rm.binding("decal") && rm.binding("decal")->uv_set == 2 &&
            rm.binding("decal")->clamp_u && rm.binding("diffuse")->texture == 1 && !rm.binding("normal"), "Retail role bindings");
    require(rm.parameter("macroOverlayUVScale") && rm.parameter("macroOverlayUVScale")->values.at(0) == "0.3" &&
            rm.parameter("embeddedDecal")->values.empty() && !rm.parameter("missing"), "Retail raw parameters");
    require(rm.provenance_json == "{\"asset_id\": \"0x1\"}", "Retail provenance JSON");
    require(!r.materials[0].retail_definition.empty(), "Raw retail bytes kept");
    rejects([] { parse_skate_map(make_package({.retail = true, .retail_texture = 5})); }, "Retail binding to missing texture rejected");

    SkateLoadOptions headers_only;
    headers_only.decode_textures = false;
    require(parse_skate_map(make_package(), headers_only).textures[0].rgba.empty(), "Texture decode can be skipped");

    rejects([] { parse_skate_map(make_package({.trailing = true})); }, "Trailing bytes rejected");
    rejects([] { parse_skate_map(make_package({.vertex_material = 2})); }, "Invalid material reference rejected");
    rejects([] { parse_skate_map(make_package({.version_digit = '5'})); }, "SKATE15 rejected explicitly");
    rejects([] { parse_skate_map(make_package({.rwcm = false})); }, "Package without collision rejected");
    const auto good = make_package();
    for (std::size_t cut : {std::size_t{4}, std::size_t{40}, good.size() / 2, good.size() - 1})
        rejects([&] { parse_skate_map(std::span(good).first(cut)); }, "Truncated package rejected");
    auto bad = good;
    bad[0] = 'X';
    rejects([&] { parse_skate_map(bad); }, "Bad magic rejected");
    auto bad_zlib = make_package();
    // Corrupt the Adler-32 of the compressed texel (last byte of the 12-byte stream).
    const auto at = std::search(bad_zlib.begin(), bad_zlib.end(), zlib_texel.begin(), zlib_texel.end());
    require(at != bad_zlib.end(), "Locate zlib texel");
    *(at + 11) ^= 0xff;
    rejects([&] { parse_skate_map(bad_zlib); }, "Corrupt zlib texture rejected");
}

// merge_skate_object: the yaw overload and the rotation-rows overload agree bit for bit on a yaw, and the TU3 park-piece
// quaternion (sub_82868318) rolls a piece: q = (0.5, 0.5, 0.5, 0.5) maps local +X to world +Y.
void merge_objects() {
    SkateMap object;
    object.materials.resize(1);
    SkateVertex v{};
    v.position[0] = 1.f; v.position[1] = 2.f; v.position[2] = 3.f;
    v.normal[0] = 1.f;
    v.material = 1;
    object.geometry.vertices = {v, v, v};
    object.geometry.indices = {0, 1, 2};
    SkateCollision c{};
    c.points = {{{1.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, {0.f, 0.f, 1.f}}};
    c.material = 1;
    object.geometry.collision = {c};
    SkateRail rail;
    rail.name = "r";
    rail.native.assign(28 + 120, 0);
    const auto put = [&](std::size_t word, std::array<float, 3> value) { std::memcpy(rail.native.data() + 28 + word * 4, value.data(), 12); };
    put(0, {1.f, 0.f, 0.f});      // A (direction)
    put(12, {1.f, 2.f, 3.f});     // D (point)
    put(20, {-1.f, -0.5f, -2.f}); // bounds min
    put(24, {1.f, 0.5f, 2.f});    // bounds max
    object.rails = {rail};

    const float yaw = 0.7f, cy = std::cos(yaw), sy = std::sin(yaw);
    SkateMap by_yaw, by_rows;
    const auto wy = merge_skate_object(by_yaw, object, {10.f, 20.f, 30.f}, yaw, "a");
    const auto wr = merge_skate_object(by_rows, object, {10.f, 20.f, 30.f}, {{{cy, 0.f, -sy}, {0.f, 1.f, 0.f}, {sy, 0.f, cy}}}, "a");
    require(wy.size() == 1 && wr.size() == 1 && wy[0].points == wr[0].points, "Merge: yaw and rows overloads place collision alike");
    require(std::memcmp(by_yaw.geometry.vertices.data(), by_rows.geometry.vertices.data(), 3 * sizeof(SkateVertex)) == 0, "Merge: vertices alike");
    require(by_yaw.rails.size() == 1 && by_yaw.rails[0].native == by_rows.rails[0].native, "Merge: rails alike");
    float lo_y = 0.f, hi_y = 0.f;
    std::memcpy(&lo_y, by_yaw.rails[0].native.data() + 28 + 21 * 4, 4);
    std::memcpy(&hi_y, by_yaw.rails[0].native.data() + 28 + 25 * 4, 4);
    require(lo_y == 19.5f && hi_y == 20.5f, "Merge: yaw keeps the rail's y bounds, moved by position y");

    const auto rows = park_piece_rotation({0.5f, 0.5f, 0.5f, 0.5f});
    require(rows[0] == std::array<float, 3>{0.f, 1.f, 0.f} && rows[1] == std::array<float, 3>{0.f, 0.f, 1.f} &&
            rows[2] == std::array<float, 3>{1.f, 0.f, 0.f}, "Park quaternion rows (TU3 sub_82868318)");
    const auto pure = park_piece_rotation({0.f, std::sin(yaw / 2.f), 0.f, std::cos(yaw / 2.f)});
    require(std::fabs(pure[0][0] - cy) < 1e-6f && std::fabs(pure[0][2] + sy) < 1e-6f && std::fabs(pure[2][0] - sy) < 1e-6f,
            "Park quaternion about +Y is the yaw merge_skate_object applies");
    SkateMap rolled;
    merge_skate_object(rolled, object, {0.f, 0.f, 0.f}, rows, "b");
    const auto& p = rolled.geometry.vertices[0].position;
    require(p[0] == 3.f && p[1] == 1.f && p[2] == 2.f, "Rolled vertex: x row0 + y row1 + z row2");
    require(rolled.geometry.vertices[0].normal[1] == 1.f, "Rolled normal");
    float lo[3], hi[3];
    std::memcpy(lo, rolled.rails[0].native.data() + 28 + 20 * 4, 12);
    std::memcpy(hi, rolled.rails[0].native.data() + 28 + 24 * 4, 12);
    require(lo[0] == -2.f && hi[0] == 2.f && lo[1] == -1.f && hi[1] == 1.f && lo[2] == -0.5f && hi[2] == 0.5f, "Rolled rail bounds");

    // Zero-area stand-in collision (a repeated point; collinear points an exact 90-degree roll keeps collinear) is left out.
    SkateMap flat = object;
    SkateCollision repeated = c, collinear = c;
    repeated.points[2] = repeated.points[0];
    collinear.points = {{{0.f, 0.f, 0.f}, {1.f, 0.f, 0.f}, {2.f, 0.f, 0.f}}};
    flat.geometry.collision = {repeated, c, collinear};
    SkateMap kept;
    const auto placed = merge_skate_object(kept, flat, {5.f, 0.f, 0.f}, rows, "c");
    require(placed.size() == 1 && kept.geometry.collision.size() == 1 && kept.geometry.vertices.size() == 3, "Zero-area collision dropped, drawing kept");

    // The paint tint goes onto this instance's material copies only (i_tint_colour per placed piece); no tint leaves none.
    SkateMap tinted;
    merge_skate_object(tinted, object, {0.f, 0.f, 0.f}, rows, "t0", std::array<float, 3>{0.215686202f, 0.247058794f, 0.145098001f});
    merge_skate_object(tinted, object, {0.f, 0.f, 0.f}, 0.f, "t1", std::array<float, 3>{1.f, 0.945098042f, 0.647058845f});
    merge_skate_object(tinted, object, {0.f, 0.f, 0.f}, 0.f, "t2");
    require(tinted.materials.size() == 3 && tinted.materials[0].park_tint == std::array<float, 3>{0.215686202f, 0.247058794f, 0.145098001f} &&
            tinted.materials[1].park_tint == std::array<float, 3>{1.f, 0.945098042f, 0.647058845f} && !tinted.materials[2].park_tint,
            "Merge: per-instance paint tint");
    require(tinted.geometry.vertices[3].material == 2 && tinted.geometry.vertices[6].material == 3, "Merge: each instance draws its own material copy");
    require(!rolled.materials[0].park_tint, "Merge: no tint by default");
}

void university() {
    const std::filesystem::path path = SKATE3_PRIVATE_UNIVERSITY_SKATE;
    if (!std::filesystem::exists(path)) {
        std::cout << "SKIP University .skate checks (" << path.string() << " not present)\n";
        return;
    }
    const SkateMap m = load_skate_map(path);
    require(m.version == 14 && m.name == "University", "University v14");
    require(m.materials.size() == 8546 && m.textures.size() == 2046, "University material/texture counts");
    require(m.geometry.vertices.size() == 2075425 && m.geometry.indices.size() == 4936851, "University geometry counts");
    std::size_t retail = 0, decal_bindings = 0;
    std::vector<std::string> shaders;
    for (const auto& mat : m.materials) {
        if (!mat.retail) continue;
        ++retail;
        if (mat.retail->binding("decal")) ++decal_bindings;
        if (std::find(shaders.begin(), shaders.end(), mat.retail->shader) == shaders.end()) shaders.push_back(mat.retail->shader);
    }
    require(retail == 8546 && shaders.size() == 22, "University: every material has a retail block, 22 Attribulator shaders");
    require(decal_bindings == 1650, "University: 1650 materials bind a decal texture");
    for (const auto& t : m.textures) require(t.rgba.size() == std::size_t{t.width} * t.height * 4, "University texels decoded");
}
} // namespace

unsigned run_skate_map_tests() {
    synthetic();
    merge_objects();
    university();
    return checks;
}
