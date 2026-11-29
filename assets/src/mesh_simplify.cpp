// SPDX-License-Identifier: GPL-3.0-only
// HOST: half-edge collapse simplification with plane quadrics, for map packs' levels of detail (mesh_simplify.hpp).
#include "skate3/assets/mesh_simplify.hpp"
#include <algorithm>
#include <cmath>
#include <queue>
#include <unordered_map>

namespace skate3::assets::simplify {
namespace {

using V3 = std::array<double, 3>;
V3 sub(const V3& a, const V3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V3 cross(const V3& a, const V3& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
double dot(const V3& a, const V3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
double length(const V3& a) { return std::sqrt(dot(a, a)); }

// A symmetric 4 x 4 quadric (its 10 distinct terms): the sum of squared distances to a set of planes.
struct Quadric {
    double a2{}, ab{}, ac{}, ad{}, b2{}, bc{}, bd{}, c2{}, cd{}, d2{};
    void add_plane(double a, double b, double c, double d) {
        a2 += a * a; ab += a * b; ac += a * c; ad += a * d; b2 += b * b; bc += b * c; bd += b * d; c2 += c * c; cd += c * d; d2 += d * d;
    }
    Quadric& operator+=(const Quadric& q) {
        a2 += q.a2; ab += q.ab; ac += q.ac; ad += q.ad; b2 += q.b2; bc += q.bc; bd += q.bd; c2 += q.c2; cd += q.cd; d2 += q.d2;
        return *this;
    }
    double error(const V3& p) const {
        const double x = p[0], y = p[1], z = p[2];
        return a2 * x * x + 2 * ab * x * y + 2 * ac * x * z + 2 * ad * x + b2 * y * y + 2 * bc * y * z + 2 * bd * y + c2 * z * z + 2 * cd * z + d2;
    }
};

struct Collapse {
    double cost;
    std::uint32_t from, to;
    std::uint32_t from_version, to_version;
    bool operator<(const Collapse& o) const { return cost > o.cost; } // (a min-heap in std::priority_queue)
};

} // namespace

Result simplify(std::span<const std::array<float, 3>> positions, std::span<const std::uint32_t> indices, std::span<const std::uint8_t> locked_by_id,
                std::size_t target_triangles, double max_error) {
    Result result;
    // local vertex ids
    std::unordered_map<std::uint32_t, std::uint32_t> local;
    std::vector<std::uint32_t> global;
    std::vector<std::array<std::uint32_t, 3>> tris;
    tris.reserve(indices.size() / 3);
    for (std::size_t t = 0; t + 2 < indices.size(); t += 3) {
        std::array<std::uint32_t, 3> tri{};
        for (std::size_t k = 0; k < 3; ++k) {
            const auto [it, added] = local.try_emplace(indices[t + k], static_cast<std::uint32_t>(global.size()));
            if (added) global.push_back(indices[t + k]);
            tri[k] = it->second;
        }
        tris.push_back(tri);
    }
    const std::size_t n = global.size();
    std::vector<V3> pos(n);
    std::vector<std::uint8_t> locked(n), removed(n);
    std::vector<std::uint32_t> version(n);
    for (std::size_t v = 0; v < n; ++v) {
        const auto& p = positions[global[v]];
        pos[v] = {p[0], p[1], p[2]};
        locked[v] = global[v] < locked_by_id.size() ? locked_by_id[global[v]] : 0;
    }
    std::vector<std::uint8_t> alive(tris.size(), 1);
    std::vector<std::vector<std::uint32_t>> around(n); // the triangles at each vertex (dead ones dropped lazily)
    std::vector<Quadric> q(n);
    std::vector<V3> facing(tris.size()); // each triangle's own unit normal as given: no collapse may turn one far from it
    std::size_t living = 0;
    for (std::uint32_t t = 0; t < tris.size(); ++t) {
        const auto& tri = tris[t];
        if (tri[0] == tri[1] || tri[1] == tri[2] || tri[0] == tri[2]) { alive[t] = 0; continue; }
        const V3 nrm = cross(sub(pos[tri[1]], pos[tri[0]]), sub(pos[tri[2]], pos[tri[0]]));
        const double len = length(nrm);
        for (const auto v : tri) around[v].push_back(t);
        ++living;
        if (len <= 1e-12) continue;
        const V3 u{nrm[0] / len, nrm[1] / len, nrm[2] / len};
        facing[t] = u;
        Quadric k;
        k.add_plane(u[0], u[1], u[2], -dot(u, pos[tri[0]]));
        for (const auto v : tri) q[v] += k;
    }
    const auto normal_of = [&](const std::array<std::uint32_t, 3>& tri, std::uint32_t from, std::uint32_t to) {
        V3 p[3];
        for (std::size_t k = 0; k < 3; ++k) p[k] = pos[tri[k] == from ? to : tri[k]];
        return cross(sub(p[1], p[0]), sub(p[2], p[0]));
    };
    std::priority_queue<Collapse> heap;
    const auto push = [&](std::uint32_t from, std::uint32_t to) {
        if (locked[from] || removed[from] || removed[to] || from == to) return;
        Quadric sum = q[from];
        sum += q[to];
        heap.push({std::max(0.0, sum.error(pos[to])), from, to, version[from], version[to]});
    };
    for (std::uint32_t t = 0; t < tris.size(); ++t) {
        if (!alive[t]) continue;
        for (std::size_t k = 0; k < 3; ++k) {
            push(tris[t][k], tris[t][(k + 1) % 3]);
            push(tris[t][(k + 1) % 3], tris[t][k]);
        }
    }
    std::vector<std::uint32_t> mark(n, 0);
    std::uint32_t stamp = 0;
    while (living > target_triangles && !heap.empty()) {
        const Collapse c = heap.top();
        heap.pop();
        if (removed[c.from] || removed[c.to] || version[c.from] != c.from_version || version[c.to] != c.to_version) continue;
        if (c.cost > max_error) break;
        // the edge must still exist, and the link condition hold (the two share no neighbour but the edge's own opposite corners)
        ++stamp;
        bool edge = false;
        std::size_t shared_faces = 0;
        for (const auto t : around[c.from])
            if (alive[t]) {
                for (const auto v : tris[t]) mark[v] = stamp;
                if (tris[t][0] == c.to || tris[t][1] == c.to || tris[t][2] == c.to) { edge = true; ++shared_faces; }
            }
        if (!edge) continue;
        std::size_t common = 0;
        ++stamp;
        std::vector<std::uint32_t> to_neighbours;
        for (const auto t : around[c.to])
            if (alive[t])
                for (const auto v : tris[t])
                    if (v != c.to && v != c.from) to_neighbours.push_back(v);
        // (count the from-side neighbours seen above that are also the to-side's)
        {
            const std::uint32_t seen = stamp - 1;
            std::sort(to_neighbours.begin(), to_neighbours.end());
            to_neighbours.erase(std::unique(to_neighbours.begin(), to_neighbours.end()), to_neighbours.end());
            for (const auto v : to_neighbours) common += mark[v] == seen;
        }
        if (common > shared_faces) continue;
        // no triangle may flip or collapse to a sliver
        bool ok = true;
        for (const auto t : around[c.from]) {
            if (!alive[t]) continue;
            const auto& tri = tris[t];
            if (tri[0] == c.to || tri[1] == c.to || tri[2] == c.to) continue; // (removed by the collapse)
            // against the triangle's own normal as given (step by step a little each time would add up to a flip)
            const V3 after = normal_of(tri, c.from, c.to);
            const double la = length(after);
            if (la <= 1e-12 || dot(facing[t], after) < 0.25 * la) { ok = false; break; }
            // a sliver: area small against its longest edge squared
            V3 p[3];
            for (std::size_t k = 0; k < 3; ++k) p[k] = pos[tri[k] == c.from ? c.to : tri[k]];
            const double e = std::max({dot(sub(p[1], p[0]), sub(p[1], p[0])), dot(sub(p[2], p[1]), sub(p[2], p[1])), dot(sub(p[0], p[2]), sub(p[0], p[2]))});
            if (la < 0.02 * e) { ok = false; break; }
        }
        if (!ok) continue;
        // collapse: the edge's triangles go, the rest move onto `to`
        for (const auto t : around[c.from]) {
            if (!alive[t]) continue;
            auto& tri = tris[t];
            if (tri[0] == c.to || tri[1] == c.to || tri[2] == c.to) {
                alive[t] = 0;
                --living;
                continue;
            }
            for (auto& v : tri)
                if (v == c.from) v = c.to;
            around[c.to].push_back(t);
        }
        removed[c.from] = 1;
        around[c.from].clear();
        q[c.to] += q[c.from];
        ++version[c.to];
        result.error = std::max(result.error, c.cost);
        // the costs round `to` changed
        std::vector<std::uint32_t> keep;
        keep.reserve(around[c.to].size());
        for (const auto t : around[c.to])
            if (alive[t]) keep.push_back(t);
        around[c.to] = std::move(keep);
        for (const auto t : around[c.to])
            for (const auto v : tris[t])
                if (v != c.to) {
                    push(v, c.to);
                    push(c.to, v);
                }
    }
    result.indices.reserve(living * 3);
    for (std::uint32_t t = 0; t < tris.size(); ++t)
        if (alive[t])
            for (const auto v : tris[t]) result.indices.push_back(global[v]);
    return result;
}

} // namespace skate3::assets::simplify
