// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== full characters ==== (HOST, Community Edition; user 2026-12-08: "can you add support for full character swaps, where theres a
// new complete section in body mods, where you can pick full characters that load from a glb file including allowing the person to
// change the skeleton, add the skeleton into the blender cosmentic plugin"; asked: bones may be moved or resized and extra bones hang
// off the game's ones, the glb is the whole look (the board stays the skater's own), and other players get it streamed: "limit it to a
// set amount of verts if its too many just load default skater, and allow a toggle in other that turns off custom mesh rendering")
//
// A cosmetics pack entry with "character": true (custom_cosmetics.hpp's pack format) is a whole skater in one .glb:
//   {"id": "robot", "name": "Robot", "character": true, "gender": "male", "mesh_file": "robot.glb", "thumbnail": "robot_thumb.png"}
// Body Mods > Characters lists them; the picked one is the skater (Record::character, the "character" line of the profile text).
//
// The glb: its meshes skinned to ONE skin (an armature), triangles with UVs, up to four weights a vertex, each primitive's material a
// glTF PBR material (base colour, normal, metallic / roughness, occlusion, emissive: images embedded in the .glb).
// The skeleton is the skin's joints. A joint named as one of the game skater's joints (case aside: Hips, Spine, LeftArm ...) is
// DRIVEN: the game's animation turns it. Any other joint is an EXTRA (a tail, ears, a chain): it must hang under a driven joint and
// rides its parent rigidly. Every joint's rest position is the glb's own (its inverse bind matrix's inverse), so bones may be moved,
// longer or shorter than the game's: a tall, short or long-armed character.
//
// How it moves (retarget_full_character_poses, applied where the renderer takes a skin's joint poses): the skin carries the game's
// inverse binds for its driven joints, so the host poses it exactly as it poses the game's skater (S = posed * inverse bind). Each
// S's 3 x 3 part is that bone's turn from the game's rest pose (R); the character's joints are placed by those turns from its own
// rest positions down its own hierarchy:
//   p'(root) = S(root) * rest(root);   p'(j) = p'(parent) + R(parent) (rest(j) - rest(parent));   S'(j) = [R(j) | p'(j) - R(j) rest(j)]
// with R(j) the turn of S(j) for a driven joint and its parent's for an extra one (so an extra joint's S' is its parent's). Only the
// turns cross over: the game's joint translations (a stretched bone, the jaw's slide) do not; the hips follow the game's, moved by
// the rest difference turned with them (longer legs stand taller).
#include "skate3/assets/skater_model.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets {

// A pack's "character": true entry as written (custom_cosmetics.cpp parses it).
struct FullCharacterEntry {
    std::string key, name;                  // "id" (else the mesh file's name), "name" (else the mesh's stem)
    bool female = false;                    // "gender": "female" / "male": the game skeleton it is built on
    std::filesystem::path mesh, thumbnail;  // "mesh_file" (a .glb), "thumbnail" (empty: none)
};

// A registered character (apply_custom_cosmetics registers every pack's).
struct FullCharacter {
    std::string pack, pack_name, key, name;
    std::uint64_t id = 0; // full_character_tag | the low 48 bits of FNV-1a(pack id "\n" key): stable, saved with the skater
    bool female = false;
    std::filesystem::path mesh, thumbnail;
};
constexpr std::uint64_t full_character_tag = 0xCE61ull << 48;
constexpr bool is_full_character(std::uint64_t id) { return (id >> 48) == 0xCE61u; }
std::uint64_t full_character_id(std::string_view pack, std::string_view key);
// A character id as the record and the profile text write it (16 lower-case hex digits, "ce61..."): its value, else nullopt.
std::optional<std::uint64_t> parse_full_character(std::string_view hex);
inline bool full_character_hex(std::string_view hex) { return parse_full_character(hex).has_value(); }
void set_full_characters(std::vector<FullCharacter>); // (apply_custom_cosmetics)
std::vector<FullCharacter> full_characters();          // in pack order
std::optional<FullCharacter> full_character(std::uint64_t id);

// ---- the glb ----
inline constexpr std::size_t full_character_max_vertices = 250000, full_character_max_joints = 255, full_character_max_materials = 16;
inline constexpr std::uint32_t full_character_max_image_side = 2048;
struct FullCharacterGlb {
    struct Joint {
        std::string name;
        std::int32_t parent = -1;          // an index into joints (parents come first), -1 for the root
        std::array<float, 3> rest{};       // the joint's rest position, the game's model space (metres, y up)
    };
    struct Material {
        std::string name;
        std::optional<SkateTexture> base, normal, metal_rough, occlusion, emissive; // RGBA8 top-down, as the glb holds them
        std::array<float, 4> colour{1, 1, 1, 1};
        float metallic = 0.f, roughness = 1.f;
        std::array<float, 3> emissive_factor{};
        int alpha = 0;                     // 0 opaque, 1 MASK (cutoff), 2 BLEND
        float cutoff = 0.5f;
    };
    struct Primitive {
        std::uint32_t material = 0;        // into materials
        std::vector<std::array<float, 3>> positions, normals; // normals: unit, or all zero when the glb has none
        std::vector<std::array<float, 2>> uvs;
        std::vector<std::array<std::uint8_t, 4>> joints;      // into joints
        std::vector<std::array<float, 4>> weights;            // summing to one
        std::vector<std::uint32_t> indices;
        bool has_normals = true;
    };
    std::vector<Joint> joints;
    std::vector<Material> materials;
    std::vector<Primitive> primitives;
    std::size_t vertex_count() const;
    std::size_t triangle_count() const;
};
// Reads and checks a character .glb (custom_cosmetics.cpp: the packs' glb reader). Throws std::runtime_error naming the problem: not a
// glb, no skin or more than one, a primitive without UVs or weights, a joint loop, too many joints / vertices / materials ...
FullCharacterGlb read_full_character_glb(const std::filesystem::path&);

// ---- the skater ----
// `reference`: the game's skater of the character's gender (the default skater composed: its skin's joints, parents and inverse
// binds name the driven joints and give their binds; its winding the game's front faces). Joints are put in parent-first order.
// Throws when the glb's skeleton cannot be posed: no driven joint, an extra root, a driven joint under an extra one.
struct FullCharacterBuild {
    SkaterModel model;              // its skin's rest / driven set (native frames; one material "Retail_FullCharacter<n>" per glb material)
    std::vector<MaterialMap> maps;  // the host PBR maps of every material (kinds 11, 12, 13, 14, 15)
    std::size_t driven = 0, extra = 0, moved = 0; // moved: driven joints whose rest is more than 5 mm off the game's
};
FullCharacterBuild build_full_character(const FullCharacterGlb&, const SkaterModel& reference, std::string_view what);

// Per frame: the host's skinning matrices of `skin`'s joints (column-major, as for the game's skater) made the character's (see the
// top). Does nothing for a skin without a rest set, or poses of another size.
void retarget_full_character_poses(const SkaterModel::Skin& skin, std::span<std::array<float, 16>> poses);

} // namespace skate3::assets
