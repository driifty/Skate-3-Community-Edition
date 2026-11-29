// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// HOST (Community Edition map packs, viewer/map_pack.hpp): the level-of-detail meshes a pack carries. Quadric error edge collapse
// (Garland and Heckbert's plane quadrics), each collapse a half-edge collapse: the removed vertex moves onto a neighbour, so the
// simplified triangles use only the input's own vertices (no new vertex, its UVs and normal as they were). Locked vertices never
// move: the pack locks every vertex on a piece's border (a cell's edge, a material change, an open edge, a UV seam), so a
// simplified piece meets its neighbours exactly, whatever level they are drawn at.
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace skate3::assets::simplify {

struct Result {
    std::vector<std::uint32_t> indices; // the kept triangles (the input's vertex ids)
    double error = 0.0;                 // the largest collapse error taken (squared metres, summed over a vertex's planes)
};

// Simplifies `indices` (a triangle list over `positions`, by vertex id) towards `target_triangles`, taking no collapse whose error is
// above `max_error`. `locked[v]` != 0: vertex v never moves (it may still lose triangles that collapse onto it). A collapse that
// would flip a triangle (its normal turning by more than about 75 degrees) or leave a sliver is not taken.
Result simplify(std::span<const std::array<float, 3>> positions, std::span<const std::uint32_t> indices, std::span<const std::uint8_t> locked,
                std::size_t target_triangles, double max_error);

} // namespace skate3::assets::simplify
