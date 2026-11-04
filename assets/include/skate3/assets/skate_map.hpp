// SPDX-License-Identifier: GPL-3.0-only
// C++ port of the SKATE01..14 package reader from skate-3-rust-engine
// (crates/skate-data/src/skate_map.rs, GPL-3.0, (c) its contributors; format by
// dumbad / SK8R15 tooling). Field order and validation follow that reader.
//
// IMPORTANT: a .skate file is a CONVERTED INTERMEDIATE produced by the Rust
// project's setup pipeline from the original disc data. Positions, UVs,
// indices, lightmaps and mip-0 texels are original; normals may be
// face-averaged, mips/BC compression are discarded, and PBR fields/alpha
// classification are inferred (see docs/rendering/VISUAL_ASSETS.md section 2).
// It is used for a basic diagnostic render, not as the parity asset path.
#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets {

// Decoded v12+ retail material block (layout: map_writer.py material writer).
// ORIGINAL (from the disc's RX2 material table): guid, handle, group,
// shader (the AttribulatorMaterialName), role -> texture bindings, raw params.
// INFERRED by the Rust writer's hand rules: family, render_flags, and each
// binding's uv_set / clamp flags. Keep that distinction when using them.
struct RetailTextureBinding {
    std::string role;              // diffuse, lightmap, decal, normal, specular, ... (original)
    std::uint32_t texture{};       // one-based package texture id, 0 = none
    std::uint32_t uv_set{};        // 0 base, 1 lightmap, 2 decal (INFERRED from role)
    bool clamp_u{}, clamp_v{};     // INFERRED from role/shader name
};
struct RetailParameter {
    std::string name;
    std::vector<std::string> values; // raw strings as authored
};
struct RetailMaterial {
    std::uint64_t guid{};
    std::uint32_t handle{};
    std::int32_t group{};
    std::string shader;            // e.g. "environment.default"
    std::uint32_t family{};        // INFERRED classification (Rust retail_material.py)
    std::uint32_t render_flags{};  // INFERRED
    std::vector<RetailTextureBinding> bindings;
    std::vector<RetailParameter> parameters;
    std::string provenance_json;   // {asset_id, mesh_index, source_offsets}

    const RetailTextureBinding* binding(std::string_view role) const;
    const RetailParameter* parameter(std::string_view name) const;
};

struct SkateMaterial {
    std::string name;
    std::uint32_t flags{};
    float friction{}, restitution{};
    std::array<float, 3> colour{};
    float roughness{}, emissive{};
    // Albedo, indirect (lightmap), normal, ORM, emissive. One-based; 0 = none.
    std::array<std::uint32_t, 5> textures{};
    float indirect_strength{};
    std::uint32_t alpha_mode{};        // 0 opaque, 1 mask, 2 blend (inferred by the pipeline)
    float alpha_cutoff = 0.5f;
    std::uint32_t audio = 3, physics = 1, pattern = 0;
    std::optional<std::uint32_t> depth_layer;
    std::vector<std::uint8_t> retail_definition; // raw v12+ retail block, empty if absent
    std::optional<RetailMaterial> retail;        // decoded form of retail_definition
    std::uint32_t native_world_params{}; // HOST bank attachment; not a wire field
    bool host_dynamic_lit = false;       // HOST, not a wire field: draw with the sun + ambient path (object dropper props have no lightmap)
};

struct SkateTexture {
    std::string name;
    std::uint32_t width{}, height{};
    std::uint32_t colour_space{};
    std::vector<std::uint8_t> rgba; // RGBA8 mip 0, rows as stored (flipped by the writer)
};

// Exactly the 56-byte v12+ wire layout (44 bytes before v12 is widened on read).
struct SkateVertex {
    float position[3];
    float normal[3];
    float uv[2];
    float lightmap_uv[2];
    std::uint32_t material; // one-based
    float decal_uv[2];
    std::int8_t tangent_frame[4];
};
static_assert(sizeof(SkateVertex) == 56);

struct SkateCollision {
    std::array<std::array<float, 3>, 3> points{};
    std::uint32_t surface{}, material{};
    std::optional<std::array<std::uint8_t, 3>> native_edges;
};

struct SkateGeometry {
    std::vector<SkateVertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<SkateCollision> collision;
};

struct SkateRail {
    std::string name;
    bool closed{};
    std::vector<std::array<float, 3>> points;
    std::vector<std::uint8_t> native; // representation 1 raw bytes
};

struct SkateDoor {
    std::string name;
    std::array<std::array<float, 3>, 6> frame{};
    std::array<float, 5> motion{};
    std::optional<std::array<float, 3>> response;
    float friction{}, restitution{};
    std::uint32_t surface{};
    SkateGeometry geometry;
};

struct SkateLight {
    std::string name;
    std::uint32_t kind{};
    std::array<float, 3> position{}, direction{}, colour{};
    float intensity{}, range{}, radius{}, inner_cos{}, outer_cos{};
};

struct SkateRoute {
    SkateRail rail;
    std::uint32_t skaters{};
    float speed{}, spacing{};
};

struct SkateExtension {
    std::array<char, 4> tag{};
    std::uint32_t schema{};
    std::vector<std::uint8_t> payload;
};

struct SkateMap {
    std::uint32_t version{};
    std::string name;
    std::array<float, 3> spawn{};
    float heading{};
    std::vector<float> environment; // 12, 14 or 45 floats (pipeline defaults, not authored)
    std::vector<SkateMaterial> materials;
    std::vector<SkateTexture> textures;
    SkateGeometry geometry;
    std::vector<SkateRail> rails;
    std::vector<SkateDoor> doors;
    std::vector<SkateLight> lights;
    std::vector<SkateRoute> routes;
    std::vector<SkateExtension> extensions;
};

struct SkateLoadOptions {
    unsigned decode_workers = 0;  // 0 = hardware concurrency (capped at 8)
    bool decode_textures = true;  // false: keep texture headers only (fast inspection)
    bool render_only_collision = false; // HOST: a map without collision (character-creator set) uses its visible triangles instead of failing
};

// Throws std::runtime_error ("SKATE: ...") on malformed or unsupported input.
// Supports SKATE01..14 with storage methods 0 (raw) and 1 (zlib). SKATE15
// (zstd and storage transforms) is rejected explicitly.
SkateMap parse_skate_map(std::span<const std::uint8_t> bytes, const SkateLoadOptions& = {});
SkateMap load_skate_map(const std::filesystem::path&, const SkateLoadOptions& = {});

// HOST (skate.Park editor): appends a render-only object map (tools/park/convert_park_objects.py) to `map`, rotated by `yaw`
// radians about +Y and moved to `position`: its textures, materials, vertices, indices and collision triangles, with the
// one-based texture / material ids shifted, and its native grind rails (renamed "object:<instance>/<name>"). Returns the object's
// collision triangles in world space.
std::vector<SkateCollision> merge_skate_object(SkateMap& map, const SkateMap& object, std::array<float, 3> position, float yaw,
                                               std::string_view instance = {});

} // namespace skate3::assets
