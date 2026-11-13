// SPDX-License-Identifier: GPL-3.0-only
// TU3's static-world cull data, read at map load straight from the district's retail Pres stream (research/RENDER_CULL_LOD.md 1.3,
// 1.5): per WorldPresEntityOptimesh model its island boxes / area float4s (tRModelData, TOC 0x00EB0001) and each mesh's island draw
// ranges (tROptiMeshData, 0x00EB0023), and the anti-frustum ("viz curtain") quads (tAntiFrustumData, 0x00EB0025). Only the assets' CPU
// sections are read (header, dictionary, objects; WorldArchive::read_asset cpu_only): no vertex or index data.
#pragma once
#include "skate3/assets/rx2_world.hpp"

#include <array>
#include <cstdint>
#include <mutex>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace skate3::assets {

// One mesh of a Pres model asset with its islands (RECOVERED layouts, render-cull-islands.md):
//  tRModelData: +0x24 rel mesh table (8 B {mesh dictionary index, material}), u16 +0x32 meshes, u16 +0x36 islands, +0x38 rel island
//  boxes (32 B: min xyz w, max xyz w), +0x3C rel island areas (float4), indexed cumulatively over the mesh table;
//  tROptiMeshData: +0x30 index-buffer dictionary index, +0x38 islands, +0x44 rel draw params (16 B {primType, baseVertex, startIndex,
//  indexCount}) tiling the mesh's index buffer in order.
struct WorldIslandMesh {
    std::uint64_t asset_id{};    // the stream asset (one WorldPresEntityOptimesh)
    std::uint32_t mesh_index{};  // position in the model's mesh table (= TOC order = the .skate converter's mesh index)
    std::uint32_t model{};       // ordinal of the asset among the stream's single-model assets (ATOC order)
    // The index count the .skate converter took for this mesh: the index buffer's count (IB object +0x20), capped by its base resource's
    // bytes / 2, down to a multiple of 3 (tools/vendor/utt mdl_parser parser.py 632-679).
    std::uint32_t converter_indices{};
    struct Island {
        std::uint32_t start_index{}, index_count{};
        std::array<float, 3> minimum{}, maximum{};
        std::array<float, 4> area{};
        // DoFrustumCulling 82817034 runs the area test on this island's group of 4 (the model's island list in steps of 4, padded): any
        // area.w in the group nonzero, padding lanes read from the bytes after the area array (0 past the CPU section).
        bool area_tested = false;
    };
    std::vector<Island> islands;
};

struct WorldCurtainQuad {
    std::uint32_t tree{}; // ordinal of the asset holding it among the assets with quads (ATOC order): one KD tree per asset in TU3
    std::array<std::array<float, 3>, 4> v{};
    std::uint64_t asset{}; // the asset holding it (its Pres cells decide when it is resident: District::asset_cells)
};

struct WorldCullData {
    std::string district;
    std::vector<WorldIslandMesh> meshes; // asset (ATOC) order, then mesh table order
    std::vector<WorldCurtainQuad> curtains;
    std::size_t assets_read{}, models{}, skipped_models{}; // skipped: model assets without exactly one tRModelData
    double index_ms{}, read_ms{};
};

// Appends what one asset's CPU section holds: its meshes (when it has exactly one tRModelData; returns via `model_found`) and its quads
// (`quads_found`). `model` / `tree` are the ordinals to store. Exposed for tests; throws std::runtime_error("WORLD_CULL: ...") on a
// malformed arena.
void parse_world_cull_asset(std::span<const std::uint8_t> cpu, std::uint64_t asset_id, std::uint32_t model, std::uint32_t tree,
                            WorldCullData& out, bool& model_found, bool& quads_found, bool& several_models);

// Collects the cull data while something else decodes the stream (the district read: DistrictLoadOptions::on_asset in
// world_district.hpp), then orders it by the stream's ATOC table. add() is thread-safe; it keeps Pres model (type 4) and simulation (type
// 1) assets and parses only their CPU section (the arena up to its buffer base, header +0x44: what TU3 holds in CPU memory).
class WorldCullCollector {
public:
    void add(std::string_view stream, const AtocRecord&, std::span<const std::uint8_t> bytes);
    // The data in ATOC order of `pres` (model / tree ordinals as read_world_cull_data); throws the first parse error.
    WorldCullData finish(const AtocTable& pres, std::string district);
private:
    struct Result { WorldCullData data; bool model = false, quads = false, several = false; std::string error; };
    std::mutex mutex_;
    std::unordered_map<std::uint64_t, Result> results_;
};

// Reads every model (type 4) and simulation (type 1) asset of the district's Pres stream by itself (slot index + CPU sections), `workers`
// threads: for a map that does not come from the district read (a converted package).
WorldCullData read_world_cull_data(WorldArchive&, unsigned workers = 4);

} // namespace skate3::assets
