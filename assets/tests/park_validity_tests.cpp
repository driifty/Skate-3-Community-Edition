// SPDX-License-Identifier: GPL-3.0-only
// ==== skate.Park editor ==== placement validity (park_validity.hpp; TU3 0x8287CF00 / 0x82883180 / 0x82879838) tests.
// Always: the geometric primitives and the decision logic on a synthetic closed box. With the game data folder as argument
// (.../game/data, holding content/parkassets.big): real pieces from the retail static / dynamic recipes, their collision decoded
// with skate3::decode_rwcmset and their bounds read from the RX2 (0x00EB000D).
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/object_dropper.hpp"
#include "skate3/assets/park_validity.hpp"
#include "skate3/collision.hpp"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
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
#define CHECK_REASON(result, expected)                                                                                         \
    do {                                                                                                                       \
        const auto r_ = (result);                                                                                              \
        if (r_.reason != (expected) || r_.ok != ((expected) == ParkPlacementReason::Ok)) {                                     \
            std::printf("FAIL %s:%d: %s -> %s (expected %s)\n", __FILE__, __LINE__, #result,                                   \
                        std::string(park_placement_reason_name(r_.reason)).c_str(),                                            \
                        std::string(park_placement_reason_name(expected)).c_str());                                            \
            ++g_failures;                                                                                                      \
        }                                                                                                                      \
    } while (0)
bool near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }

ParkRows at(float x, float y, float z, float yaw = 0.f) { return park_rows_yaw({x, y, z}, yaw); }

// A closed axis-aligned box [lo, hi] with outward faces (RenderWare winding (v1 - v0) x (v2 - v0)).
ParkValidityModel box_model(ParkVec3 lo, ParkVec3 hi, std::uint32_t surface = 1u << 7) {
    ParkValidityModel m;
    m.bounds_min = lo;
    m.bounds_max = hi;
    const auto p = [&](int i) { return ParkVec3{(i & 1) ? hi[0] : lo[0], (i & 2) ? hi[1] : lo[1], (i & 4) ? hi[2] : lo[2]}; };
    const int quads[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
    for (const auto& q : quads) {
        m.triangles.push_back({{p(q[0]), p(q[1]), p(q[2])}, surface});
        m.triangles.push_back({{p(q[0]), p(q[2]), p(q[3])}, surface});
    }
    return m;
}
ParkVec3 tri_normal(const ParkValidityTriangle& t) {
    const ParkVec3 a{t.v[1][0] - t.v[0][0], t.v[1][1] - t.v[0][1], t.v[1][2] - t.v[0][2]};
    const ParkVec3 b{t.v[2][0] - t.v[0][0], t.v[2][1] - t.v[0][1], t.v[2][2] - t.v[0][2]};
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

ParkValidityPiece piece(std::uint32_t serial, const ParkValidityModel& m, const ParkRows& rows, std::uint32_t flags = kParkPieceNoLocator,
                        std::uint64_t id = 0x100) {
    ParkValidityPiece p;
    p.serial = serial;
    p.id = id;
    p.rows = rows;
    p.flags = flags;
    p.model = &m;
    return p;
}

// ---------------------------------------------------------------- primitives
void primitive_tests() {
    // triangles: crossing, separated, touching along an edge (touching overlaps: padding 0)
    const std::array<ParkVec3, 3> a{{{0, 0, 0}, {2, 0, 0}, {0, 2, 0}}};
    CHECK(park_triangles_overlap(a, {{{0.5f, 0.5f, -1}, {0.5f, 0.5f, 1}, {1.5f, 0.5f, 0}}}));
    CHECK(!park_triangles_overlap(a, {{{0, 0, 0.1f}, {2, 0, 0.1f}, {0, 2, 0.1f}}}));
    CHECK(park_triangles_overlap(a, {{{2, 0, 0}, {0, 2, 0}, {2, 2, 0}}}));          // shared edge, coplanar
    CHECK(!park_triangles_overlap(a, {{{2.01f, 0, 0}, {2.01f, 2, 0}, {4, 2, 0}}})); // coplanar, a gap

    // the cliques: K4 exceeds 3, a triangle plus pendant edges does not
    ParkOverlapGraph g;
    const auto edge = [&](std::uint32_t x, std::uint32_t y) { g[x].insert(y); g[y].insert(x); };
    edge(1, 2); edge(1, 3); edge(2, 3); edge(3, 4); edge(2, 4);
    CHECK(!park_overlap_clique_exceeds(g));
    edge(1, 4);
    CHECK(park_overlap_clique_exceeds(g));
    CHECK(!park_overlap_clique_exceeds(g, 4));

    // the 0.97 shrink keeps the bounds centre
    const ParkRows r = at(10, 2, -3, 0.7f);
    const ParkVec3 c{1, 1.5f, -2};
    const auto s = park_shrunk_rows(r, c);
    const auto xf = [](const ParkRows& m, const ParkVec3& p) {
        return ParkVec3{m[3][0] + p[0] * m[0][0] + p[1] * m[1][0] + p[2] * m[2][0], m[3][1] + p[0] * m[0][1] + p[1] * m[1][1] + p[2] * m[2][1],
                        m[3][2] + p[0] * m[0][2] + p[1] * m[1][2] + p[2] * m[2][2]};
    };
    const auto w0 = xf(r, c), w1 = xf(s, c);
    CHECK(near(w0[0], w1[0]) && near(w0[1], w1[1]) && near(w0[2], w1[2]));
    CHECK(near(s[0][0], r[0][0] * 0.97f) && near(s[2][2], r[2][2] * 0.97f));

    // park volumes: |local| <= extent + margin
    GodHandVolume v;
    v.rows[3] = {0, 0, 0};
    v.extent = {10, 5, 10};
    const std::vector<GodHandVolume> vols{v};
    CHECK(park_point_in_volumes(vols, {10.02f, 0, 0}, {0.03f, 0.03f, 0.03f}));
    CHECK(!park_point_in_volumes(vols, {10.02f, 0, 0}, {0, 0, 0}));
    CHECK(park_point_in_volumes({}, {1e6f, 0, 0}, {0, 0, 0}));

    // line facing: from inside a closed box the first surface above is a back face; from below, a front face
    const ParkValidityModel box = box_model({0, 0, -6}, {6, 3, 0});
    CHECK(tri_normal(box.triangles[6])[1] > 0.f); // top face (+y, quad 3) points up
    const std::vector<ParkValidityPiece> pool{piece(1, box, at(0, 0, 0))};
    const auto back = park_line_test(pool, {3, 1.5f, -3}, {3, 21.5f, -3}, kParkFacingBack, 0);
    const auto front = park_line_test(pool, {3, 1.5f, -3}, {3, 21.5f, -3}, kParkFacingFront, 0);
    CHECK(back && near(back->t, 1.5f / 20.f) && back->serial == 1);
    CHECK(!front);
    CHECK(park_line_test(pool, {3, -1, -3}, {3, 19, -3}, kParkFacingFront, 0).has_value());
    CHECK(!park_line_test(pool, {3, 1.5f, -3}, {3, 21.5f, -3}, kParkFacingBack, kParkPieceNoLocator)); // excluded by its flags
}

// ---------------------------------------------------------------- decision logic on synthetic boxes
void synthetic_tests() {
    const ParkValidityModel box = box_model({0, 0, -6}, {6, 3, 0});
    const ParkValidityModel small = box_model({-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f});
    ParkValidityWorld w;
    // overlap rules with the collision option on (normal pieces fl = 8)
    std::vector<ParkValidityPiece> pool{piece(1, box, at(0, 0, 0))};
    w.terrain = pool;
    // the same spot: the 0.97 copy sits inside the original without touching it, so the containment rays refuse it
    CHECK_REASON(park_test_piece(piece(99, box, at(0, 0, 0)), true, w), ParkPlacementReason::InsidePiece);
    CHECK_REASON(park_test_piece(piece(99, box, at(3, 0, 0)), true, w), ParkPlacementReason::PieceOverlap);
    CHECK_REASON(park_test_piece(piece(99, box, at(6, 0, 0)), true, w), ParkPlacementReason::Ok);  // touching: the 0.97 shrink
    CHECK_REASON(park_test_piece(piece(99, box, at(0, 3, 0)), true, w), ParkPlacementReason::Ok);  // stacked on top
    CHECK_REASON(park_test_piece(piece(99, box, at(0, 0, 0)), false, w), ParkPlacementReason::Ok); // collision off: overlap allowed
    // an AllowCollision piece may cut a normal piece, not another AllowCollision piece
    CHECK_REASON(park_test_piece(piece(99, small, at(3, 3, -3), kParkPieceAllowCollision), true, w), ParkPlacementReason::Ok);
    std::vector<ParkValidityPiece> rails{piece(1, small, at(3, 3, -3), kParkPieceAllowCollision)};
    w.terrain = rails;
    CHECK_REASON(park_test_piece(piece(99, small, at(3.2f, 3, -3), kParkPieceAllowCollision), true, w), ParkPlacementReason::PieceOverlap);
    CHECK_REASON(park_test_piece(piece(99, small, at(3.2f, 3, -3)), true, w), ParkPlacementReason::Ok); // normal vs AllowCollision
    // a small piece wholly inside another without touching it: the upward rays find it inside
    w.terrain = pool;
    CHECK_REASON(park_test_piece(piece(99, small, at(3, 1.5f, -3)), true, w), ParkPlacementReason::InsidePiece);
    CHECK_REASON(park_test_piece(piece(99, small, at(3, 1.5f, -3), kParkPieceAllowCollision), true, w), ParkPlacementReason::InsidePiece);
    CHECK_REASON(park_test_piece(piece(99, small, at(3, 1.5f, -3)), false, w), ParkPlacementReason::Ok); // only with collision on
    // a locator piece ((fl & 9) == 0) may not overlap anything
    CHECK_REASON(park_test_piece(piece(99, small, at(3, 3, -3), kParkPieceNoFuse), true, w), ParkPlacementReason::PieceOverlap);
    CHECK_REASON(park_test_piece(piece(99, small, at(3, 3, -3), kParkPieceNoFuse), false, w), ParkPlacementReason::PieceOverlap); // mask 0
    CHECK_REASON(park_test_piece(piece(99, small, at(3, 4, -3), kParkPieceNoFuse), false, w), ParkPlacementReason::Ok);
    std::vector<ParkValidityPiece> loc{piece(1, box, at(0, 0, 0), kParkPieceNoFuse)};
    w.terrain = loc;
    CHECK_REASON(park_test_piece(piece(99, box, at(3, 0, 0)), false, w), ParkPlacementReason::PieceOverlap); // mask 9 keeps locators

    // stacking with collision off: at most three pieces overlapping each other
    std::vector<ParkValidityPiece> stack{piece(1, box, at(0, 0, 0)), piece(2, box, at(0.5f, 0, 0))};
    w.terrain = stack;
    CHECK_REASON(park_test_piece(piece(99, box, at(1, 0, 0)), false, w), ParkPlacementReason::Ok);
    stack.push_back(piece(3, box, at(1, 0, 0)));
    w.terrain = stack;
    CHECK_REASON(park_test_piece(piece(99, box, at(1.5f, 0, 0)), false, w), ParkPlacementReason::OverlapStack);
    CHECK_REASON(park_test_piece(piece(99, box, at(6.2f, 0, 0)), false, w), ParkPlacementReason::Ok); // overlaps 2 and 3 only: no 4-clique

    // assembly overlap (DMO bodies / skater) and the park volumes
    w.terrain = {};
    w.assembly_overlap = [](const ParkValidityModel&, const ParkRows& r) { return r[3][0] < 1.f; };
    CHECK_REASON(park_test_piece(piece(99, box, at(0, 0, 0)), true, w), ParkPlacementReason::AssemblyOverlap);
    CHECK_REASON(park_test_piece(piece(99, box, at(2, 0, 0)), true, w), ParkPlacementReason::Ok);
    w.assembly_overlap = nullptr;
    GodHandVolume v;
    v.extent = {20, 20, 20};
    const std::vector<GodHandVolume> vols{v};
    w.volumes = vols;
    CHECK_REASON(park_test_piece(piece(99, box, at(15, 0, 0)), true, w), ParkPlacementReason::Ok);   // centre (18, 1.5, -3)
    CHECK_REASON(park_test_piece(piece(99, box, at(18, 0, 0)), true, w), ParkPlacementReason::OutsideParkVolume);
    w.volumes = {};

    // the spawner: the six marker rays must not land on surface category 6 or 9
    w.spawner_id = 0x2C70170300030210ull;
    std::uint32_t ground_surface = 1u << 7;
    int rays = 0;
    w.ground_line = [&](const ParkVec3& from, const ParkVec3& to, float radius, int facing) -> std::optional<ParkLineHit> {
        ++rays;
        CHECK(near(radius, 0.4f) && facing == kParkFacingBoth && near(from[1] - to[1], 50.f) && near(from[0], to[0]));
        return ParkLineHit{0.1f, ground_surface, 0};
    };
    CHECK_REASON(park_test_piece(piece(99, box, at(0, 0, 0), kParkPieceNoLocator, 0x2C70170300030210ull), true, w), ParkPlacementReason::Ok);
    CHECK(rays == 6);
    ground_surface = 6u << 7;
    CHECK_REASON(park_test_piece(piece(99, box, at(0, 0, 0), kParkPieceNoLocator, 0x2C70170300030210ull), true, w), ParkPlacementReason::SpawnSurface);
    ground_surface = 9u << 7 | 3u;
    CHECK_REASON(park_test_piece(piece(99, box, at(0, 0, 0), kParkPieceNoLocator, 0x2C70170300030210ull), true, w), ParkPlacementReason::SpawnSurface);
    rays = 0;
    CHECK_REASON(park_test_piece(piece(99, box, at(0, 0, 0)), true, w), ParkPlacementReason::Ok); // not the spawner: no rays
    CHECK(rays == 0);
    w.ground_line = nullptr;

    // DMOs: buried in a piece -> refused; on top, or floating (no floor test in TU3) -> fine; the dynamic-object mask
    w.terrain = pool;
    ParkValidityObject dmo;
    dmo.model = &small;
    dmo.rows = at(3, 1.5f, -3);
    CHECK_REASON(park_test_object(dmo, w), ParkPlacementReason::ObjectInsidePiece);
    dmo.rows = at(3, 3.5f, -3);
    CHECK_REASON(park_test_object(dmo, w), ParkPlacementReason::Ok);
    dmo.rows = at(3, 15.f, -3);
    CHECK_REASON(park_test_object(dmo, w), ParkPlacementReason::Ok);
    dmo.rows = at(3, -2.f, -3); // under the box: the first surface above is its bottom, a front face
    CHECK_REASON(park_test_object(dmo, w), ParkPlacementReason::Ok);
    std::uint32_t seen_mask = 0;
    w.dynamic_overlap = [&](const ParkValidityObject&, const ParkRows&, std::uint32_t mask) { seen_mask = mask; return true; };
    dmo.rows = at(3, 3.5f, -3);
    CHECK_REASON(park_test_object(dmo, w), ParkPlacementReason::ObjectOverlap);
    CHECK(seen_mask == 127);
    dmo.create_flag = true;
    CHECK_REASON(park_test_object(dmo, w), ParkPlacementReason::ObjectOverlap);
    CHECK(seen_mask == 116);
    w.dynamic_overlap = nullptr;

    // groups: every member's test; a member overlap fails the group, the stack rule spans the members
    std::vector<ParkValidityItem> group(2);
    group[0].piece = piece(98, box, at(0, 3, 0));
    group[1].piece = piece(99, box, at(6, 3, 0));
    CHECK_REASON(park_test_group(group, true, w), ParkPlacementReason::Ok);
    group[1].piece.rows = at(2, 0, 0);
    CHECK_REASON(park_test_group(group, true, w), ParkPlacementReason::PieceOverlap);
    group[1].object = true;
    group[1].dmo = dmo;
    group[1].dmo.rows = at(3, 1.5f, -3);
    CHECK_REASON(park_test_group(group, true, w), ParkPlacementReason::ObjectInsidePiece);
    w.terrain = stack;
    std::vector<ParkValidityItem> g2(1);
    g2[0].piece = piece(99, box, at(1.5f, 0, 0));
    CHECK_REASON(park_test_group(g2, false, w), ParkPlacementReason::OverlapStack);
    CHECK_REASON(park_test_group({}, true, w), ParkPlacementReason::Ok);
}

// ---------------------------------------------------------------- real pieces from parkassets.big
ParkValidityModel load_model(std::span<const BigArchive* const> archives, const DropperCatalogItem& item) {
    ParkValidityModel m;
    const auto b = load_park_model_bounds(archives, item.arena_id);
    if (!b) throw std::runtime_error("no 0x00EB000D bounds in " + item.name);
    m.bounds_min = (*b)[0];
    m.bounds_max = (*b)[1];
    skate3::DecodeOptions options;
    options.include_surfaceless_meshes = true;
    for (const auto& blob : load_park_model_collision(archives, item.arena_id)) {
        const auto asset = skate3::decode_rwcmset(wrap_clustered_mesh_as_rwcmset(blob, item.name), options);
        for (const auto& t : asset.triangles) {
            ParkValidityTriangle v;
            for (std::size_t k = 0; k < 3; ++k) v.v[k] = {t.points[k].x, t.points[k].y, t.points[k].z};
            v.surface = t.surface;
            m.triangles.push_back(v);
        }
    }
    return m;
}

const DropperCatalogItem* find_item(const std::vector<DropperCatalogItem>& recipes, std::string_view name) {
    for (const auto& r : recipes) if (r.name == name) return &r;
    return nullptr;
}

void real_tests(const fs::path& data) {
    fs::path big = data / "content" / "parkassets.big";
    if (!fs::exists(big)) big = data / "parkassets.big";
    if (!fs::exists(big)) { std::printf("SKIP real pieces: %s missing\n", big.string().c_str()); return; }
    const BigArchive parkassets(big);
    const std::vector<const BigArchive*> archives{&parkassets};
    const auto recipes = load_park_recipes(archives);
    const auto* pad_item = find_item(recipes, "aa_PlazaPad_lrg_Industrial");
    const auto* rail_item = find_item(recipes, "ba_roundrail_Industrial");
    const auto* spawner_item = find_item(recipes, "SkatePark_Spawner");
    const auto* bush_item = find_item(recipes, "he_Bush");
    CHECK(pad_item && rail_item && spawner_item && bush_item);
    if (!pad_item || !rail_item || !spawner_item || !bush_item) return;
    CHECK(spawner_item->category == "Spawner" && spawner_item->id == 0x2C70170300030210ull);

    // fl from the recipe (AddPiece 0x828662B8)
    CHECK(park_piece_flags(*pad_item, false) == kParkPieceNoLocator);
    CHECK(park_piece_flags(*rail_item, false) == kParkPieceAllowCollision);
    CHECK(park_piece_flags(*bush_item, false) == (kParkPieceAllowCollision | kParkPieceNoFuse));
    CHECK(park_piece_flags(*pad_item, true) == kParkPieceNoFuse);

    const ParkValidityModel pad = load_model(archives, *pad_item);
    const ParkValidityModel rail = load_model(archives, *rail_item);
    const ParkValidityModel spawner = load_model(archives, *spawner_item);
    std::printf("pad %zu tris bounds (%.3f %.3f %.3f)-(%.3f %.3f %.3f); rail %zu tris; spawner %zu tris\n", pad.triangles.size(),
                pad.bounds_min[0], pad.bounds_min[1], pad.bounds_min[2], pad.bounds_max[0], pad.bounds_max[1], pad.bounds_max[2],
                rail.triangles.size(), spawner.triangles.size());
    CHECK(!pad.triangles.empty() && !rail.triangles.empty());
    CHECK(near(pad.bounds_min[1], 0.f, 1e-3f) && near(pad.bounds_max[1], 3.f, 1e-3f) && near(pad.bounds_min[2], -6.f, 1e-3f));
    CHECK(near(spawner.bounds_max[0], 6.f, 1e-3f) && near(spawner.bounds_min[2], -5.999f, 1e-3f));
    for (const auto& m : kParkSpawnMarkers) // the six markers sit inside the spawner's footprint
        CHECK(m[0] > spawner.bounds_min[0] && m[0] < spawner.bounds_max[0] && m[2] > spawner.bounds_min[2] && m[2] < spawner.bounds_max[2]);

    const std::uint32_t pad_fl = park_piece_flags(*pad_item, false), rail_fl = park_piece_flags(*rail_item, false);
    const auto pad_at = [&](std::uint32_t serial, float x, float y, float z) { return piece(serial, pad, at(x, y, z), pad_fl, pad_item->id); };
    ParkValidityWorld w;
    std::vector<ParkValidityPiece> pool{pad_at(1, 0, 0, 0)};
    w.terrain = pool;

    // overlap / adjacency, collision on and off
    CHECK_REASON(park_test_piece(pad_at(99, 0, 0, 0), true, w), ParkPlacementReason::InsidePiece); // shrunk copy inside the original
    CHECK_REASON(park_test_piece(pad_at(99, 3, 0, 0), true, w), ParkPlacementReason::PieceOverlap);
    CHECK_REASON(park_test_piece(pad_at(99, 6, 0, 0), true, w), ParkPlacementReason::Ok);
    CHECK_REASON(park_test_piece(pad_at(99, 0, 0, -6), true, w), ParkPlacementReason::Ok);
    CHECK_REASON(park_test_piece(pad_at(99, 0, 3, 0), true, w), ParkPlacementReason::Ok);
    CHECK_REASON(park_test_piece(pad_at(99, 0, 2, 0), true, w), ParkPlacementReason::PieceOverlap);
    CHECK_REASON(park_test_piece(pad_at(99, 0, 0, 0), false, w), ParkPlacementReason::Ok);
    CHECK_REASON(park_test_piece(pad_at(99, 3, 0, 0), false, w), ParkPlacementReason::Ok);

    // the AllowCollision rail on the pad: may cut the pad, not another rail; a pad may be put through a rail
    const ParkRows rail_on_pad = at(3, 2.8f, 0.6f); // rail z span -6.625 .. -0.625 -> lies along the pad top, sunk 0.2
    CHECK_REASON(park_test_piece(piece(99, rail, rail_on_pad, rail_fl, rail_item->id), true, w), ParkPlacementReason::Ok);
    std::vector<ParkValidityPiece> with_rail{pad_at(1, 0, 0, 0), piece(2, rail, rail_on_pad, rail_fl, rail_item->id)};
    w.terrain = with_rail;
    CHECK_REASON(park_test_piece(piece(99, rail, at(3.05f, 2.8f, 0.6f), rail_fl, rail_item->id), true, w), ParkPlacementReason::PieceOverlap);
    CHECK_REASON(park_test_piece(piece(99, rail, at(3.05f, 2.8f, 0.6f), rail_fl, rail_item->id), false, w), ParkPlacementReason::Ok);
    std::vector<ParkValidityPiece> rail_only{piece(2, rail, rail_on_pad, rail_fl, rail_item->id)};
    w.terrain = rail_only;
    CHECK_REASON(park_test_piece(pad_at(99, 0, 0, 0), true, w), ParkPlacementReason::Ok);

    // the rail wholly inside a raised pad, touching nothing: refused with collision on (the rays find it inside the pad)
    w.terrain = pool;
    // the 6 m rail along the pad's diagonal (45 degrees), its bounds centre at (3, 1, -3): inside the 6 x 3 x 6 block, clear of its faces
    ParkRows rail_inside = park_rows_yaw({0.f, 0.f, 0.f}, 0.7853982f);
    {
        const ParkVec3 c = park_model_centre(rail);
        for (std::size_t i = 0; i < 3; ++i)
            rail_inside[3][i] = ParkVec3{3.f, 1.f, -3.f}[i] - (c[0] * rail_inside[0][i] + c[1] * rail_inside[1][i] + c[2] * rail_inside[2][i]);
    }
    const auto inside_hit = park_line_test(pool, {3.f, 1.f, -3.f}, {3.f, 21.f, -3.f}, kParkFacingBack, 0);
    std::printf("pad interior ray: %s\n", inside_hit ? "back face above (closed block)" : "no back face");
    if (inside_hit) {
        const auto r = park_test_piece(piece(99, rail, rail_inside, rail_fl, rail_item->id), true, w);
        std::printf("rail inside the pad: %s\n", std::string(park_placement_reason_name(r.reason)).c_str());
        CHECK(!r.ok);
    }

    // stacking pads with collision off: three may overlap, a fourth on all three may not
    std::vector<ParkValidityPiece> stack{pad_at(1, 0, 0, 0), pad_at(2, 0.5f, 0, 0)};
    w.terrain = stack;
    CHECK_REASON(park_test_piece(pad_at(99, 1, 0, 0), false, w), ParkPlacementReason::Ok);
    stack.push_back(pad_at(3, 1, 0, 0));
    w.terrain = stack;
    CHECK_REASON(park_test_piece(pad_at(99, 1.5f, 0, 0), false, w), ParkPlacementReason::OverlapStack);
    CHECK_REASON(park_test_piece(pad_at(99, 1.5f, 0, 0), true, w), ParkPlacementReason::PieceOverlap);

    // the spawner on the pad: its six markers' rays hit the pad's own surface (GroundPool stand-in: the committed pad)
    w.terrain = pool;
    w.spawner_id = spawner_item->id;
    std::uint32_t hits = 0;
    w.ground_line = [&](const ParkVec3& from, const ParkVec3& to, float, int facing) {
        const auto h = park_line_test(pool, from, to, facing, 0);
        hits += h ? 1u : 0u;
        return h;
    };
    const auto spawn_on_pad = park_test_piece(piece(99, spawner, at(0, 3.5f, 0), park_piece_flags(*spawner_item, false), spawner_item->id), true, w);
    CHECK(hits == 6);
    const std::uint32_t pad_category = (pad.triangles.front().surface >> 7) & 31u;
    std::printf("spawner on the pad: %s (pad surface category %u)\n", std::string(park_placement_reason_name(spawn_on_pad.reason)).c_str(), pad_category);
    CHECK(spawn_on_pad.ok == !(pad_category == 6 || pad_category == 9));
    w.ground_line = [](const ParkVec3&, const ParkVec3&, float, int) { return std::optional<ParkLineHit>(ParkLineHit{0.5f, 6u << 7, 0}); };
    CHECK_REASON(park_test_piece(piece(99, spawner, at(0, 3.5f, 0), 8, spawner_item->id), true, w), ParkPlacementReason::SpawnSurface);
    w.ground_line = nullptr;
    w.spawner_id.reset();

    // a DMO from the dynamic recipe: on the pad top / floating -> fine, sunk into the pad -> refused
    const DropperCatalogItem* dmo_item = nullptr;
    for (const auto& r : recipes)
        if (!r.terrain && r.arena_id && load_park_model_bounds(archives, r.arena_id)) { dmo_item = &r; break; }
    CHECK(dmo_item != nullptr);
    if (dmo_item) {
        const ParkValidityModel dm = load_model(archives, *dmo_item);
        const ParkVec3 c = park_model_centre(dm);
        std::printf("DMO %s centre (%.3f %.3f %.3f) height %.3f\n", dmo_item->name.c_str(), c[0], c[1], c[2], dm.bounds_max[1] - dm.bounds_min[1]);
        ParkValidityObject o;
        o.id = dmo_item->id;
        o.model = &dm;
        o.rows = at(3 - c[0], 3.f - dm.bounds_min[1], -3 - c[2]); // standing on the pad top
        CHECK_REASON(park_test_object(o, w), ParkPlacementReason::Ok);
        o.rows = at(3 - c[0], 12.f, -3 - c[2]);                    // floating 9 m above it
        CHECK_REASON(park_test_object(o, w), ParkPlacementReason::Ok);
        o.rows = at(3 - c[0], 1.5f - c[1], -3 - c[2]);             // centre inside the pad
        CHECK_REASON(park_test_object(o, w), ParkPlacementReason::ObjectInsidePiece);
    }
}

} // namespace

int main(int argc, char** argv) {
    primitive_tests();
    synthetic_tests();
    if (argc > 1) {
        try { real_tests(argv[1]); }
        catch (const std::exception& e) { std::printf("FAIL real pieces: %s\n", e.what()); ++g_failures; }
    } else {
        std::printf("SKIP real pieces: no game data folder given\n");
    }
    if (g_failures) { std::printf("park_validity_tests: %d failure(s)\n", g_failures); return 1; }
    std::printf("park_validity_tests: all passed\n");
    return 0;
}
