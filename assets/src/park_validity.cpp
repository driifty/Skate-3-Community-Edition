// SPDX-License-Identifier: GPL-3.0-only
// skate.Park editor placement validity: TU3 item-provider tests (vt+56). See park_validity.hpp and research/park_editor/validity.md.
#include "skate3/assets/park_validity.hpp"
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/rx2_world.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <limits>

namespace skate3::assets {
namespace {

using V = ParkVec3;
using Tri = std::array<V, 3>;

V add(const V& a, const V& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
V sub(const V& a, const V& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V mul(const V& a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }
float dot(const V& a, const V& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
V cross(const V& a, const V& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
// RenderWare rows: p' = x row0 + y row1 + z row2 + row3.
V xform(const ParkRows& r, const V& p) {
    V out = r[3];
    for (std::size_t i = 0; i < 3; ++i) out = add(out, mul(r[i], p[i]));
    return out;
}

struct Box { V lo{}, hi{}; };
Box empty_box() {
    const float m = std::numeric_limits<float>::max();
    return {{m, m, m}, {-m, -m, -m}};
}
void grow(Box& b, const V& p) {
    for (std::size_t i = 0; i < 3; ++i) { b.lo[i] = std::min(b.lo[i], p[i]); b.hi[i] = std::max(b.hi[i], p[i]); }
}
bool boxes_touch(const Box& a, const Box& b) {
    for (std::size_t i = 0; i < 3; ++i)
        if (a.hi[i] < b.lo[i] || b.hi[i] < a.lo[i]) return false;
    return true;
}
// The model's triangles at `rows`, with their bounds.
struct WorldMesh { std::vector<Tri> tris; std::vector<Box> boxes; Box bounds = empty_box(); };
WorldMesh world_mesh(const ParkValidityModel& model, const ParkRows& rows) {
    WorldMesh m;
    m.tris.reserve(model.triangles.size());
    m.boxes.reserve(model.triangles.size());
    for (const auto& t : model.triangles) {
        Tri w{xform(rows, t.v[0]), xform(rows, t.v[1]), xform(rows, t.v[2])};
        Box b = empty_box();
        for (const auto& p : w) grow(b, p);
        for (const auto& p : w) grow(m.bounds, p);
        m.tris.push_back(w);
        m.boxes.push_back(b);
    }
    return m;
}
Box world_bounds(const ParkValidityModel& model, const ParkRows& rows) {
    Box local = empty_box();
    if (model.triangle_box) { grow(local, model.triangles_min); grow(local, model.triangles_max); }
    else for (const auto& t : model.triangles) for (const auto& p : t.v) grow(local, p);
    Box out = empty_box();
    if (model.triangles.empty()) return out;
    for (int c = 0; c < 8; ++c)
        grow(out, xform(rows, {(c & 1) ? local.hi[0] : local.lo[0], (c & 2) ? local.hi[1] : local.lo[1], (c & 4) ? local.hi[2] : local.lo[2]}));
    return out;
}

// 3x3 inverse of the axis rows (row-vector convention): local = (p - row3) * inverse.
std::optional<std::array<V, 3>> inverse_rows(const ParkRows& r, float& det) {
    const V c0 = cross(r[1], r[2]), c1 = cross(r[2], r[0]), c2 = cross(r[0], r[1]);
    det = dot(r[0], c0);
    if (!(std::fabs(det) > 1e-20f)) return std::nullopt;
    const float inv = 1.f / det;
    // p = l0 r0 + l1 r1 + l2 r2  =>  l_i = dot(p, c_i) / det
    return std::array<V, 3>{mul(c0, inv), mul(c1, inv), mul(c2, inv)};
}

float be_float(std::span<const std::uint8_t> b, std::size_t at) {
    const std::uint32_t w = std::uint32_t(b[at]) << 24 | std::uint32_t(b[at + 1]) << 16 | std::uint32_t(b[at + 2]) << 8 | b[at + 3];
    return std::bit_cast<float>(w);
}

void add_edge(ParkOverlapGraph& g, std::uint32_t a, std::uint32_t b) { // sub_82878210: both directions, a != b
    if (a == b) return;
    g[a].insert(b);
    g[b].insert(a);
}

const ParkValidityPiece* find_piece(std::span<const ParkValidityPiece> pool, std::uint32_t serial) {
    for (const auto& p : pool) if (p.serial == serial) return &p;
    return nullptr;
}

ParkPlacementResult fail(ParkPlacementReason r, std::uint32_t serial = 0) { return {false, r, serial}; }

// ---------------------------------------------------------------- terrain piece: pre-test vt+60 (0x8287C400) record
struct PieceQuery {
    bool pre_ok = true;
    bool locator_batch = false;        // item+12: (fl & 9) == 0 -> mesh queries also against the GroundPool (batch ctx[1], flags 9)
    bool meshes = false;               // item+13
    bool assembly_hit = false;         // ctx[0] result (item+16)
    ParkOverlap q1, q2;                // item+20 / +24 (masks 8 / 1 with the collision option, 0 / 9 without)
    std::optional<ParkLineHit> front8, back8, front1, back1; // item+32..+44 (rays up 20 m, radius 0.05, TerrainPool)
    bool spawner = false;
    std::array<std::optional<ParkLineHit>, 6> spawn{}; // item+48..+68 (rays down 50 m, radius 0.4, GroundPool)
};

PieceQuery piece_pre(const ParkValidityPiece& held, bool collision, const ParkValidityWorld& w) {
    PieceQuery q;
    const V centre = held.model ? park_model_centre(*held.model) : V{};
    const V world_centre = xform(held.rows, centre);
    // 1. park volumes, margin 0.03 (0x8208EA80) on each axis.
    if (!w.volumes.empty() && !park_point_in_volumes(w.volumes, world_centre, {0.03f, 0.03f, 0.03f})) { q.pre_ok = false; return q; }
    q.locator_batch = (held.flags & 9u) == 0;
    if (held.model) {
        q.meshes = true;
        if (w.assembly_overlap) q.assembly_hit = w.assembly_overlap(*held.model, held.rows);
        const ParkRows rows = collision ? park_shrunk_rows(held.rows, centre) : held.rows;
        q.q1 = park_mesh_overlap(w.terrain, *held.model, rows, held.serial, collision ? 8u : 0u);
        q.q2 = park_mesh_overlap(w.terrain, *held.model, rows, held.serial, collision ? 1u : 9u);
        if (q.locator_batch && w.ground_overlap && w.ground_overlap(*held.model, rows)) { // GroundPool part of the aggregate batch
            ++q.q1.count;                                                          // (entries' flags never masked: INFERRED)
            ++q.q2.count;
        }
    }
    // 2. four rays from the world bounds centre straight up 20 m (0x820996EC) against the TerrainPool.
    const V to = add(world_centre, {0.f, 20.f, 0.f});
    q.front8 = park_line_test(w.terrain, world_centre, to, kParkFacingFront, 8u);
    q.back8 = park_line_test(w.terrain, world_centre, to, kParkFacingBack, 8u);
    q.front1 = park_line_test(w.terrain, world_centre, to, kParkFacingFront, 1u);
    q.back1 = park_line_test(w.terrain, world_centre, to, kParkFacingBack, 1u);
    // 3. the spawner piece: six spawn markers, rays down 50 m (0x8220E13C), radius 0.4 (0x82181B90), both faces, GroundPool.
    q.spawner = w.spawner_id && held.id == *w.spawner_id;
    if (q.spawner && w.ground_line)
        for (std::size_t i = 0; i < kParkSpawnMarkers.size(); ++i) {
            const V from = xform(held.rows, kParkSpawnMarkers[i]);
            q.spawn[i] = w.ground_line(from, sub(from, {0.f, 50.f, 0.f}), 0.4f, kParkFacingBoth);
        }
    return q;
}

// "Not inside": no back-face hit above, or a front-face hit at or before it (0x8287CB58.., epsilon 1e-6 at 0x82181A88).
bool not_inside(const std::optional<ParkLineHit>& front, const std::optional<ParkLineHit>& back) {
    if (!back) return true;
    if (!front) return false;
    return front->t - 1e-6f <= back->t;
}

// ---------------------------------------------------------------- terrain piece: test vt+64 (0x8287CAC8)
ParkPlacementResult piece_test(const ParkValidityPiece& held, bool collision, const PieceQuery& q, ParkOverlapGraph& graph) {
    const bool r17 = not_inside(q.front8, q.back8), r15 = not_inside(q.front1, q.back1);
    bool r26 = true, r24 = true, r9 = false, overflow = false;
    std::uint32_t overlap_serial = 0;
    if (q.meshes) {
        const bool n1 = q.q1.count != 0, n2 = q.q2.count != 0;
        if (!collision) // the held piece's overlaps become graph edges (sub_82868B78 maps the hit owner to its piece serial)
            for (const auto s : q.q1.serials) add_edge(graph, held.serial, s);
        const ParkOverlap* which = &q.q2;
        if (q.locator_batch) { r9 = n1 || n2; if (n1) which = &q.q1; }
        else if (collision && (held.flags & kParkPieceAllowCollision)) { r9 = n1; which = &q.q1; }
        else r9 = n2;
        if (r9 && !which->serials.empty()) overlap_serial = which->serials.front();
        r24 = collision ? ((n1 || r17) && (n2 || r15)) : true;
        r26 = !(r9 || q.assembly_hit);
        if (r26 && !collision) { overflow = q.q1.overflow; r26 = !overflow; }
    }
    if (q.spawner)
        for (const auto& hit : q.spawn)
            if (hit) {
                const std::uint32_t category = (hit->surface >> 7) & 31u;
                if (category == 6 || category == 9) return fail(ParkPlacementReason::SpawnSurface, hit->serial);
            }
    if (r26 && r24) return {};
    if (r9) return fail(ParkPlacementReason::PieceOverlap, overlap_serial);
    if (q.meshes && q.assembly_hit) return fail(ParkPlacementReason::AssemblyOverlap);
    if (overflow) return fail(ParkPlacementReason::OverlapListFull);
    return fail(ParkPlacementReason::InsidePiece);
}

// Terrain provider vt+96 (0x8287DB88): every committed piece in the graph adds its own overlaps (the terrain manager caches them at
// +15208; recomputed here, same edges: INFERRED). Queries: TerrainPool (flags 8), unscaled matrix, every piece, keep going.
ParkPlacementResult expand_graph(ParkOverlapGraph& graph, std::span<const ParkValidityPiece> pool) {
    std::vector<std::uint32_t> keys;
    for (const auto& [k, n] : graph) keys.push_back(k);
    bool ok = true;
    for (const auto k : keys) {
        const auto* p = find_piece(pool, k); // the held ghost is not in the pool (TU3: piece+0xC0 != 0 -> skipped)
        if (!p || !p->model) continue;
        const auto o = park_mesh_overlap(pool, *p->model, p->rows, p->serial, 0u);
        if (o.overflow) { ok = false; continue; }
        for (const auto s : o.serials) add_edge(graph, p->serial, s);
    }
    return ok ? ParkPlacementResult{} : fail(ParkPlacementReason::OverlapListFull);
}

ParkPlacementResult graph_test(ParkOverlapGraph& graph, std::span<const ParkValidityPiece> pool) {
    if (auto r = expand_graph(graph, pool); !r) return r;
    if (park_overlap_clique_exceeds(graph, 3)) return fail(ParkPlacementReason::OverlapStack);
    return {};
}

// ---------------------------------------------------------------- DMO: vt+60 (0x82882E68) / vt+64 (0x82883068)
struct ObjectQuery {
    bool pre_ok = true;
    bool rays = false;                 // item+40
    std::optional<ParkLineHit> front, back; // item+44 / +48
};
ObjectQuery object_pre(const ParkValidityObject& held, const ParkValidityWorld& w) {
    ObjectQuery q;
    const V centre = xform(held.rows, held.model ? park_model_centre(*held.model) : V{});
    if (!w.volumes.empty() && !park_point_in_volumes(w.volumes, centre, {0.f, 0.f, 0.f})) { q.pre_ok = false; return q; }
    q.rays = true;
    const V to = add(centre, {0.f, 20.f, 0.f});
    q.front = park_line_test(w.terrain, centre, to, kParkFacingFront, 0u);
    q.back = park_line_test(w.terrain, centre, to, kParkFacingBack, 0u);
    return q;
}
ParkPlacementResult object_test(const ParkValidityObject& held, const ObjectQuery& q, const ParkValidityWorld& w) {
    if (q.rays && q.back && (!q.front || q.front->t - 1e-6f > q.back->t)) return fail(ParkPlacementReason::ObjectInsidePiece, q.back->serial);
    const std::uint32_t mask = held.create_flag ? 116u : 127u; // 0x82883130..0x8288315C
    if (w.dynamic_overlap && w.dynamic_overlap(held, held.rows, mask)) return fail(ParkPlacementReason::ObjectOverlap);
    return {};
}

} // namespace

// ---------------------------------------------------------------- data
ParkVec3 park_model_centre(const ParkValidityModel& m) {
    return {(m.bounds_min[0] + m.bounds_max[0]) * 0.5f, (m.bounds_min[1] + m.bounds_max[1]) * 0.5f, (m.bounds_min[2] + m.bounds_max[2]) * 0.5f};
}

std::optional<std::array<ParkVec3, 2>> load_park_model_bounds(std::span<const BigArchive* const> archives, std::uint64_t arena_id) {
    char name[32];
    std::snprintf(name, sizeof name, "0x%016llx.rx2", static_cast<unsigned long long>(arena_id));
    for (const auto* archive : archives) {
        if (!archive) continue;
        const auto* entry = archive->find(name);
        if (!entry) continue;
        const auto bytes = archive->read(*entry);
        const auto arena = parse_rx2(bytes, name);
        for (const auto& d : arena.dictionary)
            if (d.type_id == 0x00EB000Du && d.size >= 0x80 && std::size_t(d.ptr) + 0x80 <= bytes.size()) {
                std::array<ParkVec3, 2> b{};
                for (std::size_t i = 0; i < 3; ++i) {
                    b[0][i] = be_float(bytes, d.ptr + 0x60 + 4 * i);
                    b[1][i] = be_float(bytes, d.ptr + 0x70 + 4 * i);
                }
                return b;
            }
        return std::nullopt;
    }
    return std::nullopt;
}

std::uint32_t park_piece_flags(const DropperCatalogItem& recipe, bool has_locator) {
    const auto set = [](std::uint8_t b) { return b != 0 && b != 0xFF; };
    std::uint32_t fl = 0;
    if (set(recipe.allow_collision)) fl = kParkPieceAllowCollision;
    else if (!has_locator) fl = kParkPieceNoLocator;
    if (set(recipe.ignore_fuser) || has_locator) fl |= kParkPieceNoFuse;
    return fl;
}

// ---------------------------------------------------------------- queries
std::optional<ParkLineHit> park_line_test(std::span<const ParkValidityPiece> pool, const ParkVec3& from, const ParkVec3& to, int facing,
                                          std::uint32_t exclude_flags) {
    std::optional<ParkLineHit> best;
    Box seg = empty_box();
    grow(seg, from);
    grow(seg, to);
    for (const auto& piece : pool) {
        if ((piece.flags & exclude_flags) != 0 || !piece.model) continue;
        if (!boxes_touch(seg, world_bounds(*piece.model, piece.rows))) continue;
        float det = 0.f;
        const auto inv = inverse_rows(piece.rows, det);
        if (!inv) continue;
        const auto local = [&](const V& p) { const V d = sub(p, piece.rows[3]); return V{dot(d, (*inv)[0]), dot(d, (*inv)[1]), dot(d, (*inv)[2])}; };
        const V o = local(from), e = sub(local(to), o); // t is invariant under the affine map
        const float sign = det < 0.f ? -1.f : 1.f;      // dot(d_world, n_world) = det * dot(d_local, n_local)
        for (const auto& tri : piece.model->triangles) {
            const V e1 = sub(tri.v[1], tri.v[0]), e2 = sub(tri.v[2], tri.v[0]);
            const V p = cross(e, e2);
            const float a = dot(e1, p);
            if (std::fabs(a) < 1e-12f) continue;
            const float f = 1.f / a;
            const V s = sub(o, tri.v[0]);
            const float u = f * dot(s, p);
            if (u < 0.f || u > 1.f) continue;
            const V qv = cross(s, e1);
            const float v = f * dot(e, qv);
            if (v < 0.f || u + v > 1.f) continue;
            const float t = f * dot(e2, qv);
            if (t < 0.f || t > 1.f) continue;
            if (facing != kParkFacingBoth) { // 0x8276D510: fsel(dot(dir, normal), bit "back", bit "front")
                const float d = sign * dot(e, cross(e1, e2));
                if (!((d >= 0.f) ? (facing & kParkFacingBack) : (facing & kParkFacingFront))) continue;
            }
            if (!best || t < best->t) best = ParkLineHit{t, tri.surface, piece.serial};
        }
    }
    return best;
}

bool park_triangles_overlap(const std::array<ParkVec3, 3>& a, const std::array<ParkVec3, 3>& b) {
    const std::array<V, 3> ea{sub(a[1], a[0]), sub(a[2], a[1]), sub(a[0], a[2])};
    const std::array<V, 3> eb{sub(b[1], b[0]), sub(b[2], b[1]), sub(b[0], b[2])};
    const V na = cross(ea[0], sub(a[2], a[0])), nb = cross(eb[0], sub(b[2], b[0]));
    const auto separated = [&](const V& axis) {
        const float l2 = dot(axis, axis);
        if (!(l2 > 1e-20f)) return false; // degenerate axis: proves nothing
        float a0 = dot(axis, a[0]), a1 = a0, b0 = dot(axis, b[0]), b1 = b0;
        for (std::size_t i = 1; i < 3; ++i) {
            const float pa = dot(axis, a[i]), pb = dot(axis, b[i]);
            a0 = std::min(a0, pa); a1 = std::max(a1, pa);
            b0 = std::min(b0, pb); b1 = std::max(b1, pb);
        }
        return a1 < b0 || b1 < a0; // a positive gap separates; touching does not
    };
    if (separated(na) || separated(nb)) return false;
    for (const auto& x : ea)
        for (const auto& y : eb)
            if (separated(cross(x, y))) return false;
    for (const auto& x : ea) if (separated(cross(na, x))) return false; // coplanar cases
    for (const auto& y : eb) if (separated(cross(nb, y))) return false;
    return true;
}

ParkOverlap park_mesh_overlap(std::span<const ParkValidityPiece> pool, const ParkValidityModel& model, const ParkRows& rows,
                              std::uint32_t self_serial, std::uint32_t exclude_flags, bool all) {
    ParkOverlap out;
    const WorldMesh held = world_mesh(model, rows);
    if (held.tris.empty()) return out;
    for (const auto& piece : pool) {
        if (piece.serial == self_serial || (piece.flags & exclude_flags) != 0 || !piece.model) continue; // 0x827712E0 filters
        if (!boxes_touch(held.bounds, world_bounds(*piece.model, piece.rows))) continue;
        const WorldMesh other = world_mesh(*piece.model, piece.rows);
        bool hit = false;
        for (std::size_t i = 0; i < other.tris.size() && !hit; ++i) {
            if (!boxes_touch(other.boxes[i], held.bounds)) continue;
            for (std::size_t j = 0; j < held.tris.size() && !hit; ++j)
                hit = boxes_touch(other.boxes[i], held.boxes[j]) && park_triangles_overlap(held.tris[j], other.tris[i]);
        }
        if (!hit) continue;
        if (out.count >= 50) out.overflow = true; // 0x827721D0: count >= 0x32 -> result +204 = 1
        else out.serials.push_back(piece.serial);
        ++out.count;
        if (!all) break;
    }
    return out;
}

ParkRows park_shrunk_rows(const ParkRows& rows, const ParkVec3& local_centre, float scale) {
    ParkRows out = rows;
    const V rotated = sub(xform(rows, local_centre), rows[3]); // v63 = world centre - position
    for (std::size_t i = 0; i < 3; ++i) out[i] = mul(rows[i], scale);
    out[3] = add(rows[3], mul(rotated, 1.f - scale));          // v47 = v63 - v63 * 0.97
    return out;
}

bool park_point_in_volumes(std::span<const GodHandVolume> volumes, const ParkVec3& p, const ParkVec3& margin) {
    if (volumes.empty()) return true;
    for (const auto& v : volumes) {
        const V d = sub(p, v.rows[3]);
        bool in = true;
        for (std::size_t i = 0; i < 3 && in; ++i) in = std::fabs(dot(v.rows[i], d)) <= v.extent[i] + margin[i];
        if (in) return true;
    }
    return false;
}

namespace {
using Set = std::set<std::uint32_t>;
const Set& neighbours(const ParkOverlapGraph& g, std::uint32_t v) {
    static const Set none;
    const auto it = g.find(v);
    return it == g.end() ? none : it->second;
}
Set intersect(const Set& a, const Set& b) {
    Set out;
    std::set_intersection(a.begin(), a.end(), b.begin(), b.end(), std::inserter(out, out.end()));
    return out;
}
// 0x82878698: Bron-Kerbosch, pivot = smallest of P (else of X); a maximal clique R reports |R| > limit.
bool bron_kerbosch(const ParkOverlapGraph& g, const Set& r, Set p, Set x, std::size_t limit) {
    std::uint32_t pivot = 0;
    if (!p.empty()) pivot = *p.begin();
    else if (x.empty()) return r.size() > limit;
    else pivot = *x.begin();
    const Set& np = neighbours(g, pivot);
    Set candidates;
    std::set_difference(p.begin(), p.end(), np.begin(), np.end(), std::inserter(candidates, candidates.end()));
    for (const auto v : candidates) {
        Set r2 = r;
        r2.insert(v);
        const Set& nv = neighbours(g, v);
        if (bron_kerbosch(g, r2, intersect(p, nv), intersect(x, nv), limit)) return true;
        p.erase(v);
        x.insert(v);
    }
    return false;
}
} // namespace

bool park_overlap_clique_exceeds(const ParkOverlapGraph& graph, std::size_t limit) {
    Set p;
    for (const auto& [k, n] : graph) p.insert(k); // 0x828783D0: the key set
    if (p.empty()) return false;
    return bron_kerbosch(graph, {}, p, {}, limit);
}

std::string_view park_placement_reason_name(ParkPlacementReason r) {
    switch (r) {
    case ParkPlacementReason::Ok: return "ok";
    case ParkPlacementReason::OutsideParkVolume: return "outside park volume";
    case ParkPlacementReason::PieceOverlap: return "piece overlap";
    case ParkPlacementReason::AssemblyOverlap: return "assembly overlap";
    case ParkPlacementReason::OverlapListFull: return "overlap list full";
    case ParkPlacementReason::InsidePiece: return "inside piece";
    case ParkPlacementReason::SpawnSurface: return "spawn surface";
    case ParkPlacementReason::OverlapStack: return "overlap stack";
    case ParkPlacementReason::ObjectInsidePiece: return "object inside piece";
    case ParkPlacementReason::ObjectOverlap: return "object overlap";
    }
    return "?";
}

// ---------------------------------------------------------------- provider tests
ParkPlacementResult park_test_piece(const ParkValidityPiece& held, bool collision, const ParkValidityWorld& w) {
    const PieceQuery q = piece_pre(held, collision, w);                 // vt+60
    if (!q.pre_ok) return fail(ParkPlacementReason::OutsideParkVolume);
    ParkOverlapGraph graph;
    if (auto r = piece_test(held, collision, q, graph); !r) return r;    // vt+64
    if (!collision) return graph_test(graph, w.terrain);                // vt+96 && !0x828784A0
    return {};
}

ParkPlacementResult park_test_object(const ParkValidityObject& held, const ParkValidityWorld& w) {
    const ObjectQuery q = object_pre(held, w);
    if (!q.pre_ok) return fail(ParkPlacementReason::OutsideParkVolume);
    return object_test(held, q, w);
}

ParkPlacementResult park_test_group(std::span<const ParkValidityItem> members, bool collision, const ParkValidityWorld& w) {
    if (members.empty()) return {}; // 0x82879838: an empty list passes
    // Every member's vt+60 into the shared context; the first failure stops.
    std::vector<PieceQuery> pq(members.size());
    std::vector<ObjectQuery> oq(members.size());
    for (std::size_t i = 0; i < members.size(); ++i) {
        const auto& m = members[i];
        if (m.object) { oq[i] = object_pre(m.dmo, w); if (!oq[i].pre_ok) return fail(ParkPlacementReason::OutsideParkVolume); }
        else { pq[i] = piece_pre(m.piece, collision, w); if (!pq[i].pre_ok) return fail(ParkPlacementReason::OutsideParkVolume); }
    }
    // The context's graph starts as a copy of the group item's own (+6256): not read, PROVISIONAL empty.
    ParkOverlapGraph graph;
    for (std::size_t i = 0; i < members.size(); ++i) {
        const auto& m = members[i];
        if (auto r = m.object ? object_test(m.dmo, oq[i], w) : piece_test(m.piece, collision, pq[i], graph); !r) return r;
    }
    if (!collision) return graph_test(graph, w.terrain); // terrain provider vt+96 && !0x828784A0
    return {};
}

} // namespace skate3::assets
