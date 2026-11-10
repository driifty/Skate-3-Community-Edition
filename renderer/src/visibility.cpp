#include "skate3/render/visibility.hpp"
#include <algorithm>
#include <cmath>

namespace skate3::render {

ViewFrustum view_frustum(const Mat4& m, Vec3 camera_position) {
    // Row r of the column-major matrix: (m[r], m[4 + r], m[8 + r], m[12 + r]); clip = M p.
    const auto row = [&](int r) { return std::array<float, 4>{m[r], m[4 + r], m[8 + r], m[12 + r]}; };
    const auto r0 = row(0), r1 = row(1), r2 = row(2), r3 = row(3);
    ViewFrustum f;
    for (int k = 0; k < 4; ++k) {
        f.planes[0][k] = r3[k] + r0[k];
        f.planes[1][k] = r3[k] - r0[k];
        f.planes[2][k] = r3[k] - r1[k];
        f.planes[3][k] = r3[k] + r1[k];
        f.planes[4][k] = r3[k] - r2[k];
        f.planes[5][k] = r2[k];
    }
    for (auto& p : f.planes) {
        const float length = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
        if (!(length > 1e-20f)) { p = {0.f, 0.f, 0.f, 1.f}; continue; }
        for (float& v : p) v /= length;
    }
    f.position = camera_position;
    f.direction = {f.planes[4][0], f.planes[4][1], f.planes[4][2]};
    return f;
}

bool box_in_frustum(const ViewFrustum& f, Vec3 lo, Vec3 hi, float guard) {
    const Vec3 c{(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f};
    const Vec3 e{hi.x - c.x, hi.y - c.y, hi.z - c.z};
    for (const auto& p : f.planes) {
        const float d = p[0] * c.x + p[1] * c.y + p[2] * c.z + p[3] + std::abs(p[0]) * e.x + std::abs(p[1]) * e.y + std::abs(p[2]) * e.z;
        if (d < -guard) return false;
    }
    return true;
}

bool island_area_visible(const ViewFrustum& f, const DetailCullParams& params, Vec3 lo, Vec3 hi, const std::array<float, 4>& area) {
    const auto& n = f.planes[4];
    const float x = n[0] >= 0.f ? lo.x : hi.x, y = n[1] >= 0.f ? lo.y : hi.y, z = n[2] >= 0.f ? lo.z : hi.z;
    const float d = std::max(n[0] * x + n[1] * y + n[2] * z + n[3], 1.f);
    if (!(d >= params.min_dist)) return true;
    const float projected = area[0] * std::abs(f.direction.x) + area[1] * std::abs(f.direction.y) + area[2] * std::abs(f.direction.z);
    return projected * params.optimal_dist / (d * d) >= params.min_area;
}

namespace {
Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 cross3(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float dot3(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 unit(Vec3 a) { const float l = std::sqrt(dot3(a, a)); return l > 0.f ? Vec3{a.x / l, a.y / l, a.z / l} : Vec3{}; }
std::array<float, 4> plane_through(Vec3 n, Vec3 p) { return {n.x, n.y, n.z, -dot3(n, p)}; }
} // namespace

void select_anti_frustums(std::span<const CurtainQuad> quads, const ViewFrustum& f, float radius, std::vector<AntiFrustum>& out) {
    out.clear();
    if (!(radius > 0.f)) return;
    const Vec3 eye = f.position;
    struct Candidate { float distance; std::size_t quad; };
    std::vector<Candidate> near;
    for (std::size_t i = 0; i < quads.size() && out.size() < 32;) {
        // One tree: the quads of one stream asset (consecutive in the sidecar).
        std::size_t end = i;
        near.clear();
        for (; end < quads.size() && quads[end].tree == quads[i].tree; ++end) {
            const auto& q = quads[end].v;
            const Vec3 centre{(q[0].x + q[2].x) * 0.5f, (q[0].y + q[2].y) * 0.5f, (q[0].z + q[2].z) * 0.5f};
            const Vec3 d = sub(centre, eye);
            const float distance = std::sqrt(dot3(d, d));
            if (distance <= radius) near.push_back({distance, end});
        }
        std::stable_sort(near.begin(), near.end(), [](const Candidate& a, const Candidate& b) { return a.distance < b.distance; });
        if (near.size() > 32) near.resize(32);
        for (const Candidate& c : near) {
            if (out.size() >= 32) break;
            const auto& q = quads[c.quad].v;
            // Frustum::TestQuad: dropped only when all four vertices are outside one plane.
            bool outside = false;
            for (const auto& p : f.planes) {
                bool all = true;
                for (const Vec3& v : q) all = all && p[0] * v.x + p[1] * v.y + p[2] * v.z + p[3] < 0.f;
                if (all) { outside = true; break; }
            }
            if (outside) continue;
            const Vec3 n0 = unit(cross3(sub(q[2], q[1]), sub(q[1], q[0])));
            const float s = dot3(sub(q[3], eye), n0) >= 0.f ? -1.f : 1.f;
            AntiFrustum a;
            for (int k = 0; k < 4; ++k) {
                const Vec3 e = sub(q[(k + 1) % 4], q[k]);
                const Vec3 n = unit(cross3(e, sub(q[k], eye)));
                a.planes[k] = plane_through({s * n.x, s * n.y, s * n.z}, q[k]);
            }
            a.planes[4] = plane_through({s * n0.x, s * n0.y, s * n0.z}, q[0]);
            out.push_back(a);
        }
        i = end;
    }
}

bool box_behind_anti_frustum(const AntiFrustum& a, Vec3 lo, Vec3 hi) {
    const Vec3 c{(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f};
    const Vec3 e{hi.x - c.x, hi.y - c.y, hi.z - c.z};
    // The quad plane (index 4) first: most boxes lie in front of it. Same result in any order (all five must hold).
    for (const int k : {4, 0, 1, 2, 3}) {
        const auto& p = a.planes[static_cast<std::size_t>(k)];
        if (p[0] * c.x + p[1] * c.y + p[2] * c.z + p[3] + std::abs(p[0]) * e.x + std::abs(p[1]) * e.y + std::abs(p[2]) * e.z > 0.f) return false;
    }
    return true;
}

namespace {
// True when the box lies wholly on the visible side of one of the anti-frustum's planes: then no box inside it can be behind the quad.
bool box_outside_anti_frustum(const AntiFrustum& a, Vec3 lo, Vec3 hi) {
    const Vec3 c{(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f};
    const Vec3 e{hi.x - c.x, hi.y - c.y, hi.z - c.z};
    for (const int k : {4, 0, 1, 2, 3}) {
        const auto& p = a.planes[static_cast<std::size_t>(k)];
        if (p[0] * c.x + p[1] * c.y + p[2] * c.z + p[3] - (std::abs(p[0]) * e.x + std::abs(p[1]) * e.y + std::abs(p[2]) * e.z) > 0.f) return true;
    }
    return false;
}
} // namespace

std::vector<ClusterGroup> group_clusters(std::span<const DrawCluster> clusters) {
    std::vector<ClusterGroup> out;
    for (std::uint32_t i = 0; i < clusters.size(); ++i) {
        const DrawCluster& c = clusters[i];
        if (!out.empty() && c.group != DrawCluster::no_group && clusters[out.back().first].group == c.group) {
            ClusterGroup& g = out.back();
            ++g.count;
            g.minimum = {std::min(g.minimum.x, c.minimum.x), std::min(g.minimum.y, c.minimum.y), std::min(g.minimum.z, c.minimum.z)};
            g.maximum = {std::max(g.maximum.x, c.maximum.x), std::max(g.maximum.y, c.maximum.y), std::max(g.maximum.z, c.maximum.z)};
        } else out.push_back({i, 1, c.minimum, c.maximum});
    }
    return out;
}

namespace {
// -1 wholly outside one plane (beyond the guard), 1 wholly inside every plane, 0 in between.
int classify_box(const ViewFrustum& f, Vec3 lo, Vec3 hi, float guard) {
    const Vec3 c{(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f};
    const Vec3 e{hi.x - c.x, hi.y - c.y, hi.z - c.z};
    bool inside = true;
    for (const auto& p : f.planes) {
        const float d = p[0] * c.x + p[1] * c.y + p[2] * c.z + p[3];
        const float r = std::abs(p[0]) * e.x + std::abs(p[1]) * e.y + std::abs(p[2]) * e.z;
        if (d + r < -guard) return -1;
        if (d - r < 0.f) inside = false;
    }
    return inside ? 1 : 0;
}
} // namespace

void cull_clusters(std::span<const DrawCluster> clusters, std::span<const ClusterGroup> groups, const ViewFrustum& f, const ClusterCullOptions& o,
                   CulledRanges& out) {
    out.ranges.clear();
    out.visible_clusters = out.area_culled = out.curtain_culled = out.triangles = 0;
    // HOST pruning (same result as testing every pair): per model group, only the anti-frustums its box reaches into are tried on its
    // islands (an island box lies inside its group box).
    std::array<std::uint8_t, 32> reach{};
    std::size_t reach_count = 0;
    const auto behind_curtain = [&](Vec3 lo, Vec3 hi) {
        for (std::size_t k = 0; k < reach_count; ++k)
            if (box_behind_anti_frustum(o.anti_frustums[reach[k]], lo, hi)) return true;
        return false;
    };
    const auto keep = [&](const DrawCluster& c) {
        ++out.visible_clusters;
        out.triangles += c.count / 3;
        if (!out.ranges.empty() && out.ranges.back().first + out.ranges.back().count == c.first && out.ranges.back().cull_back == c.cull_back)
            out.ranges.back().count += c.count;
        else out.ranges.push_back({c.first, c.count, c.cull_back});
    };
    for (const ClusterGroup& g : groups) {
        int group_side = o.frustum ? classify_box(f, g.minimum, g.maximum, o.guard) : 1;
        // The entity cull runs the anti-frustums too (827FA630 shares the camera FrustumParams): a model wholly behind one quad goes.
        reach_count = 0;
        if (group_side >= 0 && o.frustum)
            for (std::size_t k = 0; k < o.anti_frustums.size() && k < reach.size(); ++k)
                if (!box_outside_anti_frustum(o.anti_frustums[k], g.minimum, g.maximum)) reach[reach_count++] = static_cast<std::uint8_t>(k);
        if (group_side >= 0 && o.frustum && reach_count && behind_curtain(g.minimum, g.maximum)) {
            for (std::uint32_t i = g.first; i < g.first + g.count; ++i) out.curtain_culled += !clusters[i].never_cull;
            group_side = -1;
        }
        if (group_side < 0) {
            // Only never-culled clusters (the sky) survive a culled group.
            for (std::uint32_t i = g.first; i < g.first + g.count; ++i)
                if (clusters[i].never_cull) keep(clusters[i]);
            continue;
        }
        for (std::uint32_t i = g.first; i < g.first + g.count; ++i) {
            const DrawCluster& c = clusters[i];
            const bool test = o.frustum && !c.never_cull;
            if (test && group_side == 0 && !box_in_frustum(f, c.minimum, c.maximum, o.guard)) continue;
            if (test && reach_count && behind_curtain(c.minimum, c.maximum)) {
                ++out.curtain_culled;
                continue;
            }
            if (test && o.detail && c.has_area && !island_area_visible(f, o.detail_params, c.minimum, c.maximum, c.area)) {
                ++out.area_culled;
                continue;
            }
            keep(c);
        }
    }
}

} // namespace skate3::render
