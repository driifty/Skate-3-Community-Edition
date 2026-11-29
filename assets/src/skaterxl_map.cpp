// SPDX-License-Identifier: GPL-3.0-only
// HOST (Community Edition): Skater XL maps read in place as custom maps (skaterxl_map.hpp, research/SKATERXL_MAPS.md).
#include "skate3/assets/skaterxl_map.hpp"
#include "skate3/assets/unity_bundle.hpp"
#include "skate3/assets/xenos_texture.hpp"
#include <algorithm>
#include <cctype>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <stdexcept>
#include <thread>
#include <atomic>
#include <mutex>
#include <unordered_map>

namespace skate3::assets::skaterxl {

namespace {

using unity::ObjectInfo;
using unity::SerializedFile;
using unity::Value;

[[noreturn]] void fail(const std::string& what) { throw std::runtime_error("Skater XL map: " + what); }

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    return s;
}

// Unity class ids (INFERRED: the ids Unity's documentation lists, checked against the type trees' root names)
enum : std::int32_t {
    kGameObject = 1, kTransform = 4, kMaterial = 21, kMeshRenderer = 23, kTexture2D = 28, kMeshFilter = 33, kMesh = 43,
    kMeshCollider = 64, kBoxCollider = 65, kLight = 108, kMonoBehaviour = 114, kMonoScript = 115, kSphereCollider = 135,
    kCapsuleCollider = 136, kLODGroup = 205, kRectTransform = 224,
    kTerrainCollider = 154, kTerrainData = 156, kTerrain = 218,
};
// Skater XL's own layers and tags (its globalgamemanagers TagManager; map projects are made from its mod tools' project, which
// carries the same lists). Layers whose colliders are triggers or editor helpers are not solid.
constexpr std::int64_t kLayerGrindTriggers = 13, kLayerNoCollision = 21, kLayerCopingDetection = 23, kLayerMapEditor = 25;
constexpr std::int64_t kLayerGrindable = 12, kLayerCoping = 16; // the grind layers (SkaterXL.Core LayerUtility.GrindableMask)
constexpr std::int64_t kTagFirst = 20000; // the first user tag
constexpr const char* kTags[] = {"Concrete", "Wood", "Metal", "SpawnPoint", "AutoRevert", "AutoPumpAndRevert", "Grind_Concrete",
                                 "Grind_Metal", "Surface_Concrete", "Surface_Wood", "Surface_Brick", "Surface_Tarmac",
                                 "AutoRevert_Concrete", "AutoPumpAndRevert_Concrete", "Surface_Grass", "Decal", "Movable", "GrindableSpline"};
std::string tag_name(std::int64_t tag) {
    const auto i = tag - kTagFirst;
    return i >= 0 && i < static_cast<std::int64_t>(std::size(kTags)) ? kTags[i] : std::string{};
}
// The custom-map surface (custom_map::surfaces) a tag or a name stands for; empty when it says nothing.
std::string surface_of(std::string_view text_in) {
    const std::string text = lower(std::string(text_in));
    if (text.find("wood") != std::string::npos) return "wood";
    if (text.find("metal") != std::string::npos || text.find("steel") != std::string::npos) return "metal";
    if (text.find("brick") != std::string::npos) return "brick";
    if (text.find("tarmac") != std::string::npos || text.find("asphalt") != std::string::npos) return "asphalt";
    if (text.find("grass") != std::string::npos) return "grass";
    if (text.find("concrete") != std::string::npos) return "concrete";
    return {};
}

// ---------------------------------------------------------------------------------------------------------------- maths
using V3 = std::array<double, 3>;
struct Affine { // rows of a 3 x 4 matrix (column vectors: p' = M p)
    std::array<std::array<double, 4>, 3> m{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
    V3 point(const V3& p) const {
        return {m[0][0] * p[0] + m[0][1] * p[1] + m[0][2] * p[2] + m[0][3], m[1][0] * p[0] + m[1][1] * p[1] + m[1][2] * p[2] + m[1][3],
                m[2][0] * p[0] + m[2][1] * p[1] + m[2][2] * p[2] + m[2][3]};
    }
    V3 vector(const V3& v) const {
        return {m[0][0] * v[0] + m[0][1] * v[1] + m[0][2] * v[2], m[1][0] * v[0] + m[1][1] * v[1] + m[1][2] * v[2],
                m[2][0] * v[0] + m[2][1] * v[1] + m[2][2] * v[2]};
    }
    double det() const {
        return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
               m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    }
    // the cofactor matrix's rows times the determinant's sign: transforms normals (inverse transpose up to scale)
    std::array<V3, 3> normal_rows() const {
        const auto& a = m;
        std::array<V3, 3> c{};
        c[0] = {a[1][1] * a[2][2] - a[1][2] * a[2][1], a[1][2] * a[2][0] - a[1][0] * a[2][2], a[1][0] * a[2][1] - a[1][1] * a[2][0]};
        c[1] = {a[0][2] * a[2][1] - a[0][1] * a[2][2], a[0][0] * a[2][2] - a[0][2] * a[2][0], a[0][1] * a[2][0] - a[0][0] * a[2][1]};
        c[2] = {a[0][1] * a[1][2] - a[0][2] * a[1][1], a[0][2] * a[1][0] - a[0][0] * a[1][2], a[0][0] * a[1][1] - a[0][1] * a[1][0]};
        if (det() < 0) for (auto& r : c) for (auto& v : r) v = -v;
        return c;
    }
};
Affine multiply(const Affine& a, const Affine& b) {
    Affine r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 4; ++j) {
            double v = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j];
            if (j == 3) v += a.m[i][3];
            r.m[i][j] = v;
        }
    return r;
}
V3 vec3(const Value& v, V3 fallback = {0, 0, 0}) {
    if (!v.present()) return fallback;
    return {v["x"].as_float(fallback[0]), v["y"].as_float(fallback[1]), v["z"].as_float(fallback[2])};
}
Affine trs(const Value& t) {
    const V3 p = vec3(t["m_LocalPosition"]), s = vec3(t["m_LocalScale"], {1, 1, 1});
    const auto& q = t["m_LocalRotation"];
    double x = q["x"].as_float(), y = q["y"].as_float(), z = q["z"].as_float(), w = q["w"].as_float(1.0);
    const double n = std::sqrt(x * x + y * y + z * z + w * w);
    if (n > 1e-12) { x /= n; y /= n; z /= n; w /= n; }
    const double r[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                            {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                            {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
    Affine a;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) a.m[i][j] = r[i][j] * s[j];
        a.m[i][3] = p[i];
    }
    return a;
}
// Unity (left handed) to the game (right handed): z negated.
std::array<float, 3> game(const V3& u) { return {static_cast<float>(u[0]), static_cast<float>(u[1]), static_cast<float>(-u[2])}; }
V3 normalized(V3 v) {
    const double n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (n > 1e-12) for (auto& c : v) c /= n;
    return v;
}
V3 sub(const V3& a, const V3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V3 cross(const V3& a, const V3& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
double dot(const V3& a, const V3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

float half_to_float(std::uint16_t h) {
    const std::uint32_t sign = (h >> 15) & 1u, exp = (h >> 10) & 31u, mant = h & 1023u;
    float v;
    if (exp == 0) v = std::ldexp(static_cast<float>(mant), -24);
    else if (exp == 31) v = mant ? NAN : INFINITY;
    else v = std::ldexp(static_cast<float>(mant | 1024u), static_cast<int>(exp) - 25);
    return sign ? -v : v;
}

// ---------------------------------------------------------------------------------------------------------------- meshes
struct DecodedMesh {
    std::vector<V3> position, normal;
    std::vector<std::array<float, 2>> uv0, uv1;
    std::vector<std::vector<std::uint32_t>> submeshes; // triangle lists, base vertex applied
};

std::uint32_t vertex_format_size(unsigned format) { // Unity 2019 VertexFormat
    static constexpr std::uint32_t sizes[] = {4, 2, 1, 1, 2, 2, 1, 1, 2, 2, 4, 4};
    return format < std::size(sizes) ? sizes[format] : 0u;
}
float vertex_component(unsigned format, const std::uint8_t* p) {
    switch (format) {
    case 0: { float f; std::memcpy(&f, p, 4); return f; }
    case 1: { std::uint16_t h; std::memcpy(&h, p, 2); return half_to_float(h); }
    case 2: return p[0] / 255.f;
    case 3: return std::max(static_cast<std::int8_t>(p[0]) / 127.f, -1.f);
    case 4: { std::uint16_t v; std::memcpy(&v, p, 2); return v / 65535.f; }
    case 5: { std::int16_t v; std::memcpy(&v, p, 2); return std::max(v / 32767.f, -1.f); }
    case 6: return p[0];
    case 7: return static_cast<std::int8_t>(p[0]);
    case 8: { std::uint16_t v; std::memcpy(&v, p, 2); return v; }
    case 9: { std::int16_t v; std::memcpy(&v, p, 2); return v; }
    case 10: { std::uint32_t v; std::memcpy(&v, p, 4); return static_cast<float>(v); }
    case 11: { std::int32_t v; std::memcpy(&v, p, 4); return static_cast<float>(v); }
    default: return 0.f;
    }
}

DecodedMesh decode_mesh(const Value& mesh) {
    DecodedMesh out;
    const auto& vd = mesh["m_VertexData"];
    const std::size_t count = static_cast<std::size_t>(vd["m_VertexCount"].as_int());
    const auto& data = vd["m_DataSize"].bytes;
    if (mesh["m_MeshCompression"].as_int() != 0) fail("compressed meshes are not supported");
    if (count && data.empty()) fail("a mesh keeps its vertices outside the bundle's scene (streamed): not supported");
    struct Channel { unsigned stream, offset, format, dimension; };
    std::vector<Channel> channels;
    for (const auto& c : vd["m_Channels"].items)
        channels.push_back({static_cast<unsigned>(c["stream"].as_int()), static_cast<unsigned>(c["offset"].as_int()),
                            static_cast<unsigned>(c["format"].as_int()), static_cast<unsigned>(c["dimension"].as_int()) & 0xFu});
    unsigned streams = 0;
    for (const auto& c : channels) if (c.dimension) streams = std::max(streams, c.stream + 1);
    std::vector<std::size_t> stream_offset(streams), stride(streams);
    std::size_t at = 0;
    for (unsigned s = 0; s < streams; ++s) {
        for (const auto& c : channels) if (c.stream == s && c.dimension) stride[s] += c.dimension * vertex_format_size(c.format);
        stream_offset[s] = at;
        at += count * stride[s];
        at = (at + 15) & ~std::size_t{15};
    }
    const auto read = [&](std::size_t channel, std::size_t v, std::size_t comp) -> float {
        const auto& c = channels[channel];
        const std::size_t off = stream_offset[c.stream] + v * stride[c.stream] + c.offset + comp * vertex_format_size(c.format);
        if (off + vertex_format_size(c.format) > data.size()) return 0.f;
        return vertex_component(c.format, data.data() + off);
    };
    const auto has = [&](std::size_t channel) { return channel < channels.size() && channels[channel].dimension > 0; };
    if (!has(0)) return out;
    out.position.resize(count);
    for (std::size_t v = 0; v < count; ++v) out.position[v] = {read(0, v, 0), read(0, v, 1), read(0, v, 2)};
    if (has(1)) {
        out.normal.resize(count);
        for (std::size_t v = 0; v < count; ++v) out.normal[v] = {read(1, v, 0), read(1, v, 1), read(1, v, 2)};
    }
    if (has(4)) {
        out.uv0.resize(count);
        for (std::size_t v = 0; v < count; ++v) out.uv0[v] = {read(4, v, 0), read(4, v, 1)};
    }
    if (has(5)) {
        out.uv1.resize(count);
        for (std::size_t v = 0; v < count; ++v) out.uv1[v] = {read(5, v, 0), read(5, v, 1)};
    }
    const bool wide = mesh["m_IndexFormat"].as_int() == 1;
    const auto& ib = mesh["m_IndexBuffer"].bytes;
    for (const auto& sm : mesh["m_SubMeshes"].items) {
        std::vector<std::uint32_t> tris;
        if (sm["topology"].as_int() == 0) {
            const std::size_t first = static_cast<std::size_t>(sm["firstByte"].as_int());
            const std::size_t n = static_cast<std::size_t>(sm["indexCount"].as_int());
            const std::uint32_t base = static_cast<std::uint32_t>(sm["baseVertex"].as_int());
            const std::size_t isize = wide ? 4 : 2;
            if (first + n * isize <= ib.size()) {
                tris.resize(n - n % 3);
                for (std::size_t i = 0; i < tris.size(); ++i) {
                    std::uint32_t v = 0;
                    std::memcpy(&v, ib.data() + first + i * isize, isize);
                    tris[i] = v + base;
                }
                // indices outside the vertex data: the triangle is dropped
                std::size_t w = 0;
                for (std::size_t t = 0; t + 2 < tris.size(); t += 3)
                    if (tris[t] < count && tris[t + 1] < count && tris[t + 2] < count) {
                        tris[w++] = tris[t]; tris[w++] = tris[t + 1]; tris[w++] = tris[t + 2];
                    }
                tris.resize(w);
            }
        }
        out.submeshes.push_back(std::move(tris));
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------- textures
// One BC4 block of 16 values (rows of four): the block's highest and lowest, 8 steps between, each value its nearest step.
void encode_bc4_block(const std::uint8_t v[16], std::uint8_t out[8]) {
    const std::uint8_t hi = *std::max_element(v, v + 16), lo = *std::min_element(v, v + 16);
    out[0] = hi;
    out[1] = lo;
    std::uint64_t indices = 0;
    if (hi > lo)
        for (int t = 0; t < 16; ++t) { // palette: 0 hi, 1 lo, 2..7 (7 - k) / 7 hi + (k - 1) / 7 lo
            int best = 0, best_d = 1 << 30;
            for (int c = 0; c < 8; ++c) {
                const int p = c == 0 ? hi : c == 1 ? lo : ((8 - c) * hi + (c - 1) * lo) / 7;
                const int d = std::abs(p - v[t]);
                if (d < best_d) { best_d = d; best = c; }
            }
            indices |= std::uint64_t(best) << (3 * t);
        }
    for (int b = 0; b < 6; ++b) out[2 + b] = static_cast<std::uint8_t>(indices >> (8 * b));
}

struct TextureFormat { GpuTextureFormat gpu; std::uint32_t block_dim, block_bytes; };
std::optional<TextureFormat> bc_format(std::int64_t unity_format) {
    switch (unity_format) {
    case 10: return TextureFormat{GpuTextureFormat::bc1, 4, 8};   // DXT1
    case 12: return TextureFormat{GpuTextureFormat::bc3, 4, 16};  // DXT5
    case 24: return TextureFormat{GpuTextureFormat::bc6h, 4, 16}; // BC6H
    case 25: return TextureFormat{GpuTextureFormat::bc7, 4, 16};  // BC7
    case 26: return TextureFormat{GpuTextureFormat::bc4, 4, 8};   // BC4
    case 27: return TextureFormat{GpuTextureFormat::bc5, 4, 16};  // BC5
    default: return std::nullopt;
    }
}

// ---------------------------------------------------------------------------------------------------------------- grind lines
// HOST (2026-11-29; user: "alot [of splines] are placed too low and so sliding doesnt actually work", "some splines dont have
// collision underneath"). Skater XL grinds its spline wherever the map put it; the game's grind (TU3, tools/deck_viewer
// grind_core prepare_surface / resolve_surface) reads the rail's cross-section from the collision round the line: probes 9 cm
// either side reaching 4 cm up and down, one 9 cm above it across the line (a hit there = blocked), and the board rides the line.
// So a line inside its collider (under the top face; Hawaiian Vacation's map-tool boxes sit 4 cm over theirs), one floating a few
// cm over it, or one with nothing under it (a bar drawn with no collider; a collider left at the object's origin) does not slide.
// Each line point is moved onto the up-facing solid face within kReach of it across (ledge lines run along a top face's border):
// up to kRaise when it is under one, else down to kLower when it floats over one; a line with nothing solid within kBare gets a
// thin bar of collision hanging from it (the top face through the line, kBar square), as the Skater XL map tools hang box
// colliders from their GrindSpline lines (SkaterXL.Map GrindSpline.GetBoxColliderFor). All in the game's (right-handed) space.
struct RailFit { std::size_t raised = 0, lowered = 0, barred = 0; double median_raise = 0.0, barred_length = 0.0; };
RailFit fit_rails_to_collision(custom_map::File& file, const std::vector<std::string>& rail_surface,
                               const std::function<std::uint32_t(const std::string&)>& surface_index, std::uint32_t& object_id,
                               const std::function<void(const std::string&)>& log) { // log: each moved / barred line (empty: none)
    constexpr double kReach = 0.06, kRaise = 0.30, kLower = 0.10, kOnTop = 0.01, kBare = 0.05, kBar = 0.05, kStep = 0.25, kCell = 1.0;
    constexpr int kBarPiece = 2; // kStep pieces a bar box spans at most (0.5 m)
    using P = std::array<double, 3>;
    const auto sub3 = [](const P& a, const P& b) { return P{a[0] - b[0], a[1] - b[1], a[2] - b[2]}; };
    const auto dot3 = [](const P& a, const P& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const auto cross3 = [](const P& a, const P& b) { return P{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; };
    const auto to_p = [](const std::array<float, 3>& v) { return P{v[0], v[1], v[2]}; };
    RailFit fit;
    if (file.rails.empty()) return fit;
    // the cells (kCell in x / z) the lines pass through, and the solid triangles over them
    const auto cell_of = [&](double v) { return static_cast<std::int64_t>(std::floor(v / kCell)); };
    const auto key = [](std::int64_t x, std::int64_t z) { return (x << 32) ^ (z & 0xffffffffll); };
    std::unordered_map<std::int64_t, std::vector<std::uint32_t>> cells;
    const auto samples_of = [&](const custom_map::Rail& r) {
        std::vector<P> pts;
        for (std::size_t i = 0; i + 1 < r.points.size(); ++i) {
            const P a = to_p(r.points[i]), b = to_p(r.points[i + 1]);
            const int n = std::max(1, static_cast<int>(std::ceil(std::sqrt(dot3(sub3(b, a), sub3(b, a))) / kStep)));
            for (int s = 0; s < n; ++s) { const double t = static_cast<double>(s) / n; pts.push_back({a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t}); }
        }
        if (!r.points.empty()) pts.push_back(to_p(r.points.back()));
        return pts;
    };
    for (const auto& r : file.rails)
        for (const auto& p : samples_of(r))
            for (int dx = -1; dx <= 1; ++dx)
                for (int dz = -1; dz <= 1; ++dz) cells.try_emplace(key(cell_of(p[0]) + dx, cell_of(p[2]) + dz));
    for (std::uint32_t i = 0; i < file.collision.size(); ++i) {
        const auto& t = file.collision[i];
        if (t.flags & 1u) continue; // the respawn floor
        // (in every cell its bounds reach, widened by the farthest a query looks: a point's own cell then holds all it needs)
        constexpr double margin = std::max(kReach, kBare) + 0.01;
        const double x0 = std::min({t.points[0][0], t.points[1][0], t.points[2][0]}) - margin, x1 = std::max({t.points[0][0], t.points[1][0], t.points[2][0]}) + margin;
        const double z0 = std::min({t.points[0][2], t.points[1][2], t.points[2][2]}) - margin, z1 = std::max({t.points[0][2], t.points[1][2], t.points[2][2]}) + margin;
        const auto cx0 = cell_of(x0), cx1 = cell_of(x1), cz0 = cell_of(z0), cz1 = cell_of(z1);
        if ((cx1 - cx0 + 1) * (cz1 - cz0 + 1) <= 4096) {
            for (auto cx = cx0; cx <= cx1; ++cx)
                for (auto cz = cz0; cz <= cz1; ++cz)
                    if (const auto it = cells.find(key(cx, cz)); it != cells.end()) it->second.push_back(i);
        } else {
            for (auto& [k, list] : cells) { // a huge triangle (a ground plane): the wanted cells it covers
                const std::int64_t cx = k >> 32, cz = static_cast<std::int32_t>(k & 0xffffffffll);
                if (cx >= cx0 && cx <= cx1 && cz >= cz0 && cz <= cz1) list.push_back(i);
            }
        }
    }
    const auto closest = [&](const P& p, const P& a, const P& b, const P& c) { // Ericson, Real-Time Collision Detection 5.1.5
        const P ab = sub3(b, a), ac = sub3(c, a), ap = sub3(p, a);
        const auto at = [&](double s, double u) { return P{a[0] + ab[0] * s + ac[0] * u, a[1] + ab[1] * s + ac[1] * u, a[2] + ab[2] * s + ac[2] * u}; };
        const double d1 = dot3(ab, ap), d2 = dot3(ac, ap);
        if (d1 <= 0 && d2 <= 0) return a;
        const P bp = sub3(p, b);
        const double d3 = dot3(ab, bp), d4 = dot3(ac, bp);
        if (d3 >= 0 && d4 <= d3) return b;
        const double vc = d1 * d4 - d3 * d2;
        if (vc <= 0 && d1 >= 0 && d3 <= 0) return at(d1 / (d1 - d3), 0);
        const P cp = sub3(p, c);
        const double d5 = dot3(ab, cp), d6 = dot3(ac, cp);
        if (d6 >= 0 && d5 <= d6) return c;
        const double vb = d5 * d2 - d1 * d6;
        if (vb <= 0 && d2 >= 0 && d6 <= 0) return at(0, d2 / (d2 - d6));
        const double va = d3 * d6 - d5 * d4;
        if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) { const double w = (d4 - d3) / ((d4 - d3) + (d5 - d6)); return at(1 - w, w); }
        const double den = 1.0 / (va + vb + vc);
        return at(vb * den, vc * den);
    };
    const auto near_list = [&](const P& p) -> const std::vector<std::uint32_t>* {
        const auto it = cells.find(key(cell_of(p[0]), cell_of(p[2])));
        return it == cells.end() ? nullptr : &it->second;
    };
    // how far a line point is from the top face it belongs on (0: on one already); nullopt when there is none within reach
    const auto fitted_offset = [&](const P& p) -> std::optional<double> {
        const auto* list = near_list(p);
        if (!list) return std::nullopt;
        double above = INFINITY, below = -INFINITY;
        for (const auto i : *list) {
            const auto& t = file.collision[i];
            const P a = to_p(t.points[0]), b = to_p(t.points[1]), c = to_p(t.points[2]);
            const P n = cross3(sub3(b, a), sub3(c, a));
            const double len = std::sqrt(dot3(n, n));
            if (len <= 0 || n[1] < 0.5 * len) continue; // up-facing (60 degrees of slope at most)
            const P q = closest({p[0], 0, p[2]}, {a[0], 0, a[2]}, {b[0], 0, b[2]}, {c[0], 0, c[2]});
            if ((q[0] - p[0]) * (q[0] - p[0]) + (q[2] - p[2]) * (q[2] - p[2]) > kReach * kReach) continue;
            const double y = a[1] - (n[0] * (q[0] - a[0]) + n[2] * (q[2] - a[2])) / n[1];
            const double d = y - p[1];
            if (std::abs(d) <= kOnTop) return 0.0;
            if (d > 0 && d <= kRaise) above = std::min(above, d);
            else if (d < 0 && d >= -kLower) below = std::max(below, d);
        }
        if (std::isfinite(above)) return above;
        if (std::isfinite(below)) return below;
        return std::nullopt;
    };
    const auto bare = [&](const P& p) { // nothing solid within kBare of the point
        const auto* list = near_list(p);
        if (!list) return true;
        for (const auto i : *list) {
            const auto& t = file.collision[i];
            const P q = closest(p, to_p(t.points[0]), to_p(t.points[1]), to_p(t.points[2]));
            if (dot3(sub3(p, q), sub3(p, q)) <= kBare * kBare) return false;
        }
        return true;
    };
    std::vector<double> raises;
    std::vector<custom_map::CollisionTriangle> bars;
    for (std::size_t ri = 0; ri < file.rails.size(); ++ri) {
        auto& rail = file.rails[ri];
        // 1. onto the top faces: every kStep along the line, the moved points kept where the line bends or changes height
        // The line moves as one: by the median of its points' offsets (on a top face = 0), when at least half of them have a top face
        // in reach and the median is off it; a point then takes its own offset when that is within kFollow of the median (the line
        // follows its face), else the median (a point over a neighbouring step or block keeps the line's shape).
        constexpr double kFollow = 0.03;
        std::vector<P> pts = samples_of(rail); // (a closed line's last edge back to its first point stays implicit)
        std::vector<std::optional<double>> offsets(pts.size());
        std::vector<double> known;
        for (std::size_t i = 0; i < pts.size(); ++i)
            if ((offsets[i] = fitted_offset(pts[i]))) known.push_back(*offsets[i]);
        bool moved = false, up = false;
        double raise_sum = 0;
        std::size_t raise_count = 0;
        if (!known.empty() && known.size() * 2 >= pts.size()) {
            std::nth_element(known.begin(), known.begin() + static_cast<std::ptrdiff_t>(known.size() / 2), known.end());
            const double median = known[known.size() / 2];
            if (std::abs(median) > kOnTop) {
                for (std::size_t i = 0; i < pts.size(); ++i) {
                    const double d = offsets[i] && std::abs(*offsets[i] - median) <= kFollow ? *offsets[i] : median;
                    pts[i][1] += d;
                    if (d > 0) { raise_sum += d; ++raise_count; }
                }
                moved = true;
                up = median > 0;
            }
        }
        if (moved) {
            std::vector<P> kept{pts.front()};
            for (std::size_t i = 1; i + 1 < pts.size(); ++i) { // drop points on the straight line between their neighbours (within 5 mm)
                const P a = kept.back(), b = pts[i + 1], d = sub3(b, a);
                const double l2 = dot3(d, d);
                const double t = l2 > 0 ? std::clamp(dot3(sub3(pts[i], a), d) / l2, 0.0, 1.0) : 0.0;
                const P off = sub3(pts[i], P{a[0] + d[0] * t, a[1] + d[1] * t, a[2] + d[2] * t});
                if (dot3(off, off) > 0.005 * 0.005) kept.push_back(pts[i]);
            }
            if (pts.size() > 1) kept.push_back(pts.back());
            rail.points.clear();
            for (const auto& p : kept) rail.points.push_back({static_cast<float>(p[0]), static_cast<float>(p[1]), static_cast<float>(p[2])});
            if (up) { ++fit.raised; raises.push_back(raise_sum / static_cast<double>(std::max<std::size_t>(raise_count, 1))); }
            else ++fit.lowered;
            if (log)
                log("RAILFIT '" + rail.name + "' at (" + std::to_string(kept.front()[0]) + ", " + std::to_string(kept.front()[1]) + ", " + std::to_string(kept.front()[2]) + ") " +
                    (up ? "raised " + std::to_string(raise_sum / static_cast<double>(std::max<std::size_t>(raise_count, 1))) + " m on " + std::to_string(raise_count) : std::string("lowered")) +
                    " of " + std::to_string(pts.size()) + " points");
        }
        // 2. a bar under the stretches with nothing solid near: each kStep piece of the line whose ends and middle are all bare
        bool barred = false;
        const std::uint32_t mat = surface_index(ri < rail_surface.size() ? rail_surface[ri] : std::string("metal"));
        auto points = rail.points;
        if (rail.closed && points.size() > 2 && points.front() != points.back()) points.push_back(points.front());
        for (std::size_t i = 0; i + 1 < points.size(); ++i) {
            const P a = to_p(points[i]), b = to_p(points[i + 1]);
            const P d = sub3(b, a);
            const double len = std::sqrt(dot3(d, d));
            if (len < 1e-4) continue;
            const P dir{d[0] / len, d[1] / len, d[2] / len};
            P side = cross3(dir, {0, 1, 0});
            const double sl = std::sqrt(dot3(side, side));
            if (sl < 0.2) continue; // (a line that runs nearly straight up is a post, not a grind)
            side = {side[0] / sl, side[1] / sl, side[2] / sl};
            const P upv = cross3(side, dir); // up across the line
            const int n = std::max(1, static_cast<int>(std::ceil(len / kStep)));
            const auto at = [&](double t) { return P{a[0] + d[0] * t, a[1] + d[1] * t, a[2] + d[2] * t}; };
            for (int s = 0; s < n;) {
                const auto piece_bare = [&](int k) { return bare(at(static_cast<double>(k) / n)) && bare(at((k + 0.5) / n)) && bare(at(static_cast<double>(k + 1) / n)); };
                if (!piece_bare(s)) { ++s; continue; }
                // one box a kBarPiece of the line at most: the grind's contacts went wrong on a single 9 m box along a slanted line
                // (BerlinXL: 5 cm x 9 m faces; a 2-tick grind, then a pop), short boxes as ordinary geometry are fine (the bake
                // removes the faces two boxes share)
                int e = s + 1;
                while (e < n && e - s < kBarPiece && piece_bare(e)) ++e;
                const P p0 = at(static_cast<double>(s) / n), p1 = at(static_cast<double>(e) / n);
                // the bar: its top face through the line, kBar wide, kBar deep below it
                std::array<P, 8> c{};
                for (int k = 0; k < 8; ++k) {
                    const P& base = (k & 1) ? p1 : p0;
                    const double sx = (k & 2) ? 0.5 * kBar : -0.5 * kBar, uy = (k & 4) ? -kBar : 0.0;
                    c[static_cast<std::size_t>(k)] = {base[0] + side[0] * sx + upv[0] * uy, base[1] + side[1] * sx + upv[1] * uy, base[2] + side[2] * sx + upv[2] * uy};
                }
                P centre{0, 0, 0};
                for (const auto& q : c) for (int k = 0; k < 3; ++k) centre[static_cast<std::size_t>(k)] += q[static_cast<std::size_t>(k)] / 8;
                static constexpr std::array<std::array<int, 3>, 12> faces{{{0, 1, 3}, {0, 3, 2}, {4, 6, 7}, {4, 7, 5}, {0, 4, 5}, {0, 5, 1},
                                                                         {2, 3, 7}, {2, 7, 6}, {0, 2, 6}, {0, 6, 4}, {1, 5, 7}, {1, 7, 3}}};
                ++object_id;
                for (const auto& fc : faces) {
                    P q0 = c[static_cast<std::size_t>(fc[0])], q1 = c[static_cast<std::size_t>(fc[1])], q2 = c[static_cast<std::size_t>(fc[2])];
                    const P nn = cross3(sub3(q1, q0), sub3(q2, q0));
                    const P mid{(q0[0] + q1[0] + q2[0]) / 3 - centre[0], (q0[1] + q1[1] + q2[1]) / 3 - centre[1], (q0[2] + q1[2] + q2[2]) / 3 - centre[2]};
                    if (dot3(nn, mid) < 0) std::swap(q1, q2); // outward: the game's collision faces the right-handed way
                    custom_map::CollisionTriangle t;
                    t.points = {std::array<float, 3>{static_cast<float>(q0[0]), static_cast<float>(q0[1]), static_cast<float>(q0[2])},
                                std::array<float, 3>{static_cast<float>(q1[0]), static_cast<float>(q1[1]), static_cast<float>(q1[2])},
                                std::array<float, 3>{static_cast<float>(q2[0]), static_cast<float>(q2[1]), static_cast<float>(q2[2])}};
                    t.material = mat;
                    t.object = object_id;
                    t.flags = 0;
                    bars.push_back(t);
                }
                fit.barred_length += std::sqrt(dot3(sub3(p1, p0), sub3(p1, p0)));
                barred = true;
                s = e;
            }
        }
        if (barred) {
            ++fit.barred;
            if (log) log("RAILFIT '" + rail.name + "' at (" + std::to_string(rail.points.front()[0]) + ", " + std::to_string(rail.points.front()[1]) + ", " +
                         std::to_string(rail.points.front()[2]) + ") given a bar");
        }
    }
    file.collision.insert(file.collision.end(), bars.begin(), bars.end());
    if (!raises.empty()) {
        std::nth_element(raises.begin(), raises.begin() + static_cast<std::ptrdiff_t>(raises.size() / 2), raises.end());
        fit.median_raise = raises[raises.size() / 2];
    }
    return fit;
}

} // namespace

bool is_map(const std::filesystem::path& file) { return unity::is_unityfs(file); }

std::string map_name(const std::filesystem::path& file) { return file.filename().string(); }

custom_map::File load_map(const std::filesystem::path& path, const LoadOptions& options, LoadStats* stats_out) {
    const auto began = std::chrono::steady_clock::now();
    const auto say = [&](const std::string& line) { if (options.log) options.log("SKATERXL " + line); };
    // HOST diagnostic: SKATERXL_TIMING (environment) logs the time each part of the load took (research/SKATERXL_MAPS.md "Load time")
    static const bool timing = [] { char* e = nullptr; std::size_t n = 0; const bool on = _dupenv_s(&e, &n, "SKATERXL_TIMING") == 0 && e; std::free(e); return on; }();
    auto phase_began = began;
    const auto phase = [&](const char* name) {
        if (!timing) return;
        const auto now = std::chrono::steady_clock::now();
        say(std::string("timing ") + name + " " + std::to_string(static_cast<int>(std::chrono::duration<double, std::milli>(now - phase_began).count())) + " ms");
        phase_began = now;
    };
    LoadStats stats;
    unity::Bundle bundle(path);
    std::vector<std::unique_ptr<SerializedFile>> files;
    for (const auto& node : bundle.nodes())
        if (node.flags & 4u) files.push_back(std::make_unique<SerializedFile>(bundle, node));
    if (files.empty()) fail(path.filename().string() + " holds no scene");
    say(path.filename().string() + ": Unity " + bundle.unity_revision() + ", " + std::to_string(files.size()) + " files, " +
        std::to_string(bundle.unpacked_size() / (1024 * 1024)) + " MB unpacked");

    phase("bundle");
    // ---- object access: (file, path id) -> value, PPtrs resolved through the externals
    using Key = std::pair<const SerializedFile*, std::int64_t>;
    struct Ref { const SerializedFile* file = nullptr; const ObjectInfo* info = nullptr; explicit operator bool() const { return info; } Key key() const { return {file, info->path_id}; } };
    const auto resolve = [&](const SerializedFile& from, const Value& pptr) -> Ref {
        const auto id = pptr.path_id();
        if (id == 0) return {};
        const auto fid = pptr.file_id();
        const SerializedFile* target = nullptr;
        if (fid == 0) target = &from;
        else if (fid > 0 && static_cast<std::size_t>(fid) <= from.externals().size()) {
            std::string name = from.externals()[static_cast<std::size_t>(fid) - 1];
            if (const auto slash = name.find_last_of('/'); slash != std::string::npos) name = name.substr(slash + 1);
            for (const auto& f : files) if (lower(f->name()) == lower(name)) target = f.get();
        }
        if (!target) return {};
        const auto* info = target->find(id);
        return info ? Ref{target, info} : Ref{};
    };
    std::map<Key, Value> values; // GameObjects and Transforms, read once
    const auto value = [&](const Ref& r) -> const Value& {
        auto it = values.find(r.key());
        if (it == values.end()) it = values.emplace(r.key(), r.file->read(*r.info)).first;
        return it->second;
    };

    // ---- the scene graph
    std::map<Key, Affine> world_of;           // transform -> world matrix
    std::map<Key, Key> transform_of_object;   // game object -> its transform
    std::map<Key, bool> active_of;            // game object -> active in the hierarchy
    std::vector<std::pair<const SerializedFile*, const ObjectInfo*>> by_class[8];
    // 0 renderers, 1 colliders, 2 mono behaviours, 3 lod groups, 4 lights, 5 game objects, 6 terrains, 7 terrain colliders.
    // Renderers, colliders, behaviours, lights and terrains count only in the scene's own file: the .sharedAssets file holds the
    // assets the scene uses, prefabs among them (a terrain's tree prototypes), which stand in the scene only where it places them.
    for (const auto& f : files) {
        const bool scene = lower(f->name()).find(".sharedassets") == std::string::npos;
        for (const auto& o : f->objects()) {
            switch (o.class_id) {
            case kMeshRenderer: if (scene) by_class[0].push_back({f.get(), &o}); break;
            case kMeshCollider: case kBoxCollider: case kSphereCollider: case kCapsuleCollider: if (scene) by_class[1].push_back({f.get(), &o}); break;
            case kMonoBehaviour: if (scene) by_class[2].push_back({f.get(), &o}); break;
            case kLODGroup: by_class[3].push_back({f.get(), &o}); break;
            case kLight: if (scene) by_class[4].push_back({f.get(), &o}); break;
            case kGameObject: by_class[5].push_back({f.get(), &o}); break;
            case kTerrain: if (scene) by_class[6].push_back({f.get(), &o}); break;
            case kTerrainCollider: if (scene) by_class[7].push_back({f.get(), &o}); break;
            default: break;
            }
        }
    }
    for (const auto& [f, o] : by_class[5]) {
        const Ref go{f, o};
        for (const auto& c : value(go)["m_Component"].items) {
            const Ref comp = resolve(*f, c["component"]);
            if (comp && (comp.info->class_id == kTransform || comp.info->class_id == kRectTransform)) { transform_of_object[go.key()] = comp.key(); break; }
        }
    }
    const auto ref_of = [&](const Key& k) { return Ref{k.first, k.first->find(k.second)}; };
    std::function<const Affine&(const Key&)> world = [&](const Key& t) -> const Affine& {
        if (const auto it = world_of.find(t); it != world_of.end()) return it->second;
        world_of[t] = Affine{}; // (a cycle ends at identity)
        const Ref tr = ref_of(t);
        const Value& tv = value(tr);
        Affine local = trs(tv);
        const Ref father = resolve(*tr.file, tv["m_Father"]);
        Affine w = father ? multiply(world(father.key()), local) : local;
        return world_of[t] = w;
    };
    std::function<bool(const Key&)> active = [&](const Key& go) -> bool {
        if (const auto it = active_of.find(go); it != active_of.end()) return it->second;
        active_of[go] = false;
        const Ref g = ref_of(go);
        if (!g) return false;
        bool on = value(g)["m_IsActive"].as_int(1) != 0;
        if (on) {
            const auto t = transform_of_object.find(go);
            if (t != transform_of_object.end()) {
                const Ref tr = ref_of(t->second);
                const Ref father = resolve(*tr.file, value(tr)["m_Father"]);
                if (father) {
                    const Ref parent_go = resolve(*father.file, value(father)["m_GameObject"]);
                    if (parent_go) on = active(parent_go.key());
                }
            }
        }
        return active_of[go] = on;
    };
    const auto object_world = [&](const Key& go) -> Affine {
        const auto t = transform_of_object.find(go);
        return t == transform_of_object.end() ? Affine{} : world(t->second);
    };
    const auto component_of = [&](const Ref& go, std::int32_t class_id) -> Ref {
        for (const auto& c : value(go)["m_Component"].items) {
            const Ref comp = resolve(*go.file, c["component"]);
            if (comp && comp.info->class_id == class_id) return comp;
        }
        return {};
    };
    const auto children_of = [&](const Key& go) {
        std::vector<Key> out;
        const auto t = transform_of_object.find(go);
        if (t == transform_of_object.end()) return out;
        const Ref tr = ref_of(t->second);
        for (const auto& c : value(tr)["m_Children"].items) {
            const Ref child = resolve(*tr.file, c);
            if (!child) continue;
            const Ref child_go = resolve(*child.file, value(child)["m_GameObject"]);
            if (child_go) out.push_back(child_go.key());
        }
        return out;
    };
    const auto position_of = [&](const Key& go) {
        const auto w = object_world(go);
        return V3{w.m[0][3], w.m[1][3], w.m[2][3]};
    };

    custom_map::File file;
    file.title = map_name(path);
    file.sky = "University";
    file.blend = path.string();

    phase("scene graph");
    // ---- textures (read once each; -1 when it cannot be drawn)
    // read_texture: one Texture2D as the GPU takes it (its BC data and mips, Crunched ones transcoded) or RGBA8; nullopt when it
    // cannot be drawn. `counted`: it goes into the map (the stats count it); the terrain baker reads layers for the CPU only.
    LoadStats uncounted;
    // A Texture2D's pixels: in the object, or in a .resS node of this bundle (Bundle::read is safe from several threads)
    const auto pixel_data = [&](const Value& t) {
        std::vector<std::uint8_t> data = t["image data"].bytes;
        if (data.empty() && t["m_StreamData"]["size"].as_int() > 0) {
            std::string name = t["m_StreamData"]["path"].as_string();
            if (const auto slash = name.find_last_of('/'); slash != std::string::npos) name = name.substr(slash + 1);
            for (const auto& node : bundle.nodes())
                if (lower(node.path) == lower(name))
                    data = bundle.read(node.offset + static_cast<std::uint64_t>(t["m_StreamData"]["offset"].as_int()),
                                       static_cast<std::size_t>(t["m_StreamData"]["size"].as_int()));
        }
        return data;
    };
    // `st`: the counts it adds to (a CPU-only read counts into `uncounted`; a read on a worker into its own, added when it is used)
    const auto read_texture = [&](const Ref& r, bool* crunched_out, LoadStats& st) -> std::optional<custom_map::Texture> {
        {
            const Value t = r.file->read(*r.info);
            const auto unity_format = t["m_TextureFormat"].as_int();
            const std::uint32_t width = static_cast<std::uint32_t>(t["m_Width"].as_int()), height = static_cast<std::uint32_t>(t["m_Height"].as_int());
            const std::uint32_t mips = static_cast<std::uint32_t>(std::max<std::int64_t>(1, t["m_MipCount"].as_int(1)));
            std::vector<std::uint8_t> data = pixel_data(t);
            custom_map::Texture out;
            out.name = t["m_Name"].as_string();
            out.width = width;
            out.height = height;
            if (unity_format == 28 || unity_format == 29) { // DXT1 / DXT5 Crunched: Unity's transcoder back to DXT blocks
                ++st.crunched;
                if (auto crn = unity::crunch_unpack(data); crn && !crn->levels.empty()) {
                    auto gpu = std::make_shared<GpuTexture>();
                    using F = unity::CrunchTexture::Format;
                    gpu->format = crn->format == F::bc1 ? GpuTextureFormat::bc1 : crn->format == F::bc3 ? GpuTextureFormat::bc3
                                : crn->format == F::bc4 ? GpuTextureFormat::bc4 : GpuTextureFormat::bc5;
                    for (std::size_t level = 0; level < crn->levels.size(); ++level) {
                        auto& l = crn->levels[level];
                        if (std::max(l.width, l.height) > options.max_texture_size && level + 1 < crn->levels.size()) continue;
                        if (gpu->levels.empty()) { gpu->width = l.width; gpu->height = l.height; }
                        GpuTextureLevel out_level;
                        out_level.width = l.width;
                        out_level.height = l.height;
                        out_level.offset = gpu->data.size();
                        out_level.face_size = l.blocks.size();
                        gpu->data.insert(gpu->data.end(), l.blocks.begin(), l.blocks.end());
                        gpu->data.resize((gpu->data.size() + 15) & ~std::size_t{15}, 0);
                        gpu->levels.push_back(out_level);
                    }
                    out.width = gpu->width;
                    out.height = gpu->height;
                    st.texture_bytes += gpu->data.size();
                    out.original = std::move(gpu);
                } else {
                    ++st.unsupported_textures;
                    if (crunched_out) *crunched_out = true;
                }
            } else if (const auto bc = bc_format(unity_format); bc && width && height && !data.empty()) {
                auto gpu = std::make_shared<GpuTexture>();
                gpu->format = bc->gpu;
                std::size_t at = 0;
                std::uint32_t w = width, h = height;
                for (std::uint32_t level = 0; level < mips; ++level) {
                    const std::size_t size = std::size_t{std::max(1u, (w + 3) / 4)} * std::max(1u, (h + 3) / 4) * bc->block_bytes;
                    if (at + size > data.size()) break;
                    const bool keep = std::max(w, h) <= options.max_texture_size || level + 1 == mips;
                    if (keep) {
                        if (gpu->levels.empty()) { gpu->width = w; gpu->height = h; }
                        GpuTextureLevel l;
                        l.width = w;
                        l.height = h;
                        l.offset = gpu->data.size();
                        l.face_size = size;
                        gpu->data.insert(gpu->data.end(), data.begin() + static_cast<std::ptrdiff_t>(at), data.begin() + static_cast<std::ptrdiff_t>(at + size));
                        gpu->data.resize((gpu->data.size() + 15) & ~std::size_t{15}, 0);
                        gpu->levels.push_back(l);
                    }
                    at += size;
                    w = std::max(1u, w / 2);
                    h = std::max(1u, h / 2);
                }
                if (!gpu->levels.empty()) {
                    out.width = gpu->width;
                    out.height = gpu->height;
                    st.texture_bytes += gpu->data.size();
                    out.original = std::move(gpu);
                }
            } else if ((unity_format == 4 || unity_format == 5 || unity_format == 3 || unity_format == 14 || unity_format == 1) && width && height) {
                const std::size_t texels = std::size_t{width} * height;
                const std::size_t bpp = unity_format == 3 ? 3 : unity_format == 1 ? 1 : 4;
                if (data.size() >= texels * bpp) {
                    out.rgba.resize(texels * 4);
                    for (std::size_t i = 0; i < texels; ++i) {
                        const std::uint8_t* s = data.data() + i * bpp;
                        std::uint8_t* d = out.rgba.data() + i * 4;
                        switch (unity_format) {
                        case 4: d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; break;    // RGBA32
                        case 5: d[0] = s[1]; d[1] = s[2]; d[2] = s[3]; d[3] = s[0]; break;    // ARGB32
                        case 14: d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; d[3] = s[3]; break;   // BGRA32
                        case 3: d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = 255; break;     // RGB24
                        default: d[0] = d[1] = d[2] = 255; d[3] = s[0]; break;                // Alpha8
                        }
                    }
                    st.texture_bytes += out.rgba.size();
                }
            } else if (unity_format == 7 && width && height && !data.empty() &&
                       (lower(out.name).find("normal") != std::string::npos || lower(out.name).find("nrm") != std::string::npos ||
                        (lower(out.name).size() > 2 && lower(out.name).substr(lower(out.name).size() - 2) == "_n"))) {
                // an RGB565 normal map (Summerdale Park's 33: saved uncompressed): its x and y as BC5 (two BC4 blocks), each mip
                // level no larger than max_texture_size, as the normal maps saved compressed are (a quarter of RGBA8's memory)
                auto gpu = std::make_shared<GpuTexture>();
                gpu->format = GpuTextureFormat::bc5;
                std::size_t at = 0;
                std::uint32_t w = width, h = height;
                for (std::uint32_t level = 0; level < mips; ++level) {
                    const std::size_t size = std::size_t{w} * h * 2;
                    if (at + size > data.size()) break;
                    if (std::max(w, h) <= options.max_texture_size || level + 1 == mips) {
                        if (gpu->levels.empty()) { gpu->width = w; gpu->height = h; }
                        const std::uint32_t bw = (w + 3) / 4, bh = (h + 3) / 4;
                        GpuTextureLevel l;
                        l.width = w;
                        l.height = h;
                        l.offset = gpu->data.size();
                        l.face_size = std::size_t{bw} * bh * 16;
                        gpu->data.resize(gpu->data.size() + l.face_size);
                        for (std::uint32_t by = 0; by < bh; ++by)
                            for (std::uint32_t bx = 0; bx < bw; ++bx) {
                                std::uint8_t red[16], green[16];
                                for (int k = 0; k < 16; ++k) {
                                    const std::uint32_t x = std::min(bx * 4 + static_cast<std::uint32_t>(k % 4), w - 1);
                                    const std::uint32_t y = std::min(by * 4 + static_cast<std::uint32_t>(k / 4), h - 1);
                                    const std::uint8_t* src = data.data() + at + (std::size_t{y} * w + x) * 2;
                                    const unsigned v = src[0] | (unsigned{src[1]} << 8), r5 = (v >> 11) & 31u, g6 = (v >> 5) & 63u;
                                    red[k] = static_cast<std::uint8_t>((r5 << 3) | (r5 >> 2));
                                    green[k] = static_cast<std::uint8_t>((g6 << 2) | (g6 >> 4));
                                }
                                std::uint8_t* block = gpu->data.data() + l.offset + (std::size_t{by} * bw + bx) * 16;
                                encode_bc4_block(red, block);
                                encode_bc4_block(green, block + 8);
                            }
                        gpu->data.resize((gpu->data.size() + 15) & ~std::size_t{15}, 0);
                        gpu->levels.push_back(l);
                    }
                    at += size;
                    w = std::max(1u, w / 2);
                    h = std::max(1u, h / 2);
                }
                if (!gpu->levels.empty()) {
                    out.width = gpu->width;
                    out.height = gpu->height;
                    st.texture_bytes += gpu->data.size();
                    out.original = std::move(gpu);
                }
            } else if ((unity_format == 7 || unity_format == 63) && width && height) {
                // RGB565 (normal maps saved uncompressed: Summerdale Park's 33) and R8: their first level no larger than
                // max_texture_size (the data holds the mips one after another) as RGBA8
                const std::size_t bpp = unity_format == 7 ? 2 : 1;
                std::uint32_t w = width, h = height;
                std::size_t at = 0;
                while (std::max(w, h) > options.max_texture_size && std::max(w, h) > 1 && at + std::size_t{w} * h * bpp < data.size()) {
                    at += std::size_t{w} * h * bpp;
                    w = std::max(1u, w / 2);
                    h = std::max(1u, h / 2);
                }
                const std::size_t texels = std::size_t{w} * h;
                if (data.size() >= at + texels * bpp) {
                    out.width = w;
                    out.height = h;
                    out.rgba.resize(texels * 4);
                    for (std::size_t i = 0; i < texels; ++i) {
                        const std::uint8_t* src = data.data() + at + i * bpp;
                        std::uint8_t* d = out.rgba.data() + i * 4;
                        if (bpp == 2) { // little-endian: red in the top 5 bits, green the middle 6, blue the low 5
                            const unsigned v = src[0] | (unsigned{src[1]} << 8), red = (v >> 11) & 31u, green = (v >> 5) & 63u, blue = v & 31u;
                            d[0] = static_cast<std::uint8_t>((red << 3) | (red >> 2));
                            d[1] = static_cast<std::uint8_t>((green << 2) | (green >> 4));
                            d[2] = static_cast<std::uint8_t>((blue << 3) | (blue >> 2));
                        } else d[0] = d[1] = d[2] = src[0];
                        d[3] = 255;
                    }
                    st.texture_bytes += out.rgba.size();
                }
            } else ++st.unsupported_textures;
            if (!out.original && out.rgba.empty()) { // SKATERXL_DIAG: what could not be drawn
                static const bool texture_diag = [] { char* e = nullptr; std::size_t n = 0; const bool on = _dupenv_s(&e, &n, "SKATERXL_DIAG") == 0 && e; std::free(e); return on; }();
                if (texture_diag) say("texture '" + out.name + "' not drawn: Unity format " + std::to_string(unity_format) + " " + std::to_string(width) + "x" +
                                      std::to_string(height) + ", " + std::to_string(data.size()) + " bytes");
            }
            if (out.original || !out.rgba.empty()) return out;
        }
        return std::nullopt;
    };
    std::map<Key, std::int32_t> texture_index;
    double texture_ms = 0, mesh_ms = 0; // (SKATERXL_TIMING)
    // HOST speed (2026-11-26): the drawn renderers' meshes and their materials' textures are read on several threads before the
    // renderers are drawn (BigCity_Remake: 2.2 s of texture and 1.5 s of mesh reads, one at a time, before); texture() and mesh()
    // take a read from here when it is there, with the same results, counts and messages as their own read.
    struct ReadTexture { std::optional<custom_map::Texture> texture; bool crunched = false; LoadStats stats; std::string error; };
    std::map<Key, ReadTexture> read_ahead_textures;
    // jobs(i) for i in [0, n) on up to 16 threads, each taking the next in turn
    const auto run_parallel = [](std::size_t n, const std::function<void(std::size_t)>& job) {
        const auto threads = static_cast<unsigned>(std::min<std::size_t>(std::clamp(std::thread::hardware_concurrency(), 1u, 16u), n));
        if (threads <= 1) { for (std::size_t i = 0; i < n; ++i) job(i); return; }
        std::atomic<std::size_t> next{0};
        std::vector<std::thread> pool;
        for (unsigned t = 0; t < threads; ++t) pool.emplace_back([&] { for (std::size_t i; (i = next++) < n;) job(i); });
        for (auto& t : pool) t.join();
    };
    const auto texture = [&](const Ref& r, bool* crunched_out = nullptr) -> std::int32_t {
        if (!r || r.info->class_id != kTexture2D) return -1;
        if (const auto it = texture_index.find(r.key()); it != texture_index.end()) return it->second;
        std::int32_t index = -1;
        struct Add { double& to; std::chrono::steady_clock::time_point from; ~Add() { to += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count(); } } add_texture{texture_ms, std::chrono::steady_clock::now()};
        try {
            std::optional<custom_map::Texture> read;
            if (const auto ahead = read_ahead_textures.find(r.key()); ahead != read_ahead_textures.end()) {
                auto& a = ahead->second;
                stats.crunched += a.stats.crunched;
                stats.unsupported_textures += a.stats.unsupported_textures;
                stats.texture_bytes += a.stats.texture_bytes;
                if (a.crunched && crunched_out) *crunched_out = true;
                if (!a.error.empty()) throw std::runtime_error(a.error);
                read = std::move(a.texture);
                read_ahead_textures.erase(ahead);
            } else read = read_texture(r, crunched_out, stats);
            if (auto out = std::move(read)) {
                file.textures.push_back(std::move(*out));
                index = static_cast<std::int32_t>(file.textures.size() - 1);
                ++stats.textures;
            }
        } catch (const std::exception& e) {
            say("texture " + std::to_string(r.info->path_id) + " skipped: " + e.what());
        }
        texture_index[r.key()] = index;
        return index;
    };

    // ---- materials
    struct MaterialExtra {
        std::array<float, 4> tiling{1.f, 1.f, 0.f, 0.f};
        bool two_sided = false;
        int uv_mode = 0;          // HDRP _UVBase: 0 the mesh's UVs, 4 planar, 5 triplanar
        double world_scale = 1.0; // HDRP _TexWorldScale (planar / triplanar UVs per metre)
    };
    std::vector<MaterialExtra> material_extra;
    std::map<Key, std::int32_t> material_index;
    // A shader's name and its properties' descriptions, the names its materials' inspector shows (m_ParsedForm.m_PropInfo, lower
    // case: "Texture2D_28528A1A" -> "sides"): what a Shader Graph's generated property names stand for. Read once each.
    struct ShaderInfo { std::string name; std::map<std::string, std::string> described; };
    std::map<Key, ShaderInfo> shader_infos;
    const auto shader_info = [&](const Ref& s) -> const ShaderInfo& {
        static const ShaderInfo none;
        if (!s) return none;
        if (const auto it = shader_infos.find(s.key()); it != shader_infos.end()) return it->second;
        ShaderInfo info;
        try {
            const Value v = s.file->read(*s.info);
            const auto& form = v["m_ParsedForm"];
            info.name = form["m_Name"].as_string();
            for (const auto& p : form["m_PropInfo"]["m_Props"].items) info.described[p["m_Name"].as_string()] = lower(p["m_Description"].as_string());
        } catch (const std::exception&) {}
        return shader_infos[s.key()] = std::move(info);
    };
    const auto shader_name = [&](const Ref& s) -> std::string { return shader_info(s).name; };
    const auto gamma_to_linear = [](double c) { return static_cast<float>(std::pow(std::clamp(c, 0.0, 1.0), 2.0)); };
    const auto material = [&](const Ref& r) -> std::int32_t {
        if (!r || r.info->class_id != kMaterial) return -1;
        if (const auto it = material_index.find(r.key()); it != material_index.end()) return it->second;
        const Value m = r.file->read(*r.info);
        // Additive light shafts, particle and hidden shaders: not drawn (the world renderer has no additive blend; a shaft
        // drawn as an opaque or alpha surface is a solid white cone)
        const std::string shader = lower(shader_name(resolve(*r.file, m["m_Shader"])));
        if (shader.find("additive") != std::string::npos || shader.find("particle") != std::string::npos || shader.rfind("hidden/", 0) == 0 ||
            shader.find("lightshaft") != std::string::npos || shader.find("light shaft") != std::string::npos || shader.find("volumetric") != std::string::npos ||
            shader.find("fog") != std::string::npos || shader.find("unlitlight") != std::string::npos || // (Skater XL's MasterFog / XL_UnlitLight cards)
            shader.find("impostor") != std::string::npos) { // (an impostor's card shows one frame of its atlas per view: drawn whole it is a grid)
            ++stats.skipped_materials;
            return material_index[r.key()] = -1;
        }
        custom_map::Material out;
        MaterialExtra extra;
        out.name = m["m_Name"].as_string();
        const auto& saved = m["m_SavedProperties"];
        const auto tex_env = [&](std::string_view name) -> const Value* {
            for (const auto& p : saved["m_TexEnvs"].items)
                if (p["first"].as_string() == name && p["second"]["m_Texture"].path_id() != 0) return &p["second"];
            return nullptr;
        };
        const auto colour = [&](std::string_view name) -> const Value* {
            for (const auto& p : saved["m_Colors"].items) if (p["first"].as_string() == name) return &p["second"];
            return nullptr;
        };
        const auto number = [&](std::string_view name, double fallback) {
            for (const auto& p : saved["m_Floats"].items) if (p["first"].as_string() == name) return p["second"].as_float(fallback);
            return fallback;
        };
        const std::string keywords = " " + m["m_ShaderKeywords"].as_string() + " ";
        const auto keyword = [&](std::string_view k) { return keywords.find(" " + std::string(k) + " ") != std::string::npos; };
        // the colour texture: HDRP/Lit, Skater XL's Shader Graph, the legacy / URP names
        const Value* albedo = nullptr;
        std::string slot;
        // (_Albedo_MaskA: the colour + cut-out mask of the "WorldSpaceTrees" leaf shaders; _UnlitColorMap: HDRP/Unlit; the
        // Texture2D_ names: the colour slots of Shader Graphs seen in the maps, whose properties have generated names: Skater XL's
        // master graphs (694A07B4), Tree_Leaves (85643C7C: "[Albedo] [Alpha]"), bral_shader_uv / _foliage (C2A11FA4),
        // WN_Vegetation / LeavesSH (29A378BB), Vegetation 1.0 (E5E3FA3E), shaderVegetation_1 (A56E14B), the decal graph (_Color))
        for (const char* name : {"_BaseColorMap", "T_MainColor", "_MainTex", "_BaseMap", "_Albedo", "_Albedo_MaskA", "_MainTexture", "_Diffuse", "_UnlitColorMap",
                                 "Texture2D_694A07B4", "Texture2D_85643C7C", "Texture2D_C2A11FA4", "Texture2D_29A378BB", "Texture2D_E5E3FA3E", "Texture2D_A56E14B",
                                 "Texture2D_Color"})
            if ((albedo = tex_env(name))) { slot = name; break; }
        // Shader Graphs whose properties have generated names (Texture2D_694A07B4 ...): the textures' own names say what they are,
        // by the words in them (split at anything not a letter or digit): the Skater XL mod tools' (CC colour, NP normal, RgMtAo
        // mask) and the usual ones ("Oak Branches [Albedo] [Alpha]", "maple_leaves_2_color 1", "T_Poplar_leaves_BC",
        // "Bush_01_BC_SNOW", "GreenBush_Albedo_Opacity"; INFERRED from the maps)
        const Value* named_normal = nullptr;
        const Value* named_mask = nullptr;
        const auto words = [](const std::string& name) {
            std::vector<std::string> out(1);
            for (const char c : name) {
                if (std::isalnum(static_cast<unsigned char>(c))) out.back() += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                else if (!out.back().empty()) out.emplace_back();
            }
            if (out.back().empty()) out.pop_back();
            return out;
        };
        const auto has = [](const std::vector<std::string>& w, std::initializer_list<std::string_view> any) {
            for (const auto& x : w) for (const auto a : any) if (x == a) return true;
            return false;
        };
        {
            for (const auto& p : saved["m_TexEnvs"].items) {
                const auto& env = p["second"];
                const Ref t = resolve(*r.file, env["m_Texture"]);
                if (!t) continue;
                const auto w = words(t.file->object_name(*t.info));
                const bool normal = has(w, {"np", "normal", "normals", "nrm", "n", "norm"});
                if (!albedo && !normal && has(w, {"cc", "albedo", "albedoalpha", "basecolor", "basecolour", "basemap", "diffuse", "diff", "color", "colour", "col", "bc", "d"})) {
                    albedo = &env;
                    slot = "named";
                } else if (!named_normal && normal) named_normal = &env;
                else if (!named_mask && has(w, {"rgmtao"})) named_mask = &env;
            }
        }
        // Still none: the slots by what the shader calls them (a Shader Graph's own names for its generated ones). The colour is the
        // slot named for it, else a "Top" (then "Sides") of a graph that maps its pictures by world position (Bralunit's "UV World"
        // graphs, Summerdale Park: Top, Sides, Normal Map and a Scale, the pictures repeating every 1 / Scale metres; drawn here as
        // the triplanar mapping with the Top picture), else a plain "Texture" / "Main" / "Base"; never a normal, mask or other map.
        double world_tile = 0.0; // > 0: drawn by world position, this many repeats a metre
        if (!albedo) {
            const auto& described = shader_info(resolve(*r.file, m["m_Shader"])).described;
            int best = 0;
            bool by_world = false;
            for (const auto& p : saved["m_TexEnvs"].items) {
                const auto& env = p["second"];
                if (env["m_Texture"].path_id() == 0) continue;
                const auto d = described.find(p["first"].as_string());
                if (d == described.end()) continue;
                const auto w = words(d->second);
                if (has(w, {"normal", "normals", "nrm", "bump", "normalmap"})) { if (!named_normal) named_normal = &env; continue; }
                if (has(w, {"mask", "rough", "roughness", "metal", "metallic", "metalness", "smooth", "smoothness", "gloss", "height", "displacement",
                             "ao", "occlusion", "emission", "emissive", "detail", "spec", "specular", "noise", "flow", "cubemap", "reflection", "opacity",
                             "alpha", "flakes", "dirt", "grunge", "lightmap"}))
                    continue;
                const int score = has(w, {"albedo", "basecolor", "basecolour", "diffuse", "maintex", "colour", "color", "basemap", "col"}) ? 4
                                : has(w, {"top"}) ? 3 : has(w, {"sides", "side"}) ? 2 : has(w, {"texture", "tex", "main", "base", "image", "albedomap"}) ? 1 : 0;
                if (score > best) { best = score; albedo = &env; slot = "described"; by_world = score == 3 || score == 2; }
            }
            if (by_world)
                for (const auto& p : saved["m_Floats"].items)
                    if (const auto d = described.find(p["first"].as_string());
                        d != described.end() && (d->second == "scale" || d->second == "tiling" || d->second == "tile" || d->second == "world scale"))
                        world_tile = p["second"].as_float(0.0);
        }
        const Value* tint = nullptr;
        if (keyword("E_TYPESHADER_SIMPLE")) { albedo = nullptr; tint = colour("C_SimpleColor"); } // the graph's flat-colour type
        else if (slot == "T_MainColor") tint = colour("C_MultiplyTMainColor");
        if (!tint) tint = colour("_BaseColor");
        if (!tint) tint = colour("_Color");
        if (tint) out.colour = {gamma_to_linear((*tint)["r"].as_float(1)), gamma_to_linear((*tint)["g"].as_float(1)), gamma_to_linear((*tint)["b"].as_float(1)),
                                static_cast<float>(std::clamp((*tint)["a"].as_float(1), 0.0, 1.0))};
        bool crunched = false;
        if (albedo) {
            out.albedo = texture(resolve(*r.file, (*albedo)["m_Texture"]), &crunched);
            if (slot == "T_MainColor") {
                if (const auto* t = colour("V_TilingOffsetMainColor"))
                    extra.tiling = {static_cast<float>((*t)["r"].as_float(1)), static_cast<float>((*t)["g"].as_float(1)),
                                    static_cast<float>((*t)["b"].as_float(0)), static_cast<float>((*t)["a"].as_float(0))};
            } else {
                const auto& s = (*albedo)["m_Scale"];
                const auto& o = (*albedo)["m_Offset"];
                extra.tiling = {static_cast<float>(s["x"].as_float(1)), static_cast<float>(s["y"].as_float(1)),
                                static_cast<float>(o["x"].as_float(0)), static_cast<float>(o["y"].as_float(0))};
            }
        }
        // surface detail, drawn only with the Graphics Overhaul's Surface Detail (map.frag host_detail): the normal map, the mask
        // (HDRP's MaskMap, or the graph's RgMtAo) and HDRP's height map for parallax occlusion. HDRP's displacement mode 2 (pixel)
        // is its own POM, _HeightPoMAmplitude centimetres deep; mode 1 (vertex, tessellated) is drawn as POM _HeightAmplitude deep.
        if (!keyword("E_TYPESHADER_SIMPLE")) {
            for (const char* name : {"_NormalMap", "T_MainNormal", "_BumpMap"})
                if (const Value* t = tex_env(name)) { out.normal_texture = texture(resolve(*r.file, (*t)["m_Texture"])); break; }
            if (out.normal_texture < 0 && named_normal) out.normal_texture = texture(resolve(*r.file, (*named_normal)["m_Texture"]));
            if (const Value* t = tex_env("_MaskMap")) { out.mask_texture = texture(resolve(*r.file, (*t)["m_Texture"])); out.mask_layout = 0; }
            else if (const Value* t2 = tex_env("T_MainRgMtAo")) { out.mask_texture = texture(resolve(*r.file, (*t2)["m_Texture"])); out.mask_layout = 1; }
            else if (named_mask) { out.mask_texture = texture(resolve(*r.file, (*named_mask)["m_Texture"])); out.mask_layout = 1; }
            const auto mode = number("_DisplacementMode", 0);
            if (const Value* t = tex_env("_HeightMap"); t && mode >= 1) {
                const double depth = mode >= 2 ? number("_HeightPoMAmplitude", 2.0) * 0.01 : number("_HeightAmplitude", 0.02);
                if (depth > 0) {
                    out.height_texture = texture(resolve(*r.file, (*t)["m_Texture"]));
                    out.parallax = static_cast<float>(std::min(depth, 0.1));
                }
            }
        }
        // a Crunched texture (no decoder yet): its material's colour, darkened so the shapes read against the sky
        if (crunched && out.albedo < 0)
            for (std::size_t k = 0; k < 3; ++k) out.colour[k] *= 0.3f;
        // transparency: HDRP's keywords and floats, the render queue, else the shader's name (Unlit/Transparent, Legacy ones)
        const bool cut_shader = shader.find("cutout") != std::string::npos || shader.find("alphacut") != std::string::npos ||
                                shader.find("vegetation") != std::string::npos || shader.find("leaf") != std::string::npos ||
                                shader.find("leaves") != std::string::npos || shader.find("foliage") != std::string::npos ||
                                shader.find("masteralpha") != std::string::npos;
        // (not a tree's bark or trunk: its colour's alpha is often smoothness; it is cut out only when its material says so below)
        const bool cut_by_name = cut_shader && shader.find("bark") == std::string::npos && shader.find("trunk") == std::string::npos;
        if (!cut_by_name && (keyword("_SURFACE_TYPE_TRANSPARENT") || number("_SurfaceType", 0) >= 1 || m["m_CustomRenderQueue"].as_int(-1) >= 3000 ||
                            shader.find("transparent") != std::string::npos || shader.find("fade") != std::string::npos)) out.alpha_mode = 2;
        else if (cut_by_name) {
            out.alpha_mode = 1; // foliage and the graph's alpha master: cut out at the material's cutoff
            out.cutoff = static_cast<float>(number("_AlphaCutoff", number("_Cutoff", 0.5)));
            if (shader.find("leaf") != std::string::npos || shader.find("leaves") != std::string::npos || shader.find("vegetation") != std::string::npos ||
                shader.find("foliage") != std::string::npos)
                extra.two_sided = true; // leaves: seen from both sides
        }
        else if (keyword("_ALPHATEST_ON") || number("_AlphaCutoffEnable", 0) >= 1) {
            out.alpha_mode = 1;
            out.cutoff = static_cast<float>(number("_AlphaCutoff", number("_Cutoff", 0.5)));
        }
        extra.two_sided = extra.two_sided || keyword("_DOUBLESIDED_ON") || number("_DoubleSidedEnable", 0) >= 1;
        if (const auto uv_base = static_cast<int>(number("_UVBase", 0)); uv_base == 4 || uv_base == 5) {
            extra.uv_mode = uv_base;
            extra.world_scale = number("_TexWorldScale", 1.0);
        } else if (world_tile > 0.0) { // (the described pass above: a graph's Top / Sides by world position)
            extra.uv_mode = 5;
            extra.world_scale = world_tile;
        }
        if (extra.two_sided) out.flags |= 1u;
        out.surface = "concrete";
        // SKATERXL_DIAG (environment): each material's shader, how its alpha is drawn and why (the alpha-related properties)
        static const bool material_diag = [] { char* e = nullptr; std::size_t n = 0; const bool on = _dupenv_s(&e, &n, "SKATERXL_DIAG") == 0 && e; std::free(e); return on; }();
        if (material_diag) {
            std::string props;
            for (const auto& p : saved["m_Floats"].items) {
                const std::string n = p["first"].as_string(), ln = lower(n);
                if (ln.find("alpha") != std::string::npos || ln.find("cut") != std::string::npos || ln.find("surface") != std::string::npos ||
                    ln.find("blend") != std::string::npos || ln == "_mode" || ln.find("transparent") != std::string::npos || ln.find("doublesided") != std::string::npos)
                    props += " " + n + "=" + std::to_string(p["second"].as_float());
            }
            std::string format = "none";
            if (out.albedo >= 0) {
                const auto& t = file.textures[static_cast<std::size_t>(out.albedo)];
                format = t.original ? gpu_format_name(t.original->format) : "RGBA8";
            } else { // the texture slots it has, and what is in them
                format += " (slots";
                for (const auto& p : saved["m_TexEnvs"].items)
                    if (const Ref t = resolve(*r.file, p["second"]["m_Texture"]))
                        format += " " + p["first"].as_string() + "='" + t.file->object_name(*t.info) + "'";
                format += ")";
                // (and its numbers and colours: what a graph with generated names takes them for is read from them)
                for (const auto& p : saved["m_Floats"].items) format += " " + p["first"].as_string() + "=" + std::to_string(p["second"].as_float());
                for (const auto& p : saved["m_Colors"].items)
                    format += " " + p["first"].as_string() + "=(" + std::to_string(p["second"]["r"].as_float()) + "," + std::to_string(p["second"]["g"].as_float()) + "," +
                              std::to_string(p["second"]["b"].as_float()) + "," + std::to_string(p["second"]["a"].as_float()) + ")";
                for (const auto& p : saved["m_TexEnvs"].items)
                    if (p["second"]["m_Texture"].path_id() != 0)
                        format += " " + p["first"].as_string() + ".scale=(" + std::to_string(p["second"]["m_Scale"]["x"].as_float()) + "," +
                                  std::to_string(p["second"]["m_Scale"]["y"].as_float()) + ")";
            }
            say("material '" + out.name + "' shader '" + shader + "' alpha " + std::to_string(out.alpha_mode) + " cutoff " + std::to_string(out.cutoff) +
                (extra.two_sided ? " two-sided" : "") + " albedo " + format + " queue " + std::to_string(m["m_CustomRenderQueue"].as_int(-1)) +
                " keywords [" + m["m_ShaderKeywords"].as_string() + "]" + props);
        }
        file.materials.push_back(std::move(out));
        material_extra.push_back(extra);
        const auto index = static_cast<std::int32_t>(file.materials.size() - 1);
        material_index[r.key()] = index;
        return index;
    };

    phase("materials");
    // ---- LOD groups: one level of each is drawn (chosen with the renderers below)
    struct LodGroup { std::vector<std::vector<Key>> levels; std::size_t level = 0; std::vector<std::size_t> cost; V3 at{}; double size = 1; bool culled = false; };
    std::vector<LodGroup> lod_groups;
    std::map<Key, std::vector<std::pair<std::size_t, std::size_t>>> lod_of; // renderer -> (group, level) it is listed in
    for (const auto& [f, o] : by_class[3]) {
        const Value g = f->read(*o);
        LodGroup group;
        for (const auto& level : g["m_LODs"].items) {
            std::vector<Key> keys;
            for (const auto& entry : level["renderers"].items)
                if (const Ref rr = resolve(*f, entry["renderer"])) keys.push_back(rr.key());
            group.levels.push_back(std::move(keys));
        }
        if (group.levels.empty()) continue;
        if (const Ref lgo = resolve(*f, g["m_GameObject"])) group.at = position_of(lgo.key());
        group.size = std::max(0.25, g["m_Size"].as_float(1.0)); // the group's own size, which Unity's screen-size test divides
        for (std::size_t l = 0; l < group.levels.size(); ++l)
            for (const auto& k : group.levels[l]) lod_of[k].push_back({lod_groups.size(), l});
        group.cost.assign(group.levels.size(), SIZE_MAX);
        lod_groups.push_back(std::move(group));
    }

    phase("lod groups");
    // ---- drawn geometry
    std::map<Key, std::shared_ptr<DecodedMesh>> meshes;
    struct ReadMesh { std::shared_ptr<DecodedMesh> mesh; std::string error; };
    std::map<Key, ReadMesh> read_ahead_meshes; // (as read_ahead_textures)
    const auto mesh = [&](const Ref& r) -> std::shared_ptr<DecodedMesh> {
        if (!r || r.info->class_id != kMesh) return nullptr;
        if (const auto it = meshes.find(r.key()); it != meshes.end()) return it->second;
        if (const auto ahead = read_ahead_meshes.find(r.key()); ahead != read_ahead_meshes.end()) {
            if (ahead->second.mesh) ++stats.meshes;
            else say("mesh " + std::to_string(r.info->path_id) + " skipped: " + ahead->second.error);
            auto m = std::move(ahead->second.mesh);
            read_ahead_meshes.erase(ahead);
            return meshes[r.key()] = m;
        }
        std::shared_ptr<DecodedMesh> m;
        const auto mesh_began = std::chrono::steady_clock::now();
        struct Add { double& to; std::chrono::steady_clock::time_point from; ~Add() { to += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count(); } } add_mesh{mesh_ms, mesh_began};
        try {
            m = std::make_shared<DecodedMesh>(decode_mesh(r.file->read(*r.info)));
            ++stats.meshes;
        } catch (const std::exception& e) { say("mesh " + std::to_string(r.info->path_id) + " skipped: " + e.what()); }
        meshes[r.key()] = m;
        return m;
    };
    phase("drawn setup");
    // ---- baked lighting (HOST; research/SKATERXL_MAPS.md "Baked lighting"). The scene's LightmapSettings lists its lightmaps; a
    // renderer names one (m_LightmapIndex; 0xFFFE / 0xFFFF: none) and its rectangle in it (m_LightmapTilingOffset: scale x y, offset
    // z w over its second UV set). The maps bake their sun as a Mixed light (Baked Indirect or Shadowmask), so a lightmap holds the
    // sky's and the bounced light only: the game keeps its live sun and takes the lightmap as the occlusion a custom map's lightmap
    // slot holds (map.frag host_dynamic_light: it dims the sky's light, and the sun in deep creases). Each lightmap used becomes a
    // texture here (filled in once everything is drawn: bake_lightmaps below) and each material it is drawn with a copy pointing at it.
    std::vector<Ref> lightmap_refs;
    // SKATERXL_NO_LIGHTMAPS (environment, a comparison aid): the maps drawn without their lightmaps, as before they were read
    static const bool no_lightmaps = [] { char* e = nullptr; std::size_t n = 0; const bool on = _dupenv_s(&e, &n, "SKATERXL_NO_LIGHTMAPS") == 0 && e; std::free(e); return on; }();
    for (const auto& f : files) {
        if (no_lightmaps) break;
        if (lower(f->name()).find(".sharedassets") != std::string::npos) continue;
        for (const auto& o : f->objects())
            if (o.class_id == 157) { // LightmapSettings
                const Value settings = f->read(o);
                for (const auto& d : settings["m_Lightmaps"].items) lightmap_refs.push_back(resolve(*f, d["m_Lightmap"]));
            }
        if (!lightmap_refs.empty()) break;
    }
    std::vector<std::int32_t> lightmap_texture(lightmap_refs.size(), -1);
    const auto lightmap_slot = [&](std::int64_t index) -> std::int32_t { // the texture of lightmap `index` (-1 none)
        if (index < 0 || static_cast<std::size_t>(index) >= lightmap_refs.size() || !lightmap_refs[static_cast<std::size_t>(index)]) return -1;
        auto& slot = lightmap_texture[static_cast<std::size_t>(index)];
        if (slot < 0) {
            custom_map::Texture t;
            t.name = "lightmap " + std::to_string(index);
            t.kind = 1;
            file.textures.push_back(std::move(t));
            slot = static_cast<std::int32_t>(file.textures.size() - 1);
        }
        return slot;
    };
    std::map<std::pair<std::int32_t, std::int32_t>, std::int32_t> lit_copy; // (material, lightmap texture) -> the material drawn with it
    const auto lightmapped = [&](std::int32_t mi, std::int32_t slot) -> std::int32_t {
        if (slot < 0) return mi;
        const auto [it, fresh] = lit_copy.try_emplace({mi, slot}, mi);
        if (fresh) {
            auto m = file.materials[static_cast<std::size_t>(mi)];
            m.lightmap = slot;
            const auto extra = material_extra[static_cast<std::size_t>(mi)];
            file.materials.push_back(std::move(m));
            material_extra.push_back(extra);
            it->second = static_cast<std::int32_t>(file.materials.size() - 1);
        }
        return it->second;
    };
    std::size_t batch_placed = 0, batch_moved = 0; // static batches whose lightmap UVs were already in the atlas / were placed here

    std::vector<std::uint32_t> stamp, remap;
    std::uint32_t stamp_value = 0;
    // One renderer's submeshes, `w` its world matrix (a static batch's vertices are in world space already: identity). `lit`: the
    // renderer's own lightmap applies (a scene renderer; a tree's prefab parts have none).
    const auto draw_mesh = [&](const SerializedFile* f, const Value& rv, const DecodedMesh* decoded, const Affine& w, std::size_t first_sub, std::size_t sub_count, bool lit) {
        const bool batched = sub_count > 0;
        const auto normals = w.normal_rows();
        const bool turn = w.det() >= 0; // Unity's clockwise front faces, z negated: turned round (a mirrored object is already)
        const auto& mats = rv["m_Materials"].items;
        const std::size_t subs = batched ? sub_count : decoded->submeshes.size();
        // ==== baked lighting ==== the renderer's lightmap and rectangle
        const auto& lm_uv = decoded->uv1.empty() ? decoded->uv0 : decoded->uv1; // (no second UV set: Unity lightmaps by the first)
        const std::int32_t lm_slot = lit && !lm_uv.empty() ? lightmap_slot(rv["m_LightmapIndex"].as_int(0xFFFF)) : -1;
        std::array<double, 4> st{1, 1, 0, 0};
        if (lm_slot >= 0) {
            const auto& o = rv["m_LightmapTilingOffset"];
            st = {o["x"].as_float(1), o["y"].as_float(1), o["z"].as_float(), o["w"].as_float()};
            if (batched) { // a static batch's lightmap UVs may be in the atlas already: are they inside the renderer's rectangle?
                std::size_t inside = 0, seen = 0;
                for (std::size_t s = 0; s < subs && first_sub + s < decoded->submeshes.size(); ++s)
                    for (std::size_t k = 0; k < decoded->submeshes[first_sub + s].size() && seen < 256; k += 7, ++seen) {
                        const auto& uv = lm_uv[decoded->submeshes[first_sub + s][k]];
                        inside += uv[0] >= st[2] - 1e-3 && uv[0] <= st[2] + st[0] + 1e-3 && uv[1] >= st[3] - 1e-3 && uv[1] <= st[3] + st[1] + 1e-3;
                    }
                if (seen && inside * 10 >= seen * 9) { st = {1, 1, 0, 0}; ++batch_placed; } else ++batch_moved;
            }
        }
        for (std::size_t s = 0; s < subs && s < mats.size(); ++s) {
            const std::size_t sub = batched ? first_sub + s : s;
            if (sub >= decoded->submeshes.size()) break;
            const auto& tris = decoded->submeshes[sub];
            if (tris.empty()) continue;
            const auto mi = material(resolve(*f, mats[s]));
            if (mi < 0) continue;
            const auto drawn_mi = lightmapped(mi, lm_slot); // (before the reference below: it may add a material)
            const auto& extra = material_extra[static_cast<std::size_t>(mi)];
            // one vertex of the map; `projected`: the UVs of HDRP's planar / triplanar mapping instead of the mesh's
            const auto make_vertex = [&](std::uint32_t idx, const std::array<double, 2>* projected) {
                custom_map::Vertex v{};
                const auto p = game(w.point(decoded->position[idx]));
                std::memcpy(v.position, p.data(), sizeof v.position);
                V3 n = decoded->normal.empty() ? V3{0, 1, 0} : decoded->normal[idx];
                n = normalized({dot(normals[0], n), dot(normals[1], n), dot(normals[2], n)});
                const auto gn = game(n);
                std::memcpy(v.normal, gn.data(), sizeof v.normal);
                if (projected) {
                    v.uv[0] = static_cast<float>((*projected)[0] * extra.tiling[0] + extra.tiling[2]);
                    v.uv[1] = static_cast<float>((*projected)[1] * extra.tiling[1] + extra.tiling[3]);
                } else if (!decoded->uv0.empty()) {
                    v.uv[0] = decoded->uv0[idx][0] * extra.tiling[0] + extra.tiling[2];
                    v.uv[1] = decoded->uv0[idx][1] * extra.tiling[1] + extra.tiling[3];
                }
                if (lm_slot >= 0) {
                    v.lightmap_uv[0] = static_cast<float>(lm_uv[idx][0] * st[0] + st[2]);
                    v.lightmap_uv[1] = static_cast<float>(lm_uv[idx][1] * st[1] + st[3]);
                    v.has_lightmap_uv = 1;
                } else if (!decoded->uv1.empty()) { v.lightmap_uv[0] = decoded->uv1[idx][0]; v.lightmap_uv[1] = decoded->uv1[idx][1]; }
                v.material = static_cast<std::uint32_t>(drawn_mi);
                file.vertices.push_back(v);
            };
            const auto emit = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) {
                if (turn) file.indices.insert(file.indices.end(), {a, c, b});
                else file.indices.insert(file.indices.end(), {a, b, c});
                if (extra.two_sided) { // the back as its own triangle (the custom-map path culls back faces)
                    if (turn) file.indices.insert(file.indices.end(), {a, b, c});
                    else file.indices.insert(file.indices.end(), {a, c, b});
                }
                ++stats.triangles;
            };
            if (extra.uv_mode >= 4) { // HDRP planar (4: from above) / triplanar (5: along the face's main axis): world position x scale
                for (std::size_t t = 0; t + 2 < tris.size(); t += 3) {
                    const V3 pa = w.point(decoded->position[tris[t]]), pb = w.point(decoded->position[tris[t + 1]]), pc = w.point(decoded->position[tris[t + 2]]);
                    const V3 fn = cross(V3{pb[0] - pa[0], pb[1] - pa[1], pb[2] - pa[2]}, V3{pc[0] - pa[0], pc[1] - pa[1], pc[2] - pa[2]});
                    int axis = 1;
                    if (extra.uv_mode == 5) axis = std::abs(fn[0]) >= std::abs(fn[1]) && std::abs(fn[0]) >= std::abs(fn[2]) ? 0 : std::abs(fn[1]) >= std::abs(fn[2]) ? 1 : 2;
                    const auto base = static_cast<std::uint32_t>(file.vertices.size());
                    const V3 corners[3] = {pa, pb, pc};
                    for (std::size_t k = 0; k < 3; ++k) {
                        const V3& q = corners[k];
                        const std::array<double, 2> projected = axis == 0 ? std::array<double, 2>{q[2] * extra.world_scale, q[1] * extra.world_scale}
                                                              : axis == 1 ? std::array<double, 2>{q[0] * extra.world_scale, q[2] * extra.world_scale}
                                                                          : std::array<double, 2>{q[0] * extra.world_scale, q[1] * extra.world_scale};
                        make_vertex(tris[t + k], &projected);
                    }
                    emit(base, base + 1, base + 2);
                }
                continue;
            }
            if (stamp.size() < decoded->position.size()) { stamp.resize(decoded->position.size(), 0); remap.resize(decoded->position.size()); }
            if (++stamp_value == 0) { std::fill(stamp.begin(), stamp.end(), 0u); stamp_value = 1; }
            for (const auto idx : tris) {
                if (stamp[idx] == stamp_value) continue;
                stamp[idx] = stamp_value;
                remap[idx] = static_cast<std::uint32_t>(file.vertices.size());
                make_vertex(idx, nullptr);
            }
            for (std::size_t t = 0; t + 2 < tris.size(); t += 3) emit(remap[tris[t]], remap[tris[t + 1]], remap[tris[t + 2]]);
        }
    };
    // The renderers that can be drawn (on, not shadows-only, active, not the map editor's), with their meshes and static-batch
    // ranges (a static batch's vertices are in world space already).
    struct Candidate { const SerializedFile* file = nullptr; Key key; Value rv; Ref go, mesh; std::size_t first_sub = 0, sub_count = 0; };
    std::vector<Candidate> candidates;
    std::map<Key, std::size_t> candidate_of;
    std::vector<Value> renderer_values(by_class[0].size()); // (read on several threads first; a failed read throws where it did)
    std::vector<std::exception_ptr> renderer_errors(by_class[0].size());
    run_parallel(by_class[0].size(), [&](std::size_t i) {
        try { renderer_values[i] = by_class[0][i].first->read(*by_class[0][i].second); } catch (...) { renderer_errors[i] = std::current_exception(); }
    });
    for (std::size_t ri = 0; ri < by_class[0].size(); ++ri) {
        const auto [f, o] = by_class[0][ri];
        const Ref rr{f, o};
        if (renderer_errors[ri]) std::rethrow_exception(renderer_errors[ri]);
        Value rv = std::move(renderer_values[ri]);
        if (rv["m_Enabled"].as_int(1) == 0 || rv["m_CastShadows"].as_int() == 3) continue; // off, or shadows only
        const Ref go = resolve(*f, rv["m_GameObject"]);
        if (!go || !active(go.key())) continue;
        if (value(go)["m_Layer"].as_int() == kLayerMapEditor) continue;
        const Ref filter = component_of(go, kMeshFilter);
        if (!filter) continue;
        const Ref mesh_ref = resolve(*filter.file, filter.file->read(*filter.info)["m_Mesh"]);
        if (!mesh_ref) continue;
        Candidate c;
        c.file = f;
        c.key = rr.key();
        c.go = go;
        c.mesh = mesh_ref;
        c.first_sub = static_cast<std::size_t>(rv["m_StaticBatchInfo"]["firstSubMesh"].as_int());
        c.sub_count = static_cast<std::size_t>(rv["m_StaticBatchInfo"]["subMeshCount"].as_int());
        c.rv = std::move(rv);
        candidate_of[c.key] = candidates.size();
        candidates.push_back(std::move(c));
    }
    // A renderer's triangles from its mesh's submesh table (index counts: no vertex is decoded for a level that is not drawn).
    std::map<Key, std::vector<std::size_t>> submesh_triangles;
    const auto read_counts = [](const Ref& r) {
        std::vector<std::size_t> counts;
        if (r.info->class_id == kMesh) try {
            const Value m = r.file->read(*r.info);
            for (const auto& sm : m["m_SubMeshes"].items)
                counts.push_back(sm["topology"].as_int() == 0 ? static_cast<std::size_t>(sm["indexCount"].as_int()) / 3 : 0);
        } catch (const std::exception&) {}
        return counts;
    };
    const auto mesh_counts = [&](const Ref& r) -> const std::vector<std::size_t>& {
        if (const auto it = submesh_triangles.find(r.key()); it != submesh_triangles.end()) return it->second;
        return submesh_triangles[r.key()] = read_counts(r);
    };
    // (read ahead on several threads: the counts of the candidates `pick` chooses, those not read yet)
    const auto read_ahead_counts = [&](const std::function<bool(const Candidate&)>& pick) {
        std::vector<Ref> wanted;
        std::set<Key> seen;
        for (const auto& c : candidates)
            if (pick(c) && !submesh_triangles.count(c.mesh.key()) && seen.insert(c.mesh.key()).second) wanted.push_back(c.mesh);
        std::vector<std::vector<std::size_t>> counts(wanted.size());
        run_parallel(wanted.size(), [&](std::size_t i) { counts[i] = read_counts(wanted[i]); });
        for (std::size_t i = 0; i < wanted.size(); ++i) submesh_triangles[wanted[i].key()] = std::move(counts[i]);
    };
    { // the meshes the budget below counts first: those in no LOD group and at a group's first level
        std::set<Key> first_level;
        for (const auto& g : lod_groups) if (!g.levels.empty()) first_level.insert(g.levels[0].begin(), g.levels[0].end());
        read_ahead_counts([&](const Candidate& c) { return !lod_of.count(c.key) || first_level.count(c.key); });
    }
    phase("renderers + submesh counts");
    const auto cost_of = [&](const Candidate& c) {
        const auto& counts = mesh_counts(c.mesh);
        const std::size_t mats = c.rv["m_Materials"].items.size(), subs = c.sub_count > 0 ? c.sub_count : counts.size();
        std::size_t n = 0;
        for (std::size_t k = 0; k < subs && k < mats; ++k)
            if (const std::size_t sub = c.sub_count > 0 ? c.first_sub + k : k; sub < counts.size()) n += counts[sub];
        return n;
    };
    const auto level_cost = [&](LodGroup& g, std::size_t l) {
        if (g.cost[l] == SIZE_MAX) {
            g.cost[l] = 0;
            for (const auto& k : g.levels[l])
                if (const auto it = candidate_of.find(k); it != candidate_of.end()) g.cost[l] += cost_of(candidates[it->second]);
        }
        return g.cost[l];
    };
    // HOST: Unity changes a LOD group's level with the distance and culls it when it is small on screen; the custom-map path draws
    // one level for good. The first, unless the map would then pass kDrawnTriangles: the groups whose drawn level costs the most step
    // down a level, one at a time, never to a level with no mesh (a billboard) (The Courts NYC: 16,553 bushes of 8,750 triangles at
    // LOD 0 were 145 M of its 163 M; Bralunit Park and Lane: 85 elderberries of 200,000). Still past it at their last levels: the
    // groups that would look smallest from where the skating is (the spawn point, else the middle of the grindable / coping objects):
    // distance / the group's size, as Unity's screen-size cull, so far bushes go before far trees (The Courts NYC: 16,746 bushes of
    // 1,750 triangles at their last level).
    constexpr std::size_t kDrawnTriangles = 8'000'000;
    {
        std::size_t total = 0;
        for (const auto& c : candidates) if (!lod_of.count(c.key)) total += cost_of(c);
        for (auto& g : lod_groups) total += level_cost(g, 0);
        const std::size_t first = total;
        std::size_t steps = 0;
        if (total > kDrawnTriangles) {
            read_ahead_counts([](const Candidate&) { return true; }); // (the levels below are counted as the groups step down)
            std::priority_queue<std::pair<std::size_t, std::size_t>> heap; // (the group's drawn triangles, group)
            for (std::size_t i = 0; i < lod_groups.size(); ++i)
                if (lod_groups[i].levels.size() > 1 && level_cost(lod_groups[i], 0) > 0) heap.push({level_cost(lod_groups[i], 0), i});
            while (total > kDrawnTriangles && !heap.empty()) {
                const auto [now, i] = heap.top();
                heap.pop();
                auto& g = lod_groups[i];
                const std::size_t next = level_cost(g, g.level + 1);
                if (next == 0 || next >= now) continue; // (nothing drawn there, or no saving: this level stays)
                total = total - now + next;
                ++g.level;
                ++steps;
                if (g.level + 1 < g.levels.size()) heap.push({next, i});
            }
            std::size_t culled = 0;
            double reach = 0;
            if (total > kDrawnTriangles) {
                // where the skating is: the spawn points, else the grindable / coping objects (Skater XL's layers 12 and 16); the median
                std::vector<V3> at;
                for (const auto& [gf, go_info] : by_class[5]) {
                    const Ref go{gf, go_info};
                    if (tag_name(value(go)["m_Tag"].as_int()) == "SpawnPoint" && active(go.key())) at.push_back(position_of(go.key()));
                }
                if (at.empty())
                    for (const auto& c : candidates)
                        if (const auto layer = value(c.go)["m_Layer"].as_int(); layer == 12 || layer == 16) at.push_back(position_of(c.go.key()));
                if (at.empty()) for (const auto& c : candidates) if (!lod_of.count(c.key)) at.push_back(position_of(c.go.key()));
                V3 centre{};
                for (int k = 0; k < 3 && !at.empty(); ++k) {
                    std::vector<double> v;
                    for (const auto& q : at) v.push_back(q[static_cast<std::size_t>(k)]);
                    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2), v.end());
                    centre[static_cast<std::size_t>(k)] = v[v.size() / 2];
                }
                std::vector<std::pair<double, std::size_t>> far;
                for (std::size_t i = 0; i < lod_groups.size(); ++i)
                    if (level_cost(lod_groups[i], lod_groups[i].level) > 0) {
                        const V3 d = sub(lod_groups[i].at, centre);
                        far.push_back({std::sqrt(d[0] * d[0] + d[2] * d[2]) / lod_groups[i].size, i});
                    }
                std::sort(far.begin(), far.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
                for (const auto& [ratio, i] : far) {
                    if (total <= kDrawnTriangles) break;
                    total -= level_cost(lod_groups[i], lod_groups[i].level);
                    lod_groups[i].culled = true;
                    ++culled;
                    reach = ratio;
                }
            }
            say("detail: " + std::to_string(first / 1000) + " k triangles at every LOD group's first level, past the " + std::to_string(kDrawnTriangles / 1000000) +
                " M budget: " + std::to_string(steps) + " steps down" + (culled ? ", " + std::to_string(culled) + " groups left out (farther from the skating than " +
                std::to_string(static_cast<int>(reach)) + " times their size)" : std::string()) + ", " + std::to_string(total / 1000) + " k triangles");
        }
    }
    const auto lod_drawn = [&](const Key& k) { // the renderer is in no LOD group, or in its group's chosen level
        const auto it = lod_of.find(k);
        if (it == lod_of.end()) return true;
        for (const auto& [g, l] : it->second) if (!lod_groups[g].culled && lod_groups[g].level == l) return true;
        return false;
    };
    // SKATERXL_DIAG (environment): the meshes the drawn triangles come from, most first
    const bool diag = [] { char* e = nullptr; std::size_t n = 0; const bool on = _dupenv_s(&e, &n, "SKATERXL_DIAG") == 0 && e; std::free(e); return on; }();
    struct DiagMesh { std::string name; std::size_t uses = 0, triangles = 0, batched = 0, in_lod = 0; };
    std::map<Key, DiagMesh> diag_meshes;
    phase("lod budget");
    { // the read-ahead (above): the drawn renderers' meshes, and every texture their materials name
        std::vector<Ref> mesh_jobs, texture_jobs;
        std::set<Key> seen_mesh, seen_material, seen_texture;
        for (const auto& c : candidates) {
            if (!lod_drawn(c.key)) continue;
            if (c.mesh.info->class_id == kMesh && !meshes.count(c.mesh.key()) && seen_mesh.insert(c.mesh.key()).second) mesh_jobs.push_back(c.mesh);
            for (const auto& mp : c.rv["m_Materials"].items) {
                const Ref mr = resolve(*c.file, mp);
                if (!mr || mr.info->class_id != kMaterial || material_index.count(mr.key()) || !seen_material.insert(mr.key()).second) continue;
                try {
                    const Value m = mr.file->read(*mr.info);
                    for (const auto& p : m["m_SavedProperties"]["m_TexEnvs"].items) {
                        const Ref t = resolve(*mr.file, p["second"]["m_Texture"]);
                        if (t && t.info->class_id == kTexture2D && !texture_index.count(t.key()) && seen_texture.insert(t.key()).second) texture_jobs.push_back(t);
                    }
                } catch (const std::exception&) {}
            }
        }
        std::vector<ReadMesh*> mesh_out;
        std::vector<ReadTexture*> texture_out;
        for (const auto& r : mesh_jobs) mesh_out.push_back(&read_ahead_meshes[r.key()]);
        for (const auto& r : texture_jobs) texture_out.push_back(&read_ahead_textures[r.key()]);
        run_parallel(mesh_jobs.size() + texture_jobs.size(), [&](std::size_t i) {
            if (i < mesh_jobs.size()) {
                const auto& r = mesh_jobs[i];
                try { mesh_out[i]->mesh = std::make_shared<DecodedMesh>(decode_mesh(r.file->read(*r.info))); }
                catch (const std::exception& e) { mesh_out[i]->error = e.what(); }
            } else {
                const auto k = i - mesh_jobs.size();
                auto& out = *texture_out[k];
                try { out.texture = read_texture(texture_jobs[k], &out.crunched, out.stats); }
                catch (const std::exception& e) { out.error = e.what(); }
            }
        });
    }
    phase("read ahead");
    for (const auto& c : candidates) {
        if (!lod_drawn(c.key)) continue;
        const auto decoded = mesh(c.mesh);
        if (!decoded || decoded->position.empty()) continue;
        const bool batched = c.sub_count > 0;
        ++stats.renderers;
        const std::size_t before = stats.triangles;
        draw_mesh(c.file, c.rv, decoded.get(), batched ? Affine{} : object_world(c.go.key()), c.first_sub, c.sub_count, true);
        if (diag) {
            auto& d = diag_meshes[c.mesh.key()];
            if (d.name.empty()) d.name = value(c.go)["m_Name"].as_string();
            ++d.uses;
            d.triangles += stats.triangles - before;
            d.batched += batched;
            d.in_lod += lod_of.count(c.key);
        }
    }
    if (diag) {
        std::vector<std::pair<std::size_t, const DiagMesh*>> top;
        for (const auto& [k, d] : diag_meshes) top.push_back({d.triangles, &d});
        std::sort(top.begin(), top.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (std::size_t i = 0; i < top.size() && i < 25; ++i)
            say("DIAG mesh of '" + top[i].second->name + "': " + std::to_string(top[i].second->uses) + " renderers, " + std::to_string(top[i].first) +
                " triangles drawn, " + std::to_string(top[i].second->batched) + " static-batched, " + std::to_string(top[i].second->in_lod) + " in a LOD group");
    }

    if (timing) {
        std::uint64_t unused = 0;
        for (const auto& [k, t] : read_ahead_textures) unused += t.stats.texture_bytes;
        say("timing (textures " + std::to_string(static_cast<int>(texture_ms)) + " ms, meshes " + std::to_string(static_cast<int>(mesh_ms)) + " ms so far; " +
            std::to_string(read_ahead_textures.size()) + " textures (" + std::to_string(unused >> 20) + " MB) and " + std::to_string(read_ahead_meshes.size()) +
            " meshes read ahead and not used)");
    }
    read_ahead_textures.clear();
    read_ahead_meshes.clear();
    phase("drawn");
    // ---- terrains (Unity Terrain components; research/SKATERXL_MAPS.md "Terrains")
    // A TerrainData (read through its type tree): the height map (m_Heightmap: m_Heights, SInt16 0 .. 32766 over m_Resolution^2
    // samples; m_Scale = metres between samples in x / z and the full height in y), its holes (m_Holes, a byte a cell, 0 = a hole),
    // the painted layers (m_SplatDatabase: m_TerrainLayers, and the control maps m_AlphaTextures, the RGBA weights of four layers
    // each) and the trees (m_DetailDatabase: m_TreeInstances in the terrain's 0 .. 1 space, m_TreePrototypes' prefabs). The
    // samples run along x first (INFERRED; each terrain is checked against its trees, which stand on the ground, and the log says
    // which way won). The terrain stands at its object's position (Unity does not turn or scale terrains).
    struct TerrainLayerInfo { Ref diffuse; double tile[2]{15, 15}, offset[2]{0, 0}; std::array<double, 4> lo{0, 0, 0, 0}, hi{1, 1, 1, 1}; std::string name; };
    struct TerrainTree { V3 position{}; double width = 1, height = 1, rotation = 0; std::int64_t prototype = 0; };
    struct TerrainInfo {
        std::string name;
        std::uint32_t res = 0;
        V3 scale{};
        std::vector<float> h;
        std::vector<std::uint8_t> holes;
        bool transposed = false;
        std::vector<TerrainLayerInfo> layers;
        std::vector<Ref> controls;
        std::vector<TerrainTree> trees;
        std::vector<Ref> prototypes;
        float at(std::uint32_t x, std::uint32_t z) const { return transposed ? h[std::size_t(x) * res + z] : h[std::size_t(z) * res + x]; }
        bool hole(std::uint32_t x, std::uint32_t z) const {
            const std::uint32_t c = res - 1;
            return !holes.empty() && (transposed ? holes[std::size_t(x) * c + z] : holes[std::size_t(z) * c + x]) == 0;
        }
        double at_uv(double u, double v) const { // normalised height, bilinear, u / v in 0 .. 1 over the terrain
            const double x = std::clamp(u, 0.0, 1.0) * (res - 1), z = std::clamp(v, 0.0, 1.0) * (res - 1);
            const auto x0 = static_cast<std::uint32_t>(std::min<double>(std::floor(x), res - 2)), z0 = static_cast<std::uint32_t>(std::min<double>(std::floor(z), res - 2));
            const double fx = x - x0, fz = z - z0;
            return (at(x0, z0) * (1 - fx) + at(x0 + 1, z0) * fx) * (1 - fz) + (at(x0, z0 + 1) * (1 - fx) + at(x0 + 1, z0 + 1) * fx) * fz;
        }
        V3 size() const { return {scale[0] * (res - 1), scale[1], scale[2] * (res - 1)}; }
    };
    std::map<Key, std::shared_ptr<TerrainInfo>> terrain_infos;
    const auto terrain_info = [&](const Ref& data) -> std::shared_ptr<TerrainInfo> {
        if (!data || data.info->class_id != kTerrainData) return nullptr;
        if (const auto it = terrain_infos.find(data.key()); it != terrain_infos.end()) return it->second;
        std::shared_ptr<TerrainInfo> out;
        try {
            const Value d = data.file->read(*data.info);
            const auto& hm = d["m_Heightmap"];
            auto t = std::make_shared<TerrainInfo>();
            t->name = d["m_Name"].as_string();
            t->res = static_cast<std::uint32_t>(std::max<std::int64_t>(0, hm["m_Resolution"].as_int(hm["m_Width"].as_int())));
            t->scale = vec3(hm["m_Scale"], {1, 1, 1});
            const auto& raw = hm["m_Heights"];
            const std::size_t n = std::size_t{t->res} * t->res;
            if (t->res < 2 || raw.element_size != 2 || raw.bytes.size() < n * 2) {
                say("terrain '" + t->name + "': no height map it can read (resolution " + std::to_string(t->res) + ", " + std::to_string(raw.bytes.size()) + " bytes)");
                return terrain_infos[data.key()] = nullptr;
            }
            t->h.resize(n);
            for (std::size_t i = 0; i < n; ++i) {
                std::int16_t v;
                std::memcpy(&v, raw.bytes.data() + i * 2, 2);
                t->h[i] = static_cast<float>(std::clamp(v / 32766.0, 0.0, 1.0));
            }
            const auto& holes = hm["m_Holes"].bytes;
            if (holes.size() == std::size_t{t->res - 1} * (t->res - 1) && std::any_of(holes.begin(), holes.end(), [](std::uint8_t b) { return b == 0; }) &&
                std::any_of(holes.begin(), holes.end(), [](std::uint8_t b) { return b != 0; }))
                t->holes = holes;
            // layers: TerrainLayer assets (2018.3 and later), else the older SplatPrototypes
            const auto& splat = d["m_SplatDatabase"];
            for (const auto& lp : splat["m_TerrainLayers"].items) {
                TerrainLayerInfo layer;
                if (const Ref lr = resolve(*data.file, lp)) {
                    const Value l = lr.file->read(*lr.info);
                    layer.name = l["m_Name"].as_string();
                    layer.diffuse = resolve(*lr.file, l["m_DiffuseTexture"]);
                    layer.tile[0] = l["m_TileSize"]["x"].as_float(15);
                    layer.tile[1] = l["m_TileSize"]["y"].as_float(15);
                    layer.offset[0] = l["m_TileOffset"]["x"].as_float(0);
                    layer.offset[1] = l["m_TileOffset"]["y"].as_float(0);
                    const auto v4 = [](const Value& v, std::array<double, 4> f) {
                        return v.present() ? std::array<double, 4>{v["x"].as_float(f[0]), v["y"].as_float(f[1]), v["z"].as_float(f[2]), v["w"].as_float(f[3])} : f;
                    };
                    layer.lo = v4(l["m_DiffuseRemapMin"], layer.lo);
                    layer.hi = v4(l["m_DiffuseRemapMax"], layer.hi);
                }
                t->layers.push_back(std::move(layer));
            }
            if (t->layers.empty())
                for (const auto& sp : splat["m_Splats"].items) {
                    TerrainLayerInfo layer;
                    layer.diffuse = resolve(*data.file, sp["texture"]);
                    layer.tile[0] = sp["tileSize"]["x"].as_float(15);
                    layer.tile[1] = sp["tileSize"]["y"].as_float(15);
                    layer.offset[0] = sp["tileOffset"]["x"].as_float(0);
                    layer.offset[1] = sp["tileOffset"]["y"].as_float(0);
                    t->layers.push_back(std::move(layer));
                }
            for (const auto& c : splat["m_AlphaTextures"].items) t->controls.push_back(resolve(*data.file, c));
            const auto& detail = d["m_DetailDatabase"];
            for (const auto& ti : detail["m_TreeInstances"].items) {
                TerrainTree tree;
                tree.position = vec3(ti["position"]);
                tree.width = ti["widthScale"].as_float(1);
                tree.height = ti["heightScale"].as_float(1);
                tree.rotation = ti["rotation"].as_float(0);
                tree.prototype = ti["index"].as_int();
                t->trees.push_back(tree);
            }
            for (const auto& tp : detail["m_TreePrototypes"].items) t->prototypes.push_back(resolve(*data.file, tp["prefab"]));
            // which way the samples run: the trees stand on the ground (an instance's y is the normalised height under it)
            double err[2]{0, 0};
            std::size_t tested = 0;
            const std::size_t stride = std::max<std::size_t>(1, t->trees.size() / 2000);
            for (std::size_t i = 0; i < t->trees.size(); i += stride, ++tested)
                for (int k = 0; k < 2; ++k) {
                    t->transposed = k == 1;
                    err[k] += std::abs(t->at_uv(t->trees[i].position[0], t->trees[i].position[2]) - t->trees[i].position[1]);
                }
            t->transposed = tested > 0 && err[1] < err[0];
            const V3 size = t->size();
            std::string line = "terrain '" + t->name + "': " + std::to_string(t->res) + " samples a side, " + std::to_string(static_cast<int>(size[0])) + " x " +
                               std::to_string(static_cast<int>(size[2])) + " m, " + std::to_string(static_cast<int>(size[1])) + " m high" +
                               (t->holes.empty() ? "" : ", with holes") + ", " + std::to_string(t->layers.size()) + " layers (";
            for (const auto& layer : t->layers) {
                std::string format = "none";
                if (layer.diffuse) try {
                    const Value tex = layer.diffuse.file->read(*layer.diffuse.info);
                    format = std::to_string(tex["m_Width"].as_int()) + "x" + std::to_string(tex["m_Height"].as_int()) + " f" + std::to_string(tex["m_TextureFormat"].as_int());
                } catch (const std::exception&) {}
                line += "'" + layer.name + "' " + format + " tile " + std::to_string(static_cast<int>(layer.tile[0])) + "; ";
            }
            line += "), " + std::to_string(t->controls.size()) + " control maps, " + std::to_string(t->trees.size()) + " trees of " +
                    std::to_string(t->prototypes.size()) + " kinds, " + std::to_string(detail["m_DetailPrototypes"].size()) + " detail kinds";
            if (tested) line += std::string(", samples run ") + (t->transposed ? "along z" : "along x") + " (tree height error " +
                                std::to_string(err[0] / static_cast<double>(tested)) + " / " + std::to_string(err[1] / static_cast<double>(tested)) + ")";
            say(line);
            out = t;
        } catch (const std::exception& e) {
            say("terrain data " + std::to_string(data.info->path_id) + " skipped: " + e.what());
        }
        return terrain_infos[data.key()] = out;
    };
    // The grid's step in samples: cells at least 1 m across (a small terrain keeps its full 513 samples a side otherwise: 2 cm cells
    // on a 10 m mound; South Florida has 23 terrains of 250 x 333 m) and at most 512 cells a side.
    const auto terrain_step = [](const TerrainInfo& t) {
        const double spacing = std::max(1e-3, std::min(t.scale[0], t.scale[2]));
        return std::max({1u, (t.res - 1 + 511) / 512, static_cast<std::uint32_t>(1.0 / spacing)});
    };
    const auto terrain_samples = [](std::uint32_t res, std::uint32_t step) { // the sample indices of the grid, the last one included
        std::vector<std::uint32_t> at;
        for (std::uint32_t i = 0; i < res - 1; i += step) at.push_back(i);
        at.push_back(res - 1);
        return at;
    };

    // The terrain's colour: its painted layers blended by the control maps into one texture over the whole terrain (HOST: a
    // custom map draws one texture a triangle where Unity blends the layers per pixel), about 12 cm a texel, 4096 a side at most,
    // and `max_texels` at most (the map's terrains share kBakedTexels by their areas: South Florida's 23 terrains at 4096 were
    // 1.5 GB). The layers are sampled at the mip level of a baked texel's footprint, blended in linear light.
    struct CpuImage { std::uint32_t w = 0, h = 0; std::vector<std::uint8_t> rgba; };
    const auto cpu_image = [&](const Ref& r, double texels_per_sample) -> std::optional<CpuImage> {
        if (!r || r.info->class_id != kTexture2D) return std::nullopt;
        std::optional<custom_map::Texture> tex;
        try { tex = read_texture(r, nullptr, uncounted); } catch (const std::exception& e) { say("terrain texture " + std::to_string(r.info->path_id) + " skipped: " + e.what()); }
        if (!tex) return std::nullopt;
        CpuImage im;
        if (tex->original) {
            const auto& g = *tex->original;
            if (g.format == GpuTextureFormat::bc7 || g.format == GpuTextureFormat::bc6h) say("terrain texture '" + tex->name + "': no CPU decoder for its format (drawn grey)");
            std::uint32_t level = 0;
            while (level + 1 < g.levels.size() && texels_per_sample >= 2.0) { ++level; texels_per_sample /= 2; }
            im.w = g.levels[level].width;
            im.h = g.levels[level].height;
            im.rgba = decode_texture_level(g, level);
        } else {
            im.w = tex->width;
            im.h = tex->height;
            im.rgba = std::move(tex->rgba);
        }
        while (texels_per_sample >= 2.0 && im.w > 1 && im.h > 1) { // (an RGBA texture: boxed down to the footprint)
            CpuImage half;
            half.w = im.w / 2;
            half.h = im.h / 2;
            half.rgba.resize(std::size_t{half.w} * half.h * 4);
            for (std::uint32_t y = 0; y < half.h; ++y)
                for (std::uint32_t x = 0; x < half.w; ++x)
                    for (std::uint32_t c = 0; c < 4; ++c) {
                        const auto px = [&](std::uint32_t xx, std::uint32_t yy) { return im.rgba[(std::size_t{yy} * im.w + xx) * 4 + c]; };
                        half.rgba[(std::size_t{y} * half.w + x) * 4 + c] = static_cast<std::uint8_t>((px(2 * x, 2 * y) + px(2 * x + 1, 2 * y) + px(2 * x, 2 * y + 1) + px(2 * x + 1, 2 * y + 1) + 2) / 4);
                    }
            im = std::move(half);
            texels_per_sample /= 2;
        }
        if (im.rgba.size() < std::size_t{im.w} * im.h * 4 || !im.w || !im.h) return std::nullopt;
        return im;
    };
    const auto bake_terrain = [&](const TerrainInfo& t, double max_texels) -> std::int32_t {
        const V3 size = t.size();
        std::uint32_t n = 256;
        while (n < 4096 && n * 0.12 < std::max(size[0], size[2]) && 4.0 * n * n <= max_texels) n *= 2;
        struct Layer { CpuImage image; double su, sv, ou, ov; std::array<double, 4> lo, hi; };
        std::vector<Layer> layers;
        for (const auto& l : t.layers) {
            Layer out{};
            out.su = size[0] / std::max(0.01, l.tile[0]);
            out.sv = size[2] / std::max(0.01, l.tile[1]);
            out.ou = l.offset[0] / std::max(0.01, l.tile[0]);
            out.ov = l.offset[1] / std::max(0.01, l.tile[1]);
            out.lo = l.lo;
            out.hi = l.hi;
            double tex_w = 0;
            if (l.diffuse) try { tex_w = static_cast<double>(l.diffuse.file->read(*l.diffuse.info)["m_Width"].as_int()); } catch (const std::exception&) {}
            if (auto im = cpu_image(l.diffuse, tex_w * out.su / n)) out.image = std::move(*im);
            else out.image = CpuImage{1, 1, {128, 128, 128, 255}};
            layers.push_back(std::move(out));
        }
        std::vector<CpuImage> controls;
        for (const auto& c : t.controls) {
            auto im = cpu_image(c, 0.0);
            controls.push_back(im ? std::move(*im) : CpuImage{1, 1, {0, 0, 0, 0}});
        }
        if (layers.empty()) return -1;
        if (controls.empty()) controls.push_back(CpuImage{1, 1, {255, 0, 0, 0}}); // (no weights painted: the first layer everywhere)
        custom_map::Texture out;
        out.name = "terrain:" + t.name;
        out.width = out.height = n;
        out.rgba.resize(std::size_t{n} * n * 4);
        const auto row = [&](std::uint32_t j) {
            const double v = (j + 0.5) / n;
            for (std::uint32_t i = 0; i < n; ++i) {
                const double u = (i + 0.5) / n;
                double sum[3]{0, 0, 0}, total = 0;
                for (std::size_t li = 0; li < layers.size(); ++li) {
                    const auto& c = controls[std::min(li / 4, controls.size() - 1)];
                    if (li / 4 >= controls.size()) break;
                    // the control map's texel centres are at the terrain's samples (Unity's TerrainLit: uv x (size - 1) + 0.5)
                    const double cx = u * (c.w - 1), cy = v * (c.h - 1);
                    const auto cx0 = static_cast<std::uint32_t>(std::min<double>(cx, c.w - 1)), cy0 = static_cast<std::uint32_t>(std::min<double>(cy, c.h - 1));
                    const auto cx1 = std::min(cx0 + 1, c.w - 1), cy1 = std::min(cy0 + 1, c.h - 1);
                    const double fx = cx - cx0, fy = cy - cy0;
                    const auto cw = [&](std::uint32_t x, std::uint32_t y) { return c.rgba[(std::size_t{y} * c.w + x) * 4 + li % 4] / 255.0; };
                    const double w = (cw(cx0, cy0) * (1 - fx) + cw(cx1, cy0) * fx) * (1 - fy) + (cw(cx0, cy1) * (1 - fx) + cw(cx1, cy1) * fx) * fy;
                    if (w <= 0.001) continue;
                    const auto& L = layers[li];
                    const CpuImage& im = L.image;
                    // bilinear, wrapping (the layer tiles over the terrain)
                    const double x = (u * L.su + L.ou) * im.w - 0.5, y = (v * L.sv + L.ov) * im.h - 0.5;
                    const double flx = std::floor(x), fly = std::floor(y), ax = x - flx, ay = y - fly;
                    const auto wrap = [](double a, std::uint32_t m) { auto k = static_cast<long long>(a) % static_cast<long long>(m); return static_cast<std::uint32_t>(k < 0 ? k + m : k); };
                    const std::uint32_t x0 = wrap(flx, im.w), x1 = wrap(flx + 1, im.w), y0 = wrap(fly, im.h), y1 = wrap(fly + 1, im.h);
                    for (int k = 0; k < 3; ++k) {
                        const auto lin = [&](std::uint32_t xx, std::uint32_t yy) { const double s = im.rgba[(std::size_t{yy} * im.w + xx) * 4 + k] / 255.0; return s * s; };
                        double cval = (lin(x0, y0) * (1 - ax) + lin(x1, y0) * ax) * (1 - ay) + (lin(x0, y1) * (1 - ax) + lin(x1, y1) * ax) * ay;
                        cval = L.lo[k] + cval * (L.hi[k] - L.lo[k]);
                        sum[k] += w * cval;
                    }
                    total += w;
                }
                std::uint8_t* px = out.rgba.data() + (std::size_t{j} * n + i) * 4;
                for (int k = 0; k < 3; ++k) px[k] = static_cast<std::uint8_t>(std::lround(std::sqrt(std::clamp(total > 0 ? sum[k] / total : 0.25, 0.0, 1.0)) * 255.0));
                px[3] = 255;
            }
        };
        const unsigned workers = std::clamp(std::thread::hardware_concurrency(), 1u, 16u);
        std::vector<std::thread> pool;
        for (unsigned k = 0; k < workers; ++k)
            pool.emplace_back([&, k] { for (std::uint32_t j = k; j < n; j += workers) row(j); });
        for (auto& th : pool) th.join();
        stats.texture_bytes += out.rgba.size();
        file.textures.push_back(std::move(out));
        ++stats.textures;
        return static_cast<std::int32_t>(file.textures.size() - 1);
    };
    // A prefab's drawn renderers with their matrices from the prefab's root: its LOD group's first level when it has one, or with
    // `lowest` its last level drawn by mesh renderers (a SpeedTree's last level is often a billboard, which is not one).
    struct PrefabPart { const SerializedFile* file = nullptr; Value renderer; std::shared_ptr<DecodedMesh> mesh; Affine local; };
    const auto prefab_parts = [&](const Ref& root, bool lowest) {
        std::vector<PrefabPart> parts;
        if (!root || root.info->class_id != kGameObject) return parts;
        std::set<Key> wanted; // the chosen LOD level, else every renderer
        bool lod = false;
        std::function<void(const Key&)> find_lod = [&](const Key& go) {
            if (const Ref g = component_of(ref_of(go), kLODGroup)) {
                const Value lg = g.file->read(*g.info);
                std::vector<std::set<Key>> levels;
                for (const auto& level : lg["m_LODs"].items) {
                    std::set<Key> meshes;
                    for (const auto& entry : level["renderers"].items)
                        if (const Ref rr = resolve(*g.file, entry["renderer"]); rr && rr.info->class_id == kMeshRenderer) meshes.insert(rr.key());
                    if (!meshes.empty()) levels.push_back(std::move(meshes));
                }
                if (!levels.empty()) {
                    lod = true;
                    const auto& chosen = lowest ? levels.back() : levels.front();
                    wanted.insert(chosen.begin(), chosen.end());
                }
            }
            for (const auto& child : children_of(go)) find_lod(child);
        };
        find_lod(root.key());
        std::function<void(const Key&, const Affine&)> walk = [&](const Key& go, const Affine& at) {
            const Ref g = ref_of(go);
            if (!g || value(g)["m_IsActive"].as_int(1) == 0) return;
            if (const Ref r = component_of(g, kMeshRenderer); r && (!lod || wanted.count(r.key()))) {
                Value rv = r.file->read(*r.info);
                const Ref filter = component_of(g, kMeshFilter);
                if (rv["m_Enabled"].as_int(1) != 0 && rv["m_CastShadows"].as_int() != 3 && filter)
                    if (auto m = mesh(resolve(*filter.file, filter.file->read(*filter.info)["m_Mesh"])); m && !m->position.empty())
                        parts.push_back({r.file, std::move(rv), std::move(m), at});
            }
            for (const auto& child : children_of(go)) {
                const auto t = transform_of_object.find(child);
                walk(child, t == transform_of_object.end() ? at : multiply(at, trs(value(ref_of(t->second)))));
            }
        };
        walk(root.key(), Affine{}); // (the root's own place is the instance's)
        return parts;
    };
    constexpr std::size_t kTreeTriangles = 3'000'000; // the trees' share of a map (they are drawn whole, with no level of detail)
    std::size_t tree_triangles = 0;
    const auto terrain_drawn = [&](const SerializedFile* f, const Value& tv) -> std::shared_ptr<TerrainInfo> { // an enabled terrain of the scene
        if (tv["m_Enabled"].as_int(1) == 0) return nullptr;
        const Ref go = resolve(*f, tv["m_GameObject"]);
        if (!go || !active(go.key()) || value(go)["m_Layer"].as_int() == kLayerMapEditor) return nullptr;
        return terrain_info(resolve(*f, tv["m_TerrainData"]));
    };
    bool trees_lowest = false; // every terrain's trees at their lowest level of detail: their first levels would pass the budget
    constexpr double kBakedTexels = 32.0 * 1024 * 1024; // the terrains' colour textures together (128 MB, mips aside)
    double baked_area = 0;                              // the drawn terrains' area, which shares them out
    {
        std::size_t total = 0;
        for (const auto& [f, o] : by_class[6]) {
            const Value tv = f->read(*o);
            const auto t = terrain_drawn(f, tv);
            if (t && tv["m_DrawHeightmap"].as_int(1) != 0) baked_area += t->size()[0] * t->size()[2];
            if (!t || tv["m_DrawTreesAndFoliage"].as_int(1) == 0 || t->trees.empty()) continue;
            std::vector<std::size_t> tris;
            for (const auto& proto : t->prototypes) {
                std::size_t n = 0;
                for (const auto& part : prefab_parts(proto, false)) for (const auto& sm : part.mesh->submeshes) n += sm.size() / 3;
                tris.push_back(n);
            }
            for (const auto& tree : t->trees)
                if (tree.prototype >= 0 && static_cast<std::size_t>(tree.prototype) < tris.size()) total += tris[static_cast<std::size_t>(tree.prototype)];
        }
        trees_lowest = total > kTreeTriangles;
    }
    for (const auto& [f, o] : by_class[6]) {
        const Value tv = f->read(*o);
        const auto t = terrain_drawn(f, tv);
        if (!t) continue;
        const Ref go = resolve(*f, tv["m_GameObject"]);
        const V3 origin = position_of(go.key()), size = t->size();
        if (tv["m_DrawHeightmap"].as_int(1) != 0) {
            const std::uint32_t step = terrain_step(*t);
            const auto at = terrain_samples(t->res, step);
            const auto bake_began = std::chrono::steady_clock::now();
            custom_map::Material m;
            m.name = "terrain:" + t->name;
            m.albedo = bake_terrain(*t, kBakedTexels * size[0] * size[2] / std::max(1.0, baked_area));
            if (m.albedo < 0) m.colour = {0.25f, 0.3f, 0.2f, 1.f};
            m.surface = "concrete";
            m.lightmap = lightmap_slot(tv["m_LightmapIndex"].as_int(0xFFFF)); // ==== baked lighting ==== over the terrain's 0..1
            const auto& lo = tv["m_LightmapTilingOffset"];
            const std::array<double, 4> lst{lo["x"].as_float(1), lo["y"].as_float(1), lo["z"].as_float(), lo["w"].as_float()};
            const bool terrain_lit = m.lightmap >= 0;
            file.materials.push_back(std::move(m));
            material_extra.push_back({});
            const auto mi = static_cast<std::uint32_t>(file.materials.size() - 1);
            const auto base = static_cast<std::uint32_t>(file.vertices.size());
            const auto n = static_cast<std::uint32_t>(at.size());
            const double cells = t->res - 1;
            for (std::uint32_t zi = 0; zi < n; ++zi)
                for (std::uint32_t xi = 0; xi < n; ++xi) {
                    const std::uint32_t x = at[xi], z = at[zi];
                    custom_map::Vertex v{};
                    const auto p = game({origin[0] + x * t->scale[0], origin[1] + t->at(x, z) * t->scale[1], origin[2] + z * t->scale[2]});
                    std::memcpy(v.position, p.data(), sizeof v.position);
                    // the normal across the neighbouring samples (one-sided at the edges)
                    const std::uint32_t xa = at[xi ? xi - 1 : 0], xb = at[std::min(xi + 1, n - 1)], za = at[zi ? zi - 1 : 0], zb = at[std::min(zi + 1, n - 1)];
                    const double dx = (t->at(xb, z) - t->at(xa, z)) * t->scale[1] / std::max(1e-6, (xb - xa) * t->scale[0]);
                    const double dz = (t->at(x, zb) - t->at(x, za)) * t->scale[1] / std::max(1e-6, (zb - za) * t->scale[2]);
                    const auto gn = game(normalized({-dx, 1.0, -dz}));
                    std::memcpy(v.normal, gn.data(), sizeof v.normal);
                    v.uv[0] = static_cast<float>(x / cells);
                    v.uv[1] = static_cast<float>(z / cells);
                    if (terrain_lit) {
                        v.lightmap_uv[0] = static_cast<float>(x / cells * lst[0] + lst[2]);
                        v.lightmap_uv[1] = static_cast<float>(z / cells * lst[1] + lst[3]);
                        v.has_lightmap_uv = 1;
                    }
                    v.material = mi;
                    file.vertices.push_back(v);
                }
            std::size_t drawn = 0;
            for (std::uint32_t zi = 0; zi + 1 < n; ++zi)
                for (std::uint32_t xi = 0; xi + 1 < n; ++xi) {
                    if (t->hole(at[xi], at[zi])) continue;
                    const std::uint32_t i00 = base + zi * n + xi, i10 = i00 + 1, i01 = i00 + n, i11 = i01 + 1;
                    // Unity's front faces (p00, p01, p10) and (p10, p01, p11) face up; z negated, they turn round
                    file.indices.insert(file.indices.end(), {i00, i10, i01, i10, i11, i01});
                    drawn += 2;
                }
            stats.triangles += drawn;
            ++stats.terrains;
            say("terrain '" + t->name + "' drawn: " + std::to_string(drawn) + " triangles (a sample in " + std::to_string(step) + "), colour baked in " +
                std::to_string(static_cast<int>(std::chrono::duration<double>(std::chrono::steady_clock::now() - bake_began).count() * 1000)) + " ms");
        }
        if (tv["m_DrawTreesAndFoliage"].as_int(1) == 0 || t->trees.empty()) continue;
        // the trees: each instance a copy of its prototype's prefab, turned about y and scaled (width in x / z, height in y)
        // the LOD group's first level for every tree, or their lowest level when the map's trees would pass the budget
        std::vector<std::vector<PrefabPart>> kinds;
        std::vector<std::size_t> kind_triangles;
        const auto load_kinds = [&](bool lowest) {
            kinds.clear();
            kind_triangles.clear();
            for (const auto& proto : t->prototypes) {
                kinds.push_back(prefab_parts(proto, lowest));
                std::size_t tris = 0;
                for (const auto& part : kinds.back()) for (const auto& sm : part.mesh->submeshes) tris += sm.size() / 3;
                kind_triangles.push_back(tris);
            }
        };
        const bool lowest = trees_lowest;
        load_kinds(lowest);
        std::size_t placed = 0, skipped = 0;
        for (const auto& tree : t->trees) {
            if (tree.prototype < 0 || static_cast<std::size_t>(tree.prototype) >= kinds.size() || kinds[static_cast<std::size_t>(tree.prototype)].empty()) { ++skipped; continue; }
            const auto k = static_cast<std::size_t>(tree.prototype);
            if (tree_triangles + kind_triangles[k] > kTreeTriangles) { ++skipped; continue; }
            tree_triangles += kind_triangles[k];
            Affine inst;
            const double c = std::cos(tree.rotation), s = std::sin(tree.rotation);
            // Unity's rotation about +y by `rotation` radians (left handed): x' = x cos + z sin, z' = -x sin + z cos
            inst.m = {{{c * tree.width, 0, s * tree.width, origin[0] + tree.position[0] * size[0]},
                       {0, tree.height, 0, origin[1] + tree.position[1] * size[1]},
                       {-s * tree.width, 0, c * tree.width, origin[2] + tree.position[2] * size[2]}}};
            for (const auto& part : kinds[k]) draw_mesh(part.file, part.renderer, part.mesh.get(), multiply(inst, part.local), 0, 0, false);
            ++placed;
        }
        stats.terrain_trees += placed;
        say("terrain '" + t->name + "' trees: " + std::to_string(placed) + " placed" + (lowest ? " (their lowest level of detail)" : "") + (skipped ? ", " + std::to_string(skipped) + " left out (no prefab, or past " +
            std::to_string(kTreeTriangles / 1000000) + " M triangles of trees)" : std::string()));
    }

    phase("terrains");
    // ---- collision
    std::map<std::string, std::uint32_t> surface_material;
    const auto surface_index = [&](const std::string& surface) {
        if (const auto it = surface_material.find(surface); it != surface_material.end()) return it->second;
        custom_map::Material m; // collision only: no triangle draws it
        m.name = "skaterxl:surface:" + surface;
        m.surface = surface;
        m.alpha_mode = 2;
        m.colour = {1.f, 1.f, 1.f, 0.f};
        file.materials.push_back(std::move(m));
        material_extra.push_back({});
        const auto index = static_cast<std::uint32_t>(file.materials.size() - 1);
        surface_material[surface] = index;
        return index;
    };
    std::uint32_t object_id = 0;
    const auto add_triangle = [&](const V3& a, const V3& b, const V3& c, std::uint32_t mat, std::uint32_t flags = 0) {
        custom_map::CollisionTriangle t;
        t.points = {game(a), game(b), game(c)};
        t.material = mat;
        t.object = object_id;
        t.flags = flags;
        file.collision.push_back(t);
    };
    // a convex shape's triangles, each turned to face away from its centre (Unity space; game() mirrors, so the order is swapped)
    const auto add_convex = [&](const std::vector<V3>& points, const std::vector<std::array<std::uint32_t, 3>>& faces, const V3& centre, std::uint32_t mat) {
        for (const auto& fc : faces) {
            const V3 &a = points[fc[0]], &b = points[fc[1]], &c = points[fc[2]];
            const V3 n = cross(sub(b, a), sub(c, a));
            const V3 mid{(a[0] + b[0] + c[0]) / 3 - centre[0], (a[1] + b[1] + c[1]) / 3 - centre[1], (a[2] + b[2] + c[2]) / 3 - centre[2]};
            // outward in Unity space is (a, b, c) when dot > 0 with a right-handed cross; mirrored into the game it turns round
            if (dot(n, mid) >= 0) add_triangle(a, c, b, mat);
            else add_triangle(a, b, c, mat);
        }
    };
    const auto sphere_points = [](const V3& centre, double radius, double half_length, int axis, std::vector<V3>& pts, std::vector<std::array<std::uint32_t, 3>>& faces) {
        // a capsule along `axis` (a sphere when half_length is 0): rings from pole to pole
        constexpr int seg = 12, half_rings = 4;
        const double pi = 3.14159265358979323846;
        std::vector<std::vector<std::uint32_t>> rings;
        for (int hemi = 0; hemi < 2; ++hemi)
            for (int r = 0; r <= half_rings; ++r) {
                const double phi = hemi == 0 ? pi / 2 - (pi / 2) * r / half_rings : -(pi / 2) * r / half_rings; // +90 .. 0, then 0 .. -90
                if (hemi == 1 && r == 0 && half_length <= 0) continue;
                const double along = radius * std::sin(phi) + (hemi == 0 ? half_length : -half_length);
                const double ring_r = radius * std::cos(phi);
                std::vector<std::uint32_t> ring;
                const int count = ring_r < 1e-9 ? 1 : seg;
                for (int k = 0; k < count; ++k) {
                    const double th = 2 * pi * k / seg;
                    V3 local{0, 0, 0};
                    const int u = (axis + 1) % 3, v = (axis + 2) % 3;
                    local[static_cast<std::size_t>(axis)] = along;
                    local[static_cast<std::size_t>(u)] = ring_r * std::cos(th);
                    local[static_cast<std::size_t>(v)] = ring_r * std::sin(th);
                    pts.push_back({centre[0] + local[0], centre[1] + local[1], centre[2] + local[2]});
                    ring.push_back(static_cast<std::uint32_t>(pts.size() - 1));
                }
                rings.push_back(std::move(ring));
            }
        for (std::size_t i = 0; i + 1 < rings.size(); ++i) {
            const auto &a = rings[i], &b = rings[i + 1];
            for (int k = 0; k < seg; ++k) {
                const auto a0 = a[static_cast<std::size_t>(k) % a.size()], a1 = a[static_cast<std::size_t>(k + 1) % a.size()];
                const auto b0 = b[static_cast<std::size_t>(k) % b.size()], b1 = b[static_cast<std::size_t>(k + 1) % b.size()];
                if (a0 != a1) faces.push_back({a0, a1, b0});
                if (b0 != b1) faces.push_back({a1, b1, b0});
            }
        }
    };
    for (const auto& [f, o] : by_class[1]) {
        const Value c = f->read(*o);
        if (c["m_Enabled"].as_int(1) == 0 || c["m_IsTrigger"].as_int() != 0) continue;
        const Ref go = resolve(*f, c["m_GameObject"]);
        if (!go || !active(go.key())) continue;
        const Value& gv = value(go);
        const auto layer = gv["m_Layer"].as_int();
        if (layer == kLayerGrindTriggers || layer == kLayerNoCollision || layer == kLayerCopingDetection || layer == kLayerMapEditor) continue;
        std::string surface = surface_of(tag_name(gv["m_Tag"].as_int()));
        if (surface.empty()) if (const Ref pm = resolve(*f, c["m_Material"])) surface = surface_of(pm.file->read(*pm.info)["m_Name"].as_string());
        if (surface.empty()) surface = surface_of(gv["m_Name"].as_string());
        if (surface.empty()) surface = "concrete";
        const auto mat = surface_index(surface);
        const Affine w = object_world(go.key());
        ++object_id;
        ++stats.colliders;
        if (o->class_id == kMeshCollider) {
            const auto decoded = mesh(resolve(*f, c["m_Mesh"]));
            if (!decoded) continue;
            const bool turn = w.det() >= 0;
            for (const auto& tris : decoded->submeshes)
                for (std::size_t t = 0; t + 2 < tris.size(); t += 3) {
                    const V3 a = w.point(decoded->position[tris[t]]), b = w.point(decoded->position[tris[t + 1]]), cc = w.point(decoded->position[tris[t + 2]]);
                    if (turn) add_triangle(a, cc, b, mat);
                    else add_triangle(a, b, cc, mat);
                }
            continue;
        }
        const V3 centre = vec3(c["m_Center"]);
        std::vector<V3> pts;
        std::vector<std::array<std::uint32_t, 3>> faces;
        if (o->class_id == kBoxCollider) {
            const V3 s = vec3(c["m_Size"], {1, 1, 1});
            for (int k = 0; k < 8; ++k)
                pts.push_back({centre[0] + ((k & 1) ? 0.5 : -0.5) * s[0], centre[1] + ((k & 2) ? 0.5 : -0.5) * s[1], centre[2] + ((k & 4) ? 0.5 : -0.5) * s[2]});
            faces = {{0, 1, 3}, {0, 3, 2}, {4, 6, 7}, {4, 7, 5}, {0, 4, 5}, {0, 5, 1}, {2, 3, 7}, {2, 7, 6}, {0, 2, 6}, {0, 6, 4}, {1, 5, 7}, {1, 7, 3}};
        } else if (o->class_id == kSphereCollider) {
            sphere_points(centre, c["m_Radius"].as_float(0.5), 0.0, 1, pts, faces);
        } else {
            const double radius = c["m_Radius"].as_float(0.5), height = c["m_Height"].as_float(2.0);
            sphere_points(centre, radius, std::max(0.0, height / 2 - radius), static_cast<int>(std::clamp<std::int64_t>(c["m_Direction"].as_int(1), 0, 2)), pts, faces);
        }
        for (auto& p : pts) p = w.point(p);
        add_convex(pts, faces, w.point(centre), mat);
    }
    for (const auto& [f, o] : by_class[7]) { // terrain colliders: the height map's grid (as drawn: at most 512 cells a side), holes open
        const Value c = f->read(*o);
        if (c["m_Enabled"].as_int(1) == 0 || c["m_IsTrigger"].as_int() != 0) continue;
        const Ref go = resolve(*f, c["m_GameObject"]);
        if (!go || !active(go.key())) continue;
        const Value& gv = value(go);
        const auto layer = gv["m_Layer"].as_int();
        if (layer == kLayerGrindTriggers || layer == kLayerNoCollision || layer == kLayerCopingDetection || layer == kLayerMapEditor) continue;
        const auto t = terrain_info(resolve(*f, c["m_TerrainData"]));
        if (!t) continue;
        std::string surface = surface_of(tag_name(gv["m_Tag"].as_int()));
        if (surface.empty()) if (const Ref pm = resolve(*f, c["m_Material"])) surface = surface_of(pm.file->read(*pm.info)["m_Name"].as_string());
        if (surface.empty()) surface = "concrete";
        const auto mat = surface_index(surface);
        const V3 origin = position_of(go.key());
        const auto at = terrain_samples(t->res, terrain_step(*t));
        const auto point = [&](std::size_t xi, std::size_t zi) {
            return V3{origin[0] + at[xi] * t->scale[0], origin[1] + t->at(at[xi], at[zi]) * t->scale[1], origin[2] + at[zi] * t->scale[2]};
        };
        ++object_id;
        ++stats.colliders;
        for (std::size_t zi = 0; zi + 1 < at.size(); ++zi)
            for (std::size_t xi = 0; xi + 1 < at.size(); ++xi) {
                if (t->hole(at[xi], at[zi])) continue;
                const V3 p00 = point(xi, zi), p10 = point(xi + 1, zi), p01 = point(xi, zi + 1), p11 = point(xi + 1, zi + 1);
                add_triangle(p00, p10, p01, mat); // Unity's (p00, p01, p10) and (p10, p01, p11), turned round as the drawn ones
                add_triangle(p10, p11, p01, mat);
            }
    }
    stats.collision_triangles = file.collision.size();
    if (file.collision.empty()) fail("the map has no solid colliders");
    { // the respawn floor: well below the lowest solid triangle, wider than the map
        float lo[3]{INFINITY, INFINITY, INFINITY}, hi[3]{-INFINITY, -INFINITY, -INFINITY};
        for (const auto& t : file.collision)
            for (const auto& p : t.points)
                for (int k = 0; k < 3; ++k) { lo[k] = std::min(lo[k], p[k]); hi[k] = std::max(hi[k], p[k]); }
        const double y = lo[1] - 20.0, margin = 200.0;
        const double x0 = lo[0] - margin, x1 = hi[0] + margin, z0 = lo[2] - margin, z1 = hi[2] + margin;
        // (built in game space: undo game()'s z negation)
        const auto u = [&](double x, double z) { return V3{x, y, -z}; };
        ++object_id;
        const auto mat = surface_index("concrete");
        custom_map::CollisionTriangle a, b;
        a.points = {game(u(x0, z0)), game(u(x0, z1)), game(u(x1, z0))};
        b.points = {game(u(x1, z0)), game(u(x0, z1)), game(u(x1, z1))};
        for (auto* t : {&a, &b}) { t->material = mat; t->object = object_id; t->flags = 1; file.collision.push_back(*t); }
    }

    phase("collision");
    // ---- grinds
    std::set<std::vector<std::array<std::int32_t, 3>>> seen_rails;
    std::vector<std::string> rail_surface; // per file.rails entry: the surface a collision box under it gets (fit_rails_to_collision)
    // the surface a grind object's tag (Grind_Metal ...) or name says; metal when neither says (a bare grind line is mostly a bar)
    const auto rail_surface_of = [&](const Value& gv) {
        std::string s = surface_of(tag_name(gv["m_Tag"].as_int()));
        if (s.empty()) s = surface_of(gv["m_Name"].as_string());
        return s.empty() ? std::string("metal") : s;
    };
    const auto add_rail = [&](std::string name, const std::vector<V3>& unity_points, bool closed, std::string surface = "metal") {
        if (unity_points.size() < 2) return;
        custom_map::Rail rail;
        rail.name = std::move(name);
        rail.type = "rail";
        rail.closed = closed;
        std::vector<std::array<std::int32_t, 3>> key;
        for (const auto& p : unity_points) {
            const auto g = game(p);
            if (!rail.points.empty()) {
                const auto& q = rail.points.back();
                if (std::abs(q[0] - g[0]) + std::abs(q[1] - g[1]) + std::abs(q[2] - g[2]) < 1e-4f) continue;
            }
            rail.points.push_back(g);
            key.push_back({static_cast<std::int32_t>(std::lround(g[0] * 100)), static_cast<std::int32_t>(std::lround(g[1] * 100)), static_cast<std::int32_t>(std::lround(g[2] * 100))});
        }
        if (rail.points.size() < 2 || !seen_rails.insert(key).second) return;
        file.rails.push_back(std::move(rail));
        rail_surface.push_back(std::move(surface));
    };
    const auto point_children = [&](const Key& go) {
        std::vector<V3> pts;
        for (const auto& child : children_of(go)) pts.push_back(position_of(child));
        return pts;
    };
    std::map<Key, std::string> script_class;
    const auto class_of = [&](const Ref& script) -> std::string {
        if (!script) return {};
        if (const auto it = script_class.find(script.key()); it != script_class.end()) return it->second;
        std::string cls;
        try { cls = script.file->read(*script.info)["m_ClassName"].as_string(); } catch (const std::exception&) {}
        return script_class[script.key()] = cls;
    };
    // Which splines are grinds (Skater XL's Assembly-CSharp GrindTrigger.OnTriggerEnter: the board's trigger meets a collider whose
    // object's layer is Grindable 12 or Coping 16 (SkaterXL.Core LayerUtility.IsGrindable), and the grind's spline is that collider's
    // SplineComputer, else the nearest one up its parents (GetComponentInParent)). So a SplineComputer grinds when an enabled collider
    // on one of those layers sits on its object or below it; the rest (fairy lights, cables, road and mesh-generator splines) are scenery.
    const auto parent_object = [&](const Key& go) -> std::optional<Key> {
        const auto t = transform_of_object.find(go);
        if (t == transform_of_object.end()) return std::nullopt;
        const Ref tr = ref_of(t->second);
        const Ref father = resolve(*tr.file, value(tr)["m_Father"]);
        if (!father) return std::nullopt;
        const Ref parent_go = resolve(*father.file, value(father)["m_GameObject"]);
        return parent_go ? std::optional<Key>(parent_go.key()) : std::nullopt;
    };
    std::set<Key> grind_collider_below, collider_below; // objects with a grind-layer (any-layer) collider on them or below them
    for (const auto& [f, o] : by_class[1]) {
        Value c;
        try { c = f->read(*o); } catch (const std::exception&) { continue; }
        if (c["m_Enabled"].as_int(1) == 0) continue;
        const Ref go = resolve(*f, c["m_GameObject"]);
        if (!go || !active(go.key())) continue;
        const auto layer = value(go)["m_Layer"].as_int();
        const bool grind_layer = layer == kLayerGrindable || layer == kLayerCoping;
        std::optional<Key> at = go.key();
        for (int depth = 0; at && depth < 64; ++depth, at = parent_object(*at)) {
            collider_below.insert(*at);
            if (grind_layer) grind_collider_below.insert(*at);
        }
    }
    struct PendingRail { Key go; std::string name; std::vector<V3> points; bool closed; std::string surface; bool grind_spline; };
    std::vector<PendingRail> pending;             // the spline components' lines, in file order
    std::set<Key> spline_objects, grind_spline_objects; // objects with a SplineComputer / GrindSpline; with a GrindSpline that has points
    std::vector<std::pair<double, Ref>> volumes; // the post-processing Volumes on (priority, profile): the colour grade below
    for (const auto& [f, o] : by_class[2]) {
        Value mb;
        try { mb = f->read(*o); } catch (const std::exception&) { continue; }
        const std::string cls = class_of(resolve(*f, mb["m_Script"]));
        const Ref go = resolve(*f, mb["m_GameObject"]);
        if (!go) continue;
        if (cls == "Volume") { // (local ones too: the maps put their profile on a box round the park, the skating inside it)
            if (mb["m_Enabled"].as_int(1) != 0 && mb["weight"].as_float(1.0) > 0.0 && active(go.key()))
                if (const Ref profile = resolve(*f, mb["sharedProfile"])) volumes.push_back({mb["priority"].as_float(0.0), profile});
            continue;
        }
        if (cls == "SplineComputer") { // Dreamteck Splines (disabled ones too: Skater XL reads them itself)
            const auto& spline = mb["spline"];
            std::vector<V3> control, tan_in, tan_out;
            for (const auto& p : spline["points"].items) {
                control.push_back(vec3(p["position"]));
                tan_in.push_back(vec3(p["tangent"]));
                tan_out.push_back(vec3(p["tangent2"]));
            }
            if (mb["_space"].as_int() == 1) { // local space: the object's transform places it
                const Affine w = object_world(go.key());
                for (auto* list : {&control, &tan_in, &tan_out}) for (auto& p : *list) p = w.point(p);
            }
            const bool closed = spline["closed"].as_int() != 0;
            const auto type = spline["type"].as_int(3);
            std::vector<V3> pts;
            const std::size_t n = control.size();
            const auto lerp = [](const V3& a, const V3& b, double t) { return V3{a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t}; };
            const auto span_steps = [](const V3& a, const V3& b) {
                const double d = std::sqrt(dot(sub(b, a), sub(b, a)));
                return std::clamp(static_cast<int>(std::ceil(d / 0.25)), 1, 64);
            };
            if (type == 3 || n < 2) pts = control; // linear
            else {
                const std::size_t spans = closed ? n : n - 1;
                for (std::size_t i = 0; i < spans; ++i) {
                    const V3& p0 = control[i];
                    const V3& p1 = control[(i + 1) % n];
                    const int steps = span_steps(p0, p1);
                    for (int s = (i == 0 ? 0 : 1); s <= steps; ++s) {
                        const double t = static_cast<double>(s) / steps;
                        if (type == 2) { // Bezier: the handles are positions
                            const V3& c0 = tan_out[i];
                            const V3& c1 = tan_in[(i + 1) % n];
                            const V3 a = lerp(p0, c0, t), b = lerp(c0, c1, t), c = lerp(c1, p1, t);
                            pts.push_back(lerp(lerp(a, b, t), lerp(b, c, t), t));
                        } else { // Catmull-Rom (and B-spline, drawn through its points the same way)
                            const auto point_at = [&](std::ptrdiff_t k) -> const V3& {
                                const auto count = static_cast<std::ptrdiff_t>(n);
                                return control[static_cast<std::size_t>(closed ? ((k % count) + count) % count : std::clamp<std::ptrdiff_t>(k, 0, count - 1))];
                            };
                            const auto ii = static_cast<std::ptrdiff_t>(i);
                            const V3& pm = point_at(ii - 1);
                            const V3& p2 = point_at(ii + 2);
                            const double t2 = t * t, t3 = t2 * t;
                            V3 q{};
                            for (std::size_t k = 0; k < 3; ++k)
                                q[k] = 0.5 * (2 * p0[k] + (-pm[k] + p1[k]) * t + (2 * pm[k] - 5 * p0[k] + 4 * p1[k] - p2[k]) * t2 +
                                              (-pm[k] + 3 * p0[k] - 3 * p1[k] + p2[k]) * t3);
                            pts.push_back(q);
                        }
                    }
                }
            }
            static const bool rail_diag = [] { char* e = nullptr; std::size_t n = 0; const bool on = _dupenv_s(&e, &n, "SKATERXL_RAIL_DIAG") == 0 && e; std::free(e); return on; }();
            if (rail_diag) { // SKATERXL_RAIL_DIAG (environment): what each spline's object carries (layer, tag, components and their scripts' fields)
                std::string comps;
                const auto scalar = [](const Value& v) -> std::string {
                    using K = Value::Kind;
                    switch (v.kind) {
                    case K::integer: return std::to_string(v.integer);
                    case K::real: return std::to_string(v.real);
                    case K::string: return "\"" + v.text + "\"";
                    default: return {};
                    }
                };
                for (const auto& c : value(go)["m_Component"].items) {
                    const Ref comp = resolve(*f, c["component"]);
                    if (!comp) continue;
                    std::string name = "#" + std::to_string(comp.info->class_id);
                    if (comp.info->class_id == kBoxCollider || comp.info->class_id == kCapsuleCollider || comp.info->class_id == kMeshCollider || comp.info->class_id == kSphereCollider) {
                        const Value cv = comp.file->read(*comp.info);
                        const auto v3s = [](const V3& v) { return "(" + std::to_string(v[0]) + " " + std::to_string(v[1]) + " " + std::to_string(v[2]) + ")"; };
                        name += "{enabled=" + std::to_string(cv["m_Enabled"].as_int(1)) + " trigger=" + std::to_string(cv["m_IsTrigger"].as_int()) + " centre=" + v3s(vec3(cv["m_Center"])) +
                                (cv["m_Size"].present() ? " size=" + v3s(vec3(cv["m_Size"])) : std::string()) +
                                (cv["m_Radius"].present() ? " radius=" + std::to_string(cv["m_Radius"].as_float()) + " height=" + std::to_string(cv["m_Height"].as_float()) +
                                                                " dir=" + std::to_string(cv["m_Direction"].as_int()) : std::string()) + "}";
                    }
                    if (comp.info->class_id == kMonoBehaviour) {
                        try {
                            const Value other = comp.file->read(*comp.info);
                            name = "mono:" + class_of(resolve(*comp.file, other["m_Script"]));
                            std::string fields;
                            for (const auto& [field, fv] : other.fields) {
                                const std::string s = scalar(fv);
                                if (!s.empty() && field != "m_ObjectHideFlags" && field != "m_EditorHideFlags" && field != "m_Enabled" && field != "m_EditorClassIdentifier")
                                    fields += " " + field + "=" + s;
                                else if (fv.kind == Value::Kind::list) fields += " " + field + "[" + std::to_string(fv.items.size()) + "]";
                            }
                            name += "{" + fields + " }";
                        } catch (const std::exception&) {}
                    }
                    comps += name + "; ";
                }
                const Value& gv = value(go);
                {
                    const Affine w = object_world(go.key());
                    const auto v3s = [](const V3& v) { return "(" + std::to_string(v[0]) + " " + std::to_string(v[1]) + " " + std::to_string(v[2]) + ")"; };
                    std::string extra = " world origin " + v3s({w.m[0][3], w.m[1][3], w.m[2][3]}) + " x " + v3s(w.vector({1, 0, 0})) + " y " + v3s(w.vector({0, 1, 0})) + " z " +
                                        v3s(w.vector({0, 0, 1}));
                    if (!spline["points"].items.empty()) extra += " raw point0 " + v3s(vec3(spline["points"].items.front()["position"]));
                    if (!control.empty()) extra += " used point0 " + v3s(control.front());
                    const auto& ts = mb["_transformedSamples"];
                    if (!ts.items.empty()) extra += " transformed sample0 " + v3s(vec3(ts.items.front()["position"]));
                    const auto& rs = mb["_rawSamples"];
                    if (!rs.items.empty()) extra += " raw sample0 " + v3s(vec3(rs.items.front()["position"]));
                    say("RAILXFORM '" + gv["m_Name"].as_string() + "'" + extra);
                }
                say("RAIL '" + gv["m_Name"].as_string() + "' grind collider " +
                    (grind_collider_below.count(go.key()) ? "yes" : collider_below.count(go.key()) ? "other layer only" : "none") + " layer " +
                    std::to_string(gv["m_Layer"].as_int()) + " tag " + tag_name(gv["m_Tag"].as_int()) +
                    " active " + std::to_string(active(go.key()) ? 1 : 0) + " enabled " + std::to_string(mb["m_Enabled"].as_int(1)) + " space " +
                    std::to_string(mb["_space"].as_int()) + " type " + std::to_string(type) + " points " + std::to_string(control.size()) + " closed " +
                    std::to_string(closed ? 1 : 0) + " components: " + comps);
            }
            spline_objects.insert(go.key());
            // HOST: a spline whose colliders are on another layer is kept too (31 in the user's maps: "bench", "bowl", "kinked.box",
            // "Rail_bas": grinds by their names; Skater XL makes such a spline Coping when it runs along a transition and the map
            // has nothing on the Coping layer, CustomMapGrindablesCreator.SetupCoping). Only splines with no collider at all are left out.
            if (active(go.key()) && (grind_collider_below.count(go.key()) || collider_below.count(go.key())))
                pending.push_back({go.key(), value(go)["m_Name"].as_string(), std::move(pts), closed && type == 3, rail_surface_of(value(go)), false});
        } else if (cls == "GrindSpline") {
            // SkaterXL.Map's own (its SkaterXL.Map.dll): `splinePoints` {point, normal} in the object's space ARE the line (the class
            // TransformPoints them); its children are the box / capsule colliders the map tools hung on the line (GetBoxColliderFor),
            // whose positions are not the line. A SplineComputer on the same object is the editor's handle for it (DreamteckSplinesUtility).
            spline_objects.insert(go.key());
            const Affine w = object_world(go.key());
            std::vector<V3> pts;
            for (const auto& p : mb["splinePoints"].items) pts.push_back(w.point(vec3(p["point"])));
            if (pts.size() >= 2) {
                grind_spline_objects.insert(go.key());
                if (active(go.key())) pending.push_back({go.key(), value(go)["m_Name"].as_string(), std::move(pts), false, rail_surface_of(value(go)), true});
            }
            static const bool rail_diag = [] { char* e = nullptr; std::size_t n = 0; const bool on = _dupenv_s(&e, &n, "SKATERXL_RAIL_DIAG") == 0 && e; std::free(e); return on; }();
            if (rail_diag) {
                std::string kids;
                for (const auto& child : children_of(go.key())) {
                    const Ref cg = ref_of(child);
                    kids += "'" + value(cg)["m_Name"].as_string() + "'(";
                    for (const auto& c : value(cg)["m_Component"].items)
                        if (const Ref comp = resolve(*cg.file, c["component"])) kids += std::to_string(comp.info->class_id) + " ";
                    kids += ") ";
                }
                const auto& sp = mb["splinePoints"];
                std::string first;
                if (!sp.items.empty()) {
                    const V3 p = vec3(sp.items.front()["point"]), nrm = vec3(sp.items.front()["normal"]);
                    first = " first point (" + std::to_string(p[0]) + ", " + std::to_string(p[1]) + ", " + std::to_string(p[2]) + ") normal (" + std::to_string(nrm[0]) + ", " +
                            std::to_string(nrm[1]) + ", " + std::to_string(nrm[2]) + ")";
                }
                const Value& gv = value(go);
                say("GRINDSPLINE '" + gv["m_Name"].as_string() + "' layer " + std::to_string(gv["m_Layer"].as_int()) + " tag " + tag_name(gv["m_Tag"].as_int()) + " active " +
                    std::to_string(active(go.key()) ? 1 : 0) + " splinePoints " + std::to_string(sp.items.size()) + first + " material " + std::to_string(mb["material"].as_int()) +
                    " friction " + std::to_string(mb["friction"].as_float()) + " allowRollIn " + std::to_string(mb["allowRollIn"].as_int()) + " children: " + kids);
            }
        }
    }
    for (auto& r : pending) // a GrindSpline's own points over the SplineComputer that edits it
        if (r.grind_spline || !grind_spline_objects.count(r.go)) add_rail(std::move(r.name), r.points, r.closed, std::move(r.surface));
    // The older map tools' grinds: objects whose name holds "GrindSpline" under the scene's "Grinds" object, with two or more
    // children, the children being the points in order (Assembly-CSharp CustomMapGrindablesCreator.SetUpGrinds / SetupGrindFor,
    // which hangs trigger boxes from the line between them: not solid in Skater XL either).
    const auto under_grinds = [&](const Key& go) {
        std::optional<Key> at = parent_object(go);
        for (int depth = 0; at && depth < 64; ++depth, at = parent_object(*at))
            if (value(ref_of(*at))["m_Name"].as_string() == "Grinds") return active(*at);
        return false;
    };
    for (const auto& [f, o] : by_class[5]) {
        const Ref go{f, o};
        const std::string name = value(go)["m_Name"].as_string();
        if (name.find("GrindSpline") == std::string::npos || spline_objects.count(go.key()) || !active(go.key())) continue; // (a spline component says it itself)
        if (children_of(go.key()).size() < 2 || !under_grinds(go.key())) continue;
        static const bool rail_diag = [] { char* e = nullptr; std::size_t n = 0; const bool on = _dupenv_s(&e, &n, "SKATERXL_RAIL_DIAG") == 0 && e; std::free(e); return on; }();
        if (rail_diag)
            say("GRINDSPLINE-NAMED '" + value(go)["m_Name"].as_string() + "' layer " + std::to_string(value(go)["m_Layer"].as_int()) + " children " +
                std::to_string(children_of(go.key()).size()));
        add_rail(value(go)["m_Name"].as_string(), point_children(go.key()), false, rail_surface_of(value(go)));
    }
    phase("grinds");
    { // the grind lines onto their collision (fit_rails_to_collision): lines inside or just over their top faces moved onto them, bare
      // lines given a thin solid bar
        static const bool rail_diag = [] { char* e = nullptr; std::size_t n = 0; const bool on = _dupenv_s(&e, &n, "SKATERXL_RAIL_DIAG") == 0 && e; std::free(e); return on; }();
        const auto fit = fit_rails_to_collision(file, rail_surface, surface_index, object_id,
                                                rail_diag ? std::function<void(const std::string&)>(say) : std::function<void(const std::string&)>());
        if (fit.raised || fit.lowered || fit.barred)
            say("grind lines: " + std::to_string(fit.raised) + " raised onto their top faces (median " + std::to_string(static_cast<int>(std::lround(fit.median_raise * 100))) +
                " cm), " + std::to_string(fit.lowered) + " lowered onto them, " + std::to_string(fit.barred) + " given a solid bar under " +
                std::to_string(static_cast<int>(std::lround(fit.barred_length))) + " m with nothing under it");
    }
    stats.rails = file.rails.size();

    phase("grinds on the collision");
    // ---- spawns and lights
    for (const auto& [f, o] : by_class[5]) {
        const Ref go{f, o};
        const Value& gv = value(go);
        if (tag_name(gv["m_Tag"].as_int()) != "SpawnPoint" || !active(go.key())) continue;
        const Affine w = object_world(go.key());
        custom_map::Object spawn;
        spawn.name = gv["m_Name"].as_string();
        spawn.role = "spawn";
        spawn.kind = "EMPTY";
        spawn.origin = game({w.m[0][3], w.m[1][3], w.m[2][3]});
        // custom_map::Object::heading() faces along its +Y: Unity's forward (+Z) goes there, up (+Y) to z, right (+X) to x
        spawn.x = game(normalized(w.vector({1, 0, 0})));
        spawn.y = game(normalized(w.vector({0, 0, 1})));
        spawn.z = game(normalized(w.vector({0, 1, 0})));
        spawn.half = {0.5f, 0.5f, 0.5f};
        if (file.objects.empty()) spawn.props["s3_default"] = "1";
        file.objects.push_back(std::move(spawn));
        ++stats.spawns;
    }
    if (file.objects.empty() && !file.rails.empty()) {
        // No SpawnPoint (38 of the user's 99 maps, 2026-11-25): a start found here, in the game's space, where the skating is. The
        // middle of the rails' points; the flat solid faces (1 m^2 or more) nearest to it in x / z, not more than 3 m above or 4 m
        // below the rails' median height (a roof or a pit), 2.5 m from every rail (a start on one began in a grind), with 2.5 m
        // clear above it and 1 m around it (a pole or a wall) and the same floor 1.5 m around it (not the edge of a step); facing
        // the middle. (The custom-map path's own
        // rule is the retail converter's, made for the districts: on Applewood Park it stood the skater on a structure 18 m up.)
        std::vector<float> heights;
        double mx = 0, mz = 0;
        std::size_t points = 0;
        for (const auto& r : file.rails)
            for (const auto& q : r.points) { mx += q[0]; mz += q[2]; heights.push_back(q[1]); ++points; }
        mx /= static_cast<double>(points);
        mz /= static_cast<double>(points);
        std::nth_element(heights.begin(), heights.begin() + static_cast<std::ptrdiff_t>(heights.size() / 2), heights.end());
        const double rail_y = heights[heights.size() / 2];
        // the solid faces by 4 m cells of x / z (the respawn floor left out)
        constexpr double cell = 4.0;
        std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> grid;
        const auto key = [](long long gx, long long gz) { return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(gx)) << 32) | static_cast<std::uint32_t>(gz); };
        struct Flat { double x, y, z, d2; };
        std::vector<Flat> flats;
        for (std::uint32_t i = 0; i < file.collision.size(); ++i) {
            const auto& t = file.collision[i];
            if (t.flags & 1u) continue;
            double lo[2]{1e300, 1e300}, hi[2]{-1e300, -1e300};
            for (const auto& q : t.points) { lo[0] = std::min<double>(lo[0], q[0]); hi[0] = std::max<double>(hi[0], q[0]); lo[1] = std::min<double>(lo[1], q[2]); hi[1] = std::max<double>(hi[1], q[2]); }
            if ((hi[0] - lo[0]) / cell * (hi[1] - lo[1]) / cell > 4096) continue; // (a face over a whole terrain: not indexed)
            for (auto gx = static_cast<long long>(std::floor(lo[0] / cell)); gx <= static_cast<long long>(std::floor(hi[0] / cell)); ++gx)
                for (auto gz = static_cast<long long>(std::floor(lo[1] / cell)); gz <= static_cast<long long>(std::floor(hi[1] / cell)); ++gz) grid[key(gx, gz)].push_back(i);
            const V3 a{t.points[0][0], t.points[0][1], t.points[0][2]}, b{t.points[1][0], t.points[1][1], t.points[1][2]}, c{t.points[2][0], t.points[2][1], t.points[2][2]};
            const V3 n = cross(sub(b, a), sub(c, a));
            const double area2 = std::sqrt(dot(n, n));
            if (area2 < 2.0 || n[1] < 0.9 * area2) continue; // facing up (the solid side: collision is one-sided; a ceiling's top let The Courts' skater fall through)
            const double x = (a[0] + b[0] + c[0]) / 3, y = (a[1] + b[1] + c[1]) / 3, z = (a[2] + b[2] + c[2]) / 3;
            if (y > rail_y + 3.0 || y < rail_y - 4.0) continue;
            flats.push_back({x, y, z, (x - mx) * (x - mx) + (z - mz) * (z - mz)});
        }
        std::sort(flats.begin(), flats.end(), [](const Flat& p, const Flat& q) { return p.d2 < q.d2; });
        // the heights of the solid faces over (x, z): `test` is asked each one, true ends the walk
        const auto heights_at = [&](double x, double z, const std::function<bool(double)>& test) {
            const auto it = grid.find(key(static_cast<long long>(std::floor(x / cell)), static_cast<long long>(std::floor(z / cell))));
            if (it == grid.end()) return false;
            for (const auto i : it->second) {
                const auto& t = file.collision[i];
                const double ax = t.points[0][0], az = t.points[0][2];
                const double bx = t.points[1][0] - ax, bz = t.points[1][2] - az, cx = t.points[2][0] - ax, cz = t.points[2][2] - az;
                const double det = bx * cz - cx * bz;
                if (std::abs(det) < 1e-9) continue;
                const double u = ((x - ax) * cz - cx * (z - az)) / det, v = (bx * (z - az) - (x - ax) * bz) / det;
                if (u < 0 || v < 0 || u + v > 1) continue;
                if (test(t.points[0][1] + u * (t.points[1][1] - t.points[0][1]) + v * (t.points[2][1] - t.points[0][1]))) return true;
            }
            return false;
        };
        const auto clear = [&](const Flat& at) { // nothing solid from just above the floor to 2.5 m over it
            return !heights_at(at.x, at.z, [&](double y) { return y > at.y + 0.1 && y < at.y + 2.5; });
        };
        const auto floor_at = [&](const Flat& at) { // the floor goes on there at the same height
            return heights_at(at.x, at.z, [&](double y) { return std::abs(y - at.y) < 0.25; });
        };
        const auto off_rails = [&](const Flat& at) {
            for (const auto& r : file.rails)
                for (const auto& q : r.points)
                    if ((q[0] - at.x) * (q[0] - at.x) + (q[2] - at.z) * (q[2] - at.z) < 2.5 * 2.5 && std::abs(q[1] - at.y) < 3.0) return false;
            return true;
        };
        for (std::size_t k = 0; k < flats.size() && k < 2048; ++k) {
            const Flat& f0 = flats[k];
            if (!off_rails(f0) || !clear(f0) || !clear({f0.x + 1, f0.y, f0.z, 0}) || !clear({f0.x - 1, f0.y, f0.z, 0}) ||
                !clear({f0.x, f0.y, f0.z + 1, 0}) || !clear({f0.x, f0.y, f0.z - 1, 0}) || !floor_at({f0.x + 1.5, f0.y, f0.z, 0}) ||
                !floor_at({f0.x - 1.5, f0.y, f0.z, 0}) || !floor_at({f0.x, f0.y, f0.z + 1.5, 0}) || !floor_at({f0.x, f0.y, f0.z - 1.5, 0}))
                continue;
            custom_map::Object spawn;
            spawn.name = "Start";
            spawn.role = "spawn";
            spawn.kind = "EMPTY";
            spawn.origin = {static_cast<float>(flats[k].x), static_cast<float>(flats[k].y + 0.1), static_cast<float>(flats[k].z)};
            V3 forward{mx - flats[k].x, 0, mz - flats[k].z};
            forward = dot(forward, forward) < 1e-6 ? V3{0, 0, -1} : normalized(forward);
            const V3 up{0, 1, 0}, right = cross(forward, up);
            spawn.x = {static_cast<float>(right[0]), static_cast<float>(right[1]), static_cast<float>(right[2])};
            spawn.y = {static_cast<float>(forward[0]), static_cast<float>(forward[1]), static_cast<float>(forward[2])};
            spawn.z = {0.f, 1.f, 0.f};
            spawn.half = {0.5f, 0.5f, 0.5f};
            spawn.props["s3_default"] = "1";
            file.objects.push_back(std::move(spawn));
            say("no SpawnPoint: a start found at (" + std::to_string(flats[k].x) + ", " + std::to_string(flats[k].y) + ", " + std::to_string(flats[k].z) +
                "), " + std::to_string(static_cast<int>(std::sqrt(flats[k].d2))) + " m from the middle of the rails");
            break;
        }
    }
    for (const auto& [f, o] : by_class[4]) {
        const Value l = f->read(*o);
        const auto type = l["m_Type"].as_int();
        if (l["m_Enabled"].as_int(1) == 0 || (type != 0 && type != 2)) continue; // spot and point lights
        const Ref go = resolve(*f, l["m_GameObject"]);
        if (!go || !active(go.key())) continue;
        const Affine w = object_world(go.key());
        custom_map::Light light;
        light.position = game({w.m[0][3], w.m[1][3], w.m[2][3]});
        light.spot = type == 0;
        light.direction = game(normalized(w.vector({0, 0, 1})));
        light.size = static_cast<float>(std::clamp(l["m_Range"].as_float(10.0) / 10.0, 0.5, 2.0));
        file.lights.push_back(light);
        ++stats.lights;
    }

    // ==== colour grade ==== (HOST; research/SKATERXL_MAPS.md "Colour grade") the colour grading of the map's HDRP post-processing,
    // as its author set it: the Volumes' profiles in priority order (a higher one overrides), each active component's overridden
    // values (HDRP's VolumeParameter: m_OverrideState 1, m_Value). The game draws them as a colour lookup on its own image.
    {
        std::stable_sort(volumes.begin(), volumes.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        auto& g = file.grade;
        for (const auto& [priority, profile] : volumes) {
            Value pv;
            try { pv = profile.file->read(*profile.info); } catch (const std::exception&) { continue; }
            for (const auto& c : pv["components"].items) {
                const Ref cr = resolve(*profile.file, c);
                if (!cr || cr.info->class_id != kMonoBehaviour) continue;
                Value cv;
                try { cv = cr.file->read(*cr.info); } catch (const std::exception&) { continue; }
                if (cv["active"].as_int(1) == 0) continue;
                const std::string cls = class_of(resolve(*cr.file, cv["m_Script"]));
                const auto set = [&](const char* name) -> const Value* {
                    const auto& v = cv[name];
                    return v.present() && v["m_OverrideState"].as_int() != 0 ? &v["m_Value"] : nullptr;
                };
                const auto number = [&](const char* name, float& to) { if (const auto* v = set(name)) { to = static_cast<float>(v->as_float(to)); g.present = true; } };
                const auto vector4 = [&](const char* name, std::array<float, 4>& to) {
                    if (const auto* v = set(name)) {
                        to = {static_cast<float>((*v)["x"].as_float(to[0])), static_cast<float>((*v)["y"].as_float(to[1])),
                              static_cast<float>((*v)["z"].as_float(to[2])), static_cast<float>((*v)["w"].as_float(to[3]))};
                        g.present = true;
                    }
                };
                const auto colour = [&](const char* name, std::array<float, 3>& to) {
                    if (const auto* v = set(name)) {
                        to = {static_cast<float>((*v)["r"].as_float(to[0])), static_cast<float>((*v)["g"].as_float(to[1])), static_cast<float>((*v)["b"].as_float(to[2]))};
                        g.present = true;
                    }
                };
                if (cls == "ColorAdjustments") {
                    number("contrast", g.contrast);
                    number("saturation", g.saturation);
                    number("hueShift", g.hue_shift);
                    colour("colorFilter", g.colour_filter);
                } else if (cls == "WhiteBalance") {
                    number("temperature", g.temperature);
                    number("tint", g.tint);
                } else if (cls == "LiftGammaGain") {
                    vector4("lift", g.lift);
                    vector4("gamma", g.gamma);
                    vector4("gain", g.gain);
                } else if (cls == "SplitToning") {
                    g.split_toning = true;
                    colour("shadows", g.split_shadows);
                    colour("highlights", g.split_highlights);
                    number("balance", g.split_balance);
                } else if (cls == "Tonemapping") {
                    if (const auto* v = set("mode")) g.tonemapping = static_cast<int>(v->as_int(g.tonemapping));
                } else if (cls == "AmbientOcclusion") {
                    number("intensity", g.ao_intensity);
                    number("radius", g.ao_radius);
                }
            }
        }
        if (g.present)
            say("colour grade: contrast " + std::to_string(g.contrast) + ", saturation " + std::to_string(g.saturation) + ", temperature " +
                std::to_string(g.temperature) + ", tint " + std::to_string(g.tint) + ", lift w " + std::to_string(g.lift[3]) + ", gamma w " +
                std::to_string(g.gamma[3]) + ", gain w " + std::to_string(g.gain[3]) + ", filter (" + std::to_string(g.colour_filter[0]) + " " +
                std::to_string(g.colour_filter[1]) + " " + std::to_string(g.colour_filter[2]) + "), tonemapping " + std::to_string(g.tonemapping) +
                ", ambient occlusion " + std::to_string(g.ao_intensity) + " (" + std::to_string(volumes.size()) + " volumes)");
    }
    phase("spawns and lights");
    // ==== baked lighting ==== the lightmaps in use as occlusion images: decoded (BC6H, RGBAHalf or RGBAFloat), divided by the
    // map's open-sky level and stored as BC4 (one channel, the renderer reads it as grey) holding the square root (map.frag squares
    // the lightmap: occlusion = value^2). The open-sky level: the 90th percentile of the lit texels' luminance over every lightmap
    // (the open floors; walls, undersides and corners below it, bright bounce clipped to 1). Above kLightmapTexels in all, every
    // lightmap is drawn at half (a quarter ...) its size, averaging the lit texels only (the empty atlas space stays out of it).
    if (std::any_of(lightmap_texture.begin(), lightmap_texture.end(), [](std::int32_t t) { return t >= 0; })) {
        const auto bake_began = std::chrono::steady_clock::now();
        constexpr std::uint64_t kLightmapTexels = 128ull << 20; // (64 MB of BC4)
        struct Source { std::size_t index; std::int64_t format = 0; std::uint32_t w = 0, h = 0; std::vector<std::uint8_t> data; };
        std::vector<Source> sources;
        for (std::size_t i = 0; i < lightmap_texture.size(); ++i) if (lightmap_texture[i] >= 0) sources.push_back({i});
        const unsigned workers = std::max(1u, std::min(16u, std::thread::hardware_concurrency())); // (each holds one drawn lightmap: 16 MB at 2048)
        const auto parallel = [&](const std::function<void(std::size_t)>& job) {
            std::atomic<std::size_t> next{0};
            std::vector<std::thread> pool;
            for (unsigned k = 0; k < workers; ++k)
                pool.emplace_back([&] { for (std::size_t i = next++; i < sources.size(); i = next++) job(i); });
            for (auto& t : pool) t.join();
        };
        // one texel's luminance at block (bx, by), texel t (0..15); false when the format is not one this reads
        const auto block_luma = [](const Source& s, std::uint32_t bx, std::uint32_t by, float out[16]) {
            const auto luma = [](float r, float g, float b) { return 0.2126f * r + 0.7152f * g + 0.0722f * b; };
            if (s.format == 24) {
                const std::size_t at = (std::size_t{by} * ((s.w + 3) / 4) + bx) * 16;
                if (at + 16 > s.data.size()) return false;
                float rgb[16][3];
                decode_bc6h_block(s.data.data() + at, rgb);
                for (int t = 0; t < 16; ++t) out[t] = luma(rgb[t][0], rgb[t][1], rgb[t][2]);
                return true;
            }
            const std::size_t bpp = s.format == 17 ? 8 : 16; // RGBAHalf, RGBAFloat
            for (int t = 0; t < 16; ++t) {
                const std::uint32_t x = bx * 4 + static_cast<std::uint32_t>(t % 4), y = by * 4 + static_cast<std::uint32_t>(t / 4);
                out[t] = 0.f;
                if (x >= s.w || y >= s.h) continue;
                const std::size_t at = (std::size_t{y} * s.w + x) * bpp;
                if (at + bpp > s.data.size()) return false;
                float c[3];
                for (int k = 0; k < 3; ++k) {
                    if (bpp == 16) std::memcpy(&c[k], s.data.data() + at + 4 * k, 4);
                    else { // a half float
                        std::uint16_t hb;
                        std::memcpy(&hb, s.data.data() + at + 2 * k, 2);
                        const int e = (hb >> 10) & 31, mant = hb & 1023;
                        c[k] = e == 0 ? std::ldexp(static_cast<float>(mant), -24) : e == 31 ? 0.f : std::ldexp(static_cast<float>(mant + 1024), e - 25);
                    }
                }
                out[t] = luma(c[0], c[1], c[2]);
            }
            return true;
        };
        // read, and the luminance histogram from every other block (log2 in eighths, -32 .. +32)
        constexpr int kBins = 512;
        std::vector<std::uint64_t> histogram(kBins, 0);
        std::mutex histogram_lock;
        std::atomic<std::size_t> unreadable{0};
        parallel([&](std::size_t i) {
            auto& s = sources[i];
            const Ref r = lightmap_refs[s.index];
            try {
                const Value t = r.file->read(*r.info);
                s.format = t["m_TextureFormat"].as_int();
                s.w = static_cast<std::uint32_t>(t["m_Width"].as_int());
                s.h = static_cast<std::uint32_t>(t["m_Height"].as_int());
                if ((s.format != 24 && s.format != 17 && s.format != 20) || !s.w || !s.h) { ++unreadable; s.w = 0; return; }
                s.data = pixel_data(t);
            } catch (const std::exception&) { ++unreadable; s.w = 0; return; }
            std::vector<std::uint64_t> local(kBins, 0);
            float l[16];
            for (std::uint32_t by = 0; by < (s.h + 3) / 4; by += 2)
                for (std::uint32_t bx = (by / 2) % 2; bx < (s.w + 3) / 4; bx += 2) {
                    if (!block_luma(s, bx, by, l)) continue;
                    for (const float v : l)
                        if (v > 1e-9f && std::isfinite(v)) ++local[static_cast<std::size_t>(std::clamp(static_cast<int>(std::floor(std::log2(v) * 8)) + kBins / 2, 0, kBins - 1))];
                }
            std::lock_guard guard(histogram_lock);
            for (int b = 0; b < kBins; ++b) histogram[static_cast<std::size_t>(b)] += local[static_cast<std::size_t>(b)];
        });
        std::uint64_t lit = 0;
        for (const auto n : histogram) lit += n;
        double open = 1.0;
        std::uint64_t below = 0;
        for (int b = 0; b < kBins; ++b) {
            below += histogram[static_cast<std::size_t>(b)];
            if (lit && below * 10 >= lit * 9) { open = std::exp2((b - kBins / 2 + 0.5) / 8.0); break; }
        }
        std::uint64_t texels = 0;
        for (const auto& s : sources) texels += std::uint64_t{s.w} * s.h;
        std::uint32_t shrink = 1;
        while (texels / (std::uint64_t{shrink} * shrink) > kLightmapTexels && shrink < 16) shrink *= 2;
        std::atomic<std::uint64_t> stored{0};
        parallel([&](std::size_t i) {
            auto& s = sources[i];
            if (!s.w) return;
            std::uint32_t f = shrink;
            while (f > 1 && (s.w / f < 4 || s.h / f < 4)) f /= 2;
            const std::uint32_t ow = std::max(4u, s.w / f), oh = std::max(4u, s.h / f), obw = (ow + 3) / 4, obh = (oh + 3) / 4;
            auto gpu = std::make_shared<GpuTexture>();
            gpu->format = GpuTextureFormat::bc4;
            gpu->width = ow;
            gpu->height = oh;
            gpu->data.resize(std::size_t{obw} * obh * 8);
            // the occlusion at the drawn size: the lit texels' mean over each f x f square, -1 where none is lit
            std::vector<float> occ(std::size_t{ow} * oh, -1.f);
            {
                std::vector<float> sum(std::size_t{ow} * 4);
                std::vector<std::uint16_t> count(std::size_t{ow} * 4);
                float l[16];
                for (std::uint32_t oby = 0; oby < obh; ++oby) { // a band of 4 drawn rows: input block rows oby * f .. (oby + 1) * f
                    std::fill(sum.begin(), sum.end(), 0.f);
                    std::fill(count.begin(), count.end(), std::uint16_t{0});
                    const std::uint32_t first = oby * f, last = std::min((s.h + 3) / 4, (oby + 1) * f);
                    for (std::uint32_t by = first; by < last; ++by)
                        for (std::uint32_t bx = 0; bx < (s.w + 3) / 4; ++bx) {
                            if (!block_luma(s, bx, by, l)) continue;
                            for (int t = 0; t < 16; ++t) {
                                if (!(l[t] > 0.f) || !std::isfinite(l[t])) continue;
                                const std::uint32_t x = (bx * 4 + static_cast<std::uint32_t>(t % 4)) / f, y = (by * 4 + static_cast<std::uint32_t>(t / 4)) / f;
                                if (x >= ow || y < oby * 4 || y >= oby * 4 + 4) continue;
                                const std::size_t k = std::size_t{y - oby * 4} * ow + x;
                                sum[k] += l[t];
                                ++count[k];
                            }
                        }
                    for (std::uint32_t r = 0; r < 4 && oby * 4 + r < oh; ++r)
                        for (std::uint32_t x = 0; x < ow; ++x)
                            if (const std::size_t k = std::size_t{r} * ow + x; count[k])
                                occ[std::size_t{oby * 4 + r} * ow + x] = static_cast<float>(std::clamp(sum[k] / count[k] / open, 0.0, 1.0));
                }
            }
            // Texels with no light at all are the atlas's empty space, or holes the lightmapper left inside a chart (shown bright, as
            // open sky, they were blotches on shaded walls): filled from their lit neighbours, as Unity's dilation fills a chart's
            // border; what is still empty after that takes the lightmap's median.
            {
                std::vector<float> next = occ;
                for (int pass = 0; pass < 16; ++pass) {
                    bool changed = false;
                    for (std::uint32_t y = 0; y < oh; ++y)
                        for (std::uint32_t x = 0; x < ow; ++x) {
                            const std::size_t k = std::size_t{y} * ow + x;
                            if (occ[k] >= 0.f) continue;
                            float total = 0.f;
                            int n = 0;
                            const auto take = [&](std::uint32_t xx, std::uint32_t yy) { const float v = occ[std::size_t{yy} * ow + xx]; if (v >= 0.f) { total += v; ++n; } };
                            if (x > 0) take(x - 1, y);
                            if (x + 1 < ow) take(x + 1, y);
                            if (y > 0) take(x, y - 1);
                            if (y + 1 < oh) take(x, y + 1);
                            if (n) { next[k] = total / static_cast<float>(n); changed = true; }
                        }
                    if (!changed) break;
                    occ = next;
                }
                std::vector<float> lit_values;
                for (std::size_t k = 0; k < occ.size(); k += 7) if (occ[k] >= 0.f) lit_values.push_back(occ[k]);
                float median = 1.f;
                if (!lit_values.empty()) {
                    std::nth_element(lit_values.begin(), lit_values.begin() + static_cast<std::ptrdiff_t>(lit_values.size() / 2), lit_values.end());
                    median = lit_values[lit_values.size() / 2];
                }
                for (auto& v : occ) if (v < 0.f) v = median;
            }
            for (std::uint32_t oby = 0; oby < obh; ++oby) {
                for (std::uint32_t obx = 0; obx < obw; ++obx) { // BC4: the block's highest and lowest, 8 steps between
                    std::uint8_t v[16];
                    for (int t = 0; t < 16; ++t) {
                        const std::uint32_t x = std::min(obx * 4 + static_cast<std::uint32_t>(t % 4), ow - 1);
                        const std::uint32_t y = std::min(oby * 4 + static_cast<std::uint32_t>(t / 4), oh - 1);
                        v[t] = static_cast<std::uint8_t>(std::lround(std::sqrt(occ[std::size_t{y} * ow + x]) * 255.0));
                    }
                    encode_bc4_block(v, gpu->data.data() + (std::size_t{oby} * obw + obx) * 8);
                }
            }
            GpuTextureLevel level;
            level.width = ow;
            level.height = oh;
            level.offset = 0;
            level.face_size = gpu->data.size();
            gpu->levels.push_back(level);
            stored += gpu->data.size();
            auto& out = file.textures[static_cast<std::size_t>(lightmap_texture[s.index])];
            out.width = ow;
            out.height = oh;
            out.original = std::move(gpu);
            std::vector<std::uint8_t>().swap(s.data);
        });
        // a lightmap that could not be read: open everywhere
        for (const auto& s : sources)
            if (!s.w) {
                auto& out = file.textures[static_cast<std::size_t>(lightmap_texture[s.index])];
                out.width = out.height = 1;
                out.rgba = {255, 255, 255, 255};
            }
        stats.lightmaps = sources.size() - unreadable;
        stats.texture_bytes += stored;
        say("baked lighting: " + std::to_string(stats.lightmaps) + " of " + std::to_string(lightmap_refs.size()) + " lightmaps (" +
            std::to_string(texels / 1000000) + " M texels" + (shrink > 1 ? ", drawn at 1/" + std::to_string(shrink) : std::string()) + ", " +
            std::to_string(stored / (1024 * 1024)) + " MB as occlusion), open sky at " + std::to_string(open) +
            (unreadable ? ", " + std::to_string(unreadable.load()) + " not readable" : std::string()) + "; static batches " + std::to_string(batch_placed) +
            " placed already, " + std::to_string(batch_moved) + " placed here; " +
            std::to_string(static_cast<int>(std::chrono::duration<double>(std::chrono::steady_clock::now() - bake_began).count() * 1000)) + " ms");
    }

    { // the shaders the materials use (which ones a map needs is what the material mapping is judged by)
        std::map<std::string, int> used;
        for (const auto& [key, info] : shader_infos) ++used[info.name.empty() ? "?" : info.name];
        std::string line = "shaders:";
        for (const auto& [name, n] : used) line += " '" + name + "' x" + std::to_string(n) + ";";
        say(line);
    }
    if (file.vertices.empty()) fail("the map has nothing to draw");
    phase("lightmaps");
    stats.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    say(file.title + ": " + std::to_string(stats.renderers) + " renderers, " + std::to_string(stats.meshes) + " meshes, " +
        std::to_string(stats.triangles) + " triangles, " + std::to_string(stats.textures) + " textures (" +
        std::to_string(stats.texture_bytes / (1024 * 1024)) + " MB; " + std::to_string(stats.crunched) + " Crunched, " +
        std::to_string(stats.unsupported_textures) + " not drawn), " + std::to_string(stats.skipped_materials) + " materials left out, " + std::to_string(stats.colliders) + " colliders (" +
        std::to_string(stats.collision_triangles) + " triangles), " + std::to_string(stats.rails) + " rails, " + std::to_string(stats.spawns) +
        " spawns, " + std::to_string(stats.lights) + " lights, " + std::to_string(stats.terrains) + " terrains (" + std::to_string(stats.terrain_trees) +
        " trees) in " + std::to_string(static_cast<int>(stats.seconds * 1000)) + " ms");
    if (stats_out) *stats_out = stats;
    return file;
}

} // namespace skate3::assets::skaterxl
