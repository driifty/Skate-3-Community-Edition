#pragma once
// ==== skate.Park ==== TU3's run-time collision bake for the placed terrain pieces: SkateParkView 0x827765C0 hands every committed
// piece's own RenderWare ClusteredMesh (the model RX2's 0x00080006 object) and its matrix to 0x828728B8, which feeds them through a
// ClusteredMeshBuilder (ctor 0x82AC0380, build 0x82876188) and replaces the pieces' collision with the ONE mesh it writes. The weld
// joins the pieces' coincident vertices, and the edge pass then sees a seam between two pieces as an interior edge, which is why
// riders roll over seams in TU3. Each piece's own boundary edges (byte 0x62: convex, vertex disabled) gave the port's wheels ghost
// contacts on the next piece.
// Evidence and the open points: research/PARK_EDITOR.md "Collision bake" (TU3 addresses, constants, labels).
#include "skate3/collision.hpp"
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace skate3 {

struct ParkFusePiece {
    std::span<const std::uint8_t> clustered_mesh;   // one rw::collision::ClusteredMesh, big-endian, as stored in the RX2
    std::array<std::array<float, 3>, 4> rows{};     // x, y, z axis rows and position (p' = x*row0 + y*row1 + z*row2 + row3)
};
struct ParkFuseStats {
    std::size_t vertices{}, welded{}, triangles{}, degenerate{}, coincident{}, matched_edges{}, unmatched_edges{};
    std::size_t resting_edges{}; // HOST (bake_world_collision): open edges matched to the face they lie in (counted in matched_edges)
};
// The welded mesh's triangles in the builder's (stable) triangle order: welded positions, edge bytes as 0x82AC2438 / 0x82875200
// encode them (has_edges), the source units' 16-bit surface ids, one-sided (mesh flag 0x10), group 0 (groupIDSize 0). Includes the
// ground-plane stage (0x82874248, the park's one default plane y = 0) and the underside stage (0x82873EA0 / 0x82890E20) with the
// Simulation+0x128 constants (0.05 / 0.01 / 0.1 / 0.005). Not reproduced: the KD / cluster partition (triangle order is the builder's
// stable order, not the KD leaf order) and the VMX acos / log2 / rsqrt estimate bits at exact code boundaries (INFERRED).
std::vector<Triangle> fuse_park_collision(std::span<const ParkFusePiece> pieces, float weld_tolerance = 0.02f, ParkFuseStats* stats = nullptr);

// HOST (Community Edition custom maps, research/CUSTOM_MAPS.md): the same builder for a map's own triangles, so its seams get the
// edge bytes TU3's builder would give them (a flat seam is an interior edge: wheels roll over it). One input triangle: its corners
// (counter-clockwise seen from the solid's outside), its 16-bit surface word and the object it belongs to (coincident opposite
// faces of two different objects are removed, as between park pieces). The stages are fuse_park_collision's without the park's
// ground plane stage, plus one HOST stage: an open edge that lies in another triangle's face (a ramp standing on the floor, a
// T junction between floor tiles) takes that face as its neighbour (stats: resting_edges). The result is one-sided like the
// retail terrain.
struct WorldBakeTriangle {
    std::array<Vec3, 3> points{};
    std::uint16_t surface{};
    std::uint32_t mesh{};
};
std::vector<Triangle> bake_world_collision(std::span<const WorldBakeTriangle> triangles, float weld_tolerance = 0.02f, ParkFuseStats* stats = nullptr);

// The weld stage (0x82AC10E8): each vertex's representative (an index <= its own). The builder's cell hash (cells of the cube root of
// the bounding volume) and its two passes as fuse_park_collision runs them: per cell the first earlier vertex within the tolerance,
// then every pair within the tolerance in the cube's cells, in the builder's order. The within-tolerance pairs are found through a
// fine grid (exact: the same pairs in the same order as scanning each cell, without the O(n^2) cell scan).
std::vector<std::uint32_t> park_fuse_weld(std::span<const Vec3> positions, float weld_tolerance);

// One edge byte (0x82AC2438 -> 0x82AC2390 / 0x82AC0140) from the edge value m and whether the edge found a partner.
std::uint8_t park_fuse_edge_byte(float m, bool matched);
// The builder's edge value of two unit normals across edge direction e (0x82AC00A0): flat / convex in [-1, 1], concave in [1, 3].
float park_fuse_edge_value(Vec3 n1, Vec3 n2, Vec3 e);

} // namespace skate3
