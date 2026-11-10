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
    out.visible_clusters = out.area_culled = out.triangles = 0;
    const auto keep = [&](const DrawCluster& c) {
        ++out.visible_clusters;
        out.triangles += c.count / 3;
        if (!out.ranges.empty() && out.ranges.back().first + out.ranges.back().count == c.first && out.ranges.back().cull_back == c.cull_back)
            out.ranges.back().count += c.count;
        else out.ranges.push_back({c.first, c.count, c.cull_back});
    };
    for (const ClusterGroup& g : groups) {
        const int group_side = o.frustum ? classify_box(f, g.minimum, g.maximum, o.guard) : 1;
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
            if (test && o.detail && c.has_area && !island_area_visible(f, o.detail_params, c.minimum, c.maximum, c.area)) {
                ++out.area_culled;
                continue;
            }
            keep(c);
        }
    }
}

} // namespace skate3::render
