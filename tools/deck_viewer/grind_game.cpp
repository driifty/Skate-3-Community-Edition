// Grind acquisition owners (skate-game); provenance and policy in grind_game.hpp.
#include "grind_game.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace skate3::viewer::reference::grind {
namespace {
using namespace math;
constexpr float fb(std::uint32_t w) { return std::bit_cast<float>(w); }
[[noreturn]] void fail(const std::string& m) { throw std::runtime_error(m); }
using P3 = std::array<float, 3>;

struct Box {
    P3 min{}, max{};
    bool overlaps(const Box& o) const {
        return !(max[0] < o.min[0] || min[0] > o.max[0] || max[1] < o.min[1] || min[1] > o.max[1] || max[2] < o.min[2] ||
                 min[2] > o.max[2]);
    }
};
std::optional<Box> box_from_points(std::initializer_list<P3> points) {
    std::optional<Box> b;
    for (const P3& p : points) {
        if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return std::nullopt;
        if (!b) { b = Box{p, p}; continue; }
        for (int i = 0; i < 3; ++i) {
            b->min[i] = std::fmin(b->min[i], p[i]);
            b->max[i] = std::fmax(b->max[i], p[i]);
        }
    }
    return b;
}
// 82ACA4E0..550: authored winding, two rsqrt refinements, PC seed sqrt().recip().
P3 face(const std::array<P3, 3>& v) {
    const P3 u{v[1][0] - v[0][0], v[1][1] - v[0][1], v[1][2] - v[0][2]};
    const P3 w{v[2][0] - v[0][0], v[2][1] - v[0][1], v[2][2] - v[0][2]};
    const P3 n{std::fma(-u[2], w[1], u[1] * w[2]), std::fma(-u[0], w[2], u[2] * w[0]), std::fma(-u[1], w[0], u[0] * w[1])};
    const float q = std::fma(n[2], n[2], std::fma(n[1], n[1], n[0] * n[0]));
    float r = 1.f / std::sqrt(q);
    for (int i = 0; i < 2; ++i) r = std::fma(r * 0.5f, std::fma(-q, r * r, 1.f), r);
    return {n[0] * r, n[1] * r, n[2] * r};
}
// 827719B8's ordered fsel choices, including the unordered upper choice.
float clamp_fraction(float fraction) {
    const float lower = -fraction >= 0.f ? 0.f : fraction;
    return 1.f - lower >= 0.f ? lower : 1.f;
}

// air_trajectory/grind.rs local helpers.
float g_dot(const V& a, const V& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
float g_inverse(float square) {
    float r = 1.f / std::sqrt(square);
    for (int i = 0; i < 2; ++i) r = std::fma(r * 0.5f, std::fma(-square, r * r, 1.f), r);
    return r;
}
float g_length_square(float square) { return square == 0.f ? 0.f : square * g_inverse(square); }
V g_unit(const V& a) {
    const float q = g_dot(a, a);
    return g_length_square(q) > fb(0x358637bdu) ? scale(a, g_inverse(q)) : V{};
}
PointGraph<4> graph4_12(const anim::StockCollections& d, const char* name) {
    const auto w = d.words<12>("physics_grinds", "default", name);
    PointGraph<4> g;
    for (std::size_t i = 0; i < 4; ++i) {
        g.x[i] = fb(w[4 + i]);
        g.y[i] = fb(w[8 + i]);
    }
    return g;
}
std::uint32_t decrement(std::uint32_t value) {
    const std::uint32_t next = value - 1u;
    return (next & 0x80000000u) ? 0u : next;
}
EntryKind entry_kind(std::uint32_t value) {
    if (value > 6) fail("Invalid published grind admission kind " + std::to_string(value));
    return static_cast<EntryKind>(value);
}
void check_family(std::uint32_t value) {
    if (value > 5) fail("Invalid published grind family " + std::to_string(value));
}
} // namespace

// ================================================================ world.rs
std::optional<ProbeHit> grind_line(const trajectory::TrajectoryWorld& world, const Probe& probe) {
    if (!std::isfinite(probe.radius) || probe.radius < 0.f) fail("Invalid grind line radius");
    const P3 start{probe.start[0], probe.start[1], probe.start[2]};
    const P3 end{probe.end[0], probe.end[1], probe.end[2]};
    auto bounds = box_from_points({start, end});
    if (!bounds) fail("Non-finite grind line endpoints");
    for (int i = 0; i < 3; ++i) {
        bounds->min[i] = bounds->min[i] - probe.radius;
        bounds->max[i] = bounds->max[i] + probe.radius;
    }
    for (int i = 0; i < 3; ++i)
        if (!std::isfinite(bounds->min[i]) || !std::isfinite(bounds->max[i])) fail("Grind line bounds overflow");
    const P3 delta{end[0] - start[0], end[1] - start[1], end[2] - start[2]};
    // 82770650's component gate precedes dispatch, including rounded lines.
    const float threshold = fb(0x37800000u);
    if (!(std::fabs(delta[0]) > threshold || std::fabs(delta[1]) > threshold || std::fabs(delta[2]) > threshold)) return std::nullopt;
    float nearest = std::numeric_limits<float>::max();
    std::optional<ProbeHit> output;
    const auto& triangles = world.world().asset().triangles;
    for (const std::uint32_t index : world.world().query_bounds(Vec3{bounds->min[0], bounds->min[1], bounds->min[2]},
                                                                Vec3{bounds->max[0], bounds->max[1], bounds->max[2]})) {
        const Triangle& t = triangles[index];
        const std::array<P3, 3> vertices{P3{t.points[0].x, t.points[0].y, t.points[0].z}, P3{t.points[1].x, t.points[1].y, t.points[1].z},
                                         P3{t.points[2].x, t.points[2].y, t.points[2].z}};
        const auto triangle_bounds = box_from_points({vertices[0], vertices[1], vertices[2]});
        if (!triangle_bounds) fail("Non-finite authored grind triangle");
        // 82ACA170 decoder's per-volume AABB gate; no leaf tolerance pad.
        if (!bounds->overlaps(*triangle_bounds)) continue;
        trajectory::TriangleLineHit hit{};
        // 827719B8 passes zero TRIANGLE fatness.
        if (!trajectory::triangle_segment(hit, start, delta, vertices, probe.radius, 0.f)) continue;
        const float fraction = clamp_fraction(hit.fraction);
        if (fraction < nearest) {
            nearest = fraction;
            const P3 n = face(vertices);
            output = ProbeHit{fraction, V{hit.position[0], hit.position[1], hit.position[2], 0.f}, V{n[0], n[1], n[2], 0.f},
                              static_cast<std::uint32_t>(t.surface)};
        }
    }
    return output;
}
std::optional<ProbeHit> surface_probe(const trajectory::TrajectoryWorld& world, std::size_t index, const Probe& probe) {
    if (index >= 7) fail("Grind surface descriptor " + std::to_string(index) + " is outside native batch7");
    return grind_line(world, probe);
}
std::optional<V> force_exit_line(const trajectory::TrajectoryWorld& world, const V& start, const V& end) {
    const auto hit = grind_line(world, Probe{start, end, 0.f});
    if (!hit) return std::nullopt;
    return hit->normal;
}

// ================================================================ air_trajectory/grind.rs
TrajectoryGrindSettings TrajectoryGrindSettings::load(const anim::StockCollections& data) {
    const auto t = [&](const char* key) { return data.real("physics_trajectory", "default", key); };
    TrajectoryGrindSettings s;
    s.limits.lock_distance = 0.f;
    s.limits.max_speed_squared_ledge = t("GrindMaxSpeedSqrIntoLedge");
    s.limits.max_speed_squared_rail = t("GrindMaxSpeedSqrIntoGrind");
    s.limits.max_downward_speed = t("GrindMaxSpeedDownOntoGrind");
    s.limits.ledge_scalars = {t("GrindLockLedgeScalar2"), t("GrindLockLedgeScalar"), t("GrindLockLedgeLowSideScalar2"),
                              t("GrindLockLedgeLowSideScalar")};
    s.limits.tip_scalar = t("GrindTipScalar");
    s.limits.maximum_adjust_angle = t("GrindAdjustMaxAngle");
    s.limits.deck_dimensions = {data.real("physicsdeck", "default", "DeckMidLength"), data.real("physicsdeck", "default", "DeckFrontEndSize")};
    const auto field = data.field("physics_trajectory", "default", "RequiredAngleVsHeight");
    if (field.type != assets::attrib_hash64("Sk8::PointNegGraphData8")) fail("Wrong stock graph type physics_trajectory/RequiredAngleVsHeight");
    const auto words = data.words<20>("physics_trajectory", "default", "RequiredAngleVsHeight");
    for (std::size_t i = 0; i < 8; ++i) {
        s.height.x[i] = fb(words[4 + i]);
        s.height.y[i] = fb(words[12 + i]);
    }
    s.padding = t("GrindOffset");
    s.maximum_adjust = t("MaxTrajectoryAdjust");
    s.velocity_scalar = t("GrindLandingVelScalar");
    s.max_angle = t("GrindLandingMaxAngle");
    s.score = t("ScoreGrind");
    s.truck_distance = data.real("physics_grinds", "default", "DeckCenterToTruck");
    s.penalty_domain = fb(data.words<20>("physics_trajectory", "default", "GrindPenaltyVsDistToGrind")[2]);
    return s;
}

trajectory::GrindEvaluation TrajectoryGrindSettings::evaluate(trajectory::Prediction& prediction, bool acquire,
                                                              const trajectory::TrajectoryWorld& world, const StaticProvider& provider,
                                                              std::vector<std::size_t>& nearby, float lock_distance,
                                                              const GrindContext& context) const {
    const V collision_position = prediction.collision_position();
    const V collision_velocity = prediction.collision_velocity();
    if (acquire) {
        std::array<float, 3> min{}, max{};
        for (int i = 0; i < 3; ++i) {
            min[i] = collision_position[i] - (i == 1 ? 0.5f : 2.f);
            max[i] = collision_position[i] + (i == 1 ? 4.f : 2.f);
        }
        const auto indices = provider.query(min, max);
        nearby = trajectory_box_filter(indices, provider.primitives(), context.board_position);
    }
    trajectory::GrindEvaluation result;
    result.score = 0.f;
    result.distance = 1000.f;
    result.penalty_domain = penalty_domain;
    // 82D69D68: retain the last real query for non-acquisition candidates.
    float square = 1000000.f;
    for (const std::size_t index : nearby) {
        const Primitive& edge = provider.primitives()[index];
        const V axis = g_unit(sub(edge.end, edge.start));
        const V from = sub(collision_position, edge.start);
        const V end = sub(collision_position, edge.end);
        const V perpendicular = sub(from, scale(axis, g_dot(axis, from)));
        square = std::fmin(std::fmin(std::fmin(g_dot(perpendicular, perpendicular), g_dot(from, from)), g_dot(end, end)), square);
    }
    if (!nearby.empty()) result.distance = g_length_square(square);
    if (!acquire || nearby.empty()) return result;
    std::vector<GrindTrajectoryCandidate> candidates;
    for (const std::size_t i : nearby)
        if (auto c = consider_grind_primitive(prediction, provider.primitives()[i], i, padding)) candidates.push_back(*c);
    GrindAssistLimits l = limits;
    l.lock_distance = lock_distance;
    while (const auto c = take_best_grind(candidates, lock_distance, height)) {
        const Primitive& edge = provider.primitives()[c->primitive];
        const InvestigationInput query{edge.start, edge.end, c->point, std::nullopt, truck_distance};
        // No submission is a real failed candidate, not an INVALID completed fallback.
        if (!prepare_surface(query)) continue;
        const GrindSurface surface =
            investigate_surface(query, [&](std::size_t index, const Probe& probe) { return surface_probe(world, index, probe); });
        LandingOrientation orientation{GeometryType::Impossible, false, {}, {}, {}, {}};
        V support{};
        update_landing_orientation(&surface, context.board_position, c->point, support, orientation);
        const auto delta = admitted_displacement(prediction, *c, edge, collision_velocity, context.body_position,
                                                 GrindSurfaceEvidence{static_cast<std::uint32_t>(orientation.kind), orientation.high_side},
                                                 l, result.effective_lock_distance);
        if (!delta) continue;
        const V original_velocity = prediction.request.trajectory.velocity;
        apply_admitted_target(prediction, *c, *delta, support, original_velocity, maximum_adjust, velocity_scalar, max_angle);
        V vertical = cross(cross(c->direction, V{0.f, 1.f, 0.f, 0.f}), c->direction);
        if (vertical[1] < 0.f) vertical = scale(vertical, -1.f);
        vertical = g_length_square(g_dot(vertical, vertical)) > fb(0x358637bdu) ? g_unit(vertical) : V{0.f, 1.f, 0.f, 0.f};
        const auto* metadata = provider.metadata(c->primitive);
        if (!metadata) fail("Accepted grind primitive lacks native metadata");
        trajectory::GrindTarget target;
        target.edge = edge;
        target.provider_index = c->primitive;
        target.primitive_flags = metadata->flags;
        target.orientation = orientation;
        target.point = c->point;
        target.vertical_normal = vertical;
        result.target = target;
        result.score = score;
        return result;
    }
    return result;
}

// ================================================================ player_input/grind
ManagerSettings ManagerSettings::load(const anim::StockCollections& data) {
    ManagerSettings s;
    s.friction = graph4_12(data, "FrictionVsTime");
    s.slope_threshold = graph4_12(data, "DVEntryThreshScalarVsSinSlope");
    s.vertical_help = graph4_12(data, "VertEngagementHelpVsVelY");
    s.gravity_vertical = graph4_12(data, "TimeOfGravityReliefVsVerticalSpeed");
    s.gravity_linear = graph4_12(data, "GravityReliefTimeVsLinearSpeed");
    const auto exit = data.words<20>("physics_grinds", "default", "ExitLeanAngleVsTime");
    for (std::size_t i = 0; i < 8; ++i) {
        s.exit_lean.x[i] = fb(exit[4 + i]);
        s.exit_lean.y[i] = fb(exit[12 + i]);
    }
    const auto f = [&](const char* name) { return data.real("physics_grinds", "default", name); };
    s.truck_to_wheel = f("TruckToWheel");
    s.deck_to_truck = f("DeckCenterToTruck");
    s.test_above = f("TestDepthEpsilon");
    s.test_below = f("TestDepth");
    // physics_wipeout layout 256, 82D87358; not trajectory grind speed.
    s.max_impact = data.real("physics_wipeout", "default", "Wipeout_AirMaxSpeedIntoCollisionNearGrind");
    return s;
}

void GrindInputState::permission(const ManagerProcessed& p, std::int32_t air_counter) {
    const std::uint32_t state = p.state_2508;
    if (state != previous_state_) {
        const std::uint32_t add = state == 400 || state == 402 || state == 404 ? 50u : state == 403 ? 20u : 0u;
        engagement_counter_ += add;
        previous_state_ = state;
    }
    engagement_counter_ = decrement(engagement_counter_);
    suppressed = engagement_counter_ > 151;
    cooldown_ = suppressed ? 90u : decrement(cooldown_);
    disabled = (p.flags_2468 & 0x18000000u) != 0 || (p.flags_2472 & 0x8008u) != 0 || (p.flags_2476 & 0x00400000u) != 0 ||
               cooldown_ > 0 || (p.category_2512 == 200 && (p.state_timer_2664 <= fb(0x3da3d70au) || air_counter <= 10)) ||
               p.category_2512 == 500 || ((p.flags_2472 & 4u) != 0 && p.category_2512 != 400);
    elapsed = p.category_2512 == 400 || state == 701 ? elapsed + p.timestep_2604 : 0.f;
}
void GrindInputState::advance_history(const ManagerProcessed& p) {
    low_wheel_frames = previous_proximity_ && p.state_2508 == 100 && p.wheel_count_2556 < 2 && p.speed_2652 < 0.8f ? low_wheel_frames + 1u : 0u;
    grind_history = p.grind_words_2532_2536[1] == 2 ? 70u : decrement(grind_history);
    secondary_history = decrement(secondary_history);
    grounded_frames = p.category_2512 == 100 ? grounded_frames + 1u : 0u;
    air_frames = p.category_2512 == 100 ? 0u : air_frames + 1u;
}
MaterialMode GrindInputState::material_mode(const ManagerProcessed& p, bool nearby, bool targeting) {
    if (p.state_2508 == 300 || p.category_2512 == 500) return MaterialMode::Unchanged;
    const bool grind = (nearby && (p.state_2508 == 200 || p.state_2508 == 201)) || p.category_2512 == 400 || p.state_2508 == 701 ||
                       (p.category_2512 == 100 && previous_air_target_);
    previous_air_target_ = p.state_2508 == 201 && targeting;
    return grind ? MaterialMode::Grind : MaterialMode::Standard;
}

ManagerPending GrindInputState::pre_update(const ManagerProcessed& p, const StaticProvider& provider, const ManagerContext& context,
                                           const ManagerHost& host) {
    previous_direction_ = investigation.direction_1136;
    investigation = GrindInvestigationFields{};
    permission(p, context.air_counter);
    std::vector<std::size_t> indices;
    if ((p.flags_2476 & 0x01000000u) == 0) {
        std::array<float, 3> min{}, max{};
        for (int i = 0; i < 3; ++i) {
            min[i] = context.board[3][i] - 1.2f;
            max[i] = context.board[3][i] + 1.2f;
        }
        indices = provider.query(min, max);
    }
    const MaterialMode mode = material_mode(p, !indices.empty(), context.air_targeting_grind_9653);
    if (host.apply_material_mode) host.apply_material_mode(mode);
    advance_history(p);
    std::vector<Primitive> edges;
    edges.reserve(indices.size());
    for (const std::size_t i : indices) edges.push_back(provider.primitives()[i]);
    InvestigatorQuery q;
    q.board = context.board;
    q.admission = Admission{p.category_2512, p.state_2508, p.speed_2652, p.velocity_400, &settings_.slope_threshold};
    q.flags_2468 = p.flags_2468;
    q.flags_2472 = p.flags_2472;
    q.flags_2476 = p.flags_2476;
    q.flags_2484 = p.flags_2484;
    q.tip_state = context.tip_state;
    q.truck_to_wheel = settings_.truck_to_wheel;
    q.deck_to_truck = settings_.deck_to_truck;
    q.test_above = settings_.test_above;
    q.test_below = settings_.test_below;
    q.translation = context.translation_2796;
    q.stability_nudge = context.stability_nudge_2800;
    q.balance = context.balance_2720;
    q.reference_right = p.ground_normal_464;
    q.ground_frames = grounded_frames;
    q.low_wheel_frames = low_wheel_frames;
    q.forbidden = disabled || (grind_history != 0 && p.grind_words_2532_2536[1] != 2);
    const Investigation result = investigate(q, edges);
    ManagerPending pending;
    GrindInvestigationFields& fields = pending.fields;
    if (result.candidate) {
        const Contact& contact = *result.candidate;
        const FiftyFiftyCandidate& g = contact.geometry;
        const Primitive& edge = edges[g.primitive];
        const auto* native = provider.metadata(indices[g.primitive]);
        if (!native) fail("Selected static grind primitive lacks metadata");
        pending.spline_guids = native->spline_guids;
        fields.valid_1488 = true;
        fields.family_1248 = contact.kind;
        fields.entry_kind_1252 = static_cast<std::uint32_t>(contact.entry_kind);
        fields.tangent_1104 = g.direction;
        fields.point_1120 = g.centre;
        fields.direction_1136 = directed_tangent(edge.start, edge.end, p.velocity_400, previous_direction_);
        fields.primitive_start_1264 = edge.start;
        fields.primitive_end_1280 = edge.end;
        fields.owner_1296 = edge.owner;
        fields.primitive_flags_1300 = native->flags & 0x80000000u;
        fields.flags_1516 = contact.front ? 0x20000000u : 0u;
        // 82D8939C/A0 writes both truck hits; FiveO 82D89CB8/9D5C writes the selected hit to +96.
        if (contact.kind == 0) {
            fields.front_contact_1200 = g.front;
            fields.rear_contact_1216 = g.rear;
        } else if (contact.kind == 3) {
            fields.front_contact_1200 = g.centre;
        }
        ManagerPending::Work work;
        work.input = InvestigationInput{edge.start, edge.end, g.centre,
                                        p.state_2508 == 402 ? std::optional<V>(context.board[3]) : std::nullopt, settings_.deck_to_truck};
        work.plan = prepare_surface(work.input);
        pending.geometry = work;
    } else {
        previous_proximity_ = result.proximity.has_value();
        if (result.proximity) {
            const Proximity& proximity = *result.proximity;
            const Primitive& edge = edges[proximity.contact.primitive];
            const auto* native = provider.metadata(indices[proximity.contact.primitive]);
            if (!native) fail("Static grind proximity lacks metadata");
            // 82D87E18/34/3C: contact +128 and SECOND primitive +208/+224.
            fields.vector_1232 = proximity.contact.position;
            fields.second_start_1312 = edge.start;
            fields.second_end_1328 = edge.end;
            fields.second_owner_1344 = edge.owner;
            fields.second_flags_1348 = native->flags & 0x80000000u;
            fields.flags_1516 = 0x08000000u | (proximity.deck_contact ? 0x04000000u : 0u);
        }
    }
    previous_velocity_ = p.velocity_400;
    friction_vs_time = settings_.friction.evaluate(elapsed);
    fields.friction_1496 = friction_vs_time;
    investigation = fields;
    // 82D8AA54..82D8AAF8 publishes previous velocity and friction before submitting.
    if (pending.geometry && pending.geometry->plan)
        for (std::size_t index = 0; index < pending.geometry->plan->probes.size(); ++index)
            pending.geometry->hits[index] = host.surface_probe(index, pending.geometry->plan->probes[index]);
    return pending;
}

ManagerPostResult GrindInputState::post_update(ManagerProcessed& p, ManagerPending pending, const ManagerContext& context,
                                               const ManagerHost& host) {
    GrindInvestigationFields fields = pending.fields;
    std::optional<GrindSurface> surface;
    if (pending.geometry) {
        auto& work = *pending.geometry;
        surface = work.plan ? resolve_surface(*work.plan, work.hits, fields.geometry_flags_1476)
                            : investigate_surface(work.input, [&](std::size_t index, const Probe& probe) { return host.surface_probe(index, probe); });
        fields.center_1360 = surface->center;
        fields.far_points_1376_1392 = surface->far_points;
        fields.upmost_normal_1408 = surface->upmost_normal;
        fields.surface_direction_1424 = surface->direction;
        fields.high_side_1440 = surface->high_side;
        fields.normal_limits_1456_1460 = surface->normal_limits;
        fields.geometry_kind_1464 = static_cast<std::uint32_t>(surface->kind);
        fields.audio_surface_1468 = surface->audio_surface;
        fields.physics_surface_1472 = surface->physics_surface;
        fields.geometry_flags_1476 = surface->flags;
        GeometryInput gi;
        gi.valid = fields.valid_1488;
        gi.family = fields.family_1248;
        gi.current_state = p.state_2508;
        gi.category = p.category_2512;
        gi.air_frames = air_frames;
        gi.geometry_kind = static_cast<std::uint32_t>(surface->kind);
        gi.geometry_flags = surface->flags;
        gi.far_points = surface->far_points;
        gi.upmost = surface->upmost_normal;
        gi.high_side = surface->high_side;
        gi.point = fields.point_1120;
        gi.direction = fields.direction_1136;
        gi.board_position = context.board[3];
        gi.board_forward = context.board[2];
        gi.velocity = p.velocity_400;
        gi.deck_to_truck = settings_.deck_to_truck;
        gi.previous_exit_angle = balance.exit_angle_degrees;
        gi.previous_exit_direction = balance.exit_direction;
        gi.flags = fields.flags_1516;
        const GeometryOutput output = tweak_geometry(gi, secondary_history);
        fields.valid_1488 = output.valid;
        fields.family_1248 = output.family;
        fields.flags_1516 = output.flags;
    }
    fields.gravity_relief_1512 = gravity_relief(gravity_timer_, fields.valid_1488, p.category_2512, fields.tangent_1104, p.velocity_400,
                                                p.timestep_2604, settings_.gravity_vertical, settings_.gravity_linear);
    std::optional<BalanceContact> contact;
    if (surface && fields.valid_1488)
        contact = BalanceContact{&*surface, fields.tangent_1104, fields.direction_1136, fields.family_1248, entry_kind(fields.entry_kind_1252)};
    // Zeroed each pre frame by the investigation reset; history lives in BalanceState.
    BalanceVectors vectors{fields.normal_1152, fields.target_up_1168};
    balance_update_target_up(balance, TargetUpInput{p.category_2512, p.state_2504, p.up_544}, contact ? &*contact : nullptr, vectors);
    fields.exit_lean_1500 = balance_update_exit_lean(balance, ExitLeanInput{p.category_2512, p.state_2508, p.grind_words_2532_2536[1], p.timestep_2604},
                                                     contact ? &*contact : nullptr, settings_.exit_lean, vectors);
    fields.normal_1152 = vectors.grind_normal;
    fields.target_up_1168 = vectors.target_up;
    balance_update_force_exit(balance, fields.point_1120, fields.flags_1516, host.force_exit_line);
    EntryInput ei;
    ei.valid = fields.valid_1488;
    ei.kind = fields.family_1248;
    ei.category = p.category_2512;
    ei.previous_state_2504 = p.state_2504;
    ei.speed = p.speed_2652;
    ei.balance_2720 = context.balance_2720;
    ei.direction = fields.direction_1136;
    ei.normal = vectors.grind_normal;
    ei.up = p.up_544;
    ei.board_velocity = p.velocity_400;
    ei.air_velocity = p.com_velocity_608;
    ei.surface_kind = fields.geometry_kind_1464;
    ei.high_side = fields.high_side_1440;
    ei.vertical_help = &settings_.vertical_help;
    ei.max_delta = settings_.max_impact;
    ei.flags = fields.flags_1516;
    ei.previous_entry_velocity = fields.entry_velocity_1184;
    EntryOutput eng = engagement.update(ei);
    fields.valid_1488 = eng.valid;
    fields.flags_1516 = eng.flags;
    fields.entry_velocity_1184 = eng.entry_velocity;
    fields.impact_speed_1492 = eng.impact_speed;
    if (!eng.wipeout_reasons.empty()) p.flags_2468 |= 0x00040000u;
    // The other-family branch is the invalid-candidate zero-target smoothing branch.
    control.update(fields.valid_1488 ? fields.family_1248 : 0xFFFFFFFFu, context.board[2], vectors.grind_normal,
                   (fields.flags_1516 & 0x20000000u) != 0, (p.flags_2468 & 0x00100000u) != 0, (fields.flags_1516 & 0x10000000u) != 0,
                   context.translation_2796, context.stability_nudge_2800, context.up_down_2804, context.grab_min_height_2808);
    fields.yaw_1504 = control.yaw;
    fields.pitch_1508 = control.pitch;
    std::optional<JumpGeometry> jump_geometry;
    if (fields.valid_1488)
        jump_geometry = JumpGeometry{fields.geometry_kind_1464, fields.high_side_1440, vectors.grind_normal, fields.direction_1136,
                                     fields.upmost_normal_1408, fields.point_1120};
    p.flags_2476 |= jumper.update(jump_geometry, p.grind_words_2532_2536[0]);
    investigation = fields;
    p.grind = fields;
    ManagerPostResult result;
    result.wipeout_reasons = std::move(eng.wipeout_reasons);
    result.observation = manager_observation(p, context, pending.spline_guids, jumper);
    return result;
}

ManagerObservation manager_observation(const ManagerProcessed& p, const ManagerContext& c,
                                       const std::optional<std::array<std::uint64_t, 2>>& spline_guids, const Jumper& jumper) {
    const auto& f = p.grind;
    check_family(f.family_1248);
    check_family(jumper.family);
    ManagerObservation o;
    o.geometry.point_1120 = f.point_1120;
    o.geometry.direction_1136 = f.direction_1136;
    o.geometry.normal_1152 = f.normal_1152;
    o.geometry.target_up_1168 = f.target_up_1168;
    o.geometry.primitive_start_1264 = f.primitive_start_1264;
    o.geometry.primitive_end_1280 = f.primitive_end_1280;
    o.geometry.spline_guids_1296 = spline_guids;
    o.geometry.upmost_normal_1408 = f.upmost_normal_1408;
    o.geometry.high_side_1440 = f.high_side_1440;
    o.geometry.kind_1464 = f.geometry_kind_1464;
    o.geometry.flags_1476 = f.geometry_flags_1476;
    o.geometry.impact_speed_1492 = f.impact_speed_1492;
    o.surface.audio_surface_1468 = f.audio_surface_1468;
    o.surface.material_1472 = f.physics_surface_1472;
    o.surface.friction_vs_time_1496 = f.friction_1496;
    o.surface.reckon_blend_selector_1500 = f.exit_lean_1500;
    o.surface.gravity_relief_1512 = f.gravity_relief_1512;
    o.control.flags_1516 = f.flags_1516;
    o.control.flags_2488 = p.flags_2488;
    o.control.translation_2796 = c.translation_2796;
    o.control.balance_2800 = c.stability_nudge_2800;
    o.engagement.kind_1248 = f.family_1248;
    return o;
}

std::vector<std::uint32_t> GrindInputState::state_words() const {
    std::vector<std::uint32_t> w;
    const auto u = [&](std::uint32_t v) { w.push_back(v); };
    const auto f = [&](float v) { w.push_back(std::bit_cast<std::uint32_t>(v)); };
    const auto v = [&](const V& x) { for (float y : x) f(y); };
    u(previous_state_); u(engagement_counter_); u(cooldown_); u(disabled); u(suppressed); f(elapsed); f(friction_vs_time);
    v(previous_velocity_); u(grind_history); u(secondary_history); u(grounded_frames); u(air_frames); u(low_wheel_frames);
    u(previous_proximity_); u(previous_air_target_); v(previous_direction_); f(gravity_timer_);
    f(balance.elapsed); f(balance.exit_angle_degrees); f(balance.entry_delay); u(static_cast<std::uint32_t>(balance.frames_away));
    v(balance.previous_normal); v(balance.exit_direction); u(engagement.tipslide_frames); f(control.yaw); f(control.pitch);
    u(jumper.launched); u(jumper.cooldown); u(jumper.family); f(jumper.energy); u(jumper.geometry.geometry_kind);
    v(jumper.geometry.high_side); v(jumper.geometry.normal); v(jumper.geometry.direction); v(jumper.geometry.upmost); v(jumper.geometry.point);
    return w;
}

} // namespace skate3::viewer::reference::grind
