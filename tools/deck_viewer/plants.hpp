#pragma once
// TU3 plant states for the deck viewer, ported from the Rust reference (read
// only), same arithmetic policy as the other viewer ports (exact IEEE
// reciprocal / square root where the reference writes recip() / sqrt(), the
// recovered refinement steps kept, std::fma exactly where the reference uses
// mul_add, from_bits constants as hex words; nothing here is hardware-verified
// Xenon arithmetic):
//   math            skate-game physics/footplant/math.rs (82D6FD60 / 82D6F5F0 / 82D70070 order)
//   trig            skate-core trigonometry.rs sin (824531C8) / cos / acos / sin_cos
//   plant roots     skate-core physics/skeleton_air_frames.rs update_plant_roots (82BDEEB8 / 82BE0E80)
//   Boneless 602    skate-game physics/boneless.rs (vtable 82327434: Enter 82D4C900, Update 82D4C9B8,
//                   launch 82D4CB18 / 82D4CC18, empty Exit 82D4C9B4)
//   FootPlant 601   skate-game physics/footplant.rs + footplant/{update,pose,ground,settings}.rs
//                   (FootPlantManager ctor 82DB217C / Reset 82D6F440, prediction 82D6FD60, lock
//                   82D6F5F0, pose 82D6F910 / 82D70070, nearby edge 82D6FBB0, Start 82D704B0,
//                   ground update 82D70E40 / adjust 82D70CE0, Fill 82D71040, post-physics 82D4C6D8),
//                   skate-core air/known/footplant.rs (82D36728 gate) and the KnownAir runtime
//                   adapters (skate-game known_air/runtime.rs)
//   ledge filter    skate-core player/offboard/air_selector/ledge.rs filter_edges (82C1F310)
//   HandPlant 600   skate-game physics/handplant.rs + handplant/{contact,ik,rotation,settings,
//                   trajectory}.rs (HandPlantManager 82D61040, Ground query 82D38430 / consume
//                   82D37F38, PositionSelector 82D63D40 / window 82D64420 / clipping 82D651E0,
//                   Launch 82D613B0, outgoing trajectory 82D66318 / 82D66948, COM 82D625C0, curve
//                   82D62408, IK 82D633B0 / 82BD9728, frame 82D61B60, blend 82BD3150)
// Pure functions and owner state over plain values; the viewer glue (main.cpp
// "==== plants ====") moves the live board / skater / IK words in and out and
// applies the returned IK targets and collision disables. Differential test:
// plants_vs_rust.cpp (CTest plants_vs_rust) against research/private/plants-ref-stage.
#include "air_reckoning.hpp"
#include "air_trajectory.hpp"
#include "board_animation.hpp"
#include "grind_core.hpp"
#include "skeleton_root.hpp"
#include "skate3/anim/input/native_math.hpp"
#include "skate3/anim/stock_collections.hpp"
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>

namespace skate3::viewer::reference::plants {

using V = std::array<float, 4>;
using F = Frame; // native affine columns X, Y, Z, translation
using Trajectory = trajectory::Trajectory;
using QueryRequest = trajectory::QueryRequest;
using QueryResult = trajectory::QueryResult;
using Primitive = grind::Primitive;
template <std::size_t N>
using Graph = anim::input::PointGraph<N>;
// The trajectory world query (AirTrajectoryRuntime::query, 82E099A0).
using WorldQuery = std::function<QueryResult(const QueryRequest&)>;

inline float fb(std::uint32_t w) { return std::bit_cast<float>(w); }

// ============================================================ footplant/math.rs
namespace pm {
inline const float kStep = std::bit_cast<float>(0x3C888889u);
inline constexpr V kUp{0.f, 1.f, 0.f, 0.f};
inline float dot(const V& a, const V& b) { return (a[0] * b[0] + a[1] * b[1]) + a[2] * b[2]; }
inline V cross(const V& a, const V& b) {
    return {std::fma(a[1], b[2], -(a[2] * b[1])), std::fma(a[2], b[0], -(a[0] * b[2])), std::fma(a[0], b[1], -(a[1] * b[0])), 0.f};
}
inline V add(const V& a, const V& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2], a[3] + b[3]}; }
inline V sub(const V& a, const V& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3]}; }
inline V scale(const V& a, float s) { return {a[0] * s, a[1] * s, a[2] * s, a[3] * s}; }
inline V madd(const V& a, float s, const V& b) {
    return {std::fma(a[0], s, b[0]), std::fma(a[1], s, b[1]), std::fma(a[2], s, b[2]), std::fma(a[3], s, b[3])};
}
inline float reciprocal(float s) {
    float r = 1.f / s;
    for (int i = 0; i < 2; ++i) r = std::fma(std::fma(-s, r, 1.f), r, r);
    return r;
}
inline float rsqrt(float s) {
    float r = 1.f / std::sqrt(s);
    for (int i = 0; i < 2; ++i) r = std::fma(r * 0.5f, std::fma(-s, r * r, 1.f), r);
    return r;
}
inline float length(const V& a) {
    const float s = dot(a, a);
    const float l = s * rsqrt(s);
    return s == 0.f ? 0.f : l;
}
inline V normalize(const V& a) {
    const float s = dot(a, a);
    const float r = rsqrt(s);
    const float l = s == 0.f ? 0.f : s * r;
    return l > fb(0x358637BDu) ? scale(a, r) : V{};
}
inline V point(const F& m, const V& p) {
    V out{};
    for (std::size_t i = 0; i < 4; ++i) {
        const float x = std::fma(m[0][i], p[0], m[3][i]);
        const float y = std::fma(m[1][i], p[1], x);
        out[i] = std::fma(m[2][i], p[2], y);
    }
    return out;
}
inline V rotate(const F& m, const V& v) {
    V out{};
    for (std::size_t i = 0; i < 4; ++i) {
        const float x = m[0][i] * v[0];
        const float y = std::fma(m[1][i], v[1], x);
        out[i] = std::fma(m[2][i], v[2], y);
    }
    return out;
}
inline V clamp_length(const V& v, float maximum) {
    const float l = length(v);
    if (!(l >= fb(0x37800000u))) return v;
    const float capped = maximum - l >= 0.f ? l : maximum;
    return scale(scale(v, capped), reciprocal(l));
}
inline float clamp01(float v) {
    const float a = -v >= 0.f ? 0.f : v;
    return 1.f - a >= 0.f ? a : 1.f;
}
// Rust f32::clamp (NaN passes through).
inline float clamp_rs(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}
// Rust `as i32`: truncation, saturating, NaN -> 0.
inline std::int32_t as_i32(float v) {
    if (std::isnan(v)) return 0;
    if (v >= 2147483648.f) return std::numeric_limits<std::int32_t>::max();
    if (v <= -2147483648.f) return std::numeric_limits<std::int32_t>::min();
    return static_cast<std::int32_t>(v);
}
inline bool finite4(const V& v) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]) && std::isfinite(v[3]); }
} // namespace pm

// ============================================================ trigonometry.rs
namespace trig {
// TU3 vector sine 824531C8: sequential odd powers (unlike SinCos's tree).
inline float sin(float angle) {
    const float turns = std::nearbyint(angle * fb(0x3E22F983u));
    const float x = std::fma(-fb(0x40C90FDBu), turns, angle);
    const float x2 = x * x;
    float power = x * x2;
    float result = x;
    for (const std::uint32_t c : {0xBE2AAAABu, 0x3C088889u, 0xB9500D01u, 0x3638EF1Du, 0xB2D7322Bu, 0x2F309231u, 0xAB573F9Fu,
                                  0x274A963Cu, 0xA317A4DAu, 0x1EB8DC78u, 0x9A3B0DA1u}) {
        result = std::fma(fb(c), power, result);
        power *= x2;
    }
    return result;
}
inline float cos(float angle) {
    const float turns = std::nearbyint(angle * fb(0x3E22F983u));
    const float x = std::fma(-fb(0x40C90FDBu), turns, angle);
    const float x2 = x * x, x4 = x2 * x2, x6 = x4 * x2, x8 = x4 * x4, x10 = x6 * x4, x12 = x6 * x6, x14 = x8 * x6;
    const float x16 = x8 * x8, x18 = x10 * x8, x22 = x12 * x10, x20 = x10 * x10;
    float value = std::fma(-0.5f, x2, 1.f);
    const std::pair<float, std::uint32_t> terms[] = {{x4, 0x3D2AAAABu},  {x6, 0xBAB60B61u},  {x8, 0x37D00D01u},  {x10, 0xB493F27Eu},
                                                     {x12, 0x310F76C8u}, {x14, 0xAD49CBA5u}, {x16, 0x29573F9Fu}, {x18, 0xA53413C3u},
                                                     {x20, 0x20F2A15Du}, {x22, 0x9C8671CBu}};
    for (const auto& [power, coefficient] : terms) value = std::fma(fb(coefficient), power, value);
    return value;
}
inline float acos(float value) { return native_acos(value); }
inline std::pair<float, float> sin_cos(float angle) { return reference::sin_cos(angle); }
} // namespace trig

// ============================================================ skeleton_air_frames.rs
// update_plant_roots 82BDEEB8 / 82BE0E80: anchor an animation bone (or the COM) in
// world space. Plants keep heading_alignment and do not consume the board prediction.
inline void update_plant_roots(SkeletonRootFrames& roots, const F& reckoning, const V& world_anchor, const V& animation_anchor) {
    F world = compose_affine(reckoning, roots.heading_alignment);
    for (std::size_t i = 0; i < 4; ++i) {
        const float x = world[0][i] * animation_anchor[0];
        const float y = std::fma(world[1][i], animation_anchor[1], x);
        world[3][i] = world_anchor[i] - std::fma(world[2][i], animation_anchor[2], y);
    }
    roots.animation_to_world = orthonormalize(world);
    roots.world_to_animation = inverse_rigid(roots.animation_to_world);
}

// Requests the plant updates make of the skeleton IK and the skeleton collision
// (applied by the glue; recorded by the differential test).
struct LimbTarget {
    std::size_t limb{};
    bool external{};   // external_target_set (world_position) else local_target_set (animation_position)
    V position{};
    float blend{};
};
struct CollisionDisable {
    std::size_t part{};
    std::uint32_t frames{};
};
struct PlantEffects {
    std::vector<LimbTarget> targets;
    std::vector<CollisionDisable> disables;
};
// plant_skeleton.rs hold_foot: an external foot target and the foot's three
// collision volumes disabled for `frames` (0: none).
inline void hold_foot(PlantEffects& fx, bool right, const V& position, std::uint32_t frames) {
    fx.targets.push_back({right ? 1u : 0u, true, position, 1.f});
    if (frames != 0)
        for (const std::size_t part : right ? std::array<std::size_t, 3>{19, 20, 21} : std::array<std::size_t, 3>{15, 16, 17})
            fx.disables.push_back({part, frames});
}

// ============================================================ boneless.rs
struct BonelessSettings {
    std::array<Graph<8>, 4> curves{};
    float host_forward_floor = 1.92f; // ==== Realistic Mod ==== the launch's least forward speed (82D4CC18's 1.92: Krinsher's "Footplant/No Comply Speed")
    static BonelessSettings load(const anim::StockCollections& d) {
        BonelessSettings s;
        const char* names[4] = {"Hash_6D781EFAF01E707D", "Hash_C9112CCD0BCB1850", "Hash_88D0CDEFA38A36D6", "Hash_9228B7F18C223F9C"};
        for (std::size_t g = 0; g < 4; ++g) {
            const auto w = d.words<20>("Hash_CCB95A83C78B4FF9", "default", names[g]);
            for (std::size_t i = 0; i < 8; ++i) {
                s.curves[g].x[i] = fb(w[4 + i]);
                s.curves[g].y[i] = fb(w[12 + i]);
            }
        }
        return s;
    }
};
struct Boneless {
    std::size_t toe{15}; // 52
    V anchor{};          // 64
    bool right{};        // 80
    // Enter 82D4C900 (the hook dynamics are the glue's): the toe of Processed2468
    // bit 26 and the last completed physical toe position.
    void enter(std::uint32_t flags_2468, const V& physical_toe_19, const V& physical_toe_15) {
        right = (flags_2468 & (1u << 26)) != 0u;
        toe = right ? 19u : 15u;
        anchor = right ? physical_toe_19 : physical_toe_15;
    }
};
struct BonelessLaunch {
    V velocity{}, position{};
};
// 82D4CB18 / 82D4CC18: up = Processed544, current = Processed608, prepared =
// Processed704, forward = Processed224, com = Processed592.
inline BonelessLaunch boneless_launch(const BonelessSettings& s, const V& anchor, const V& up, const V& current, const V& prepared,
                                      const V& forward, const V& com) {
    using namespace pm;
    const V horizontal = sub(prepared, scale(up, dot(prepared, up)));
    const float speed = length(horizontal);
    const auto& g = s.curves;
    const float vertical = g[0].evaluate(up[1]) * g[1].evaluate(speed);
    const float scaled_speed = g[2].evaluate(speed) * speed;
    const V a = madd(up, vertical - dot(current, up), current);
    const V b = madd(normalize(horizontal), scaled_speed, scale(up, vertical));
    const float blend = g[3].evaluate(up[1]);
    V velocity = madd(b, blend, scale(a, 1.f - blend));
    if (std::fabs(length(velocity) - length(current)) > 10.f) velocity = current;
    const float component = std::fmax(dot(velocity, forward), 0.f);
    if (component < s.host_forward_floor) velocity = madd(forward, s.host_forward_floor - component, velocity); // (1.92: TU3)
    const V position = madd(up, dot(sub(anchor, com), up) + 0.25f, com);
    return {velocity, position};
}

// ============================================================ footplant/settings.rs
struct FootplantSettings {
    V deck_bounds{};
    float max_leg_angle_error{}, leg_length_on_landing{}, foot_volume_y_offset{}, deck_bounds_y_offset{};
    Graph<8> radial_speed_scale{};
    float max_horizontal_speed{}, max_descending_speed{}, release_outward_speed{}, end_handle{}, end_angle{}, end_leg_length{},
        start_handle{}, min_duration{}, max_duration{};
    static FootplantSettings load(const anim::StockCollections& d) {
        const char* c = "physics_footplantmanager";
        FootplantSettings s;
        const auto bb = d.words<4>(c, "default", "DeckBB");
        for (std::size_t i = 0; i < 4; ++i) s.deck_bounds[i] = fb(bb[i]);
        s.max_leg_angle_error = d.real(c, "default", "MaxLegAngleError");
        s.leg_length_on_landing = d.real(c, "default", "LegLengthOnLanding");
        s.foot_volume_y_offset = d.real(c, "default", "FootVolumeYOffset");
        s.deck_bounds_y_offset = d.real(c, "default", "DeckBBYOffset");
        const auto g = d.words<20>(c, "default", "Hash_8A8887218466ED15");
        for (std::size_t i = 0; i < 8; ++i) {
            s.radial_speed_scale.x[i] = fb(g[4 + i]);
            s.radial_speed_scale.y[i] = fb(g[12 + i]);
        }
        s.max_horizontal_speed = d.real(c, "default", "Hash_149A5D0D4768D2B1");
        s.max_descending_speed = d.real(c, "default", "Hash_52436D9F4FE56BCB");
        s.release_outward_speed = d.real(c, "default", "Hash_C5F92168DFAFD0B8");
        s.end_handle = d.real(c, "default", "Hash_628C228DCC7B6ED5");
        s.end_angle = d.real(c, "default", "Hash_4F45DA86685CF029");
        s.end_leg_length = d.real(c, "default", "Hash_0DE0027B9913C5D5");
        s.start_handle = d.real(c, "default", "Hash_5C4341EF35F4B2B0");
        s.min_duration = d.real(c, "default", "Hash_D6224B710A36D643");
        s.max_duration = d.real(c, "default", "Hash_68C05A7FCC6BB718");
        return s;
    }
};

// ============================================================ air_selector/ledge.rs filter_edges 82C1F310
// Removes a parallel edge only with the native separation, overlap, reference-distance
// and oriented-height tests; provider order kept, at most 40. (Wipeout-state math:
// unfused dot3, the four-lane cross, inverse_length_squared normalize.)
struct Edge {
    V start{}, end{}; // Vector3 lanes, fourth lane 0
};
inline std::vector<Edge> filter_edges(const std::vector<Edge>& edges, const V& reference) {
    const auto dot = [](const V& a, const V& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const auto add = [](const V& a, const V& b) { return V{a[0] + b[0], a[1] + b[1], a[2] + b[2], a[3] + b[3]}; };
    const auto sub = [](const V& a, const V& b) { return V{a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3]}; };
    const auto scale = [](const V& a, float s) { return V{a[0] * s, a[1] * s, a[2] * s, a[3] * s}; };
    const auto cross = [](const V& a, const V& b) {
        return V{std::fma(-a[2], b[1], a[1] * b[2]), std::fma(-a[0], b[2], a[2] * b[0]), std::fma(-a[1], b[0], a[0] * b[1]),
                 std::fma(-a[3], b[3], a[3] * b[3])};
    };
    const auto normalize = [&](const V& a) { return scale(a, inverse_length_squared(dot(a, a), 2)); };
    const auto length = [&](const V& a) {
        const float square = dot(a, a);
        return square == 0.f ? 0.f : square * inverse_length_squared(square, 2);
    };
    const auto normalize_or = [&](const V& a, const V& fallback) { return length(a) > fb(0x358637BDu) ? normalize(a) : fallback; };
    const V up{0.f, 1.f, 0.f, 0.f};
    std::vector<V> directions;
    directions.reserve(edges.size());
    for (const auto& e : edges) directions.push_back(normalize(sub(e.end, e.start)));
    std::vector<Edge> out;
    for (std::size_t i = 0; i < edges.size() && out.size() < 40; ++i) {
        const V start = edges[i].start;
        const V midpoint = scale(add(start, edges[i].end), 0.5f);
        bool removed = false;
        for (std::size_t j = 0; j < edges.size(); ++j) {
            if (i == j) continue;
            const V parallel = cross(directions[i], directions[j]);
            if (!(dot(parallel, parallel) < 0.0001f)) continue;
            const V delta = sub(edges[j].start, start);
            const V off = sub(delta, scale(directions[j], dot(directions[j], delta)));
            const float distance = dot(off, off);
            if (!(distance > 0.0001f && distance < 0.010000001f)) continue;
            const V from_mid = sub(edges[j].start, midpoint);
            if (!(dot(from_mid, sub(edges[j].end, midpoint)) < 0.f)) continue;
            const V other_point = add(midpoint, sub(from_mid, scale(directions[j], dot(directions[j], from_mid))));
            const V a = sub(midpoint, reference);
            const V b = sub(other_point, reference);
            const V normal = normalize_or(cross(directions[i], cross(up, directions[i])), V{});
            const float height = dot(delta, normal);
            if ((height > -0.02f && dot(a, a) > dot(b, b)) || height > 0.02f) {
                removed = true;
                break;
            }
        }
        if (!removed) out.push_back(edges[i]);
    }
    return out;
}

// ============================================================ footplant.rs / update.rs / pose.rs / ground.rs
// KnownAirFootplantInput: the selector trajectory 2704 (shifted to the follow index),
// collision time - time in state, collision position 112, landing normal 64.
struct FootplantInput {
    Trajectory trajectory{};
    float remaining_collision_time{};
    V collision_position{}, landing_normal{};
};
// FootplantFrame: the Processed / toolkit / skeleton values the three updates read.
struct FootplantFrame {
    std::uint32_t flags_2480{};
    V up_544{};                 // Processed544
    F inverse_effective = kIdentity; // BoardToolkit inverse effective deck
    V deck_position{};          // BoardToolkit deck[3]
    V board_com{};              // board_frames centre_of_mass (physical COM, Skeleton16144)
    F animation_to_world = kIdentity, world_to_animation = kIdentity; // skeleton roots
    V animation_com{};          // animation record COM (animation space)
    std::array<V, 2> animation_toes{}; // animation record parts 15 / 19 translations
    std::array<V, 2> physical_toes{};  // physical record parts 15 / 19 translations
    V gravity{};                // simulation gravity acceleration
    const std::vector<Primitive>* edges{}; // the static grind provider primitives
};

struct Footplant {
    FootplantSettings settings{};
    bool enabled{};                 // 240
    QueryResult result = QueryResult::miss();
    std::optional<std::size_t> selected_toe; // 616 (-1)
    bool candidate{}, hit{}, perform{}, flag_627{}, launch_valid{}, lock_valid{}, contact_active{}, requested{};
    float contact_time{-1.f}, scalar_596{-1.f}, scalar_600{}, target_blend{}, active_elapsed{}, scalar_612{};
    std::uint32_t surface{};        // 620 survives Reset
    V contact{}, adjusted_contact{}, current_up{}, selected_world{}, selected_record{}, leg_direction{};
    std::array<V, 2> vectors_352_368{};
    std::array<V, 4> curve{};
    V physical_com{}, animation_com{}, launch_direction{}, locked_target{};
    Trajectory request{{}, {}, {}, -1.f};
    Trajectory completed_trajectory{{}, {}, {}, -1.f};

    explicit Footplant(const FootplantSettings& s = {}) : settings(s) { reset(); }

    // 82D6F440: keeps the query result, current up, selected positions and the surface.
    void reset() {
        contact_time = -1.f;
        scalar_596 = -1.f;
        selected_toe.reset();
        scalar_600 = 0.f;
        target_blend = 0.f;
        active_elapsed = 0.f;
        scalar_612 = 0.f;
        candidate = hit = perform = flag_627 = launch_valid = lock_valid = contact_active = requested = false;
        request = Trajectory{{}, {}, {}, -1.f};
        contact = adjusted_contact = {};
        vectors_352_368 = {};
        animation_com = locked_target = launch_direction = physical_com = {};
    }
    void full_reset() {
        enabled = false;
        reset();
    }

    void update_candidate(const FootplantInput& input, const FootplantFrame& f) {
        using namespace pm;
        candidate = false;
        const V offset{0.f, settings.deck_bounds_y_offset, 0.f, 0.f};
        const V upper = add(settings.deck_bounds, offset);
        const V lower = sub(offset, settings.deck_bounds);
        const std::array<V, 2> toes = f.physical_toes;
        const std::array<V, 2> board{point(f.inverse_effective, toes[0]), point(f.inverse_effective, toes[1])};
        const auto outside = [&](const V& p) {
            for (std::size_t i = 0; i < 3; ++i)
                if (lower[i] > p[i] || p[i] > upper[i]) return true;
            return false;
        };
        physical_com = madd(input.trajectory.velocity, kStep, f.board_com);
        animation_com = madd(input.trajectory.velocity, kStep, point(f.animation_to_world, f.animation_com));
        std::size_t side = 0;
        if (outside(board[0])) side = 0;
        else if (outside(board[1])) side = 1;
        else return;
        const std::size_t toe = side == 0 ? 15u : 19u;
        selected_toe = toe;
        candidate = true;
        selected_world = point(f.animation_to_world, f.animation_toes[side]);
        selected_record = toes[side];
        leg_direction = normalize(sub(selected_record, physical_com));
    }
    void update_launch(const FootplantInput& input) {
        using namespace pm;
        if (!hit) contact_time = input.remaining_collision_time;
        const V future = madd(input.trajectory.acceleration, contact_time, input.trajectory.velocity);
        const V candidate_direction = sub(normalize(future), input.landing_normal);
        const V from = scale(current_up, -1.f);
        const float angle = fb(0x420C0000u) * fb(0x3C8EFA35u);
        const V direction = normalize(limit_angle(candidate_direction, from, angle));
        // 82D6F7A8's second pure limiter result is discarded.
        (void)limit_angle(sub(adjusted_contact, physical_com), from, angle);
        launch_direction = normalize(direction);
        launch_valid = true;
        request = Trajectory{madd(launch_direction, settings.leg_length_on_landing, physical_com), input.trajectory.velocity,
                             V{0.f, fb(0xC11CCCCDu), 0.f, 0.f}, -1.f};
    }
    void consume_and_submit(const FootplantInput& input, const FootplantFrame& f, PlantEffects& fx, const WorldQuery& query) {
        using namespace pm;
        hit = false;
        if (enabled && result.contact_time >= 0.f) {
            contact_time = clamp01(result.contact_time);
            contact = result.contact_position;
            surface = result.surface;
            hit = true;
            nearby_edge(f);
            adjusted_contact = madd(input.landing_normal, settings.foot_volume_y_offset, contact);
            if (!contact_active) {
                if (candidate && contact_time > fb(0x3DE147AEu) && contact_time < 0.3f) {
                    contact_active = true;
                    active_elapsed = 0.f;
                } else {
                    clear_contact();
                }
            } else if (active_elapsed + contact_time < 0.f) {
                contact_active = false;
                clear_contact();
                active_elapsed = 0.f;
            }
            if (contact_active) {
                requested = requested || (f.flags_2480 & (1u << 23)) != 0u;
                active_elapsed += kStep;
                update_pose(input, f, fx);
            }
        }
        current_up = f.up_544;
        const Trajectory submitted{request.position, request.velocity, f.gravity, 1.f};
        result = query(QueryRequest{submitted, fb(0x3D23D70Au), 1.f, 1.f});
        completed_trajectory = submitted;
        enabled = true;
    }
    void clear_contact() {
        surface = 0;
        hit = false;
        contact_time = 0.f; // 82D6FA80 / 82D6FAC4, distinct from Reset's -1
        contact = {};
    }
    // 82D6FBB0: the real edge geometry within the native two-metre box.
    void nearby_edge(const FootplantFrame& f) {
        using namespace pm;
        std::vector<Edge> edges;
        if (f.edges)
            for (const auto& e : *f.edges) {
                bool inside = true;
                for (std::size_t i = 0; i < 3 && inside; ++i)
                    inside = std::fmin(e.start[i], e.end[i]) <= contact[i] + 2.f && std::fmax(e.start[i], e.end[i]) >= contact[i] - 2.f;
                if (inside) edges.push_back({{e.start[0], e.start[1], e.start[2], 0.f}, {e.end[0], e.end[1], e.end[2], 0.f}});
            }
        // The caller passes the manager's own contact (82D6F9AC: pos = this+288) and every edge re-reads pos.y
        // (82D6FCEC lvx128 / vspltw 1) after an earlier edge stored its point there (82D6FD2C): the 3 cm height test
        // runs against the latest accepted contact, not the one at entry. The box above uses the entry value (82D6FBD0).
        const float entry_height = contact[1];
        float best = 0.25f; // 820C6D98
        for (const auto& edge : filter_edges(edges, f.deck_position)) {
            const V start = edge.start;
            const V delta = sub(edge.end, start);
            const V raw_normal = cross(cross(delta, kUp), delta);
            const V normal = length(raw_normal) > fb(0x358637BDu) ? normalize(raw_normal) : kUp;
            const auto time = grind::descending_plane_time(completed_trajectory, start, normal);
            if (!time) continue;
            const V arc = completed_trajectory.position_at(*time);
            const float edge_length = length(delta);
            const V direction = edge_length > fb(0x37800000u) ? scale(delta, reciprocal(edge_length)) : delta;
            const V on_edge = madd(direction, std::fmax(std::fmin(dot(direction, sub(arc, start)), edge_length), 0.f), start);
            const float distance = length(sub(arc, on_edge));
            // Globals3644 at 822F943C permits at most 3 cm below the triangle hit.
            if (distance < best && on_edge[1] - (::skate3::viewer::reference::rust_parity::footplant_entry_height ? entry_height : contact[1]) > fb(0xBCF5C28Fu)) {
                contact_time = *time;
                current_up = normal;
                contact = on_edge;
                surface = 0;
                hit = true;
                best = distance;
            }
        }
    }
    // 82D70070: the local foot target and the temporary collision disables.
    void update_pose(const FootplantInput& input, const FootplantFrame& f, PlantEffects& fx) {
        using namespace pm;
        const float angle = trig::acos(dot(launch_direction, leg_direction));
        const float turns = angle * fb(0x3E22F983u);
        const float fraction = turns - std::floor(turns);
        const float wrapped = (fraction - (fraction > 0.5f ? 1.f : 0.f)) * fb(0x40C90FDBu);
        if (requested && candidate && contact_time < 0.3f) {
            const float contact_length = length(sub(adjusted_contact, animation_com));
            const float leg_length = length(sub(selected_world, animation_com));
            const float distance = leg_length < contact_length ? leg_length : contact_length;
            const F& inverse = f.world_to_animation;
            const V com = point(inverse, animation_com);
            const V velocity = rotate(inverse, scale(input.trajectory.velocity, -kStep));
            const V direction = rotate(inverse, launch_direction);
            V target = madd(direction, distance, add(com, velocity));
            if (lock_valid) target = add(locked_target, clamp_length(sub(target, locked_target), 0.15f));
            locked_target = target;
            lock_valid = true;
            const std::size_t side = selected_toe == std::optional<std::size_t>{15u} ? 0u : 1u;
            fx.targets.push_back({side, false, target, target_blend});
            target_blend = clamp01(target_blend + 0.12f);
            if (contact_time < 0.2f)
                for (const std::size_t part : side == 0 ? std::array<std::size_t, 3>{15, 16, 17} : std::array<std::size_t, 3>{19, 20, 21})
                    fx.disables.push_back({part, 2u});
        }
        if (requested) {
            perform = hit && !(contact_time > 0.017f) && settings.max_leg_angle_error * fb(0x3C8EFA35u) > wrapped;
        } else {
            target_blend = 0.f;
            perform = false;
        }
    }

    // ---- ground.rs: FootPlant 601 (vtable 82327400) ----
    // Start 82D704B0: returns the collision disable frames of the planted foot.
    std::uint32_t start(const V& com, const V& velocity) {
        using namespace pm;
        perform = false;
        scalar_600 = 0.f;
        flag_627 = true;
        const V plant = adjusted_contact;
        vectors_352_368[1] = plant;
        const V offset = sub(com, plant);
        const V radial = normalize(offset);
        const float multiplier = settings.radial_speed_scale.evaluate(length(scale(radial, dot(velocity, radial))));
        const V rotation = cross(offset, velocity);
        const float angular_speed = length(rotation);
        if (!(angular_speed > fb(0x37800000u))) return 0;
        const V axis = scale(rotation, reciprocal(angular_speed));
        const float angular_rate = angular_speed * multiplier;
        const V normal = scale(axis, -1.f);
        const V up = kUp;
        const V projected_up = normalize(sub(up, scale(normal, dot(up, normal))));
        float angle = length(projected_up) == 0.f ? 0.f : trig::acos(clamp_rs(dot(radial, projected_up), -1.f, 1.f));
        if (dot(cross(radial, projected_up), normal) < 0.f) angle = -angle;
        const float min_end = angle + angular_rate * settings.min_duration;
        const float max_end = angle + angular_rate * settings.max_duration;
        const float end_angle = std::fmin(std::fmax(min_end, settings.end_angle * fb(0x3C8EFA35u)), max_end);
        const float delta = end_angle - angle;
        scalar_596 = delta / angular_rate;
        const auto [sin, cos] = trig::sin_cos(delta * 0.5f);
        const V q = scale(axis, sin);
        const V end_radial = madd(cross(q, madd(radial, cos, cross(q, radial))), 2.f, radial);
        const V end = madd(end_radial, settings.end_leg_length, plant);
        const V middle = normalize(add(end_radial, radial));
        const V release = madd(sub(velocity, scale(middle, dot(velocity, middle))), multiplier, scale(middle, settings.release_outward_speed));
        scalar_612 = length(release);
        vectors_352_368[0] = scale(release, reciprocal(scalar_612));
        curve = {com, madd(scale(velocity, multiplier), scalar_596 * settings.start_handle, com),
                 sub(end, scale(release, scalar_596 * settings.end_handle)), end};
        return static_cast<std::uint32_t>(4u - static_cast<std::uint32_t>(as_i32(scalar_596 * fb(0xC26FFFFFu))));
    }
    // 82D70CE0: the authored BodyAdjustX / Z move the release point; 82C1E170
    // removes only the positive up projection.
    void adjust(float t, const std::array<float, 2>& input) {
        using namespace pm;
        const float amount = std::fma(1.f - t, 0.02f, t * 0.01f);
        V movement{input[0] * amount, 0.f, input[1] * amount, 0.f};
        const float projection = dot(movement, normalize(current_up));
        if (projection > 0.f) movement = sub(movement, scale(current_up, projection));
        const V previous = curve[3];
        curve[3] = add(previous, movement);
        const V direction = normalize(sub(curve[3], curve[2]));
        curve[2] = sub(curve[3], scale(direction, length(sub(curve[2], previous))));
        vectors_352_368[0] = direction;
    }
    struct GroundStep {
        V position{};         // plant COM target (the bezier)
        bool launched{};
        V anchor{}, velocity{};
        bool right{};
    };
    // Update 82D70E40 (the skeleton / launch calls are the glue's).
    GroundStep ground_step(const std::array<float, 2>& body_adjust) {
        using namespace pm;
        scalar_600 += kStep;
        const float t = scalar_600 / scalar_596;
        adjust(t, body_adjust);
        const float u = 1.f - t;
        GroundStep s;
        s.position = madd(curve[3], t * t * t,
                          madd(curve[2], 3.f * t * t * u, madd(curve[0], u * u * u, scale(curve[1], 3.f * t * u * u))));
        s.launched = scalar_600 > scalar_596;
        if (s.launched) flag_627 = false;
        s.anchor = vectors_352_368[1];
        s.velocity = scale(vectors_352_368[0], scalar_612);
        s.right = selected_toe != std::optional<std::size_t>{15u};
        return s;
    }
    // Fill 82D71040 (common ProcessOutput, before the selected state's Fill).
    struct Publication {
        float contact_time_208{}, duration_212{}, surface_height_216{};
        std::uint32_t surface_224{};
        bool flag_447{}, flag_448{}, left_449{}, right_450{};
        bool state_83{}; // ==== bails ==== State+83 = 626 || 627, outside the hit block (82D710F8..7112C)
    };
    Publication publish() const {
        Publication p; // the ProcessOutput reset values (82DE53F0)
        p.state_83 = perform || flag_627;
        if (hit) {
            p.contact_time_208 = contact_time;
            p.duration_212 = scalar_596;
            p.flag_447 = perform;
            p.flag_448 = perform || flag_627;
            p.surface_224 = surface;
            p.left_449 = flag_627 && selected_toe == std::optional<std::size_t>{15u};
            p.right_450 = flag_627 && selected_toe == std::optional<std::size_t>{19u};
            p.surface_height_216 = contact[1];
        }
        return p;
    }
};
// 82D4C6D8 after 82D8FDC0: up = Processed544, velocity = Processed608. Returns the
// wipeout requests (reason, value) in order.
inline std::vector<std::pair<std::size_t, float>> footplant_post_physics(const FootplantSettings& s, const V& up, const V& velocity) {
    using namespace pm;
    std::vector<std::pair<std::size_t, float>> requests;
    const V down = scale(up, -1.f);
    const float descending = dot(velocity, down);
    const float horizontal = length(sub(velocity, scale(down, descending)));
    if (descending > s.max_descending_speed) requests.push_back({6u, descending});
    if (horizontal > s.max_horizontal_speed) requests.push_back({23u, 0.f});
    return requests;
}
// skate-game known_air/runtime.rs shift_footplant_trajectory_to_index.
inline void shift_footplant_trajectory(Trajectory& t, std::int32_t index) {
    const Trajectory source = t;
    const float time = static_cast<float>(index) * pm::kStep;
    t.position = source.position_at(time);
    t.velocity = source.velocity_at(time);
}
// skate-core air/known/footplant.rs 82D36728: the gate and the three update calls.
// Returns false when it reset the footplants instead.
inline bool known_air_footplant(Footplant& fp, std::uint32_t flags_2476, float time_in_state_180, float collision_time_196,
                                const V& collision_position_112, const V& landing_normal_64, std::int32_t trajectory_index_216,
                                const Trajectory& selector_trajectory_2704, const FootplantFrame& frame, PlantEffects& fx,
                                const WorldQuery& query) {
    if ((frame.flags_2480 & 0x0400'0000u) == 0u || (flags_2476 & 0x0400'0000u) != 0u || time_in_state_180 <= fb(0x3DCCCCCDu)) {
        fp.reset();
        return false;
    }
    FootplantInput input{selector_trajectory_2704, collision_time_196 - time_in_state_180, collision_position_112, landing_normal_64};
    shift_footplant_trajectory(input.trajectory, trajectory_index_216);
    fp.update_candidate(input, frame);
    fp.update_launch(input);
    fp.consume_and_submit(input, frame, fx, query);
    return true;
}

// ============================================================ handplant/settings.rs
struct HandplantSettings {
    std::array<Graph<4>, 7> window{};
    float depth{}, window_drop{};
    Graph<8> time_warp{}, out_heading{}, into_rotation{}, out_rotation{};
    Graph<4> hand_radius{};
    float curve_half_time{}, entry_blend{}, hand_out{}, hand_into{}, hand_release{}, minimum_speed{}, minimum_slope{},
        rotation_time{}, committed_time{}, minimum_out_speed{}, hand_approach{};
    std::int32_t direction_frames{};
    float apex_radius{}, apex_angle{};
    std::array<float, 3> animation{};
    float truck_distance{};
    static HandplantSettings load(const anim::StockCollections& d) {
        const char* root = "Hash_55B5940075F78842";
        const char* m = "physics_handplantmanager";
        const auto graph4 = [&](const char* c, const char* name) {
            const auto w = d.words<12>(c, "default", name);
            Graph<4> g;
            for (std::size_t i = 0; i < 4; ++i) {
                g.x[i] = fb(w[4 + i]);
                g.y[i] = fb(w[8 + i]);
            }
            return g;
        };
        const auto graph8 = [&](const char* name) {
            const auto w = d.words<20>(m, "default", name);
            Graph<8> g;
            for (std::size_t i = 0; i < 8; ++i) {
                g.x[i] = fb(w[4 + i]);
                g.y[i] = fb(w[12 + i]);
            }
            return g;
        };
        const auto f = [&](const char* name) { return d.real(m, "default", name); };
        HandplantSettings s;
        s.truck_distance = d.real("physics_grinds", "default", "DeckCenterToTruck");
        const char* windows[7] = {"Hash_FF0DE8A42210E8C0", "Hash_B90C78786ED04A7D", "Hash_DC7947C6DD03CDAA", "Hash_0ACB7AAE2662FBB2",
                                  "Hash_CF7F668AB995380D", "Hash_8348DA199CC87B7A", "Hash_F27F622CAE33BD50"};
        for (std::size_t i = 0; i < 7; ++i) s.window[i] = graph4(root, windows[i]);
        s.depth = d.real(root, "default", "Hash_3D9138A04C6D43F6");
        s.window_drop = d.real(root, "default", "Hash_A046D0516C0BD62B");
        s.time_warp = graph8("Hash_F551DF3289124FB0");
        s.out_heading = graph8("Hash_8FC9A4F9002CF9E0");
        s.into_rotation = graph8("Hash_F61B0FB73C39311B");
        s.out_rotation = graph8("Hash_D4EF764AF4D5F1CA");
        s.hand_radius = graph4(m, "Hash_5494E3F9BE572D6B");
        s.curve_half_time = f("Hash_2460D6544C3B64B7");
        s.entry_blend = f("Hash_CCD7A82CE1BBFFF2");
        s.hand_out = f("Hash_E0895C189D77CE16");
        s.hand_into = f("Hash_01EB855A0ACBD84C");
        s.hand_release = f("Hash_9C02B9E6998D1321");
        s.minimum_speed = f("Hash_63303CA6C611DC79");
        s.minimum_slope = f("Hash_D1622917F6DD215F");
        s.rotation_time = f("Hash_D595A32C5F02178F");
        s.committed_time = f("Hash_B5EC5A0941B407A4");
        s.minimum_out_speed = f("Hash_49C91803479B9BED");
        s.hand_approach = f("Hash_7C8B87F7435221C4");
        s.direction_frames = static_cast<std::int32_t>(d.words<1>(m, "default", "Hash_DDE5BFBCB6A1AFD5")[0]);
        s.apex_radius = f("Hash_A046D0516C0BD62B");
        s.apex_angle = f("Hash_90CDD541098AB4B5");
        s.animation = {d.real("anim_handplant", "default", "Hash_B9012B86EB5258FE"), d.real("anim_handplant", "default", "Hash_512342FB1D4A7D57"),
                       d.real("anim_handplant", "default", "Hash_673F3B1BD056C39E")};
        return s;
    }
};

namespace hp {
inline const V kGravity{0.f, std::bit_cast<float>(0xC11CCCCDu), 0.f, 0.f};
inline const Trajectory kEmpty{{}, {}, {}, -1.f};
inline float apex_time(const Trajectory& t) {
    if (t.velocity[1] < 0.f || t.acceleration[1] >= 0.f) return 0.f;
    return t.velocity[1] * pm::reciprocal(-t.acceleration[1]);
}
// 82D61458 / 64: standalone Cos / Sin; sine sideways, cosine up.
inline V apex_position(const V& coping, const V& side, float radius, float angle) {
    using namespace pm;
    const float s = trig::sin(angle);
    const float c = trig::cos(angle);
    return madd(side, radius * s, madd(kUp, radius * c, coping));
}
inline Trajectory arc_between(const V& start, const V& end, float time) {
    using namespace pm;
    const V velocity = scale(sub(sub(end, start), scale(kGravity, 0.5f * time * time)), reciprocal(time));
    return {start, velocity, kGravity, time};
}
inline Trajectory to_apex(const V& start, const V& end) {
    const float t = std::sqrt((-2.f * kGravity[1]) * (end[1] - start[1])) * pm::reciprocal(-kGravity[1]);
    return arc_between(start, end, t);
}
inline Trajectory from_apex(const V& start, const V& end) {
    const float t = std::sqrt((-2.f * kGravity[1]) * (start[1] - end[1])) * pm::reciprocal(-kGravity[1]);
    return arc_between(start, end, t);
}
inline V bezier(const std::array<V, 4>& p, float t) {
    using namespace pm;
    const float s = 1.f - t;
    return madd(p[3], t * t * t, madd(p[2], 3.f * t * t * s, madd(p[0], s * s * s, scale(p[1], 3.f * t * s * s))));
}
// rotation.rs: CreateMtxFromHeadingAndUp 82D61B60.
inline F frame(V heading, const V& up) {
    using namespace pm;
    if (std::fabs(dot(heading, up)) > fb(0x3F7FFF58u)) {
        heading = {1.f, 0.f, 0.f, 0.f};
        if (std::fabs(dot(heading, up)) > fb(0x3F7FFF58u)) heading = {0.f, 0.f, 1.f, 0.f};
    }
    const V right = normalize(cross(up, heading));
    const V forward = normalize(cross(right, up));
    return {right, normalize(cross(forward, right)), forward, V{}};
}
// rotation.rs: the axis-angle frame blend 82BD3150.
inline F blend(const F& a, const F& b, float weight) {
    using namespace pm;
    if (weight >= 1.f) return b;
    if (weight <= 0.f) return a;
    const F relative = compose_affine(b, inverse_rigid(a));
    const V q = quaternion_from_basis(relative);
    const float sign = q[3] < 0.f ? -1.f : 1.f;
    const float angle = 2.f * trig::acos(clamp_rs(q[3] * sign, -1.f, 1.f));
    F result = a;
    if (angle < fb(0x3D0EFA35u)) {
        for (std::size_t i = 0; i < 3; ++i) result[i] = normalize(madd(sub(b[i], a[i]), weight, a[i]));
    } else {
        const V axis = normalize(V{q[0] * sign, q[1] * sign, q[2] * sign, 0.f});
        const auto [s, c] = trig::sin_cos(angle * weight);
        for (std::size_t i = 0; i < 3; ++i) result[i] = madd(axis, dot(axis, a[i]) * (1.f - c), madd(cross(axis, a[i]), s, scale(a[i], c)));
    }
    result[3] = madd(sub(b[3], a[3]), weight, a[3]);
    return result;
}
} // namespace hp

// contact.rs Candidate.
struct HandplantCandidate {
    V point{};
    Primitive edge{};
    std::int32_t side{};
};
namespace hp {
// 82D658A0 excludes coplanar segments and avoids dividing near-parallel Z.
inline bool clip_depth(std::array<V, 2>& segment, float value, bool above) {
    using namespace pm;
    const float sign = above ? 1.f : -1.f;
    const float a = (segment[0][2] - value) * sign;
    const float b = (segment[1][2] - value) * sign;
    if (a <= 0.f && b <= 0.f) return false;
    const float delta = segment[1][2] - segment[0][2];
    if (std::fabs(delta) >= fb(0x37800000u)) {
        const float t = (value - segment[0][2]) * reciprocal(delta);
        if (t > 0.f && t < 1.f) {
            const V p = madd(sub(segment[1], segment[0]), t, segment[0]);
            segment[b <= 0.f ? 1u : 0u] = p;
        }
    }
    return true;
}
inline bool clip(std::array<V, 2>& segment, float a, float b) {
    using namespace pm;
    if (a < 0.f && b < 0.f) return false;
    if ((a < 0.f) != (b < 0.f)) {
        const V p = madd(sub(segment[1], segment[0]), a * reciprocal(a - b), segment[0]);
        segment[a >= 0.f ? 1u : 0u] = p;
    }
    return true;
}
// PositionSelector 82D63D40, velocity window 82D64420, edge clipping 82D651E0.
inline std::optional<HandplantCandidate> select(const HandplantSettings& settings, const V& com, const V& velocity_in, const V& normal,
                                                std::int32_t hint, const std::vector<Primitive>& edges) {
    using namespace pm;
    // 82D61D88: ascending, above minimum speed, slope over 45 deg and |Ny| <= .95.
    if (!(length(velocity_in) > settings.minimum_speed && velocity_in[1] > 0.f && std::fabs(normal[1]) <= 0.95f &&
          trig::acos(clamp_rs(normal[1], -1.f, 1.f)) * fb(0x42652EE1u) > settings.minimum_slope))
        return std::nullopt;
    F fr = kIdentity;
    if (std::fabs(normal[1]) <= 0.99f) {
        fr[0] = normalize(cross(kUp, normal));
        fr[1] = kUp;
        fr[2] = cross(fr[0], kUp);
    }
    fr[3] = com;
    const F inverse = inverse_rigid(fr);
    V velocity = rotate(inverse, velocity_in);
    velocity = {velocity[0], std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1]), 0.f, 0.f};
    if (hint != 0 && hint != (velocity[0] > 0.f ? 1 : 2)) velocity[0] = (hint == 1 ? 1.f : -1.f) * fb(0x37800000u);
    std::array<float, 7> g{};
    for (std::size_t i = 0; i < 7; ++i) g[i] = settings.window[i].evaluate(velocity[1]);
    const float lo_x = std::fmax(g[1], std::fabs(velocity[0]) - g[5]);
    const float hi_x = std::fmin(g[6], std::fabs(velocity[0]) + g[4]);
    if (hi_x <= lo_x) return std::nullopt;
    const float lo_y = std::fmax(g[0], velocity[1] - g[3]);
    const float hi_y = velocity[1] + g[2];
    const float sign = velocity[0] > 0.f ? 1.f : -1.f;
    const auto apex = [&](float x, float y) {
        const Trajectory t{point(inverse, com), V{x * sign, y, 0.f, 0.f}, kGravity, -1.f};
        V p = t.position_at(apex_time(t));
        p[1] -= settings.window_drop;
        return p;
    };
    // Native order: r5 lowX/lowY, r6 highX/lowY, r7 lowX/highY, r8 highX/highY.
    const V a = apex(lo_x, lo_y), b = apex(hi_x, lo_y), c = apex(lo_x, hi_y), d = apex(hi_x, hi_y);
    const std::array<V, 4> polygon = d[0] > c[0] ? std::array<V, 4>{c, d, b, a} : std::array<V, 4>{d, c, a, b};
    // 82C1EAD8 preserves world order and caps the broadphase result at 40.
    struct Clipped {
        Primitive edge;
        std::array<V, 2> segment;
    };
    std::vector<Clipped> candidates;
    std::size_t taken = 0;
    for (const auto& edge : edges) {
        bool inside = true;
        for (std::size_t i = 0; i < 3 && inside; ++i) {
            const float extent = i == 1 ? 4.f : 2.f;
            inside = std::fmin(edge.start[i], edge.end[i]) <= com[i] + extent && std::fmax(edge.start[i], edge.end[i]) >= com[i] - extent;
        }
        if (!inside) continue;
        if (taken++ == 40) break;
        const V start = point(inverse, edge.start);
        const V end = point(inverse, edge.end);
        if (std::fabs(normalize(sub(end, start))[0]) <= 0.71f) continue; // 82D64218
        std::array<V, 2> segment{start, end};
        // 82D657D0 / 658A0 retains -depth < local Z < 0.
        if (!clip_depth(segment, -settings.depth, true) || !clip_depth(segment, 0.f, false)) continue;
        bool valid = true;
        for (std::size_t i = 0; i < 4; ++i) {
            const V delta = sub(polygon[(i + 1) % 4], polygon[i]);
            const V n = normalize(V{delta[1], -delta[0], 0.f, 0.f});
            const float d0 = dot(sub(segment[0], polygon[i]), n);
            const float d1 = dot(sub(segment[1], polygon[i]), n);
            if (!clip(segment, d0, d1)) {
                valid = false;
                break;
            }
        }
        if (valid) candidates.push_back({edge, segment});
    }
    std::optional<std::size_t> best;
    float height = -std::numeric_limits<float>::max();
    float depth = -std::numeric_limits<float>::max();
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const auto& s = candidates[i].segment;
        const V p = s[0][1] > s[1][1] ? s[0] : s[1];
        if (p[1] > height + 0.1f || (p[1] > height - 0.1f && p[1] <= height + 0.1f && p[2] > depth)) {
            best = i;
            height = p[1];
            depth = p[2];
        }
    }
    if (!best) return std::nullopt;
    std::vector<bool> connected(candidates.size(), false);
    connected[*best] = true;
    // 82D65BD8: extend both ends across neighbours within .05 m and 30 degrees.
    for (const bool reverse : {false, true}) {
        std::array<V, 2> ends = candidates[*best].segment;
        if (reverse) std::swap(ends[0], ends[1]);
        for (;;) {
            std::optional<std::pair<std::size_t, std::array<V, 2>>> next;
            for (std::size_t i = 0; i < candidates.size() && !next; ++i) {
                if (connected[i]) continue;
                const auto& s = candidates[i].segment;
                for (std::size_t e = 0; e < 2; ++e) {
                    const V gap = sub(ends[1], s[e]);
                    if (dot(gap, gap) < fb(0x3B23D70Au) &&
                        std::fabs(trig::acos(clamp_rs(dot(normalize(sub(ends[1], ends[0])), normalize(sub(s[1 - e], s[e]))), -1.f, 1.f))) <
                            fb(0x3F060A92u)) {
                        next = std::pair<std::size_t, std::array<V, 2>>{i, {s[e], s[1 - e]}};
                        break;
                    }
                }
            }
            if (!next) break;
            connected[next->first] = true;
            ends = next->second;
        }
    }
    const V bottom = scale(add(polygon[2], polygon[3]), 0.5f);
    const V top = scale(add(polygon[0], polygon[1]), 0.5f);
    const V delta = sub(top, bottom);
    V target = madd(delta, clamp01((height - bottom[1]) * reciprocal(delta[1])), bottom);
    target = {target[0], target[1], 0.f, 0.f};
    V nearest{};
    float distance = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        if (!connected[i]) continue;
        const auto& s = candidates[i].segment;
        const V seg = sub(s[1], s[0]);
        const float square = dot(seg, seg);
        const V p = square > fb(0x37800000u) ? madd(seg, clamp01(dot(sub(target, s[0]), seg) * reciprocal(square)), s[0]) : s[0];
        const float sq = dot(sub(p, target), sub(p, target));
        if (sq < distance) {
            distance = sq;
            nearest = p;
        }
    }
    return HandplantCandidate{point(fr, nearest), candidates[*best].edge, velocity[0] > 0.f ? 1 : 2};
}
} // namespace hp

// ============================================================ handplant.rs
struct HandplantPending {
    HandplantCandidate candidate{};
    V com{}, velocity{}, normal{}, heading{};
};
// The animated skeleton values the HandPlantManager reads (82D633B0 / 82D625C0).
struct HandplantSkeleton {
    F animation_to_world = kIdentity;
    std::array<V, 24> record_translations{}; // animation record parts (animation space)
    std::array<V, 4> target_translations{};  // the IK's reparented limb targets (animation space)
};
struct Handplant {
    HandplantSettings settings{};
    std::uint32_t flags{};
    float phase{std::numeric_limits<float>::max()};
    V anchor{};
    V previous_candidate_point{}; // 2192, separate from the published anchor 1856
    std::optional<HandplantPending> pending;
    std::optional<HandplantCandidate> candidate;
    Trajectory initial = hp::kEmpty, entry = hp::kEmpty;
    std::array<Trajectory, 2> outgoing{hp::kEmpty, hp::kEmpty};
    std::array<V, 4> curve{};
    std::array<F, 4> rotations{kIdentity, kIdentity, kIdentity, kIdentity};
    V direction{};
    float travel_sign{}, elapsed{-1.f}, warped{-1.f}, apex{-1.f}, estimated_phase{-1.f}, out_duration{};
    bool continuation{true};
    std::int32_t direction_hint{}, direction_count{};
    float ik_blend{}, ik_distance{-1.f};
    bool ik_released{}, ik_latched{};

    explicit Handplant(const HandplantSettings& s = {}) : settings(s) {}

    // 82D62F20 preserves the new-position bit and the stored trajectories.
    void reset() {
        flags &= ~0xB000'0000u;
        phase = std::numeric_limits<float>::max();
        anchor = {};
        pending.reset();
        candidate.reset();
        elapsed = -1.f;
        warped = -1.f;
        apex = -1.f;
        estimated_phase = -1.f;
        out_duration = 0.f;
        direction = {};
        continuation = true;
    }
    void full_reset() {
        reset();
        reset_ik();
        direction_hint = 0;
        direction_count = 0;
    }
    void reset_ik() {
        ik_blend = 0.f;
        ik_distance = -1.f;
        ik_released = false;
        ik_latched = false;
    }
    // 82D63280 averages four authored time-warp samples.
    void estimate_apex() {
        const float offset = warped - apex;
        const float stride = std::fabs(offset * fb(0x3EAAAAABu));
        float sum = -0.f; // Rust f32 Sum folds from -0.0
        for (int i = 0; i < 4; ++i) sum += 1.f + settings.time_warp.evaluate(offset + static_cast<float>(i) * stride);
        const float mean = sum * 0.25f;
        if (mean != 0.f) estimated_phase = (-1.f / mean) * offset;
        phase = estimated_phase;
    }

    // Ground 82D38430: submit the candidate (the PhysicsGround update, before 82D37F38).
    // com = Processed592, velocity = Processed400, normal = Processed464, heading = Processed560.
    void ground_query(std::uint32_t flags_2476, std::uint32_t flags_2480, const V& com, const V& velocity, const V& normal,
                      const V& heading, const std::vector<Primitive>& edges) {
        using namespace pm;
        if ((flags_2476 & (1u << 22)) == 0u) {
            full_reset();
            return;
        }
        // 82D38520..860C: the reset and the bit-28 block are two separate ifs (with bits 28 and 29 both set the hint is
        // re-derived right after the reset), and a slope of 0.95 (82072818) or more clears only the hint (the count is kept).
        if ((flags_2480 & (1u << 29)) != 0u || (flags_2480 & (1u << 28)) == 0u) {
            direction_hint = 0;
            direction_count = 0;
        }
        if (::skate3::viewer::reference::rust_parity::handplant_hint_chain && (flags_2480 & (1u << 29)) != 0u) {
        } else if ((flags_2480 & (1u << 28)) != 0u) {
            if (normal[1] < 0.95f) {
                if (direction_hint == 0) direction_hint = candidate ? candidate->side : 0;
                const std::int32_t side = dot(velocity, normalize(cross(kUp, normal))) > 0.f ? 1 : 2;
                if (direction_hint == side) {
                    direction_count = 0;
                } else {
                    direction_count = static_cast<std::int32_t>(static_cast<std::uint32_t>(direction_count) + 1u);
                    if (direction_count > settings.direction_frames) direction_hint = 0;
                }
            } else {
                direction_hint = 0;
                if (::skate3::viewer::reference::rust_parity::handplant_hint_chain) direction_count = 0;
            }
        }
        const auto next = hp::select(settings, com, velocity, normal, direction_hint, edges);
        // 82D61268 clears the active output when submission begins.
        const V old_point = candidate ? candidate->point : V{};
        const std::int32_t hint = direction_hint, count = direction_count;
        reset();
        previous_candidate_point = old_point;
        direction_hint = hint;
        direction_count = count;
        candidate = next;
        if (next) pending = HandplantPending{*next, com, velocity, normal, heading};
        else pending.reset();
    }
    // Ground 82D37F38: consume the pending investigation. `surface_valid`:
    // grind_surface prepare is_some and investigate's kind is not Impossible.
    // Returns whether the IK update follows (flags bit 31).
    template <class SurfaceCheck>
    bool ground_update(std::uint32_t flags_2476, const V& reckoning_heading, SurfaceCheck&& surface_valid) {
        if ((flags_2476 & (1u << 22)) == 0u) {
            full_reset();
            return false;
        }
        if (pending) {
            const HandplantPending p = *pending;
            pending.reset();
            if (surface_valid(p.candidate)) launch(p.candidate, p.com, p.velocity, p.normal, p.heading, reckoning_heading);
        }
        return (flags & 0x8000'0000u) != 0u;
    }
    // Launch 82D613B0.
    void launch(const HandplantCandidate& c, const V& com, const V& velocity, const V& normal, const V& body_heading, const V& heading) {
        using namespace pm;
        V side = normalize(cross(sub(c.edge.end, c.edge.start), kUp));
        if (dot(side, normal) > 0.f) side = scale(side, -1.f);
        direction = scale(side, -1.f);
        const V apex_point = hp::apex_position(c.point, side, settings.apex_radius, settings.apex_angle);
        initial = hp::to_apex(com, apex_point);
        apex = hp::apex_time(initial);
        warped = 0.f;
        outgoing = {initial, initial};
        travel_sign = dot(heading, velocity) > 0.f ? 1.f : -1.f;
        // 830BD4A0 = -1 and 830BD320 = 1; signs follow native vsel order.
        rotations[0] = hp::frame(heading, normal);
        rotations[0][3] = com;
        V along = normalize(sub(c.edge.start, c.edge.end));
        const float dir = dot(V{along[0], 0.f, along[2], 0.f}, sub(apex_point, com)) > 0.f ? 1.f : -1.f;
        along = scale(along, dir * travel_sign);
        rotations[1] = hp::frame(along, normalize(sub(c.point, apex_point)));
        rotations[1][3] = apex_point;
        rotations[2] = hp::frame(scale(kUp, -travel_sign), normal);
        rotations[3] = rotations[2];
        estimate_apex();
        const bool changed = length(sub(previous_candidate_point, c.point)) > 0.15f;
        const bool front = dot(sub(c.point, com), body_heading) < 0.f;
        flags = (flags & 0x0FFF'FFFFu) | 0x8000'0000u | (changed ? 0x4000'0000u : 0u) | (front ? 0x2000'0000u : 0u) |
                (phase < settings.committed_time ? 0x1000'0000u : 0u);
        anchor = c.point;
        candidate = c;
    }
    // Enter: entry trajectory from Processed592 / 608 and the outgoing selection
    // (82D66318 / 66948; the hook is the glue's).
    void enter(const V& com_592, const V& com_velocity_608, const WorldQuery& query) {
        entry = Trajectory{com_592, com_velocity_608, hp::kGravity, -1.f};
        warped = 0.f;
        elapsed = 0.f;
        continuation = true;
        select_outgoing(query);
    }
    void select_outgoing(const WorldQuery& query) {
        using namespace pm;
        if (!candidate) throw std::runtime_error("Handplant entry requires the selected coping");
        const V apex_point = initial.position_at(apex);
        const V incoming = initial.velocity_at(apex);
        const V across = scale(direction, dot(incoming, direction));
        const V tangent = sub(incoming, across);
        const V along = normalize(tangent);
        const float speed = length(add(across, clamp_length(tangent, 2.f)));
        if (candidate->side != 0) {
            const V expected = scale(cross(kUp, direction), candidate->side == 1 ? 1.f : -1.f);
            continuation = dot(expected, along) >= 0.f;
        }
        V position = madd(direction, 0.1f, anchor);
        position[1] = apex_point[1];
        std::optional<std::pair<V, V>> selected;
        float best_up = 1.1f;
        Trajectory final_trajectory = hp::kEmpty;
        for (const float angle : {0.f, 0.24f, 0.48f, fb(0x3F3851EBu), 0.96f, fb(0x3F999999u)}) {
            const auto [s, c] = trig::sin_cos(angle);
            const V velocity = scale(madd(direction, s, scale(along, c)), speed);
            const Trajectory trajectory{position, velocity, hp::kGravity, 3.f};
            final_trajectory = trajectory;
            const QueryResult hit = query(QueryRequest{trajectory, 0.2f, 1.f, 1.f});
            if (hit.contact_time < 0.f) continue;
            const V contact = hit.contact_position; // admission uses GetPosition 82D2D988
            if (anchor[1] - contact[1] <= 0.5f) continue;
            const V normal = hit.landing_normal;
            // 82D66B64..98 / 82D66BC0..BF8: the query trajectory at contact time.
            const V landing_point = trajectory.position_at(hit.contact_time);
            const V destination = madd(normal, 0.56f, landing_point);
            if (!finite4(destination) || !(destination[1] < apex_point[1])) continue;
            if (normal[1] < 0.71f) {
                selected = std::pair<V, V>{landing_point, normal};
                break;
            }
            if (normal[1] < best_up) {
                best_up = normal[1];
                selected = std::pair<V, V>{landing_point, normal};
            }
        }
        const auto [landing, normal] = selected.value_or(std::pair<V, V>{final_trajectory.position_at(3.f), kUp});
        const V destination = madd(normal, 0.56f, landing);
        Trajectory out = hp::from_apex(apex_point, destination);
        const float fall_time = out.duration;
        // 82D66D70 rebases the outgoing parabola to the incoming time origin.
        out.position = out.position_at(-apex);
        out.velocity = out.velocity_at(-apex);
        out.duration = -1.f;
        outgoing = {out, out};
        const float out_speed = dot(direction, outgoing[1].velocity);
        if (out_speed < settings.minimum_out_speed)
            outgoing[1].velocity = madd(direction, settings.minimum_out_speed - out_speed, outgoing[1].velocity);
        rotations[2][3] = out.position_at(2.f * apex);
        const float time = apex + fall_time;
        rotations[3] = hp::frame(scale(normalize(out.velocity_at(time)), travel_sign), normal);
        rotations[3][3] = out.position_at(time);
        out_duration = std::fmax(time - phase, 0.5f);
        build_curve();
    }
    // 82D62408: secant handles one fixed tick apart, scaled by 6.
    void build_curve() {
        using namespace pm;
        const float start = apex - settings.curve_half_time;
        const float end = apex + settings.curve_half_time;
        curve[0] = initial.position_at(start);
        curve[1] = madd(sub(initial.position_at(start + kStep), curve[0]), 6.f, curve[0]);
        curve[3] = outgoing[1].position_at(end);
        curve[2] = madd(sub(outgoing[1].position_at(end - kStep), curve[3]), 6.f, curve[3]);
    }
    // Update's clock (82D4C3D8): time warp, apex estimate, elapsed.
    void advance_clock() {
        warped += (1.f + settings.time_warp.evaluate(warped - apex)) * pm::kStep;
        estimate_apex();
        elapsed += pm::kStep;
    }
    struct Values {
        V com{}, up{}, heading{};
    };
    // COM 82D625C0: foot_y = the higher animation toe (parts 15 / 19 in world),
    // physical_com = Processed592.
    Values values(float foot_y, const V& physical_com) {
        using namespace pm;
        const float relative = warped - apex;
        const float fraction = (1.f + relative * reciprocal(settings.curve_half_time)) * 0.5f;
        V com{};
        if (fraction < 0.f) {
            com = initial.position_at(warped);
        } else if (fraction > 1.f) {
            const float b = clamp01((relative - settings.curve_half_time) * reciprocal(out_duration));
            com = madd(outgoing[0].position_at(warped), b, scale(outgoing[1].position_at(warped), 1.f - b));
        } else {
            com = hp::bezier(curve, fraction);
        }
        const bool front = (flags & 0x2000'0000u) != 0u;
        const float divisor = front ? 5.f : 3.2f;
        const float offset = front ? 0.f : -0.05f;
        com[1] += std::fmax((foot_y - physical_com[1]) / divisor + offset, 0.f);
        const float b = std::fmax(1.f - elapsed * reciprocal(settings.entry_blend), 0.f);
        const V blended = madd(com, 1.f - b, scale(entry.position_at(elapsed), b));
        if (b > 0.f && fraction < 0.f) {
            const V velocity = initial.velocity_at(warped);
            const float correction = dot(sub(blended, com), normalize(velocity)) * reciprocal(length(velocity));
            warped += clamp_rs(correction, fb(0xBC088889u), fb(0x3C088889u));
        }
        F fr{};
        if (warped < apex) {
            const float into = std::fmax(1.f - (apex - warped) * reciprocal(std::fmin(apex, settings.rotation_time)), 0.f);
            fr = hp::blend(rotations[0], rotations[1], settings.into_rotation.evaluate(into));
        } else {
            const float since = warped - apex;
            const float out = settings.out_heading.evaluate(clamp01(since * reciprocal(out_duration)));
            const float into = settings.out_rotation.evaluate(clamp01(since * reciprocal(settings.rotation_time)));
            fr = hp::blend(rotations[1], hp::blend(rotations[2], rotations[3], out), into);
        }
        return {blended, fr[1], fr[2]};
    }
    // HandPlantManager 82D633B0 and Skeleton 82BD9728 / 97D0: the hand target.
    // `ground`: the Ground caller (resets on NewHandPlant / no AnimCommittedHandPlant).
    // mirrored = Processed2476 bit 2.
    void ik_update(bool ground, std::uint32_t flags_2480, bool mirrored, const HandplantSkeleton& sk, PlantEffects& fx) {
        using namespace pm;
        if (ground && ((flags_2480 & (1u << 29)) != 0u || (flags_2480 & (1u << 28)) == 0u)) reset_ik();
        const bool right = ((flags & 0x2000'0000u) != 0u) != mirrored;
        const std::size_t side = right ? 1u : 0u;
        const std::size_t limb = 2u + side;
        const auto world = [&](std::size_t part) { return point(sk.animation_to_world, sk.record_translations[part]); };
        V hand = world(3 + side * 4);
        const V shoulder = world(6 + side * 4);
        const bool attached = phase > -settings.hand_release;
        if (!attached) ik_released = true;
        const V shoulder_delta = sub(shoulder, anchor);
        if (!ik_released && length(shoulder_delta) > fb(0x37800000u)) {
            const V axis = normalize(shoulder_delta);
            const float projection = dot(sub(hand, anchor), axis);
            if (projection <= 0.f) {
                ik_released = true;
            } else {
                const V on_axis = madd(axis, projection, anchor);
                if (ik_latched) {
                    hand = on_axis;
                } else {
                    const V radial = sub(hand, on_axis);
                    const float radius = settings.hand_radius.evaluate(projection);
                    if (length(radial) > radius) hand = madd(normalize(radial), radius, on_axis);
                }
            }
            const V delta = sub(hand, anchor);
            const float distance = length(delta);
            if (ik_distance < 0.f) ik_distance = distance;
            ik_distance = std::fmin(distance, ik_distance - settings.hand_approach);
            if (ik_distance < fb(0x37800000u) || distance < fb(0x37800000u)) ik_released = true;
            else hand = madd(normalize(delta), ik_distance, anchor);
            if (!ik_released && !ik_latched) {
                const V on_axis = madd(axis, dot(sub(hand, anchor), axis), anchor);
                if (length(sub(hand, on_axis)) < 0.02f) ik_latched = true;
            }
        }
        if (ik_released) hand = anchor;
        const V delta = sub(hand, shoulder);
        if (length(delta) > 0.65f) hand = madd(normalize(delta), 0.65f, shoulder);
        ik_blend = clamp01(ik_blend + (attached ? kStep / settings.hand_into : -kStep / settings.hand_out));
        if (ik_blend > 0.f) {
            // 82BD9728 clamps against the authored reparented hand target.
            const V original = point(sk.animation_to_world, sk.target_translations[limb]);
            const V reach = sub(hand, original);
            if (length(reach) > 0.65f) hand = madd(normalize(reach), 0.65f, original);
            fx.targets.push_back({limb, true, hand, ik_blend});
        }
    }
    // Air 324 / 320 / 446 / State 74 publication (82DB7130..7180).
    std::uint32_t animation_flags_324() const { return flags & 0xF000'0000u; }
};

} // namespace skate3::viewer::reference::plants
