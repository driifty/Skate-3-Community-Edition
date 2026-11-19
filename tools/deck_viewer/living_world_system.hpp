#pragma once
// ==== living world ==== The population around the player (research/LIVING_WORLD.md "Runtime"): TU3's
// LivingWorld::CensusMan rules over the district census and RAIN roads, with fixed pools of viewer extra actors (the
// viewer merges every extra actor at load: one slot per census recipe, the ambient AI skater slots and their boards).
//
// RECOVERED (research/LIVING_WORLD.md R1..R7): the census centre (the player shifted ahead along the velocity), the
// spawn / cull rings of livingworld_census_ranges blended by speed (826B7D60), one entity type evaluated per frame in
// rotation (EvaluateCensus 826B71F0) with at most 2 random tries and 1 spawn (826B9940 / 826B9B90), the initial fill
// (6000 tries / 600 spawns at 8..80 m), the cap int(region count x slider scale) under the random point (826B8A28),
// the weighted category then uniform entity pick, the pool caps (40 pedestrians, 24 vehicles), the pedestrian 8 m
// neighbour query, the Free Skate slider scale (826B7010: slider / 10 clamped 0..1, below 0.09 -> 0); pedestrians
// stepping or jumping out of the skater's way (SkaterAvoidanceNavModifier 82E2E538..82E2ED24: the closest point on the
// skater's velocity ray, jump vs step, the escape direction sectors, the livingworld_entity_animation clip lists) and
// knocked down by it (PedestrianColliding 8269DA00: fall, on the ground for a recovery time, get up); vehicles kinematic
// on RAIN at the road speed limit with TU3's acceleration (82C3FA08: ramp 0.2 per frame to a per-car 2..5 m/s^2, brake
// -v^2 / (2 (d - m)) inside v + m, stop inside m = 0.5 x length) for the vehicle ahead and the skater in the vision quad
// (82C40B70), one-way roads (origin pin -> destination pin, lane centre 82E139C8), random passage choice, culled at a dead
// end or beyond 110 m; ambient AI skaters at most 3, spawned once
// a second on a 60..90 m ring, unspawned beyond 120 m, on recorded lines, pushing below 0.97 x the recorded speed 30
// frames ahead (8246FA30), flips redrawn at random (ambient RandomSwap), joining a line within 4 m at a line's end
// (AdvanceAndBranch 8246D3C0 -> FindNewPath 8246C7F8); the clothing / paint colours drawn per spawn from the model's
// colour lists (82E34EB8 / 82C3CB30) and the opacity fade by camera distance (cLivingWorldPresEntity::Update 827C1188).
// HOST (not recovered yet): pedestrian targets (TU3 walks toward sidewalk / crosswalk / waypoint targets with a NavRig;
// here: wander walk / idle / turn and turn back at ledges), the skater-avoid attribute values (prediction time, radii,
// big-avoid speed, forward angle: their attribute hashes are not mapped), the contact radius and time down, the ground
// probe (TU3 batched line tests), the AI path cost (here: a random free line on the ring; at a line's end the nearest
// free line heading the same way, eased over 0.5 s) and its intent-driven physics
// (here: time playback of the line, with clips chosen from the line's events instead of the skater action graph), the
// lane change / parking decisions, the vision quad width, traffic lights (TU3: 4 global, 17 s cycle) and vehicle ground
// fit (TU3: 3 rays; here: the road curve's height).
#include "living_world.hpp"
#include "skate3/anim/abin.hpp"
#include "skate3/anim/animation_banks.hpp"
#include "skate3/anim/animation_frames.hpp"
#include "skate3/anim/pose_math.hpp"
#include "living_world_nav.hpp"
#include "npc_graph_skater.hpp"
#include "npc_intents.hpp"
#include "presentation_helpers.hpp"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <iostream>
#include <limits>
#include <random>
#include <sstream>
#include <type_traits>

namespace skate3::viewer::living_world {

inline std::string environment_text(const char* name) {
#ifdef _MSC_VER
    char* value = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&value, &size, name) != 0 || !value) return {};
    std::string out(value);
    std::free(value);
    return out;
#else
    const char* value = std::getenv(name);
    return value ? value : "";
#endif
}
// Capture diagnostics (HOST test placement and framing, not game behaviour), from SKATE3_LW_DIAG="key=value;...":
//   follow=ai|ped|car   the camera follows the AI skater doing a trick (else the first), the test pedestrian (else the
//                       first), the car braking for the skater (else the first);
//   ped_ahead=D, ped_side=S, ped_face=DEG
//                       one census pedestrian stands D m ahead of the moving skater, S m to its left (negative: right),
//                       facing DEG from the skater's travel; placed again once the skater has passed it;
//   stand_in=V, stand_in_heading=DEG
//                       the pedestrians react to a stand-in skater instead of the player: a point leaving the player's
//                       position at V m/s along world heading DEG (0 = +Z), back to the start once past the test
//                       pedestrian (a hidden run cannot steer the graph skater into one);
//   freeze=ai_air|ai_flip|ai_push|ai_grab|ped_avoid|ped_fall|ped_down|ped_getup|car_stop
//                       the population stops at the first such moment (for a still capture);
//   drive=1             with stand_in: the whole population (census centre, AI rings, vehicle vision) follows the stand-in
//                       instead of the player, as if the player skated that line; follow=drive puts the camera behind it;
//   events=1            prints LIVING_WORLD_EVENT lines whenever an actor appears above 25% opacity or vanishes from above
//                       it (a visible pop), with its camera distance and the reason (cull / unspawn / dead end / fade);
//   no_give_way=1       pedestrians neither give way to each other nor get separated (an A/B comparison);
//   no_avoid=1          pedestrians do not step or jump out of the skater's way (a skater collision test);
//   ped_toward=D        while the skater is stopped, a pedestrian walks at it from D m away (every 15 s, a new heading),
//                       to check that walkers go round a stopped skater; prints the closest approach.
//   leader_frame=skater the follow leader's ground root follows the recorded skater quaternion (the earlier HOST rule); the default is the
//                       recorded board orientation, X / Z negated on flag 0x01 (retail Node::GetMatrix 82453AD0 via 82453A58);
//   telemetry=PATH      (research/follow_mission_animation/12_VALIDATION_TEST_PLAN.md) appends one CSV row per AI skater
//                       update (position, speed, heading, line link / node / time, playback rate, state, clip, clip time,
//                       blend, flags, render dt) to PATH. Observation only: no behaviour changes, off by default.
struct Diagnostics {
    std::string follow, freeze, telemetry;
    bool leader_face = true; // leader_face=off: the facial joints stay rigid on the Head (the pre-L-48 look)
    bool leader_hands = true; // leader_hands=off: fingers stay rigid on the hand (the pre-L-48 look)
    bool leader_board_recorded = true; // leader_board=clip: the board follows the clip / graph pose instead of the recorded board quaternion (bisects the kickflip / heelflip board flip)
    bool leader_regular = true; // leader_regular=0: build the leader's graph GOOFY (the pre-L-42 behaviour, for comparison)
    bool leader_goofy = false; // leader_goofy=1: test the stance-agnostic push foot (starts with the wrong foot)
    bool leader_ambient = false; // leader_ambient=1: when the challenge ends the leader's character is released to the ambient AI pool (retail ConvertToAmbientSkater) instead of vanishing
    bool leader_graph = true; // leader_graph=off: no stock-graph pose for the leader's ground riding (the clip bridge only)
    bool leader_switch_clip = false; // leader_switch=clip: ride the retail switch-riding leaf R_SWITCH_RIDE_N_0_N on flag-0x01 ground nodes instead of the graph
    bool leader_frame_board = true; // retail 82453AD0; leader_frame=skater restores the recorded skater frame
    float ahead = 0.f, side = 0.f, face = 0.f, stand_in = 0.f, stand_in_heading = 0.f, toward = 0.f;
    bool drive = false, events = false, no_give_way = false, no_avoid = false;
    static Diagnostics from_environment() {
        Diagnostics d;
        std::istringstream in(environment_text("SKATE3_LW_DIAG"));
        for (std::string item; std::getline(in, item, ';');) {
            const auto eq = item.find('=');
            if (eq == std::string::npos) continue;
            const auto key = item.substr(0, eq), value = item.substr(eq + 1);
            if (key == "follow") d.follow = value;
            else if (key == "freeze") d.freeze = value;
            else if (key == "telemetry") d.telemetry = value;
            else if (key == "leader_goofy") d.leader_goofy = value == "1";
            else if (key == "leader_regular") d.leader_regular = value != "0";
            else if (key == "leader_board") d.leader_board_recorded = value != "clip";
            else if (key == "leader_hands") d.leader_hands = value != "off";
            else if (key == "leader_face") d.leader_face = value != "off";
            else if (key == "leader_ambient") d.leader_ambient = value == "1";
            else if (key == "leader_graph") d.leader_graph = value != "off";
            else if (key == "leader_switch") d.leader_switch_clip = value == "clip";
            else if (key == "leader_frame") d.leader_frame_board = value != "skater";
            else if (key == "ped_ahead") d.ahead = std::stof(value);
            else if (key == "ped_side") d.side = std::stof(value);
            else if (key == "ped_face") d.face = std::stof(value);
            else if (key == "stand_in") d.stand_in = std::stof(value);
            else if (key == "stand_in_heading") d.stand_in_heading = std::stof(value);
            else if (key == "drive") d.drive = value == "1";
            else if (key == "events") d.events = value == "1";
            else if (key == "no_give_way") d.no_give_way = value == "1";
            else if (key == "no_avoid") d.no_avoid = value == "1";
            else if (key == "ped_toward") d.toward = std::stof(value);
        }
        return d;
    }
};

struct Policy {
    // RECOVERED (livingworld_census_ranges, CensusMan): the pedestrian circles low (50, 60, 70, shift 0, 45 km/h) and high
    // (50, 80, 90, shift 20, 80 km/h), lerped by clamp((km/h - 45) / (80 - 45)) (826B7D60); the vehicle circles are equal
    // (80, 100, 110, shift 0), so vehicles use the skater's own position as their centre.
    float ped_spawn_min = 50.f, ped_spawn_max_slow = 60.f, ped_spawn_max_fast = 80.f;
    float ped_cull_slow = 70.f, ped_cull_fast = 90.f, centre_ahead_fast = 20.f, slow_kmh = 45.f, fast_kmh = 80.f;
    float vehicle_spawn_min = 80.f, vehicle_spawn_max = 100.f, vehicle_cull = 110.f;
    float initial_min = 8.f, initial_max = 80.f;
    int initial_tries = 6000, initial_spawns = 600;
    std::size_t pedestrian_cap = 40, vehicle_cap = 24, ambient_ai = 3;
    float neighbour = 8.f;
    float ai_spawn_min = 60.f, ai_spawn_max = 90.f, ai_unspawn = 120.f, ai_spawn_period = 1.f, ai_spawn_clear = 5.f;
    // RECOVERED (SkaterAvoidanceNavModifier::RecommendTarget 82E2E538): the skater counts within 10 m at 1 m/s or more.
    float avoid_consider = 10.f, avoid_min_speed = 1.f;
    // RECOVERED (Vehicle::UpdateAcceleration 82C3FA08, UpdateFrontVehicleParams 82C41120, livingworld_vehicle_characteristics
    // default): acceleration ramps 0.2 per frame up to a per-car default uniform in 2..5 m/s^2; stop margin 0.5 x length.
    float accel_min = 2.f, accel_max = 5.f, accel_ramp = 0.2f, gap_margin = 0.5f;
    // RECOVERED (PathController::Update 8246FA30, ai_skater default): push below 0.97 x the recorded speed 30 frames ahead
    // when the heading error is under 40 degrees.
    float push_ratio = 0.97f, push_heading_deg = 40.f;
    unsigned push_lookahead = 30;
    // RECOVERED (PathController::AdvanceAndBranch 8246D3C0 -> FindNewPath 8246C7F8, ai_skater default ...0DA11691): at
    // the line's last node the skater joins a line with a node within 4 m.
    float ai_join_radius = 4.f;
    // HOST stand-ins:
    float walk_min = 4.f, walk_max = 12.f, idle_min = 2.f, idle_max = 6.f, ledge_drop = 0.8f;
    float avoid_prediction = 2.f, avoid_outer = 2.f, avoid_inner = 1.f, avoid_big_speed = 8.f, avoid_forward_deg = 45.f;
    float contact_radius = 0.6f, recovery_time = 2.f;
    float vision_half_width = 1.3f, vision_min_distance = 2.f;
    float push_high_speed = 6.f, high_air = 0.6f, ai_blend = 0.15f;
    // RECOVERED (stock MotionGraph_OnBoard, research/follow_mission_animation/18_R0_EXTRACTION_RESULTS.md): the authored
    // PlayAnimation times of the riding tree (BTREE_RIDING 0.2 s), PushStart (B_PUSH_INTO 0.3 s) and PushEnd (B_PUSH_OUT 0.2 s).
    float ride_blend = 0.2f, push_into_blend = 0.3f, push_out_blend = 0.2f;
    // RECOVERED (NoRoadWanderTargetIterator::IncrementTarget 82E30F58, its pick sub_82E311A8, research/LIVING_WORLD.md
    // "Pedestrian navmesh"): a target 40 m ahead in a 90 deg fan of 5 steps, else 10 m in a 270 deg fan of 9 steps, else a
    // 3 m step ahead; accepted when it snaps to the mesh within 0.65 m, the mesh raycast to it is clear and its polygon class
    // is at most 1; re-targeted within 2 m of it (arrival radius) or after a path failure.
    float nav_far = 40.f, nav_far_fan = 90.f, nav_near = 10.f, nav_near_fan = 270.f, nav_step = 3.f, nav_arrive = 2.f, nav_snap = 0.65f;
    unsigned nav_far_steps = 5, nav_near_steps = 9;
    float nav_class_max = 1.001f;
    // HOST: the turn rate toward the next path corner, the corner radius and the chance to stand a while on arrival (the
    // NavRig's steering and TU3's wander idles are not ported).
    float nav_turn_deg = 150.f, nav_corner = 0.6f, nav_idle_chance = 0.25f;
    // RECOVERED (Pedestrian::EvaluateNavModifiers 82E37518, GeneralNavModifier 82E2D3F8..82E2DFB8): pedestrians within 4 m;
    // ResolveRulesOfTheRoad 82E2D7B8 ignores one slower than 0.5 m/s or behind, gives way (stops) on crossing predicted paths,
    // turns an oncoming one (head-on within 3 deg, or paths missing by less than 1 m) aside: HandleBurdened_Oncoming 82E2DFB8
    // re-targets 3 m along the heading turned 51 deg. INFERRED: which of two crossing walkers yields (here the one with the
    // other on its right) and the turn side (right). HOST: the prediction time (mPredictTime not traced), the 0.5 m stand,
    // the 1.5 s cool-down, the walk speed estimate, and the separation of touching pedestrians (TU3: physics contacts).
    float give_way_range = 4.f, give_way_min_speed = 0.5f, give_way_predict = 2.f, oncoming_miss = 1.f, oncoming_deg = 3.f;
    float oncoming_turn_deg = 51.f, oncoming_step = 3.f, give_way_stand = 0.5f, give_way_cooldown = 1.5f, walk_speed = 1.4f, separation = 0.5f;
    float follow_gap = 1.2f; // HOST: a walker this close behind another going the same way stands (TU3: following chains)
    // PickBestPath's cost is not recovered: the nearest node of a free line heading the same way with this much left,
    // not ending where the current one ends (duplicate recordings); the pose eases over the blend (TU3 steers onto it).
    float ai_join_remaining = 2.f, ai_join_blend = 0.5f;
};
// Free Play sliders (0..10, on / off); RECOVERED defaults 1.0, 1.0, on (sub_824FAB90, research/LIVING_WORLD.md R3.7).
struct Settings { int traffic = 10, pedestrians = 10; bool ai_skaters = true; };
// Height of the first surface below (x, y, z), searching `depth` metres down; nullopt when there is none.
using GroundProbe = std::function<std::optional<float>(float x, float y, float z, float depth)>;
// Distance to the first collision surface from `from` along the unit `direction` within `length`; nullopt when clear.
using RayProbe = std::function<std::optional<float>(const std::array<float, 3>& from, const std::array<float, 3>& direction, float length)>;

inline std::string archetype_of(std::string_view recipe) {
    const auto name = lower(recipe);
    if (name.find("bum") != std::string::npos) return "BUM";
    if (name.starts_with("female")) return "FEM";
    return "NPC";
}
inline Mat4 yaw_matrix(float heading, float x, float y, float z) {
    const float c = std::cos(heading), s = std::sin(heading);
    return {c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, x, y, z, 1};
}
// The Free Skate slider as the CensusMan scale (826B7010): slider / 10 clamped to 0..1; values below 0.09 are 0.
inline float slider_scale(int slider) {
    const float v = std::clamp(static_cast<float>(slider) / 10.f, 0.f, 1.f);
    return v < 0.09f ? 0.f : v;
}

class System {
public:
    System(Policy policy, const Census* census, const Roads* roads, const std::filesystem::path& pedestrian_dir,
           const std::filesystem::path& vehicle_dir, const std::vector<std::filesystem::path>& ai_skaters, const std::filesystem::path& board,
           const std::vector<std::filesystem::path>& called = {}, const std::filesystem::path& leader = {})
        : policy_(policy), census_(census), roads_(roads) {
        if (census_) {
            for (const auto& recipe : census_->recipes(false)) {
                const auto model = pedestrian_dir / (recipe + ".s3skater");
                if (std::filesystem::exists(model) && peds_.size() < policy.pedestrian_cap) {
                    peds_.push_back({recipe, model});
                    peds_.back().look.model = census_->look(recipe);
                    // The recipe's LOD 2 (livingworld recipes `<lod idx=0|2>`, tools/livingworld/convert_peds.py <recipe>.lod2.s3skater).
                    if (const auto lod2 = pedestrian_dir / (recipe + ".lod2.s3skater"); std::filesystem::exists(lod2)) peds_.back().lod2_model = lod2;
                }
            }
            if (roads_)
                for (const auto& recipe : census_->recipes(true)) {
                    const auto model = vehicle_dir / (recipe + ".s3skater");
                    if (std::filesystem::exists(model) && cars_.size() < policy.vehicle_cap) { cars_.push_back({recipe, model}); cars_.back().look.model = census_->look(recipe); }
                }
        }
        if (std::filesystem::exists(board))
            for (std::size_t k = 0; k < policy.ambient_ai && k < ai_skaters.size(); ++k) ais_.push_back({ai_skaters[k], board});
        // Call Skater: up to 3 reserved recipes (the living-world SkateWith slots, TU3 LivingMan+8). The ambient spawn pass
        // (AISkaterManager::UpdateAmbientSkatersSpawning 8245C548) accepts a slot recipe even with the Free Play AI option off.
        if (std::filesystem::exists(board))
            for (std::size_t k = 0; k < called.size() && k < 3; ++k) { AiSlot slot{called[k], board}; slot.reserved = true; ais_.push_back(std::move(slot)); }
        // ==== missions ==== the follow-the-leader host character: a reserved slot that only start_leader places.
        if (std::filesystem::exists(board) && !leader.empty()) { AiSlot slot{leader, board}; slot.reserved = slot.leader = slot.was_leader = true; ais_.push_back(std::move(slot)); }
    }
    // ==== missions ==== follow the leader. The leader rides `route` (challenge AI lines, challenge_ai_lines.hpp) link by
    // link from the head; at the last link's end it holds. False without a leader slot or skater bank.
    bool start_leader(std::vector<const AiPath*> route, std::optional<std::array<float,16>> authored_spawn = std::nullopt) {
        for (auto& slot : ais_) if (slot.was_leader && !slot.leader) { slot.active = false; slot.leader = slot.reserved = true; } // back from the ambient pool
        AiSlot* a = leader_slot();
        if (!a || !skater_bank_ || route.empty()) return false;
        ensure_leader_graph();
        leader_route_ = std::move(route);
        place_leader(*a, 0);
        a->actor.base_mirror = leader_is_regular(); // the clip bank is goofy-authored; Reda is a regular rider (doc 22 sec. 9): clip-bridge poses are mirrored, the graph pose has its own mirrored base
        if (authored_spawn) {
            // SpawnAIAtLocation / RepositionAI places Reda at StartLocation position slot 1 for the retail countdown.
            // StartPath then hands that actor to the recorded line; the host eases that transition through the same
            // join path used when AI lines connect, instead of snapping to node 0 on the first unpinned update.
            // The authored matrix and countdown are RECOVERED; this 0.5 s presentation blend is INFERRED.
            a->actor.world = *authored_spawn;
            a->join_p = {(*authored_spawn)[12], (*authored_spawn)[13], (*authored_spawn)[14]};
            a->join_q = helpers::rotation_of(*authored_spawn);
            a->join_time = 0.f;
            const auto& m = *authored_spawn;
            const auto s0 = sample_path(*a->line, 0.f);
            const Mat4 sk = pose_matrix(s0.skater, s0.position), bd = pose_matrix(s0.board, s0.position);
            std::cout << "MISSION_LEADER spawn axes: slot X " << m[0] << ',' << m[2] << " Z " << m[8] << ',' << m[10]
                      << " | route skater Z " << sk[8] << ',' << sk[10] << " board Z " << bd[8] << ',' << bd[10]
                      << " flags " << int(a->line->nodes.front().flags) << std::endl;
        }
        return true;
    }
    // ResetAILinesOnBail / ResetAILinesOnPlayerUseSessionMarker (challenge_local_data): the leader goes back to the start
    // of the line it is on (PROVISIONAL: which point TU3 resets the line to is not recovered).
    void reset_leader() { if (AiSlot* a = leader_slot(); a && a->active) place_leader(*a, leader_link_); }
    // Follow rubber banding (PathController UpdateRubberBanding 0x824bfa00 / CalculateRubberBandingForFollow 0x824bf6f8 /
    // AdjustDesiredSpeed 0x824bfb80; the Skate 2 rewrite's path_controller.rs, INFERRED for Skate 3): s = 0 inside `min`,
    // (d - min) / (max - min) up to 1 at `max`, negative when the follower is behind the leader's push direction, and the
    // wipeout floor while the follower wipes out; the leader's speed is desired * (1 + scale * s). The values are
    // RECOVERED from the user's db.big (ai_skater / default: 0.125, 5 m, 15 m, -1). HOST: the line plays back that much
    // faster or slower (the leader is not a physical skater here).
    struct RubberBand { float scale = 0.f, min = 0.f, max = 0.f, wipeout = 0.f; };
    void set_leader_rubber_band(RubberBand band) { leader_band_ = band; }
    // ai_skater / default values the controller rules read (npc_intents.hpp); defaults are the shipped values until db.big is read.
    void set_leader_attributes(const npc_intents::AiSkaterAttributes& a) { attrs_ = a; }
    // The character record's natural stance (GetCACSettings 82590B50; read by main.cpp from the retail roster). Call before start_leader.
    void set_leader_regular(bool regular) { leader_regular_data_ = regular; }
    void set_leader_follower(const std::array<float, 3>& follower, bool wiping_out) { leader_follower_ = follower; leader_follower_wiping_ = wiping_out; }
    float leader_rate() const { return leader_rate_; }
    // The scorable names of the leader's line tricks (challenge_ai_lines.hpp load_scorables), so it pops the recorded
    // trick instead of the ambient random swap.
    void set_leader_trick_names(std::unordered_map<int, std::string> names) {
        leader_trick_names_ = std::move(names);
#pragma warning(suppress : 4996)
        if (skater_bank_ && std::getenv("SKATE3_LIST_FLIP_CLIPS")) // HOST diagnostic: the bank's flip clip names
            for (const auto n : skater_bank_->clip_names()) {
                std::string u(n); for (auto& c : u) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                if (u.find("FLIP") != std::string::npos || u.find("SHUV") != std::string::npos || u.rfind("OLLIE", 0) == 0) std::cout << "BANK_CLIP " << n << '\n';
            }
    }
    std::size_t leader_exact_pops() const { return leader_exact_pops_; }
    template <class Viewer>
    void configure_leader_helpers(Viewer& viewer, const std::vector<anim::Sqt>& bind,
                                  const std::array<std::size_t, helpers::SlotCount>& slots,
                                  const std::array<std::string, helpers::SlotCount>& parent_names,
                                  const helpers::TwistRatios& ratios) {
        AiSlot* a = leader_slot();
        if (!a || !skater_bank_) return;
        LeaderHelperRig rig; rig.bind = bind; rig.slots = slots; rig.ratios = ratios;
        rig.driver_bone.fill(-1); rig.parent_bone.fill(-1); rig.skin_joint.fill(-1);
        const auto joint_names = viewer.extra_actor_joint_names(a->actor.instance);
        for (std::size_t k = 0; k < helpers::SlotCount; ++k) {
            rig.driver_bone[k] = bone_index(*skater_bank_, helpers::kSlotNames[k]);
            rig.parent_bone[k] = parent_names[k].empty() ? -1 : bone_index(*skater_bank_, parent_names[k]);
            for (std::size_t j = 0; j < joint_names.size(); ++j)
                if (lower(joint_names[j]) == lower(helpers::kSlotNames[k])) { rig.skin_joint[k] = static_cast<int>(j); break; }
        }
        std::size_t mapped = 0;
        for (const int j : rig.skin_joint) mapped += j >= 0 ? 1u : 0u;
        leader_helpers_ = std::move(rig);
        std::cout << "MISSION_LEADER presentation helpers " << mapped << "/" << helpers::SlotCount
                  << " skin joints; TU3 twist/helper pass 82474A80 enabled\n";
    }
    // The stock Action/Motion graphs for the leader's ground riding (npc_graph_skater.hpp; research/follow_mission_animation/13 R1/R2).
    // `asset_root` holds private/stock/data/{anim,state}; `game_data` holds big/db.big. Loaded lazily by start_leader.
    void set_leader_graph_assets(const std::filesystem::path& asset_root, const std::filesystem::path& game_data) { graph_assets_ = asset_root; graph_data_ = game_data; }
    // Challenge over. Retail ConvertToAmbientSkater keeps the skater riding as an ambient AI; with leader_ambient=1 the slot stops being the
    // leader and goes back to the ambient pool (the ambient spawner may place it on a living-world line later; the challenge line it was on is
    // never kept, its owner is destroyed with the mission). Default: it is simply removed (PROVISIONAL until play-tested).
    void stop_leader() {
        if (AiSlot* a = leader_slot()) {
            a->active = false; a->gone = diag_.leader_ambient ? "converted to ambient" : "challenge over";
            if (diag_.leader_ambient) { a->leader = false; a->reserved = false; a->line = nullptr; a->pinned = false; }
        }
        leader_route_.clear();
    }
    std::optional<std::array<float, 3>> leader_position() const {
        for (const auto& a : ais_) if (a.leader && a.active) return std::array<float, 3>{a.actor.world[12], a.actor.world[13], a.actor.world[14]};
        return std::nullopt;
    }
    bool leader_finished() const { for (const auto& a : ais_) if (a.leader && a.active) return a.at_end; return false; }
    void pin_leader() { if (AiSlot* a = leader_slot(); a && a->active) a->pinned = true; }
    void unpin_leader() { if (AiSlot* a = leader_slot(); a && a->active) a->pinned = false; }
    std::size_t leader_link() const { return leader_link_; }
    // Distance from `p` to the nearest active AI skater (the leader included), nullopt with none out.
    std::optional<float> nearest_ai_distance(const std::array<float, 3>& p) const {
        std::optional<float> best;
        for (const auto& a : ais_) {
            if (!a.active) continue;
            const float dx = a.actor.world[12] - p[0], dy = a.actor.world[13] - p[1], dz = a.actor.world[14] - p[2], d = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (!best || d < *best) best = d;
        }
        return best;
    }
    // Extra actor bundles in instance order (append to ViewerOptions::extra_actor_models; remember the first index).
    std::vector<std::filesystem::path> models() const {
        std::vector<std::filesystem::path> out;
        for (const auto& p : peds_) {
            out.push_back(p.model);
            if (!p.lod2_model.empty()) out.push_back(p.lod2_model);
        }
        for (const auto& c : cars_) out.push_back(c.model);
        for (const auto& a : ais_) { out.push_back(a.model); out.push_back(a.board); }
        for (const auto& c : signups_) out.push_back(c.model);
        return out;
    }
    // ==== challenge sign-up characters ==== (research/CHALLENGE_SIGNUP_CHARACTERS.md) the pros / hosts who stand at a challenge's
    // locator (Sk8::Challenge::tGlobalSpawnCharacterInfo, cChallengeCharacterManager). Call before models() / bind().
    // `spawn`: the locator matrix (X, Y, Z axes and position as Mat4 columns 0..3); `anim_set`: the entity's livingworld_entity_animation
    // (marquee, marquee_board, marquee_horn, marquee_photographer); `on_start`: 0 Remove, 1 Keep, 2 AlternateLocation.
    void add_signup_character(std::string challenge, std::string entity, std::string anim_set, int on_start, std::filesystem::path model, const Mat4& spawn,
                              int model_category = 0, bool free = false) {
        SignupSlot c;
        c.free = free; // ==== Anywhere photos ==== shown by `available` alone (the running challenge's photographer)
        c.box = model_category == 1 ? 100.f : 90.f; // GenerateLivingWorldSpawnActivityBBox: + 10 m (821963E4) for model category 1
        c.challenge = std::move(challenge); c.entity = std::move(entity); c.anim_set = std::move(anim_set); c.on_start = on_start;
        c.model = std::move(model); c.spawn = spawn;
        signups_.push_back(std::move(c));
    }
    std::size_t signup_characters() const { return signups_.size(); }
    // ==== Anywhere photos ==== put a character (by its challenge tag) at a new spot; it re-spawns there on the next update.
    void move_signup(const std::string& challenge, const Mat4& spawn) {
        for (auto& c : signups_) if (c.challenge == challenge) { c.spawn = spawn; c.active = false; }
    }
    std::size_t signup_characters_shown() const { std::size_t n = 0; for (const auto& c : signups_) n += c.active ? 1 : 0; return n; }
    // One update. `available`: the challenge is available in the career (cChallengeCharacterManager::ReevaluateActivityPrereqs 82553DD0 keeps
    // the characters of activities whose prerequisites are met); `running`: the challenge being played ("" when none).
    // RECOVERED (TU3): GenerateLivingWorldSpawnActivityBBox 82554698 gives each character a cube of +-max(pedestrian census cull distances)
    // = +-90 m around its locator (+10 m for model category 1); IsAllowedToSpawnWithCurrentChallengeState 82556A68: while its own challenge
    // runs an OnStart 0 (Remove) character is not allowed; RunMainActivity 82556B38 flags OnStart 1 (Keep) characters to stay.
    // PROVISIONAL: OnStart 2 (AlternateLocation) characters leave while their challenge runs (the alternate locator is empty in every record).
    // marquee.xml / Photographer.xml: DisableNavigation + LockToCurrentPosition, Motion.Default.Idle plays IdleBasicCyc (a remapped variant).
    template <class Available, class Ground>
    // `others_allowed`: the running challenge lets the other challenges' characters stand (its local-data Bool 16E7E79B28332502 is false:
    // IsAllowedToSpawnWithCurrentChallengeState 82556A68, RECOVERED; only the Own the Spot challenges); ignored while none runs.
    void update_signups(float dt, const std::array<float, 3>& player, const Available& available, const std::string& running, const Ground& ground,
                        bool others_allowed = false) {
        if (!ped_bank_) return;
        for (auto& c : signups_) {
            const float dx = player[0] - c.spawn[12], dy = player[1] - c.spawn[13], dz = player[2] - c.spawn[14];
            const float box = c.box;
            bool want = std::abs(dx) <= box && std::abs(dy) <= box && std::abs(dz) <= box && available(c.challenge);
            if (!c.free && want && !running.empty() && running == c.challenge && c.on_start != 1) want = false;
            if (!c.free && want && !running.empty() && running != c.challenge && !others_allowed) want = false;
            if (want && !c.active) {
                const auto idles = signup_idles(c.anim_set);
                std::vector<std::string> have;
                for (const auto& n : idles) if (ped_bank_->has_clip(n)) have.push_back(n);
                if (have.empty()) { if (!c.warned) { c.warned = true; std::cout << "SIGNUP_CHARACTER " << c.entity << " (" << c.challenge << "): no idle clip for " << c.anim_set << '\n'; } continue; }
                c.actor.world = c.spawn;
                // Feet on the ground as the ambient pedestrians (update_pedestrian: ground probe from 0.5 m above, 1.5 m deep); the locator
                // can sit a little above it (playtest 2: "slightly floating").
                c.actor.world[13] = ground(c.spawn[12], c.spawn[13] + 0.5f, c.spawn[14], 1.5f).value_or(c.spawn[13]);
                c.actor.play(*ped_bank_, have[std::min(have.size() - 1, static_cast<std::size_t>(uniform(0.f, static_cast<float>(have.size()))))], uniform(0.f, 1.f), true, false, 0.f);
                c.active = true;
                c.fade = 0.f;
            } else if (!want && c.active) c.active = false;
            if (!c.active) continue;
            c.fade = std::min(1.f, c.fade + dt);
            c.actor.advance_in_place(dt); // LockToCurrentPosition: no root motion (playtest 2: applying and cancelling it each tick looked jittery)
        }
    }
    // ==== scoring ==== Groups with an active entity under the deck this tick: bit 0 pedestrians, 1 vehicles, 2 AI skaters
    // (the Score2 over-context groups, research/SCORING_SPEC_SCORE2.md 3.11). PROVISIONAL shapes: TU3 tests the vehicle's
    // damped-COM local box and pedestrian capsules (S2 rewrite); here a pedestrian / skater is a 0.6 m radius column up to
    // 3 m above its feet and a vehicle its body length x 2.2 m footprint up to 4 m above its origin.
    std::uint8_t entities_under(const std::array<float, 3>& deck) const {
        std::uint8_t mask = 0;
        const auto column = [&](const Mat4& w) {
            const float dx = deck[0] - w[12], dz = deck[2] - w[14], dy = deck[1] - w[13];
            return dx * dx + dz * dz < 0.36f && dy > 0.f && dy < 3.f;
        };
        for (const auto& p : peds_) if (p.active && column(p.actor.world)) mask |= 1u;
        for (const auto& a : ais_) if (a.active && column(a.actor.world)) mask |= 4u;
        for (const auto& c : cars_) {
            if (!c.active) continue;
            const auto& w = c.vehicle.world;
            const float dx = deck[0] - w[12], dy = deck[1] - w[13], dz = deck[2] - w[14];
            const float side = dx * w[0] + dy * w[1] + dz * w[2], along = dx * w[8] + dy * w[9] + dz * w[10];
            if (std::abs(side) < 1.1f && std::abs(along) < c.vehicle.length * 0.5f && dy > 0.f && dy < 4.f) mask |= 2u;
        }
        return mask;
    }
    template <class Viewer>
    void bind(Viewer& viewer, std::size_t first, const ClipBank* pedestrian_bank, const ClipBank* skater_bank, const AiPaths* lines) {
        ped_bank_ = pedestrian_bank;
        skater_bank_ = skater_bank;
        lines_ = lines;
        if (ped_bank_) {
            std::size_t k = 0;
            for (const char* name : {"Hips", "Neck", "RightArm", "RightForeArm", "LeftArm", "LeftForeArm"}) collision_bones_[k++] = bone_index(*ped_bank_, name);
        }
        std::size_t i = first;
        for (auto& p : peds_) {
            p.actor.instance = i++;
            if (!p.lod2_model.empty()) p.lod2_instance = i++;
            if (ped_bank_)
                p.actor.binding = Binding::make(*ped_bank_, viewer.extra_actor_joint_names(p.actor.instance), viewer.extra_actor_joint_parents(p.actor.instance),
                                                viewer.extra_actor_inverse_bind(p.actor.instance), "PEDESTRIAN_RIG_TPOSE", "Hips");
            // The LOD 2 bundle is posed from the same bank pose through its own binding (its own inverse binds); a bundle whose joint
            // table differs from LOD 0's is never drawn (HOST: female_business_2-like conversion quirks).
            if (p.lod2_instance && ped_bank_ && viewer.extra_actor_joint_names(*p.lod2_instance) == viewer.extra_actor_joint_names(p.actor.instance))
                p.lod2_binding = Binding::make(*ped_bank_, viewer.extra_actor_joint_names(*p.lod2_instance), viewer.extra_actor_joint_parents(*p.lod2_instance),
                                               viewer.extra_actor_inverse_bind(*p.lod2_instance), "PEDESTRIAN_RIG_TPOSE", "Hips");
            else p.lod2_usable = false;
            p.archetype = archetype_of(p.recipe);
        }
        for (auto& c : cars_) {
            c.vehicle.instance = i++;
            c.vehicle.bind(viewer.extra_actor_joint_names(c.vehicle.instance), viewer.extra_actor_inverse_bind(c.vehicle.instance));
        }
        for (auto& a : ais_) {
            a.actor.instance = i++;
            const auto board = i++;
            if (skater_bank_) {
                a.joint_names = viewer.extra_actor_joint_names(a.actor.instance);
                a.actor.binding = Binding::make(*skater_bank_, viewer.extra_actor_joint_names(a.actor.instance), viewer.extra_actor_joint_parents(a.actor.instance),
                                                viewer.extra_actor_inverse_bind(a.actor.instance), "RIG_TPOSE", "Hips", a.leader);
                a.actor.attachment = Pedestrian::Attachment{board, viewer.extra_actor_joint_names(board).size(), bone_index(*skater_bank_, "SKATEBOARD_ROOT")};
            }
        }
        // The pros' bundles are skinned to the skater rig: only the body bones both rigs share (the skater bank's names, or the 25 below) follow
        // the pedestrian clips; the pedestrian rig's twist / finger / face / prop bones would pull the model's joints of the same names out
        // of its bind (user playtest 2026-11-10: pinched shoulders and wrists). Face joints ride the head as on the follow leader.
        static const std::vector<std::string> shared_body = {"Trajectory", "Hips", "Spine", "Spine1", "Spine2", "Spine3", "Neck", "Neck1", "Head",
            "LeftShoulder", "LeftArm", "LeftForeArm", "LeftHand", "RightShoulder", "RightArm", "RightForeArm", "RightHand",
            "LeftUpLeg", "LeftLeg", "LeftFoot", "LeftToeBase", "RightUpLeg", "RightLeg", "RightFoot", "RightToeBase"};
        for (auto& c : signups_) {
            c.actor.instance = i++;
            if (ped_bank_)
                c.actor.binding = Binding::make(*ped_bank_, viewer.extra_actor_joint_names(c.actor.instance), viewer.extra_actor_joint_parents(c.actor.instance),
                                                viewer.extra_actor_inverse_bind(c.actor.instance), "PEDESTRIAN_RIG_TPOSE", "Hips", true, &shared_body);
        }
        if (skater_bank_) { // the pops the bank has (each needs its LOW / HIGH ground and air halves)
            const auto has_pop = [&](const std::string& base) {
                for (const char* part : {"_LOW_G", "_LOW_A", "_HIGH_G", "_HIGH_A"}) if (!skater_bank_->has_clip(base + part)) return false;
                return true;
            };
            for (const char* base : {"KICKFLIP_IN", "HEELFLIP_IN", "POPSHUVIT", "FSPOPSHUVIT_D", "VARIALKICKFLIP", "VARIALHEELFLIP_D",
                                     "INWARDHEELFLIP", "HARDFLIP", "360POPSHUVIT", "FS360POPSHUVIT", "360FLIP_D", "360INWARDHEELFLIP"}) {
                if (has_pop(base)) flips_.emplace_back(base);
                if (has_pop(std::string("N_") + base)) nollie_flips_.push_back(std::string("N_") + base);
            }
            if (has_pop("OLLIE")) ollie_ = "OLLIE";
            for (const char* base : {"NOLLIE", "N_OLLIE"}) if (nollie_.empty() && has_pop(base)) nollie_ = base;
        }
    }

    void update(float dt, const std::array<float, 3>& real_player, const std::array<float, 3>& real_velocity, const Settings& settings, const GroundProbe& ground) {
        if (dt <= 0.f || frozen_) return;
        auto player = real_player;
        auto velocity = real_velocity;
        auto skater = player;
        auto skater_velocity = velocity;
        if (diag_.stand_in > 0.f) stand_in(dt, real_player, skater, skater_velocity);
        if (diag_.drive && diag_.stand_in > 0.f) { player = skater; velocity = skater_velocity; drive_ = skater; drive_velocity_ = skater_velocity; }
        // The census centre: the player shifted ahead along the velocity, rings blended by speed (826B7D60).
        // 826B7570 vmsum3fp128: the 3D speed (and 826B76C4 shifts the centre along the 3D direction, y included).
        const float speed = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1] + velocity[2] * velocity[2]);
        const float fast = std::clamp((speed * 3.6f - policy_.slow_kmh) / (policy_.fast_kmh - policy_.slow_kmh), 0.f, 1.f);
        vehicle_centre_ = player;
        speed_kmh_ = speed * 3.6f; // the opacity distance's speed (INFERRED: the local skater's; every University model's two records have speed 0)
        // The spawn fade: +1/30 per presentation update (INFERRED 30 Hz: one second).
        for (auto& p : peds_) p.look.spawn_fade = std::min(1.f, p.look.spawn_fade + dt);
        for (auto& c : cars_) c.look.spawn_fade = std::min(1.f, c.look.spawn_fade + dt);
        centre_ = player;
        if (speed > 0.f) for (int k = 0; k < 3; ++k) centre_[k] += velocity[k] / speed * policy_.centre_ahead_fast * fast;
        const float ped_max = policy_.ped_spawn_max_slow + (policy_.ped_spawn_max_fast - policy_.ped_spawn_max_slow) * fast;
        const float ped_cull = policy_.ped_cull_slow + (policy_.ped_cull_fast - policy_.ped_cull_slow) * fast;
        const float ped_scale = slider_scale(settings.pedestrians), car_scale = slider_scale(settings.traffic);
        if (!filled_) { // the initial fill
            filled_ = true;
            int spawned = 0;
            for (int t = 0; t < policy_.initial_tries && spawned < policy_.initial_spawns; ++t) {
                if (try_pedestrian(policy_.initial_min, policy_.initial_max, ped_scale, ground)) ++spawned;
                if (try_vehicle(policy_.initial_min, policy_.initial_max, car_scale)) ++spawned;
            }
        }
        // One entity type per frame in rotation over four (pedestrians, vehicles, two not ported), 2 tries, 1 spawn.
        const auto turn = frame_++ % 4;
        // 826BA990..9B0: the census cull removes an entity when its 3D distance^2 - cull^2 >= 0.
        for (auto& p : peds_) if (p.active && (distance3_squared(p.actor.world, centre_) >= ped_cull * ped_cull || ped_scale == 0.f)) { p.active = false; p.gone = "census cull"; }
        for (auto& c : cars_) if (c.active && (distance3_squared(c.vehicle.world, vehicle_centre_) >= policy_.vehicle_cull * policy_.vehicle_cull || car_scale == 0.f)) { c.active = false; c.gone = "census cull"; }
        if (turn == 0) for (int t = 0; t < 2; ++t) if (try_pedestrian(policy_.ped_spawn_min, ped_max, ped_scale, ground)) break;
        if (turn == 1) for (int t = 0; t < 2; ++t) if (try_vehicle(policy_.vehicle_spawn_min, policy_.vehicle_spawn_max, car_scale)) break;
        if (diag_.ahead > 0.f) place_test_pedestrian(skater, skater_velocity, ground);
        if (diag_.toward > 0.f) send_test_pedestrian(skater, skater_velocity);
        for (auto& p : peds_) if (p.active) update_pedestrian(p, dt, ground, skater, skater_velocity);
        if (nav_ && !diag_.no_give_way) separate();
        for (auto& c : cars_) {
            if (!c.active) continue;
            const std::array<float, 3> before{c.vehicle.world[12], c.vehicle.world[13], c.vehicle.world[14]};
            const auto road_before = c.road;
            update_vehicle(c, dt, player);
            const float jump = std::hypot(c.vehicle.world[12] - before[0], c.vehicle.world[13] - before[1], c.vehicle.world[14] - before[2]);
            if (diag_.events && c.active && jump > 3.f) // diagnostics: a vehicle moving more than 3 m in one update
                std::cout << "LIVING_WORLD_EVENT frame " << frame_ << " vehicle " << c.recipe << " jumped " << jump << " m (road " << road_before << " -> " << c.road << ")\n";
            if (diag_.events && c.road != road_before) ++road_changes_;
        }
        // The ambient AI passes measure from the camera (UpdateAmbientSkatersSpawning 8245C548 / unspawn 8245D520: the camera
        // or stream focus); the last posed camera, else the player. The 5 m spawn rejection is from the human skater.
        update_ai(dt, eye_ && !diag_.drive ? *eye_ : player, player, settings);
        if (diag_.events && frame_ % 30 == 0) // diagnostics: an AI skater under or far above the collision ground
            for (const auto& a : ais_) {
                if (!a.active || a.airborne) continue;
                const auto& w = a.actor.world;
                const auto y = ground(w[12], w[13] + 2.f, w[14], 6.f);
                if (!y || std::abs(w[13] - *y - 0.95f) > 0.5f) // line nodes ride about 0.95 m above the ground (median, University)
                    std::cout << "LIVING_WORLD_EVENT frame " << frame_ << " ai_skater " << a.model.stem().string() << " off the ground: line y " << w[13]
                              << " ground " << (y ? std::to_string(*y) : std::string("none within 4 m below")) << '\n';
            }
        if (diag_.events) { // diagnostics: pedestrian pairs overlapping (closer than 0.35 m) after this update
            for (std::size_t i = 0; i < peds_.size(); ++i)
                for (std::size_t j = i + 1; j < peds_.size(); ++j)
                    if (peds_[i].active && peds_[j].active &&
                        std::hypot(peds_[i].actor.world[12] - peds_[j].actor.world[12], peds_[i].actor.world[14] - peds_[j].actor.world[14]) < 0.35f &&
                        std::abs(peds_[i].actor.world[13] - peds_[j].actor.world[13]) < 1.f) ++overlap_updates_;
        }
        if (diag_.events && frame_ % 600 == 0) std::cout << "LIVING_WORLD_EVENT frame " << frame_ << " pedestrian overlap pair-updates " << overlap_updates_ << ", vehicle road changes so far " << road_changes_
                                                         << ", pedestrian steps off the navmesh " << nav_off_mesh_ << ", give-way stands " << give_ways_
                                                         << ", turn-asides " << turn_asides_ << ", separations " << separations_ << " (walk/walk "
                                                         << separations_by_state_[0] << ", walk/stand " << separations_by_state_[1] << ", stand/stand "
                                                         << separations_by_state_[2] << ")\n";
        if (diag_.events && frame_ % 30 == 0) // diagnostics: pedestrian tracks (x z mode) to plot over the navmesh
            for (std::size_t k = 0; k < peds_.size(); ++k)
                if (peds_[k].active) std::cout << "LIVING_WORLD_PED " << frame_ << ' ' << k << ' ' << peds_[k].actor.world[12] << ' ' << peds_[k].actor.world[14]
                                               << ' ' << static_cast<int>(peds_[k].mode) << '\n';
        if (!diag_.freeze.empty() && freeze_moment()) {
            frozen_ = true;
            std::cout << "LIVING_WORLD_DIAG frozen at " << diag_.freeze << " (player " << player[0] << ',' << player[1] << ',' << player[2] << ')';
            if (const auto view = follow_view()) std::cout << " camera target " << (*view)[3] << ',' << (*view)[4] << ',' << (*view)[5];
            std::cout << '\n';
        }
    }
    template <class Viewer>
    void pose(Viewer& viewer) const {
        if (const auto view = follow_view()) {
            auto camera = viewer.camera();
            using V = std::remove_cvref_t<decltype(camera.position)>;
            camera.position = V{(*view)[0], (*view)[1], (*view)[2]};
            camera.look_at(V{(*view)[3], (*view)[4], (*view)[5]});
            viewer.set_camera(camera);
        }
        // cLivingWorldPresEntity::Update 827C1188: opacity = min(the distance fade from the camera, the spawn fade), the
        // shader's i_params.x. HOST: the distance runs to the root raised 1 m (TU3: GetBoundsCenter); an instance at
        // opacity 0 is hidden outright (no draw, no shadow; TU3 switches it to a transparent technique).
        const auto eye = viewer.camera().position;
        eye_ = std::array<float, 3>{eye.x, eye.y, eye.z};
        const auto opacity = [&](const Look& look, const Mat4& w) {
            const float dx = w[12] - eye.x, dy = w[13] + 1.f - eye.y, dz = w[14] - eye.z;
            const float fade = look.model ? look.model->opacity(std::sqrt(dx * dx + dy * dy + dz * dz), speed_kmh_) : 1.f;
            return std::min(fade, look.spawn_fade);
        };
        // Diagnostics events=1: a visible pop is an actor drawn above 25% opacity right after not being drawn, or the reverse.
        const auto forward = viewer.camera().forward();
        const auto note = [&](const char* kind, const std::string& name, float& shown, float now, const Mat4& w, bool active, const std::string& gone) {
            if (diag_.events && ((shown <= 0.f && now > 0.25f) || (shown > 0.25f && now <= 0.f))) {
                const float dx = w[12] - eye.x, dy = w[13] + 1.f - eye.y, dz = w[14] - eye.z, d = std::sqrt(dx * dx + dy * dy + dz * dz);
                const float angle = std::acos(std::clamp((dx * forward.x + dy * forward.y + dz * forward.z) / std::max(d, 1e-3f), -1.f, 1.f)) * 57.29578f;
                std::cout << "LIVING_WORLD_EVENT frame " << frame_ << ' ' << (now > 0.f ? "appears " : "vanishes ") << kind << ' ' << name << " opacity "
                          << (now > 0.f ? now : shown) << " camera distance " << d << " off-axis " << angle << " reason "
                          << (now > 0.f ? "spawn" : active ? "fade" : gone) << '\n';
            }
            shown = now;
        };
        for (const auto& p : peds_) {
            const float o = p.active ? opacity(p.look, p.actor.world) : 0.f;
            note("pedestrian", p.recipe, p.shown, o, p.actor.world, p.active, p.gone);
            // SceneRenderView::UpdateEntityLOD 827E1D60 / PresentationEntity::UpdateLOD 8277E8C8 (research/RENDER_CULL_LOD.md 1.4):
            // the squared camera distance against renderview's character distances, then down to the first LOD with parts
            // (a pedestrian has LOD 0 and LOD 2). No hysteresis. HOST: the distance runs to the trajectory placement (TU3: the
            // entity position); no replay forcing (TU3 draws LOD 0 in replays).
            int lod = 0;
            if (p.lod2_instance && p.lod2_usable && character_lod_ && o > 0.f) {
                const float dx = p.actor.world[12] - eye.x, dy = p.actor.world[13] - eye.y, dz = p.actor.world[14] - eye.z;
                const float d2 = dx * dx + dy * dy + dz * dz;
                const auto& t = *character_lod_;
                lod = d2 >= t[0] * t[0] ? (d2 >= t[1] * t[1] ? 2 : 1) : 0;
                if (lod == 1) lod = 0; // no LOD 1 parts
            }
            if (lod != p.drawn_lod) { ++lod_switches_; p.drawn_lod = lod; }
            std::vector<Mat4> palette;
            if (o > 0.f && p.actor.clip) {
                const auto globals = ped_bank_->globals(p.actor.locals(*ped_bank_));
                palette = (lod == 2 ? p.lod2_binding : p.actor.binding).palette(p.actor.world, globals);
            }
            viewer.set_extra_actor_poses(p.actor.instance, lod == 0 ? palette : std::vector<Mat4>{});
            viewer.set_extra_actor_look(p.actor.instance, p.look.red, p.look.blue, lod == 0 ? o : 0.f);
            if (p.lod2_instance) {
                viewer.set_extra_actor_poses(*p.lod2_instance, lod == 2 ? std::move(palette) : std::vector<Mat4>{});
                viewer.set_extra_actor_look(*p.lod2_instance, p.look.red, p.look.blue, lod == 2 ? o : 0.f);
            }
        }
        for (const auto& c : cars_) {
            const float o = c.active ? opacity(c.look, c.vehicle.world) : 0.f;
            note("vehicle", c.recipe, c.shown, o, c.vehicle.world, c.active, c.gone);
            viewer.set_extra_actor_poses(c.vehicle.instance, o > 0.f ? c.vehicle.palette() : std::vector<Mat4>{});
            viewer.set_extra_actor_look(c.vehicle.instance, c.look.red, c.look.blue, o);
        }
        for (const auto& c : signups_) {
            note("signup", c.entity, c.shown, c.active ? std::max(c.fade, 1e-3f) : 0.f, c.actor.world, c.active, "challenge unavailable / out of range");
            viewer.set_extra_actor_poses(c.actor.instance, c.active && ped_bank_ ? c.actor.palette(*ped_bank_) : std::vector<Mat4>{});
            viewer.set_extra_actor_look(c.actor.instance, {1.f, 0.f, 0.f}, {0.f, 0.f, 1.f}, c.active ? c.fade : 0.f);
        }
        for (const auto& a : ais_) {
            auto [body, board] = a.active ? a.actor.palettes(*skater_bank_) : std::pair<std::vector<Mat4>, std::vector<Mat4>>{};
            if (a.active && a.leader) apply_leader_helpers(a, body);
            if (a.active && a.leader) apply_leader_fingers(a, body);
            if (a.active && a.leader) apply_leader_face(a, body);
            if (a.active && a.leader && !board.empty() && diag_.leader_board_recorded) leader_board(a, board);
            note("ai_skater", a.model.stem().string(), a.shown, a.active ? std::max(a.fade, 1e-3f) : 0.f, a.actor.world, a.active, a.gone);
            viewer.set_extra_actor_poses(a.actor.instance, std::move(body));
            if (a.actor.attachment) viewer.set_extra_actor_poses(a.actor.attachment->instance, std::move(board));
            // The skater's fade-in (HOST: the body only; the board bundle, and so its look, is shared by every AI slot).
            viewer.set_extra_actor_look(a.actor.instance, {1.f, 0.f, 0.f}, {0.f, 0.f, 1.f}, a.fade);
        }
    }
    // ==== replay ==== The population in the replay editor (research/LIVING_WORLD_REPLAY.md). RECOVERED (TU3, headless IDA):
    // LivingWorldPresentation::DoSimSubmit 827BF090 writes every living-world entity into the DataSysMan frame of each sim tick
    // (kReplayDataTypeSizes 821AA0F8: 128 / 96 / 80 / 112-byte records for the four entity kinds, keyed by tEntityLivingWorldID)
    // with its pose stream; the presentation draws only from those frames: UpdateLivingWorldPresentationEntities 827BADD8
    // (prev, current, percent) matches the entities by ID, SLerps the transform of one in both frames by `percent`, shows one
    // new in the current frame at that frame (percent 1.0, prev = current), destroys one missing from it; UpdateAnimationPoses
    // 827BCF58 blends the two frames' SQT buffers by the same percent (AnimCommandSystem::Blend) before posing.
    // HOST: a slot is the entity (its viewer instance is fixed); the record holds what Pedestrian::locals / Vehicle::palette
    // need (clip + time + mirror, the crossfade's weight and from-pose, the external pose), not the SQTs themselves; a slot
    // that went inactive -> active or moved more than 4 m in one tick is a new entity (a new spawn id: not blended).
    struct ReplayPed {
        bool active = false;
        std::uint32_t spawn = 0;
        Mat4 world{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        const anim::ClipFrames* clip = nullptr;
        float time = 0.f, blend = 1.f, spawn_fade = 1.f;
        bool mirror = false; // mirrored != base_mirror
        std::shared_ptr<const std::vector<anim::Sqt>> from, external;
    };
    struct ReplayCar {
        bool active = false;
        std::uint32_t spawn = 0;
        Mat4 world{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        float travelled = 0.f, spawn_fade = 1.f;
    };
    struct ReplayFrame { std::vector<ReplayPed> peds; std::vector<ReplayCar> cars; };
    // One sim tick's record (called once per recorded DataSysMan frame, in time order; `restart` after the recording was cleared).
    ReplayFrame replay_record(bool restart = false) const {
        if (restart) replay_last_ = {};
        ReplayFrame f;
        const auto moved = [](const Mat4& a, const Mat4& b) { return distance3_squared(a, {b[12], b[13], b[14]}) > 16.f; };
        const auto share = [](std::shared_ptr<const std::vector<anim::Sqt>>& last, const std::vector<anim::Sqt>& now) {
            const bool same = last && last->size() == now.size() && (now.empty() || std::memcmp(last->data(), now.data(), now.size() * sizeof(anim::Sqt)) == 0);
            if (!same) last = std::make_shared<const std::vector<anim::Sqt>>(now); // shared while it does not change
            return last;
        };
        replay_from_.resize(peds_.size());
        replay_external_.resize(peds_.size());
        f.peds.resize(peds_.size());
        for (std::size_t i = 0; i < peds_.size(); ++i) {
            const auto& p = peds_[i];
            auto& r = f.peds[i];
            const ReplayPed* last = i < replay_last_.peds.size() ? &replay_last_.peds[i] : nullptr;
            r.active = p.active && p.actor.clip;
            r.spawn = last ? last->spawn : 0u;
            if (r.active && (!last || !last->active || moved(last->world, p.actor.world))) r.spawn = ++replay_spawns_;
            if (!r.active) continue;
            r.world = p.actor.world;
            r.clip = p.actor.clip;
            r.time = p.actor.time;
            r.mirror = p.actor.mirrored != p.actor.base_mirror;
            r.blend = p.actor.blend;
            r.spawn_fade = p.look.spawn_fade;
            if (r.blend < 1.f && !p.actor.from.empty()) r.from = share(replay_from_[i], p.actor.from);
            if (p.actor.external) r.external = share(replay_external_[i], p.actor.ext_pose);
        }
        f.cars.resize(cars_.size());
        for (std::size_t i = 0; i < cars_.size(); ++i) {
            const auto& c = cars_[i];
            auto& r = f.cars[i];
            const ReplayCar* last = i < replay_last_.cars.size() ? &replay_last_.cars[i] : nullptr;
            r.active = c.active;
            r.spawn = last ? last->spawn : 0u;
            if (r.active && (!last || !last->active || moved(last->world, c.vehicle.world))) r.spawn = ++replay_spawns_;
            r.world = c.vehicle.world;
            r.travelled = c.vehicle.travelled;
            r.spawn_fade = c.look.spawn_fade;
        }
        replay_last_ = f;
        return f;
    }
    // The pedestrian's local pose from its record (Pedestrian::locals on the recorded state).
    std::vector<anim::Sqt> replay_locals(const ReplayPed& r) const {
        auto pose = r.external ? *r.external : ped_bank_->sample(*r.clip, r.time, r.mirror);
        if (r.blend < 1.f && r.from && r.from->size() == pose.size()) {
            const float w = r.blend * r.blend * (3.f - 2.f * r.blend);
            for (std::size_t b = 0; b < pose.size(); ++b) pose[b] = anim::blend_sample((*r.from)[b], pose[b], w);
        }
        return pose;
    }
    // Draw the population from two recorded frames at `percent` between them (prev may be null: the current frame alone).
    // `blend_world(a, b, t)` blends two placements (the replay's matrix SLerp). The opacity is cLivingWorldPresEntity::Update's
    // distance fade from the replay camera `eye` with the recorded spawn fade; pedestrians draw at LOD 0 (TU3 draws LOD 0 in
    // replays, research/RENDER_CULL_LOD.md 1.4).
    template <class Viewer, class BlendWorld>
    void pose_replay(Viewer& viewer, const ReplayFrame* prev, const ReplayFrame& cur, float percent, const std::array<float, 3>& eye,
                     BlendWorld&& blend_world) const {
        const auto opacity = [&](const Look& look, const Mat4& w, float spawn_fade) {
            const float dx = w[12] - eye[0], dy = w[13] + 1.f - eye[1], dz = w[14] - eye[2];
            const float fade = look.model ? look.model->opacity(std::sqrt(dx * dx + dy * dy + dz * dz), speed_kmh_) : 1.f;
            return std::min(fade, spawn_fade);
        };
        for (std::size_t i = 0; i < peds_.size(); ++i) {
            const auto& p = peds_[i];
            const ReplayPed* b = i < cur.peds.size() ? &cur.peds[i] : nullptr;
            const ReplayPed* a = prev && i < prev->peds.size() ? &prev->peds[i] : nullptr;
            if (a && (!a->active || !b || a->spawn != b->spawn)) a = nullptr; // a new entity in this frame: shown at it (percent 1)
            std::vector<Mat4> palette;
            float o = 0.f;
            if (b && b->active && b->clip && ped_bank_) {
                auto locals = replay_locals(*b);
                Mat4 world = b->world;
                float spawn_fade = b->spawn_fade;
                if (a && percent < 1.f) {
                    const auto from = replay_locals(*a);
                    if (from.size() == locals.size())
                        for (std::size_t k = 0; k < locals.size(); ++k) locals[k] = anim::blend_sample(from[k], locals[k], percent);
                    world = blend_world(a->world, b->world, percent);
                    spawn_fade = a->spawn_fade + (b->spawn_fade - a->spawn_fade) * percent;
                }
                o = opacity(p.look, world, spawn_fade);
                if (o > 0.f) palette = p.actor.binding.palette(world, ped_bank_->globals(locals));
            }
            viewer.set_extra_actor_poses(p.actor.instance, std::move(palette));
            viewer.set_extra_actor_look(p.actor.instance, p.look.red, p.look.blue, o);
            if (p.lod2_instance) {
                viewer.set_extra_actor_poses(*p.lod2_instance, std::vector<Mat4>{});
                viewer.set_extra_actor_look(*p.lod2_instance, p.look.red, p.look.blue, 0.f);
            }
        }
        for (std::size_t i = 0; i < cars_.size(); ++i) {
            const auto& c = cars_[i];
            const ReplayCar* b = i < cur.cars.size() ? &cur.cars[i] : nullptr;
            const ReplayCar* a = prev && i < prev->cars.size() ? &prev->cars[i] : nullptr;
            if (a && (!a->active || !b || a->spawn != b->spawn)) a = nullptr;
            std::vector<Mat4> palette;
            float o = 0.f;
            if (b && b->active) {
                Vehicle v = c.vehicle; // the slot's binding with the recorded placement and wheel roll
                v.world = b->world;
                v.travelled = b->travelled;
                float spawn_fade = b->spawn_fade;
                if (a && percent < 1.f) {
                    v.world = blend_world(a->world, b->world, percent);
                    v.travelled = a->travelled + (b->travelled - a->travelled) * percent;
                    spawn_fade = a->spawn_fade + (b->spawn_fade - a->spawn_fade) * percent;
                }
                o = opacity(c.look, v.world, spawn_fade);
                if (o > 0.f) palette = v.palette();
            }
            viewer.set_extra_actor_poses(c.vehicle.instance, std::move(palette));
            viewer.set_extra_actor_look(c.vehicle.instance, c.look.red, c.look.blue, o);
        }
    }
    // ==== skater contact ==== The pedestrians' skater collision capsules (cLWPedestrianCollision::InitCollisionBodies
    // 82E268C8: collision group 11, a 3-part assembly built at 82E26640 from the model's capsules {radius, length, mass},
    // half-length = length / 2) near `centre`, for the physics solve (DeckLab external capsules). Placement
    // (Pedestrian::FillSkaterCollisionPartTargetTransforms 82E35838): the main body on one skeleton matrix, aimed by a
    // look-at; each arm at the midpoint of a matrix and the next one. INFERRED: those matrices read as Hips aimed at Neck
    // and Arm -> ForeArm (the sim skeleton's order is not decoded). They follow the pose in every state, falls included.
    struct Capsule {
        std::array<float, 3> a{}, b{}, velocity{};
        float radius = 0.f, mass = 0.f;
        std::size_t ped = 0; // the pedestrian slot (touched())
    };
    std::vector<Capsule> skater_collision(const std::array<float, 3>& centre, float range) const {
        std::vector<Capsule> out;
        if (!ped_bank_) return out;
        for (const int b : collision_bones_) if (b < 0) return out;
        for (std::size_t s = 0; s < peds_.size(); ++s) {
            const auto& p = peds_[s];
            if (!p.active || !p.look.model || !p.actor.clip) continue;
            const auto& main = p.look.model->collision_main;
            const auto& arm = p.look.model->collision_arm;
            if (!(main[0] > 0.f) || !(arm[0] > 0.f)) continue;
            const float dx = p.actor.world[12] - centre[0], dy = p.actor.world[13] - centre[1], dz = p.actor.world[14] - centre[2];
            if (dx * dx + dy * dy + dz * dz > range * range) continue;
            const auto globals = ped_bank_->globals(p.actor.locals(*ped_bank_));
            const Mat4 base = render::multiply(p.actor.world, p.actor.binding.alignment);
            std::array<std::array<float, 3>, 6> at{};
            for (std::size_t k = 0; k < 6; ++k) {
                const auto w = render::multiply(base, globals.at(static_cast<std::size_t>(collision_bones_[k])));
                at[k] = {w[12], w[13], w[14]};
            }
            const auto segment = [&](const std::array<float, 3>& centre_point, const std::array<float, 3>& toward, const std::array<float, 3>& fallback,
                                     const std::array<float, 3>& params) {
                std::array<float, 3> axis{toward[0] - centre_point[0], toward[1] - centre_point[1], toward[2] - centre_point[2]};
                const float n = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
                axis = n > 1e-4f ? std::array<float, 3>{axis[0] / n, axis[1] / n, axis[2] / n} : fallback;
                const float h = params[1] * 0.5f;
                Capsule c;
                for (std::size_t k = 0; k < 3; ++k) { c.a[k] = centre_point[k] - axis[k] * h; c.b[k] = centre_point[k] + axis[k] * h; }
                c.radius = params[0];
                c.mass = params[2];
                c.velocity = p.velocity;
                c.ped = s;
                out.push_back(c);
            };
            segment(at[0], at[1], {0.f, 1.f, 0.f}, main);
            for (std::size_t k : {2u, 4u}) {
                const std::array<float, 3> mid{(at[k][0] + at[k + 1][0]) * 0.5f, (at[k][1] + at[k + 1][1]) * 0.5f, (at[k][2] + at[k + 1][2]) * 0.5f};
                segment(mid, at[k + 1], {0.f, -1.f, 0.f}, arm);
            }
        }
        return out;
    }
    // The board or the skater's body touched this pedestrian's capsules on the last physics ticks: Pedestrian::
    // OnEntityCollision 82E38FB8 -> PedestrianColliding, here always the Full knockdown in the direction pushed. HOST: only
    // a skater moving at the avoid speed or more knocks one down (DetermineOverallCollisionType 82E38400 not ported).
    void touched(std::size_t ped, bool by_board, const std::array<float, 3>& player, const std::array<float, 3>& velocity) {
        if (ped >= peds_.size()) return;
        auto& p = peds_[ped];
        if (!p.active || p.mode == Mode::fall || p.mode == Mode::down || p.mode == Mode::getup) return;
        const float speed = std::sqrt(velocity[0] * velocity[0] + velocity[2] * velocity[2]);
        if (diag_.events)
            std::cout << "LIVING_WORLD_EVENT skater contact pedestrian " << ped << " by the " << (by_board ? "board" : "skater") << " at " << speed << " m/s mode "
                      << static_cast<int>(p.mode) << '\n';
        if (speed < policy_.avoid_min_speed) return;
        ++contacts_;
        knock_down(p, facing(p.actor.world), p.actor.world[12] - player[0], p.actor.world[14] - player[2]);
    }
    // With the capsules in the solve the knockdown comes from their contacts (touched()), not the HOST contact radius (which
    // still applies to a pedestrian whose model has no capsules, e.g. an S3CENSUS2 file).
    void set_physics_contacts(bool on) { physics_contacts_ = on; }
    std::size_t contacts() const { return contacts_; }
    // The collision ray the pedestrians test their way with (they collide with the world in TU3).
    void set_ray_probe(RayProbe probe) { ray_ = std::move(probe); }
    // The district navmesh the pedestrians walk (null: the HOST wander).
    void set_navmesh(const NavMesh* nav) { nav_ = nav; }
    std::size_t nav_paths() const { return nav_paths_; }
    std::size_t nav_failures() const { return nav_failures_; }
    std::size_t active_pedestrians() const { return count_active(peds_); }
    std::size_t active_vehicles() const { return count_active(cars_); }
    std::size_t active_ai_skaters() const { return count_active(ais_); }
    // Reactions so far (trace): pedestrians that stepped / jumped aside, were knocked down; vehicles braking for the skater.
    std::size_t avoids() const { return avoids_; }
    std::size_t knockdowns() const { return knockdowns_; }
    std::size_t skater_stops() const { return skater_stops_; }
    std::size_t ai_pushes() const { return ai_pushes_; }
    std::size_t ai_pops() const { return ai_pops_; }
    std::size_t ai_joins() const { return ai_joins_; } // AI skaters that rode on onto another line (FindNewPath)
    std::size_t ai_at_line_end() const { std::size_t n = 0; for (const auto& a : ais_) n += a.active && a.at_end ? 1 : 0; return n; }
    // Capture framing: the first active vehicle's placement.
    std::optional<Mat4> first_vehicle() const {
        for (const auto& c : cars_) if (c.active) return c.vehicle.world;
        return std::nullopt;
    }
    std::size_t pedestrian_slots() const { return peds_.size(); }
    // renderview's character LOD distances (0xF412FC7B191F16C8: 15, 15, 25 m; SceneRenderView::GetLODDistancesFromAttrib 827E1AD8).
    // Unset: every pedestrian stays LOD 0 (the pre-LOD behaviour).
    void set_character_lod_distances(std::array<float, 3> d) { character_lod_ = d; }
    // Pedestrians currently drawn with their LOD 2 bundle, and LOD changes so far (diagnostics).
    std::size_t lod2_drawn() const { std::size_t n = 0; for (const auto& p : peds_) n += p.drawn_lod == 2; return n; }
    std::size_t lod_switches() const { return lod_switches_; }
    std::size_t vehicle_slots() const { return cars_.size(); }
    std::size_t ai_skater_slots() const { return ais_.size(); }

private:
    enum class Mode { walk, idle, avoid, fall, down, getup };
    // The model's presentation (Census::look) and the colours drawn at spawn (Pedestrian::InitModels 82E34EB8 /
    // Vehicle::InitModels 82C3CB30: rand % Num_Colors1 / Num_Colors2); default the identity red / blue.
    struct Look {
        const ModelLook* model = nullptr;
        std::array<float, 3> red{1.f, 0.f, 0.f}, blue{0.f, 0.f, 1.f};
        float spawn_fade = 1.f; // cLivingWorldPresEntity +576 (0 at creation only for Model_Type != 0, +1/30 a frame)
    };
    struct SignupSlot {
        std::string challenge, entity, anim_set;
        int on_start = 0;
        float box = 90.f;
        std::filesystem::path model;
        Mat4 spawn{};
        Pedestrian actor;
        bool active = false, warned = false, free = false;
        float fade = 0.f;
        mutable float shown = 0.f;
    };
    // IdleBasicCyc per animation set (RECOVERED, livingworld_entity_animation remaps: private/living-world/animation/remaps.json records
    // marquee 66F08967879F825C, marquee_board 1639CBC9A68E92FE, marquee_horn 89BE790D9B52D624, marquee_photographer D2B7EFDF5BFB5D2B).
    static std::vector<std::string> signup_idles(const std::string& set) {
        if (set == "marquee") return {"IP_WNDR_STND_IDLE1_0_CYC", "IP_WNDR_STND_IDLE2_0_CYC", "IP_WNDR_STND_IDLE3_0_CYC", "IP_WNDR_STND_IDLE4_0_CYC", "IP_WNDR_STND_IDLE5_0_CYC", "IP_WNDR_STND_IDLE6_0_CYC"};
        if (set == "marquee_board") return {"IP_WNDR_STNDWBOARD_IDLE1_0_CYC", "IP_WNDR_STNDWBOARD_IDLE2_0_CYC", "IP_WNDR_STNDWBOARD_IDLE3_0_CYC"};
        if (set == "marquee_horn") return {"IP_WNDR_STNDWHORN_IDLE1_0_CYC", "IP_WNDR_STNDWHORN_IDLE2_0_CYC"};
        if (set == "marquee_photographer") return {"PHOT_STAND_IDLE_N_0_CYC"};
        return {};
    }
    std::vector<SignupSlot> signups_;
    struct PedSlot {
        std::string recipe;
        std::filesystem::path model;
        // TU3 LOD (research/RENDER_CULL_LOD.md 1.4): the recipe's LOD 2 bundle, its viewer instance and binding.
        std::filesystem::path lod2_model;
        std::optional<std::size_t> lod2_instance;
        Binding lod2_binding;
        bool lod2_usable = true;
        mutable int drawn_lod = 0;
        std::string archetype;
        Pedestrian actor;
        Look look;
        std::string gone;           // why it was last removed (diagnostics)
        mutable float shown = 0.f;  // the opacity it was last drawn at (diagnostics)
        // Navmesh walking: the current target, the path corners to it, the iterator's failure memory.
        std::vector<NavMesh::Vec> path;
        std::size_t corner = 0;
        NavMesh::Vec target{};
        bool last_failed = false, last_timeout = false;
        int failures = 0;
        bool resume = false;        // standing to give way: walk on along the same path afterwards
        float give_way_cooldown = 0.f;
        bool active = false;
        Mode mode = Mode::walk;
        float timer = 0.f;
        std::string fall;            // knockdown direction clip part: F, B, L1
        bool fall_mirrored = false;  // knocked to the right: the left clips mirrored
        std::array<float, 3> velocity{}; // over the last update (the collision capsules' velocity)
    };
    struct CarSlot {
        std::string recipe;
        std::filesystem::path model;
        Vehicle vehicle;
        Look look;
        std::string gone;
        mutable float shown = 0.f;
        bool active = false;
        std::size_t road = 0;
        float distance = 0.f, speed = 0.f, accel = 0.f, default_accel = 3.f;
        bool braking_for_skater = false;
    };
    enum class Move { ride, push_into, push, push_out, pop, air, trick_into, trick_cycle, trick_out, grind, slide, revert };
    struct AiSlot {
        std::filesystem::path model, board;
        Pedestrian actor;
        const AiPath* line = nullptr;
        float seconds = 0.f;
        bool active = false, airborne = false;
        std::size_t node = 0;
        std::optional<std::array<float, 4>> air_board_q; // leader: the line's recorded board orientation while airborne
        mutable std::optional<Mat4> board_rest;
        std::string gesture;       // leader graph trick: the gesture name while a graph-driven pop is pending / running
        float trick_height = 0.5f;
        bool trick_pulse = false, trick_active = false, trick_seen_air = false;
        bool foot_flip = false;    // leader graph push foot: flipped once when the graph answers with a mongo (front-foot) push, i.e. a goofy leader
        float foot_flip_cooldown = 0.f;
        std::vector<std::pair<std::string, float>> grab_intents; // leader graph grab / slide / revert: held Action-graph intents until the line's end event
        std::vector<std::pair<std::string, float>> pulse_intents; // one-tick intents (slide start)
        std::string grind_name;    // leader graph grind: upper-cased scorable name while the line's grind event runs
        float held_timer = -1.f;   // > 0: the held intents expire after this many seconds (revert)
        bool slide_pending = false; // slide / revert intents wait for the first grounded update (the recorded event node can lie in the landing's air tail)
        float slide_hold = 0.f;     // seconds to hold once grounded
        bool slide_pulse = false;
        bool slide_left_start = true; // which Start pulse the pending powerslide writes (FS slide un-mirrored = Left)
        std::string sig;           // telemetry: the leader graph's intents this update (P push, B brake, A anticipation, T trick pulse, ^ air, H hold)
        float graph_accum = 0.f;   // leader graph: seconds not yet ticked (the graph runs at the 60 Hz simulation tick)
        bool graph_pushing = false, graph_push_right = true;
        std::array<float, 2> raw_forward{0.f, 1.f};  // the recorded deck's +Z (x / z) of the last update
        // The route's links are separate recordings: at 11 of the 46 link seams of the six FTL routes the recorded deck turns 180 degrees in one node while
        // the effective deck (82453A58: deck with X / Z negated on flag bit 0) runs on (npc_line_replay, research/follow_mission_animation/33). A physical
        // deck cannot do that, and retail's leader is physical (it steers to Node::GetMatrix, the effective frame): set while this link's recorded deck,
        // and with it its flag bit 0, is read turned 180 degrees so the deck stays continuous.
        bool deck_turn = false;
        std::array<float, 2> skel_forward{0.f, 1.f}; // the placed skeleton root's +Z (x / z) of the last update
        bool skel_valid = false;
        bool slide_trick_pulse = false; // a revert also writes Trick on its first tick (StartRevertTrick 8246A1E8)
        bool geo_fakie = false;     // the PHYSICAL board points against the travel (computed from the applied world orientation; hysteresis)
        bool switch_stance = false; // the line's current ground node is flagged switch / fakie (0x01)
        bool push_alt = false;      // the next push stroke is CYC2 (retail alternates CYC1 / CYC2)
        bool regular_stance = true;                 // leader: board pose relative to the body root while riding
        Move move = Move::ride;
        std::string trick, trick_cycle, trick_out, push_set; // current line action's source clips; push set for line locomotion
        bool reserved = false;       // a called skater (Call Skater), not an ambient one
        bool at_end = false;         // at its line's last node with no line to join yet
        std::vector<std::string> joint_names; // skin joint names of this slot's model (the leader's finger mapping)
        bool was_leader = false;     // created as the follow-the-leader host (restored by start_leader after an ambient release)
        bool leader = false;         // the follow-the-leader host (start_leader), never an ambient spawn
        bool pinned = false;         // AI.PinAI after entering the authored FTL end volume
        // Actor opacity +0x74C: 0 from the Actor constructor 82590DC0, +dT a frame to 1 (UpdateSkaterOpacity 82594488).
        float fade = 1.f;
        std::string gone;
        mutable float shown = 0.f;
        // The pose it left the previous line with, eased into the new line over Policy::ai_join_blend (HOST).
        std::array<float, 4> join_q{0.f, 0.f, 0.f, 1.f};
        std::array<float, 3> join_p{};
        float join_time = -1.f;      // < 0: not blending
        std::array<float, 3> tele_prev{}; // telemetry only: the previous update's position
        bool tele_has = false;
    };
    struct LeaderHelperRig {
        std::vector<anim::Sqt> bind;
        std::array<std::size_t, helpers::SlotCount> slots{};
        std::array<int, helpers::SlotCount> driver_bone{}, parent_bone{}, skin_joint{};
        helpers::TwistRatios ratios{};
    };
    // Leader face (doc 28): SkaterFacePres.abin holds a per-character face rig pose (GIOVANNI_REDA, ...) for the 49-bone face hierarchy (FACE root,
    // OFFSET_* rest offsets, jaw, eyes, brows, lids, lips...). The skin's 31 facial joints have no OnBoard bones; instead of gluing them to the Head
    // palette, the character's face pose is composed under the body's Head bone (neutral expression: the FACE blend-pose stream keys are not
    // evaluated). Self-validating: the predicted bind positions of the matched joints must agree with the skin's inverse binds within 2 cm,
    // otherwise the old rigid attachment stays (`leader_face=off` disables it).
    struct LeaderFaceRig { bool built = false, ok = false; int head_bone = -1; std::vector<int> joint; std::vector<Mat4> global; };
    mutable LeaderFaceRig leader_face_;
    void build_leader_face(const AiSlot& a) const {
        auto& f = leader_face_;
        f.built = true;
        try {
            std::filesystem::path root = graph_assets_;
            const auto rel = std::filesystem::path("private/stock/data/anim/SkaterFacePres.abin");
            if (!std::filesystem::exists(root / rel) && std::filesystem::exists(rel)) root = ".";
            const auto path = root / rel;
            auto bank = std::make_shared<anim::abin::Bank>(anim::abin::Bank::load(path));
            anim::AnimationBanks banks{{bank}, {path.filename().string()}};
            const auto frames = anim::AnimationFrames::from_banks(banks);
            std::string who = a.model.stem().string();
            for (auto& ch : who) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            const anim::ReferencePose* pose = nullptr;
            for (const std::string name : {who, std::string("GIOVANNI_REDA")}) try { pose = &frames.named_pose(name); break; } catch (const std::exception&) {}
            if (!pose) { std::cout << "MISSION_LEADER face pose unavailable for " << who << '\n'; return; }
            std::vector<anim::Matrix> m(pose->samples.size());
            for (std::size_t b = 0; b < m.size(); ++b) m[b] = anim::sqt_to_matrix(anim::sqt_from_words(pose->samples[b]));
            anim::compose_hierarchy_in_place(frames.parents, -1, m);
            f.head_bone = bone_index(*skater_bank_, "Head");
            if (f.head_bone < 0) return;
            const auto rest = skater_bank_->globals(skater_bank_->rest_locals());
            const Mat4 head_rest = rest[static_cast<std::size_t>(f.head_bone)];
            f.joint.assign(m.size(), -1); f.global.resize(m.size());
            float worst = 0.f; std::size_t matched = 0;
            for (std::size_t b = 0; b < m.size() && b < frames.bone_names.size(); ++b) {
                f.global[b] = to_mat4(m[b]);
                for (std::size_t j = 0; j < a.joint_names.size(); ++j)
                    if (lower(a.joint_names[j]) == lower(frames.bone_names[b])) { f.joint[b] = static_cast<int>(j); break; }
                if (f.joint[b] < 0 || a.actor.binding.inverse_bind.size() != a.joint_names.size()) continue;
                const Mat4 predicted = render::multiply(a.actor.binding.alignment, render::multiply(head_rest, f.global[b]));
                const Mat4 actual = inverse_affine(a.actor.binding.inverse_bind[static_cast<std::size_t>(f.joint[b])]);
                for (unsigned k = 12; k < 15; ++k) worst = std::max(worst, std::abs(predicted[k] - actual[k]));
                ++matched;
            }
            f.ok = matched > 0 && worst < 0.02f;
            std::cout << "MISSION_LEADER face pose " << who << ": " << matched << " joints, worst bind-position error " << worst << " m -> "
                      << (f.ok ? "applied under Head" : "REJECTED (rigid on Head kept)") << '\n';
        } catch (const std::exception& e) { std::cout << "MISSION_LEADER face pose failed: " << e.what() << '\n'; }
    }
    void apply_leader_face(const AiSlot& a, std::vector<Mat4>& body) const {
        if (!diag_.leader_face || !skater_bank_ || !a.actor.clip || a.actor.binding.inverse_bind.size() != body.size()) return;
        if (!leader_face_.built) build_leader_face(a);
        if (!leader_face_.ok) return;
        const auto globals = skater_bank_->globals(a.actor.locals(*skater_bank_));
        const Mat4 base = render::multiply(a.actor.world, a.actor.binding.alignment);
        const Mat4& head = globals[static_cast<std::size_t>(leader_face_.head_bone)];
        for (std::size_t b = 0; b < leader_face_.joint.size(); ++b) {
            const int j = leader_face_.joint[b];
            if (j >= 0) body[static_cast<std::size_t>(j)] = render::multiply(base, render::multiply(head, render::multiply(leader_face_.global[b], a.actor.binding.inverse_bind[static_cast<std::size_t>(j)])));
        }
    }
    // Leader fingers: the hand banks' bone chains (LEFTHANDTHUMB1 ...) are composed under the body's LeftHand / RightHand bone (the player's
    // `==== hands ====` path in main.cpp) and written to the skin's finger joints, which otherwise ride rigidly on the hand (straight, stiff fingers).
    struct LeaderFingerRig { std::array<std::vector<int>, 2> joint; std::array<int, 2> hand_bone{-1, -1}; bool built = false; };
    mutable LeaderFingerRig leader_fingers_;
    void apply_leader_fingers(const AiSlot& a, std::vector<Mat4>& body) const {
        if (!diag_.leader_hands || !leader_graph_ready() || !leader_graph_->has_hands() || !a.actor.clip || a.actor.binding.inverse_bind.size() != body.size()) return;
        if (!leader_fingers_.built) {
            leader_fingers_.built = true;
            leader_fingers_.hand_bone = {bone_index(*skater_bank_, "LeftHand"), bone_index(*skater_bank_, "RightHand")};
            for (int side = 0; side < 2; ++side) {
                const auto& names = leader_graph_->hand(side).bone_names;
                leader_fingers_.joint[side].assign(names.size(), -1);
                for (std::size_t b = 0; b < names.size(); ++b)
                    for (std::size_t j = 0; j < a.joint_names.size(); ++j)
                        if (lower(a.joint_names[j]) == lower(names[b])) { leader_fingers_.joint[side][b] = static_cast<int>(j); break; }
            }
            std::size_t mapped = 0;
            for (const auto& v : leader_fingers_.joint) for (const int j : v) mapped += j >= 0 ? 1u : 0u;
            std::cout << "MISSION_LEADER fingers " << mapped << " skin joints driven by the hand banks (leader_hands=off disables)\n";
        }
        const auto globals = skater_bank_->globals(a.actor.locals(*skater_bank_));
        const Mat4 base = render::multiply(a.actor.world, a.actor.binding.alignment);
        for (int side = 0; side < 2; ++side) {
            const auto& hand = leader_graph_->hand(side);
            const int hb = leader_fingers_.hand_bone[side];
            if (hb < 0 || static_cast<std::size_t>(hb) >= globals.size() || hand.locals.size() != hand.bone_names.size()) continue;
            std::vector<Mat4> g(hand.locals.size());
            for (std::size_t b = 0; b < hand.locals.size(); ++b) {
                const auto p = hand.parents[b];
                g[b] = render::multiply(p < 0 ? globals[static_cast<std::size_t>(hb)] : g[static_cast<std::size_t>(p)], to_mat4(hand.locals[b]));
                const int j = leader_fingers_.joint[side][b];
                if (j >= 0) body[static_cast<std::size_t>(j)] = render::multiply(base, render::multiply(g[b], a.actor.binding.inverse_bind[static_cast<std::size_t>(j)]));
            }
        }
    }
    void apply_leader_helpers(const AiSlot& a, std::vector<Mat4>& body) const {
        if (!leader_helpers_ || !skater_bank_ || !a.actor.clip || a.actor.binding.inverse_bind.size() != body.size()) return;
        const auto locals = a.actor.locals(*skater_bank_);
        const auto globals = skater_bank_->globals(locals);
        auto pose = leader_helpers_->bind;
        using S = helpers::Slot;
        for (const auto d : {S::LeftArm, S::LeftShoulder, S::LeftForeArm, S::LeftUpLeg,
                             S::RightArm, S::RightShoulder, S::RightForeArm, S::RightUpLeg}) {
            const int b = leader_helpers_->driver_bone[d];
            if (b < 0 || static_cast<std::size_t>(b) >= locals.size()) return;
            pose[leader_helpers_->slots[d]].rotation = locals[static_cast<std::size_t>(b)].rotation;
        }
        helpers::update(leader_helpers_->bind, pose, leader_helpers_->slots, leader_helpers_->ratios);
        const Mat4 base = render::multiply(a.actor.world, a.actor.binding.alignment);
        for (const auto d : {S::LeftArmTwist, S::LeftShoulderHlp, S::LeftForeArmTwist, S::LeftForeArmTwist1, S::LeftUpLegTwist, S::LeftUpLegHlp,
                             S::RightArmTwist, S::RightShoulderHlp, S::RightForeArmTwist, S::RightForeArmTwist1, S::RightUpLegTwist, S::RightUpLegHlp}) {
            const int j = leader_helpers_->skin_joint[d], parent = leader_helpers_->parent_bone[d];
            if (j < 0 || parent < 0 || static_cast<std::size_t>(j) >= body.size() || static_cast<std::size_t>(parent) >= globals.size()) continue;
            const Mat4 helper_global = render::multiply(globals[static_cast<std::size_t>(parent)],
                                                        to_mat4(anim::sqt_to_matrix(pose[leader_helpers_->slots[d]])));
            body[static_cast<std::size_t>(j)] = render::multiply(base,
                render::multiply(helper_global, a.actor.binding.inverse_bind[static_cast<std::size_t>(j)]));
        }
    }
    template <class T> static std::size_t count_active(const std::vector<T>& v) {
        std::size_t n = 0;
        for (const auto& s : v) n += s.active ? 1 : 0;
        return n;
    }
    float uniform(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng_); }
    float distance_xz(const Mat4& w) const { return distance_xz(w, centre_); }
    static float distance_xz(const Mat4& w, const std::array<float, 3>& c) { const float dx = w[12] - c[0], dz = w[14] - c[2]; return std::sqrt(dx * dx + dz * dz); }
    static float distance3_squared(const Mat4& w, const std::array<float, 3>& c) {
        const float dx = w[12] - c[0], dy = w[13] - c[1], dz = w[14] - c[2];
        return dx * dx + dy * dy + dz * dz;
    }
    // Weighted category, then a uniform member (the census pick); "" when no category has a free slot of that layer.
    template <class Slots>
    typename Slots::value_type* pick(const CensusKey& key, Slots& slots) {
        float total = 0.f;
        for (const auto& c : key.categories) total += c.probability;
        if (total <= 0.f) return nullptr;
        float roll = uniform(0.f, total);
        const CensusKey::Category* category = &key.categories.back();
        for (const auto& c : key.categories) { if (roll < c.probability) { category = &c; break; } roll -= c.probability; }
        const auto& recipe = category->recipes[std::uniform_int_distribution<std::size_t>(0, category->recipes.size() - 1)(rng_)];
        for (auto& s : slots) if (!s.active && s.recipe == recipe) return &s;
        return nullptr; // that entity is already out (one slot per recipe): no spawn this try
    }

    bool try_pedestrian(float min_r, float max_r, float scale, const GroundProbe& ground) {
        if (!census_ || !ped_bank_ || scale == 0.f) return false;
        const float angle = uniform(0.f, 6.2831853f), radius = uniform(min_r, max_r);
        const float x = centre_[0] + std::cos(angle) * radius, z = centre_[2] + std::sin(angle) * radius;
        const auto* key = census_->at(false, x, z);
        if (!key || active_pedestrians() >= static_cast<std::size_t>(static_cast<float>(key->count) * scale)) return false;
        for (const auto& other : peds_) // the 8 m neighbour query
            if (other.active) { const float dx = other.actor.world[12] - x, dz = other.actor.world[14] - z; if (dx * dx + dz * dz < policy_.neighbour * policy_.neighbour) return false; }
        auto y = ground(x, centre_[1] + 30.f, z, 80.f);
        if (!y) return false;
        float px = x, pz = z;
        if (nav_) { // the spawn placement probe (sub_82C46460 -> sub_82C46348, 0.5 x 1.3 m): the point must snap to the navmesh
            const auto on = nav_->locate(x, *y, z, policy_.nav_snap, 2.f);
            if (!on) return false;
            px = on->position[0];
            pz = on->position[2];
            y = ground(px, on->position[1] + 0.5f, pz, 1.5f).value_or(on->position[1]);
        }
        auto* slot = pick(*key, peds_);
        if (!slot) return false;
        slot->actor.world = yaw_matrix(uniform(0.f, 6.2831853f), px, *y, pz);
        slot->path.clear();
        slot->last_failed = slot->last_timeout = false;
        slot->failures = 0;
        start_walk(*slot, 0.f);
        dress(slot->look, true);
        slot->active = true;
        return true;
    }
    // NoRoadWanderTargetIterator::IncrementTarget 82E30F58: the next target from the pedestrian's position along its
    // facing (after a timeout: away from the last target), then the NavRig path to it (A*). Path failures (codes 1-3,
    // Pedestrian::OnPathingFailure 82E38B68) skip the 40 m search next time; HOST: two in a row turn it round (code 4's
    // source for plain wandering is not traced).
    void retarget(PedSlot& p) {
        const auto& w = p.actor.world;
        const auto here = nav_->locate(w[12], w[13], w[14], policy_.nav_snap, 1.5f);
        p.path.clear();
        p.corner = 0;
        if (!here) { p.last_failed = true; ++nav_failures_; return; }
        float fx = w[8], fz = w[10];
        if (p.last_timeout) { fx = w[12] - p.target[0]; fz = w[14] - p.target[2]; }
        const float fl = std::hypot(fx, fz);
        if (fl < 1e-4f) { fx = 0.f; fz = 1.f; } else { fx /= fl; fz /= fl; }
        // sub_82E311A8: straight ahead first, then alternately -k and +k steps of (fan / 2) / (steps / 2) (rotation sign
        // about +Y INFERRED).
        const auto pick_target = [&](float distance, float fan, unsigned steps) -> std::optional<NavMesh::Point> {
            const float step = fan * 0.5f * 0.017453293f / static_cast<float>(steps >> 1);
            for (unsigned k = 0; k <= steps; ++k) {
                const float a = static_cast<float>((k + 1) >> 1) * step * (k & 1 ? -1.f : 1.f);
                const float dx = fx * std::cos(a) + fz * std::sin(a), dz = -fx * std::sin(a) + fz * std::cos(a);
                const auto at = nav_->locate(here->position[0] + dx * distance, here->position[1], here->position[2] + dz * distance, policy_.nav_snap, 6.f);
                if (at && nav_->polygons[at->polygon].cost <= policy_.nav_class_max && nav_->raycast(*here, *at)) return at;
            }
            return std::nullopt;
        };
        std::optional<NavMesh::Point> goal;
        if (!p.last_failed) goal = pick_target(policy_.nav_far, policy_.nav_far_fan, policy_.nav_far_steps);
        if (!goal) goal = pick_target(policy_.nav_near, policy_.nav_near_fan, policy_.nav_near_steps);
        if (!goal) goal = nav_->locate(here->position[0] + fx * policy_.nav_step, here->position[1], here->position[2] + fz * policy_.nav_step, policy_.nav_snap, 2.f);
        p.last_failed = p.last_timeout = false;
        if (goal) {
            p.target = goal->position;
            p.path = nav_->path(*here, *goal);
        }
        if (p.path.empty()) {
            p.last_failed = true;
            ++nav_failures_;
            if (++p.failures >= 2) { p.last_timeout = true; p.failures = 0; if (goal) p.target = goal->position; }
            return;
        }
        p.failures = 0;
        ++nav_paths_;
    }
    // GeneralNavModifier (the pedestrian nav modifier; Policy::give_way_* has the rules and their evidence): the first other
    // walker within range that is a situation makes this one stand (giving way on crossing paths) or turn aside (oncoming).
    void give_way(PedSlot& p, float dt, const std::array<float, 3>& player, const std::array<float, 3>& velocity) {
        p.give_way_cooldown = std::max(0.f, p.give_way_cooldown - dt);
        if (p.give_way_cooldown > 0.f || p.path.empty()) return;
        const auto& w = p.actor.world;
        const float hx = w[8], hz = w[10], reach = policy_.walk_speed * policy_.give_way_predict;
        { // HOST: walk round a skater stopped in the way like a standing pedestrian (SkaterAvoidance only acts on a skater moving
          // at 1 m/s or more, and the capsules now collide: walking into the skater would shove it)
            const float dx = player[0] - w[12], dz = player[2] - w[14], ahead = dx * hx + dz * hz;
            if (velocity[0] * velocity[0] + velocity[2] * velocity[2] < policy_.avoid_min_speed * policy_.avoid_min_speed && ahead > 0.f && ahead < 2.5f &&
                std::abs(cross(hx, hz, dx, dz)) < 0.7f && std::abs(player[1] - w[13]) < 2.f) { turn_aside(p); return; }
        }
        const auto meets = [](float ax, float az, float bx, float bz, float cx, float cz, float dx, float dz) { // segments ab, cd (x / z)
            const float rx = bx - ax, rz = bz - az, sx = dx - cx, sz = dz - cz, den = cross(rx, rz, sx, sz);
            if (std::abs(den) < 1e-6f) return false;
            const float t = cross(cx - ax, cz - az, sx, sz) / den, u = cross(cx - ax, cz - az, rx, rz) / den;
            return t >= 0.f && t <= 1.f && u >= 0.f && u <= 1.f;
        };
        for (const auto& q : peds_) {
            if (&q == &p || !q.active) continue;
            const auto& u = q.actor.world;
            const float dx = u[12] - w[12], dz = u[14] - w[14];
            if (q.mode != Mode::walk || q.path.empty()) { // TU3's rules skip one slower than 0.5 m/s (its capsule collides)
                // HOST: walk round someone standing in the way (2.5 m ahead, within 0.7 m of the walking line).
                const float ahead = dx * hx + dz * hz;
                if (ahead > 0.f && ahead < 2.5f && std::abs(cross(hx, hz, dx, dz)) < 0.7f && std::abs(u[13] - w[13]) < 2.f) { turn_aside(p); return; }
                continue;
            }
            if (dx * dx + dz * dz > policy_.give_way_range * policy_.give_way_range || std::abs(u[13] - w[13]) > 2.f) continue;
            if (dx * hx + dz * hz <= 0.f) continue; // behind
            const float qx = u[8], qz = u[10];
            if (meets(w[12], w[14], w[12] + hx * reach, w[14] + hz * reach, u[12], u[14], u[12] + qx * reach, u[14] + qz * reach)) {
                const float head_on = std::acos(std::clamp(-(hx * qx + hz * qz), -1.f, 1.f)) * 57.29578f;
                if (head_on < policy_.oncoming_deg) { turn_aside(p); return; }
                if (cross(hx, hz, dx, dz) < 0.f) { // the other comes from the right: stand and let it pass
                    start_idle(p);
                    p.timer = policy_.give_way_stand;
                    p.resume = true;
                    ++give_ways_;
                    return;
                }
                continue;
            }
            if (hx * qx + hz * qz < 0.f && std::abs(cross(hx, hz, dx, dz)) < policy_.oncoming_miss) { turn_aside(p); return; }
            // HOST (TU3 forms master / slave following chains, Pedestrian::ClearPathingMasterSlaveChain, not ported): close
            // behind a walker going the same way, stand until the gap opens.
            if (hx * qx + hz * qz > 0.7f && dx * dx + dz * dz < policy_.follow_gap * policy_.follow_gap) {
                start_idle(p);
                p.timer = policy_.give_way_stand;
                p.resume = true;
                ++give_ways_;
                return;
            }
        }
    }
    // HandleBurdened_Oncoming 82E2DFB8: a detour point 3 m along the heading turned 51 deg (right, INFERRED; left if that is
    // off the mesh or not reachable, HOST), walked before the rest of the path.
    void turn_aside(PedSlot& p) {
        const auto& w = p.actor.world;
        const auto here = nav_->locate(w[12], w[13], w[14], policy_.nav_snap, 1.5f);
        p.give_way_cooldown = policy_.give_way_cooldown;
        if (!here) return;
        const float a = policy_.oncoming_turn_deg * 0.017453293f;
        for (const float side : {1.f, -1.f}) {
            const float dx = w[8] * std::cos(side * a) + w[10] * std::sin(side * a), dz = -w[8] * std::sin(side * a) + w[10] * std::cos(side * a);
            const auto at = nav_->locate(w[12] + dx * policy_.oncoming_step, w[13], w[14] + dz * policy_.oncoming_step, policy_.nav_snap, 1.5f);
            if (!at || !nav_->raycast(*here, *at)) continue;
            p.path.insert(p.path.begin() + static_cast<std::ptrdiff_t>(std::min(p.corner, p.path.size())), at->position);
            ++turn_asides_;
            return;
        }
    }
    // HOST: touching pedestrians are pushed apart (TU3 resolves it with their collision capsules), each half the overlap, only
    // where the new spot stays connected on the navmesh.
    void separate() {
        for (std::size_t i = 0; i < peds_.size(); ++i)
            for (std::size_t j = i + 1; j < peds_.size(); ++j) {
                auto& a = peds_[i];
                auto& b = peds_[j];
                if (!a.active || !b.active) continue;
                float dx = b.actor.world[12] - a.actor.world[12], dz = b.actor.world[14] - a.actor.world[14];
                const float d = std::hypot(dx, dz);
                if (d >= policy_.separation || std::abs(b.actor.world[13] - a.actor.world[13]) > 1.f) continue;
                if (d < 1e-3f) { dx = 1.f; dz = 0.f; } else { dx /= d; dz /= d; }
                const float push = (policy_.separation - d) * 0.5f;
                for (auto [s, sign] : {std::pair{&a, -1.f}, std::pair{&b, 1.f}}) {
                    auto& m = s->actor.world;
                    const float x = m[12] + sign * dx * push, z = m[14] + sign * dz * push;
                    const auto from = nav_->locate(m[12], m[13], m[14], policy_.nav_snap, 1.5f);
                    const auto to = nav_->locate(x, m[13], z, 0.25f, 1.5f);
                    if (from && to && (from->polygon == to->polygon || nav_->raycast(*from, *to))) { m[12] = x; m[14] = z; }
                }
                ++separations_;
                ++separations_by_state_[(a.mode == Mode::walk ? 0 : 1) + (b.mode == Mode::walk ? 0 : 1)];
            }
    }
    // HOST steering: turn toward the next path corner at Policy::nav_turn_deg (the clip's root motion walks it forward).
    void steer(PedSlot& p, float dt) {
        auto& w = p.actor.world;
        while (p.corner < p.path.size() && std::hypot(p.path[p.corner][0] - w[12], p.path[p.corner][2] - w[14]) < policy_.nav_corner) ++p.corner;
        if (p.corner >= p.path.size()) return;
        const float want = std::atan2(p.path[p.corner][0] - w[12], p.path[p.corner][2] - w[14]), have = std::atan2(w[8], w[10]);
        float error = std::remainder(want - have, 6.2831853f);
        const float limit = policy_.nav_turn_deg * 0.017453293f * dt;
        error = std::clamp(error, -limit, limit);
        if (std::abs(error) > 1e-5f) w = render::multiply(w, yaw_matrix(error, 0.f, 0.f, 0.f));
    }
    // Pedestrian::InitModels 82E34EB8 / Vehicle::InitModels 82C3CB30: a random entry of each colour list (rand % count;
    // HOST random stream). The spawn fade starts at 0 only for a pedestrian whose Model_Type is not 0
    // (CreatePresPedestrian 827BB978); census pedestrians (0) and vehicles (cPresVehicle) start opaque.
    void dress(Look& look, bool pedestrian) {
        if (!look.model) return;
        const auto draw = [&](const std::vector<std::array<float, 3>>& list, std::array<float, 3>& out) {
            if (!list.empty()) out = list[std::uniform_int_distribution<std::size_t>(0, list.size() - 1)(rng_)];
        };
        draw(look.model->red, look.red);
        draw(look.model->blue, look.blue);
        look.spawn_fade = pedestrian && look.model->category != 0 ? 0.f : 1.f;
    }
    void start_walk(PedSlot& p, float blend = 0.25f) {
        p.mode = Mode::walk;
        p.timer = uniform(policy_.walk_min, policy_.walk_max);
        p.actor.play(*ped_bank_, p.archetype + "_WNDR_WLK_N_0_CYC", uniform(0.f, 1.f), true, false, blend);
    }
    void start_idle(PedSlot& p, float blend = 0.25f) {
        p.mode = Mode::idle;
        p.timer = uniform(policy_.idle_min, policy_.idle_max);
        p.actor.play(*ped_bank_, p.archetype + "_WNDR_STND_IDLE1_0_CYC", 0.f, true, false, blend);
    }
    // The archetype's clip (BUM_ / FEM_ / NPC_ + suffix), else the NPC_ one; "" when the bank has neither.
    std::string ped_clip(const PedSlot& p, const std::string& suffix) const {
        for (const auto& base : {p.archetype, std::string("NPC")})
            if (ped_bank_->has_clip(base + suffix)) return base + suffix;
        return {};
    }
    // One of the listed clips at random (the attribute lists, e.g. livingworld_entity_animation AvoidJumpLeft).
    std::string pick_clip(const PedSlot& p, std::initializer_list<const char*> suffixes) {
        std::vector<std::string> found;
        for (const char* s : suffixes) if (auto n = ped_clip(p, s); !n.empty()) found.push_back(std::move(n));
        if (found.empty()) return {};
        return found[std::uniform_int_distribution<std::size_t>(0, found.size() - 1)(rng_)];
    }
    // The trajectory's forward on the ground plane (the bank's forward axis: Z when the sideways axis is X).
    std::array<float, 2> facing(const Mat4& w) const {
        const bool z = ped_bank_->lateral_x();
        const float x = z ? w[8] : w[0], y = z ? w[10] : w[2], n = std::sqrt(x * x + y * y);
        return n > 0.f ? std::array<float, 2>{x / n, y / n} : std::array<float, 2>{0.f, 1.f};
    }
    // The sector of (tx, tz) seen from facing f, the angle wound about +Y (HandleBurdened_SkaterAvoid 82E2E890): 'F' within
    // the forward angle either side of ahead, 'B' within it of behind, 'L' / 'R' between.
    char sector(const std::array<float, 2>& f, float tx, float tz) const {
        float a = std::atan2(f[1] * tx - f[0] * tz, f[0] * tx + f[1] * tz);
        if (a < 0.f) a += 6.2831853f;
        const float forward = policy_.avoid_forward_deg * 0.017453293f;
        if (a < forward || a > 6.2831853f - forward) return 'F';
        if (a >= 3.1415927f - forward) return a >= 3.1415927f + forward ? 'R' : 'B';
        return 'L';
    }
    // Reactions to the skater: TU3 SkaterAvoidanceNavModifier (RecommendTarget 82E2E538, Condition_ShouldAvoidSkater
    // 82E2E738, HandleBurdened_SkaterAvoid 82E2E890) and contact -> PedestrianColliding (8269DA00).
    void react(PedSlot& p, const std::array<float, 3>& player, const std::array<float, 3>& velocity) {
        if (p.mode == Mode::fall || p.mode == Mode::down || p.mode == Mode::getup) return;
        const float dx = p.actor.world[12] - player[0], dz = p.actor.world[14] - player[2];
        if (std::abs(p.actor.world[13] - player[1]) > 2.f) return; // HOST: the tests are planar here (TU3: 3D)
        const float speed2 = velocity[0] * velocity[0] + velocity[2] * velocity[2], d2 = dx * dx + dz * dz;
        if (d2 > policy_.avoid_consider * policy_.avoid_consider || speed2 < policy_.avoid_min_speed * policy_.avoid_min_speed) return;
        const auto f = facing(p.actor.world);
        // the capsule contacts knock it down when it has capsules in the solve (an S3CENSUS3 collision line), else the radius
        const bool capsules = physics_contacts_ && p.look.model && p.look.model->collision_main[0] > 0.f && p.look.model->collision_arm[0] > 0.f;
        if (!capsules && d2 < policy_.contact_radius * policy_.contact_radius) { knock_down(p, f, dx, dz); return; }
        if (p.mode == Mode::avoid || diag_.no_avoid) return;
        // The closest point on the skater's velocity ray: 0 < t < prediction time and inside the outer radius.
        const float t = (dx * velocity[0] + dz * velocity[2]) / speed2;
        if (!(t > 0.f && t < policy_.avoid_prediction)) return;
        const float ex = dx - velocity[0] * t, ez = dz - velocity[2] * t, miss2 = ex * ex + ez * ez;
        if (miss2 >= policy_.avoid_outer * policy_.avoid_outer) return;
        // Jump when the skater is fast and the miss is inside the inner radius, else step; the escape direction (closest
        // point -> me) against my facing picks the clip list. Right uses the left clips mirrored (no right clips in the bank;
        // CollisionRightStanding is empty in livingworld_entity_animation default).
        const bool jump = speed2 > policy_.avoid_big_speed * policy_.avoid_big_speed && miss2 < policy_.avoid_inner * policy_.avoid_inner;
        const char side = miss2 > 1e-8f ? sector(f, ex, ez) : 'F';
        std::string clip;
        if (jump) clip = side == 'F' ? pick_clip(p, {"_AVOID_BIG_F_0_N", "_AVOID_BIG_F2_0_N"})
                       : side == 'B' ? pick_clip(p, {"_AVOID_BIG_B_0_N"})
                                     : pick_clip(p, {"_AVOID_BIG_L_0_N", "_AVOID_BIG_L2_0_N", "_AVOID_BIG_L3_0_N"});
        else clip = side == 'F' ? pick_clip(p, {"_AVOID_SML_F_0_N"})
                  : side == 'B' ? pick_clip(p, {"_AVOID_SML_B_0_N"})
                                : pick_clip(p, {"_AVOID_SML_L_0_N", "_AVOID_SML_L2_0_N", "_AVOID_SML_L3_0_N", "_AVOID_SML_L4_0_N"});
        if (clip.empty()) return;
        p.actor.play(*ped_bank_, clip, 0.f, false, side == 'R', 0.15f);
        p.mode = Mode::avoid;
        ++avoids_;
    }
    // Knocked down in the direction pushed (me - skater) against my facing: fall, the ground cycle for the recovery time,
    // get up (PedestrianColliding knockdown / recovering / getup; the NPC_HRH_* clips).
    void knock_down(PedSlot& p, const std::array<float, 2>& f, float dx, float dz) {
        const char side = sector(f, dx, dz);
        const std::string dir = side == 'F' ? "F" : side == 'B' ? "B" : "L1";
        const auto clip = ped_clip(p, "_HRH_STND_" + dir + "_0_N");
        if (clip.empty()) return;
        p.fall = dir;
        p.fall_mirrored = side == 'R';
        p.actor.play(*ped_bank_, clip, 0.f, false, p.fall_mirrored, 0.1f);
        p.mode = Mode::fall;
        ++knockdowns_;
    }
    void update_pedestrian(PedSlot& p, float dt, const GroundProbe& ground, const std::array<float, 3>& player, const std::array<float, 3>& velocity) {
        react(p, player, velocity);
        const Mat4 previous = p.actor.world;
        if (nav_ && p.mode == Mode::walk && !diag_.no_give_way) give_way(p, dt, player, velocity);
        if (nav_ && p.mode == Mode::walk) steer(p, dt);
        p.actor.advance(*ped_bank_, dt);
        if (nav_) { // on the navmesh: stays on it (the NavRig keeps TU3's walkers on the mesh), feet on the ground near it
            // A step must stay connected on the mesh (a mesh raycast from where it was): no stepping over a thin wall. A step
            // that overshoots the border is put back on the nearest mesh point (HOST: TU3's NavRig steers it off the border).
            auto was = nav_->locate(previous[12], previous[13], previous[14], policy_.nav_snap, 1.5f);
            auto on = nav_->locate(p.actor.world[12], previous[13], p.actor.world[14], policy_.nav_snap, 1.5f);
            if (was && !nav_->inside(was->polygon, was->position[0], was->position[2], 0.f)) was = nav_->inset(*was);
            if (on && !nav_->inside(on->polygon, p.actor.world[12], p.actor.world[14], 0.f)) {
                on = nav_->inset(*on);
                p.actor.world[12] = on->position[0];
                p.actor.world[14] = on->position[2];
            }
            if (on && was && was->polygon != on->polygon && !nav_->raycast(*was, *on)) {
                if (diag_.events && nav_off_mesh_ < 12) {
                    bool linked = false;
                    for (const auto& l : nav_->links[was->polygon]) linked = linked || l.to == on->polygon;
                    std::cout << "LIVING_WORLD_EVENT step blocked: polygon " << was->polygon << " (" << was->position[0] << ',' << was->position[2] << ") -> " << on->polygon
                              << " (" << on->position[0] << ',' << on->position[2] << ") linked " << linked << " inside_from " << nav_->inside(was->polygon, was->position[0], was->position[2])
                              << " inside_to " << nav_->inside(on->polygon, on->position[0], on->position[2]) << '\n';
                }
                on.reset();
            }
            if (!on && diag_.events && nav_off_mesh_ < 12) {
                const auto closest = nav_->locate(p.actor.world[12], previous[13], p.actor.world[14], 3.f, 3.f);
                std::cout << "LIVING_WORLD_EVENT off mesh at " << p.actor.world[12] << ',' << p.actor.world[13] << ',' << p.actor.world[14] << " mode " << static_cast<int>(p.mode)
                          << " nearest mesh " << (closest ? std::hypot(closest->position[0] - p.actor.world[12], closest->position[2] - p.actor.world[14]) : -1.f)
                          << " mesh y " << (closest ? closest->position[1] : 0.f) << " corner " << p.corner << '/' << p.path.size();
                if (p.corner < p.path.size()) std::cout << " next " << p.path[p.corner][0] << ',' << p.path[p.corner][2];
                std::cout << " heading " << std::atan2(p.actor.world[8], p.actor.world[10]) * 57.29578f << '\n';
            }
            if (!on) { // walked off the mesh: back, and a new target (a path failure)
                p.actor.world = previous;
                ++nav_off_mesh_;
                if (p.mode == Mode::walk) { p.path.clear(); p.last_failed = true; }
            } else p.actor.world[13] = ground(p.actor.world[12], on->position[1] + 0.5f, p.actor.world[14], 1.5f).value_or(on->position[1]);
        } else {
            const auto y = ground(p.actor.world[12], previous[13] + 1.5f, p.actor.world[14], 4.f);
            if (!y || previous[13] - *y > policy_.ledge_drop) { // no ground or a drop ahead: stay put; walkers turn round (HOST)
                p.actor.world = previous;
                if (p.mode == Mode::walk) p.actor.world = render::multiply(p.actor.world, yaw_matrix(3.1415927f, 0.f, 0.f, 0.f));
            } else p.actor.world[13] = *y;
        }
        if (dt > 0.f) for (std::size_t k = 0; k < 3; ++k) p.velocity[k] = (p.actor.world[12 + k] - previous[12 + k]) / dt;
        switch (p.mode) {
        case Mode::walk:
            if (nav_) {
                const bool arrived = !p.path.empty() && std::hypot(p.target[0] - p.actor.world[12], p.target[2] - p.actor.world[14]) < policy_.nav_arrive;
                if (p.path.empty() || arrived || p.corner >= p.path.size()) {
                    if (arrived && uniform(0.f, 1.f) < policy_.nav_idle_chance) start_idle(p); // HOST: a pause on arrival
                    else {
                        retarget(p);
                        if (p.path.empty()) { start_idle(p); p.timer = 1.f; } // HOST: stands a second before the next try
                    }
                }
                break;
            }
            [[fallthrough]];
        case Mode::idle:
            p.timer -= dt;
            if (p.timer > 0.f) break;
            if (p.mode == Mode::walk) start_idle(p);
            else if (nav_) { if (!p.resume) p.path.clear(); p.resume = false; start_walk(p); } // on along the path, or to a new target
            else { p.actor.world = render::multiply(p.actor.world, yaw_matrix(uniform(-1.5707963f, 1.5707963f), 0.f, 0.f, 0.f)); start_walk(p); }
            break;
        case Mode::avoid:
            if (p.actor.finished()) { p.path.clear(); start_walk(p); }
            break;
        case Mode::fall:
            if (!p.actor.finished()) break;
            if (const auto clip = ped_clip(p, "_HRH_GRND_" + p.fall + "_0_CYC"); !clip.empty()) {
                p.actor.play(*ped_bank_, clip, 0.f, true, p.fall_mirrored, 0.1f);
                p.mode = Mode::down;
                p.timer = policy_.recovery_time;
            } else start_idle(p);
            break;
        case Mode::down:
            p.timer -= dt;
            if (p.timer > 0.f) break;
            if (const auto clip = ped_clip(p, "_HRH_GETUP_" + p.fall + "_0_N"); !clip.empty()) {
                p.actor.play(*ped_bank_, clip, 0.f, false, p.fall_mirrored, 0.1f);
                p.mode = Mode::getup;
            } else start_idle(p);
            break;
        case Mode::getup:
            if (p.actor.finished()) start_idle(p);
            break;
        }
    }

    bool try_vehicle(float min_r, float max_r, float scale) {
        if (!census_ || !roads_ || roads_->roads.empty() || scale == 0.f) return false;
        const auto road = std::uniform_int_distribution<std::size_t>(0, roads_->roads.size() - 1)(rng_);
        const auto& r = roads_->roads[road];
        if (r.out) return false; // vehicles spawn on roads (RAINMan::GetRoadData), not in intersections
        const float d = uniform(0.f, r.length);
        const auto [p, t] = r.at(d);
        const float dx = p[0] - vehicle_centre_[0], dz = p[2] - vehicle_centre_[2], radius = std::sqrt(dx * dx + dz * dz);
        if (radius < min_r || radius > max_r) return false;
        const auto* key = census_->at(true, p[0], p[2]);
        if (!key || active_vehicles() >= static_cast<std::size_t>(static_cast<float>(key->count) * scale)) return false;
        for (const auto& other : cars_) // HOST spawn spacing: two car lengths
            if (other.active && other.road == road && std::abs(other.distance - d) < 2.f * other.vehicle.length) return false;
        auto* slot = pick(*key, cars_);
        if (!slot) return false;
        slot->road = road;
        slot->distance = d;
        slot->speed = r.speed_limit;
        slot->accel = 0.f;
        slot->default_accel = uniform(policy_.accel_min, policy_.accel_max);
        slot->vehicle.travelled = 0.f;
        dress(slot->look, false);
        slot->active = true;
        place_vehicle(*slot);
        return true;
    }
    void update_vehicle(CarSlot& c, float dt, const std::array<float, 3>& player) {
        const auto& road = roads_->roads[c.road];
        const float length = c.vehicle.length, margin = policy_.gap_margin * length;
        // The nearest obstacle ahead: the next vehicle in the lane (gap = front pos - my pos - half lengths,
        // UpdateFrontVehicleParams 82C41120) or the skater inside the vision quad (CheckEntitiesAgainstVision 82C40B70; the
        // quad runs speed + the minimum entity distance past the bumper).
        float gap = std::numeric_limits<float>::max();
        for (const auto& other : cars_) {
            if (!other.active || &other == &c || other.road != c.road) continue;
            const float ahead = other.distance - c.distance;
            if (ahead > 0.f) gap = std::min(gap, ahead - 0.5f * (length + other.vehicle.length));
        }
        const auto& w = c.vehicle.world;
        const float px = player[0] - w[12], pz = player[2] - w[14];
        const float along = px * w[8] + pz * w[10] - 0.5f * length, side = px * w[0] + pz * w[2];
        bool skater = false;
        if (std::abs(player[1] - w[13]) < 3.f && along > -0.5f * length && std::abs(side) < policy_.vision_half_width &&
            along < c.speed + policy_.vision_min_distance && along < gap) { gap = along; skater = true; }
        // UpdateAcceleration 82C3FA08: clear beyond speed + margin (ramp to the default), brake inside it, stop inside the margin.
        if (gap > c.speed + margin) c.accel = std::min(c.default_accel, c.accel + policy_.accel_ramp * dt * 60.f);
        else if (gap > margin) c.accel = -c.speed * c.speed / (2.f * (gap - margin) + 0.001f);
        else { c.accel = 0.f; c.speed = 0.f; }
        const bool braking = skater && (c.accel < 0.f || c.speed == 0.f);
        if (braking && !c.braking_for_skater) ++skater_stops_;
        c.braking_for_skater = braking;
        // UpdateSpeed 82C3FF38: speed += accel dt, capped at the road limit (the acceleration drops to 0 there).
        c.speed = std::max(0.f, c.speed + c.accel * dt);
        if (c.speed >= road.speed_limit) { c.speed = road.speed_limit; c.accel = std::min(c.accel, 0.f); }
        // An unlit intersection ahead (every University one): PassageApproved 82E11E90 refuses a car faster than the passage's
        // max speed, which is forced to 0.1 m/s without lights (a stop sign). HOST: the car slows on a constant-deceleration
        // profile (its default acceleration) to 0.1 m/s at the line, then rolls into the passage.
        if (!road.out) {
            bool into_passage = false;
            for (const auto& [r, at_b] : roads_->exits(c.road, true)) into_passage = into_passage || (!at_b && roads_->roads[r].out);
            if (into_passage) {
                const float allowed = std::max(0.1f, std::sqrt(2.f * c.default_accel * std::max(0.f, road.length - c.distance - 0.3f)));
                if (c.speed > allowed) { c.speed = allowed; c.accel = std::min(c.accel, 0.f); }
            }
        }
        const float step = c.speed * dt;
        c.vehicle.travelled += step;
        c.distance += step;
        if (c.distance > road.length) { // through the destination pin onto a road leaving from there (random passage)
            const float over = c.distance - road.length;
            std::vector<std::size_t> next;
            for (const auto& [r, at_b] : roads_->exits(c.road, true)) if (!at_b) next.push_back(r); // entered at its origin pin
            if (next.empty()) { c.active = false; c.gone = "dead end"; return; } // a dead end: culled
            c.road = next[std::uniform_int_distribution<std::size_t>(0, next.size() - 1)(rng_)];
            c.distance = over;
        }
        place_vehicle(c);
    }
    void place_vehicle(CarSlot& c) {
        const auto& road = roads_->roads[c.road];
        const auto [p, forward] = road.at(c.distance);
        std::array<float, 3> left{forward[2], 0.f, -forward[0]}; // up x forward (+X is the vehicle's left)
        const float n = std::sqrt(left[0] * left[0] + left[2] * left[2]);
        if (n > 0.f) { left[0] /= n; left[2] /= n; }
        const std::array<float, 3> up{forward[1] * left[2] - forward[2] * left[1], forward[2] * left[0] - forward[0] * left[2],
                                      forward[0] * left[1] - forward[1] * left[0]}; // forward x left
        // Lane 0: Road::EvaluateWidthDistance 82E139C8 w = (2 lane + 1) / (2 numLanes), Segment::EvaluateTransform 82E13E80
        // offsets the curve by (w - 0.5) of the width (sign INFERRED); every University road has one lane, so the centre line.
        const float lanes = static_cast<float>(std::max(1, road.lanes)), lane = (1.f / (2.f * lanes) - 0.5f) * lanes * road.lane_width;
        c.vehicle.world = {left[0], left[1], left[2], 0, up[0], up[1], up[2], 0, forward[0], forward[1], forward[2], 0,
                           p[0] - left[0] * lane, p[1], p[2] - left[2] * lane, 1};
    }

    void ride(AiSlot& a, float blend) {
        // Retail riding is BTREE_RIDING (graph); stand-ins: the neutral ride leaf, or the retail switch-riding leaf while the line's
        // board is flagged reversed (flag 0x01; 18_R0_EXTRACTION_RESULTS.md §3: R_SWITCH_RIDE_N_0_N exists in OnBoard.abin).
        // Switch / fakie stretches: the graph (B_SWITCH once, then mirrored riding; npc_graph_smoke) unless leader_switch=clip.
        if (a.leader && leader_graph_ready() && !(a.switch_stance && diag_.leader_switch_clip) && a.actor.clip) { // ground riding is the stock graph pose
            a.actor.set_external(*skater_bank_, leader_graph_->locals(), blend);
            a.move = Move::ride;
            return;
        }
        const char* leaf = a.switch_stance && diag_.leader_switch_clip && skater_bank_->has_clip("R_SWITCH_RIDE_N_0_N") ? "R_SWITCH_RIDE_N_0_N" : "R_IDLE_RIDE_N_0_CYC";
        a.actor.play(*skater_bank_, leaf, uniform(0.f, 1.f), true, false, blend);
        a.move = Move::ride;
    }
    // Seconds of air after node k (the first airborne node within a second, to the next ground node).
    static float air_after(const AiPath& path, std::size_t k) {
        std::size_t j = k;
        while (j + 1 < path.nodes.size() && !(path.nodes[j].flags & 4) && path.time[j] - path.time[k] < 1.f) ++j;
        if (!(path.nodes[j].flags & 4)) return 0.f;
        const float start = path.time[j];
        while (j + 1 < path.nodes.size() && (path.nodes[j + 1].flags & 4)) ++j;
        return path.time[std::min(j + 1, path.nodes.size() - 1)] - start;
    }
    // A trick event on the line (event 1; PathController GenerateTrickIntents 8246A2E0 fires them from the line).
    void ai_trick(AiSlot& a, std::size_t k) {
        const auto& n = a.line->nodes[k];
        const bool nollie = (n.trick_variant & 0x80) != 0;
        if (a.leader && (n.trick_class == 1 || n.trick_class == 2) && leader_graph_ready() && !(a.switch_stance && diag_.leader_switch_clip)) {
            // Retail: GenerateTrickIntents -> SetTrickIntent writes the trick's intents and the Action/Motion graphs play the pop, air and
            // landing (npc_graph_smoke: B_OLLIE_G -> B_OLLIE_A -> B_AIR_CYC -> BLEND_LAND, B_KICKFLIP_IN_G -> ... -> OUT1).
            const auto nm = leader_trick_names_.find(n.trick);
            const std::string gesture = nm != leader_trick_names_.end() ? npc_graph::gesture_for_scorable(nm->second) : std::string();
            if (!gesture.empty()) {
                a.gesture = gesture;
                a.trick_height = 1.f; // retail: GestureSpeed = TrickHeight = 1.0 for every pop (doc 25 sec. 1); the pose height comes from the line
                a.trick_pulse = a.trick_active = true;
                a.trick_seen_air = false;
                ++ai_pops_;
                std::cout << "MISSION_LEADER graph trick " << gesture << " at frame " << frame_ << " (height " << a.trick_height << ")" << '\n';
                return;
            }
        }
        if (a.leader && n.trick_class != 1 && n.trick_class != 2) {
            const auto nm = leader_trick_names_.find(n.trick);
            std::cout << "MISSION_LEADER trick class " << int(n.trick_class) << " variant " << int(n.trick_variant) << ' '
                      << (nm != leader_trick_names_.end() ? nm->second : std::to_string(n.trick)) << " at frame " << frame_ << '\n';
        }
        if (n.trick_class == 1 || n.trick_class == 2) {
            // The pop. Ambient TrickSwapMode RandomSwap (WeightGroup::GetRandomTrick 8245FE58): flips are redrawn at random
            // (HOST: uniformly; the ai_skater_profiles weights are not read); ollies keep the ollie / nollie.
            const auto& flips = nollie ? nollie_flips_ : flips_;
            std::string base = n.trick_class == 2 && !flips.empty() ? flips[std::uniform_int_distribution<std::size_t>(0, flips.size() - 1)(rng_)]
                                                                     : nollie && !nollie_.empty() ? nollie_ : ollie_;
            // The challenge leader keeps the recorded trick (INFERRED: challenge lines are authored routines, not ambient
            // RandomSwap). Clip base from the scorable name (INFERRED from the bank's naming): n_ -> N_, underscores
            // dropped, upper case, then the bank's _IN / _D variants.
            if (a.leader) if (const auto i = leader_trick_names_.find(n.trick); i != leader_trick_names_.end()) {
                std::string name = i->second, prefix;
                if (name.rfind("n_", 0) == 0 && name != "n_ollie") { prefix = "N_"; name = name.substr(2); }
                std::string up;
                for (char c : name) if (c != '_') up.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
                const auto has_pop = [&](const std::string& b) {
                    for (const char* part : {"_LOW_G", "_LOW_A", "_HIGH_G", "_HIGH_A"}) if (!skater_bank_->has_clip(b + part)) return false;
                    return true;
                };
                for (const char* suffix : {"", "_IN", "_D"})
                    if (has_pop(prefix + up + suffix)) { base = prefix + up + suffix; ++leader_exact_pops_; break; }
            }
            if (base.empty()) return;
            a.trick = base + (air_after(*a.line, k) > policy_.high_air ? "_HIGH" : "_LOW");
            a.actor.play(*skater_bank_, a.trick + "_G", 0.f, false, false, policy_.ai_blend);
            a.move = Move::pop;
            ++ai_pops_;
            if (!diag_.freeze.empty() || a.leader) std::cout << (a.leader ? "MISSION_LEADER pop " : "LIVING_WORLD_DIAG AI pop ") << a.trick << " at frame " << frame_ << " (line trick class " << int(n.trick_class) << ", air " << air_after(*a.line, k) << " s)\n";
        } else if (a.leader && n.trick_class == 4 && leader_graph_ready() && graph_grab_intents(a, n)) {
            std::cout << "MISSION_LEADER graph grab " << (leader_trick_names_.count(n.trick) ? leader_trick_names_[n.trick] : std::to_string(n.trick)) << " at frame " << frame_ << '\n';
        } else if (a.leader && (n.trick_class == 9 || n.trick_class == 11) && leader_graph_ready() && graph_slide_intents(a, n)) {
            std::cout << "MISSION_LEADER graph slide/revert " << (leader_trick_names_.count(n.trick) ? leader_trick_names_[n.trick] : std::to_string(n.trick)) << " at frame " << frame_ << '\n';
        } else if (n.trick_class == 4) {
            // RECOVERED TU3 scorable intents: class-4 entries in db.big scoring_trick. The clip names below are
            // the leaf clips referenced by the retail OnBoard phase-blend trees (HOST evaluates the tree's
            // neutral upright branch; exact graph posture/tweak evaluation remains open).
            static constexpr std::array<std::array<const char*, 3>, 7> air_grabs{{
                {{"GR_GRAB_N_BS_0_INTO", "GR_GRAB_N_BS_0_CYC", "GR_GRAB_N_BS_0_OUT"}},
                {{"GR_GRAB_N_FS_0_INTO", "GR_GRAB_N_FS_0_CYC", "GR_GRAB_N_FS_0_OUT"}},
                {{"GR_MUTEGRAB_N_0_INTO", "GR_MUTEGRAB_N_0_CYC", "GR_MUTEGRAB_N_0_OUT"}},
                {{"GR_NOSEGRAB_N_BS_0_INTO", "GR_NOSEGRAB_N_BS_0_CYC", "GR_NOSEGRAB_N_BS_0_OUT"}},
                {{"GR_TAILGRAB_N_BS_0_INTO", "GR_TAILGRAB_N_BS_0_CYC", "GR_TAILGRAB_N_BS_0_OUT"}},
                {{"GR_STALEGRAB_N_0_INTO", "GR_STALEGRAB_N_0_CYC", "GR_STALEGRAB_N_0_OUT"}},
                {{"GR_SEATBELTGRAB_N_0_INTO", "GR_SEATBELTGRAB_N_0_CYC", "GR_SEATBELTGRAB_N_0_OUT"}}
            }};
            const bool ground_grab = (n.trick_variant & 0x7F) == 127;
            const auto kind = static_cast<std::size_t>(n.trick_variant & 0x7F);
            const std::array<const char*, 3> ground{"GR_GROUND_N_BS_0_INTO", "GR_GROUND_N_BS_0_CYC", "GR_GROUND_N_BS_0_OUT"};
            const auto& clips = ground_grab ? ground : (kind < air_grabs.size() ? air_grabs[kind] : ground);
            if ((ground_grab || kind < air_grabs.size()) && skater_bank_->has_clip(clips[0]) &&
                skater_bank_->has_clip(clips[1]) && skater_bank_->has_clip(clips[2])) {
                a.actor.play(*skater_bank_, clips[0], 0.f, false, false, policy_.ai_blend);
                a.trick_cycle = clips[1];
                a.trick_out = clips[2];
                a.move = Move::trick_into;
            }
        } else if (a.leader && n.trick_class == 5 && leader_graph_ready() && graph_grind_start(a, n)) {
            std::cout << "MISSION_LEADER graph grind " << a.grind_name << " at frame " << frame_ << '\n';
        } else if (a.leader && n.trick_class == 5) {
            // RECOVERED class-5 names from the TU3 scorable table; these are clip leaves of retail grind trees.
            // The bridge replays the name on the kinematic route; grind-contact graph selection is not ported.
            const auto found = leader_trick_names_.find(n.trick);
            if (found == leader_trick_names_.end()) return;
            const auto& name = found->second;
            const char* clip = name == "bs_50_50" ? "G_5050_FS_HI_0_CYC" :
                               name == "bs_nosegrind" ? "G_NGRIND_BS_HI_0_CYC" :
                               name == "bs_5_o" ? "G_50_BS_HI_0_CYC" :
                               name == "fs_crook" ? "G_CROOKS_FS_HI_0_CYC" : nullptr;
            if (clip && skater_bank_->has_clip(clip)) { a.actor.play(*skater_bank_, clip, 0.f, true, false, policy_.ai_blend); a.move = Move::grind; }
        } else if (a.leader && n.trick_class == 9) {
            // FS powerslide: use the neutral low-speed leaf of SL_FS; retail's Decel/twist/out selection is not evaluated.
            if (skater_bank_->has_clip("R_SLIDE_FS_LSP_INTO") && skater_bank_->has_clip("R_SLIDE_FS_LSP_CYC") &&
                skater_bank_->has_clip("R_SLIDE_FS_LSP_OUT_000")) {
                a.actor.play(*skater_bank_, "R_SLIDE_FS_LSP_INTO", 0.f, false, false, policy_.ai_blend);
                a.trick_cycle = "R_SLIDE_FS_LSP_CYC"; a.trick_out = "R_SLIDE_FS_LSP_OUT_000"; a.move = Move::trick_into;
            }
        } else if (a.leader && n.trick_class == 11 && n.trick == 4) {
            // RECOVERED FS revert upright DISTTOCOG leaf (B_FS_REVERT); crouch-height graph selection is not ported.
            if (skater_bank_->has_clip("R_TURN_180SLIDE_FS_N_0_N")) {
                a.actor.play(*skater_bank_, "R_TURN_180SLIDE_FS_N_0_N", 0.f, false, false, policy_.ai_blend);
                a.move = Move::revert;
            }
        }
    }
    static Mat4 rotation_only(Mat4 m) { m[12] = m[13] = m[14] = 0.f; return m; }
    static Mat4 transposed_rotation(const Mat4& m) {
        Mat4 t = m;
        for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) t[c * 4 + r] = m[r * 4 + c];
        t[12] = t[13] = t[14] = 0.f; t[3] = t[7] = t[11] = 0.f; t[15] = 1.f;
        return t;
    }
    static void leader_board(const AiSlot& a, std::vector<Mat4>& board) {
        if (!a.board_rest && a.move == Move::ride && a.regular_stance && a.air_board_q) {
            // The clip board's rotation in the recorded board frame, taken once while riding regular (INFERRED rest).
            const Mat4 board_frame = rotation_only(pose_matrix(*a.air_board_q, {0.f, 0.f, 0.f}));
            a.board_rest = render::multiply(transposed_rotation(board_frame), rotation_only(board[0]));
        }
        if (!a.air_board_q || !a.board_rest) return;
        Mat4 pose = render::multiply(rotation_only(pose_matrix(*a.air_board_q, {0.f, 0.f, 0.f})), *a.board_rest);
        pose[12] = board[0][12]; pose[13] = board[0][13]; pose[14] = board[0][14];
        for (auto& m : board) m = pose;
    }
    // Retail SetTrickIntent / SetPerFrameAerialTrickIntents for class-4 scorables (research FTL_LEADER "Reda animation parity audit"): bsgrab
    // (54), bsgrab_right (57, TweakX 1) and bsgrab_down (55, TweakY -1) hold RightAirGrab, gnd_bsgrab (67) holds the ground grab. The stock
    // graph then plays its grab trees (INTO / CYC / OUT, tweaks) on top of the air state. Other grab kinds (mute, nose, tail, stale,
    // seatbelt) keep the clip bridge until their intents are mapped.
    // Class 9 powerslide / class 11 revert (stock graph, npc_graph_smoke "revert intent" / "slide held"): fspowerslide holds Sliding +
    // RightSlide with a one-tick RightSlideStart (SL_FS_INTO -> SL_FS_OUT), fsrevert holds SlideFs180 for ~0.5 s (B_FS_REVERT; held longer it
    // re-enters). Only the FS variants seen in the retail lines are mapped; BS names fall back to the clip bridge.
    bool graph_slide_intents(AiSlot& a, const AiPathNode& n) {
        const auto nm = leader_trick_names_.find(n.trick);
        if (nm == leader_trick_names_.end()) return false;
        a.grab_intents.clear();
        a.pulse_intents.clear();
        // Retail powerslide intents (doc 26 sec. 5): LeftSlide = -0.42 AND RightSlide = +0.42 together, no Sliding, a one-tick Start pulse. Retail picks the Start
        // side from the sign of its steering error; the kinematic leader takes it from the recorded FS / BS name instead (HOST).
        // Harness: the Start side picks FS / BS through the actor's absolute mirrored state (mirrored: Left = SL_FS, un-mirrored: Left = SL_BS).
        const bool mirrored = leader_graph_->mirrored();
        const bool fs_slide = nm->second == "fspowerslide", bs_slide = nm->second == "bspowerslide";
        const bool fs_revert = nm->second == "fsrevert", bs_revert = nm->second == "bsrevert";
        a.slide_trick_pulse = false;
        if (fs_slide || bs_slide) {
            a.grab_intents = {{"LeftSlide", -0.42f}, {"RightSlide", 0.42f}};
            a.slide_left_start = fs_slide == mirrored;
            a.slide_hold = 0.8f; a.slide_pulse = true; // PROVISIONAL hold (the retail line ends the slide with event 2 / path deviation)
        } else if (fs_revert || bs_revert) { // StartRevertTrick 8246A1E8: Trick plus SlideFs180 (scorable 4) or SlideBs180 (5), by the name alone
            a.grab_intents = {{fs_revert ? "SlideFs180" : "SlideBs180", 1.f}};
            a.slide_hold = 0.5f; a.slide_pulse = false; a.slide_trick_pulse = true; // B_FS_REVERT plays ~0.5 s; longer re-enters
        } else return false;
        a.slide_pending = true;
        return true;
    }
    // Class 5: the stock motion graph enters Grinding when the filtered physical state is grind and IsGrinding grindName matches (MotionGraph
    // OnBoard.Grinding.<NAME>, MotionGraphIncludes/Grinds/Grinds.xml). The grind names are the scorable names upper-cased (bs_50_50 -> BS_50_50).
    bool graph_grind_start(AiSlot& a, const AiPathNode& n) {
        const auto nm = leader_trick_names_.find(n.trick);
        if (nm == leader_trick_names_.end()) return false;
        std::string up;
        for (char c : nm->second) up.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        a.grind_name = up;
        return true;
    }
    // The recorded deck's +Z (previous update) against the node's horizontal velocity; keeps the last answer when the two are not clearly opposed or aligned
    // (slow, a turn, a board mid-rotation).
    static bool geometric_fakie(const AiSlot& a, const AiPathNode& n) {
        const float vx = n.velocity[0], vz = n.velocity[2], zx = a.raw_forward[0], zz = a.raw_forward[1];
        const float v = std::hypot(vx, vz), z = std::hypot(zx, zz);
        if (v < 0.005f || z < 0.2f) return a.geo_fakie; // 0.005 m per line frame = 0.3 m/s
        const float cosine = (vx * zx + vz * zz) / (v * z);
        if (cosine < -0.5f) return true;
        if (cosine > 0.5f) return false;
        return a.geo_fakie;
    }
    bool graph_grab_intents(AiSlot& a, const AiPathNode& n) {
        const auto nm = leader_trick_names_.find(n.trick);
        if (nm == leader_trick_names_.end()) return false;
        const std::string& name = nm->second;
        a.grab_intents.clear();
        if (name == "bsgrab" || name == "bsgrab_right" || name == "bsgrab_down") {
            a.grab_intents.push_back({"RightAirGrab", 1.f});
            if (name == "bsgrab_right") a.grab_intents.push_back({"TweakX", 1.f});
            if (name == "bsgrab_down") a.grab_intents.push_back({"TweakY", -1.f});
        } else if (name == "gnd_bsgrab") {
            a.grab_intents.push_back({"GroundBSGrab", 1.f});
        } else return false;
        return true;
    }
    void ai_end_trick(AiSlot& a, std::size_t) {
        if (a.leader && !a.grind_name.empty()) { a.grind_name.clear(); return; }
        if (a.leader && !a.grab_intents.empty() && !a.slide_pending) { a.grab_intents.clear(); a.pulse_intents.clear(); a.held_timer = -1.f; return; }
        if (a.move == Move::trick_into || a.move == Move::trick_cycle) {
            if (!a.trick_out.empty() && skater_bank_->has_clip(a.trick_out)) {
                a.actor.play(*skater_bank_, a.trick_out, 0.f, false, false, policy_.ai_blend);
                a.move = Move::trick_out;
            }
        } else if (a.move == Move::grind || a.move == Move::slide) ride(a, policy_.ride_blend);
    }
    // Clips from the line: the pop's ground half then air half, held to the landing; a grab cycle in the air; pushing
    // strokes when the line speeds up (PathController::Update 8246FA30's push rule), else riding.
    void ensure_leader_graph() {
        if (leader_graph_ || graph_failed_ || !diag_.leader_graph || graph_assets_.empty() || graph_data_.empty()) return;
        std::string why;
        std::filesystem::path root = graph_assets_;
        if (!std::filesystem::exists(root / "private/stock/data/anim/OnBoard.abin") && std::filesystem::exists("private/stock/data/anim/OnBoard.abin")) root = ".";
        leader_graph_ = npc_graph::GraphDriver::load(root, graph_data_, why, leader_is_regular());
        if (!leader_graph_) { graph_failed_ = true; std::cout << "MISSION_LEADER graph pose unavailable: " << why << '\n'; }
        else std::cout << "MISSION_LEADER graph pose: stock Action/Motion graphs drive ground riding (leader_graph=off disables)" << '\n';
    }
    bool leader_is_regular() const { return diag_.leader_regular && leader_regular_data_; }
    bool leader_graph_ready() const { return leader_graph_ && !graph_failed_ && !leader_graph_->locals().empty() && skater_bank_ && leader_graph_->locals().size() == skater_bank_->bone_names().size(); }
    // Ground riding from the stock graphs. The line supplies what the retail PathController turns into intents (research 03 F-R02..R07):
    // push when the recorded speed 30 frames ahead is above the current one, brake when it is below, turn from the heading error to
    // a look-ahead node (npc_intents.hpp). PROVISIONAL: the +-3 % push / brake dead band (the inner thresholds of GeneratePushIntents
    // 8246B4C8 / GenerateBrakeIntents 8246B810 are not recovered), the 15-frame steering look-ahead and the sign of the heading error.
    // The graph ticks at 60 Hz.
    void graph_locomotion(AiSlot& a, std::size_t i, bool air) {
        const auto& nodes = a.line->nodes;
        auto ahead = [&](unsigned frames) { std::size_t j = i; unsigned n = 0; while (j + 1 < nodes.size() && n < frames) n += nodes[++j].frames; return j; };
        const std::size_t js = ahead(policy_.push_lookahead), jt = ahead(15);
        const auto& n = nodes[i];
        const float rate = a.leader ? leader_rate_ : 1.f;
        const float v = 60.f * std::hypot(n.velocity[0], n.velocity[2]), desired = 60.f * std::hypot(nodes[js].velocity[0], nodes[js].velocity[2]);
        // GetPushDirection 82468FC0: the effective deck Z (deck Z negated while board_flipped), negated again while IsRidingFakie. CalculatePathDeviation
        // 8246AA00 measures the steering error from it, GeneratePushIntents tests the velocity against it.
        const float eff_sign = leader_graph_->board_flipped() ? -1.f : 1.f;
        const float eff_x = a.raw_forward[0] * eff_sign, eff_z = a.raw_forward[1] * eff_sign;
        const float dir_sign = leader_graph_->riding_fakie() ? -1.f : 1.f;
        const float push_x = eff_x * dir_sign, push_z = eff_z * dir_sign;
        float err = 0.f;
        if (v > 0.5f) {
            const float tx = nodes[jt].position[0] - n.position[0], tz = nodes[jt].position[2] - n.position[2];
            if (std::hypot(tx, tz) > 0.05f) {
                // HOST deviation from 8246AA00 (doc 33 sec. 7): retail measures from the push direction of its OWN physical deck, which answers its
                // turn intent, so the error settles. This leader's deck is the recorded one, whose per-node yaw wobble made the error (and Turn /
                // BodySpin / KickTurn) flip sign 35-48 times a minute (npc_line_replay: user-visible jitter). The travel heading is what the deck
                // settles to in retail; it flips 3-10 times a minute. The push direction still gates the push (moving_with_push_dir).
                err = std::atan2(tx, tz) - std::atan2(n.velocity[0], n.velocity[2]);
                while (err > 3.14159265f) err -= 6.2831853f;
                while (err < -3.14159265f) err += 6.2831853f;
            }
        }
        npc_graph::Signals s;
        s.speed = v * rate;
        // UpdateRidingFakie 82BB2330 reads the deck velocity against the effective deck Z; the driver applies the actor's flipped state to this sign.
        a.geo_fakie = geometric_fakie(a, n);
        s.fakie = a.geo_fakie;
        s.grind = a.grind_name;
        s.offboard = (n.flags & 8) != 0;
        if (!s.grind.empty()) air = false; // a grind rides a rail: ground-side observations, grind physical state
        // GenerateSpeedIntents 8246BAA8 -> GeneratePushIntents / GenerateBrakeIntents (doc 22 sec. 10, npc_intents.hpp). `desired` is the line's speed at the
        // look-ahead node; the rubber band scales the replay rate, which scales the measured and the desired speed alike.
        npc_intents::SpeedInputs si;
        si.speed = n.velocity[0] * eff_x + n.velocity[2] * eff_z < 0.f ? -v : v;
        si.desired = desired;
        { const float dx = nodes[js].position[0] - n.position[0], dz = nodes[js].position[2] - n.position[2], run = std::hypot(dx, dz);
          si.gradient = run > 1e-4f ? (nodes[js].position[1] - n.position[1]) / run : 0.f; }
        si.heading_error = err;
        si.moving_with_push_dir = n.velocity[0] * push_x + n.velocity[2] * push_z >= 0.f;
        si.first_node = i == 0;
        // CheckForImpendingTrick 824691A0 / CheckForImpendingOffBoard 824690B0: the next event and the next off-board node within 60 frames.
        std::size_t next_event = nodes.size();
        for (std::size_t j = i + 1; j < nodes.size() && (a.line->time[j] - a.seconds) * 60.f < 60.f; ++j)
            if (nodes[j].event == 1) { next_event = j; break; }
        si.event_within_40 = next_event < nodes.size() && (a.line->time[next_event] - a.seconds) * 60.f < 40.f;
        if ((n.flags & 8) == 0)
            for (std::size_t j = i + 1; j < nodes.size() && (a.line->time[j] - a.seconds) * 60.f < 60.f; ++j)
                if (nodes[j].flags & 8) { si.offboard_within_60 = true; break; }
        const bool push = npc_intents::push_intent(si, attrs_);
        s.brake = npc_intents::brake_intent(si, attrs_);
        s.push = push;
        // Push foot (GeneratePushIntents 82469790: RightPush when two stance booleans of the skater animation component differ, else LeftPush; no alternation).
        // Harness (SMOKE_FOOT, SMOKE_MIRRORPUSH, SMOKE_GOOFY): RightPush is the regular push exactly while the actor is mirrored.
        s.push_right = leader_graph_->mirrored() != a.foot_flip;
        s.new_push = push; // GeneratePushIntents writes NewPush with Pushing and the foot on every call (harness: the same stroke sequence as a one-tick pulse)
        a.graph_pushing = push;
        s.turn = a.grind_name.empty() ? npc_intents::turn_intent(err, attrs_) : 0.f;
        if (air) { s.push = s.new_push = false; s.brake = 0.f; s.turn = 0.f; a.graph_pushing = false; }
        // No push / brake while a held grab, slide or revert intent is active (telemetry graph slide: a brake intent next to Sliding / SlideFs180).
        if (s.offboard) { s.brake = 0.f; s.push = false; s.new_push = false; a.graph_pushing = false; } // walking: no push / brake intents
        if (!a.grab_intents.empty() || !a.grind_name.empty()) { s.brake = 0.f; s.push = false; s.new_push = false; a.graph_pushing = false; }
        // Tricks: retail writes AnticMag = 1 and AnticAngle = 0 (Ollie anticipation; pi for a nollie) every update while a pop is impending
        // (CheckForImpendingTrick: the next event within 60 frames) and the controller is not pushing, |steering error| < 45 degrees and not in a
        // manual (GeneratePerFrameTrickIntents 824696B8; doc 26 sec. 1). The same pair is used for flips and shuvits. The stock graph turns it into
        // B_ANTIC_INTO / B_ANTIC_CYC and the trick pulse then leaves through FromAntic (npc_graph_smoke SMOKE_TRICK=1).
        if (!a.trick_active && !air && !s.push && !s.new_push && a.grab_intents.empty() && a.grind_name.empty() && !s.offboard && std::fabs(err) < 0.7853982f && next_event < nodes.size()
            && (nodes[next_event].trick_class == 1 || nodes[next_event].trick_class == 2)) {
            // AI::IsNollieType 82469048: the scorable's name starts with N / n.
            const auto nm = leader_trick_names_.find(nodes[next_event].trick);
            if (nm != leader_trick_names_.end() && !npc_graph::gesture_for_scorable(nm->second).empty()) {
                s.antic_mag = 1.f;
                s.antic_angle = !nm->second.empty() && (nm->second[0] == 'n' || nm->second[0] == 'N') ? 3.14159265f : 0.f;
            }
        }
        // GeneratePerFrameTrickIntents 824696B8: Crouch from the node's flag bit 1 while not pushing, not anticipating and in no trick state.
        s.crouch = (n.flags & 2) != 0 && !s.push && !s.new_push && s.antic_mag <= 0.f && !a.trick_active && a.grab_intents.empty() && a.grind_name.empty() && !s.offboard;
        if (a.slide_pending && !air) { // first grounded update: the slide / revert starts now
            a.slide_pending = false;
            a.held_timer = a.slide_hold;
            if (a.slide_pulse) a.pulse_intents = {{a.slide_left_start ? "LeftSlideStart" : "RightSlideStart", 1.f}};
            // StartRevertTrick is a one-shot and state 11 writes nothing per frame (doc 26 sec. 4): Trick + SlideFs180 / SlideBs180 for one tick, no hold,
            // so pushing is not blocked after it (npc_graph_smoke SMOKE_REVERT_HOLD=0 plays the same B_*_REVERT as the 0.5 s hold).
            if (a.slide_trick_pulse) { a.pulse_intents = {{"Trick", 1.f}}; a.pulse_intents.insert(a.pulse_intents.end(), a.grab_intents.begin(), a.grab_intents.end()); a.grab_intents.clear(); a.held_timer = -1.f; }
        }
        if (a.held_timer > 0.f) { a.held_timer -= ai_dt_; if (a.held_timer <= 0.f) { a.grab_intents.clear(); a.held_timer = -1.f; } }
        s.held = a.slide_pending ? std::vector<std::pair<std::string, float>>{} : a.grab_intents;
        s.pulses = a.pulse_intents;
        a.pulse_intents.clear();
        if (a.trick_active) {
            if (a.trick_pulse) { s.trick = a.gesture; s.trick_start = true; s.trick_height = a.trick_height; a.trick_pulse = false; }
            if (air) a.trick_seen_air = true;
            else if (a.trick_seen_air && !a.trick_pulse) a.trick_active = false; // landed
        }
        if (air) {
            std::size_t j = i;
            while (j + 1 < nodes.size() && (nodes[j].flags & 4)) ++j;
            s.air = true;
            s.time_to_land = std::max(0.f, a.line->time[j] - a.seconds);
        }
        a.sig = std::string(s.push ? "P" : "") + (s.brake ? "B" : "") + (s.antic_mag > 0.f ? "A" : "") + (s.trick_start ? "T" : "") + (s.air ? "^" : "") + (s.hold_pattern ? "H" : "") + (s.held.empty() ? "" : "G");
        a.graph_accum += ai_dt_;
        try {
            while (a.graph_accum >= 1.f / 60.f) { leader_graph_->tick(1.f / 60.f, s); s.trick_start = false; s.pulses.clear(); a.graph_accum -= 1.f / 60.f; }
        } catch (const std::exception& e) {
            graph_failed_ = true;
            std::cout << "MISSION_LEADER graph pose failed, back to the clip bridge: " << e.what() << '\n';
            ride(a, policy_.ride_blend);
            return;
        }
        a.actor.set_external(*skater_bank_, leader_graph_->locals(), policy_.ride_blend);
        a.move = Move::ride;
    }
    // While a clip bridge plays a trick / air / grind, the graph keeps ticking silently on the matching ground / air observations so that
    // at touchdown it is already in its air state: the pose then hands over to the retail landing (BLEND_LAND -> BTREE_RIDING, npc_graph_smoke
    // "land") instead of a fixed 0.2 s crossfade into a fresh ride loop (research 19 A10 / D-10). The trick itself still uses the clip bridge.
    void graph_background(AiSlot& a, std::size_t i, bool air) {
        const auto& nodes = a.line->nodes;
        const auto& n = nodes[i];
        npc_graph::Signals s;
        s.speed = 60.f * std::hypot(n.velocity[0], n.velocity[2]) * (a.leader ? leader_rate_ : 1.f);
        s.fakie = a.geo_fakie;
        s.air = air;
        if (air) {
            std::size_t j = i;
            while (j + 1 < nodes.size() && (nodes[j].flags & 4)) ++j;
            s.time_to_land = std::max(0.f, a.line->time[j] - a.seconds);
        }
        a.graph_accum += ai_dt_;
        try {
            while (a.graph_accum >= 1.f / 60.f) { leader_graph_->tick(1.f / 60.f, s); a.graph_accum -= 1.f / 60.f; }
        } catch (const std::exception& e) {
            graph_failed_ = true;
            std::cout << "MISSION_LEADER graph pose failed, back to the clip bridge: " << e.what() << '\n';
        }
    }
    void ai_locomotion(AiSlot& a, std::size_t i, bool air) {
        const auto& nodes = a.line->nodes;
        switch (a.move) {
        case Move::pop:
            if (a.actor.finished()) {
                a.actor.play(*skater_bank_, a.trick + "_A", 0.f, false); a.move = Move::air;
                // INFERRED: fit the air half to the line's remaining air so the catch lands on the landing node.
                // Played at 1x, a long air clip was cut mid-flip at touchdown and the ride blend read as a dark catch.
                if (a.leader) {
                    const auto& ns = a.line->nodes;
                    std::size_t j = a.node;
                    while (j + 1 < ns.size() && !(ns[j].flags & 4) && a.line->time[j] - a.seconds < 1.f) ++j;
                    while (j + 1 < ns.size() && (ns[j].flags & 4)) ++j;
                    const float left = a.line->time[j] - a.seconds;
                    const float length = ClipBank::duration(*a.actor.clip);
                    if (left > 0.05f && length > 0.f) a.actor.rate = std::clamp(length / left, 0.5f, 3.f);
                }
            }
            return;
        case Move::trick_into:
            if (a.actor.finished() && !a.trick_cycle.empty()) { a.actor.play(*skater_bank_, a.trick_cycle, 0.f, true); a.move = Move::trick_cycle; }
            return;
        case Move::trick_cycle:
            return;
        case Move::trick_out:
            if (a.actor.finished()) { a.trick_cycle.clear(); a.trick_out.clear(); if (air) a.move = Move::air; else ride(a, policy_.ride_blend); }
            return;
        case Move::grind:
        case Move::slide:
            return;
        case Move::revert:
            if (a.actor.finished()) ride(a, policy_.ride_blend);
            return;
        case Move::air:
            if (!air && (a.airborne || a.actor.finished())) ride(a, policy_.ride_blend); // landed
            return;
        default: break;
        }
        if (a.leader && leader_graph_ready() && !(a.switch_stance && diag_.leader_switch_clip)) { graph_locomotion(a, i, air); return; }
        if (air) return; // off a drop without a trick event: keep rolling
        std::size_t j = i;
        unsigned ahead = 0;
        while (j + 1 < nodes.size() && ahead < policy_.push_lookahead) ahead += nodes[++j].frames;
        const auto& n = nodes[i];
        const float v = 60.f * std::hypot(n.velocity[0], n.velocity[2]), desired = 60.f * std::hypot(nodes[j].velocity[0], nodes[j].velocity[2]);
        const float tx = nodes[j].position[0] - n.position[0], tz = nodes[j].position[2] - n.position[2];
        const float norm = std::hypot(tx, tz) * std::hypot(n.velocity[0], n.velocity[2]);
        const bool aligned = norm > 0.f && (tx * n.velocity[0] + tz * n.velocity[2]) / norm > std::cos(policy_.push_heading_deg * 0.017453293f);
        const bool push = v < policy_.push_ratio * desired && aligned;
        switch (a.move) {
        case Move::ride:
            if (!push) break;
            a.push_set = v > policy_.push_high_speed ? "R_PUSHHSP_LSTR_N_0_" : "R_PUSHLSP_LSTR_N_0_";
            a.actor.play(*skater_bank_, a.push_set + "INTO", 0.f, false, false, policy_.push_into_blend);
            a.move = Move::push_into;
            ++ai_pushes_;
            break;
        case Move::push_into:
            // Retail PushStart -> PushContact (B_PUSH_CYC1) -> PushCycle (B_PUSH_CYC2) -> PushContact ... (sequence transitions).
            if (a.actor.finished()) { a.actor.play(*skater_bank_, a.push_set + "CYC1", 0.f, false); a.push_alt = true; a.move = Move::push; }
            break;
        case Move::push:
            if (!a.actor.finished()) break;
            if (push) { a.actor.play(*skater_bank_, a.push_set + (a.push_alt ? "CYC2" : "CYC1"), 0.f, false); a.push_alt = !a.push_alt; } // another stroke
            else {
                a.actor.play(*skater_bank_, a.push_set.starts_with("R_PUSHHSP") ? "R_PUSH_H_N_OUT_BACK" : "R_PUSH_L_N_OUT_BACK", 0.f, false, false, policy_.push_out_blend);
                a.move = Move::push_out;
            }
            break;
        case Move::push_out:
            if (a.actor.finished()) ride(a, policy_.ride_blend);
            break;
        default: break;
        }
    }
    // PathController::AdvanceAndBranch 8246D3C0 at the last node: FindNewPath 8246C7F8 takes the lines with a node within
    // ai_join_radius of the skater and joins the best (PickBestPath, cost not recovered: Policy::ai_join_remaining) at
    // that node. False when there is none.
    bool join_line(AiSlot& a) {
        const auto& end = a.line->nodes.back();
        const auto& at = end.position;
        const float r = policy_.ai_join_radius, r2 = r * r;
        const auto d2 = [&](const std::array<float, 3>& p) { const float x = p[0] - at[0], y = p[1] - at[1], z = p[2] - at[2]; return x * x + y * y + z * z; };
        const AiPath* best = nullptr;
        std::size_t best_node = 0;
        float best_d2 = r2;
        for (const auto& path : lines_->paths) {
            if (&path == a.line || path.nodes.size() < 2) continue;
            bool outside = false;
            for (unsigned k = 0; k < 3; ++k) outside = outside || at[k] < path.aabb_min[k] - r || at[k] > path.aabb_max[k] + r;
            if (outside || d2(path.nodes.back().position) <= r2) continue;
            bool taken = false;
            for (const auto& other : ais_) taken = taken || (other.active && other.line == &path);
            if (taken) continue;
            for (std::size_t k = 0; k + 1 < path.nodes.size(); ++k) {
                const auto& n = path.nodes[k];
                const float d = d2(n.position);
                if (d > best_d2 || path.seconds() - path.time[k] < policy_.ai_join_remaining) continue;
                if (n.velocity[0] * end.velocity[0] + n.velocity[2] * end.velocity[2] <= 0.f) continue;
                best = &path;
                best_node = k;
                best_d2 = d;
            }
        }
        if (!best) return false;
        const auto last = sample_path(*a.line, a.line->seconds());
        a.join_q = a.airborne ? last.skater : last.board;
        a.join_p = last.position;
        a.join_time = 0.f;
        a.line = best;
        a.seconds = best->time[best_node];
        a.node = best_node;
        a.at_end = false;
        ++ai_joins_;
        return true;
    }
    static std::array<float, 4> turned_180(const std::array<float, 4>& q) { return {-q[2], q[3], q[0], -q[1]}; } // 180 degrees about local Y
    AiSlot* leader_slot() { for (auto& a : ais_) if (a.leader) return &a; return nullptr; }
    void place_leader(AiSlot& a, std::size_t link) {
        leader_link_ = link;
        a.line = leader_route_.at(link);
        a.seconds = 0.f;
        a.node = 0;
        a.airborne = a.at_end = false;
        a.pinned = false;
        a.foot_flip = diag_.leader_goofy;
        a.skel_valid = false;
        a.deck_turn = false;
        a.join_time = -1.f;
        if (!a.active) a.fade = 0.f; // a new Actor (SkaterManager::SpawnAi 82598600)
        ride(a, 0.f);
        const auto sample = sample_path(*a.line, 0.f);
        a.actor.world = pose_matrix(sample.board, sample.position);
        a.active = true;
    }
    // The leader's next link (the route stands in for FindNewPath on the challenge lines), eased like a join.
    bool next_leader_link(AiSlot& a) {
        if (leader_link_ + 1 >= leader_route_.size()) return false;
        auto last = sample_path(*a.line, a.line->seconds());
        if (a.deck_turn) last.board = turned_180(last.board);
        a.join_q = a.airborne ? last.skater : last.board;
        a.join_p = last.position;
        a.join_time = 0.f;
        a.seconds -= a.line->seconds();
        a.line = leader_route_[++leader_link_];
        { const auto first = sample_path(*a.line, 0.f);
          const Mat4 m0 = pose_matrix(last.board, {0.f, 0.f, 0.f}), m1 = pose_matrix(first.board, {0.f, 0.f, 0.f});
          a.deck_turn = m0[8] * m1[8] + m0[10] * m1[10] < 0.f; } // the new link is read turned when its recorded deck opposes the deck the leader is riding
        a.node = 0;
        a.at_end = false;
        return true;
    }
    // Opt-in observation (Diagnostics::telemetry): one CSV row per AI update, after the pose is placed. Never changes state
    // other than the telemetry fields. Speed is the horizontal displacement over this update's dt; yaw is the world matrix's
    // +Z heading (rad, 0 = +Z); line_t is the position on the line in seconds; rate is the leader's rubber-band playback rate.
    void write_telemetry(AiSlot& a, std::size_t slot, float dt, std::uint8_t flags) {
        if (!telemetry_) {
            telemetry_ = std::make_unique<std::ofstream>(diag_.telemetry, std::ios::out | std::ios::trunc);
            if (!*telemetry_) { diag_.telemetry.clear(); return; }
            *telemetry_ << "time,frame,slot,leader,x,y,z,speed,yaw,link,node,line_t,rate,move,clip,clip_t,clip_rate,blend,airborne,flags,join_t,dt,sig\n";
        }
        static const char* const names[] = {"ride", "push_into", "push", "push_out", "pop", "air", "trick_into", "trick_cycle", "trick_out", "grind", "slide", "revert"};
        const auto& w = a.actor.world;
        float speed = 0.f;
        if (a.tele_has && dt > 0.f) speed = std::hypot(w[12] - a.tele_prev[0], w[14] - a.tele_prev[2]) / dt;
        a.tele_prev = {w[12], w[13], w[14]};
        a.tele_has = true;
        *telemetry_ << telemetry_clock_ << ',' << frame_ << ',' << slot << ',' << (a.leader ? 1 : 0) << ',' << w[12] << ',' << w[13] << ',' << w[14] << ','
                    << speed << ',' << std::atan2(w[8], w[10]) << ',' << (a.leader ? leader_link_ : 0) << ',' << a.node << ',' << a.seconds << ','
                    << (a.leader ? leader_rate_ : 1.f) << ',' << names[static_cast<int>(a.move)] << ',' << (a.actor.external && leader_graph_ ? "graph:" + leader_graph_->tree_name() + "/" + leader_graph_->state_name() : a.actor.clip ? a.actor.clip->name : std::string("-")) << ','
                    << a.actor.time << ',' << a.actor.rate << ',' << a.actor.blend << ',' << (a.airborne ? 1 : 0) << ',' << int(flags) << ',' << a.join_time << ',' << dt << ',' << a.sig << '\n';
    }
    void update_ai(float dt, const std::array<float, 3>& origin, const std::array<float, 3>& player, const Settings& settings) {
        telemetry_clock_ += dt;
        ai_dt_ = dt;
        const bool usable = skater_bank_ && lines_;
        const auto allowed = [&](const AiSlot& a) { return a.leader ? skater_bank_ != nullptr : usable && (a.reserved || settings.ai_skaters); };
        for (std::size_t k = 0; k < ais_.size(); ++k) {
            auto& a = ais_[k];
            if (!a.active) continue;
            const float dx = a.actor.world[12] - origin[0], dy = a.actor.world[13] - origin[1], dz = a.actor.world[14] - origin[2];
            if (!allowed(a) || (!a.leader && dx * dx + dy * dy + dz * dz > policy_.ai_unspawn * policy_.ai_unspawn)) { // 3D (8245D520)
                a.active = false;
                a.gone = allowed(a) ? "unspawn 120 m" : "not allowed";
                continue;
            }
            a.fade = std::min(1.f, a.fade + dt);
            if (a.leader && a.pinned) continue; // objectives_shared pins path motion, but presentation opacity still advances
            if (a.leader) {
                float s = 0.f;
                if (leader_follower_ && leader_band_.max > leader_band_.min) {
                    const auto& n = a.line->nodes[std::min(a.node, a.line->nodes.size() - 1)];
                    const float ox = (*leader_follower_)[0] - a.actor.world[12], oy = (*leader_follower_)[1] - a.actor.world[13], oz = (*leader_follower_)[2] - a.actor.world[14];
                    const float d = std::sqrt(ox * ox + oy * oy + oz * oz);
                    // CalculateRubberBandingForFollow 8246F300 (npc_intents.hpp, unit-tested): the same scalar as before.
                    npc_intents::AiSkaterAttributes attrs;
                    attrs.rubber_min = leader_band_.min;
                    attrs.rubber_max = leader_band_.max;
                    attrs.rubber_wipeout = leader_band_.wipeout;
                    s = npc_intents::follow_rubber_band(d, n.velocity[0] * ox + n.velocity[1] * oy + n.velocity[2] * oz < 0.f, leader_follower_wiping_, attrs);
                }
                leader_rate_ = 1.f + leader_band_.scale * s;
                a.seconds += dt * leader_rate_;
            } else a.seconds += dt;
            if (a.seconds >= a.line->seconds() && !(a.leader ? next_leader_link(a) : join_line(a))) { // TU3 keeps searching every update at the last node
                if (!a.at_end) { a.at_end = true; ride(a, policy_.ride_blend); }
                a.seconds = a.line->seconds(); // HOST: holds the last node (TU3's physical skater rolls on)
            }
            if (a.join_time >= 0.f) a.join_time += dt;
            const auto i = node_at(*a.line, a.seconds);
            for (std::size_t n = a.node + 1; n <= i; ++n) {
                if (a.line->nodes[n].event == 1) ai_trick(a, n);
                else if (a.line->nodes[n].event == 2 && a.leader) ai_end_trick(a, n);
            }
            a.node = i;
            const bool air = (a.line->nodes[i].flags & 4) != 0;
            if (a.leader) { // switch riding follows the line's flag on the ground; re-enter the ride leaf when it changes
                const bool sw = ((a.line->nodes[i].flags & 1) != 0) != a.deck_turn && (a.line->nodes[i].flags & 8) == 0; // stance survives the air (flags 5): it only flipped back for the airborne ticks before
                if (sw != a.switch_stance) { a.switch_stance = sw; if (a.move == Move::ride && diag_.leader_switch_clip) ride(a, policy_.ride_blend); }
            }
            if (a.leader && leader_graph_ready() && a.move != Move::ride && a.move != Move::push_into && a.move != Move::push && a.move != Move::push_out) graph_background(a, i, air);
            ai_locomotion(a, i, air);
            a.airborne = air;
            a.actor.advance(*skater_bank_, dt);
            // On the ground the body rides the board frame (slopes, banks); in the air the skater frame (level, along the
            // travel), so the clip's board flips without turning the body.
            auto sample = sample_path(*a.line, a.seconds);
            if (a.deck_turn) { sample.board = turned_180(sample.board); sample.flags ^= 1; }
            // Node::GetMatrix (TU3 82453AD0 / 82453C58) uses the skater quaternion for bit-3 off-board samples.
            // The effective board basis negates X and Z on switch/fakie bit 0 (82453A58).
            // INFERRED (Claude 2026-11-03): airborne samples (bit 2) also use the skater quaternion. The recorded board
            // quaternion carries the flip/shuvit spin, and the pop clips already animate the board, so rooting the body
            // in the board frame folded Reda over mid-kickflip (work/ftl-claude-verify-20261103/leadercam/dense).
            // The leader is always rooted in the recorded skater frame and its board follows the recorded board
            // quaternion (leader_board): slides, grinds and flips turn the board under a body that faces the travel.
            // Diagnostics leader_frame=board: retail's per-tick target is the effective BOARD orientation (Node::GetMatrix
            // 82453AD0 via 82453A58: X / Z negated on flag 0x01); the skater quaternion is only used when placing onto an
            // off-board node (82453C58). Default since 2026-11-09 (ground yaw within 0.3 deg mean of the skater frame on PCU Tour, screenshots identical).
            const bool board_frame_leader = a.leader && diag_.leader_frame_board && !(sample.flags & (4 | 8));
            const bool skater_frame = (a.leader && !board_frame_leader) || (sample.flags & 8) || (sample.flags & 4);
            auto q = skater_frame ? sample.skater : sample.board;
            a.raw_forward = {pose_matrix(sample.board, {0.f, 0.f, 0.f})[8], pose_matrix(sample.board, {0.f, 0.f, 0.f})[10]};
            const bool graph_pose = a.leader && a.actor.external && leader_graph_ready();
            // A clip-bridge pose stands on the effective deck frame (82453A58: X / Z negated on the node's flag bit 0).
            if (!graph_pose && !skater_frame && (sample.flags & 1)) q = {-q[2], q[3], q[0], -q[1]};
            auto p = sample.position;
            if (a.join_time >= 0.f) { // easing from the previous line's last pose
                const float w = std::clamp(a.join_time / policy_.ai_join_blend, 0.f, 1.f);
                if (w >= 1.f) a.join_time = -1.f;
                const float sign = a.join_q[0] * q[0] + a.join_q[1] * q[1] + a.join_q[2] * q[2] + a.join_q[3] * q[3] < 0.f ? -1.f : 1.f;
                float len = 0.f;
                for (unsigned c = 0; c < 4; ++c) { q[c] = a.join_q[c] + (sign * q[c] - a.join_q[c]) * w; len += q[c] * q[c]; }
                for (auto& v : q) v /= std::sqrt(std::max(len, 1e-12f));
                for (unsigned c = 0; c < 3; ++c) p[c] = a.join_p[c] + (p[c] - a.join_p[c]) * w;
            }
            // The graph's skeleton root. Riding, the effective root follows the effective deck; effective deck = deck turned 180 degrees while board_flipped
            // (GetEffectiveTransform 82C01BF8) and effective root = skeleton root turned 180 degrees while mirrored (GetEffectiveRoot 82BE3650). With
            // board_flipped = bit31 != mirrored the two cancel to: skeleton root = deck, turned 180 degrees while bit 31 is set. Both bits belong to the graph, so root
            // and pose always change together.
            if (graph_pose && !skater_frame && leader_graph_->board_backward()) q = {-q[2], q[3], q[0], -q[1]};
            // The recorded skater quaternion carries the recorded actor's own mirrored state, so it can be turned 180 degrees against what this actor needs: keep
            // whichever of the two turns continues the skeleton's facing through takeoff, flips, landing and off-board stretches.
            if (a.leader && skater_frame && a.skel_valid) {
                const Mat4 fm = pose_matrix(q, {0.f, 0.f, 0.f});
                if (fm[8] * a.skel_forward[0] + fm[10] * a.skel_forward[1] < 0.f) q = {-q[2], q[3], q[0], -q[1]};
            }
            { const Mat4 fm = pose_matrix(q, {0.f, 0.f, 0.f}); a.skel_forward = {fm[8], fm[10]}; a.skel_valid = true; }
            a.actor.world = pose_matrix(q, p);
            // Leader air board (INFERRED): the recorded board quaternion carries the real flip spin; the pop clip's
            // board bone does not complete the catch (it reads as a dark catch), so the board follows the line in the air.
            a.air_board_q.reset();
            a.regular_stance = (sample.flags & 1) == 0;
            if (a.leader && (sample.flags & 8) == 0) a.air_board_q = sample.board;
            if (!diag_.telemetry.empty()) write_telemetry(a, k, dt, sample.flags);
        }
        ai_clock_ += dt;
        if (ai_clock_ < policy_.ai_spawn_period) return; // spawning once a second
        ai_clock_ = 0.f;
        for (int pass = 0; pass < 2; ++pass) // called skaters first
        for (std::size_t k = 0; k < ais_.size(); ++k) {
            auto& a = ais_[k];
            if (a.active || a.leader || !allowed(a) || a.reserved != (pass == 0)) continue;
            std::vector<const AiPath*> candidates; // lines starting on the 60..90 m ring, not in use
            for (const auto& path : lines_->paths) {
                if (path.nodes.size() < 2) continue;
                bool taken = false;
                for (const auto& other : ais_) taken = taken || (other.active && other.line == &path);
                const auto& n = path.nodes.front().position;
                // GetPathsInDistanceRange 82459480: the 3D distance^2 to node 0 (824595CC vmsum3fp128), min^2 <= d^2 <= max^2
                const float dx = n[0] - origin[0], dy = n[1] - origin[1], dz = n[2] - origin[2], r2 = dx * dx + dy * dy + dz * dz;
                // CalculateAmbientPathScore 8245C018 rejects a path whose node 0 is within 5 m of a human skater.
                const float px = n[0] - player[0], py = n[1] - player[1], pz = n[2] - player[2];
                const bool clear = px * px + py * py + pz * pz > policy_.ai_spawn_clear * policy_.ai_spawn_clear;
                if (!taken && clear && r2 >= policy_.ai_spawn_min * policy_.ai_spawn_min && r2 <= policy_.ai_spawn_max * policy_.ai_spawn_max) candidates.push_back(&path);
            }
            if (candidates.empty()) return;
            // HOST: a random candidate; TU3 8245C548 keeps the one with the smallest CalculateAmbientPathScore (not ported).
            a.line = candidates[std::uniform_int_distribution<std::size_t>(0, candidates.size() - 1)(rng_)];
            a.seconds = 0.f;
            a.node = 0;
            a.airborne = false;
            a.at_end = false;
            a.join_time = -1.f;
            a.fade = 0.f; // a new Actor (SkaterManager::SpawnAi 82598600)
            ride(a, 0.f);
            const auto sample = sample_path(*a.line, 0.f);
            a.actor.world = pose_matrix(sample.board, sample.position);
            a.active = true;
            return; // one a second
        }
    }

    // ==== capture diagnostics (Diagnostics above) ====
    void stand_in(float dt, const std::array<float, 3>& player, std::array<float, 3>& at, std::array<float, 3>& velocity) {
        const float h = diag_.stand_in_heading * 0.017453293f, dx = std::sin(h), dz = std::cos(h);
        if (!stand_in_start_) stand_in_start_ = player;
        stand_in_travel_ += diag_.stand_in * dt;
        if (test_ped_ && stand_in_travel_ > diag_.ahead + 6.f) {
            const auto& p = peds_[*test_ped_];
            if (p.mode == Mode::walk || p.mode == Mode::idle) { stand_in_travel_ = 0.f; peds_[*test_ped_].active = false; test_ped_.reset(); }
        }
        const auto& s = *stand_in_start_;
        at = {s[0] + dx * stand_in_travel_, s[1], s[2] + dz * stand_in_travel_};
        velocity = {dx * diag_.stand_in, 0.f, dz * diag_.stand_in};
    }
    void place_test_pedestrian(const std::array<float, 3>& player, const std::array<float, 3>& velocity, const GroundProbe& ground) {
        const float speed = std::hypot(velocity[0], velocity[2]);
        if (speed < 2.f || peds_.empty() || !ped_bank_) return;
        const float fx = velocity[0] / speed, fz = velocity[2] / speed;
        if (test_ped_) { // keep it until the skater has passed it and it is done reacting
            const auto& p = peds_[*test_ped_];
            const float ahead = (p.actor.world[12] - player[0]) * fx + (p.actor.world[14] - player[2]) * fz;
            if (frame_ % 30 == 0)
                std::cout << "LIVING_WORLD_DIAG skater " << player[0] << ',' << player[2] << " speed " << speed << " test pedestrian ahead " << ahead << " beside "
                          << (p.actor.world[12] - player[0]) * fz - (p.actor.world[14] - player[2]) * fx << " mode " << static_cast<int>(p.mode) << '\n';
            if (p.active && (ahead > -5.f || !(p.mode == Mode::walk || p.mode == Mode::idle))) return;
        }
        std::size_t k = test_ped_ ? *test_ped_ : 0;
        if (!test_ped_) while (k < peds_.size() && peds_[k].active) ++k;
        if (k == peds_.size()) k = 0;
        // left of the travel: the travel turned +90 degrees about +Y
        const float x = player[0] + fx * diag_.ahead + fz * diag_.side, z = player[2] + fz * diag_.ahead - fx * diag_.side;
        const auto y = ground(x, player[1] + 3.f, z, 10.f);
        if (!y) return;
        auto& p = peds_[k];
        p.actor.world = yaw_matrix(std::atan2(fx, fz) + diag_.face * 0.017453293f, x, *y, z);
        start_idle(p, 0.f);
        p.timer = 1e9f; // stands until it reacts
        if (!p.active) dress(p.look, true);
        p.active = true;
        test_ped_ = k;
        std::cout << "LIVING_WORLD_DIAG test pedestrian " << p.recipe << " at " << x << ',' << *y << ',' << z << " (skater " << player[0] << ','
                  << player[1] << ',' << player[2] << " velocity " << velocity[0] << ',' << velocity[1] << ',' << velocity[2] << ")\n";
    }
    void send_test_pedestrian(const std::array<float, 3>& player, const std::array<float, 3>& velocity) {
        if (!nav_ || !ped_bank_ || peds_.empty() || std::hypot(velocity[0], velocity[2]) > policy_.avoid_min_speed) return;
        if (test_ped_) toward_min_ = std::min(toward_min_, std::hypot(peds_[*test_ped_].actor.world[12] - player[0], peds_[*test_ped_].actor.world[14] - player[2]));
        if (frame_ < toward_next_) return;
        if (test_ped_) std::cout << "LIVING_WORLD_DIAG walking test pedestrian closest approach " << toward_min_ << " m\n";
        toward_next_ = frame_ + 900;
        toward_min_ = 1e9f;
        const float d = diag_.toward;
        for (int tries = 0; tries < 8; ++tries) {
            const float a = static_cast<float>(toward_turn_++ % 8) * 0.7853982f, dx = std::sin(a), dz = std::cos(a);
            const auto from = nav_->locate(player[0] - dx * d, player[1], player[2] - dz * d, 1.f, 2.5f);
            const auto to = nav_->locate(player[0] + dx * d, player[1], player[2] + dz * d, 1.f, 2.5f);
            if (!from || !to || !nav_->raycast(*from, *to)) continue;
            std::size_t k = test_ped_ ? *test_ped_ : 0;
            if (!test_ped_) while (k < peds_.size() && peds_[k].active) ++k;
            if (k == peds_.size()) k = 0;
            auto& p = peds_[k];
            p.actor.world = yaw_matrix(std::atan2(dx, dz), from->position[0], from->position[1], from->position[2]);
            if (!p.active) dress(p.look, true);
            p.active = true;
            start_walk(p, 0.f);
            p.timer = 1e9f;
            p.path = {to->position};
            p.corner = 0;
            p.target = to->position;
            p.resume = false;
            p.give_way_cooldown = 0.f;
            test_ped_ = k;
            std::cout << "LIVING_WORLD_DIAG walking test pedestrian " << p.recipe << " from " << from->position[0] << ',' << from->position[2] << " to "
                      << to->position[0] << ',' << to->position[2] << " through the skater at " << player[0] << ',' << player[2] << '\n';
            return;
        }
    }
    bool freeze_moment() {
        const auto& f = diag_.freeze;
        const auto at = [](const Pedestrian& a, float fraction) { return a.clip && a.time >= fraction * ClipBank::duration(*a.clip); };
        if (f.starts_with("ped_"))
            for (std::size_t k = 0; k < peds_.size(); ++k) {
                const auto& p = peds_[k];
                if (!p.active || (test_ped_ && k != *test_ped_)) continue;
                if ((f == "ped_avoid" && p.mode == Mode::avoid && at(p.actor, 0.4f)) || (f == "ped_fall" && p.mode == Mode::fall && at(p.actor, 0.6f)) ||
                    (f == "ped_down" && p.mode == Mode::down && p.timer < policy_.recovery_time - 0.3f) ||
                    (f == "ped_getup" && p.mode == Mode::getup && at(p.actor, 0.5f))) return true;
            }
        if (f.starts_with("ai_"))
            for (std::size_t k = 0; k < ais_.size(); ++k) {
                const auto& a = ais_[k];
                if (!a.active) continue;
                const bool flip = !a.trick.starts_with("OLLIE") && !a.trick.starts_with("NOLLIE");
                if ((f == "ai_air" && a.move == Move::air && a.airborne && at(a.actor, 0.35f)) || (f == "ai_push" && a.move == Move::push && at(a.actor, 0.4f)) ||
                    (f == "ai_flip" && flip && a.move == Move::air && a.airborne && at(a.actor, 0.3f)) ||
                    (f == "ai_grab" && a.move == Move::trick_cycle && a.actor.time > 0.3f)) { focus_ai_ = k; return true; }
            }
        if (f == "car_stop")
            for (const auto& c : cars_) if (c.active && c.braking_for_skater && c.speed < 0.5f) return true;
        return false;
    }
    // Camera eye and target for `follow` (nullopt: leave the camera alone).
    std::optional<std::array<float, 6>> follow_view() const {
        const auto view = [](const Mat4& w, float side, float back, float up, float look_up, float look_ahead) {
            return std::array<float, 6>{w[12] + w[0] * side - w[8] * back, w[13] + up, w[14] + w[2] * side - w[10] * back,
                                        w[12] + w[8] * look_ahead, w[13] + look_up, w[14] + w[10] * look_ahead};
        };
        if (diag_.follow == "drive" && drive_) { // a gameplay-like camera behind the stand-in the population follows
            const auto& p = *drive_;
            const float speed = std::hypot(drive_velocity_[0], drive_velocity_[2]);
            const float fx = speed > 0.f ? drive_velocity_[0] / speed : 0.f, fz = speed > 0.f ? drive_velocity_[2] / speed : 1.f;
            return std::array<float, 6>{p[0] - fx * 5.f, p[1] + 2.2f, p[2] - fz * 5.f, p[0] + fx * 3.f, p[1] + 1.f, p[2] + fz * 3.f};
        }
        if (diag_.follow == "ai") {
            const AiSlot* a = focus_ai_ && ais_[*focus_ai_].active ? &ais_[*focus_ai_] : nullptr;
            for (const auto& s : ais_) if (!a && s.active && s.move != Move::ride) a = &s;
            for (const auto& s : ais_) if (!a && s.active) a = &s;
            if (a) return view(a->actor.world, 3.f, 1.f, 1.1f, 0.8f, 0.f);
        } else if (diag_.follow == "ped") {
            const PedSlot* p = test_ped_ && peds_[*test_ped_].active ? &peds_[*test_ped_] : nullptr;
            for (const auto& s : peds_) if (!p && s.active) p = &s;
            if (p) return view(p->actor.world, 3.f, -2.f, 1.3f, 0.8f, 0.f);
        } else if (diag_.follow == "car") {
            const CarSlot* c = nullptr;
            for (const auto& s : cars_) if (!c && s.active && s.braking_for_skater) c = &s;
            for (const auto& s : cars_) if (!c && s.active) c = &s;
            if (c) return view(c->vehicle.world, 7.f, -2.f, 2.5f, 0.8f, 5.f);
        }
        return std::nullopt;
    }
    Diagnostics diag_ = Diagnostics::from_environment();
    bool frozen_ = false;
    std::optional<std::size_t> test_ped_, focus_ai_;
    std::optional<std::array<float, 3>> stand_in_start_;
    float stand_in_travel_ = 0.f;

    Policy policy_;
    RayProbe ray_;
    const NavMesh* nav_ = nullptr;
    std::size_t nav_paths_ = 0, nav_failures_ = 0, nav_off_mesh_ = 0; // diagnostics
    std::size_t give_ways_ = 0, turn_asides_ = 0, separations_ = 0, overlap_updates_ = 0; // diagnostics: pedestrian-pedestrian situations
    std::array<std::size_t, 3> separations_by_state_{}; // pairs pushed apart: both walking, one standing, both standing
    static float cross(float ux, float uz, float vx, float vz) { return ux * vz - uz * vx; } // > 0: v is left of u (x / z)
    const Census* census_ = nullptr;
    const Roads* roads_ = nullptr;
    std::vector<PedSlot> peds_;
    std::optional<std::array<float, 3>> character_lod_;
    mutable std::size_t lod_switches_ = 0;
    std::vector<CarSlot> cars_;
    std::vector<AiSlot> ais_;
    const ClipBank* ped_bank_ = nullptr;
    std::array<int, 6> collision_bones_{-1, -1, -1, -1, -1, -1}; // Hips, Neck, RightArm, RightForeArm, LeftArm, LeftForeArm
    bool physics_contacts_ = false;
    std::size_t contacts_ = 0;
    const ClipBank* skater_bank_ = nullptr;
    const AiPaths* lines_ = nullptr;
    std::vector<const AiPath*> leader_route_; // ==== missions ==== the leader's challenge line chain and its current link
    std::size_t leader_link_ = 0;
    std::unordered_map<int, std::string> leader_trick_names_;
    std::size_t leader_exact_pops_ = 0;
    std::optional<LeaderHelperRig> leader_helpers_;
    bool leader_regular_data_ = true; // PROVISIONAL default for a model without a roster row
    RubberBand leader_band_{};
    std::optional<std::array<float, 3>> leader_follower_;
    bool leader_follower_wiping_ = false;
    float leader_rate_ = 1.f;
    std::vector<std::string> flips_, nollie_flips_;
    std::string ollie_, nollie_;
    std::array<float, 3> centre_{};         // the pedestrian census centre (shifted ahead with speed)
    std::array<float, 3> vehicle_centre_{}; // the vehicle census centre (shift 0: the skater)
    mutable std::optional<std::array<float, 3>> eye_; // the camera the population was last posed for (the AI origin)
    std::optional<std::array<float, 3>> drive_; // diagnostics drive=1: the stand-in the population follows
    std::array<float, 3> drive_velocity_{};
    float speed_kmh_ = 0.f;
    // ==== replay ==== the last recorded frame (spawn ids) and the shared crossfade / external poses per pedestrian slot
    mutable ReplayFrame replay_last_;
    mutable std::uint32_t replay_spawns_ = 0;
    mutable std::vector<std::shared_ptr<const std::vector<anim::Sqt>>> replay_from_, replay_external_;
    std::uint64_t frame_ = 0;
    std::uint64_t toward_next_ = 0; // ped_toward: the next send, its heading, the closest approach so far
    unsigned toward_turn_ = 0;
    float toward_min_ = 1e9f;
    float ai_clock_ = 1.f;
    npc_intents::AiSkaterAttributes attrs_;
    std::unique_ptr<npc_graph::GraphDriver> leader_graph_; // the stock graphs for the leader's ground riding
    std::filesystem::path graph_assets_, graph_data_;
    bool graph_failed_ = false;
    float ai_dt_ = 0.f;
    std::unique_ptr<std::ofstream> telemetry_; // Diagnostics::telemetry
    double telemetry_clock_ = 0.0;             // simulated seconds since the first AI update (sum of dt)
    bool filled_ = false;
    std::size_t avoids_ = 0, knockdowns_ = 0, skater_stops_ = 0, ai_pushes_ = 0, ai_pops_ = 0, ai_joins_ = 0;
    std::size_t road_changes_ = 0; // diagnostics events=1: vehicles moving onto another road or passage
    std::mt19937 rng_{0x5EED5u}; // fixed seed: runs repeat (the TU3 living-world random stream is not recovered)
};

} // namespace skate3::viewer::living_world
