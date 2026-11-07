// SPDX-License-Identifier: GPL-3.0-only
// ==== skate.Park editor ==== snapping (park_snap.hpp; TU3 SnappingBatch 0x8286F2E0, research/park_editor/snapping.md).
// Synthetic matcher tests always run (TU3 constants, point / edge / grid matching, the angle and distance tests, the transform,
// the procedural ground / wall passes, 0x8288AC90). Optional arg: the game data folder holding content/parkassets.big; then the
// snap points of known pieces are read from the user's retail models and two street pads are snapped edge to edge.
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/park_snap.hpp"
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace skate3::assets;

namespace {
int g_failures = 0;
#define CHECK(cond)                                                                                                            \
    do {                                                                                                                       \
        if (!(cond)) {                                                                                                         \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                        \
            ++g_failures;                                                                                                      \
        }                                                                                                                      \
    } while (0)
bool near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }
bool near3(const GodHandVec3& a, const GodHandVec3& b, float eps = 1e-4f) {
    return near(a[0], b[0], eps) && near(a[1], b[1], eps) && near(a[2], b[2], eps);
}
bool near_rows(const ParkRows& a, const ParkRows& b, float eps = 1e-4f) {
    for (std::size_t i = 0; i < 4; ++i)
        if (!near3(a[i], b[i], eps)) return false;
    return true;
}
constexpr float kDeg = 0.0174532924f; // 0x8206D110
ParkRows identity() { return ParkRows{GodHandVec3{1, 0, 0}, GodHandVec3{0, 1, 0}, GodHandVec3{0, 0, 1}, GodHandVec3{0, 0, 0}}; }
ParkRows at(GodHandVec3 p) { ParkRows r = identity(); r[3] = p; return r; }

// The parameter block 0x8288A5E0 / 0x82889F58 builds (editor_cursor objectdropper: distance 1.5, angle 45 degrees).
GodHandSnapQuery query(const ParkRows& held, bool discrete = true) {
    GodHandSnapQuery q;
    q.frame = held;
    q.distance = 1.5f;
    q.angle_radians = 45.f * kDeg;
    q.tolerance_a = 0.025f;
    q.tolerance_b = 0.75f;
    q.tolerance_c = 0.f;
    q.tolerance_d = 0.3f;
    q.modifier_free = discrete;
    return q;
}
// A world snap point (as park_snap_objects builds it).
ParkSnapObject point(const ParkRows& frame, bool advance = false) {
    ParkSnapObject o;
    o.frame = frame;
    o.advance = advance;
    o.box_min = o.box_max = frame[3];
    return o;
}
// rows from x and z (y = z x x, RenderWare right-handed rows).
ParkRows frame_xz(GodHandVec3 x, GodHandVec3 z, GodHandVec3 p) {
    const GodHandVec3 y{z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
    return ParkRows{x, y, z, p};
}

// The TU3 constants (image tu3-mapped.bin, research/park_editor/snapping.md 1).
static_assert(kParkSnapGrid == 0.75f && kParkSnapEdgePad == 0.005f && kParkSnapSideFacingY == 0.1f);
static_assert(kParkSnapMismatchWeight == 1.f && kParkSnapAcceptThreshold == 0.2f && kParkSnapRefineUpY == 0.01f);
static_assert(kParkSnapAngleMinLengthSq == 1.0e-4f && kParkSnapNormalEpsilon == 1.5258789e-05f);
static_assert(kParkSnapListCapacity == 256 && kParkSnapFromCapacity == 256 && kParkSnapSubjobCapacity == 64);
static_assert(kParkSnapSubjobs == 4 && kParkSnapProceduralSubjobs == 6 && kParkSnapRefinePasses == 2);
static_assert(kRx2LocatorList == 0x00EB001Bu && kRx2LocatorArray == 0x00EB001Eu && kParkLocatorSnap == 8);
static_assert(kParkSnapEdgeMaxLocators == 4);

void test_constants() {
    const ParkSnapParams d; // the defaults are the TU3 parameter block values
    CHECK(d.distance == 1.5f && d.weight == 0.025f && d.ray_length == 0.75f && d.lift == 0.3f && d.offset == 0.f && d.discrete);
    const ParkSnapParams p = park_snap_params(query(identity()));
    CHECK(p.distance == 1.5f && near(p.angle, 0.7853982f, 1e-6f) && p.weight == 0.025f && p.ray_length == 0.75f && p.lift == 0.3f &&
          p.offset == 0.f && p.discrete);
}

// Point against point: the matched pair, the facing (45 degrees) and the distance tests, the AdvanceSnap weight.
void test_point_point() {
    const ParkRows held = at({0, 0, 0});
    const ParkSnapObject from = point(frame_xz({0, 0, -1}, {1, 0, 0}, {0, 0, 0})); // faces +X
    const auto to_at = [](float x, float angle_deg, bool advance = false) {
        const float c = std::cos(angle_deg * kDeg), s = std::sin(angle_deg * kDeg);
        return point(frame_xz({0, 0, 1}, {-c, -s, 0}, {x, 0, 0}), advance); // faces back towards -X, tilted by angle_deg
    };
    {
        const std::vector<ParkSnapObject> f{from}, t{to_at(0.5f, 0.f)};
        const auto r = park_snap_match(query(held), f, t);
        CHECK(r && r->set_index == 0);
        if (r) CHECK(near_rows(r->frame, at({0.5f, 0, 0})));
        const ParkSnapResult j = park_snap_job(park_snap_params(query(held)), f, t);
        CHECK(j.found && near(j.distance, 0.5f) && near(j.score, 0.025f * 0.25f, 1e-6f));
    }
    { // angle: 40 degrees passes, 50 degrees is rejected
        const std::vector<ParkSnapObject> f{from}, ok{to_at(0.5f, 40.f)}, bad{to_at(0.5f, 50.f)};
        CHECK(park_snap_match(query(held), f, ok).has_value());
        CHECK(!park_snap_match(query(held), f, bad).has_value());
    }
    { // distance: < 1.5 m (d^2 < 2.25) passes, 1.6 m is rejected
        const std::vector<ParkSnapObject> f{from}, ok{to_at(1.4f, 0.f)}, bad{to_at(1.6f, 0.f)};
        CHECK(park_snap_match(query(held), f, ok).has_value());
        CHECK(!park_snap_match(query(held), f, bad).has_value());
    }
    { // AdvanceSnap flags differ: weight 1.0 against the start score 1.5 (the distance, not its square): 1.4 m fails, 1.2 m passes
        const std::vector<ParkSnapObject> f{from}, far{to_at(1.4f, 0.f, true)}, close{to_at(1.2f, 0.f, true)};
        CHECK(!park_snap_match(query(held), f, far).has_value());
        CHECK(park_snap_match(query(held), f, close).has_value());
    }
    { // the nearest of two wins; the same facing as the target never matches
        const std::vector<ParkSnapObject> f{from}, t{to_at(1.0f, 0.f), to_at(0.3f, 0.f), point(frame_xz({0, 0, -1}, {1, 0, 0}, {0.1f, 0, 0}))};
        const auto r = park_snap_match(query(held), f, t);
        CHECK(r && near3(r->frame[3], {0.3f, 0, 0}));
    }
    { // the target's other axes: the snapped rotation keeps the target axis (y or x, signed) nearest to the from y
        const ParkSnapObject rolled = point(ParkRows{GodHandVec3{0, 1, 0}, GodHandVec3{0, 0, 1}, GodHandVec3{-1, 0, 0}, GodHandVec3{0.5f, 0, 0}});
        const std::vector<ParkSnapObject> f{from}, t{rolled};
        const auto r = park_snap_match(query(held), f, t);
        CHECK(r.has_value());
        if (r) {
            // from y = (0,1,0); target y = (0,0,1) (dot 0), target x = (0,1,0) (dot 1): X1 = target x, X2 = +X, held turned about +X.
            const ParkRows x = park_snap_target_frame(from.frame, rolled.frame);
            CHECK(near3(x[1], {0, 1, 0}) && near3(x[2], {1, 0, 0}) && near3(x[0], {0, 0, -1}));
            CHECK(near_rows(r->frame, at({0.5f, 0, 0})));
        }
    }
}

// An edge (sub_82871330): hull order, grid box, the FLT_MIN start value of the maxima.
void test_edge_build() {
    // the street pad's bottom face (aa_padStreet_lrg_Downtown group 0x01000000): x = +Z, y = -X, z = -Y
    const GodHandVec3 x{0, 0, 1}, y{-1, 0, 0}, z{0, -1, 0};
    const std::vector<ParkRows> locs{ParkRows{x, y, z, GodHandVec3{0, 0, 0}}, ParkRows{x, y, z, GodHandVec3{0, 0, -6}},
                                     ParkRows{x, y, z, GodHandVec3{6, 0, -6}}, ParkRows{x, y, z, GodHandVec3{6, 0, 0}}};
    const ParkSnapLocalEdge e = park_snap_build_edge(0x01000000u, locs);
    CHECK(e.locators == 4 && e.points.size() == 4);
    if (e.points.size() == 4) {
        CHECK(e.points[0] == (ParkSnapVec2{-6, -6}) && e.points[1] == (ParkSnapVec2{0, -6}) && e.points[2] == (ParkSnapVec2{0, 0}) &&
              e.points[3] == (ParkSnapVec2{-6, 0}));
    }
    CHECK(near(e.grid_min[0], -6.005f, 1e-6f) && near(e.grid_min[1], -6.005f, 1e-6f));
    CHECK(near(e.grid_max[0], 0.005f, 1e-6f) && near(e.grid_max[1], 0.005f, 1e-6f));
    CHECK(e.grid_start == (ParkSnapVec2{-6, -6}) && e.grid_y_start == -6.f);
    CHECK(e.box_min == (GodHandVec3{0, 0, -6}) && e.box_max[0] == 6.f);
    CHECK(e.box_max[1] == 1.17549435e-38f && e.box_max[2] == 1.17549435e-38f); // no y / z above 0, and 0 > FLT_MIN is false: TU3
                                                                               // keeps the FLT_MIN start value
    // a 2-locator group (a line): both grid points, the lowest first
    const std::vector<ParkRows> pair{ParkRows{GodHandVec3{1, 0, 0}, GodHandVec3{0, 1, 0}, GodHandVec3{0, 0, 1}, GodHandVec3{0, 0, 0}},
                                     ParkRows{GodHandVec3{1, 0, 0}, GodHandVec3{0, 1, 0}, GodHandVec3{0, 0, 1}, GodHandVec3{3, 0, 0}}};
    const ParkSnapLocalEdge line = park_snap_build_edge(7, pair);
    CHECK(line.points.size() == 2 && line.points[0] == (ParkSnapVec2{0, 0}) && line.points[1] == (ParkSnapVec2{3, 0}));
}

// Point against an AdvanceSnap edge: the discrete flag picks the stored corners, the grid slides in 0.75 steps.
void test_point_edge_grid() {
    // a 3 m long target edge on the ground plane facing up, frame x = +X, y = -Z, z = +Y, corners (0,0) (3,0)
    const GodHandVec3 x{1, 0, 0}, y{0, 0, -1}, z{0, 1, 0};
    const std::vector<ParkRows> locs{ParkRows{x, y, z, GodHandVec3{0, 0, 0}}, ParkRows{x, y, z, GodHandVec3{3, 0, 0}}};
    ParkSnapPoints model;
    model.edges.push_back(park_snap_build_edge(1, locs));
    const auto target = park_snap_objects(model, identity(), true); // AdvanceSnap piece
    CHECK(target.size() == 1 && target[0].edge && target[0].advance);
    const ParkSnapObject from = point(frame_xz({1, 0, 0}, {0, -1, 0}, {1.3f, 0.2f, 0.1f})); // facing down, not AdvanceSnap
    const std::vector<ParkSnapObject> f{from};
    // the target is AdvanceSnap: never discrete -> the grid point (1.5, 0) of the edge plane (local (1.3, -0.1) rounds to (1.5, 0))
    const auto r = park_snap_match(query(identity(), true), f, target);
    CHECK(r && r->set_index == 0);
    if (r) CHECK(near3(r->frame[3], {0.2f, -0.2f, -0.1f}));
    // without AdvanceSnap on the target and LT up (discrete): the nearest stored corner (0, 0)
    auto plain = park_snap_objects(model, identity(), false);
    const auto d = park_snap_match(query(identity(), true), f, plain);
    CHECK(d.has_value());
    if (d) CHECK(near3(d->frame[3], {-1.3f, -0.2f, -0.1f}));
    // LT held (not discrete): the grid again
    const auto g = park_snap_match(query(identity(), false), f, plain);
    CHECK(g && near3(g->frame[3], {0.2f, -0.2f, -0.1f}));
}

// The procedural passes: a ray to the ground (set 1), then a wall next to the found target (set 2).
void test_procedural() {
    const ParkRows held = at({0, 0, 0});
    const ParkSnapObject foot = point(frame_xz({1, 0, 0}, {0, -1, 0}, {0, 0.3f, 0}), true);     // faces down, 0.3 m up
    const ParkSnapObject side = point(frame_xz({0, 0, -1}, {1, 0, 0}, {-0.5f, 0.5f, 0}), false); // faces +X, 1 m from the wall
    // ground y = 0 (normal up), wall x = 0.5 (normal -X); a segment only hits a plane it strictly crosses
    bool wall = false;
    const ParkSnapRaycast ray = [&](const GodHandVec3& a, const GodHandVec3& b) -> std::optional<ParkSnapRayHit> {
        std::optional<ParkSnapRayHit> best;
        const auto plane = [&](int axis, float c, GodHandVec3 n) {
            const float da = a[static_cast<std::size_t>(axis)] - c, db = b[static_cast<std::size_t>(axis)] - c;
            if (!((da > 0 && db < 0) || (da < 0 && db > 0))) return;
            const float t = da / (da - db);
            if (best && best->t <= t) return;
            ParkSnapRayHit h;
            h.t = t;
            h.normal = n;
            for (std::size_t k = 0; k < 3; ++k) h.position[k] = a[k] + (b[k] - a[k]) * t;
            best = h;
        };
        plane(1, 0.f, {0, 1, 0});
        if (wall) plane(0, 0.5f, {-1, 0, 0});
        return best;
    };
    { // nothing to snap to but the ground: set 1, the foot point lands on y = 0
        const std::vector<ParkSnapObject> f{foot};
        const auto r = park_snap_match(query(held), f, {}, ray);
        CHECK(r && r->set_index == 1);
        if (r) CHECK(near_rows(r->frame, at({0, -0.3f, 0})));
        CHECK(!park_snap_match(query(held), f, {}).has_value()); // no raycast, no procedural target
        const auto targets = park_snap_procedural_targets(f, park_snap_params(query(held)), ray);
        CHECK(targets.size() == 1);
        if (targets.size() == 1) CHECK(near3(targets[0].frame[2], {0, 1, 0}) && near3(targets[0].frame[3], {0, 0, 0}) && !targets[0].advance);
    }
    { // a wall 0.5 m beside the ground target: its side rays (from 0.3 above the target) find it, the side point snaps onto it at
      // ground level (the hit lowered by the 0.3 lift again): set 2
        wall = true;
        const std::vector<ParkSnapObject> f{foot, side};
        const ParkRows ground{GodHandVec3{1, 0, 0}, GodHandVec3{0, 0, -1}, GodHandVec3{0, 1, 0}, GodHandVec3{0, 0, 0}};
        const auto walls = park_snap_procedural_refine(ground, park_snap_params(query(held)), ray, false);
        CHECK(walls.size() == 1);
        if (walls.size() == 1) CHECK(near3(walls[0].frame[2], {-1, 0, 0}) && near3(walls[0].frame[3], {0.5f, 0, 0}));
        CHECK(park_snap_procedural_refine(ground, park_snap_params(query(held)), ray, true).size() == 1); // +-x only
        const auto r = park_snap_match(query(held), f, {}, ray);
        CHECK(r && r->set_index == 2);
        if (r) CHECK(near_rows(r->frame, at({1.f, -0.5f, 0})));
        wall = false;
    }
}

// 0x8288AC90 and Math::OrthoNormalizeRotation.
void test_accept_and_orthonormalize() {
    const ParkRows a = at({0, 0, 0}), b = at({0.1f, 0, 0}), c = at({0.3f, 0, 0});
    CHECK(park_snap_changed(a, b, 1, 0));         // a different set counts ...
    CHECK(!park_snap_changed(a, b, 0, 1));        // ... except 0 -> 1
    CHECK(!park_snap_changed(a, b, 2, 4));        // ... and -> none
    CHECK(!park_snap_changed(a, c, 2, 2));        // the same set other than 0 never counts
    CHECK(!park_snap_changed(a, b, 0, 0));        // set 0: a row component moved by more than 0.2
    CHECK(park_snap_changed(a, c, 0, 0));
    const ParkRows skew{GodHandVec3{1, 0.1f, 0}, GodHandVec3{0.1f, 2, 0}, GodHandVec3{0, 0, 3}, GodHandVec3{1, 2, 3}};
    const ParkRows o = park_snap_orthonormalize(skew);
    CHECK(near3(o[2], {0, 0, 1}, 1e-6f) && near3(o[3], {1, 2, 3}, 1e-6f));
    const float l1 = std::sqrt(o[1][0] * o[1][0] + o[1][1] * o[1][1]);
    CHECK(near(l1, 1.f, 1e-6f) && near(o[1][0] / o[1][1], 0.05f, 1e-6f)); // z first, then y, then x (Gram-Schmidt downwards)
    CHECK(near(o[0][0] * o[1][0] + o[0][1] * o[1][1], 0.f, 1e-6f));
}

// ---- retail data ----
std::optional<ParkSnapPoints> load(const BigArchive& big, std::uint64_t id) {
    const BigArchive* list[] = {&big};
    return load_park_snap_points(list, id);
}

void test_retail(const std::filesystem::path& data) {
    const auto path = data / "content" / "parkassets.big";
    if (!std::filesystem::exists(path)) {
        std::printf("skip retail: %s not found\n", path.string().c_str());
        return;
    }
    const BigArchive big(path);
    // kc_lampostMetal: one point at the foot, facing down
    const auto lamp = load(big, 0x2c70170700030317ull);
    CHECK(lamp && lamp->points.size() == 1 && lamp->edges.empty());
    if (lamp && lamp->points.size() == 1) CHECK(near3(lamp->points[0].frame[3], {0, 0.036f, 0}, 1e-3f) && near3(lamp->points[0].frame[2], {0, -1, 0}));
    // ba_roundrail_University: four points (both ends, both feet)
    const auto rail = load(big, 0x2c7017070003000bull);
    CHECK(rail && rail->points.size() == 4 && rail->edges.empty());
    // qd_roundraiHlilokink_University: six points
    const auto kink = load(big, 0x2c70170700030036ull);
    CHECK(kink && kink->points.size() == 6 && kink->edges.empty());
    // SkatePark_Spawner: six faces
    const auto spawner = load(big, 0x2c70170700030210ull);
    CHECK(spawner && spawner->points.empty() && spawner->edges.size() == 6);
    // ca_LedgePlanter: six edges of 4, 2, 4, 2, 4, 4 locators
    const auto planter = load(big, 0x2c70170700030321ull);
    CHECK(planter && planter->edges.size() == 6);
    if (planter) {
        int fours = 0, twos = 0;
        for (const auto& e : planter->edges) (e.locators == 4 ? fours : e.locators == 2 ? twos : fours) += 1;
        CHECK(fours == 4 && twos == 2);
    }
    // aa_padStreet_lrg_Downtown: the six faces of a 6 x 3 x 6 box, in EASTL hash order (11 buckets: groups 5, 3, 1, 6, 4, 2)
    const auto pad = load(big, 0x2c701707000301a5ull);
    CHECK(pad && pad->points.empty() && pad->edges.size() == 6);
    if (pad && pad->edges.size() == 6) {
        const std::uint32_t order[] = {0x05000000u, 0x03000000u, 0x01000000u, 0x06000000u, 0x04000000u, 0x02000000u};
        for (std::size_t i = 0; i < 6; ++i) CHECK(pad->edges[i].group_id == order[i] && pad->edges[i].points.size() == 4);
        const auto& bottom = pad->edges[2];
        CHECK(bottom.points[0] == (ParkSnapVec2{-6, -6}) && bottom.points[2] == (ParkSnapVec2{0, 0}));
    }
    // every static model parses; totals over the 542 shipped pieces
    std::size_t models = 0, points = 0, edges = 0;
    for (const auto& e : big.entries()) {
        if (e.path.find("/static/model/") == std::string::npos || e.path.size() < 4 || e.path.substr(e.path.size() - 4) != ".rx2") continue;
        try {
            const auto p = parse_park_snap_points(big.read(e));
            ++models;
            points += p.points.size();
            edges += p.edges.size();
            for (const auto& g : p.edges) CHECK(!g.points.empty() && g.points.size() <= 5);
        } catch (const std::exception& ex) {
            std::printf("FAIL %s: %s\n", e.path.c_str(), ex.what());
            ++g_failures;
        }
    }
    std::printf("retail: %zu static models, %zu snap points, %zu snap edges\n", models, points, edges);
    CHECK(models == 542 && points == 460 && edges == 2440);

    // two pads edge to edge: A at the origin, B held 0.4 m off A's +X face (and 0.2 up, 0.1 back): B lands flush at (6, 0, 0)
    if (pad) {
        const ParkRows a = identity();
        const ParkRows b = at({6.4f, 0.2f, -0.1f});
        const auto to_objects = park_snap_objects(*pad, a, false);
        const auto from = park_snap_objects(*pad, b, false);
        // the Snap To box: B's world bounds (0..6, 0..3, -6..0 moved) +- 0.75
        const GodHandVec3 lo{6.4f - 0.75f, 0.2f - 0.75f, -6.1f - 0.75f}, hi{12.4f + 0.75f, 3.2f + 0.75f, -0.1f + 0.75f};
        std::vector<ParkSnapObject> to;
        park_snap_append_targets(to, to_objects, lo, hi);
        CHECK(to.size() == 5); // A's +X face plus the four faces touching x = 6 (top, bottom, front, back); not -X
        const auto r = park_snap_match(query(b), from, to);
        CHECK(r && r->set_index == 0);
        if (r) CHECK(near_rows(r->frame, at({6, 0, 0}), 2e-4f));
        // B 1.7 m off: out of reach
        const ParkRows far = at({7.7f, 0.f, 0.f});
        const auto from_far = park_snap_objects(*pad, far, false);
        CHECK(!park_snap_match(query(far), from_far, to).has_value());
    }
}

} // namespace

int main(int argc, char** argv) {
    test_constants();
    test_point_point();
    test_edge_build();
    test_point_edge_grid();
    test_procedural();
    test_accept_and_orthonormalize();
    if (argc > 1) {
        try {
            test_retail(argv[1]);
        } catch (const std::exception& e) {
            std::printf("FAIL retail: %s\n", e.what());
            ++g_failures;
        }
    } else {
        std::printf("skip retail: no game data folder given\n");
    }
    if (g_failures) {
        std::printf("park_snap_tests: %d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("park_snap_tests: OK\n");
    return 0;
}
