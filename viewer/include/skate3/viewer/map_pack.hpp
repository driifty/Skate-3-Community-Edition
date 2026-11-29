// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// HOST (Community Edition, research/CUSTOM_MAPS.md "Map packs"): a map pack (.s3map), the one file a custom map is shared as.
// Made only by the game (`skate 3.exe --pack-map <map.blend>`, the add-on's Pack for Sharing): Blender exports the map as for
// playing it, then the game builds the pack from that export and seals it. One way: a pack holds no .blend and nothing reads a
// map back out of it. Sealed: its sections are encrypted and authenticated (AES-256-GCM) with a key only the game carries
// (online::map_pack_secret(), derived from the release key at build time), so a pack changed after it was packed, or one some
// other tool wrote, is refused instead of played.
//
//   "S3MP", u32 version (2), u8 id[16] (random), u32 section count, u32 META size; META (UTF-8 key=value lines, readable
//   without the key: name, title, packed, gameplay); then on 16-byte boundaries the table, per section {4-char tag, u32 packing
//   (0 stored, 1 XPRESS Huffman, 2 LZMS), u64 size unpacked, u64 offset, u64 size stored}, and the sections: each
//   AES-256-GCM(HMAC-SHA256(key, "s3map v2\0" + id), nonce = SHA-256(id + tag)[0..12), associated data = the header, META and
//   the section's tag and packing) of its S3CM file, then the 16-byte tag.
//   MARK  INFO (the .blend's file name only), OBJS, PREV (Blender's view from above, or the game's own from a Map Picture camera:
//         replace_map_pack_picture) and GAME (the gameplay hash): what the map lists read, small (XPRESS).
//   MAP   every other chunk of the export: TEXB (BC1 / BC3 with every mip) instead of TEXS, MESH with identical vertices
//         welded and its levels of detail (LODS: 32 m cells, each piece simplified twice, drawn from 48 m and 128 m away), MATS,
//         EMIS, LITE, LITX, GLOW, RAIL, COLL as exported.
#include "skate3/assets/custom_map.hpp"
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace skate3::viewer {

inline constexpr std::uint32_t map_pack_version = 2;
using MapPackKey = std::array<std::uint8_t, 32>;

// The key this game seals and opens packs with: set once at start from online::map_pack_secret() (all zero until then, and in
// a build without the release key: such a build's packs open only in such builds).
void set_map_pack_key(const MapPackKey& key);
const MapPackKey& map_pack_key();

struct MapPackReport {
    std::uint64_t bytes = 0;        // the pack
    std::uint64_t export_bytes = 0; // the export it was made from
    std::uint64_t map_bytes = 0;    // its MAP section unpacked
    std::size_t vertices = 0, welded = 0, textures_bc = 0, textures_rgba = 0;
    std::size_t lod_cells = 0, lod_full = 0, lod_level1 = 0, lod_level2 = 0; // the levels of detail: cells, triangles per level
    std::string gameplay;           // gameplay_hash_of_export
    std::string picture;            // where its picture came from (custom_map_world build_map_pack)
    double seconds = 0.0;
};

// A pack of an export (an S3CM file as Blender's export writes it: the game's cache of a .blend) named `name`, written to `out`
// (through a temporary file). Throws std::runtime_error with a sentence for the player.
MapPackReport write_map_pack(const std::filesystem::path& export_file, const std::filesystem::path& out, const std::string& name,
                             const MapPackKey& key);

// The pack's picture (its MARK section's PREV) replaced by `picture` (RGBA8, rows top-down) and the pack sealed again under a new
// id; the map section is copied as it is. Throws std::runtime_error.
void replace_map_pack_picture(const std::filesystem::path& pack, const assets::custom_map::Texture& picture, const MapPackKey& key);

// A pack's map, its sections opened and checked with `key`. Throws std::runtime_error with a sentence for the player: a pack
// changed since it was packed, sealed by another build, or of another pack version is refused. `markers_only`: the title, sky,
// markers and picture (the small MARK section only).
assets::custom_map::File read_map_pack(const std::filesystem::path& pack, bool markers_only, const MapPackKey& key);

// The pack's META lines (readable without the key; authenticated only when a section is opened). Empty for a file that is not
// a pack.
std::string map_pack_meta(const std::filesystem::path& pack, std::string_view key_name);

// SHA-256 (64 hex digits) of a map's gameplay data: its MATS, COLL, RAIL and OBJS chunks (each tag, size and payload, in that
// order) as the export wrote them. A pack keeps them byte for byte, so a .blend's export and its pack give the same; any change
// to what can be skated (a wall, a rail, a surface, a challenge box or its rules) gives another. Online games of custom maps
// are keyed on it. Of an S3CM file:
std::string gameplay_hash_of_export(const std::filesystem::path& s3cm);
// Of a pack: the one sealed in its MARK section (checked against its own data whenever the whole map is read).
std::string map_pack_gameplay_hash(const std::filesystem::path& pack, const MapPackKey& key);

} // namespace skate3::viewer
