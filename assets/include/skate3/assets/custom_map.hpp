// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// HOST (Community Edition, research/CUSTOM_MAPS.md): a custom map made in Blender. The game runs Blender in the background on
// the map's .blend (tools/blender/skate3_map_tools/export_map.py, also built into the exe) and reads what it wrote here: a
// little-endian "S3CM" file of chunks (INFO, TEXS, MATS, MESH, COLL, RAIL, OBJS). Everything in it is the player's own content.
// Positions are the game's world space already (metres, +Y up, right handed).
#include "skate3/assets/skate_map.hpp"
#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets::custom_map {

inline constexpr std::uint32_t format_version = 1;
// TEXB (a map pack's textures, viewer/map_pack.hpp, in place of TEXS): per texture its name, u32 width, height, kind, format
// (0 RGBA8, 1 BC1, 2 BC3) and level count, then per level u32 width, height, byte count and the bytes (BC: every mip to 1 x 1,
// rows bottom-up like TEXS; RGBA8: level 0 only). Read into Texture::original (BC) or Texture::rgba.

struct Texture {
    std::string name;
    std::uint32_t width{}, height{};
    std::uint32_t kind{};            // 0 colour, 1 lightmap
    std::vector<std::uint8_t> rgba;  // RGBA8, rows bottom-up (Blender's order: the renderer samples it as stored)
    // HOST: the texture as its source stores it (a Skater XL map's BC data and mips, skaterxl_map.hpp; a map pack's TEXB BC1 / BC3
    // levels), rows bottom-up like `rgba`. When set the renderer uploads it (SkateTexture::original) and `rgba` may be empty.
    std::shared_ptr<const GpuTexture> original;
};
struct Material {
    std::string name;
    std::int32_t albedo = -1, lightmap = -1; // texture indices, -1 none
    std::array<float, 4> colour{1.f, 1.f, 1.f, 1.f};
    std::uint32_t alpha_mode{};      // 0 opaque, 1 clip, 2 blend
    float cutoff = 0.5f;
    std::uint32_t flags{};           // 1 = two sided
    std::string surface;             // "concrete", "wood", ... (surface_word)
    // EMIS (Principled BSDF emission): linear colour, Emission Strength, an emission image (-1 none). Strength 0 = not emissive.
    std::array<float, 3> emission{};
    float emission_strength = 0.f;
    std::int32_t emission_texture = -1;
    bool emissive() const { return emission_strength > 0.f; }
    // HOST, not in the S3CM file (Skater XL maps, skaterxl_map.hpp): surface detail drawn only on the Graphics Overhaul's
    // Surface Detail path (map.frag host_detail): a tangent-space normal map (Unity's: x in red x alpha, y in green), a mask map
    // and a height map for parallax occlusion, `parallax` metres deep. mask_layout 0: HDRP's MaskMap (R metallic, G occlusion,
    // A smoothness); 1: Skater XL's graph (R roughness, G metallic, B occlusion).
    std::int32_t normal_texture = -1, mask_texture = -1, height_texture = -1;
    float parallax = 0.f;
    std::uint32_t mask_layout = 0;
};
// LITE: a light for the Graphics Overhaul's night lamps: an emissive object's (its faces' centre) or a Blender light's. size: 0.5 Small
// .. 1 Medium .. 2 Large (reach x size, strength x size^2); a spotlight shines along `direction`.
// LITX (beside LITE, in its order; an older export has none) adds a Blender light's own settings: then it lights the game as set
// in Blender (render/host_sky.hpp HostLampStyle::physical) instead of as a sized night lamp, day and night unless night_only. An
// area or spot light's `direction` is the way it shines (the light's -Z).
struct Light {
    std::array<float, 3> position{};
    float size = 1.f;
    bool spot = false;
    std::array<float, 3> direction{};
    bool blender = false;              // LITX flag 1: a Blender light (else an emissive object's: a night lamp, as LITE alone)
    bool night_only = false;           // LITX flag 2: lit only at night, with the street lamps (the light's s3_night_only)
    std::uint32_t kind = 0;            // 0 point, 1 spot, 2 area
    std::array<float, 3> colour{1.f, 1.f, 1.f}; // linear RGB
    float watts = 0.f;                 // Power
    float radius = 0.f;                // a point / spot light's Radius (m)
    float spot_angle = 0.f, spot_blend = 0.f; // Spot Size (radians, the whole cone), Spot Blend (0..1)
    std::array<float, 3> half_u{}, half_v{}; // an area light's half width and half height (game axes, m)
    float cutoff = 0.f;                // Eevee's Custom Distance (m); 0 none
};
// GLOW: the halo around an emissive object: the centre and radius of its glowing faces, the emission's colour (linear, brightest
// channel 1; an image's mean colour) and its Emission Strength.
struct Glow {
    std::array<float, 3> centre{};
    float radius = 0.f;
    std::array<float, 3> colour{1.f, 1.f, 1.f};
    float strength = 1.f;
};
struct Vertex {
    float position[3], normal[3], uv[2], lightmap_uv[2];
    std::uint32_t material;          // zero-based
    std::uint32_t has_lightmap_uv;
};
static_assert(sizeof(Vertex) == 48);
struct CollisionTriangle {
    std::array<std::array<float, 3>, 3> points{};
    std::uint32_t material{}, object{}, flags{}; // flags 1 = out of bounds (touching it respawns the skater)
};
struct Rail {
    std::string name, type;          // type: rail, ledge or coping (information only: the game tells them apart by shape)
    bool closed{};
    std::vector<std::array<float, 3>> points;
};
// A marker of the map: a spawn point, a challenge box or one of its parts.
struct Object {
    std::string name, role, parent, kind; // role: spawn, challenge, challenge_part; kind: Blender's object type (EMPTY, MESH, CURVE, CAMERA)
    std::array<float, 3> origin{}, x{}, y{}, z{}; // world placement: the origin and the local axes (with scale)
    std::array<float, 3> centre{}, half{};        // the local bounding box
    std::vector<std::array<float, 3>> points;     // a curve's points (world)
    float fov{};                                  // a camera's vertical field of view in degrees
    std::map<std::string, std::string> props;     // every s3_* custom property as text

    std::string prop(std::string_view key, std::string_view fallback = {}) const;
    float number(std::string_view key, float fallback) const;
    bool flag(std::string_view key) const;
    // The box the object covers: its centre, the three unit axes and the half sizes along them.
    struct Box { std::array<float, 3> centre{}; std::array<std::array<float, 3>, 3> axes{}; std::array<float, 3> half{}; };
    Box box() const;
    // The way a spawn or start marker faces (its local +Y, flattened): the game's heading, radians (0 = +Z).
    float heading() const;
};

// HOST, not in the S3CM file (Skater XL maps, skaterxl_map.hpp): the colour grading of the map's HDRP post-processing, as its author
// set it in its Volume profiles (the overridden values; the rest keep HDRP's neutral defaults). Drawn as a colour lookup on the
// game's own image (viewer custom_map_grade_lut). present: the map has one.
struct ColourGrade {
    bool present = false;
    float contrast = 0.f, saturation = 0.f, hue_shift = 0.f;      // ColorAdjustments (-100..100, -100..100, -180..180)
    std::array<float, 3> colour_filter{1.f, 1.f, 1.f};            // ColorAdjustments colorFilter (linear)
    float temperature = 0.f, tint = 0.f;                          // WhiteBalance (-100..100)
    std::array<float, 4> lift{1.f, 1.f, 1.f, 0.f}, gamma{1.f, 1.f, 1.f, 0.f}, gain{1.f, 1.f, 1.f, 0.f}; // LiftGammaGain
    bool split_toning = false;
    std::array<float, 3> split_shadows{0.5f, 0.5f, 0.5f}, split_highlights{0.5f, 0.5f, 0.5f};
    float split_balance = 0.f;
    int tonemapping = -1;                                         // HDRP Tonemapping mode (0 none, 1 neutral, 2 ACES ...), -1 unset
    float ao_intensity = 0.f, ao_radius = 2.f;                    // AmbientOcclusion (HDRP's defaults: 0, 2 m; drawn by the renderer)
};

// LODS (a map pack's levels of detail, viewer/map_pack.cpp): the map's triangles in runs of one cell (a cube of lod cell size), one
// level and one material, each with the distances it is drawn at: from `from_distance` (metres from the eye to its cell's box) up
// to `to_distance` (infinity: the last level). Level 0 is the map as made; 1, 2 the same piece simplified, every vertex on its border kept, so the
// levels of neighbouring cells meet. MESH holds every level's triangles, level 0 first in each cell.
//   u32 count, f32 cell size, then per run u32 first triangle, triangle count, cell, level, f32 near, far, min 3f, max 3f.
struct LodIsland {
    std::uint32_t first_triangle{}, triangle_count{}, cell{}, level{};
    float from_distance{}, to_distance{}; // (not near / far: Windows' headers define those)
    std::array<float, 3> minimum{}, maximum{};
};
struct File {
    std::string title, sky, blend, blender_version;
    ColourGrade grade;              // HOST (Skater XL maps)
    std::vector<Texture> textures;
    std::vector<Material> materials;
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<CollisionTriangle> collision;
    std::vector<Rail> rails;
    std::vector<Object> objects;
    std::vector<Light> lights;      // LITE (empty in an older export)
    std::vector<Glow> glows;        // GLOW (empty in an older export)
    std::optional<Texture> picture; // the map from straight above, drawn by Blender at export (PREV): RGBA8, rows top-down
    std::vector<LodIsland> lods;    // LODS (a map pack's; empty otherwise): every triangle of `indices` in exactly one run
    float lod_cell_size = 0.f;

    const Object* default_spawn() const; // the spawn marked s3_default, else the first one
    std::vector<const Object*> children(const Object& parent) const;
};

// Throws std::runtime_error ("custom map: ...") on a damaged or newer file (an S3CM file; a map pack is opened by
// viewer/map_pack.hpp, which hands its S3CM to parse).
// `markers_only`: just the title, sky and markers (spawns, challenge boxes); the geometry and textures are not unpacked (load:
// not even read from the file).
File parse(std::span<const std::uint8_t> bytes, bool markers_only = false);
File load(const std::filesystem::path&, bool markers_only = false);
// Only the map's picture (nothing else of the file is unpacked); nullopt when the file has none or cannot be read.
std::optional<Texture> load_picture(const std::filesystem::path&);

// The surface names a material may carry, and what each means to the physics: the TU3 physics surface type (bits 7..11 of a
// collision triangle's surface word; 1 smooth, 2 rough, 3 slow, 4 slippery, 5 very slow, 8 stairs, 12 water) and the kind of
// ground it sounds like. The audio tag (bits 0..6) is not a constant: the game finds a row of its own AudioSurfaceMap (db.big)
// whose rolling sound is `rolling` (viewer/src/grain_audio_assets.hpp), so the sounds are the retail worlds' own.
struct Surface {
    std::string_view name;
    std::uint32_t physics;
    std::int32_t rolling;   // AudioSurfaceMap word 1 wanted: 0 asphalt_rough_hard, 1 asphalt_rough, 2 concrete_rough, 3 asphalt_smooth,
                            // 4 concrete_smooth, 5 wood_ramp, 6 concrete_aggregate, 7 grass, 9 metal_smooth
};
std::span<const Surface> surfaces();
const Surface& surface(std::string_view name); // unknown names are concrete

// The drawn part as the world renderer's map: one material per custom material (the plain albedo x lightmap path), RGBA8
// textures, 56-byte vertices. `name` becomes SkateMap::name. Collision, rails and the spawn are not in it (the viewer builds
// those from the File).
SkateMap visual_map(const File&, std::string name);
// The LODS runs in visual_map's triangle order (it leaves out the triangles of a material with no opacity at all: their runs go,
// the later ones move up).
std::vector<LodIsland> visual_lods(const File&);

} // namespace skate3::assets::custom_map
