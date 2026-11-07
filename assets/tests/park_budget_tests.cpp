// SPDX-License-Identifier: GPL-3.0-only
// ==== skate.Park editor ==== the Feng Shui budget (park_budget.hpp; TU3 0x8288E430 / 0x8288EA18 / 0x8288EBE8, bars 0x8288F1B8,
// CanPlace 0x8288EF58; research/park_editor/remaining.md 2, operations.md 6).
// Synthetic tests always run: the bar formulas on hand-made words, the warning byte at > 0.75, the CanPlace limits (memory,
// 47 / 48 DMOs, 200000 triangles, 748 pieces), the S1 asset-level "not already in the park" rule, the TOC lookup (64-bit ids),
// the recipe XML expansion. Optional args: the game data folder (content/parkassets.big, big/db.big) and the DLC folder (else
// find_dlc_bigs()): the retail .toc tables, recipe asset lists and per-world memory limits are checked against known values.
// "-" or no first argument: the retail part is skipped with a message.
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/cas_sources.hpp"
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/park_budget.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace skate3::assets;
namespace fs = std::filesystem;

namespace {
int g_failures = 0;
#define CHECK(cond)                                                                                                            \
    do {                                                                                                                       \
        if (!(cond)) {                                                                                                         \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                        \
            ++g_failures;                                                                                                      \
        }                                                                                                                      \
    } while (0)
#define CHECK_EQ(a, b)                                                                                                         \
    do {                                                                                                                       \
        const auto va_ = (a);                                                                                                  \
        const auto vb_ = (b);                                                                                                  \
        if (!(va_ == vb_)) {                                                                                                   \
            std::printf("FAIL %s:%d: %s == %s (%llu vs %llu)\n", __FILE__, __LINE__, #a, #b, static_cast<unsigned long long>(va_), \
                        static_cast<unsigned long long>(vb_));                                                                 \
            ++g_failures;                                                                                                      \
        }                                                                                                                      \
    } while (0)
using S1 = std::array<std::uint32_t, 8>;
using S2 = std::array<std::uint32_t, 5>;
using S3 = std::array<std::uint32_t, 6>;
constexpr S1 kNoMemory{1000, 1000, 0, 0, 0, 0, 0, 0};
constexpr S2 kNoDmos{47, 0, 0, 48, 0};
constexpr S3 kNoTerrain{200000, 0, 0, 748, 0, 0};

void test_bars() {
    // E8C8 = max(300/1000, 200/2000) = 0.3, E860 = max(100/1000, 600/2000) = 0.3, E930 = max(50/1000, 0) = 0.05
    const S1 s1{1000, 2000, 300, 200, 100, 600, 50, 0};
    const S2 s2{47, 10, 2, 48, 24};
    const S3 s3{200000, 50000, 20000, 748, 187, 2};
    const auto b = park_budget_from_words(s1, s2, s3);
    CHECK(b.existing_memory() == 300.f / 1000.f);
    CHECK(b.new_terrain_memory() == 600.f / 2000.f);
    CHECK(b.new_dmo_memory() == 50.f / 1000.f);
    CHECK(b.bar_4c == 0.3f);             // max(E8C8 0.3, 50000/200000, 187/748)
    CHECK(b.bar_50 == 600.f / 2000.f);   // max(E860 0.3, 0.1, 2/748)
    CHECK(b.bar_54 == 0.5f);             // max(E8C8 0.3, 10/47, 24/48)
    CHECK(b.bar_58 == 50.f / 1000.f);    // max(E930 0.05, 2/47, 2/48)
    CHECK(!b.warning);                   // 0.6 and 0.55
    CHECK(b.can_place);
    CHECK(b.terrain_bar()[0] == b.bar_4c && b.terrain_bar()[1] == b.bar_50);
    CHECK(b.smackable_bar()[0] == b.bar_54 && b.smackable_bar()[1] == b.bar_58);
    // each term of a bar can be the maximum
    CHECK(park_budget_from_words(kNoMemory, kNoDmos, S3{200000, 150000, 0, 748, 10, 0}).bar_4c == 0.75f);
    CHECK(park_budget_from_words(kNoMemory, kNoDmos, S3{200000, 0, 0, 748, 561, 0}).bar_4c == 561.f / 748.f);
    CHECK(park_budget_from_words(kNoMemory, kNoDmos, S3{200000, 0, 0, 748, 0, 187}).bar_50 == 0.25f);
    CHECK(park_budget_from_words(kNoMemory, kNoDmos, S3{200000, 0, 40000, 748, 0, 1}).bar_50 == 0.2f);
    CHECK(park_budget_from_words(kNoMemory, S2{47, 0, 0, 48, 12}, kNoTerrain).bar_54 == 0.25f);
    CHECK(park_budget_from_words(kNoMemory, S2{47, 47, 0, 48, 47}, kNoTerrain).bar_54 == 1.0f);
    CHECK(park_budget_from_words(kNoMemory, S2{47, 0, 3, 48, 0}, kNoTerrain).bar_58 == 3.f / 47.f); // S2[2]/47 > S2[2]/48
    CHECK(park_budget_from_words(S1{1000, 2000, 0, 1000, 0, 0, 0, 0}, kNoDmos, kNoTerrain).bar_54 == 0.5f); // memory feeds bar 54
    CHECK(park_budget_from_words(S1{1000, 2000, 0, 0, 0, 0, 0, 1500}, kNoDmos, kNoTerrain).bar_58 == 0.75f);
}

void test_warning() {
    // terrain: 0.5 + 0.25 = 0.75 is not > 0.75; one more triangle is
    CHECK(!park_budget_from_words(kNoMemory, kNoDmos, S3{200000, 100000, 50000, 748, 0, 0}).warning);
    CHECK(park_budget_from_words(kNoMemory, kNoDmos, S3{200000, 100000, 50001, 748, 0, 0}).warning);
    // smackable: 36/48 = 0.75 exactly, then one DMO in the selection
    CHECK(!park_budget_from_words(kNoMemory, S2{47, 0, 0, 48, 36}, kNoTerrain).warning);
    CHECK(park_budget_from_words(kNoMemory, S2{47, 0, 1, 48, 36}, kNoTerrain).warning);
    // memory alone (E8C8 feeds both the terrain and the smackable fill)
    CHECK(!park_budget_from_words(S1{1000, 1000, 750, 0, 0, 0, 0, 0}, kNoDmos, kNoTerrain).warning);
    CHECK(park_budget_from_words(S1{1000, 1000, 750, 0, 1, 0, 0, 0}, kNoDmos, kNoTerrain).warning);
    CHECK(park_budget_from_words(S1{1000, 1000, 750, 0, 0, 0, 0, 1}, kNoDmos, kNoTerrain).warning);
}

void test_can_place() {
    const auto ok = [](const S1& s1, const S2& s2, const S3& s3) { return park_budget_from_words(s1, s2, s3).can_place; };
    CHECK(ok(kNoMemory, kNoDmos, kNoTerrain));
    // 748 pieces: existing + new <= 1.0
    CHECK(ok(kNoMemory, kNoDmos, S3{200000, 0, 0, 748, 374, 374}));
    CHECK(!ok(kNoMemory, kNoDmos, S3{200000, 0, 0, 748, 374, 375}));
    CHECK(ok(kNoMemory, kNoDmos, S3{200000, 0, 0, 748, 748, 0}));
    CHECK(!ok(kNoMemory, kNoDmos, S3{200000, 0, 0, 748, 748, 1}));
    // 200000 collision triangles
    CHECK(ok(kNoMemory, kNoDmos, S3{200000, 100000, 100000, 748, 0, 1}));
    CHECK(!ok(kNoMemory, kNoDmos, S3{200000, 100000, 100001, 748, 0, 1}));
    CHECK(!ok(kNoMemory, kNoDmos, S3{200000, 200000, 1, 748, 0, 1}));
    // the max inside each half: 0.5 triangles vs 0.25 pieces existing + 0.5 new
    CHECK(ok(kNoMemory, kNoDmos, S3{200000, 100000, 0, 748, 187, 374}));
    CHECK(!ok(kNoMemory, kNoDmos, S3{200000, 100000, 0, 748, 187, 375}));
    // DMOs: new max(n/47, n/48) + existing max(e/47, (movable + e)/48)
    CHECK(ok(kNoMemory, S2{47, 0, 47, 48, 0}, kNoTerrain));
    CHECK(!ok(kNoMemory, S2{47, 0, 48, 48, 0}, kNoTerrain));
    CHECK(ok(kNoMemory, S2{47, 47, 0, 48, 47}, kNoTerrain));
    CHECK(!ok(kNoMemory, S2{47, 47, 1, 48, 47}, kNoTerrain));
    CHECK(ok(kNoMemory, S2{47, 24, 0, 48, 48}, kNoTerrain));  // 24 DMOs + 24 movable models: 48/48
    CHECK(!ok(kNoMemory, S2{47, 24, 1, 48, 48}, kNoTerrain));
    // memory: E8C8 + E860 and E8C8 + E930, each the max of main / limit A and gfx / limit B
    CHECK(ok(S1{1000, 1000, 500, 0, 500, 0, 0, 0}, kNoDmos, kNoTerrain));
    CHECK(!ok(S1{1000, 1000, 500, 0, 501, 0, 0, 0}, kNoDmos, kNoTerrain));
    CHECK(ok(S1{1000, 1000, 500, 0, 0, 0, 500, 0}, kNoDmos, kNoTerrain));
    CHECK(!ok(S1{1000, 1000, 500, 0, 0, 0, 501, 0}, kNoDmos, kNoTerrain));
    CHECK(!ok(S1{1000, 1000, 0, 600, 0, 0, 0, 401}, kNoDmos, kNoTerrain));
    CHECK(ok(S1{1000, 1000, 0, 600, 0, 0, 0, 400}, kNoDmos, kNoTerrain));
    CHECK(ok(S1{1000, 1000, 500, 0, 500, 0, 500, 0}, kNoDmos, kNoTerrain)); // new terrain and new DMO memory are separate tests
    // a full bar does not block when nothing new is added
    CHECK(ok(S1{1000, 1000, 1000, 1000, 0, 0, 0, 0}, kNoDmos, kNoTerrain));
    CHECK(!ok(S1{1000, 1000, 1001, 0, 0, 0, 0, 0}, kNoDmos, kNoTerrain));
}

void test_toc_lookup() {
    ParkCostTable t;
    t.static_toc.entries = {{0x1111111100000005ull, 7, 70}, {0x2222222200000005ull, 9, 90}, {0xAAull, 1, 2}};
    t.dynamic_toc.entries = {{0xAAull, 100, 200}, {0xBBull, 3, 4}};
    std::uint32_t m = 0, g = 0;
    CHECK(t.lookup(0x2222222200000005ull, m, g) && m == 9 && g == 90); // all 64 bits compared (ASM cmpld)
    CHECK(t.lookup(0xAAull, m, g) && m == 1 && g == 2);               // static first
    CHECK(t.lookup(0xBBull, m, g) && m == 3 && g == 4);
    CHECK(!t.lookup(0x3333333300000005ull, m, g) && m == 0 && g == 0);
    // STOC parse
    std::vector<std::uint8_t> bytes{'S', 'T', 'O', 'C', 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 0};
    const auto put = [&](std::uint64_t v, int n) { for (int k = n - 1; k >= 0; --k) bytes.push_back(static_cast<std::uint8_t>(v >> (8 * k))); };
    put(0x2C701707000304EBull, 8); put(8860, 4); put(2812, 4);
    put(0x2F839DFB5F82C2F1ull, 8); put(568, 4); put(196608, 4);
    const auto toc = parse_park_cost_toc(bytes);
    CHECK(toc.magic == 0x53544F43u && toc.version == 1 && toc.entries.size() == 2);
    CHECK(toc.find(0x2C701707000304EBull) && toc.find(0x2C701707000304EBull)->main_bytes == 8860);
    CHECK(toc.total_main() == 9428 && toc.total_gfx() == 199420);
    bytes.resize(40);
    bool threw = false;
    try { (void)parse_park_cost_toc(bytes); } catch (const std::exception&) { threw = true; }
    CHECK(threw);
}

void test_recipe_xml() {
    const char* xml = R"(<?xml version="1.0" standalone="yes" ?>
<!--Skate Park Recipe v1.0-->
<compositeasset n="static_db" type="Static" schemaversion="1.0">
    <mat id="0x10" type="environmentParkDiffuse">
        <ud n="cap" />
        <sp id="0x100" chn="diffuse" />
        <sp id="0x101" chn="normal" />
        <sp id="0x100" chn="specular" />
    </mat>
    <mat id="0x11" type="environmentParkDiffuse">
        <sp id="0x110" chn="diffuse" />
        <sp id="0x111" chn="diffuse" />
    </mat>
    <comp n="Plaza">
        <mod id="0x1" n="aa_piece_Downtown">
            <ud n="cap">
                <cap.Unlock value="" />
            </ud>
            <lod idx="0" id="0x9" arenaid="0x1000">
                <matinst>
                    <matvar id="0x10" n="m0" />
                </matinst>
                <matinst>
                    <matvar id="0x11" n="m1" />
                    <matvar id="0x11" n="m1 again" />
                </matinst>
                <matinst>
                    <matvar id="0x10" n="m0 in another instance" />
                </matinst>
            </lod>
        </mod>
    </comp>
</compositeasset>)";
    const char* dyn = R"(<compositeasset n="dynamic_db"><mat id="0x20"><sp id="0x200" chn="diffuse" /></mat>
<comp n="DMO_Ramps"><mod id="0x1" n="dup"><lod idx="0" arenaid="0x2000"><matinst><matvar id="0x20" /></matinst></lod></mod>
<mod id="0x2" n="bq_DMO_thing"><lod idx="0" arenaid="0x2001"><matinst><matvar id="0x20" /></matinst></lod></mod></comp></compositeasset>)";
    ParkRecipeAssets r;
    add_park_recipe_assets(r, xml, true);
    add_park_recipe_assets(r, dyn, false);
    const auto* a = r.find(0x1);
    CHECK(a && a->terrain && a->component == "Plaza" && a->model_name == "aa_piece_Downtown");
    const std::vector<std::uint64_t> want{0x1000, 0x100, 0x101, 0x100, 0x110, 0x100, 0x101, 0x100};
    CHECK(a && a->assets == want);
    const auto* b = r.find(0x2);
    CHECK(b && !b->terrain && b->assets == (std::vector<std::uint64_t>{0x2001, 0x200}));
    CHECK(r.is_terrain(0x1) && !r.is_terrain(0x2) && !r.is_terrain(0x3) && r.assets_of(0x3).empty());
}

void test_compute() {
    constexpr std::uint64_t MA = 0x2C70170700000001ull, MB = 0x2C70170700000002ull, MC = 0x2C70170700000003ull;
    constexpr std::uint64_t T1 = 0x03F306E000000001ull, T2 = 0x03F306E000000002ull;
    constexpr std::uint64_t A = 0x2C70170300000001ull, B = 0x2C70170300000002ull, C = 0x2C70170300000003ull, D = 0x2C70170300000099ull;
    ParkCostTable costs;
    costs.static_toc.entries = {{MA, 1000, 2000}, {T1, 100, 4000}, {MB, 500, 1000}};
    costs.dynamic_toc.entries = {{MC, 300, 600}, {T2, 50, 800}};
    ParkRecipeAssets recipes;
    recipes.items[A] = {true, "Plaza", "aa_a", {MA, T1}};
    recipes.items[B] = {true, "Plaza", "aa_b", {MB, T1, T1}};
    recipes.items[C] = {false, "DMO_Ramps", "bq_c", {MC, T2, T2}};
    const std::vector<std::uint64_t> park{A, A};
    const std::vector<std::uint64_t> selection{B, B, C, D};
    int tri_calls = 0;
    ParkBudgetInput in;
    in.limits = ParkMemoryLimits{0, 0}; // 0 -> the 0x8288E430 defaults
    in.park_models = park;
    in.selection = selection;
    in.dmo_count = 3;
    in.movable_dmo_models = 2;
    in.triangle_total = 12345;
    in.piece_count = 7;
    in.triangle_cost = [&](std::uint64_t id) { ++tri_calls; return id == C || id == D ? 999999u : 1000u; }; // never asked for DMOs
    const auto b = compute_park_budget(costs, recipes, in);
    CHECK_EQ(b.s1[0], 31457280u);
    CHECK_EQ(b.s1[1], 104857600u);
    CHECK_EQ(b.s1[2], 1100u); // the park's unique assets MA + T1
    CHECK_EQ(b.s1[3], 6000u);
    CHECK_EQ(b.s1[4], 500u);  // B once (unique list), its T1 is already in the park
    CHECK_EQ(b.s1[5], 1000u);
    CHECK_EQ(b.s1[6], 400u);  // C: MC + T2 twice (no uniqueness inside the candidates' lists)
    CHECK_EQ(b.s1[7], 2200u);
    CHECK_EQ(b.s2[0], 47u);
    CHECK_EQ(b.s2[1], 3u);
    CHECK_EQ(b.s2[2], 2u);    // C and the unknown D, as listed
    CHECK_EQ(b.s2[3], 48u);
    CHECK_EQ(b.s2[4], 5u);
    CHECK_EQ(b.s3[0], 200000u);
    CHECK_EQ(b.s3[1], 12345u);
    CHECK_EQ(b.s3[2], 2000u); // B twice
    CHECK_EQ(b.s3[3], 748u);
    CHECK_EQ(b.s3[4], 7u);
    CHECK_EQ(b.s3[5], 2u);
    CHECK_EQ(tri_calls, 2);
    CHECK(b.can_place);
    in.explicit_triangles = 77; // CanPlace with the ghost flag
    const auto g = compute_park_budget(costs, recipes, in);
    CHECK_EQ(g.s3[2], 77u);
    CHECK_EQ(tri_calls, 2);
    // the same id already in the park adds no memory
    const std::vector<std::uint64_t> again{A};
    in.selection = again;
    in.explicit_triangles.reset();
    const auto c = compute_park_budget(costs, recipes, in);
    CHECK(c.s1[4] == 0 && c.s1[5] == 0 && c.s3[5] == 1);
    CHECK(park_can_place(costs, recipes, in));
    // over the piece limit
    in.piece_count = 748;
    CHECK(!park_can_place(costs, recipes, in));
    const auto item = park_recipe_cost(costs, recipes, B);
    CHECK(item.assets == 3 && item.found == 3 && item.main_bytes == 700 && item.gfx_bytes == 9000);
}

void test_retail(const fs::path& data, const std::vector<fs::path>& dlc) {
    BigArchive park(data / "content" / "parkassets.big");
    const BigArchive* base_only[]{&park};
    // ---- TOC (base) ----
    const auto base = load_park_costs(base_only);
    std::printf("base TOC: static %s (%zu), dynamic %s (%zu)\n", base.static_toc.path.c_str(), base.static_toc.entries.size(),
                base.dynamic_toc.path.c_str(), base.dynamic_toc.entries.size());
    CHECK_EQ(base.static_toc.entries.size(), std::size_t(886));
    CHECK_EQ(base.dynamic_toc.entries.size(), std::size_t(394));
    CHECK(base.static_toc.magic == 0x53544F43u && base.static_toc.version == 1 && base.static_toc.number == 0);
    CHECK(base.dynamic_toc.magic == 0x53544F43u && base.dynamic_toc.version == 1);
    CHECK(base.static_toc.path.ends_with("static_db_xbfdba595_000.toc"));
    CHECK(base.dynamic_toc.path.ends_with("dynamic_db_x946ad45d_000.toc"));
    std::uint32_t m = 0, g = 0;
    CHECK(base.lookup(0x2C701707000304EBull, m, g) && m == 8860 && g == 2812);
    CHECK(base.lookup(0x2F839DFB5F82C2F1ull, m, g) && m == 568 && g == 196608);
    CHECK_EQ(base.static_toc.total_main(), 10603904ull);
    CHECK_EQ(base.static_toc.total_gfx(), 36587664ull);
    CHECK_EQ(base.dynamic_toc.total_main(), 1876092ull);
    CHECK_EQ(base.dynamic_toc.total_gfx(), 18982196ull);

    // ---- recipe asset lists (base) ----
    const auto base_recipes = load_park_recipe_assets(base_only);
    std::size_t items = 0, assets = 0, missing = 0, terrain = 0;
    for (const auto& [id, item] : base_recipes.items) {
        ++items;
        terrain += item.terrain;
        const auto c = park_recipe_cost(base, base_recipes, id);
        assets += c.assets;
        missing += c.assets - c.found;
        if (item.assets.empty()) std::printf("  recipe 0x%016llx (%s) has no assets\n", static_cast<unsigned long long>(id), item.model_name.c_str());
    }
    std::printf("base recipes: %zu items (%zu terrain), %zu asset references, %zu not in the TOC [%s | %s]\n", items, terrain, assets,
                missing, base_recipes.static_path.c_str(), base_recipes.dynamic_path.c_str());
    CHECK(items > 0 && terrain > 0 && terrain < items);
    CHECK_EQ(missing, std::size_t(0));
    // ba_bigstairs_lrg_Downtown: the model arena, then its two material variations' samplers (diffuse, decal, detailnormal,
    // normal, specular each), as the binary static_db _017 .recipe stores them
    if (const auto* s = base_recipes.find(0x2C701703000304F6ull)) {
        const std::vector<std::uint64_t> want{0x2C701707000304F6ull, 0x03F306E05C624574ull, 0x03F306E05C64474Cull, 0x2F8315D75F82C2F1ull,
                                              0x03F306E05C624587ull, 0x03F306E05C624586ull, 0x03F306E05C62457Aull, 0x03F306E05C624581ull,
                                              0x2F8315D75F82C2F1ull, 0x03F306E05C624579ull, 0x03F306E05C624578ull};
        CHECK(s->terrain && s->model_name == "ba_bigstairs_lrg_Downtown" && s->component == "Plaza");
        CHECK(s->assets == want);
        const auto c = park_recipe_cost(base, base_recipes, 0x2C701703000304F6ull);
        std::printf("ba_bigstairs_lrg_Downtown: %zu assets, %u main / %u gfx bytes\n", c.assets, c.main_bytes, c.gfx_bytes);
    } else {
        std::printf("FAIL: ba_bigstairs_lrg_Downtown (0x2c701703000304f6) not in the base static recipe\n");
        ++g_failures;
    }

    // ---- an end-to-end budget on the retail tables ----
    {
        std::vector<std::uint64_t> terrain_ids;
        for (const auto& [id, item] : base_recipes.items)
            if (item.terrain && !item.assets.empty()) terrain_ids.push_back(id);
        std::sort(terrain_ids.begin(), terrain_ids.end());
        CHECK(terrain_ids.size() >= 2);
        if (terrain_ids.size() >= 2) {
            const std::vector<std::uint64_t> in_park{terrain_ids[0]};
            const std::vector<std::uint64_t> selection{terrain_ids[1]};
            ParkBudgetInput in;
            in.park_models = in_park;
            in.selection = selection;
            const auto b = compute_park_budget(base, base_recipes, in);
            const auto park_list = base_recipes.assets_of(terrain_ids[0]);
            const std::set<std::uint64_t> park_assets(park_list.begin(), park_list.end());
            std::uint32_t pm = 0, pg = 0, nm = 0, ng = 0;
            for (const auto a : park_assets) if (base.lookup(a, m, g)) { pm += m; pg += g; }
            for (const auto a : base_recipes.assets_of(terrain_ids[1]))
                if (!park_assets.count(a) && base.lookup(a, m, g)) { nm += m; ng += g; }
            CHECK(b.s1[2] == pm && b.s1[3] == pg && b.s1[4] == nm && b.s1[5] == ng && b.s1[6] == 0 && b.s1[7] == 0);
            CHECK(b.s3[5] == 1 && b.s2[2] == 0 && b.can_place);
            std::printf("budget: park 0x%016llx (%u / %u bytes), new 0x%016llx (+%u / +%u): bars %.6f %.6f %.6f %.6f\n",
                        static_cast<unsigned long long>(terrain_ids[0]), pm, pg, static_cast<unsigned long long>(terrain_ids[1]), nm, ng,
                        double(b.bar_4c), double(b.bar_50), double(b.bar_54), double(b.bar_58));
        }
    }

    // ---- with the DLC packs: the newest cumulative copies ----
    std::vector<std::unique_ptr<BigArchive>> packs;
    for (const auto& p : dlc) {
        try { packs.push_back(std::make_unique<BigArchive>(p)); } catch (const std::exception& e) { std::printf("  skip %s: %s\n", p.string().c_str(), e.what()); }
    }
    if (!packs.empty()) {
        std::vector<const BigArchive*> all{&park};
        for (const auto& p : packs) all.push_back(p.get());
        const auto newest = load_park_costs(all);
        std::printf("DLC TOC (%zu packs): static %s:%s #%d (%zu, %llu / %llu), dynamic %s:%s #%d (%zu, %llu / %llu)\n", packs.size(),
                    newest.static_toc.archive.c_str(), newest.static_toc.path.c_str(), newest.static_toc.number, newest.static_toc.entries.size(),
                    static_cast<unsigned long long>(newest.static_toc.total_main()), static_cast<unsigned long long>(newest.static_toc.total_gfx()),
                    newest.dynamic_toc.archive.c_str(), newest.dynamic_toc.path.c_str(), newest.dynamic_toc.number,
                    newest.dynamic_toc.entries.size(), static_cast<unsigned long long>(newest.dynamic_toc.total_main()),
                    static_cast<unsigned long long>(newest.dynamic_toc.total_gfx()));
        CHECK(newest.static_toc.number >= 0 && newest.dynamic_toc.number >= 0);
        if (newest.static_toc.number == 17) { // San Van Party Pack (AG Park / Zen): static_db_xbfdba595_017.toc
            CHECK_EQ(newest.static_toc.entries.size(), std::size_t(1296));
            CHECK_EQ(newest.static_toc.total_main(), 15039704ull);
            CHECK_EQ(newest.static_toc.total_gfx(), 72751752ull);
        }
        if (newest.dynamic_toc.number == 17) {
            CHECK_EQ(newest.dynamic_toc.entries.size(), std::size_t(438));
            CHECK_EQ(newest.dynamic_toc.total_main(), 2183244ull);
            CHECK_EQ(newest.dynamic_toc.total_gfx(), 19697192ull);
        }
        const auto dlc_recipes = load_park_recipe_assets(all);
        std::size_t dlc_items = 0, dlc_missing = 0;
        for (const auto& [id, item] : dlc_recipes.items) {
            ++dlc_items;
            const auto c = park_recipe_cost(newest, dlc_recipes, id);
            dlc_missing += c.assets - c.found;
        }
        std::printf("DLC recipes: %zu items, %zu asset references not in the TOC [%s | %s]\n", dlc_items, dlc_missing,
                    dlc_recipes.static_path.c_str(), dlc_recipes.dynamic_path.c_str());
        CHECK(dlc_items >= items);
        CHECK_EQ(dlc_missing, std::size_t(0));
    } else {
        std::printf("skip DLC: no DLC packs found\n");
    }

    // ---- per-world memory limits ----
    const auto db_big = data / "big" / "db.big";
    if (!fs::exists(db_big)) { std::printf("skip limits: no %s\n", db_big.string().c_str()); return; }
    std::vector<fs::path> dlc_paths;
    for (const auto& p : packs) dlc_paths.push_back(p->path());
    const auto db = load_attrib_database_with_dlc(db_big, dlc_paths);
    CHECK(attrib_hash64("world") == kParkWorldClass);
    struct World { const char* name; std::uint32_t main_mb, gfx_mb; };
    const World worlds[]{{"default_skateparks", 22, 75}, {"dist_megapark", 21, 68}, {"dist_megapark_full", 21, 68},
                         {"dist_startpark", 25, 80}, {"dist_downtownpark", 21, 68}, {"dist_industrialpark", 25, 85}};
    for (const auto& w : worlds) {
        const auto l = park_memory_limits(db, w.name);
        std::printf("limits %-22s found %d: %u MB / %u MB -> %u / %u bytes\n", w.name, int(l.collection_found), l.main_mb, l.gfx_mb,
                    l.main_bytes, l.gfx_bytes);
        CHECK(l.collection_found);
        CHECK_EQ(l.main_mb, w.main_mb);
        CHECK_EQ(l.gfx_mb, w.gfx_mb);
        CHECK_EQ(l.main_bytes, w.main_mb << 20);
        CHECK_EQ(l.gfx_bytes, w.gfx_mb << 20);
    }
    // every world collection that sets either limit itself (the others inherit); the DLC worlds are found by their WorldStream
    constexpr std::uint64_t kWorldStream = 0x2A655E8A29C1F642ull;
    bool backlot = false;
    for (const auto& c : db.collections()) {
        if (c.class_key != kParkWorldClass) continue;
        const auto* own_main = c.own(kParkMainMemoryLimitField);
        const auto* own_gfx = c.own(kParkGfxMemoryLimitField);
        const AttribValue* stream = nullptr;
        for (const auto* at = &c; at && !stream; at = at->parent ? db.find_collection(at->class_key, at->parent) : nullptr)
            stream = at->own(kWorldStream);
        std::string stream_name = stream && stream->is_text() ? stream->text() : std::string();
        std::string low = stream_name;
        for (auto& ch : low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        const auto l = park_memory_limits(db, c.key);
        if (own_main || own_gfx)
            std::printf("  world %-28s (stream %s) sets %s%s: %u MB / %u MB\n", db.name(c.key).c_str(), stream_name.c_str(),
                        own_main ? "main " : "", own_gfx ? "gfx" : "", l.main_mb, l.gfx_mb);
        if (low.find("backlot") != std::string::npos) {
            backlot = true;
            CHECK_EQ(l.gfx_mb, 75u);
        }
    }
    // The Skate.Create pack's vault (data/db/dlc_creator.vlt) defines dist_backlotpark with its own gfx limit (75 MB; main inherited
    // from default_skateparks). Checked when that pack is installed.
    if (!backlot)
        std::printf("note: no DLC world collection in the database (%zu packs given): the Back Lot limit is not checked\n", dlc_paths.size());
    const auto none = park_memory_limits(db, ~0ull); // sGameInfo.worldFile key -1: no lookup, the defaults
    CHECK(!none.collection_found && none.main_bytes == 31457280u && none.gfx_bytes == 104857600u);
    const auto missing_world = park_memory_limits(db, 0x0123456789ABCDEFull);
    CHECK(!missing_world.collection_found && missing_world.main_bytes == 31457280u && missing_world.gfx_bytes == 104857600u);
}

} // namespace

int main(int argc, char** argv) {
    test_bars();
    test_warning();
    test_can_place();
    test_toc_lookup();
    test_recipe_xml();
    test_compute();
    const fs::path data = argc > 1 ? fs::path(argv[1]) : fs::path("-");
    if (data != "-" && fs::exists(data / "content" / "parkassets.big")) {
        std::vector<fs::path> dlc;
        try { dlc = argc > 2 ? dlc_bigs_in(argv[2]) : find_dlc_bigs(); } catch (const std::exception& e) { std::printf("  DLC lookup: %s\n", e.what()); }
        try {
            test_retail(data, dlc);
        } catch (const std::exception& e) {
            std::printf("FAIL retail: %s\n", e.what());
            ++g_failures;
        }
    } else {
        std::printf("skip retail: no game data folder with content/parkassets.big given\n");
    }
    if (g_failures) {
        std::printf("park_budget_tests: %d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("park_budget_tests: OK\n");
    return 0;
}
