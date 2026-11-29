#pragma once
// ==== respawn ==== The deck viewer's TU3 checkpoint history (the automatic bail respawn that
// Teleporting 702's actor reply comes from), ported from the read-only Rust reference
// (skate 3 recomp 2e16697), same arithmetic policy as the other viewer ports:
//   History / Candidate / Observation  skate-core player/respawn.rs (82BFB068..82BFCB38: observe
//                                      82BFB1E0 / 82BFB3F8, insert 82BFCB38, pop_best 82BFC550,
//                                      automatic 82BFC9B0, surface table 82BFB698)
//   Settings / Scene / heading / flip  skate-game physics/respawn.rs (actor 82592518 -> reply
//                                      825926F8; the riding transform 82591E30; the scene
//                                      ground 82BFBC18 / location 82BFBB48 / occupants 82BFB928 /
//                                      edges 82C1EAD8 predicates)
//   query                              skate-game physics/offboard/contact_queries.rs (the
//                                      BipedToolkit probe layout over the static BoardWorld)
//   horizontal_spawn / match_board_stance  skate-game physics/input_teleport.rs (82DB8A10..8BB4)
// The viewer's glue (observation producers, the 702 request / reply and the teleport placement)
// lives in main.cpp's "==== respawn ====" blocks. CTest respawn_camera_vs_rust replays the
// private Rust trace (research/private/respawn-camera-ref-stage) word for word.
#include "air_trajectory.hpp"
#include "offboard_contacts.hpp"
#include "riding_reference.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace skate3::viewer::reference::respawn {
namespace bw = offboard::board_world;
using Matrix = Frame; // AnimationPartTransform: columns Ri, Up, At, translation

struct Candidate {
    Matrix transform{};
    std::uint32_t stance{};
    bool offboard{};
    float score{};
    bool operator==(const Candidate&) const = default;
};
struct Ground {
    V4 position{};
    bool offboard{};
};
// Completed native packet fields (respawn.rs Observation).
struct Observation {
    std::int32_t measurements{};        // conditioner164 (EmpiricalMeasurements 82DE5858)
    V4 root_position{};                 // Skeleton416, unmirrored 11920 translation
    V4 com_position{};                  // Skeleton64, physical COM 16144
    bool teleport_requested{};          // State69
    std::uint32_t physical_state{};     // State16
    std::uint32_t state_frames{};       // State4 (Player1312)
    bool ground_suppressed{};           // Ground323 (Processed grind 1516 bit 27)
    bool offboard_correction{};         // OffBoard333 (Biped contact correction active)
    std::uint32_t ground_category{};    // Collision16 low 16
    std::array<std::uint32_t, 2> foot_categories{}; // OffBoard52 / 56 packed categories
    Matrix riding_transform{};          // 82591E30(false)
    Matrix offboard_transform{};        // 82591E30(true)
    std::uint32_t stance{};             // 82592B68
    bool alternate_world{};             // SimController virtual0
};

// 82BFB3F8 rejects these categories; category 8 explicitly requests off-board.
inline bool surface_allowed(std::uint32_t category) { return !(category == 5 || category == 6 || category == 9 || category == 12 || category == 13); }
// Jump table 82BFB698: category 1 / 2 = 100, 3 / 4 = 50, 11 = 20, all others 0.
inline float surface_score(std::uint32_t category) {
    switch (category) {
    case 1: case 2: return 100.f;
    case 3: case 4: return 50.f;
    case 11: return 20.f;
    default: return 0.f;
    }
}
inline float distance_squared(const V4& a, const V4& b) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return x * x + y * y + z * z;
}

// TU3 actor checkpoint history (82BFB068..82BFCB38). Scene: ground / location / occupants / edges.
class History {
public:
    explicit History(const Candidate& initial)
        : initial_(initial), entries_{initial}, cooldown_(20), current_orientation(kIdentity), current_position(initial.transform[3]) {}

    // 82BFB1E0 / 82BFB3F8: one completed physical publication per update.
    template <class Scene> void observe(const Observation& in, std::uint32_t minimum_state_frames, Scene& scene) {
        current_position = in.com_position;
        if (!recording_due(in.measurements, in.root_position) || in.teleport_requested) return;
        Matrix transform{};
        bool offboard = false;
        float score = 0.f;
        switch (in.physical_state) {
        case 100: case 104:
            current_orientation = in.riding_transform; // precedes the 15-frame gate and the terrain checks
            if (in.state_frames <= minimum_state_frames || in.ground_suppressed || !surface_allowed(in.ground_category)) return;
            offboard = in.ground_category == 8;
            // 82BFB350..B360: the recorded frame is 82591E30(isOffboard) with 82BFB3F8's category-8 byte, so a category-8
            // surface records the off-board root frame; only the orientation latch above is always 82591E30(false).
            transform = offboard && !::skate3::viewer::reference::rust_parity::checkpoint_category8_riding_frame ? in.offboard_transform : in.riding_transform;
            score = surface_score(in.ground_category);
            break;
        case 500: case 502:
            if (in.state_frames <= minimum_state_frames || in.offboard_correction) return;
            transform = in.offboard_transform;
            offboard = true;
            score = std::max(surface_score(in.foot_categories[0]), surface_score(in.foot_categories[1]));
            break;
        default: return;
        }
        if (!scene.location(transform) || !scene.edges(transform)) return;
        if (!in.alternate_world && !scene.ground(transform)) return;
        insert(Candidate{transform, in.stance, offboard, score}); // the recording path discards the ray's hit
    }
    // 82BFB1E0: call even when the physical state cannot supply a candidate.
    bool recording_due(std::int32_t measurements, const V4& root_position) {
        bool eligible = measurements >= 120;
        if (!eligible) cooldown_ = 0;
        if (cooldown_ > 0) {
            --cooldown_;
            eligible = false;
        }
        if (!eligible) return false;
        for (auto it = entries_.rbegin(); it != entries_.rend(); ++it)
            if (distance_squared(it->transform[3], root_position) < 2.25f) return false;
        return true;
    }
    // 82BFCB38: construction and successful recording both refresh the cooldown.
    void insert(const Candidate& candidate) {
        if (entries_.size() == 32) entries_.erase(entries_.begin());
        entries_.push_back(candidate);
        cooldown_ = 20;
    }
    // 82BFC9B0 (automatic actor reset 82592518): the current position with the last riding orientation,
    // else the best history entries (each removed when selected), else the newest / initial entry.
    template <class Scene> Candidate automatic(std::uint32_t stance, Scene& scene) {
        Matrix transform = current_orientation;
        transform[3] = current_position;
        if (const std::optional<Ground> ground = scene.ground(transform)) {
            if (scene.location(transform) && scene.occupants(transform) && scene.edges(transform)) {
                if (ground->offboard) transform[3][1] = ground->position[1];
                return Candidate{transform, stance, ground->offboard, 0.f};
            }
        }
        while (const std::optional<Candidate> candidate = pop_best())
            if (scene.location(candidate->transform) && scene.occupants(candidate->transform)) return *candidate;
        if (!entries_.empty()) return entries_.back();
        return Candidate{initial_.transform, stance, false, 0.f};
    }
    const std::vector<Candidate>& entries() const { return entries_; }
    std::int32_t cooldown() const { return cooldown_; }

private:
    // 82BFC550: descending score, newest wins ties (age 0 -100, age > 5 -200).
    std::optional<Candidate> pop_best() {
        std::optional<std::size_t> best;
        float score = -99990.f;
        std::size_t age = 0;
        for (std::size_t index = entries_.size(); index-- > 0; ++age) {
            float value = entries_[index].score;
            if (age < 1) value -= 100.f;
            if (age > 5) value -= 200.f;
            if (value > score) {
                best = index;
                score = value;
            }
        }
        if (!best) return std::nullopt;
        const Candidate selected = entries_[*best];
        entries_.erase(entries_.begin() + static_cast<std::ptrdiff_t>(*best));
        return selected;
    }
    Candidate initial_;
    std::vector<Candidate> entries_; // native 33 slots reserve one sentinel: 32 entries
    std::int32_t cooldown_;

public:
    Matrix current_orientation; // 208: only eligible riding states write it
    V4 current_position;        // 272: every actor update writes Skeleton64
};

// skate-game respawn.rs Settings (Runtime::load: class Hash_12B64C0E804B0853 / default).
struct Settings {
    float height{}, radius{}, drop{}, normal_y{};
    std::uint32_t minimum_frames{};
    static Settings load(const anim::StockCollections& d) {
        const char* c = "Hash_12B64C0E804B0853";
        return {d.real(c, "default", "Hash_C0526C883AF0ECCA"), d.real(c, "default", "Hash_CEB092E418A5B001"),
                d.real(c, "default", "Hash_8ABE098D3806D273"), d.real(c, "default", "Hash_ADD032CACF6A1C15"),
                d.integer(c, "default", "Hash_10B7C3A9CC8D3721")};
    }
};

// contact_queries.rs: one probe over the static BoardWorld (Ground, Island, then Conditional when the
// island flags are 3), canonical mesh order, matching group -1 or the actor's, the nearest unclamped
// triangle_segment fraction (the first equal hit retained).
struct Probe {
    V4 start{}, end{};
    float radius{};
};
struct Hit {
    trajectory::TriangleLineHit geometry{};
    std::uint16_t packed_surface{};
    std::size_t mesh_index{};
    bw::AffineTransform support_frame{};
};
inline std::optional<Hit> query(const bw::BoardWorld& world, const Probe& probe, std::uint32_t matching_id) {
    const bw::QueryMetadata& metadata = world.query_metadata();
    const offboard::Vector3 start{probe.start[0], probe.start[1], probe.start[2]}, end{probe.end[0], probe.end[1], probe.end[2]};
    const std::array<float, 3> origin{start.x, start.y, start.z}, delta{end.x - start.x, end.y - start.y, end.z - start.z};
    std::optional<Hit> nearest;
    const bool identity = std::all_of(metadata.meshes.begin(), metadata.meshes.end(),
                                      [](const bw::QueryMesh& m) { return m.local_to_world == bw::AFFINE_IDENTITY; });
    std::vector<std::size_t> candidates;
    if (identity) {
        candidates = world.line_candidates(start, end, probe.radius);
    } else {
        candidates.resize(world.triangles().size());
        for (std::size_t i = 0; i < candidates.size(); ++i) candidates[i] = i;
    }
    for (const bw::QueryPool pool : {bw::QueryPool::Ground, bw::QueryPool::Island, bw::QueryPool::Conditional}) {
        if (pool == bw::QueryPool::Conditional && metadata.island_flags != 3u) continue;
        for (std::size_t mesh_index = 0; mesh_index < metadata.meshes.size(); ++mesh_index) {
            const bw::QueryMesh& mesh = metadata.meshes[mesh_index];
            if (mesh.pool != pool || !(mesh.matching_group == -1 || mesh.matching_group == static_cast<std::int32_t>(matching_id))) continue;
            const auto first = std::lower_bound(candidates.begin(), candidates.end(), mesh.triangle_range.start);
            const auto last = std::lower_bound(candidates.begin(), candidates.end(), mesh.triangle_range.end);
            for (auto it = first; it != last; ++it) {
                const bw::WorldTriangle& triangle = world.triangles()[*it];
                const bw::AffineTransform& frame = mesh.local_to_world;
                std::array<std::array<float, 3>, 3> vertices{};
                for (std::size_t v = 0; v < 3; ++v) {
                    const offboard::Vector3& p = triangle.vertices[v];
                    const offboard::Vector3& t = frame.translation;
                    const auto& b = frame.columns;
                    vertices[v] = {std::fma(b[2][0], p.z, std::fma(b[1][0], p.y, std::fma(b[0][0], p.x, t.x))),
                                   std::fma(b[2][1], p.z, std::fma(b[1][1], p.y, std::fma(b[0][1], p.x, t.y))),
                                   std::fma(b[2][2], p.z, std::fma(b[1][2], p.y, std::fma(b[0][2], p.x, t.z)))};
                }
                trajectory::TriangleLineHit geometry{};
                // Static world triangles carry fatness 0 (WorldTriangle::from_vertices).
                if (trajectory::triangle_segment(geometry, origin, delta, vertices, probe.radius, 0.f) &&
                    (!nearest || geometry.fraction < nearest->geometry.fraction))
                    nearest = Hit{geometry, metadata.packed_surfaces[*it], mesh_index, frame};
            }
        }
    }
    return nearest;
}

// respawn.rs flip / heading (82591E30 keeps the source axes at low speed or near-vertical travel).
inline void flip(Matrix& m) {
    for (const int column : {0, 2})
        for (float& lane : m[column]) lane = -lane;
}
inline Matrix heading(Matrix m, const V4& velocity) {
    const float square = velocity[0] * velocity[0] + velocity[1] * velocity[1] + velocity[2] * velocity[2];
    if (square > 0.25f) {
        const float inv = 1.f / std::sqrt(square);
        const V4 forward{velocity[0] * inv, 0.f, velocity[2] * inv, 0.f};
        if (forward[0] * forward[0] + forward[2] * forward[2] > 0.9f) {
            m[0] = {forward[2], 0.f, -forward[0], 0.f};
            m[1] = {0.f, 1.f, 0.f, 0.f};
            m[2] = forward;
        }
    }
    return m;
}

// respawn.rs Scene: the single-player static scene's predicates.
struct Scene {
    const bw::BoardWorld* world{};
    const Settings* settings{};
    // 82BFBC18: a ray 10 m down from 0.1 above the point (normal, drop and surface gates), then the
    // capsule above it must be clear.
    std::optional<Ground> ground(const Matrix& transform) const {
        V4 start = transform[3];
        start[1] += 0.1f;
        V4 end = start;
        end[1] -= 10.f;
        const std::optional<Hit> hit = query(*world, Probe{start, end, 0.f}, 0u); // the only actor's matching identity 0
        if (!hit) return std::nullopt;
        const std::uint32_t category = (static_cast<std::uint32_t>(hit->packed_surface) >> 7) & 31u;
        if (hit->geometry.normal[1] < settings->normal_y || start[1] - hit->geometry.position[1] > settings->drop || !surface_allowed(category))
            return std::nullopt;
        V4 bottom = start;
        bottom[1] += settings->radius;
        V4 top = bottom;
        top[1] += settings->height;
        if (query(*world, Probe{bottom, top, settings->radius}, 0u)) return std::nullopt;
        const auto& p = hit->geometry.position;
        return Ground{{p[0], p[1], p[2], 0.f}, category == 8};
    }
    // ==== online ==== an online game's play-area boundary (online_boundary.hpp IsPositionOk with the 13 m margin): a breadcrumb
    // is kept only well inside it (the Skate 2 port's breadcrumb predicate, actor_breadcrumb_collision_navmesh.rs). Null offline.
    bool (*position_ok)(const void* context, float x, float z) = nullptr;
    const void* position_ok_context = nullptr;
    // 82BFBB48: true in normal-world mode, before provider invocation. HOST: the online boundary's test (position_ok).
    bool location(const Matrix& transform) const {
        return !position_ok || position_ok(position_ok_context, transform[3][0], transform[3][2]);
    }
    // 82BFB928 queries LivingWorldManager pedestrians / vehicles: none in this world.
    bool occupants(const Matrix&) const { return true; }
    // 82C1EAD8: authored static edges in order (capacity 40) closer than 0.3 m.
    bool edges(const Matrix& transform) const {
        const V4& p = transform[3];
        const bw::Bounds bounds{{p[0] - 0.3f, p[1] - 0.6f, p[2] - 0.3f}, {p[0] + 0.3f, p[1] + 0.6f, p[2] + 0.3f}};
        // ==== drop-in ==== BoxTest 82C1EAD8 over the grind data when the host set it (board_world::BoardWorld::grind_box_test),
        // else the authored static edges as before.
        std::vector<std::array<std::array<float, 3>, 2>> found;
        if (const auto& box_test = world->grind_box_test()) {
            for (const auto& e : box_test(bounds)) found.push_back({{{e[0][0], e[0][1], e[0][2]}, {e[1][0], e[1][1], e[1][2]}}});
        } else {
            for (const bw::EdgeSegment& edge : world->query_metadata().static_edges) {
                if (!edge.local_bounds.overlaps(bounds)) continue;
                if (found.size() == 40) break;
                found.push_back({{{edge.start.x, edge.start.y, edge.start.z}, {edge.end.x, edge.end.y, edge.end.z}}});
            }
        }
        for (const auto& [start, finish] : found) {
            std::array<float, 3> delta{};
            for (std::size_t i = 0; i < 3; ++i) delta[i] = finish[i] - start[i];
            float square = 0.f, along = 0.f;
            for (std::size_t i = 0; i < 3; ++i) square += delta[i] * delta[i];
            for (std::size_t i = 0; i < 3; ++i) along += (p[i] - start[i]) * delta[i];
            // 82BFB6F8: an edge is tested only when its length > Math::VECFLOAT_SMALL (0x37800000); shorter ones are skipped.
            if (!(std::sqrt(square) > bits(0x37800000u)) && !::skate3::viewer::reference::rust_parity::respawn_degenerate_edges) continue;
            float fraction = 0.f;
            if (square > 0.f) {
                fraction = along / square;
                if (fraction < 0.f) fraction = 0.f;
                if (fraction > 1.f) fraction = 1.f;
            }
            float distance = 0.f;
            for (std::size_t i = 0; i < 3; ++i) {
                const float d = p[i] - start[i] - delta[i] * fraction;
                distance += d * d;
            }
            if (distance < 0.09f) return false;
        }
        return true;
    }
};

// TeleportPlayerNow 82DB8A28..8BB4: At flattened (y lane zeroed, 82DB8A38); with a flattened length <= .001
// (82DB8A80..8A90 -> 82DB8B9C) the identity axes stored at 82DB89B8..8A2C are kept (no Ri fallback); the
// original 0.1 m world-Y clearance is added either way.
inline Matrix horizontal_spawn(const Matrix& requested) {
    const float minimum = bits(0x3a83126fu);
    Matrix result = kIdentity;
    float x = requested[2][0], z = requested[2][2];
    float length = std::sqrt(x * x + z * z);
    if (length <= minimum && ::skate3::viewer::reference::rust_parity::spawn_ri_fallback) {
        x = -requested[0][2];
        z = requested[0][0];
        length = std::sqrt(x * x + z * z);
    }
    if (length > minimum) {
        result[2] = {x / length, 0.f, z / length, 0.f};
        result[0] = {result[2][2], 0.f, -result[2][0], 0.f};
        result[1] = {0.f, 1.f, 0.f, 0.f};
    }
    result[3] = requested[3];
    result[3][1] += 0.1f;
    return result;
}
// Processed2468 bit 20 flips Ri / At on SetTransform: invert first so the world facing survives.
inline Matrix match_board_stance(Matrix transform, std::uint32_t flags_2468) {
    if ((flags_2468 & 0x0010'0000u) != 0u) flip(transform);
    return transform;
}
} // namespace skate3::viewer::reference::respawn
