// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== saves ==== The recipe of a CAC record rebuilt from its parts (research/SAVE_RECIPE_REGEN.md): what
// Character::CharacterEntity::Pack (sub_82C27388) writes when the game's Create-A-Skater closes (CASPresManager::Shutdown
// 0x8253B1A8), so a skater edited or made in the port looks the same in the game. The game renders the recipe, not the record's
// part list (SAVE_SKATER_TEAM_GRAPHICS.md 2.4).
//
// Inputs: the record's installed parts and its Customizations, and the cas_db database the port already reads from
// createacharacter.big (CasDb). Rules (all R on the samples): which slots get an asset list (hair hat / full variants, hidden
// socks, synthesized inner torso, removed glasses / jewellery / wrist items), the rendered material (AlternateMaterialName when
// the installed one is not IsUsedInGame), every LOD and material instance of the part, textures in FNV-1/32 order of the
// channel name, stamps as the decal texture, the record's Customizations with its stamps in key order.
// Two things are history, not derivable from the parts (CacRecipeHints, read from the previous recipe): which of the 23 blank
// logo placeholders each online graphic uses, and which lists still have a shipped default recipe's per-LOD shape.
// Measured: the port's rules give back 732 of 732 PS3 sample recipes byte for byte with the hints (assets/tests).
#include "skate3/assets/cas_parts.hpp"
#include "skate3/assets/save_cac.hpp"
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace skate3::assets {

struct CacRecipeHints {
    std::unordered_map<std::string, std::uint64_t> user_graphic_decals; // list slot -> its online graphic's placeholder decal id
    std::unordered_set<std::string> per_lod;                            // lists in a shipped default recipe's per-LOD shape
};
// The hints of a previous recipe ({} when it does not parse). Drop per_lod entries for slots whose part changed.
CacRecipeHints cac_recipe_hints(std::span<const std::uint8_t> recipe, const CasDb&);
// The recipe for this record, or nullopt when a part or material is not in the database (a DLC part without its cas_db): the
// caller keeps the old recipe then.
std::optional<std::vector<std::uint8_t>> build_cac_recipe(const CacRecordData&, const CasDb&, const CacRecipeHints& = {});

} // namespace skate3::assets
