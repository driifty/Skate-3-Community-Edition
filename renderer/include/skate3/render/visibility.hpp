#pragma once
#include "skate3/collision.hpp"
#include "skate3/render/camera.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

// View-frustum culling of the static map (research/RENDER_CULL_LOD.md). TU3 culls every renderable entity's world AABB, and inside a
// WorldPresEntityOptimesh every island AABB, with DoFrustumCulling 82816A40 (run by Sk8::VectorizedCullingJob 82817138) against the
// six planes Frustum::ComputeFrustum 82809600 builds from the camera's combined matrix; a visible island is one DrawIndexed of its own
// (WorldPresEntityOptimesh::FillMtlSrtKeyListWithCulledKeys 82792300 compacts the visible island indices per mesh).
namespace skate3::render {

// Six normalised planes (a, b, c, d), inside where a x + b y + c z + d >= 0, in TU3's ComputeFrustum order: left (col3 + col0),
// right (col3 - col0), top (col3 - col1), bottom (col3 + col1), near, far.
struct ViewFrustum {
    std::array<std::array<float, 4>, 6> planes{};
    Vec3 position{};  // the camera position (FrustumParams mViewPosition)
    Vec3 direction{}; // the view axis in world space (FrustumParams mViewDirection = column 2 of the camera matrix, 82809F04..24)
};

// The port's frustum from the exact matrix the scene is drawn with (camera.hpp: column-major, clip = M p, Vulkan clip space
// -w <= x, y <= w, 0 <= z <= w), so a box that fails is wholly outside what the GPU rasterises. HOST mapping of TU3's planes: x / y
// as 82809600 (rows 3 +- 0, 3 +- 1); near = row 3 - row 2 (reverse-Z: z <= w at the near plane); far = row 2 (z >= 0; the port's
// projection has no far plane, so this one only rejects what lies behind the camera's eye plane). Planes are normalised
// (Frustum::NormalizePlane 82809538), so plane values are metres; a plane with no normal (the infinite far plane) becomes (0, 0, 0, 1).
// `direction` is the near plane's normal (the camera's forward axis).
ViewFrustum view_frustum(const Mat4& view_projection, Vec3 camera_position);

// DoFrustumCulling 82816A40 82816D20..82816E30 (RECOVERED): centre c = (min + max) 0.5, extent e = max - c; the box is visible when
// for every plane n . c + d + |n| . e >= 0 (no guard band in TU3). `guard` (metres) widens that test: HOST, a margin against the
// float rounding between this test and the GPU's clipper (the port passes 0.01).
bool box_in_frustum(const ViewFrustum&, Vec3 minimum, Vec3 maximum, float guard = 0.f);

// The renderview collection's detail-cull fields that Frustum::UpdateCullParams 82809E00 copies into FrustumParams (rendering class
// layout offsets; RECOVERED values of rendering/renderview 0x51416546B54F421D, the collection SceneRenderView's ctor 827FA190 binds).
struct DetailCullParams {
    float optimal_dist = 900.f; // layout +0x20 (0x0DFF1563C7D13EEC) -> FrustumParams mOptimalDist
    float min_dist = 120.f;     // layout +0x30 (0xD8A8025BE6C733D3) -> mMinDist
    float min_area = 0.2f;      // layout +0x34 (0xB406EA48DB1CEDF2) -> mMinArea
};

// DoFrustumCulling 82817048..828170D4 (RECOVERED), run for a box that passed the planes when its list carries island areas
// (IslandCullingParams +4: the Optimesh scene cull; entity and shadow culls pass none): the box corner nearest along the near plane's
// normal (n.k >= 0 ? min.k : max.k), its distance d = max(near . corner, 1); beyond min_dist the box stays only while
// (area.x |dir.x| + area.y |dir.y| + area.z |dir.z|) optimal_dist / d^2 >= min_area. TU3 takes the reciprocal with vrefp plus one
// Newton step; this divides exactly (HOST).
bool island_area_visible(const ViewFrustum&, const DetailCullParams&, Vec3 minimum, Vec3 maximum, const std::array<float, 4>& area);

// One cullable range of a map index list: [first, first + count) indices, all of one cull mode, with the world box of its vertices.
// From a TU3 island (has_area: its retail area float4) or, without island data, a HOST block of consecutive triangles.
struct DrawCluster {
    std::uint32_t first{}, count{};
    Vec3 minimum{}, maximum{};
    std::array<float, 4> area{};
    bool has_area = false; // island_area_visible applies (a TU3 island whose lane group TU3 area-tests)
    bool cull_back = false;
    // Never culled: the sky (family 40), whose vertex program moves it with the camera (map.vert), so its stored box means nothing
    // (TU3 draws it as a SkyPresEntity of its own, not through the Optimesh island cull).
    bool never_cull = false;
    // The retail model (WorldPresEntityOptimesh) the island belongs to; clusters with one group value in a row form a ClusterGroup.
    // no_group: a cluster of its own (HOST blocks).
    static constexpr std::uint32_t no_group = 0xFFFFFFFFu;
    std::uint32_t group = no_group;
    // The box as centre / half extent (DoFrustumCulling's form), filled by group_clusters for the per-frame tests.
    Vec3 centre{}, extent{};
};

// A run of consecutive clusters of one retail model with the union of their boxes: TU3 tests the entity's AABB first (the scene
// view's entity cull, 827FA630) and runs the island cull only for visible entities (827FA7F0 vt+48). A group wholly inside every
// plane needs no island plane tests (each island box lies in the model's box); one wholly outside drops all its islands.
struct ClusterGroup {
    std::uint32_t first{}, count{}; // clusters [first, first + count)
    Vec3 minimum{}, maximum{};
    Vec3 centre{}, extent{};
};
// Also fills each cluster's centre / extent.
std::vector<ClusterGroup> group_clusters(std::span<DrawCluster>);

// HOST stand-in for TU3's islands: consecutive triangles of [first, first + count) of `indices`, cut where `cull_back(t)` changes, where
// the vertex material changes, at `max_triangles`, or when the box would grow past `max_extent` metres on any axis.
// `positions` is the vertex array with `stride_floats` floats per vertex; `material(t)` / `cull_back(t)` take the triangle's first index
// position in `indices`.
template <class Material, class Cull>
std::vector<DrawCluster> host_draw_clusters(std::span<const float> positions, std::size_t stride_floats, std::span<const std::uint32_t> indices,
                                            std::uint32_t first, std::uint32_t count, std::uint32_t max_triangles, float max_extent,
                                            Material material, Cull cull_back) {
    std::vector<DrawCluster> out;
    DrawCluster c{};
    std::uint32_t current_material = 0;
    const auto flush = [&] { if (c.count) out.push_back(c); c = {}; };
    for (std::uint32_t t = first; t + 2 < first + count; t += 3) {
        const std::uint32_t m = material(t);
        const bool cull = cull_back(t);
        Vec3 lo{INFINITY, INFINITY, INFINITY}, hi{-INFINITY, -INFINITY, -INFINITY};
        for (std::uint32_t k = 0; k < 3; ++k) {
            const float* p = positions.data() + std::size_t{indices[t + k]} * stride_floats;
            lo = {std::min(lo.x, p[0]), std::min(lo.y, p[1]), std::min(lo.z, p[2])};
            hi = {std::max(hi.x, p[0]), std::max(hi.y, p[1]), std::max(hi.z, p[2])};
        }
        if (c.count) {
            const Vec3 nlo{std::min(c.minimum.x, lo.x), std::min(c.minimum.y, lo.y), std::min(c.minimum.z, lo.z)};
            const Vec3 nhi{std::max(c.maximum.x, hi.x), std::max(c.maximum.y, hi.y), std::max(c.maximum.z, hi.z)};
            const bool too_big = nhi.x - nlo.x > max_extent || nhi.y - nlo.y > max_extent || nhi.z - nlo.z > max_extent;
            if (m != current_material || cull != c.cull_back || c.count >= 3 * max_triangles || too_big) flush();
        }
        if (!c.count) { c.first = t; c.minimum = lo; c.maximum = hi; c.cull_back = cull; current_material = m; }
        else {
            c.minimum = {std::min(c.minimum.x, lo.x), std::min(c.minimum.y, lo.y), std::min(c.minimum.z, lo.z)};
            c.maximum = {std::max(c.maximum.x, hi.x), std::max(c.maximum.y, hi.y), std::max(c.maximum.z, hi.z)};
        }
        c.count += 3;
    }
    flush();
    return out;
}

// ---- Anti-frustums ("viz curtains": TU3's occluders) ----
// A retail anti-frustum quad (TOC 0x00EB0025, tAntiFrustumData: 4 world-space vertices, convex and planar), from the map's sidecar;
// `tree` is the stream asset holding it (AntiFrustumManager::AddAntiFustums 827FD2B8 builds one KD tree per asset, keyed by the quad
// centre 0.5 (v0 + v2)).
struct CurtainQuad {
    std::array<Vec3, 4> v{};
    std::uint32_t tree{};
};
// The five planes (a, b, c, d) of one selected quad, "behind" where a x + b y + c z + d <= 0 (DoFrustumCulling 82816EC4..82817014:
// a box is culled when all 8 corners are behind all 5 planes of one anti-frustum).
struct AntiFrustum { std::array<std::array<float, 4>, 5> planes{}; };
// AntiFrustumManager::Select_Antifrustums 827FD548 + GetAntiFrustumPlanes 827FD730 (RECOVERED; research/RENDER_CULL_LOD.md 1.5):
// per tree, the quads whose centre lies within `radius` of the eye (KDTree::FindNear: up to 32, nearest first), each kept unless its 4
// vertices are all outside one view plane (Frustum::TestQuad 82809950), until 32 are kept. Planes: n0 = normalize((v2 - v1) x (v1 - v0)),
// s = (v3 - eye) . n0 >= 0 ? -1 : 1; near = (s n0, through v0); side i = (s normalize(e_i x (v_i - eye)), through v_i), e_i = v_(i+1) - v_i:
// the pyramid behind the quad as seen from the eye. TU3 walks the trees in its hash map's bucket order; here sidecar (stream) order
// (INFERRED stand-in: it only changes which quads fill the 32 slots when more qualify).
void select_anti_frustums(std::span<const CurtainQuad>, const ViewFrustum&, float radius, std::vector<AntiFrustum>& out);
bool box_behind_anti_frustum(const AntiFrustum&, Vec3 minimum, Vec3 maximum);

// A run of the uploaded index buffer: [first, first + count) index positions.
struct IndexRun { std::uint32_t first{}, count{}; };
// Draws [first, first + count) without the parts covered by `excluded` (sorted, non-overlapping runs): calls draw(first, count) for each
// remaining piece, in order.
template <class Draw>
void for_each_unexcluded(std::uint32_t first, std::uint32_t count, std::span<const IndexRun> excluded, Draw draw) {
    std::uint32_t at = first;
    const std::uint32_t end = first + count;
    for (const IndexRun& e : excluded) {
        if (e.first + e.count <= at) continue;
        if (e.first >= end) break;
        if (e.first > at) draw(at, e.first - at);
        at = std::max(at, e.first + e.count);
        if (at >= end) return;
    }
    if (at < end) draw(at, end - at);
}

// Per-frame result of culling a cluster list: the visible clusters merged into draw ranges (adjacent visible clusters of one cull
// mode become one range; order unchanged, so the depth-test ties resolve as before), plus counters for the RENDER_STATS line.
struct CulledRanges {
    struct Range { std::uint32_t first{}, count{}; bool cull_back{}; };
    std::vector<Range> ranges;
    std::uint32_t visible_clusters{}, area_culled{}, curtain_culled{}, triangles{};
};
struct ClusterCullOptions {
    bool frustum = true;     // false: every cluster (the pre-culling draw, for comparisons)
    bool detail = true;      // island_area_visible for clusters with has_area
    float guard = 0.01f;     // HOST margin (box_in_frustum)
    DetailCullParams detail_params{};
    std::span<const AntiFrustum> anti_frustums{}; // this frame's selection (select_anti_frustums); empty: none
};
void cull_clusters(std::span<const DrawCluster>, std::span<const ClusterGroup>, const ViewFrustum&, const ClusterCullOptions&, CulledRanges& out);

} // namespace skate3::render
