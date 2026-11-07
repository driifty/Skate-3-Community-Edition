// SPDX-License-Identifier: GPL-3.0-only
// skate.Park editor snapping (TU3 SnappingBatch 0x8286F2E0 and friends). See park_snap.hpp for the scope and
// research/park_editor/snapping.md for the evidence. Float arithmetic in the TU3 operation order (no fused multiply-add).
#include "skate3/assets/park_snap.hpp"
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/rx2_world.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>

namespace skate3::assets {

namespace {

using V3 = GodHandVec3;
using V2 = ParkSnapVec2;

constexpr float kFltMax = 3.40282347e+38f;    // 0x8206D108
constexpr float kFltMin = 1.17549435e-38f;    // 0x821BA88C (sub_82871330 "max" start value)
constexpr float kPi = 3.14159274f;            // 0x82060C44
constexpr float kTwoPi = 6.28318548f;         // 0x820B411C
constexpr float kHalfPi = 1.57079637f;        // 0x822538BC
constexpr float kGridReciprocal = 1.0f / kParkSnapGrid; // vrefp(0.75) + two Newton steps (sub_8286E720)
constexpr std::uint32_t kSubrefHandle = 0x00800000u;

// EASTL gPrimeNumberArray 0x82125650 (first 72 of 256 entries; eastl::prime_rehash_policy::GetRehashRequired 0x82B0EAB0).
constexpr std::uint32_t kEastlPrimes[] = {
    2,   3,   5,   7,   11,  13,  17,  19,  23,  29,  31,  37,  41,  43,  47,  53,  59,   61,   67,   71,   73,   79,   83,   89,
    97,  103, 109, 113, 127, 137, 139, 149, 157, 167, 179, 193, 199, 211, 227, 241, 257, 277,  293,  313,  337,  359,  383,  409,
    439, 467, 503, 541, 577, 619, 661, 709, 761, 823, 887, 953, 1031, 1109, 1193, 1289, 1381, 1493, 1613, 1741, 1879, 2029, 2179, 2357};

V3 add(const V3& a, const V3& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
V3 sub(const V3& a, const V3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V3 mul(const V3& a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }
V3 neg(const V3& a) { return {-a[0], -a[1], -a[2]}; }
V3 madd(const V3& a, float s, const V3& b) { return {a[0] * s + b[0], a[1] * s + b[1], a[2] * s + b[2]}; } // vmaddfp a*s+b
float dot3(const V3& a, const V3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }                     // vmsum3fp
V3 cross(const V3& a, const V3& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
bool any_greater(const V3& a, const V3& b) { return a[0] > b[0] || a[1] > b[1] || a[2] > b[2]; } // vcmpgtfp xyz, any lane
ParkRows identity_rows() { return ParkRows{V3{1, 0, 0}, V3{0, 1, 0}, V3{0, 0, 1}, V3{0, 0, 0}}; }

std::uint32_t be32(std::span<const std::uint8_t> b, std::size_t o) {
    if (o + 4 > b.size()) throw std::runtime_error("park snap: read past the RX2");
    return (std::uint32_t(b[o]) << 24) | (std::uint32_t(b[o + 1]) << 16) | (std::uint32_t(b[o + 2]) << 8) | b[o + 3];
}
float bef(std::span<const std::uint8_t> b, std::size_t o) {
    const std::uint32_t u = be32(b, o);
    float f;
    std::memcpy(&f, &u, sizeof f);
    return f;
}

// local (model-space) frame * piece rows (vt+16 0x82864FC0): rows 0..2 without translation, row 3 with it.
ParkRows frame_times(const ParkRows& l, const ParkRows& m) {
    ParkRows r{};
    for (std::size_t i = 0; i < 3; ++i) {
        const V3 a = mul(m[0], l[i][0]);
        const V3 b = madd(m[1], l[i][1], a);
        r[i] = madd(m[2], l[i][2], b);
    }
    const V3 a = madd(m[0], l[3][0], m[3]);
    const V3 b = madd(m[1], l[3][1], a);
    r[3] = madd(m[2], l[3][2], b);
    return r;
}

// The local coordinates of a world point in a frame (transposed rows + (-T)R^T, as 0x8286EA48 / 0x82871330 build them).
V3 to_local(const ParkRows& f, const V3& p) {
    V3 out{};
    for (std::size_t j = 0; j < 3; ++j) {
        const V3& r = f[j];
        float t = -f[3][2] * r[2];
        t = -f[3][1] * r[1] + t;
        t = -f[3][0] * r[0] + t;
        float l = r[0] * p[0] + t;
        l = r[1] * p[1] + l;
        out[j] = r[2] * p[2] + l;
    }
    return out;
}

// sub_8286E720: round (x, y) to the 0.75 grid (floor(v / 0.75 + 0.5) * 0.75).
V2 grid_round(float x, float y) {
    return {std::floor(x * kGridReciprocal + 0.5f) * kParkSnapGrid, std::floor(y * kGridReciprocal + 0.5f) * kParkSnapGrid};
}

// sub_8286E9C0 / sub_82871D58: strictly inside the 2D box.
bool inside2(const V2& p, const V2& lo, const V2& hi) { return p[0] > lo[0] && hi[0] > p[0] && p[1] > lo[1] && hi[1] > p[1]; }

// sub_8286EE98 / sub_82871C08: the next grid point after q (y steps of 0.75, then the next column from y_start); false at the end.
bool grid_next(V2& q, float y_start, const V2& lo, const V2& hi) {
    float cx = q[0], cy = q[1] + kParkSnapGrid;
    if (!(hi[0] > cx)) return false;
    for (;;) {
        if (hi[1] > cy) {
            for (;;) {
                if (inside2({cx, cy}, lo, hi)) {
                    q = {cx, cy};
                    return true;
                }
                cy = cy + kParkSnapGrid;
                if (!(hi[1] > cy)) break;
            }
        }
        cy = y_start + 0.f;
        cx = cx + kParkSnapGrid;
        if (!(hi[0] > cx)) return false;
    }
}

// sub_82871908: signed 2D angle from a to b (atan of cross / dot with the quadrant fix-ups of the TU3 code).
float hull_angle(const V2& a, const V2& b) {
    const float dot = a[0] * b[0] + a[1] * b[1];
    const float crs = a[0] * b[1] - a[1] * b[0];
    if (dot == 0.f) return std::copysign(kHalfPi, crs);
    float r = std::atan(crs * (1.f / dot)); // vrefp + one Newton step, XMVectorATan 0x82473B98
    if (dot < 0.f) r = std::copysign(kPi, crs) + r;
    return r;
}

// sub_82871A30: the convex hull of the grid points by gift wrapping from `start` (the first lowest-y point). The first reference
// vector is the START POINT + (1, 0) (as TU3 computes it), afterwards the last chosen step.
void build_hull(ParkSnapLocalEdge& e, std::span<const V2> g, std::size_t start) {
    const std::size_t n = g.size();
    e.points.assign(1, g[start]);
    V2 ref{g[start][0] + 1.f, g[start][1] + 0.f};
    std::size_t cur = start;
    for (;;) {
        float best = kFltMax;
        std::size_t next = cur;
        V2 step = ref; // v127; the reference in memory (r1+96) changes only after the scan
        for (std::size_t j = 0; j < n; ++j) {
            if (j == cur) continue;
            const V2 diff{g[j][0] - g[cur][0], g[j][1] - g[cur][1]};
            const float f = hull_angle(ref, diff);
            if (f < 0.f || !(f < best)) continue;
            best = f;
            next = j;
            step = diff;
        }
        ref = step;
        e.points.push_back(g[next]);
        cur = next;
        if (next == start || e.points.size() >= n) break;
    }
}

// Math::AngleBetweenVectors 0x8296EBB0 (acos of the normalised dot, 0 for a near-zero vector) and the wrap of 0x8286F258.
float angle_between(const V3& u, const V3& v) {
    const float lu = dot3(u, u), lv = dot3(v, v);
    if (!(lu > kParkSnapAngleMinLengthSq) || !(lv > kParkSnapAngleMinLengthSq)) return 0.f;
    const float c = dot3(mul(u, 1.f / std::sqrt(lu)), mul(v, 1.f / std::sqrt(lv)));
    return std::acos(std::clamp(c, -1.f, 1.f));
}
// sub_8286F258: the from facing against the reversed target facing.
bool facing(const V3& from_z, const V3& to_z, float max_angle) {
    float a = angle_between(from_z, neg(to_z));
    if (a > kPi) a = a - kTwoPi;
    return a < max_angle;
}

struct Pt {                          // the 80-byte point record (+0 matrix, +64 advance, +65 side)
    const ParkRows* frame;
    bool advance, side;
};

// sub_8286E880: point against point.
void point_point(const Pt& p, const Pt& q, const ParkSnapParams& prm, ParkSnapResult& r) {
    const V3 d = sub((*p.frame)[3], (*q.frame)[3]);
    const float d2 = dot3(d, d);
    const float k = p.advance == q.advance ? prm.weight : kParkSnapMismatchWeight;
    const float s = k * d2;
    if (s >= r.score || d2 >= prm.distance * prm.distance) return;
    r.score = s;
    r.distance = d2 == 0.f ? 0.f : std::sqrt(d2);
    r.from = *p.frame;
    r.to = *q.frame;
    r.found = true;
}

// sub_8286EA48: point against edge; discrete = the edge's stored points, else the 0.75 grid of the edge plane.
bool point_edge(const Pt& p, const ParkSnapObject& e, const ParkSnapParams& prm, ParkSnapResult& r, bool discrete) {
    const V3& pos = (*p.frame)[3];
    const V3 l = to_local(e.frame, pos);
    const float k = p.advance == e.advance ? prm.weight : kParkSnapMismatchWeight;
    if (k * (l[2] * l[2]) >= r.score) return false;
    if (!(prm.distance > std::fabs(l[2]))) return false;
    bool found = false;
    V2 chosen{};
    if (discrete) {
        float run = r.score;
        for (const V2& q : e.points) {
            const float dx = q[0] - l[0], dy = q[1] - l[1];
            const float s = k * (dx * dx + dy * dy);
            if (s < run) {
                run = s;
                chosen = q;
                found = true;
            }
        }
    } else {
        const V2 g = grid_round(l[0], l[1]);
        if (inside2(g, e.grid_min, e.grid_max)) {
            chosen = g;
            found = true;
        }
    }
    if (!found) return false;
    V3 w = madd(e.frame[0], chosen[0], e.frame[3]);
    w = madd(e.frame[1], chosen[1], w);
    w = madd(e.frame[2], 0.f, w);
    const V3 d = sub(pos, w);
    const float d2 = dot3(d, d);
    const float s = k * d2;
    if (s >= r.score || d2 >= prm.distance * prm.distance) return false;
    r.score = s;
    r.distance = d2 == 0.f ? 0.f : std::sqrt(d2);
    r.from = *p.frame;
    r.to = e.frame;
    r.to[3] = w;
    r.found = true;
    return true;
}

// sub_8286F018: edge against edge (the from edge's stored points or its grid walk, each as a point against the target edge).
void edge_edge(const ParkSnapObject& a, const ParkSnapObject& b, const ParkSnapParams& prm, ParkSnapResult& r, bool discrete) {
    ParkRows tmp = a.frame;
    const Pt p{&tmp, a.advance, false};
    const auto at = [&](const V2& q) {
        V3 w = madd(a.frame[0], q[0], a.frame[3]);
        w = madd(a.frame[1], q[1], w);
        tmp[3] = madd(a.frame[2], 0.f, w);
    };
    if (discrete) {
        for (const V2& q : a.points) {
            at(q);
            point_edge(p, b, prm, r, true);
        }
        return;
    }
    V2 q = a.grid_start;
    do {
        at(q);
        point_edge(p, b, prm, r, false);
    } while (grid_next(q, a.grid_y_start, a.grid_min, a.grid_max));
}

struct SubJob {
    std::vector<const ParkSnapObject*> points, edges;
};

// sub_8286F2E0: one sub-job (sub_8286F788 initialises the result with sub_8286E680 first).
ParkSnapResult run_subjob(const ParkSnapParams& prm, std::span<const ParkSnapObject* const> from_points,
                          std::span<const ParkSnapObject* const> from_edges, const SubJob& sj) {
    ParkSnapResult r;
    r.from = r.to = identity_rows();
    r.held = prm.held;
    r.found = false;
    r.distance = prm.distance;
    r.score = prm.distance;
    const V3 dv{prm.distance, prm.distance, prm.distance};
    for (const ParkSnapObject* fp : from_points) {
        const Pt p{&fp->frame, fp->advance, fp->side};
        for (const ParkSnapObject* tp : sj.points)
            if (facing(fp->frame[2], tp->frame[2], prm.angle)) point_point(p, Pt{&tp->frame, tp->advance, tp->side}, prm, r);
        const V3 lo = sub(fp->frame[3], dv), hi = add(fp->frame[3], dv);
        for (const ParkSnapObject* te : sj.edges) {
            if (fp->side && !te->advance) continue;
            if (any_greater(te->box_min, hi) || any_greater(lo, te->box_max)) continue;
            if (!facing(fp->frame[2], te->frame[2], prm.angle)) continue;
            point_edge(p, *te, prm, r, prm.discrete && !te->advance);
        }
    }
    for (const ParkSnapObject* fe : from_edges) {
        const V3 lo = sub(fe->box_min, dv), hi = add(fe->box_max, dv);
        for (const ParkSnapObject* tp : sj.points) {
            if (tp->side && !fe->advance) continue;
            if (any_greater(lo, tp->frame[3]) || any_greater(tp->frame[3], hi)) continue;
            if (!facing(fe->frame[2], tp->frame[2], prm.angle)) continue;
            if (point_edge(Pt{&tp->frame, tp->advance, tp->side}, *fe, prm, r, prm.discrete && !tp->advance))
                std::swap(r.from, r.to); // the target point was the "point": from / to back in order
        }
        for (const ParkSnapObject* te : sj.edges) {
            if (any_greater(te->box_min, hi) || any_greater(lo, te->box_max)) continue;
            if (!facing(fe->frame[2], te->frame[2], prm.angle)) continue;
            edge_edge(*fe, *te, prm, r, prm.discrete && !te->advance);
        }
    }
    return r;
}

// EASTL hash_map<uint32, vector<locator>> as sub_82865230 fills it (insert 0x8286BB58, rehash 0x8286C660, policy 0x82B0EAB0:
// max load 1.0, growth 2.0, bucket count starts at 1); iteration = buckets in order, each chain head first.
class GroupTable {
public:
    void add(std::uint32_t key, const ParkRows& loc) {
        auto& b = buckets_[key % buckets_.size()];
        for (const std::size_t n : b)
            if (nodes_[n].first == key) {
                nodes_[n].second.push_back(loc);
                return;
            }
        const auto [rehash, count] = rehash_required(static_cast<std::uint32_t>(buckets_.size()), static_cast<std::uint32_t>(nodes_.size()), 1);
        nodes_.push_back({key, {loc}});
        if (rehash) {
            std::vector<std::vector<std::size_t>> fresh(count);
            for (auto& old : buckets_)
                while (!old.empty()) {
                    const std::size_t n = old.front();
                    old.erase(old.begin());
                    auto& to = fresh[nodes_[n].first % count];
                    to.insert(to.begin(), n);
                }
            buckets_ = std::move(fresh);
        }
        auto& to = buckets_[key % buckets_.size()];
        to.insert(to.begin(), nodes_.size() - 1);
    }
    template <class F> void for_each(F&& f) const {
        for (const auto& b : buckets_)
            for (const std::size_t n : b) f(nodes_[n].first, nodes_[n].second);
    }

private:
    std::pair<bool, std::uint32_t> rehash_required(std::uint32_t buckets, std::uint32_t elements, std::uint32_t add) {
        constexpr float kMaxLoad = 1.f, kGrowth = 2.f;
        if (elements + add <= next_resize_) return {false, 0};
        if (buckets == 1) buckets = 0;
        float min_buckets = static_cast<float>(elements + add) / kMaxLoad;
        if (min_buckets <= static_cast<float>(buckets)) {
            next_resize_ = static_cast<std::uint32_t>(std::ceil(static_cast<float>(buckets) * kMaxLoad));
            return {false, 0};
        }
        min_buckets = std::max(min_buckets, kGrowth * static_cast<float>(buckets));
        const auto want = static_cast<std::uint32_t>(min_buckets);
        const auto* p = std::lower_bound(std::begin(kEastlPrimes), std::end(kEastlPrimes), want);
        if (p == std::end(kEastlPrimes)) throw std::runtime_error("park snap: more locator groups than the prime table copy covers");
        next_resize_ = static_cast<std::uint32_t>(std::ceil(static_cast<float>(*p) * kMaxLoad));
        return {true, *p};
    }
    std::vector<std::vector<std::size_t>> buckets_{1};
    std::vector<std::pair<std::uint32_t, std::vector<ParkRows>>> nodes_;
    std::uint32_t next_resize_ = 0;
};

ParkSnapResult empty_result() { // sub_8286E680
    ParkSnapResult r;
    r.from = r.to = r.held = identity_rows();
    r.distance = r.score = kFltMax;
    r.found = false;
    return r;
}

ParkSnapObject procedural_point(const V3& x, const V3& y, const V3& z, const V3& pos) {
    ParkSnapObject o; // "Procedural Snap To Point" (160 bytes, vtable 0x823155E0): +4 = 0, world rows +96..+159
    o.frame = ParkRows{x, y, z, pos};
    o.box_min = o.box_max = pos;
    return o;
}

} // namespace

// ---- model data ----
ParkSnapLocalEdge park_snap_build_edge(std::uint32_t group_id, std::span<const ParkRows> locators) {
    if (locators.empty()) throw std::invalid_argument("park snap: empty locator group");
    ParkSnapLocalEdge e;
    e.group_id = group_id;
    e.locators = static_cast<std::uint32_t>(locators.size());
    e.frame = locators.front();
    V3 max3{kFltMin, kFltMin, kFltMin}, min3{kFltMax, kFltMax, kFltMax};
    V2 gmax{kFltMin, kFltMin}, gmin{kFltMax, kFltMax};
    std::vector<V2> grid;
    std::size_t start = 0;
    for (std::size_t i = 0; i < locators.size() && i < kParkSnapEdgeMaxLocators; ++i) {
        const V3& p = locators[i][3];
        for (std::size_t k = 0; k < 3; ++k) {
            if (p[k] > max3[k]) max3[k] = p[k];
        }
        for (std::size_t k = 0; k < 3; ++k) {
            if (min3[k] > p[k]) min3[k] = p[k];
        }
        // ((colx p.x + coly p.y) + colz p.z) + (-T)R^T * 1, then the <0,1,2,7> / <0,5,0,0> permutes keep (x, y).
        const V3& t = e.frame[3];
        V2 l{};
        for (std::size_t j = 0; j < 2; ++j) {
            const V3& r = e.frame[j];
            float tl = -t[2] * r[2];
            tl = -t[1] * r[1] + tl;
            tl = -t[0] * r[0] + tl;
            float v = r[0] * p[0];
            v = r[1] * p[1] + v;
            v = r[2] * p[2] + v;
            l[j] = tl * 1.f + v;
        }
        const V2 g = grid_round(l[0], l[1]);
        grid.push_back(g);
        if (g[0] > gmax[0]) gmax[0] = g[0];
        if (g[1] > gmax[1]) gmax[1] = g[1];
        if (gmin[0] > g[0]) gmin[0] = g[0];
        if (gmin[1] > g[1]) {
            start = i;
            gmin[1] = g[1];
        }
    }
    e.box_min = min3;
    e.box_max = max3;
    e.grid_y_start = gmin[1];
    e.grid_start = gmin;
    e.grid_min = {gmin[0] - kParkSnapEdgePad, gmin[1] - kParkSnapEdgePad};
    e.grid_max = {gmax[0] + kParkSnapEdgePad, gmax[1] + kParkSnapEdgePad};
    build_hull(e, grid, start);
    if (!inside2(e.grid_start, e.grid_min, e.grid_max)) { // sub_82871D58 / sub_82871C08
        V2 q = e.grid_start;
        if (grid_next(q, e.grid_y_start, e.grid_min, e.grid_max)) e.grid_start = q;
    }
    return e;
}

ParkSnapPoints parse_park_snap_points(std::span<const std::uint8_t> rx2, std::uint64_t arena_id) {
    const Rx2Arena a = parse_rx2(rx2, "park snap model");
    ParkSnapPoints out;
    out.arena_id = arena_id;
    GroupTable groups;
    for (const Rx2DictEntry& d : a.dictionary) {
        if (d.type_id != kRx2LocatorList) continue;
        if (std::size_t(d.ptr) + 0x18 > rx2.size() || d.size < 0x18) throw std::runtime_error("park snap: short locator list");
        const std::uint32_t count = be32(rx2, d.ptr + 4), entries = be32(rx2, d.ptr + 0x14);
        for (std::uint32_t k = 0; k < count; ++k) {
            const std::uint32_t handle = be32(rx2, std::size_t(d.ptr) + entries + 8ull * k + 4);
            if (!(handle & kSubrefHandle)) throw std::runtime_error("park snap: locator handle is not a subreference");
            const std::uint32_t s = handle & 0x7FFFFFu;
            if (s >= a.subrefs.size() || a.subrefs[s].dict_index >= a.dictionary.size())
                throw std::runtime_error("park snap: locator subreference out of range");
            const Rx2DictEntry& o = a.dictionary[a.subrefs[s].dict_index];
            const std::size_t at = std::size_t(o.ptr) + a.subrefs[s].offset;
            if (at + 0x68 > rx2.size()) throw std::runtime_error("park snap: locator past the RX2");
            if (be32(rx2, at + 0x60) != kParkLocatorSnap) continue;
            ParkRows m{};
            for (std::size_t r = 0; r < 4; ++r)
                for (std::size_t c = 0; c < 3; ++c) m[r][c] = bef(rx2, at + 16 * r + 4 * c);
            const std::uint32_t group = be32(rx2, at + 0x64);
            if (group == 0) out.points.push_back({m});
            else groups.add(group, m);
        }
    }
    groups.for_each([&](std::uint32_t key, const std::vector<ParkRows>& locs) {
        if (!locs.empty()) out.edges.push_back(park_snap_build_edge(key, locs));
    });
    return out;
}

std::optional<ParkSnapPoints> load_park_snap_points(std::span<const BigArchive* const> archives, std::uint64_t arena_id) {
    char name[32];
    std::snprintf(name, sizeof name, "0x%016llx.rx2", static_cast<unsigned long long>(arena_id));
    for (const BigArchive* archive : archives) {
        if (!archive) continue;
        const BigEntry* entry = archive->find(name);
        if (!entry) continue;
        const auto bytes = archive->read(*entry);
        return parse_park_snap_points(bytes, arena_id);
    }
    return std::nullopt;
}

// ---- world objects ----
GodHandVec3 ParkSnapObject::point(std::size_t i) const {
    if (!edge) return frame[3];
    const V2& q = points.at(i);
    V3 w = mul(frame[0], q[0]);
    w = madd(frame[1], q[1], w);
    w = madd(frame[2], 0.f, w);
    return madd(frame[3], 1.f, w);
}

std::vector<ParkSnapObject> park_snap_objects(const ParkSnapPoints& pts, const ParkRows& piece, bool advance_snap) {
    std::vector<ParkSnapObject> out;
    out.reserve(pts.points.size() + pts.edges.size());
    for (const ParkSnapLocalPoint& p : pts.points) {
        ParkSnapObject o;
        o.advance = advance_snap;
        o.side = advance_snap && !(std::fabs(p.frame[2][1]) > kParkSnapSideFacingY);
        o.frame = frame_times(p.frame, piece);
        o.box_min = o.box_max = o.frame[3];
        out.push_back(std::move(o));
    }
    for (const ParkSnapLocalEdge& e : pts.edges) {
        ParkSnapObject o;
        o.edge = true;
        o.advance = advance_snap;
        o.frame = frame_times(e.frame, piece);
        // AABBoxTemplate::Transform 0x8258C1E0: centre / half extent, |rows| for the extent.
        const V3 c = mul(add(e.box_max, e.box_min), 0.5f), h = mul(sub(e.box_max, e.box_min), 0.5f);
        V3 wc = madd(piece[0], c[0], piece[3]);
        wc = madd(piece[1], c[1], wc);
        wc = madd(piece[2], c[2], wc);
        V3 wh{};
        for (std::size_t k = 0; k < 3; ++k)
            wh[k] = std::fabs(piece[0][k]) * h[0] + std::fabs(piece[1][k]) * h[1] + std::fabs(piece[2][k]) * h[2];
        o.box_min = sub(wc, wh);
        o.box_max = add(wc, wh);
        o.points = e.points;
        o.grid_min = e.grid_min;
        o.grid_max = e.grid_max;
        o.grid_start = e.grid_start;
        o.grid_y_start = e.grid_y_start;
        out.push_back(std::move(o));
    }
    return out;
}

bool park_snap_object_in_box(const ParkSnapObject& o, const GodHandVec3& lo, const GodHandVec3& hi) {
    if (!o.edge) return !any_greater(lo, o.frame[3]) && !any_greater(o.frame[3], hi); // 0x82864EC0
    return !any_greater(lo, o.box_max) && !any_greater(o.box_min, hi);                // 0x82871B90
}

void park_snap_append_targets(std::vector<ParkSnapObject>& list, std::span<const ParkSnapObject> piece_objects,
                              const GodHandVec3& lo, const GodHandVec3& hi) {
    for (const ParkSnapObject& o : piece_objects) {
        if (list.size() >= kParkSnapListCapacity) break;
        if (park_snap_object_in_box(o, lo, hi)) list.push_back(o);
    }
}

// ---- matcher ----
ParkSnapParams park_snap_params(const GodHandSnapQuery& q) {
    ParkSnapParams p;
    p.held = q.frame;
    p.distance = q.distance;
    p.angle = q.angle_radians;
    p.weight = q.tolerance_a;
    p.ray_length = q.tolerance_b;
    p.offset = q.tolerance_c;
    p.lift = q.tolerance_d;
    p.discrete = q.modifier_free;
    return p;
}

ParkSnapResult park_snap_job(const ParkSnapParams& prm, std::span<const ParkSnapObject> from, std::span<const ParkSnapObject> to,
                             int subjobs) {
    std::vector<const ParkSnapObject*> fp, fe; // 0x8286FCC0: <= 256 of each kind
    for (const ParkSnapObject& o : from) {
        auto& v = o.edge ? fe : fp;
        if (v.size() < kParkSnapFromCapacity) v.push_back(&o);
    }
    const std::size_t n = static_cast<std::size_t>(std::max(subjobs, 1));
    std::vector<SubJob> sj(n);
    std::size_t pi = 0, ei = 0;
    for (const ParkSnapObject& o : to) { // 0x8286FF10
        std::size_t& idx = o.edge ? ei : pi;
        auto* list = o.edge ? &sj[idx].edges : &sj[idx].points;
        if (list->size() == kParkSnapSubjobCapacity) {
            if (idx + 1 >= n) continue;
            ++idx;
            list = o.edge ? &sj[idx].edges : &sj[idx].points;
        }
        list->push_back(&o);
    }
    ParkSnapResult best = empty_result();
    if (fp.empty() && fe.empty()) return best; // sub_8286FB98: no sub-job runs
    const std::size_t run = std::max(pi, ei) + 1;
    for (std::size_t s = 0; s < run; ++s) { // sub_8286FC40
        const ParkSnapResult r = run_subjob(prm, fp, fe, sj[s]);
        if (r.found && r.score < best.score) best = r;
    }
    return best;
}

std::vector<ParkSnapObject> park_snap_procedural_targets(std::span<const ParkSnapObject> from, const ParkSnapParams& prm,
                                                         const ParkSnapRaycast& raycast) {
    std::vector<ParkSnapObject> out;
    if (!raycast) return out;
    for (const ParkSnapObject& o : from) {
        const V3& z = o.frame[2];
        const V3 back = mul(z, prm.lift);
        for (std::size_t i = 0; i < o.count(); ++i) {
            const V3 p = o.point(i);
            const V3 start = sub(p, back);
            const V3 end = add(madd(z, prm.ray_length, start), back);
            const auto hit = raycast(start, end);
            if (!hit) continue;
            const V3& nrm = hit->normal;
            const V3 y = cross(nrm, o.frame[0]);
            const V3 x = cross(y, nrm);
            out.push_back(procedural_point(x, y, nrm, sub(hit->position, mul(nrm, prm.offset))));
        }
    }
    return out;
}

std::vector<ParkSnapObject> park_snap_procedural_refine(const ParkRows& t, const ParkSnapParams& prm, const ParkSnapRaycast& raycast,
                                                        bool second_pass) {
    std::vector<ParkSnapObject> out;
    if (!raycast) return out;
    const V3& n = t[2];
    const V3 off = madd(n, prm.lift, V3{0.f, 0.f, 0.f});
    V3 x = t[0], y = t[1];
    if (kParkSnapRefineUpY > n[1]) { // a wall: the side axes become (up x n, up)
        y = {0.f, 1.f, 0.f};
        const V3 c = cross(y, n);
        const float l2 = dot3(c, c);
        x = l2 > 0.f ? mul(c, 1.f / std::sqrt(l2)) : V3{0.f, 0.f, 0.f}; // 0x830BD350 (bss 0) threshold
    }
    const V3 start = add(t[3], off);
    std::vector<V3> ends{madd(x, prm.ray_length, start), sub(start, mul(x, prm.ray_length))};
    if (!second_pass) {
        ends.push_back(madd(y, prm.ray_length, start));
        ends.push_back(sub(start, mul(y, prm.ray_length)));
    }
    for (const V3& end : ends) {
        const auto hit = raycast(start, end);
        if (!hit || hit->t <= 0.f) continue; // fcmpu / ble: a NaN passes, as in TU3
        const V3 dn = sub(hit->normal, n);
        if (!(std::fabs(dn[0]) > kParkSnapNormalEpsilon || std::fabs(dn[1]) > kParkSnapNormalEpsilon ||
              std::fabs(dn[2]) > kParkSnapNormalEpsilon))
            continue; // the same surface as the target
        out.push_back(procedural_point(cross(n, hit->normal), n, hit->normal,
                                       sub(sub(hit->position, off), mul(hit->normal, prm.offset))));
    }
    return out;
}

ParkRows park_snap_target_frame(const ParkRows& a, const ParkRows& b) {
    ParkRows x = b;
    x[2] = neg(b[2]);
    const float dy = dot3(a[1], b[1]), dx = dot3(a[1], b[0]);
    if (std::fabs(dy) > std::fabs(dx)) x[1] = mul(b[1], dy >= 0.f ? 1.f : -1.f);
    else x[1] = mul(b[0], dx >= 0.f ? 1.f : -1.f);
    x[0] = cross(x[1], x[2]);
    return x;
}

ParkRows park_snap_orthonormalize(const ParkRows& in) {
    ParkRows out{};
    out[3] = in[3];
    for (int i = 2; i >= 0; --i) {
        V3 v = in[static_cast<std::size_t>(i)];
        for (int k = 2; k > i; --k) {
            const V3& o = out[static_cast<std::size_t>(k)];
            v = sub(v, mul(o, dot3(o, in[static_cast<std::size_t>(i)])));
        }
        const float l2 = dot3(v, v);
        out[static_cast<std::size_t>(i)] = mul(v, 1.f / std::sqrt(l2));
    }
    return out;
}

ParkRows park_snap_transform(const ParkSnapResult& r) {
    if (!r.found) return identity_rows();
    const ParkRows& h = r.held;
    const ParkRows& f = r.from;
    // L = from * held^-1 (columns of held's rotation; the inverse translation (-t)R^T accumulated z, y, x as the code does).
    const V3 c0{h[0][0], h[1][0], h[2][0]}, c1{h[0][1], h[1][1], h[2][1]}, c2{h[0][2], h[1][2], h[2][2]};
    ParkRows l{};
    for (std::size_t i = 0; i < 3; ++i) {
        const V3 a = mul(c0, f[i][0]);
        const V3 b = madd(c1, f[i][1], a);
        l[i] = madd(c2, f[i][2], b);
    }
    V3 t = mul(c2, -h[3][2]);
    t = madd(c1, -h[3][1], t);
    t = madd(c0, -h[3][0], t);
    t = madd(c0, f[3][0], t);
    t = madd(c1, f[3][1], t);
    l[3] = madd(c2, f[3][2], t);
    // L^-1.
    const V3 lc0{l[0][0], l[1][0], l[2][0]}, lc1{l[0][1], l[1][1], l[2][1]}, lc2{l[0][2], l[1][2], l[2][2]};
    V3 lt = mul(lc2, -l[3][2]);
    lt = madd(lc1, -l[3][1], lt);
    lt = madd(lc0, -l[3][0], lt);
    const ParkRows li{lc0, lc1, lc2, lt};
    // S = L^-1 * X, then OrthoNormalizeRotation.
    const ParkRows x = park_snap_target_frame(f, r.to);
    ParkRows s{};
    for (std::size_t i = 0; i < 3; ++i) {
        const V3 a = mul(x[0], li[i][0]);
        const V3 b = madd(x[1], li[i][1], a);
        s[i] = madd(x[2], li[i][2], b);
    }
    V3 p = madd(x[0], li[3][0], x[3]);
    p = madd(x[1], li[3][1], p);
    s[3] = madd(x[2], li[3][2], p);
    return park_snap_orthonormalize(s);
}

bool park_snap_changed(const ParkRows& old_frame, const ParkRows& new_frame, int old_set, int new_set) {
    if (old_set != new_set) return !((old_set == 0 && new_set == 1) || new_set == kGodHandSnapNone);
    if (old_set != 0) return false;
    for (std::size_t i = 0; i < 4; ++i)
        for (std::size_t k = 0; k < 3; ++k)
            if (std::fabs(old_frame[i][k] - new_frame[i][k]) > kParkSnapAcceptThreshold) return true;
    return false;
}

std::optional<GodHandSnapResult> park_snap_match(const GodHandSnapQuery& q, std::span<const ParkSnapObject> from,
                                                 std::span<const ParkSnapObject> to, const ParkSnapRaycast& raycast) {
    const ParkSnapParams prm = park_snap_params(q);
    ParkSnapResult r = park_snap_job(prm, from, to, kParkSnapSubjobs);
    int set = 0;
    if (!r.found) {
        const auto procedural = park_snap_procedural_targets(from, prm, raycast);
        r = park_snap_job(prm, from, procedural, kParkSnapProceduralSubjobs);
        set = 1;
        if (r.found) {
            for (int i = 0; i < kParkSnapRefinePasses; ++i) {
                const auto walls = park_snap_procedural_refine(r.to, prm, raycast, i == 1);
                const ParkSnapResult w = park_snap_job(prm, from, walls, kParkSnapProceduralSubjobs);
                if (!w.found) break;
                r = w;
                set = i + 2;
            }
        }
    }
    if (!r.found) return std::nullopt;
    GodHandSnapResult out;
    out.frame = park_snap_transform(r);
    out.set_index = set;
    return out;
}

} // namespace skate3::assets
