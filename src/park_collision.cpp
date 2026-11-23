// ==== skate.Park ==== TU3's run-time terrain collision bake (skate3/park_collision.hpp). Stage order of the build 0x82876188:
// add meshes (0x82872D70), weld (0x82AC10E8), degenerate removal (0x82AC2010), coincident opposite faces (0x828755B8), edge matching
// (0x82875B20 / 0x82875CA8), [plane / underside stages 0x82874248 / 0x82873EA0: NOT ported, constants not recovered], edge bytes
// (0x82AC2438), vertex disable (0x82875200). Labels per stage in research/PARK_EDITOR.md "Collision bake".
#include "skate3/park_collision.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <map>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

namespace skate3 {
namespace {
std::uint16_t be16(std::span<const std::uint8_t> d, std::size_t at) {
    if (at + 2 > d.size()) throw std::runtime_error("park collision: mesh read past the end");
    return static_cast<std::uint16_t>((d[at] << 8) | d[at + 1]);
}
std::uint32_t be32(std::span<const std::uint8_t> d, std::size_t at) {
    if (at + 4 > d.size()) throw std::runtime_error("park collision: mesh read past the end");
    return (std::uint32_t(d[at]) << 24) | (std::uint32_t(d[at + 1]) << 16) | (std::uint32_t(d[at + 2]) << 8) | d[at + 3];
}
Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float dot(Vec3 a, Vec3 b) { return std::fma(b.z, a.z, std::fma(b.y, a.y, b.x * a.x)); } // n2.z*n1.z + (n2.x*n1.x + n2.y*n1.y)
// The fmsubs cross product of the builder (e1.y*e2.z - e1.z*e2.y, ...: one rounding for the product pair).
Vec3 cross(Vec3 a, Vec3 b) { return {std::fma(a.y, b.z, -(a.z * b.y)), std::fma(a.z, b.x, -(a.x * b.z)), std::fma(a.x, b.y, -(a.y * b.x))}; }

struct Tri {
    std::array<std::uint32_t, 3> v{};
    std::uint16_t surface = 0;
    std::uint32_t mesh = 0;
    bool dead = false;
    std::array<float, 3> val{-1.f, -1.f, -1.f};     // edge records (builder+144): value, partner
    std::array<std::int32_t, 3> nbr{-1, -1, -1};
    std::array<std::uint8_t, 3> bytes{};
    std::array<bool, 3> rest{};                     // HOST (custom maps): the edge rests on another triangle's face
};
} // namespace

float park_fuse_edge_value(Vec3 n1, Vec3 n2, Vec3 e) { // 0x82AC00A0
    const float det = e.x * (n1.y * n2.z - n2.y * n1.z) + e.z * (n1.x * n2.y - n2.x * n1.y) + e.y * (n2.x * n1.z - n1.x * n2.z);
    const float d = dot(n1, n2);
    if (det <= -0.000001f) return std::min(3.0f, 2.0f - d); // concave side
    return std::max(d, -1.0f);
}

std::uint8_t park_fuse_edge_byte(float m, bool matched) { // 0x82AC2438 -> 0x82AC2390 / 0x82AC0140
    const float x = m <= 1.0f ? m : 2.0f - m;
    float th = x >= 1.0f ? 0.0f : x <= -1.0f ? 3.14159265f : std::acos(x); // XMVectorACos (VMX polynomial: INFERRED last bits)
    if (th - 0.000066f < 0.0f) th = 0.000066f;
    const float q = th * 0.31830987f;
    int code = static_cast<int>(-2.0f * std::log2(q));                     // vlogefp sequence, truncated toward zero
    code = std::clamp(code, 0, 26);
    std::uint8_t b = static_cast<std::uint8_t>(code);
    if (m < 1.0f) b |= 0x20;              // convex
    if (m > -0.2f + 2.0f) b |= 0x1A;      // concave beyond 1.8 (OR, as the code does)
    if (!matched) b |= 0x9A;              // unmatched edge
    return b;
}

std::vector<std::uint32_t> park_fuse_weld(std::span<const Vec3> pos, float tol) {
    std::vector<std::uint32_t> map(pos.size());
    for (std::uint32_t i = 0; i < map.size(); ++i) map[i] = i;
    const float tol2 = tol * tol;
    if (pos.empty() || !(tol2 > 0.f)) return map; // no pair has d2 < tol2
    const auto d2 = [&](std::uint32_t a, std::uint32_t b) {
        const float dx = pos[a].x - pos[b].x, dy = pos[a].y - pos[b].y, dz = pos[a].z - pos[b].z;
        return std::fma(dz, dz, std::fma(dy, dy, dx * dx));
    };
    Vec3 lo = pos[0], hi = pos[0];
    for (const auto& p : pos) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; }
    const float dx = hi.x - lo.x, dy = hi.y - lo.y, dz = hi.z - lo.z, volume = dx * dy * dz;
    const float s = volume == 0.f ? 0.1f : std::max(std::pow(volume, 0.33333334f), tol * 5.0f);
    const float inv = 1.0f / s;
    const Vec3 origin{lo.x - 0.2345f * s, lo.y - 0.2345f * s, lo.z - 0.2345f * s};
    const auto bits = [](int n) { int b = 0; while (n > 0) { ++b; n >>= 1; } return b; };
    const int bx = bits(static_cast<int>(dx * inv)), by = bits(static_cast<int>(dy * inv));
    const auto cell = [&](float p, float o) { return static_cast<std::int64_t>(static_cast<int>((p - o) * inv)); };
    const auto key_of = [&](std::int64_t cx, std::int64_t cy, std::int64_t cz) { return (cz << (bx + by)) + (cy << bx) + cx; };
    // The builder's cells are its keys (two cells whose key collides are one cell, and the cube walk then visits it twice).
    std::vector<std::int64_t> key(pos.size());
    std::unordered_set<std::int64_t> keys;
    for (std::uint32_t i = 0; i < pos.size(); ++i) {
        key[i] = key_of(cell(pos[i].x, origin.x), cell(pos[i].y, origin.y), cell(pos[i].z, origin.z));
        keys.insert(key[i]);
    }
    // Every vertex's partners within tol (d2 < tol2), ascending: a pair that close is less than tol apart on each axis, so it lies in
    // neighbouring cells of a grid of 4 tol (double precision floor). Scanning a builder cell in its list order (key, then index)
    // and keeping the vertices within tol gives the same vertices in the same (ascending) order.
    struct FineKey { std::int64_t x, y, z; bool operator==(const FineKey&) const = default; };
    struct FineHash { std::size_t operator()(const FineKey& k) const {
        return std::hash<std::int64_t>{}(k.x * 73856093ll ^ k.y * 19349663ll ^ k.z * 83492791ll); } };
    const double g = 4.0 * static_cast<double>(tol);
    const auto fine = [&](const Vec3& p) {
        return FineKey{static_cast<std::int64_t>(std::floor(static_cast<double>(p.x) / g)), static_cast<std::int64_t>(std::floor(static_cast<double>(p.y) / g)),
                       static_cast<std::int64_t>(std::floor(static_cast<double>(p.z) / g))};
    };
    std::unordered_map<FineKey, std::vector<std::uint32_t>, FineHash> grid;
    grid.reserve(pos.size());
    for (std::uint32_t i = 0; i < pos.size(); ++i) grid[fine(pos[i])].push_back(i);
    std::vector<std::uint32_t> first(pos.size() + 1, 0), partners;
    for (std::uint32_t v = 0; v < pos.size(); ++v) {
        first[v] = static_cast<std::uint32_t>(partners.size());
        const auto f = fine(pos[v]);
        for (std::int64_t z = -1; z <= 1; ++z) for (std::int64_t y = -1; y <= 1; ++y) for (std::int64_t x = -1; x <= 1; ++x) {
            const auto it = grid.find(FineKey{f.x + x, f.y + y, f.z + z});
            if (it == grid.end()) continue;
            for (const auto w : it->second) if (w != v && d2(v, w) < tol2) partners.push_back(w);
        }
        std::sort(partners.begin() + first[v], partners.end());
    }
    first[pos.size()] = static_cast<std::uint32_t>(partners.size());
    // 0x82AC0CE0: per cell, each vertex takes the first earlier vertex of its cell within tol (cells are independent; ascending index
    // within a cell is the builder's list order).
    for (std::uint32_t v = 0; v < pos.size(); ++v)
        for (auto k = first[v]; k < first[v + 1]; ++k) {
            const auto w = partners[k];
            if (w >= v) break;
            if (key[w] != key[v]) continue;
            map[v] = std::min(w, map[w]);
            break;
        }
    // 0x82AC0EB8: the cells the cube pos +- tol overlaps (z, y, x ascending), each cell's vertices within tol in list order
    for (std::uint32_t v = 0; v < pos.size(); ++v) {
        if (first[v] == first[v + 1]) continue; // no partner: no update in any cell
        const auto x0 = cell(pos[v].x - tol, origin.x), x1 = cell(pos[v].x + tol, origin.x);
        const auto y0 = cell(pos[v].y - tol, origin.y), y1 = cell(pos[v].y + tol, origin.y);
        const auto z0 = cell(pos[v].z - tol, origin.z), z1 = cell(pos[v].z + tol, origin.z);
        for (auto cz = z0; cz <= z1; ++cz) for (auto cy = y0; cy <= y1; ++cy) for (auto cx = x0; cx <= x1; ++cx) {
            const auto k = key_of(cx, cy, cz);
            if (!keys.count(k)) continue;
            for (auto at = first[v]; at < first[v + 1]; ++at) {
                const auto w = partners[at];
                if (key[w] != k) continue;
                map[w] = std::min(map[w], std::min(v, map[v]));
                map[v] = std::min(map[v], std::min(w, map[w]));
            }
        }
    }
    return map;
}

namespace {
// The builder's stages after its meshes are in: weld, degenerate removal, coincident faces, edge matching, the plane and underside
// stages, edge bytes, vertex disable, output. `park`: the skate.Park's ground plane (y = 0) stage runs (a custom map has no such
// plane: its floor is ordinary geometry).
std::vector<Triangle> fuse_core(std::vector<Vec3> pos, std::vector<Tri> tris, float tol, ParkFuseStats* stats, bool park) {
    ParkFuseStats st;
    st.vertices = pos.size();

    // ---- 0x82AC10E8: weld (lowest index within tol, one pass over a cell hash) -------------------------------------------------
    const std::vector<std::uint32_t> map = park_fuse_weld(pos, tol);
    for (auto& t : tris) for (auto& v : t.v) v = map[v];
    for (std::uint32_t i = 0; i < map.size(); ++i) st.welded += map[i] != i;

    // ---- 0x82AC2010: degenerate triangles (cross^2 == 0), stable ------------------------------------------------------------------
    const auto raw_cross = [&](const Tri& t) { return cross(sub(pos[t.v[1]], pos[t.v[0]]), sub(pos[t.v[2]], pos[t.v[0]])); };
    {
        std::vector<Tri> kept;
        kept.reserve(tris.size());
        for (const auto& t : tris) {
            const auto c = raw_cross(t);
            if (std::fma(c.z, c.z, std::fma(c.y, c.y, c.x * c.x)) > 0.0f) kept.push_back(t);
            else ++st.degenerate;
        }
        tris = std::move(kept);
    }
    const auto unit_normal = [&](const Tri& t) {
        const auto c = raw_cross(t);
        const float inv = 1.0f / std::sqrt(std::fma(c.z, c.z, std::fma(c.y, c.y, c.x * c.x)));
        return Vec3{c.x * inv, c.y * inv, c.z * inv};
    };
    // vertex -> triangles, ascending (0x82AC21D8)
    std::vector<std::vector<std::uint32_t>> incident(pos.size());
    for (std::uint32_t i = 0; i < tris.size(); ++i)
        for (const auto v : tris[i].v) if (incident[v].empty() || incident[v].back() != i) incident[v].push_back(i);
    const auto index_in = [](const Tri& t, std::uint32_t v) { for (int k = 0; k < 3; ++k) if (t.v[static_cast<std::size_t>(k)] == v) return k; return -1; };

    // ---- 0x828755B8: coincident opposite-facing faces of different pieces ----------------------------------------------------------
    const auto quad_partner = [&](std::uint32_t self, std::uint32_t x, std::uint32_t y) -> std::pair<std::int64_t, std::uint32_t> {
        // 0x82875438: a live triangle of the same piece (not `self`) with the directed edge y -> x; returns it and its third vertex
        for (const auto w : incident[x]) {
            if (w == self || tris[w].dead || tris[w].mesh != tris[self].mesh) continue;
            for (std::size_t k = 0; k < 3; ++k)
                if (tris[w].v[k] == y && tris[w].v[(k + 1) % 3] == x) return {w, tris[w].v[(k + 2) % 3]};
        }
        return {-1, 0};
    };
    for (std::uint32_t t = 0; t < tris.size(); ++t) {
        if (tris[t].dead) continue;
        for (std::size_t k = 0; k < 3 && !tris[t].dead; ++k) {
            const std::size_t k1 = (k + 1) % 3;
            const auto nt = unit_normal(tris[t]);
            for (const auto u : incident[tris[t].v[k]]) {
                if (u <= t || tris[u].dead || tris[u].mesh == tris[t].mesh || tris[t].dead) continue;
                const auto nu = unit_normal(tris[u]);
                for (std::size_t j = 0; j < 3; ++j) {
                    if (!(tris[u].v[j] == tris[t].v[k] && tris[u].v[(j + 2) % 3] == tris[t].v[k1])) continue;
                    const float m = park_fuse_edge_value(nt, nu, sub(pos[tris[t].v[k1]], pos[tris[t].v[k]]));
                    if (!(m > 2.99f || m < -0.99f)) continue;
                    const auto t_third = tris[t].v[(k1 + 1) % 3], u_third = tris[u].v[(j + 1) % 3];
                    if (t_third == u_third) { tris[t].dead = tris[u].dead = true; st.coincident += 2; break; }
                    // the same quad twice (INFERRED reading of the 0x82875A4C compare): t + w1 and u + w2 cover the same four corners
                    const auto [w1, third1] = quad_partner(t, tris[t].v[k1], t_third);
                    const auto [w2, third2] = quad_partner(u, tris[u].v[j], u_third);
                    if (w1 >= 0 && w2 >= 0 && third1 == u_third && third2 == t_third) {
                        tris[t].dead = tris[u].dead = tris[static_cast<std::size_t>(w1)].dead = tris[static_cast<std::size_t>(w2)].dead = true;
                        st.coincident += 4;
                        break;
                    }
                }
            }
        }
    }

    // ---- 0x82875B20 / 0x82875CA8: edge matching (welded ids, reversed direction, the largest edge value wins) ------------------------
    std::vector<Vec3> normals(tris.size());
    for (std::uint32_t i = 0; i < tris.size(); ++i) if (!tris[i].dead) normals[i] = unit_normal(tris[i]);
    const auto unlink = [&](std::int32_t x, std::uint32_t partner) {
        auto& r = tris[static_cast<std::size_t>(x)];
        for (std::size_t s = 0; s < 3; ++s) if (r.nbr[s] == static_cast<std::int32_t>(partner)) { r.nbr[s] = -1; r.val[s] = 1.0f; }
    };
    for (std::uint32_t a = 0; a < tris.size(); ++a) {
        if (tris[a].dead) continue;
        for (std::size_t e = 0; e < 3; ++e) {
            for (const auto b : incident[tris[a].v[e]]) {
                if (b >= a || tris[b].dead) continue;
                auto& A = tris[a];
                auto& B = tris[b];
                const float m = park_fuse_edge_value(normals[a], normals[b], sub(pos[A.v[(e + 1) % 3]], pos[A.v[e]]));
                int jb = -1;
                for (int k = 0; k < 3; ++k)
                    if (B.v[static_cast<std::size_t>(k)] == A.v[e] && B.v[static_cast<std::size_t>((k + 2) % 3)] == A.v[(e + 1) % 3]) { jb = (k + 2) % 3; break; }
                if (jb < 0) continue;
                const auto j = static_cast<std::size_t>(jb);
                const auto link = [&] { A.nbr[e] = static_cast<std::int32_t>(b); B.nbr[j] = static_cast<std::int32_t>(a); A.val[e] = B.val[j] = m; };
                const std::int32_t pa = A.nbr[e], pb = B.nbr[j];
                if (pa == -1 && pb == -1) link();
                else if (pa == -1) { if (m > B.val[j]) { link(); unlink(pb, b); } }
                else if (pb == -1) { if (m > A.val[e]) { link(); unlink(pa, a); } }
                else if (static_cast<std::int32_t>(a) != pb && static_cast<std::int32_t>(b) != pa && m > A.val[e] && m > B.val[j]) {
                    unlink(pa, a); unlink(pb, b); link();
                }
            }
        }
    }

    // ---- HOST (custom maps only, not TU3): resting edges. A map made in a modelling program has edges the builder cannot match: a
    // ramp standing on the floor without sharing its vertices, a wall on a floor tile, floor tiles that meet in a T. Such an edge
    // lies in the face of another triangle. It takes that face as its neighbour (the builder's edge value against the face's
    // normal; the flattest face wins, as in the edge matching), so the corner between the ramp and the floor is the interior edge
    // it looks like instead of an open boundary for the wheels to catch on.
    if (!park) {
        struct Cell { std::int64_t x, y, z; bool operator==(const Cell&) const = default; };
        struct CellHash { std::size_t operator()(const Cell& c) const { return std::hash<std::int64_t>{}(c.x * 73856093ll ^ c.y * 19349663ll ^ c.z * 83492791ll); } };
        constexpr float cell = 2.0f, plane_tol = 0.01f, slack = 0.002f;
        const auto cell_of = [&](float v) { return static_cast<std::int64_t>(std::floor(v / cell)); };
        std::unordered_map<Cell, std::vector<std::uint32_t>, CellHash> grid;
        for (std::uint32_t c = 0; c < tris.size(); ++c) {
            if (tris[c].dead) continue;
            Vec3 lo = pos[tris[c].v[0]], hi = lo;
            for (const auto v : tris[c].v) {
                lo = {std::min(lo.x, pos[v].x), std::min(lo.y, pos[v].y), std::min(lo.z, pos[v].z)};
                hi = {std::max(hi.x, pos[v].x), std::max(hi.y, pos[v].y), std::max(hi.z, pos[v].z)};
            }
            for (auto z = cell_of(lo.z - plane_tol); z <= cell_of(hi.z + plane_tol); ++z)
                for (auto y = cell_of(lo.y - plane_tol); y <= cell_of(hi.y + plane_tol); ++y)
                    for (auto x = cell_of(lo.x - plane_tol); x <= cell_of(hi.x + plane_tol); ++x) grid[Cell{x, y, z}].push_back(c);
        }
        for (std::uint32_t t = 0; t < tris.size(); ++t) {
            if (tris[t].dead) continue;
            for (std::size_t k = 0; k < 3; ++k) {
                if (tris[t].nbr[k] != -1) continue;
                const Vec3 a = pos[tris[t].v[k]], b = pos[tris[t].v[(k + 1) % 3]];
                const Vec3 mid{(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f};
                const auto at = grid.find(Cell{cell_of(mid.x), cell_of(mid.y), cell_of(mid.z)});
                if (at == grid.end()) continue;
                bool found = false;
                float best = 0.f;
                for (const auto c : at->second) {
                    if (c == t) continue;
                    const Vec3 n = normals[c], p0 = pos[tris[c].v[0]];
                    if (std::fabs(dot(n, sub(a, p0))) > plane_tol || std::fabs(dot(n, sub(b, p0))) > plane_tol) continue; // the edge is in the face's plane
                    // ... and its middle is inside the face (a little slack, so an edge along the face's border counts)
                    const Vec3 e0 = sub(pos[tris[c].v[1]], p0), e1 = sub(pos[tris[c].v[2]], p0), d = sub(mid, p0);
                    const float d00 = dot(e0, e0), d01 = dot(e0, e1), d11 = dot(e1, e1), d20 = dot(d, e0), d21 = dot(d, e1);
                    const float den = d00 * d11 - d01 * d01;
                    if (!(std::fabs(den) > 1e-12f)) continue;
                    const float v = (d11 * d20 - d01 * d21) / den, w = (d00 * d21 - d01 * d20) / den;
                    if (v < -slack || w < -slack || v + w > 1.0f + slack) continue;
                    const float m = park_fuse_edge_value(normals[t], n, sub(b, a));
                    if (!found || m > best) { best = m; found = true; }
                }
                if (found) { tris[t].val[k] = best; tris[t].rest[k] = true; ++st.resting_edges; }
            }
        }
    }

    // ---- 0x82874070 refit: an edge re-evaluated against a plane normal in place of this triangle's -----------------------------------
    const auto refit_edge = [&](std::uint32_t t, std::size_t k, std::int32_t nb_signed, Vec3 plane_n) {
        const auto nb = static_cast<std::size_t>(nb_signed);
        const Vec3 nn = unit_normal(tris[nb]);
        const Vec3 e = sub(pos[tris[t].v[(k + 1) % 3]], pos[tris[t].v[k]]);
        const float m = park_fuse_edge_value(plane_n, nn, e);
        for (std::size_t s = 0; s < 3; ++s)
            if (tris[nb].nbr[s] == static_cast<std::int32_t>(t)) { tris[nb].val[s] = m; break; }
        tris[t].val[k] = tris[t].val[k] + m;
    };
    // ctx = *(Simulation + 0x128), built in Simulation::InitWorkspace 0x8285B780 (RECOVERED values)
    constexpr float ctx1 = 0.05f, ctx2 = 0.01f, ctx3 = 0.1f, ctx4 = 0.005f;
    // ---- 0x82874248 plane stage: a skate.Park has the one default plane (0x827765C0: n = (0, 1, 0), d = 0, no box) --------------------
    if (park) {
        const Vec3 plane{0.f, 1.f, 0.f};
        const float d = 0.f;
        for (std::uint32_t t = 0; t < tris.size(); ++t) {
            if (tris[t].dead) continue;
            const Vec3 n = unit_normal(tris[t]);
            const float dev = std::max({std::fabs(-n.x - plane.x), std::fabs(-n.y - plane.y), std::fabs(-n.z - plane.z)});
            if (dev > ctx2) continue;                                                     // faces straight down
            if (std::fabs(dot(plane, pos[tris[t].v[1]]) - d) > ctx1) continue;            // its v1 on the ground plane
            for (std::size_t k = 0; k < 3; ++k)
                if (tris[t].nbr[k] != -1 && tris[t].val[k] < ctx3) refit_edge(t, k, tris[t].nbr[k], plane);
        }
    }
    // ---- 0x82873EA0 / 0x82890E20 underside stage: raised downward faces resting on another piece's floor -----------------------------
    {
        struct Floor { float y0; std::uint32_t tri; };
        std::vector<Floor> floors; // up-facing (0x828739F0: |1 - n.y| <= 0.01), sorted by their v0 height (the grid is only an accelerator)
        for (std::uint32_t c = 0; c < tris.size(); ++c)
            if (!tris[c].dead && !(std::fabs(1.0f - unit_normal(tris[c]).y) > ctx2)) floors.push_back({pos[tris[c].v[0]].y, c});
        std::sort(floors.begin(), floors.end(), [](const Floor& a, const Floor& b) { return a.y0 < b.y0 || (a.y0 == b.y0 && a.tri < b.tri); });
        const auto floor_hit = [&](std::uint32_t t, Vec3 a, Vec3 b, std::uint32_t c) { // 0x828734A8: 2-D separating axes in XZ
            if (tris[t].mesh == tris[c].mesh) return false;
            if (std::fabs(pos[tris[c].v[0]].y - a.y) > ctx4) return false;
            const std::array<std::array<float, 2>, 3> tri{{{pos[tris[c].v[0]].x, pos[tris[c].v[0]].z}, {pos[tris[c].v[1]].x, pos[tris[c].v[1]].z},
                                                             {pos[tris[c].v[2]].x, pos[tris[c].v[2]].z}}};
            const std::array<std::array<float, 2>, 2> seg{{{a.x, a.z}, {b.x, b.z}}};
            const auto axis_of = [](std::array<float, 2> p, std::array<float, 2> q) {
                const float dx = q[0] - p[0], dz = q[1] - p[1], l2 = dx * dx + dz * dz;
                if (!(l2 > 0.f)) return std::array<float, 2>{0.f, 0.f};
                const float r = 1.0f / std::sqrt(l2);
                return std::array<float, 2>{dz * r, -dx * r}; // the edge turned 90 degrees
            };
            const std::array<std::array<float, 2>, 4> axes{axis_of(tri[0], tri[1]), axis_of(tri[1], tri[2]), axis_of(tri[2], tri[0]), axis_of(seg[0], seg[1])};
            float sep_max = -3.4028235e38f;
            for (const auto& ax : axes) {
                float tlo = 3.4028235e38f, thi = -3.4028235e38f, slo = 3.4028235e38f, shi = -3.4028235e38f;
                for (const auto& p : tri) { const float v = p[0] * ax[0] + p[1] * ax[1]; tlo = std::min(tlo, v); thi = std::max(thi, v); }
                for (const auto& p : seg) { const float v = p[0] * ax[0] + p[1] * ax[1]; slo = std::min(slo, v); shi = std::max(shi, v); }
                sep_max = std::max(sep_max, std::max(tlo - shi, slo - thi));
            }
            return !(sep_max > 0.0f);
        };
        const Vec3 up{0.f, 1.f, 0.f};
        for (std::uint32_t t = 0; t < tris.size(); ++t) {
            if (tris[t].dead) continue;
            const Vec3 n = unit_normal(tris[t]);
            if (std::fabs(-1.0f - n.y) > ctx2) continue;                 // downward facing only
            if (park && !(std::fabs(pos[tris[t].v[0]].y) > ctx1)) continue; // ground level: the plane stage's job
            for (std::size_t k = 0; k < 3; ++k) {
                const auto nb = tris[t].nbr[k];
                if (nb == -1 || !(tris[t].val[k] < -ctx3)) continue;
                const Vec3 a = pos[tris[t].v[k]], b = pos[tris[t].v[(k + 1) % 3]];
                // 0x828736A8 floor_under: candidates within ctx4 of A.y (exact pre-filter of floor_hit's height test)
                auto it = std::lower_bound(floors.begin(), floors.end(), a.y - ctx4 - 1e-6f, [](const Floor& f, float y) { return f.y0 < y; });
                bool hit = false;
                for (; it != floors.end() && it->y0 <= a.y + ctx4 + 1e-6f && !hit; ++it) hit = floor_hit(t, a, b, it->tri);
                if (hit) refit_edge(t, k, nb, up);
            }
        }
    }

    // ---- 0x82AC2438: edge bytes ---------------------------------------------------------------------------------------------------
    for (auto& t : tris) {
        if (t.dead) continue;
        for (std::size_t k = 0; k < 3; ++k) {
            const bool matched = t.nbr[k] != -1 || t.rest[k];
            t.bytes[k] = park_fuse_edge_byte(t.val[k], matched);
            (matched ? st.matched_edges : st.unmatched_edges) += 1;
        }
    }

    // ---- 0x82875200: vertex disable (flat fan, or a neighbour vertex on the front side of the first triangle) ----------------------
    const auto normalize = [](Vec3 v) { const float l = std::sqrt(std::fma(v.z, v.z, std::fma(v.y, v.y, v.x * v.x))); return l > 0.f ? Vec3{v.x / l, v.y / l, v.z / l} : v; };
    const auto add = [](Vec3 a, Vec3 b) { return Vec3{a.x + b.x, a.y + b.y, a.z + b.z}; };
    for (std::uint32_t v = 0; v < pos.size(); ++v) {
        std::vector<std::uint32_t> fan;
        for (const auto t : incident[v]) if (!tris[t].dead) fan.push_back(t);
        if (fan.empty()) continue;
        const auto n0 = normals[fan[0]];
        bool flat = true; // 0x828746A8
        for (std::size_t i = 1; i < fan.size() && flat; ++i) flat = std::fabs(dot(n0, normals[fan[i]]) - 1.0f) <= 0.01f;
        bool disable = flat;
        if (!disable) { // 0x82874DC8 enclosed
            const auto neighbours = [&](const Tri& t) { const int k = index_in(t, v); return std::pair{pos[t.v[static_cast<std::size_t>((k + 1) % 3)]], pos[t.v[static_cast<std::size_t>((k + 2) % 3)]]}; };
            const Vec3 V = pos[v];
            auto [a0, b0] = neighbours(tris[fan[0]]);
            Vec3 P = normalize(sub(V, a0)), Q = normalize(sub(V, b0));
            for (std::size_t i = 1; i < fan.size() && !disable; ++i) {
                const auto [a, b] = neighbours(tris[fan[i]]);
                for (const Vec3 R : {normalize(sub(V, a)), normalize(sub(V, b))}) {
                    const float d = dot(R, n0);
                    if (std::fabs(d) <= 0.05f) {
                        const float c = dot(P, Q), K = 0.05f; // 0x82874CD0 wedge
                        if (dot(add(P, Q), R) <= 0.f && -dot(R, P) >= c - K && -dot(R, Q) >= c - K) { disable = true; break; }
                        const float pr = dot(P, R), qr = dot(Q, R);
                        if (qr > pr && c > pr) Q = R; else if (c > qr) P = R;
                    } else if (0.15f > d) { disable = true; break; }
                }
            }
        }
        if (disable) for (const auto t : fan) tris[t].bytes[static_cast<std::size_t>(index_in(tris[t], v))] |= 0x40;
    }

    // ---- output: one-sided triangles with edge bytes and surfaces (unit 0xA1; group 0) ------------------------------------------------
    std::vector<Triangle> out;
    for (const auto& t : tris) {
        if (t.dead) continue;
        Triangle o;
        for (std::size_t k = 0; k < 3; ++k) { o.points[k] = pos[t.v[k]]; o.edges[k] = t.bytes[k]; }
        o.has_edges = true;
        o.has_surface = true; // 0xA1: the builder clears 0x80 only for its 32-bit 0x10101010 default, never equal to a 16-bit id
        o.surface = t.surface;
        o.one_sided = true;
        o.mesh = 0; o.cluster = 0; o.unit = static_cast<std::uint32_t>(out.size());
        out.push_back(o);
    }
    st.triangles = out.size();
    if (stats) *stats = st;
    return out;
}
} // namespace

std::vector<Triangle> fuse_park_collision(std::span<const ParkFusePiece> pieces, float tol, ParkFuseStats* stats) {
    // ---- 0x82872D70: append every cluster's vertices (transformed) and triangle units -------------------------------------------
    std::vector<Vec3> pos;
    std::vector<Tri> tris;
    for (std::uint32_t mesh_index = 0; mesh_index < pieces.size(); ++mesh_index) {
        const auto data = pieces[mesh_index].clustered_mesh;
        const auto& r = pieces[mesh_index].rows;
        if (data.size() < 96) throw std::runtime_error("park collision: short ClusteredMesh");
        const auto table = be32(data, 52), count = be32(data, 64);
        const float granularity = std::bit_cast<float>(be32(data, 56));
        const std::uint8_t group_width = data[62], surface_width = data[63];
        for (std::uint32_t c = 0; c < count; ++c) {
            const auto cl = be32(data, table + 4 * c);
            const auto cluster = data.subspan(cl);
            const std::uint32_t base = static_cast<std::uint32_t>(pos.size());
            const std::uint8_t nv = cluster[10], comp = cluster[12];
            for (std::uint32_t j = 0; j < nv; ++j) {
                std::array<float, 3> p{};
                for (std::size_t a = 0; a < 3; ++a) {
                    switch (comp) {
                    case 0: p[a] = std::bit_cast<float>(be32(cluster, 16 + 16 * j + 4 * a)); break;
                    case 1: p[a] = decode_offset_vertex(std::bit_cast<std::int32_t>(be32(cluster, 16 + 4 * a)), be16(cluster, 28 + 6 * j + 2 * a), granularity); break;
                    case 2: p[a] = static_cast<float>(std::bit_cast<std::int32_t>(be32(cluster, 16 + 12 * j + 4 * a))) * granularity; break;
                    default: throw std::runtime_error("park collision: unknown vertex compression");
                    }
                }
                // vmaddfp chain: ((row0 * x + row3) + row1 * y) + row2 * z
                std::array<float, 3> w{};
                for (std::size_t a = 0; a < 3; ++a) w[a] = std::fma(r[2][a], p[2], std::fma(r[1][a], p[1], std::fma(r[0][a], p[0], r[3][a])));
                pos.push_back({w[0], w[1], w[2]});
            }
            const std::size_t unit_start = (std::size_t(be16(cluster, 4)) + 1) * 16;
            const std::uint16_t unit_count = be16(cluster, 0);
            std::size_t at = unit_start;
            for (std::uint16_t u = 0; u < unit_count; ++u) {
                if (at >= cluster.size()) throw std::runtime_error("park collision: unit past the cluster");
                const std::uint8_t flags = cluster[at++];
                if ((flags & 15) != 1 || (flags & 0x10)) throw std::runtime_error("park collision: unsupported unit (expected triangle units)");
                Tri t;
                for (auto& v : t.v) { const std::uint8_t local = cluster[at++]; if (local >= nv) throw std::runtime_error("park collision: vertex id"); v = base + local; }
                if (flags & 0x20) at += 3;                 // the source edge bytes are not copied (rebuilt below)
                if (flags & 0x40) at += group_width;       // group ids are dropped (groupIDSize 0)
                if (flags & 0x80) { t.surface = surface_width == 1 ? cluster[at] : static_cast<std::uint16_t>(cluster[at] | (cluster[at + 1] << 8)); at += surface_width; }
                t.mesh = mesh_index;
                tris.push_back(t);
            }
        }
    }
    return fuse_core(std::move(pos), std::move(tris), tol, stats, true);
}

std::vector<Triangle> bake_world_collision(std::span<const WorldBakeTriangle> triangles, float tol, ParkFuseStats* stats) {
    std::vector<Vec3> pos;
    std::vector<Tri> tris;
    pos.reserve(triangles.size() * 3);
    tris.reserve(triangles.size());
    for (const auto& in : triangles) {
        Tri t;
        for (std::size_t k = 0; k < 3; ++k) { t.v[k] = static_cast<std::uint32_t>(pos.size()); pos.push_back(in.points[k]); }
        t.surface = in.surface;
        t.mesh = in.mesh;
        tris.push_back(t);
    }
    return fuse_core(std::move(pos), std::move(tris), tol, stats, false);
}

} // namespace skate3
