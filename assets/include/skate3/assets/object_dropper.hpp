// Object dropper (skate.Park "DMO" objects) read directly from the user's retail content/parkassets.big.
// Evidence and labels: research/OBJECT_DROPPER.md.
#pragma once
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/skate_map.hpp"
#include <cstdint>
#include <optional>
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
};

std::vector<DropperCatalogItem> parse_dropper_catalog(std::string_view recipe_xml);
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
    std::vector<std::string> notes;                  // non-fatal decode notes (unsupported texture format, ...)
};

DropperObject load_dropper_object(const BigArchive& parkassets, const DropperCatalogItem&);

// Wraps one ClusteredMesh blob as a one-mesh RWCMSET1 archive for skate3::decode_rwcmset.
std::vector<std::uint8_t> wrap_clustered_mesh_as_rwcmset(const std::vector<std::uint8_t>& clustered_mesh, std::string_view name);

} // namespace skate3::assets
