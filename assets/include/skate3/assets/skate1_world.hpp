// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "skate3/assets/rx2_world.hpp"
#include "skate3/assets/skate2_world.hpp" // Skate2Location: BAM.loc is the same <LocationTable> XML

#include <array>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets {

inline constexpr std::string_view kSkate1WorldStem = "SanVanelonaSkate1";
// The Skate 1 data folder a path stands for: the player's Skate 1 disc image (mounted and read in place, its files are
// "<iso>/data/..."; Skate 1 has no DLC), or a folder holding content/world/stream/BAM.xst, .xsm and .xsf (that folder or its
// data/ subfolder, e.g. the August 2007 preview). nullopt when the path holds no San Vanelona stream.
std::optional<std::filesystem::path> resolve_skate1_data(const std::filesystem::path& path);
// resolve_skate1_data of the environment variable SKATE1_DATA (the deck viewer sets it from config.ini skate1_data).
std::optional<std::filesystem::path> find_skate1_data();

// Loose BAM stream of Skate 1 (the retail disc's data/content/world/stream, or the Xbox 360 Skate (2007) preview's).
struct Skate1WorldStats {
    std::size_t cells{};
    std::size_t slots{};
    std::size_t unique_assets{};         // visited
    std::uint64_t bytes_read{};
    std::size_t far_cells{};             // cells that are the far (level 1) copy of a near cell's box (BAM.xss)
    std::size_t far_models_skipped{};    // models / textures only a far cell holds: not visited
    std::size_t far_textures_skipped{};
};

// data_dir contains content/world/stream. The visitor receives the first copy
// of each asset in CMAP order and owns no bytes beyond the callback.
// The world holds every 200 m cell twice (BAM.xss: level 0 the near copy, level 1 the far copy of the same ground). Only the near
// copy is visited: the far copies' own models and textures are left out, or both would be drawn on top of each other
// (research/SKATE1_WORLD.md "Detail levels"). far_detail = true visits them too (diagnostics).
Skate1WorldStats visit_skate1_world(const std::filesystem::path& data_dir,
    const std::function<void(const AtocRecord&, std::span<const std::uint8_t>)>& visit, bool far_detail = false);

// ==== skate 1 world ==== the colour grade (research/SKATE1_WORLD.md "Colour grade"). Skate 1 grades the picture with nine 32^3
// colour cubes (data\colourcubes\cc_<name>.rgb in big/miscboot.big) and picks one by the camera's position from the world-painter
// layer 19 ("ColourCube"): per 128 m tile of the Sim arenas a quadtree (leaves down to 2 m) whose key is the region id of a cube.
// The nine region ids that name a cube (WorldPainter::LayerType::ColourCube's static data in the Skate 1 source: financial,
// suburbs, old town, park, urban res, danny, x games, plan b, outskirts).
inline constexpr std::array<std::uint32_t, 9> kSkate1ColourRegions{0x87, 0x88, 0x89, 0x8A, 0x8B, 0x8C, 0x96, 0x97, 0x99};
// The cube file name of a region id (cc_financial.rgb ...), empty for an id that is not a cube's.
std::string_view skate1_colour_cube_name(std::uint32_t region);
// A cube's raw bytes (Xbox 360 tiled volume, 32 x 32 x 32 x RGB = 98,304 bytes, RefPack-decoded) from the data folder's
// data/big/miscboot.big; empty when the archive or the cube is missing.
std::vector<std::uint8_t> read_skate1_colour_cube(const std::filesystem::path& data_dir, std::uint32_t region);

class Skate1ColourLayer {
public:
    // Takes the colour-cube tiles of one Sim arena (type 0x00EB000F records of layer 19: a quadtree 0x00EB0010 and a key table
    // 0x00EB0011). Any asset's bytes may be given (others are skipped); safe to call from several threads.
    void add_arena(std::span<const std::uint8_t> arena);
    // The region id painted at world (x, z), nullopt outside every painted tile (quadtree child order -x-z, -x+z, +x-z, +x+z).
    std::optional<std::uint32_t> region_at(float x, float z) const;
    std::size_t tile_count() const;
private:
    struct Tile {
        float x{}, z{}, half_x{}, half_z{};
        std::vector<std::array<std::uint16_t, 5>> nodes; // four children, then the key index (0xFFFF = none; children 0xFFFF = a leaf)
        std::vector<std::uint32_t> keys;
    };
    mutable std::mutex mutex_;
    std::vector<Tile> tiles_;
};

// ==== skate 1 world ==== BAM.loc of the data folder: the stream's <LocationTable> of named 4x4 transforms with the DIST_ zone
// category (the same XML as Skate 2's BAM_Sim.loc). Empty when the folder has none; throws when the file is not a location table.
std::vector<Skate2Location> read_skate1_locations(const std::filesystem::path& data_dir);

// Skate 1's free-roam teleports (research/SKATE1_WORLD.md "Teleports"): the named places of San Vanelona, each at a locator of
// BAM.loc. Three groups, in this order: Spots (the Z_<name> zone locators), Subway Stations (each station's *_subway100N_spawn)
// and Skate Shops (*_skateshop1001_spawn, old_town_punkshop_spawn). Places whose locator the stream lacks are left out, a group
// without places is dropped. HOST: the group and place titles (typed from the locator names; Skate 1's language table is not read).
// photo: the place's picture in Skate 1's own front end, "" when it has none: the file name (no extension) under
// source/images/locations of data/fe/screens.big, from the game's Free Skate location table (skate1_world.cpp).
struct Skate1TeleportGroup {
    std::string title; // "Spots", "Subway Stations", "Skate Shops"
    struct Place { std::string name, locator, title, photo; };
    std::vector<Place> places;
};
std::vector<Skate1TeleportGroup> skate1_teleport_groups(const std::vector<Skate2Location>& locations);
// The photo of a place by its name (the lower-case locator, Skate1TeleportGroup::Place::name); "" for none / an unknown place.
std::string_view skate1_place_photo(std::string_view place);
// A file of Skate 1's front-end archive data/fe/screens.big (BIG4, read in place): `path` under data/fe/, e.g.
// "source/images/locations/34_location_photo_library.rx2". Empty when the archive or the entry is missing.
std::vector<std::uint8_t> read_skate1_fe_file(const std::filesystem::path& data_dir, std::string_view path);
// A Skate 1 front-end picture as one RGBA image, rows top-down. The pictures are cut into DXT5 pieces (a location photo: 256 x 256
// and 128 x 256, "<n>.Texture" of the .rx2) that the picture's .geo places side by side (which piece is left differs by photo):
// joined here as the .geo's shapes lay them out. Without a readable .geo the first piece alone. nullopt when the .rx2 holds no
// texture; throws when a piece does not decode.
std::optional<SkateTexture> decode_skate1_photo(std::span<const std::uint8_t> rx2, std::span<const std::uint8_t> geo, std::string name = {});
// A location photo by name (skate1_place_photo): source/images/locations/<photo>.rx2 + .geo of the data folder's fe/screens.big.
std::optional<SkateTexture> read_skate1_photo(const std::filesystem::path& data_dir, std::string_view photo);

// What Skate 1's attribute database (data/db/skater.vlt + .bin, read in place; class `material_model`, the collection named by a
// world mesh's shader without its "model_" prefix: diffuseanimmap, decalmap, ...) says about a world material beyond its textures.
// RECOVERED from the database and Skate 1's shader source (research/SKATE1_WORLD.md "Scrolling signs" / "Wall decals"):
//  - uv_speed: `waterspeed`.xy of a material whose technique runs the effect `diffuseanimmap` (diffuseanimmap.psh samples the
//    diffuse at uv + waterspeed.xy x animationTime.x; animationTime.x = the world's seconds, WorldPresentation's update): the stock
//    tickers (0.1 and -0.1), the Matrix ticker, the X Games banner.
//  - decal: the technique's effect is `decalmap` or `decalincandescentmap`, the overlays drawn in their own pass after the world
//    (signs, banners and posters laid exactly on a wall); decal.vsh / decalincandescent.vsh pull the vertex toward the eye
//    (Out.Pos.z -= 0.0001 * Out.Pos.z) and the pixel's alpha is the diffuse texture's.
struct Skate1MaterialRule {
    std::array<float, 2> uv_speed{};
    bool decal = false;
    std::string effect; // the first technique's effect name
};
// The rules of the given shader names ("model_<collection>"); a shader without a collection, or with neither rule, is left out.
// Empty when the database is missing. Throws on a malformed database.
std::vector<std::pair<std::string, Skate1MaterialRule>> read_skate1_material_rules(const std::filesystem::path& data_dir, std::span<const std::string> shaders);

} // namespace skate3::assets
