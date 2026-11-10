// Object dropper (skate.Park "DMO" objects) read directly from the user's retail content/parkassets.big.
// Evidence and labels: research/OBJECT_DROPPER.md.
#pragma once
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/skate_map.hpp"
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets {

// One droppable object: a <mod> of the dynamic recipe (data/content/recipe/dynamic/dynamic_db_*.xml, RECOVERED).
struct DropperCatalogItem {
    std::uint64_t id{};          // <mod id>
    std::string name;            // <mod n>, e.g. "bq_DMO_glbl_KickerRampMedium"
    std::string category;        // enclosing <comp n>, e.g. "DMO_Ramps"
    std::uint64_t arena_id{};    // <lod idx=0 arenaid>: the model file .../<arena_id>.rx2
    std::uint64_t material_id{}; // first <matvar id> (= a <mat id>)
    std::uint64_t diffuse_id{};  // that <mat>'s <sp chn="diffuse">: .../texture/<id>.rx2 (0 if none)
    std::string unlock;          // cap.Unlock value ("" = always available)
    std::string fps_cost;        // cap.FPSCost value ("" = default)
    // The other CAPPartDB columns (TU3 row slots, research notes park-editor-ops.md 3; 0xFF / -1 / "" = unset as in TU3).
    bool terrain = false;        // from the static recipe (a terrain piece) rather than the dynamic one (a DMO)
    std::uint8_t advance_snap = 0xFF, allow_collision = 0xFF, ignore_fuser = 0xFF, colorizable = 0xFF, hidden = 0xFF, logoable = 0xFF;
    std::string description_id, dlc_id;
    int fps_cost_value() const;  // cap.FPSCost as TU3 stores it (int, -1 when unset)
};

std::vector<DropperCatalogItem> parse_dropper_catalog(std::string_view recipe_xml);
// Either recipe (static: terrain pieces, dynamic: DMOs); `terrain` marks the items.
std::vector<DropperCatalogItem> parse_park_recipe(std::string_view recipe_xml, bool terrain);
// Every skate.Park recipe item TU3 knows: the newest data/content/recipe/static/static_db_*_0NN.xml and dynamic_db_*_0NN.xml across
// the archives (parkassets.big first, then the DLC packs; the packs carry cumulative copies, the highest number wins, as for
// cas_db). Terrain items first, then the DMOs. Throws when no archive has a static recipe.
std::vector<DropperCatalogItem> load_park_recipes(std::span<const BigArchive* const> archives);
// Finds data/content/recipe/dynamic/*.xml in parkassets.big and parses it. Throws std::runtime_error.
std::vector<DropperCatalogItem> load_dropper_catalog(const BigArchive& parkassets);
// Exact name, else case-insensitive name, else case-insensitive name without the two-letter sort prefix
// ("KickerRampMedium" and "DMO_glbl_KickerRampMedium" both find bq_DMO_glbl_KickerRampMedium). nullptr if none.
const DropperCatalogItem* find_dropper_item(const std::vector<DropperCatalogItem>&, std::string_view name);

struct DropperObject {
    std::string name;
    // Render-only object map in the model's local space (Y-up): unwelded triangles from the RX2 render mesh,
    // one material, the retail diffuse texture when its format decodes. geometry.collision is left empty.
    SkateMap render;
    // The model's RenderWare ClusteredMesh object (RX2 dictionary type 0x00080006), big-endian, exactly as stored.
    // Same layout as one mesh of a RWCMSET1 archive; skate3::decode_rwcmset reads it once wrapped.
    std::vector<std::uint8_t> clustered_mesh;
    // Grind rails: the model's tSplineData (RX2 0x00EB0004; header u16 ?, u16 rails, u32 segments, u32 rail table, u32 segment
    // table; 32-byte rails {u64 id, u64 type, u32 flags, u32 first, u32 last, u32 trailing}; 144-byte segments whose first 120
    // bytes are 30 floats, position(t) = D + C t + B t^2 + A t^3), converted to the .skate native representation 1 (local space).
    std::vector<SkateRail> rails;
    // Grab splines: pegasus tGrab records (RX2 0x00EB001F, RECOVERED layout 2026-11-04): header {u32 count, u32 points total,
    // u32 0, u32 ?, u32 record table, u32 point table, u32 approach table, u32 end}; 80-byte records {vec4 bounds min, vec4 max,
    // vec4 0, u32 points offset, u32 0, u32 approach offset, u32 word_60, u32 0, u8 point count, u8 0, u8 approach count, u8 0, ...};
    // points are vec4 (w = 1), approach vectors vec4 (w = 0), all in the model's local space. They feed the off-board grab scene
    // (grab_scene::Geometry: points, approach_vectors, word_60).
    struct Grab { std::vector<std::array<float, 4>> points, approach; std::uint32_t word_60{}; };
    std::vector<Grab> grabs;
    std::array<float, 3> bounds_min{}, bounds_max{}; // render-vertex AABB, local space
    // ==== DMO physics ==== the world-collision part's volume tree (the physics body), model space. RECOVERED layout (2026-11-06,
    // research/park_editor/entry_exit.md 5.12): rw::collision::Volume (RX2 0x00080001, 96 bytes: rows x / y / z / translation at
    // +0x00..+0x3F, +0x40 type, +0x44.. type data (box half extents x / y / z; aggregate: the RX2 dictionary index of its
    // aggregate), +0x50 radius (fatness), +0x58 group, +0x5C flags (bit 0 enabled)); SimpleMappedArray 0x00080002 (+0x28 volume
    // count, +0x30 offset of 0x60-byte volumes); ClusteredMesh 0x00080006 (AABB at +0x00 / +0x10). The DMO models carry one root
    // Volume -> SimpleMappedArray {ClusteredMesh, SimpleMappedArray of boxes}, the form LWDynamicObjectModel::CreateFromMesh
    // 0x82C4DA40 uses as the part volume unchanged (any other root is wrapped as {root disabled, its bounding box}).
    // Leaves: boxes / spheres / capsules as stored; a ClusteredMesh child becomes a box of its AABB (`mesh`), which is what
    // rw::physics::ComputeVolumeIntegral 0x82AE7058 integrates for it (ComputeFatBoxInertia of the bounds, half = size * 0.5).
    struct HullVolume {
        std::uint32_t type{};                            // 1 sphere, 2 capsule, 4 box (rw::collision::VolumeType)
        std::array<std::array<float, 3>, 4> frame{};     // rows x / y / z and the centre, model space
        std::array<float, 3> half{};                     // box half extents; capsule half-length in [0]
        float radius{};
        bool enabled{};                                  // flags bit 0 along the chain
        bool mesh{};                                     // a ClusteredMesh child's bounding box (mass integral only)
    };
    std::vector<HullVolume> hull;
    bool hull_wrapped{};                                 // the root was not the 2-volume SimpleMappedArray (82C4DA40 wrap path)
    // The model's own pegasus Instance_DMO record (tag 0x06D051D1: u32 tag, count, ?, 0x20; 160-byte records at +0x20, big-endian):
    // +0x68 = the model arena id (this file's stem), +0x70 / +0x78 = the livingworld_dynamicobject_characteristics class / collection
    // keys LWDynamicObjectModel::FindCharacteristic 0x82C4DFA0 reads (RECOVERED, 2026-11-06). 0 when the model has no record.
    std::uint64_t characteristics_class{}, characteristics_key{};
    std::vector<std::string> notes;                  // non-fatal decode notes (unsupported texture format, ...)
};

// `original_textures`: the diffuse keeps the game's stored data (SkateTexture::original, xenos_texture.hpp) instead of RGBA.
DropperObject load_dropper_object(const BigArchive& parkassets, const DropperCatalogItem&, bool original_textures = true);

// A skate.Park model's own collision: every RenderWare ClusteredMesh object (RX2 dictionary type 0x00080006, big-endian, as
// stored) of `0x<arena_id>.rx2` in the first archive that holds the file (pass content/parkassets.big first, then the DLC
// packs). Empty when no archive has the model or the model carries no collision object. Wrap each with
// wrap_clustered_mesh_as_rwcmset for skate3::decode_rwcmset.
std::vector<std::vector<std::uint8_t>> load_park_model_collision(std::span<const BigArchive* const> archives, std::uint64_t arena_id);

// Wraps one ClusteredMesh blob as a one-mesh RWCMSET1 archive for skate3::decode_rwcmset.
std::vector<std::uint8_t> wrap_clustered_mesh_as_rwcmset(const std::vector<std::uint8_t>& clustered_mesh, std::string_view name);

} // namespace skate3::assets
