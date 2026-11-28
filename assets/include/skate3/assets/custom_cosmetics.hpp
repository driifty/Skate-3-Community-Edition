// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== Custom Cosmetics (HOST, Community Edition) ==== your own textures on the game's clothes and boards, as new items in Edit
// Skater. A cosmetics pack is a folder (local/cosmetics/<pack>/, which the launcher fills from its installed `cosmetics_texture`
// .sce mods, or a folder put there by hand) holding an info.json and its images:
//
//   { "id": "my_decks", "name": "My Decks", "version": "1.0.0", "type": "cosmetics_texture",
//     "cosmetic_data": [ { "image_file": "deck.png", "model": "skateboard", "name": "Skull Deck",
//                          "cosmetic_category": "skateboard", "thumbnail": "deck_thumb.png" } ] }
//
// Each entry is one item. `model` is the game's model the image goes on: an alias (custom_cosmetic_aliases(), e.g. "skateboard"
// = the stock deck, "longsleeve_male", "hoodie_female", "cap_male"), a cas_db model name ("windbreaker_closed_male"), or its
// 64-bit model id ("0x9ca4448c26d404ce"). The item is that model with the image as its diffuse texture; everything else (the
// normal / specular maps, the shader, the fit) comes from one of the model's own retail variants (`material`: an id to pick
// which, else the first one the shop lists, preferring a plain colour one). `cosmetic_category` (also spelled
// `comsetic_category`, the launcher example's original spelling) is optional: it only checks the model is that kind of item.
// Images and thumbnails are PNG or JPEG files under the pack's mod/ folder (or the pack folder itself).
//
// How it joins the game: apply_custom_cosmetics adds each item's material to the cas_db (a copy of the retail variant with the
// diffuse swapped for a texture id of its own), add_custom_cosmetic_parts adds an Edit Skater part for it (a copy of that
// variant's part: same slot, gender, menu and fit; its own name, thumbnail and wear-style group, never tinted, never locked).
// The ids are stable (FNV-1a of pack id + item) and marked (top 16 bits 0xCE5C material, 0xCE5D texture), so a saved skater
// wearing one finds it again; without the pack the slot takes its default part (CasSession::ensure_loaded).
#include "skate3/assets/skate_map.hpp"
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets {

struct CasDb;
namespace cac { class PartDb; }

// ==== PBR maps ==== an item's own surface maps, the files a PBR texture set comes with (Substance / Blender / Unreal exports):
// "normal_file" / "roughness_file" / "metallic_file" / "ao_file" / "emissive_file" in info.json, else found beside the image by
// name: <base>_normal (also _normal_dx, _nrm; _normal_gl / _normal_ogl: OpenGL green), _roughness (_rough), _metallic (_metalness,
// _metal), _ao (_occlusion, _ambientocclusion), _emissive (_emission), where <base> is the image's name without a colour suffix
// (_basecolor, _base_color, _albedo, _diffuse, _color, _col). Normal maps are DirectX style (green = down) unless
// "normal_format": "opengl" or an _gl name says otherwise. Any map present (or "shading": "pbr") draws the item with the host
// PBR shading instead of the retail character program; "shading": "game" keeps the retail program with the image as its diffuse.
struct CustomCosmeticMaps {
    std::filesystem::path normal, roughness, metallic, ao, emissive;
    bool normal_opengl = false;
    bool any() const { return !normal.empty() || !roughness.empty() || !metallic.empty() || !ao.empty() || !emissive.empty(); }
};
struct CustomCosmeticItem {
    std::string name, model, material, category, key; // as written (key: the item's "id", else its image_file)
    std::filesystem::path image, thumbnail;           // resolved files (thumbnail: the item's own, else a one-item pack's thumb.png;
                                                      // empty: the image is the thumbnail)
    CustomCosmeticMaps maps;
    bool pbr = false;                                 // drawn with the host PBR shading (maps present, or "shading": "pbr")
};
// The maps found beside `image` by name (the rules above), for a pack whose info.json names none.
CustomCosmeticMaps find_custom_cosmetic_maps(const std::filesystem::path& image);
struct CustomCosmeticPack {
    std::string id, name, version, author;
    std::filesystem::path root;
    std::vector<CustomCosmeticItem> items;
};
// One info.json (root: its folder). Throws std::runtime_error naming the problem (not JSON, not a cosmetics_texture pack, no
// items, a missing image ...). A bad entry fails the whole pack, so a pack never half loads.
CustomCosmeticPack parse_custom_cosmetic_pack(std::string_view info_json, const std::filesystem::path& root);
// Every pack folder under `dir` (sorted by folder name); a pack that fails is left out and its reason added to `log`.
std::vector<CustomCosmeticPack> read_custom_cosmetic_packs(const std::filesystem::path& dir, std::vector<std::string>* log = nullptr);

// The model aliases: a name, its cas_db slot and the retail model names it stands for (the first one the game data has wins).
struct CustomCosmeticAlias {
    std::string_view alias, slot, description;
    std::span<const std::string_view> models;
};
std::span<const CustomCosmeticAlias> custom_cosmetic_aliases();
// `category` -> the cas_db slots it allows (empty: unknown category).
std::vector<std::string_view> custom_cosmetic_category_slots(std::string_view category);

// An item resolved against the game's part data.
struct CustomCosmetic {
    std::string pack, pack_name, name, slot; // slot: cas_db slot name (SkateBoard, OuterTorso, ...)
    std::filesystem::path image, thumbnail;
    std::uint64_t model = 0, base_material = 0, material = 0, texture = 0;
    std::string model_name;                  // the cas_db model name
    CustomCosmeticMaps maps;
    bool pbr = false;
    // ==== wear styles ==== (HOST) the base variant's wear-style group on other models (a tee's hems, rolled-cuff jeans, a cap
    // worn backwards): each the same image on that model's variant of the group, Edit Clothing's styles of this item
    struct Style { std::uint64_t model = 0, base_material = 0, material = 0; std::string model_name; };
    std::vector<Style> styles;
};

// The packs folder: off (empty) until the game turns it on (main.cpp: local/cosmetics), so tools and tests that open the CAS
// data see the retail data only.
void set_custom_cosmetics_dir(std::filesystem::path dir);
std::filesystem::path custom_cosmetics_dir();

// Reads the packs (custom_cosmetics_dir) and adds every item that resolves to `db` (apply: materials; then, once the part table
// is loaded, the parts). Items that do not resolve are logged (CUSTOM_COSMETICS ...) and skipped. Returns how many were added.
// Calling it again replaces the registry (a new db).
std::size_t apply_custom_cosmetics(CasDb& db);
// The same from given packs (tests).
std::size_t apply_custom_cosmetics(CasDb& db, std::span<const CustomCosmeticPack> packs, std::vector<std::string>* log = nullptr);
// The registered items as Edit Skater parts (after PartDb::load_recipe). Returns how many were added.
std::size_t add_custom_cosmetic_parts(cac::PartDb& parts);
std::span<const CustomCosmetic> custom_cosmetics();

constexpr std::uint64_t custom_cosmetic_material_tag = 0xCE5Cull << 48, custom_cosmetic_texture_tag = 0xCE5Dull << 48;
constexpr bool is_custom_cosmetic_material(std::uint64_t id) { return (id >> 48) == 0xCE5Cu; }
constexpr bool is_custom_cosmetic_texture(std::uint64_t id) { return (id >> 48) == 0xCE5Du; }
const CustomCosmetic* custom_cosmetic_by_material(std::uint64_t material);
const CustomCosmetic* custom_cosmetic_by_material(std::string_view material_hex); // a Part::material
// The item's image as the part's diffuse texture (RGBA8, top-down; scaled to powers of two, at most 2048 a side). nullopt when
// the id is not a registered item's texture or its file cannot be read.
std::optional<SkateTexture> load_custom_cosmetic_texture(std::uint64_t texture);
const CustomCosmetic* custom_cosmetic_by_texture(std::uint64_t texture);
// The game's own shading (an item without PBR maps) reads its diffuse map's alpha as gloss: retail decks and clothes keep it low
// (about 16..32 of 255) with the surface's detail in it (grip grain, bolt holes, wear, fabric folds), never their graphic. A pack
// image's alpha is not that (an image without alpha reads 255: full gloss), so the item takes the alpha of the retail variant it is
// built on (`retail_diffuse`), resampled (bilinear) to the image's size; its colour stays the image's.
void copy_custom_cosmetic_gloss(SkateTexture& image, const SkateTexture& retail_diffuse);
// ==== cached builds ==== a built skater (<stem>.s3skater) with custom items keeps <stem>.cosmetics.txt beside it: per item its
// base variant, its shading and its files' sizes and times, under the version of the rules that build an item. A pack that changes
// (a new image, a map added, the pack removed) or new rules make that build out of date, so its cache rebuilds it.
// `materials`: the build's part materials (other ids are left out). save_...: writes the stamp, or removes it when the build has
// no custom item. ..._current: the stamp still matches; without one, true unless <stem>.profile.txt (the text the skater was built
// from) names a custom item (built before the stamps).
std::string custom_cosmetics_build_stamp(std::span<const std::uint64_t> materials);
void save_custom_cosmetics_build_stamp(const std::filesystem::path& skater, std::span<const std::uint64_t> materials);
bool custom_cosmetics_build_current(const std::filesystem::path& skater);
// Edit Skater thumbnails: the part's thumbnail name ("cosmetic-<material hex>"), and its picture fitted in w x h.
inline constexpr std::string_view custom_cosmetic_thumbnail_prefix = "cosmetic-";
bool is_custom_cosmetic_thumbnail(std::string_view name);
std::optional<SkateTexture> load_custom_cosmetic_thumbnail(std::string_view name, std::uint32_t width, std::uint32_t height);

// ==== PBR maps ==== the material maps of a PBR item (its `pbr`), for the part "Retail_<slot>": kind 11 the PBR strip (magic,
// flags, the emissive map's id and its own, patched by attach_material_maps; the emissive strength), 12 the base colour, 13 the
// normal map (when it has one), 14 occlusion / roughness / metallic packed in R / G / B at the base colour's size (a missing map:
// occlusion 1, roughness 0.8, metallic 0; a map's red channel is its value), 15 the emissive map (when it has one). `albedo` is
// the base colour too. Every image is scaled to powers of two of at most 2048 a side. Throws when the base colour cannot be read;
// a map that cannot be read is left out (logged).
struct CasPartMaterial;
CasPartMaterial build_custom_cosmetic_pbr_material(const CustomCosmetic& item, std::string_view slot);
// PNG / JPEG decode (WIC) of a whole image scaled to width x height (0 x 0: its own size, at most 4096 a side). RGBA8, top-down.
std::optional<SkateTexture> decode_image_file(const std::filesystem::path& path, std::uint32_t width = 0, std::uint32_t height = 0);
// PNG encode (WIC) of an RGBA8 top-down image (the cosmetics tool's templates). False when it cannot be written.
bool write_png_file(const std::filesystem::path& path, const SkateTexture& image);

} // namespace skate3::assets
