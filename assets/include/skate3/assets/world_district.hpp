// SPDX-License-Identifier: GPL-3.0-only
// A district read straight from the retail world stream archive (content/worldDIST_<D>.big or a DLC pack), at run time, in the shape
// the viewer already consumes (SkateMap): no converted .skate, no offline step.
//
// The SkateMap is built by the rules of the reference converter that made the .skate packages (install.py convert_map ->
// prepare_hawaiian_dream.prepare -> map_writer.write; tools read only, specs in research/WORLD_STREAMING_TEXTURES.md "Native
// district"), so everything downstream (materials, native world shaders, collision, grinds) behaves as with the package:
//  - Pres stream: model assets (type 4) in ATOC record order; per mesh (0x00EB0023 order) one material, its vertices and its whole
//    index buffer; texture list = every texture asset's name, sorted; the textures' original data (GpuTexture) for the renderer.
//  - Sim stream: the raw ClusteredMesh sections (0x00080006) as the RWCMSET1 collision archive (sorted by first cell file, then asset
//    id), tSplineData (0x00EB0004) rails in ATOC order with their provenance as a minimal WMET record list.
// Converter rules that are the converter's own choices (not TU3 behaviour) are kept for parity and labelled HOST in the source.
#pragma once
#include "skate3/assets/rx2_world.hpp"
#include "skate3/assets/skate_map.hpp"
#include "skate3/assets/xenos_texture.hpp"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace skate3::assets {

struct DistrictLoadOptions {
    unsigned workers = 4;        // decode threads (cells are read sequentially on the calling thread)
    bool textures = true;        // decode the resident texture copies (Pres; the larger of Pres / Tex is not known without the Tex stream)
    bool flip_rows = true;       // map_writer's row flip on the texture copies (the converted UVs expect it)
    // The district's start (HOST, the converter's map_starts): a locator name to look up in content/global_locators, or empty.
    std::string start_locator;
};

struct DistrictReadStats {
    std::size_t pres_cells{}, sim_cells{}, models{}, meshes{}, textures{}, collision_meshes{}, rails{};
    std::uint64_t bytes_read{};
    double read_ms{}, decode_ms{}, assemble_ms{}, total_ms{};
};

// One retail Optimesh island (TU3 DoFrustumCulling 82816A40 culls each on its own): the model's tRModelData (0x00EB0001) island AABB
// and area, mapped to the package triangles of its mesh (research/RENDER_CULL_LOD.md on branch frustum-cull).
struct DistrictIsland {
    std::uint32_t first_triangle{}, triangle_count{};
    std::uint32_t model{};                 // model asset in ATOC order
    std::array<float, 3> min{}, max{};
};

struct District {
    SkateMap map; // textures: name, width, height (rgba empty; `original` set when decoded)
    // Every texture copy decoded (by package name): the Pres copy, the larger Tex copy for cube maps when given. Shared with `map`.
    std::unordered_map<std::string, std::shared_ptr<const GpuTexture>> textures;
    // Per material (package order): the source model asset and mesh index, and the first cell file that held the model.
    struct Source { std::uint64_t asset{}; std::uint32_t mesh{}; std::string cell; };
    std::vector<Source> sources;
    std::vector<std::string> notes; // non-fatal: unread formats, unresolved bindings (the converter would have stopped)
    DistrictReadStats stats;
    bool frames_applied = false; // the environmentsimple / water.flowing vertex frames (the .s3frames correction) are in the geometry
};

// Reads the district. Throws std::runtime_error on structural errors in the stream.
District load_district(WorldArchive&, const DistrictLoadOptions& = {});

class AttribDatabase;
// The district's start, as the converter's map_starts.prepare chose it (HOST choices kept for parity; the data is retail): the
// stream's `world` row start locator (field 3735C5C12E8E7AE1, the parks), else the converter's DEFAULT_LOCATIONS fe_locations row
// (University gamestart, Industrial dist_industrial_reclaimed, DownTown dist_downtown_skatepark, MaloofMoneyCup dist_maloof_street),
// else the stream's only fe_locations location; the locator's matrix from <data>/content/global_locators/**/<stream>/*.rx2 (0x00EB0009
// records, a unique match). Position = matrix row 3, heading = atan2(row2.x, row2.z). nullopt when nothing resolves.
struct DistrictStart { std::array<float, 3> position{}; float heading{}; std::string locator, source; };
std::optional<DistrictStart> resolve_district_start(const AttribDatabase&, const std::filesystem::path& data_dir, std::string_view stream);

// The package's texture name for texture `index` of an RX2 texture asset (prepare_hawaiian_dream._texture_id): the last
// "0x<16 hex>.Texture" in the asset (lower case), else a layerpage_ / chromo_ symbolic id, else asset_<id>; later textures of one
// asset get "_<index>".
std::string converter_texture_name(std::span<const std::uint8_t> asset, std::uint64_t asset_id, std::size_t index);
// _material_texture_id: a channel value ending in 0x<16 hex> (lower case), or a layerpage_ / chromo_ symbolic id, else "".
std::string converter_material_texture(std::string_view value);

} // namespace skate3::assets
