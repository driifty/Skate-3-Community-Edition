// ==== skate.Park ==== the run-time park collision bake (src/park_collision.cpp): edge byte encoding and the seam between two
// pieces (research/park_editor/collision_bake.md). Synthetic ClusteredMesh blobs in the RenderWare layout the decoder reads.
#include "skate3/park_collision.hpp"
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <algorithm>
#include <vector>

using namespace skate3;

namespace {
void put16(std::vector<std::uint8_t>& b, std::size_t at, std::uint16_t v) { b[at] = static_cast<std::uint8_t>(v >> 8); b[at + 1] = static_cast<std::uint8_t>(v); }
void put32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) { for (int k = 0; k < 4; ++k) b[at + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(v >> (24 - 8 * k)); }
// A unit box [0,1]^3 as one cluster: 8 vertices (compression 0), 12 outward-wound triangle units (0xA1 + edge bytes 0x62 + surface 7).
std::vector<std::uint8_t> box_mesh() {
    const std::array<std::array<float, 3>, 8> v{{{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}, {0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}}};
    const std::array<std::array<int, 3>, 12> t{{{0, 2, 1}, {0, 3, 2}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4}, {3, 7, 6}, {3, 6, 2}, {0, 4, 7}, {0, 7, 3}, {1, 2, 6}, {1, 6, 5}}};
    const std::size_t unit_bytes = 12 * (1 + 3 + 3 + 2), cluster_size = 16 * (8 + 1) + unit_bytes;
    std::vector<std::uint8_t> m(96 + 4 + cluster_size, 0);
    put32(m, 40, 12); put32(m, 52, 96); put32(m, 56, std::bit_cast<std::uint32_t>(0.001f)); m[62] = 0; m[63] = 2; put32(m, 64, 1);
    put32(m, 80, static_cast<std::uint32_t>(m.size())); put16(m, 60, 16);
    put32(m, 96, 100);
    const std::size_t c = 100;
    put16(m, c + 0, 12); put16(m, c + 2, static_cast<std::uint16_t>(unit_bytes)); put16(m, c + 4, 8); put16(m, c + 6, 8);
    put16(m, c + 8, static_cast<std::uint16_t>(cluster_size)); m[c + 10] = 8; m[c + 12] = 0;
    for (std::size_t i = 0; i < 8; ++i) for (std::size_t k = 0; k < 3; ++k) put32(m, c + 16 + 16 * i + 4 * k, std::bit_cast<std::uint32_t>(v[i][k]));
    std::size_t at = c + 16 * 9;
    for (const auto& tri : t) {
        m[at++] = 0xA1;
        for (const int i : tri) m[at++] = static_cast<std::uint8_t>(i);
        for (int k = 0; k < 3; ++k) m[at++] = 0x62; // a piece's own boundary byte: the bake must not reuse it
        m[at++] = 7; m[at++] = 0;
    }
    return m;
}
void expect(bool ok, const std::string& what) { if (!ok) throw std::runtime_error(what); }
// The weld as the bake ran it before park_fuse_weld (the O(n^2) scan of each cell, kept verbatim as the reference).
std::vector<std::uint32_t> reference_weld(const std::vector<Vec3>& pos, float tol) {
    const float tol2 = tol * tol;
    const auto d2 = [&](std::uint32_t a, std::uint32_t b) {
        const float dx = pos[a].x - pos[b].x, dy = pos[a].y - pos[b].y, dz = pos[a].z - pos[b].z;
        return std::fma(dz, dz, std::fma(dy, dy, dx * dx));
    };
    std::vector<std::uint32_t> map(pos.size());
    for (std::uint32_t i = 0; i < map.size(); ++i) map[i] = i;
    if (!pos.empty()) {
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
        std::vector<std::pair<std::int64_t, std::uint32_t>> list(pos.size());
        for (std::uint32_t i = 0; i < pos.size(); ++i) list[i] = {key_of(cell(pos[i].x, origin.x), cell(pos[i].y, origin.y), cell(pos[i].z, origin.z)), i};
        std::sort(list.begin(), list.end());
        std::unordered_map<std::int64_t, std::pair<std::size_t, std::size_t>> cells;
        for (std::size_t i = 0; i < list.size();) {
            std::size_t j = i;
            while (j < list.size() && list[j].first == list[i].first) ++j;
            cells[list[i].first] = {i, j};
            for (std::size_t k = i; k < j; ++k)
                for (std::size_t p = i; p < k; ++p)
                    if (d2(list[k].second, list[p].second) < tol2) { map[list[k].second] = std::min(list[p].second, map[list[p].second]); break; }
            i = j;
        }
        for (std::uint32_t v = 0; v < pos.size(); ++v) {
            const auto x0 = cell(pos[v].x - tol, origin.x), x1 = cell(pos[v].x + tol, origin.x);
            const auto y0 = cell(pos[v].y - tol, origin.y), y1 = cell(pos[v].y + tol, origin.y);
            const auto z0 = cell(pos[v].z - tol, origin.z), z1 = cell(pos[v].z + tol, origin.z);
            for (auto cz = z0; cz <= z1; ++cz) for (auto cy = y0; cy <= y1; ++cy) for (auto cx = x0; cx <= x1; ++cx) {
                const auto found = cells.find(key_of(cx, cy, cz));
                if (found == cells.end()) continue;
                for (std::size_t k = found->second.first; k < found->second.second; ++k) {
                    const auto w = list[k].second;
                    if (w == v || !(d2(v, w) < tol2)) continue;
                    map[w] = std::min(map[w], std::min(v, map[v]));
                    map[v] = std::min(map[v], std::min(w, map[w]));
                }
            }
        }
    }
    return map;
}
// Random clouds: clusters of near-coincident vertices (inside and around the tolerance), chains along an axis, on grid lines, in boxes
// from flat to tall (the cell size follows the volume; small boxes give few cells and colliding keys).
std::vector<Vec3> weld_cloud(std::uint32_t seed, std::size_t n, Vec3 extent) {
    std::uint32_t r = seed * 2654435761u + 12345u;
    const auto next = [&r] { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return static_cast<float>(r & 0xFFFFFF) / 16777216.f; };
    std::vector<Vec3> out;
    while (out.size() < n) {
        const Vec3 c{next() * extent.x, next() * extent.y, next() * extent.z};
        const float mode = next();
        const std::size_t k = 1 + static_cast<std::size_t>(next() * 6.f);
        for (std::size_t i = 0; i < k && out.size() < n; ++i) {
            if (mode < 0.4f) out.push_back({c.x + (next() - .5f) * .05f, c.y + (next() - .5f) * .05f, c.z + (next() - .5f) * .05f});
            else if (mode < 0.7f) out.push_back({c.x + static_cast<float>(i) * (0.015f + next() * .01f), c.y, c.z}); // a chain
            else if (mode < 0.85f) out.push_back({std::round(c.x), std::round(c.y) + (next() - .5f) * .03f, std::round(c.z)}); // grid corners
            else out.push_back(c);
        }
    }
    return out;
}
} // namespace

int main() {
    try {
        // 0x82AC2438 examples (collision_bake.md 5.7)
        expect(park_fuse_edge_byte(1.0f, true) == 0x1A, "matched coplanar edge -> 0x1A");
        expect(park_fuse_edge_byte(0.0f, true) == 0x22, "matched 90-degree convex edge -> 0x22");
        expect(park_fuse_edge_byte(-1.0f, false) == 0xBA, "unmatched edge -> 0xBA");
        expect(park_fuse_edge_byte(1.0f, false) == 0x9A, "displaced edge -> 0x9A");
        expect(std::fabs(park_fuse_edge_value({0, 1, 0}, {0, 1, 0}, {1, 0, 0}) - 1.0f) < 1e-6f, "flat edge value 1");

        // Two unit boxes side by side along x, the second lifted 1 mm (template-like noise inside the 0.02 weld).
        const auto mesh = box_mesh();
        std::vector<ParkFusePiece> pieces{{mesh, {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 0}}}}, {mesh, {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 0.001f, 0}}}}};
        ParkFuseStats st;
        const auto tris = fuse_park_collision(pieces, 0.02f, &st);
        std::printf("fused: %zu vertices (%zu welded), %zu triangles, %zu coincident removed, %zu matched / %zu open\n", st.vertices, st.welded,
                    st.triangles, st.coincident, st.matched_edges, st.unmatched_edges);
        expect(st.welded == 4, "the four touching corners weld");
        expect(st.coincident == 4, "the two touching faces (a quad each) are deleted");
        expect(st.triangles == 20, "24 - 4 triangles remain");
        expect(st.unmatched_edges == 0, "a closed welded solid has no open edges");
        int seam_edges = 0;
        for (const auto& t : tris) {
            expect(t.one_sided && t.has_edges && t.has_surface && t.surface == 7, "unit flags / surface kept");
            const auto& p = t.points;
            const Vec3 e1{p[1].x - p[0].x, p[1].y - p[0].y, p[1].z - p[0].z}, e2{p[2].x - p[0].x, p[2].y - p[0].y, p[2].z - p[0].z};
            const float ny = e1.z * e2.x - e1.x * e2.z;
            if (ny <= 0.f) continue; // the tops only
            for (int k = 0; k < 3; ++k) {
                const auto& a = p[static_cast<std::size_t>(k)];
                const auto& b = p[static_cast<std::size_t>((k + 1) % 3)];
                if (std::fabs(a.x - 1.f) < 1e-3f && std::fabs(b.x - 1.f) < 1e-3f) { // the seam edge on top
                    ++seam_edges;
                    expect((t.edges[static_cast<std::size_t>(k)] & 0xA0) == 0, "the top seam edge is matched and not convex");
                }
            }
        }
        expect(seam_edges == 2, "both top triangles at the seam found");
        // park_fuse_weld = the builder's weld as the bake ran it (reference_weld): every representative identical.
        {
            const std::array<Vec3, 6> extents{{{40, 4, 40}, {200, 20, 200}, {3, 3, 3}, {500, 0.5f, 30}, {0.3f, 0.3f, 0.3f}, {60, 0, 60}}};
            std::size_t clouds = 0, welded = 0;
            for (std::uint32_t seed = 1; seed <= 24; ++seed) {
                const auto& e = extents[seed % extents.size()];
                const auto cloud = weld_cloud(seed, 600 + 97 * seed, e);
                const auto want = reference_weld(cloud, 0.02f), got = park_fuse_weld(cloud, 0.02f);
                expect(want == got, "park_fuse_weld differs from the reference weld (seed " + std::to_string(seed) + ")");
                for (std::size_t i = 0; i < want.size(); ++i) welded += want[i] != i;
                ++clouds;
            }
            expect(welded > 0, "the clouds weld something");
            std::printf("weld: %zu clouds identical to the reference (%zu vertices welded)\n", clouds, welded);
        }
        std::puts("park collision bake: ok");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "FAIL %s\n", e.what());
        return 1;
    }
}
