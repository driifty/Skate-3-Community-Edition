// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// HOST (Community Edition, research/SKATERXL_MAPS.md): a Skater XL map (a Unity 2019.3 scene bundle the player downloaded for
// Skater XL) read in place as a custom map: the same assets::custom_map::File a .blend map becomes, so the game draws it, skates
// it, grinds it and lists it the way it does a custom map. Nothing is converted or cached: the bundle is read at every load.
//
// What is taken from the scene (INFERRED from the files, research/SKATERXL_MAPS.md "What a map file is"):
//  - drawn: every active MeshRenderer (LOD 0 of a LODGroup; static batches through m_StaticBatchInfo) with its materials'
//    colour texture (HDRP/Lit _BaseColorMap, Skater XL's Shader Graph T_MainColor, legacy _MainTex), colour, tiling, alpha test /
//    blend and two-sidedness. Textures keep their stored BC data and mips (SkateTexture::original).
//  - solid: active, non-trigger Mesh / Box / Capsule / Sphere colliders; the surface from Skater XL's tags (Concrete, Wood,
//    Metal, Surface_*, Grind_*), else concrete. A respawn floor under the map.
//  - grinds: Dreamteck SplineComputer points, "GrindSpline..." objects (their children are the points) and SkaterXL.Map
//    GrindSpline components, as authored rails.
//  - spawns: objects tagged SpawnPoint. Lights: point and spot lights (the Graphics Overhaul's night lamps).
// Unity is left handed (+Y up, +Z forward); the game's space is right handed: z is negated and triangles are turned round.
#include "skate3/assets/custom_map.hpp"
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

namespace skate3::assets::skaterxl {

struct LoadOptions {
    // Mip levels larger than this are left out (Skater XL maps carry 8192 x 8192 textures; the full set may not fit the GPU).
    std::uint32_t max_texture_size = 4096;
    std::function<void(const std::string&)> log; // SKATERXL lines for the game log
};

struct LoadStats {
    std::size_t renderers = 0, meshes = 0, triangles = 0, textures = 0, crunched = 0, unsupported_textures = 0, skipped_materials = 0;
    std::size_t colliders = 0, collision_triangles = 0, rails = 0, spawns = 0, lights = 0;
    std::size_t terrains = 0, terrain_trees = 0; // Unity Terrains drawn, and the trees standing on them
    std::size_t lightmaps = 0;                   // the baked lightmaps the drawn renderers use (as occlusion images)
    std::uint64_t texture_bytes = 0;
    double seconds = 0.0;
};

// Whether `file` is a Unity bundle (its first 8 bytes; Skater XL map files have no extension).
bool is_map(const std::filesystem::path& file);
// The map's name in the game: the file name (Skater XL map files have no extension, and dots in them are part of the name).
std::string map_name(const std::filesystem::path& file);

// Reads the map. Throws std::runtime_error ("Skater XL map: ...") when the file is not a map this reader understands.
custom_map::File load_map(const std::filesystem::path& file, const LoadOptions& = {}, LoadStats* stats = nullptr);

} // namespace skate3::assets::skaterxl
