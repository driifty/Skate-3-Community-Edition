// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== Create-A-Skater ==== the character-creator set (Edit Skater, the Free Play skater picker) read from the game data at run time:
// miscload.big data/content/world/models/DIST_CreateSakter.rx2 (sic) and DIST_CreateSakter_Textures.rx2, as a render-only map.
// Replaces private/cas/CreateSkater.skate, which tools/cas/pack_createskater.py packed offline with the reference project's
// pipeline (mdl_parser / rx2_parser / map_writer render_only). The map is built by the district's per-mesh rules
// (world_district.hpp load_world_model_map; the water model is read the same way), then placed as the packer placed it:
//  - HOST (the packer's choice, kept so the set, camera and skater line up as before): the model sits at (-3.5, 200, -7) in its own
//    space; it is moved to the origin and turned 90 degrees about +Y, (x, y, z) -> (z, y, -x), so its tall wall is at -z behind a
//    skater spawned facing +z. Normals and frames turn with it.
//  - HOST (map_writer render_only): no authored collision; the visible triangles stand in (as load_skate_map's
//    render_only_collision), so the viewer can hold the skater on the floor. Spawn at the origin, heading 0, the writer's fixed
//    environment block, name "CreateSkater" (the viewer keys the scene's rules on that name).
//  - Textures: the game's stored data (SkateTexture::original: format and mips, rows flipped like the converted RGBA), or with
//    `rgba` the RGBA8 mip 0 decode (the converted package's form; the comparison test uses it).
// research/CREATE_A_SKATER.md "Runtime data" has the comparison with the packed file.
#include "skate3/assets/skate_map.hpp"
#include <filesystem>
#include <string>
#include <vector>

namespace skate3::assets {

struct CasSetOptions {
    // The RX2 frames of the frame-bearing world shaders (environment.default / .decal: decode_retail_world_frame; environmentsimple:
    // the frame the .s3frames correction writes), as a district reads them. false: the face-averaged normals and zero frames the
    // packer wrote (it decoded no frames, and the set had no .s3frames sidecar), for comparisons with the packed file.
    bool retail_frames = false;
    bool rgba = false;                 // RGBA8 textures (rgba filled, original empty) instead of the stored originals
};

struct CasSet {
    SkateMap map;
    std::size_t unresolved = 0;        // texture slots / bindings the texture set does not resolve
    std::vector<std::string> notes;    // non-fatal reader notes
};

inline constexpr const char* kCasSetModel = "world/models/DIST_CreateSakter";
inline constexpr const char* kCasSetTextures = "world/models/DIST_CreateSakter_Textures";

// `big_dir`: the game's data/big folder (miscload.big). Throws std::runtime_error when the archive or the model is missing.
CasSet load_cas_set(const std::filesystem::path& big_dir, const CasSetOptions& = {});
bool cas_set_available(const std::filesystem::path& big_dir); // miscload.big holds both RX2s

} // namespace skate3::assets
