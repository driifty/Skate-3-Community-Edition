// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== saves ==== The skaters in a profile save: CACBackEnd::Data v8 (group 0x00009946, leaf 0x631BF1BC; SaveData 0x825199B8,
// LoadData 0x82519878). Five Create-A-Skater records (slot 0 the player, 1..4 the other team characters) and the four cached
// online graphics. Field tables, consumers and checks: research/SAVE_SKATER_TEAM_GRAPHICS.md section 2. Every byte is kept: a
// decoded component encodes back to its exact tuples (assets/tests/memcard_save_tests.cpp checks it on every sample save).
// The mapping to the editor's cac::Record is cac::record_from_save / record_to_save (create_skater.hpp).
#include "skate3/assets/memcard_save.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace skate3::assets {

inline constexpr std::uint32_t kCacGroupTag = 0x00009946u, kCacTag = 0x631BF1BCu, kCacVersion = 8;
inline constexpr std::uint64_t kCacInvalidPart = 0x01678C4862139059ull; // _CACPartID kInvalidPartID (both halves)

struct CacPartId {
    std::uint64_t model = kCacInvalidPart, material = kCacInvalidPart;
    bool valid() const { return model != kCacInvalidPart || material != kCacInvalidPart; }
    bool operator==(const CacPartId&) const = default;
};
// Customizations v6 (Serialize 0x82C2CF38, Deserialize 0x82C2D278), the block at the end of a record (and inside its recipe).
struct CacCustomizations {
    struct Colour { std::uint32_t slot = 0; std::array<float, 3> base{}, highlight{}; CacPartId part; }; // the rendered tint
    struct Stamp {
        std::string path;                       // Misc part MaterialVariantName, or the web address of an online graphic
        CacPartId part;                         // the part it is printed on (0 Hat, 1 OuterTorso, 2 SkateBoard, 3 Arm, 4 Leg)
        std::uint64_t stamp_material = kCacInvalidPart;
        // non-zero: an online graphic (path = URL; the save caches at most four of them). The raw byte: a hand-edited save
        // (1EYEDBATMAN) has a text byte here, which the game reads as true
        std::uint8_t user_gen = 0;
        std::uint8_t key = 0;                   // 0 hat, 1 shirt, 2 board, 3 upper tattoo, 4 lower tattoo
    };
    std::uint32_t version = 6;
    bool male = true;
    std::uint32_t colour_max = 13, stamp_max = 5;
    std::vector<Colour> colours;                // 13, slot order 0..12
    std::vector<Stamp> stamps;                  // <= 5, one per key
    std::vector<float> morphs;                  // 19 raw values, index = cac_morph_params zone
    std::array<std::uint32_t, 5> locations{0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
    std::array<std::array<float, 4>, 5> placements{};   // {rotation rad, scale, translate x, translate y}
    bool topless = false;
};
// One CACRecord stream v8 (Serialize sub_82DE0738, Deserialize 0x82DE0408).
struct CacRecordData {
    std::uint32_t version = 8, recipe_version = 12;
    std::vector<std::uint8_t> recipe;           // CharacterEntity::Pack output: what the game renders (opaque here)
    float truck = .7f, wheel = .7f;
    std::uint32_t hat_type = 0, stance = 0, style = 3, posture = 0;
    std::array<std::uint32_t, 4> gestures{0, 1, 2, 3};
    bool male = true;
    std::uint32_t unk8236 = 1;                  // always 1 (meaning NF)
    std::array<std::uint8_t, 64> skin_normal{}; // NUL-terminated body name ("average"), stale bytes after it kept
    std::vector<std::uint8_t> thumbnail = std::vector<std::uint8_t>(15000, 0); // JPEG 160 x 320 prefix of thumb_size bytes
    std::uint32_t thumb_size = 0;
    std::array<CacPartId, 26> installed{};      // PARTSLOT order == cac::Slot
    std::array<std::vector<CacPartId>, 26> owned;
    std::vector<std::uint8_t> owned_pad;        // the (6000 - owned) x 16 filler bytes after the lists, as read
    std::array<std::uint64_t, 13> colour_ids{}; // cac_colour collection keys per COLOURIZED_SLOT, ~0 = none
    std::vector<std::uint8_t> closet;           // Closet v1: last worn male / female, two Outfit v4 (17,763 bytes each), raw
    CacCustomizations custom;
    std::vector<std::uint8_t> trailing;         // bytes after the customizations (none in retail data)
    std::vector<std::uint8_t> unparsed;         // the whole stream when it did not parse: written back as is, the fields above unset
    std::string body() const;                   // skin_normal up to its NUL
    void set_body(std::string_view);            // keeps the stale bytes after the NUL when the name is unchanged
    // CACRecord::Init 0x82DDEBF8 + the reset sub_82DDE700 + sub_82519538 (a fresh slot): no parts, no recipe, colour ids -1, the
    // closet in its emptied state (two outfits, last worn -1; the emptied outfit's exact contents are I)
    static CacRecordData fresh(bool male);
    CacRecordData() { colour_ids.fill(~std::uint64_t(0)); }
};
struct CacUserGraphic {                         // a cached online graphic (RW4 / rx2, 256 x 256 DXT5 + mip, I)
    std::vector<std::uint8_t> data = std::vector<std::uint8_t>(86016, 0);
    std::uint32_t length = 0;                   // valid bytes of data (0x14228), 0 = empty slot
    std::array<std::uint8_t, 256> url{};        // NUL-terminated web address, stale bytes kept
    std::array<float, 4> colour{};              // meaning NF
};
struct CacBackEndData {
    std::array<std::optional<CacRecordData>, 5> records; // an empty optional = the slot's valid flag 0
    std::uint32_t user_gen_version = 3;
    std::array<CacUserGraphic, 4> graphics;
    // The tuples after the graphics (none in retail saves). When the graphics block does not have the retail shape (4 x {86016,
    // 4, 256, 4, 4, 4, 4} bytes) every tuple after the version word is kept here instead and graphics_present is false.
    std::vector<std::vector<std::uint8_t>> extra;
    bool graphics_present = true;
};

// A record that does not parse is kept whole (CacRecordData::unparsed); a malformed component throws std::runtime_error.
CacBackEndData decode_cac_backend(const MemcardChunk& leaf);
// Replaces leaf.tuples (and version). Every slot that holds a record is written with its valid flag set. The game itself writes
// a slot only when cac_record_valid holds, so a record the port made without a recipe (CacRecordData::fresh, record_to_save)
// loads in the game as a slot that IsCharacterValid rejects (the game then treats the slot as having no skater, I), while the
// port reads it back in full.
void encode_cac_backend(const CacBackEndData&, MemcardChunk& leaf);
CacRecordData decode_cac_record(std::span<const std::uint8_t>);
std::vector<std::uint8_t> encode_cac_record(const CacRecordData&);
std::vector<std::uint8_t> encode_cac_customizations(const CacCustomizations&); // the block alone (also embedded in the recipe)
// A record the game counts as a skater (IsCharacterValid 0x82519BD0: a head part and a recipe).
bool cac_record_valid(const CacRecordData&);

} // namespace skate3::assets
