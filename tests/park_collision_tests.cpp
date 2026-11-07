// ==== skate.Park ==== the run-time park collision bake (src/park_collision.cpp): edge byte encoding and the seam between two
// pieces (research/park_editor/collision_bake.md). Synthetic ClusteredMesh blobs in the RenderWare layout the decoder reads.
#include "skate3/park_collision.hpp"
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>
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
        std::puts("park collision bake: ok");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "FAIL %s\n", e.what());
        return 1;
    }
}
