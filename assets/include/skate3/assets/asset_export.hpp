// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== Export Assets ==== (HOST, Community Edition; user 2026-12-02: "when enabling dev mode add another tab in launcher, its called
// export assets it takes either the aliased shi or these code 0x534db85e61ad51b2:0x000023f003e38817 and gives you the model as either
// a glb or obj let them pick") An Edit Skater item's model written out as a .glb or an .obj (+ .mtl + the diffuse .png), read from the
// game data at that moment (CasSources: Skate 3's createacharacter.big and DLC, marquee.big, the Skate 2 / Skate 1 the player set up).
// Nothing is kept or converted for the game: this is a developer's copy for Blender and the like.
//
// The item: what a cosmetics pack's "model" takes (custom_cosmetics.hpp): an alias (custom_cosmetic_aliases(): skateboard, cigarette,
// backpack ...), a cas_db model name, or a code as Edit Skater's Ctrl+C copies it in developer mode, "0x<model>:0x<variant>" (the
// variant optional). The shape is the part's LOD 0 in its bind pose (no morphs, no skin), in metres, y up (glTF's and the game's);
// normals are the part's authored ones (else its tangent frame's, else the faces'), faces turned counter-clockwise. The variant (the
// one asked for, else the model's first with a diffuse map) gives the diffuse texture: embedded in the .glb, a .png beside the .obj.
// (user 2026-12-06: the Cropped Off-Shoulder eagle tee, 0xce5e5a4be565223d:0x2c7f3817001733b1, came out as the plain tee) A cosmetics
// pack's shape is the one Edit Skater draws: a mesh wear style's model (0xCE5E...) or an item with its own "mesh_file" exports the
// pack's .glb fitted to its base model (build_custom_cosmetic_geometry), not the base model's part file; a pack item's diffuse is its
// pack image.
#include "skate3/assets/cas_sources.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets {

enum class AssetExportFormat { glb, obj };

struct AssetExportResult {
    std::string model_name, slot;
    std::uint64_t model = 0, variant = 0;
    std::size_t vertices = 0, triangles = 0;
    bool textured = false;
    std::filesystem::path pack_mesh;          // the cosmetics pack's .glb the shape came from (empty: the game's part)
    std::vector<std::filesystem::path> files; // what was written (the .glb; the .obj, .mtl and .png)
    std::string summary() const;              // one line for the log / the launcher
};

// Writes `ref`'s model to `out` (its extension is set to the format's). Throws std::runtime_error saying what is wrong (an unknown
// alias or code, a model whose part file the data does not hold, a file that cannot be written).
AssetExportResult export_cas_asset(const CasSources&, std::string_view ref, AssetExportFormat, std::filesystem::path out);

} // namespace skate3::assets
