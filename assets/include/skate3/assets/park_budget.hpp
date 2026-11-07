// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== skate.Park editor ==== the Feng Shui budget (TU3): the memory-cost tables, the per-world memory limits, the three usage
// structs S1 / S2 / S3, the four bar floats + warning byte (0x8288F1B8, run every GodHand tick) and the CanPlace test
// (0x8288EF58). Everything is read from the user's own game data at run time: content/parkassets.big and the DLC packs
// (cas_sources.hpp find_dlc_bigs) for the recipe databases and their .toc, db.big (+ the packs' vaults, game_data.hpp
// load_attrib_database_with_dlc) for the world limits. Evidence: research/park_editor/remaining.md 2, operations.md 6; the
// decompiles + ASM in research/private/tu3/symbols/pe-ops/run2 (8288E328 .. 8288F1B8, 8287E898, 8287ED10, 8287F360, 8287F438),
// pe-ops/run5 (82BF3978, 82BF3B68, 82BF44F0), pe-rest/run6 (82C76BA8), pe-cursor/run1 (82881428).
// Labels: RECOVERED (read in TU3 code / data), INFERRED, PROVISIONAL.
//
// Block layout (dropper manager + 0x16F0, RECOVERED): S1 words +0x00..0x1C, S2 words +0x20..0x30, S3 words +0x34..0x48, the bars
// +0x4C, +0x50, +0x54, +0x58 (= G+0x173C .. G+0x1748, what 0x825119C8 draws) and the warning byte +0x5C (G+0x174C,
// IsFengShuiShowingWarning).
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/big_archive.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace skate3::assets {

// ---- 1. Memory-cost table: the .toc next to each recipe database (RECOVERED) ----
// 0x82881428 states 2 / 3: sub_8257F9B8 picks the newest data/content/recipe/{static,dynamic}/{static,dynamic}_db*.recipe over every
// mounted device (base + DLC packs carry cumulative copies _000, _005 .. _017; the highest number wins), 0x82BF44F0 loads it and the
// file with its extension replaced by ".toc". Format (big-endian, 0x82BF3978): char[4] "STOC", u32 version (1), u32 count, u32 0, then
// `count` 16-byte entries {u64 asset id, u32 main-memory bytes, u32 gfx-memory bytes} from offset 16, unsorted. TU3 reads only the
// count (+8) and the entries (+16); the magic / version are not checked (kept here for diagnostics).
struct ParkAssetCost {
    std::uint64_t asset_id = 0;
    std::uint32_t main_bytes = 0, gfx_bytes = 0;
};

struct ParkCostToc {
    std::string archive;   // file name of the archive holding the .toc ("" when none was found)
    std::string path;      // its entry path
    int number = -1;       // the cumulative copy's _NNN
    std::uint32_t magic = 0, version = 0;
    std::vector<ParkAssetCost> entries; // file order
    // 0x82BF3B68 (RECOVERED from the ASM: `ld r7, 0(r10); cmpld r7, r4`): linear scan, the FIRST entry whose whole 64-bit id
    // equals `asset_id`. (The decompile shows a 32-bit compare of the low word; the ASM compares all 64 bits, and the callers pass
    // the full id: `ld r3, 0x10(r26)` in 0x8288E430, `ld r3/r29` in 0x8287F438. Low words collide in the data: 1296 ids, 1033 low
    // words in static _017.) nullptr when absent.
    const ParkAssetCost* find(std::uint64_t asset_id) const;
    std::uint64_t total_main() const;
    std::uint64_t total_gfx() const;
};
// Throws std::runtime_error when the data is shorter than its header + count entries.
ParkCostToc parse_park_cost_toc(std::span<const std::uint8_t> toc);

struct ParkCostTable {
    ParkCostToc static_toc, dynamic_toc;
    // 0x8287ED10: the static db's TOC first, else the dynamic db's; false with (0, 0) when neither holds the id.
    bool lookup(std::uint64_t asset_id, std::uint32_t& main_bytes, std::uint32_t& gfx_bytes) const;
};
// The newest static and dynamic .toc across `archives` (parkassets.big first, then the DLC packs; an equal number keeps the first
// archive). The copy is chosen by its .recipe (what sub_8257F9B8 globs); a .toc without a .recipe beside it is used when no
// .recipe of that kind exists. A missing .toc leaves that table empty (TU3: count 0, every lookup fails).
ParkCostTable load_park_costs(std::span<const BigArchive* const> archives);

// ---- 2. A recipe item's asset ids (0x8287E898 -> 0x82C76BA8) ----
// 0x8287E898(id): (db, row) = 0x8287E588(id) (static db first, then dynamic), ModelName = row slot 11, ComponentName = row slot 8,
// then 0x82C76BA8(db+0xC composite assets, id, ModelName, ComponentName, out): nothing when either name is null; else the
// component (PooledString map at +0x50 -> +0x24, keyed by ComponentName) -> the mod (u64 map keyed by the recipe id) -> for each LOD
// (map, ascending key): its arena id (node +0x20) unless kInvalidAssetID (qword_830C13B8); then for each material instance (vector of
// 28-byte maps at LOD node +0x38) for each material variation (map, u64 key) for each sampler (map keyed by the channel, value u64
// at node +0x18): the texture id unless invalid. RECOVERED (ASM walk). Duplicates are kept: a texture bound to two channels or
// used by two material instances appears twice in the list.
// The port reads the authored .xml twin of the chosen .recipe (as cas_sources.hpp does for cas_db): <mod id> in <comp n>, each
// <lod arenaid>, each <matinst>'s <matvar id>, whose samplers are the <sp id chn> of the <mat id> with that id. INFERRED that the
// twin carries the same tree: the binary .recipe (what 0x82C79360 parses) stores the samplers inline per material variation as
// {u32 length, channel name, u64 id}, the same ids and channels as the XML <mat> (checked on 0x2c701717000300fc / ..f8 of
// ba_bigstairs_lrg_Downtown, static _017). Within one material instance a repeated <matvar id> and within one material a repeated
// chn are kept once (map semantics; none occurs in the data).
struct ParkRecipeAssets {
    struct Item {
        bool terrain = false;               // from the static db (a terrain piece) rather than the dynamic one (a DMO)
        std::string component, model_name;  // <comp n>, <mod n>
        std::vector<std::uint64_t> assets;  // the 0x82C76BA8 list, in its order
    };
    std::unordered_map<std::uint64_t, Item> items; // recipe ModelID -> item; an id in both dbs keeps the static one (0x8287E588)
    std::string static_path, dynamic_path;         // the XML files read
    const Item* find(std::uint64_t recipe_id) const;
    // 0x82882378 / the db test of 0x8288E430 / 0x8288EA18 / 0x8288EBE8: the row's db is the static db. An id neither db holds is
    // not terrain (0x8287E588 leaves db = 0; TU3 then dereferences a null row in 0x8287E898: here its asset list is empty).
    bool is_terrain(std::uint64_t recipe_id) const;
    std::span<const std::uint64_t> assets_of(std::uint64_t recipe_id) const; // empty when unknown
};
// Parses either XML (the authored twin); `terrain` marks the items. Throws std::runtime_error on an id that does not parse.
void add_park_recipe_assets(ParkRecipeAssets& into, std::string_view recipe_xml, bool terrain);
// The newest static_db / dynamic_db (chosen like load_park_costs: by .recipe number, the .xml beside it; else the newest .xml).
// Throws std::runtime_error when no archive has a static recipe XML.
ParkRecipeAssets load_park_recipe_assets(std::span<const BigArchive* const> archives);

// Sum of the TOC costs of an item's asset list as listed (duplicates counted): what 0x8287F438 adds for one candidate none of
// whose assets the park already holds. `found` = assets the TOC knows (0x8287ED10 true).
struct ParkItemCost {
    std::uint32_t main_bytes = 0, gfx_bytes = 0;
    std::size_t assets = 0, found = 0;
};
ParkItemCost park_recipe_cost(const ParkCostTable& costs, const ParkRecipeAssets& recipes, std::uint64_t recipe_id);

// ---- 3. Per-world memory limits (0x8288E328, defaults in 0x8288E430; RECOVERED) ----
// The world collection (class `world` 0xBC69C54E6E102D88, collection key sGameInfo.worldFile+0x1C): S1[0] = u32 attribute
// 957B82DDC172BA97 << 20, S1[1] = u32 attribute D66A899E3366601D << 20 (32-bit shift, as `slwi`), both 0 when the key is
// ~0 (no lookup) or the collection / attribute is missing (Attrib::Collection::GetData resolves through the parent chain; the
// DLC worlds inherit default_skateparks from db.big); then 0 -> 31457280 (30 MiB) and 104857600 (100 MiB).
struct ParkMemoryLimits {
    std::uint32_t main_bytes = 31457280u;  // S1[0]
    std::uint32_t gfx_bytes = 104857600u;  // S1[1]
    std::uint32_t main_mb = 0, gfx_mb = 0; // the attribute values read (0 = absent)
    bool collection_found = false;
};
inline constexpr std::uint64_t kParkWorldClass = 0xBC69C54E6E102D88ull;
inline constexpr std::uint64_t kParkMainMemoryLimitField = 0x957B82DDC172BA97ull;
inline constexpr std::uint64_t kParkGfxMemoryLimitField = 0xD66A899E3366601Dull;
ParkMemoryLimits park_memory_limits(const AttribDatabase& db, std::uint64_t world_collection_key);
ParkMemoryLimits park_memory_limits(const AttribDatabase& db, std::string_view world_collection_name); // attrib_hash64(name)

// ---- 4. The budget (0x8288E430 / 0x8288EA18 / 0x8288EBE8, bars 0x8288F1B8, CanPlace 0x8288EF58) ----
// What the host passes per tick (the bars) or for one placement test. `selection` is TU3's candidate list as given, duplicates
// included: for the bars 0x8288F048 = the recipe ids of the held / selected records whose +0x68 byte is set (or, while block+0x5D
// is set, the catalogue's streamed preview id); for CanPlace the caller's list (0x8288EE08: the one catalogue id).
struct ParkBudgetInput {
    ParkMemoryLimits limits;                        // S1[0], S1[1] of the current world
    std::span<const std::uint64_t> park_models;     // the model set (catalogue manager +0x4C): recipe ids AddPiece / the DMO
                                                    // spawn registered; any order, repeats ignored (0x8287F360 inserts into a set)
    std::span<const std::uint64_t> selection;       // the candidate list
    std::uint32_t dmo_count = 0;                    // S2[1]: DmoSim+0x1D50, the DMOs in the park
    std::uint32_t movable_dmo_models = 0;           // S2[4] - S2[1]: DmoSim model-map entries whose object answers vt+176 == 0
                                                    // (INFERRED "movable")
    std::uint32_t triangle_total = 0;               // S3[1]: terrain manager +0x3B50, committed collision triangles
    std::uint32_t piece_count = 0;                  // S3[4]: terrain manager +0x3B54, committed pieces
    // S3[2] (ghost flag 0): 0x82867638(id) for every terrain element of `selection` (the collision triangle count, 0x82865828, of
    // the first piece of the terrain manager carrying that id; 0 when none). Not set: 0.
    std::function<std::uint32_t(std::uint64_t)> triangle_cost;
    std::optional<std::uint32_t> explicit_triangles; // CanPlace with its ghost flag set: S3[2] = this value
};

struct ParkBudget {
    std::array<std::uint32_t, 8> s1{}; // [0],[1] limits; [2],[3] park assets (main, gfx); [4],[5] new terrain; [6],[7] new DMO
    std::array<std::uint32_t, 5> s2{}; // [0] 47, [1] DMOs, [2] DMOs in the list, [3] 48, [4] movable + [1]
    std::array<std::uint32_t, 6> s3{}; // [0] 200000, [1] triangles, [2] list triangles, [3] 748, [4] pieces, [5] terrain items
    float bar_4c = 0.f, bar_50 = 0.f;  // terrain bar: existing fill, new (translucent) extension
    float bar_54 = 0.f, bar_58 = 0.f;  // smackable (DMO) bar: existing fill, new extension
    bool warning = false;              // +0x5C: bar4C + bar50 > 0.75 || bar54 + bar58 > 0.75 (0.75 = float 0x821814A0)
    bool can_place = false;            // 0x8288EF58 over the same words: 0x8288E998 && 0x8288EB40 && 0x8288ED40

    // The ratios (fdivs of the u32 words; `f0 > f1 ? f0 : f1`, fcmpu): 0x8288E8C8 existing memory, 0x8288E860 new terrain memory,
    // 0x8288E930 new DMO memory.
    float existing_memory() const;
    float new_terrain_memory() const;
    float new_dmo_memory() const;
    // 0x825119C8 (flag 0 / 1): value A (the fill quad, 0 .. A*w) and value B (the extension quad, A*w .. (A+B)*w, drawn when B > 0).
    std::array<float, 2> terrain_bar() const { return {bar_4c, bar_50}; }
    std::array<float, 2> smackable_bar() const { return {bar_54, bar_58}; }
};

// The bars, warning byte and CanPlace from given words (pure arithmetic, single precision as TU3: fcfid / frsp / fdivs, the
// maxima as its fsel chains).
ParkBudget park_budget_from_words(const std::array<std::uint32_t, 8>& s1, const std::array<std::uint32_t, 5>& s2,
                                  const std::array<std::uint32_t, 6>& s3);
// S1 / S2 / S3 from the input, then park_budget_from_words.
//  S1: [2],[3] = TOC sum over the UNIQUE asset ids of every park model's list; the selection is made unique (64-bit compare) and
//      split by db (static = terrain); [4],[5] / [6],[7] = TOC sum over each candidate's list of the assets NOT in the park's asset
//      set (repeats inside the candidates are counted again, as 0x8287F438).
//  S2 / S3 count `selection` as given (no uniqueness).
ParkBudget compute_park_budget(const ParkCostTable& costs, const ParkRecipeAssets& recipes, const ParkBudgetInput& input);
// 0x8288EF58 alone (= compute_park_budget(...).can_place).
bool park_can_place(const ParkCostTable& costs, const ParkRecipeAssets& recipes, const ParkBudgetInput& input);

} // namespace skate3::assets
