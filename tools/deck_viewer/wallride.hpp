#pragma once
// TU3 wall ride feed for the deck viewer, ported from the Rust reference
// (read only), same arithmetic policy as riding_reference.hpp (std::fma exactly
// where the reference uses mul_add, operation order and hex literals kept):
//   wall_probe, BoardProbeState   skate-core physics/board_probes.rs (Skateboard
//                                 UpdatePostPhysics 82C02158 -> 82C01F10 wall line,
//                                 the sixth StartBoard query 82C07788 / 82C079E0)
//   WallProbe                     skate-game physics/riding_outputs/probes.rs (the
//                                 wall half of BoardProbes: prepare_wall, start, publish,
//                                 reset_results, wall_contact_frame). The fifth (deck)
//                                 query has no consumer in the reference and is not run.
//   wall_ride_response            skate-core riding/ground_contact_response.rs (82D93DF0)
//   load_wall_ride_settings       skate-game physics/ground_runtime/mod.rs (physics_feet)
//   wall_jump_launch              skate-game physics/ground_runtime/launch.rs (the packet
//                                 82D33448 filled by 82BE33D0, Ground 82D38CF4..D10 override)
//   wall_jump_exit_velocity       skate-game physics/ground_exit.rs (Ground Exit 82D37BAC..
//                                 82D37C30 with air/state/math.rs clamp_jump_velocity)
//   filtered_normal               skate-core physics/board_toolkit.rs (PrepareBoardToolkit
//                                 82C013F0, the retained normal 192 -> Processed576)
//   board_contact_reports         skate-core physics/contact_feedback/board_reports.rs
//                                 collect (82AE1608 spy, 827682B0 at most 16 reports)
//   RidingOutputs                 skate-game physics/riding_outputs.rs: BoardGround
//                                 82C07D20 (skeleton_feedback.hpp) with the wheel lines
//                                 82C079E0, its wheel angular drag (82C08634, inertia+36),
//                                 the wall probe and the toolkit's retained normal;
//                                 reset_for_teleport (Board 82C0D680) and Skateboard Reset
//                                 82C060B0 (retained normal = up).
// Differential test: wallride_vs_rust.cpp (research/private/wallride-ref-stage).
#include "air_trajectory.hpp"
#include "ground_riding.hpp"
#include "skeleton_feedback.hpp"
#include "skate3/deck_lab.hpp"
#include <cmath>
#include <optional>
#include <vector>

namespace skate3::viewer::reference::wallride {

namespace gr = ground;
using V = V4;

// ============================================================ board_probes.rs
struct BoardProbeHit {
    V point{}, normal{};
    std::uint32_t surface_tag{};
};
// The complete probe record (SkateboardBody ctor 82C06614..82C0675C clears it).
struct BoardProbeState {
    V start{}, point{}, normal{};
    std::uint32_t surface_tag{};
    bool hit{};
    void begin(const V& position) {
        start = position;
        hit = false;
    }
    // A miss only clears the hit byte: point, normal and surface survive.
    void publish(const std::optional<BoardProbeHit>& h) {
        hit = h.has_value();
        if (h) {
            point = h->point;
            normal = h->normal;
            surface_tag = h->surface_tag;
        }
    }
    void disable() { *this = BoardProbeState{}; }
};
struct WallLine {
    V start{}, end{};
};
struct WallLineInput {
    std::uint32_t state{}; // Processed2508 (100 or 101 admitted)
    V contact_normal{};    // Processed464 (Ground96 wheel normal)
    V skater_up{};         // Processed544 (Reckoning96)
    V deck_position{};     // Processed112 (BoardToolkit deck[3], the input-phase deck translation)
    float time{};          // Processed2752 (time on ground)
};
// 82C01F10: endpoints 208 / 224 cleared every call, byte 291 enabled only for these gates.
inline std::optional<WallLine> wall_probe(const WallLineInput& in) {
    if (!(in.state == 100u || in.state == 101u) || !(std::fabs(in.contact_normal[1]) < 0.5f) ||
        !(dot3(in.skater_up, in.contact_normal) > bits(0x3F35C28Fu)) || !(in.time > bits(0x3C23D70Au)))
        return std::nullopt;
    const V& n = in.contact_normal;
    const V start{std::fma(n[0], 0.05f, in.deck_position[0]), std::fma(n[1], 0.05f, in.deck_position[1]),
                  std::fma(n[2], 0.05f, in.deck_position[2]), 0.f};
    const V first = cross(V{0.f, 1.f, 0.f, 0.f}, V{n[0], n[1], n[2], 0.f});
    V down = cross(first, V{n[0], n[1], n[2], 0.f});
    const float squared = dot3(down, down);
    const float inverse = inverse_length_squared(squared, 2);
    const float magnitude = squared == 0.f ? 0.f : squared * inverse;
    down = magnitude > bits(0x358637BDu) ? V{down[0] * inverse, down[1] * inverse, down[2] * inverse, 0.f} : V{};
    return WallLine{start, {std::fma(down[0], 4.f, start[0]), std::fma(down[1], 4.f, start[1]), std::fma(down[2], 4.f, start[2]), 0.f}};
}

// ============================================================ riding_outputs/probes.rs (wall half)
struct WallProbe {
    BoardProbeState wall;
    std::optional<WallLine> line; // byte 291 + endpoints, kept by reset_results
    // PostPhysics 82C02138 -> 82C01F10, for the NEXT StartBoard 82DB6310.
    void prepare(const WallLineInput& in) { line = wall_probe(in); }
    // StartBoard's sixth query (zero radius, static world) and EndBoard's publication.
    template <class ThinLineQuery>
    void start_and_publish(ThinLineQuery&& query) {
        if (line) {
            wall.begin(line->start);
            wall.publish(query(line->start, line->end));
        } else {
            wall.disable();
        }
    }
    // ResetBoardBody 82C0D680: published records cleared, the query enable kept.
    void reset_results() { wall = BoardProbeState{}; }
    gr::GroundContactFrame contact_frame(float time_2752, float time_2756) const {
        const auto v = [](const V& p) { return V{p[0], p[1], p[2], 0.f}; };
        gr::GroundContactFrame f;
        f.vector_8032 = v(wall.start);
        f.vector_8048 = v(wall.point);
        f.vector_8064 = v(wall.normal);
        f.word_8080 = wall.surface_tag;
        f.flag_8084 = wall.hit;
        f.scalar_2752 = time_2752;
        f.scalar_2756 = time_2756;
        return f;
    }
};
// TrajectoryWorld::thin_line_hit -> the probe hit (geometry position / normal, entry tag).
inline std::optional<BoardProbeHit> world_probe_hit(const trajectory::TrajectoryWorld& world, const V& start, const V& end) {
    const auto hit = world.thin_line_hit(start, end);
    if (!hit) return std::nullopt;
    return BoardProbeHit{{hit->position[0], hit->position[1], hit->position[2], 0.f}, {hit->normal[0], hit->normal[1], hit->normal[2], 0.f}, hit->surface};
}

// ============================================================ ground_contact_response.rs (82D93DF0)
struct WallRidePhysical {
    V board_normal{}, up{}, velocity{}; // Processed464, 544, 400
    float board_mass{};                 // BoardToolkit total mass (Processed2660)
    float gravity{};                    // Processed2648
    float speed{};                      // Processed2652
    std::int32_t contact_count{};       // Processed2556
};
inline gr::GroundContactResponse wall_ride_response(const gr::WallRideSettings& s, const WallRidePhysical& p,
                                                    const gr::GroundContactFrame& frame, const V& previous_velocity) {
    gr::GroundContactResponse r;
    r.active_2731 = false;
    r.tag_16_force = gr::QueuedForce{16u, {}, {}};
    r.vector_2688 = previous_velocity;
    r.scalar_2704 = 0.f;
    r.animated_board_2708 = false;
    // 82D94C10 installs literal .5 and .71 in the two first gates.
    if (!frame.flag_8084 || !(std::fabs(p.board_normal[1]) < 0.5f) || !(dot3(p.up, p.board_normal) > 0.71f)) return r;
    r.active_2731 = true;
    const float acceleration = s.anti_gravity_vs_time.evaluate(frame.scalar_2752);
    r.tag_16_force.force_world = {0.f, -((acceleration * p.board_mass) * p.gravity), 0.f};
    const float time = frame.scalar_2756;
    const bool consider = (time < 0.f && time > -1.f) || (p.speed < 3.f && time > 0.1f);
    if (!(consider || (frame.scalar_2752 > 0.01f && p.contact_count > 0) || frame.scalar_2752 > s.foot_force_time)) return r;
    // The dot is loaded before the temporary slot is overwritten (82D94044).
    const float floor_wall = dot3(frame.vector_8064, p.board_normal);
    const float height = std::fabs(frame.vector_8048[1] - frame.vector_8032[1]);
    const float predicted_height = std::fma(p.velocity[1], s.velocity_time_to_consider, height);
    if (!(floor_wall < s.max_dot_floor_wall && (consider || predicted_height < s.auto_jump_height || time > s.max_time))) return r;
    r.animated_board_2708 = true;
    const float into_normal = dot3(p.board_normal, p.velocity);
    V tangent{};
    for (std::size_t i = 0; i < 4; ++i) tangent[i] = p.velocity[i] - p.board_normal[i] * into_normal;
    if (tangent[1] < 0.f && tangent[1] > -6.f) tangent[1] *= s.auto_jump_y_down_scalar;
    for (std::size_t i = 0; i < 4; ++i) r.vector_2688[i] = std::fma(p.board_normal[i], s.auto_jump_force, tangent[i]);
    return r;
}
// GroundRuntime::load (physics_feet, PointNegGraphData8 curve).
inline gr::WallRideSettings load_wall_ride_settings(const anim::StockCollections& d) {
    const auto feet = [&](const char* n) { return d.real("physics_feet", "default", n); };
    gr::WallRideSettings s;
    s.anti_gravity_vs_time = graph20(d, "physics_feet", "WallRideAntiGravityVsTime");
    s.max_dot_floor_wall = feet("WallRideMaxDotFloorWall");
    s.foot_force_time = feet("WallRideFootForceTime");
    s.auto_jump_height = feet("WallRideAutoJumpHeight");
    s.max_time = feet("WallRideMaxTime");
    s.velocity_time_to_consider = feet("WallRideVelTimeToConsider");
    s.auto_jump_y_down_scalar = feet("WallRideAutoJumpYDownScalar");
    s.auto_jump_force = feet("WallRideAutoJumpForce");
    return s;
}

// ============================================================ launch.rs / ground_exit.rs
// The wall jump's selector packet: GetLaunchInfo's fill (physics_air_launch_info, the
// same 82D33448 layout) with both velocities replaced and byte 268 (player jumped) set.
inline trajectory::LaunchInfo wall_jump_launch(trajectory::LaunchInfo info, const V& velocity_2688) {
    info.start_velocity = velocity_2688;
    info.com_velocity = velocity_2688;
    info.player_jumped = true;
    return info;
}
// Ground Exit 82D37B20 with Ground+2708 set: the wall-jump velocity plus one step of
// Processed2648 gravity, clamped against the current board velocity (Processed400).
inline V wall_jump_exit_velocity(const V& vector_2688, float gravity_2648, float timestep_2604, const V& current_400) {
    const V gravity{0.f, gravity_2648, 0.f, 0.f};
    V reference{};
    for (std::size_t i = 0; i < 4; ++i) reference[i] = std::fma(gravity[i], timestep_2604, vector_2688[i]);
    return gr::clamp_jump_velocity(reference, current_400);
}

// ============================================================ board_toolkit.rs filtered normal
// 82C013F0: the retained normal Board192 is replaced by this result every input phase.
inline V filtered_normal(const V& retained, const V& normal) {
    if (!(dot3(retained, normal) <= bits(0x3F6F5C29u))) return normal;
    V blended{};
    for (std::size_t i = 0; i < 4; ++i) blended[i] = std::fma(retained[i], bits(0x3F666666u), normal[i] * bits(0x3DCCCCCDu));
    const float squared = dot3(blended, blended);
    const float inverse = inverse_length_squared(squared, 2);
    const float length = squared == 0.f ? 0.f : squared * inverse;
    if (!(length > bits(0x358637BDu))) return V{};
    V out{};
    for (std::size_t i = 0; i < 4; ++i) out[i] = blended[i] * inverse;
    return out;
}

// ============================================================ board_reports.rs collect
// A board part against the static world or an attached body, enabled spy (row word 11
// bit 3: every board / skater body subscribes, board_step.rs contact_body) and a strictly
// positive normal impulse (word 20); at most 16, in row order. `body_of(id)` returns the
// body words of a solver id (board 0..6, the attached skater parts / targets), nullptr for
// the static world. DeckLab's rows omit the subscription bit (it changes no dynamics), so
// it is set on the observed copy as the wipeout owner does.
template <class BodyOf>
std::vector<feedback::BoardContactReport> board_contact_reports(const research::DeckLab::SolvedContacts& solved, BodyOf&& body_of) {
    std::vector<feedback::BoardContactReport> reports;
    const auto lanes = [](const std::array<std::uint32_t, 64>& w, std::size_t k) {
        return V{bits(w[k]), bits(w[k + 1]), bits(w[k + 2]), bits(w[k + 3])};
    };
    const auto body_v = [&](std::uint32_t id, std::size_t o) {
        const research::BodyWords* b = body_of(id);
        return b ? V{bits((*b)[o]), bits((*b)[o + 1]), bits((*b)[o + 2]), 0.f} : V{};
    };
    // ==== DMO physics ==== a pool body (a DMO) counts as the world: 82C07D20 takes a contact with any other assembly (groups 12 / 13 / 14
    // add collision flags 0x10000000 / 0x20000000: BoardContactReport::other_group, BoardGround::update)
    const auto pool = [&](std::uint32_t id) { return id >= solved.pool_base && id - solved.pool_base < solved.pool_bodies.size(); };
    // ==== living world ==== a pedestrian's skater capsule (the DeckLab's external capsules, group 11) is another entity's assembly as
    // well: 82C07D20 sets 0x8000000 for it and handles the record as a ground contact (82C080A8..82C080D4).
    const auto external = [&](std::uint32_t id) { return id >= solved.external_base && id - solved.external_base < solved.external_bodies.size(); };
    for (auto w : solved.rows) {
        w[11] |= 8u;
        if ((w[11] & 8u) == 0u || !(bits(w[20]) > 0.f)) continue;
        const std::uint32_t a = w[31], b = w[43];
        const bool a_board = a < 7, b_board = b < 7;
        const bool a_world = a == solved.world_id || pool(a) || external(a), b_world = b == solved.world_id || pool(b) || external(b);
        const bool a_attached = a >= solved.actor_base && a < solved.world_id, b_attached = b >= solved.actor_base && b < solved.world_id;
        std::size_t part{};
        bool is_a{};
        if (a_board && (b_world || b_attached)) { part = a; is_a = true; }
        else if (b_board && (a_world || a_attached)) { part = b; is_a = false; }
        else continue;
        if (reports.size() == 16) break;
        const V normal = lanes(w, 28), ap = lanes(w, 0), bp = lanes(w, 4), ac = body_v(a, 4), bc = body_v(b, 4);
        const float a_weight = bits(w[35]), b_weight = bits(w[39]);
        const float inverse_weight = 1.f / (b_weight + a_weight);
        feedback::BoardContactReport r;
        r.part = part;
        const float sign = is_a ? 1.f : -1.f;
        r.normal = {normal[0] * sign, normal[1] * sign, normal[2] * sign, 0.f};
        for (std::size_t i = 0; i < 3; ++i) r.position[i] = std::fma(ac[i] + ap[i], a_weight, (bc[i] + bp[i]) * b_weight) * inverse_weight;
        const V own = body_v(static_cast<std::uint32_t>(part), 8), other = body_v(is_a ? b : a, 8);
        r.relative_linear_velocity = {own[0] - other[0], own[1] - other[1], own[2] - other[2], 0.f};
        r.other_surface = static_cast<std::uint16_t>(is_a ? w[55] : w[55] >> 16);
        r.own_entity = is_a ? b_attached : a_attached; // the attached bodies are the rider's skeleton (82C07F38..7F4C)
        if (const std::uint32_t other_body = is_a ? b : a; pool(other_body) && other_body - solved.pool_base < solved.pool_groups.size())
            r.other_group = solved.pool_groups[other_body - solved.pool_base]; // ==== DMO physics ==== a DMO's group (12 / 14): 82C07D20's collision flags
        else if (external(other_body) && other_body - solved.external_base < solved.external_groups.size())
            r.other_group = solved.external_groups[other_body - solved.external_base]; // ==== living world ==== 11
        r.other_linear_velocity = other; // ==== DMO physics ==== 82D9C818 (the group-12 case)
        reports.push_back(r);
    }
    return reports;
}

// ============================================================ riding_outputs.rs (the viewer's slice)
struct RidingOutputs {
    feedback::BoardGround ground;       // CollisionInfo (82C07D20): wheel normal Ground96 / 80, overall normal Collision+32
    feedback::WheelLineState wheel_lines; // 82C079E0 (StartBoard's four wheel lines)
    WallProbe probe;                    // the sixth query
    V retained_normal_192{0.f, 1.f, 0.f, 0.f}; // SkateboardReset 82C05F50 clears 192..208, sets 196 = 1
    gr::WallRideSettings wall_ride;
    float maximum_ground_angle_degrees{}; // physics_reckoning MaxAllowedGroundNormalFromUp
    static RidingOutputs load(const anim::StockCollections& d) {
        RidingOutputs o;
        o.wall_ride = load_wall_ride_settings(d);
        o.maximum_ground_angle_degrees = d.real("physics_reckoning", "default", "MaxAllowedGroundNormalFromUp");
        return o;
    }
    // PrepareBoardToolkit 82C013F0 (Processed464 of this input); returns Processed576.
    V prepare_toolkit(const V& wheel_normal_464) {
        retained_normal_192 = filtered_normal(retained_normal_192, wheel_normal_464);
        return retained_normal_192;
    }
    // UpdatePostPhysics 82C07D20 + 82C082B8 + 82C08634 (riding_outputs.rs finish_post_physics).
    // alignment_active / alignment_flag_1044: the board's +0x20C0 bit 0x40 and +0x414 (BoardGround::update, the group-12 case).
    void finish_post_physics(const std::vector<feedback::BoardContactReport>& reports, const V& reckoning_up_1152,
                             const std::array<V, 7>& velocities, bool board_wiping_out, bool alignment_active = false,
                             bool alignment_flag_1044 = false) {
        ground.update(reports, wheel_lines, reckoning_up_1152, maximum_ground_angle_degrees, board_wiping_out, alignment_active,
                      alignment_flag_1044);
        ground.sample_velocities(velocities);
    }
    // Board 82C0D680: CollisionInfo and both probe records reset; 7692 (viewer-owned) and the
    // wheel angular drag preserved; the wall query's enable bit survives.
    void reset_for_teleport() {
        const auto drag = ground.wheel_angular_drag;
        const bool host_own = ground.host_own_entity_contacts;
        ground = feedback::BoardGround{};
        ground.wheel_angular_drag = drag;
        ground.host_own_entity_contacts = host_own; // HOST switch, not board state
        wheel_lines = feedback::WheelLineState{};
        probe.reset_results();
    }
    // Skateboard Reset 82C060B0 publishes [0, 1, 0, 0] to the retained toolkit normal.
    void reset_board_toolkit() { retained_normal_192 = {0.f, 1.f, 0.f, 0.f}; }
};

} // namespace skate3::viewer::reference::wallride
