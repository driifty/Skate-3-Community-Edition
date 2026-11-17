#pragma once
// ==== career story ==== the follow leader as a PHYSICAL skater (user 2026-11-17: "Physical Reda now").
//
// Retail's AI skater is an ordinary skater actor: its own board physics, its own Action / Motion graphs, fed the intents a pad
// would write by AI::PathController (Actor::GenerateActionGraphIntents 82594310 -> PathController::Update 8246FA30), plus a small
// per-tick pull of the board toward the recorded line (Skate 2: AIPhysicsInput / Skateboard::UpdateAIPathFollowing; the Skate 2
// Rust port's ai/path_controller.rs and physics/board/control/skateboard_ai_path_following.rs). The porting spec is the session
// notes' rust-ai-controller-spec.md; TU3's own path assist: tu3-ai-path-physics.md.
//
// This owner (stage 1, HOST where marked) runs:
//   - a second DeckLab (the board only: no SkaterAssembly, no DMO pool) on the shared collision world,
//   - a second GraphSkater whose pad intents are replaced by the controller's (GraphSkater::set_intent_override),
//   - the viewer's HOST owner path for the graph's pops (main.cpp, --host-air-owner: PrepareJump opens the takeoff, `jump`
//     launches through Toolkit_CalcGroundJump 82D93618, landing on wheel contact), the launch velocity then set to the line's
//     recorded one (HOST stand-in for retail's trajectory selector taking the AI path's recorded trajectory, AIPathIsUseable /
//     LaunchAIPath),
//   - the graph's own truck targets and push velocity on the ground (HOST: the game's ground riding owner, ground_riding.hpp,
//     is stage 1b),
//   - SkeletonRootFrames (82BE0318) for the body's placement on the simulated board.
// Not yet: grinds (ViewerGrind), wipeouts, off-board walking (stage 3).
#include "graph_skater.hpp"
#include "skeleton_root.hpp"
#include "board_animation.hpp"
#include "offboard_owner.hpp"
#include "living_world_system.hpp"
#include "skate3/animation_pose.hpp"
#include "skate3/deck_lab.hpp"
#include "skate3/ground_jump.hpp"
#include "skate3/joint_builder.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <iostream>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace skate3::viewer::physical_leader {
namespace gs = skate3::viewer::graph_skater;
namespace rf = skate3::viewer::reference;
namespace lw = skate3::viewer::living_world;
namespace bp = skate3::viewer::offboard_owner::board_pose;

// ai_skater / physics_ai default values of the retail db.big (session notes tu3-ai-path-physics.md section 4: RECOVERED; HOST: written
// here, not read from db.big at run time yet).
struct Tuning {
    float full_turn_deg = 18.f;        // RECOVERED FED24A60BD8606F7 (TurnOnGround)
    float push_gate_deg = 40.f;        // RECOVERED 86923C104D12B528
    float brake_gate_deg = 40.f;       // RECOVERED 8AC7C8337D661E2E
    float full_brake = 0.1f;           // RECOVERED 7E7024BDA5C28868
    float manual = 0.5f;               // RECOVERED 742E1EE3337D654E (CalculateManualIntentValue)
    float deviation_blend_distance = 1.f;  // RECOVERED: hard-coded 1.0 in CalculatePathDeviation (not an attribute in TU3)
    float off_path_distance = 2.f, off_path_min_speed = 4.f; // RECOVERED OffPathDistanceForMinimumSpeed / OffPathMinimumSpeed
    float join_distance = 0.5f, leave_distance = 1.f;        // RECOVERED JoinPathDistance / LeavePathDistance
    float off_path_flag = 0.4f;        // RECOVERED BlendToPath 8246DB50: +945 set past 0.4 m when not comfortable (only the position pull then)
    float velocity_blend = 0.5f, max_velocity_adjust = 0.2f; // RECOVERED physics_ai default +4 / +0 (UpdateAIPathFollowing 82C05EC0)
    float position_blend = 1.f, max_position_adjust = 0.02f; // RECOVERED physics_ai +12 / +8
    float heading_blend = 0.5f, max_heading_deg = 2.f;       // RECOVERED physics_ai +20 / +16
    int settle_ticks = 30;             // the Rust port's full_reset (num_frames_left_until_settled)
};

class Leader final : public lw::PhysicalLeaderIo {
public:
    static std::shared_ptr<Leader> create(const research::DeckProfile& deck, const gs::Paths& paths, const research::SkaterProfile& parts,
                                          const CollisionWorld& world, std::string& why) {
        auto graph = gs::GraphSkater::load(paths, parts, deck, why);
        if (!graph) return nullptr;
        auto leader = std::shared_ptr<Leader>(new Leader(deck, std::move(graph), world, paths.physics_mode));
        return leader;
    }

    void start(const std::vector<const lw::AiPath*>& route, const std::optional<std::array<float, 16>>& spawn,
               const std::unordered_map<int, std::string>& names, bool regular) override {
        route_ = route;
        names_ = names;
        link_ = 0;
        t_ = 0.f;
        predicted_ = 0.f;
        joined_ = false;
        done_ = false;
        settle_ = tuning_.settle_ticks;
        air_ = takeoff_ = false;
        current_class_ = 0;
        manual_ = 0.f;
        held_.clear();
        fired_.clear();
        grinding_ = false;
        recorded_launch_.reset();
        accumulator_ = 0.f;
        out_ = {};
        if (route_.empty() || route_.front()->nodes.empty()) return;
        const auto& line = *route_.front();
        // The deck on the start slot (SpawnAIAtLocation / RepositionAI), at the line's deck height; without a slot on node 0.
        bp::M deck = rf::kIdentity;
        if (spawn) {
            const auto& m = *spawn;
            for (int c = 0; c < 4; ++c) deck[c] = {m[c * 4], m[c * 4 + 1], m[c * 4 + 2], 0.f};
        } else {
            const auto s = lw::sample_path(line, 0.f);
            const auto m = lw::pose_matrix(s.board, s.position);
            for (int c = 0; c < 4; ++c) deck[c] = {m[c * 4], m[c * 4 + 1], m[c * 4 + 2], 0.f};
            if (s.flags & 1) for (int c : {0, 2}) for (int k = 0; k < 3; ++k) deck[c][k] = -deck[c][k];
        }
        deck[3][1] = lw::sample_path(line, 0.f).position[1] + 0.02f;
        deck[3][3] = 0.f;
        lab_.reset({deck[3][0], deck[3][1], deck[3][2]});
        bp::set_board_transform(lab_, deck);
        lab_.enter_ground();
        lab_.restore_linear_drag();
        graph_->set_natural_stance(regular);
        graph_->reset_host_trackers();
        graph_->reset_reckoning({deck[2][0], deck[2][1], deck[2][2], 0.f});
        roots_ = rf::SkeletonRootFrames{};
        roots_.initialize_heading = true;
        board_animation_ = rf::BoardAnimation{};
        prepared_jump_ = {};
        last_ = gs::TickOutput{};
        started_ = true;
        std::cout << "PHYSICAL_LEADER start on " << route_.size() << " link(s) at " << deck[3][0] << ',' << deck[3][1] << ',' << deck[3][2]
                  << " (board physics + own graphs, AI intents; settles " << settle_ << " ticks)" << std::endl;
    }

    void update(float dt, bool pinned, const std::optional<std::array<float, 3>>& follower, bool follower_wiping, const Band& band) override {
        if (!started_) return;
        accumulator_ += dt;
        int ticks = 0;
        while (accumulator_ >= kTick && ticks < 4) { accumulator_ -= kTick; ++ticks; tick(pinned, follower, follower_wiping, band); }
        if (ticks == 4) accumulator_ = 0.f;
        publish();
    }
    const Output& output() const override { return out_; }
    const Tuning& tuning() const { return tuning_; }
    Tuning& tuning() { return tuning_; }

private:
    static constexpr float kTick = 1.f / 60.f;
    static constexpr float kPopLatency = 13.f / 60.f; // Trick pulse -> `jump` attribute on the stock graph (run phys1: 12 ticks) + the launch tick
    using V3 = std::array<float, 3>;
    static float f(std::uint32_t w) { return std::bit_cast<float>(w); }
    static float dot(const V3& a, const V3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
    static V3 sub(const V3& a, const V3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
    static float length(const V3& a) { return std::sqrt(dot(a, a)); }
    static float wrap(float a) { return std::remainder(a, 6.2831853f); }
    static float yaw(const V3& v) { return std::atan2(v[0], v[2]); }

    Leader(const research::DeckProfile& deck, std::unique_ptr<gs::GraphSkater> graph, const CollisionWorld& world, std::size_t mode)
        : lab_(deck), graph_(std::move(graph)), world_(world), physics_mode_(mode) {
        board_animation_settings_ = rf::BoardAnimationSettings::load(graph_->collections());
    }

    // ---- the line: route links, positions and velocities by recorded seconds
    const lw::AiPath& line() const { return *route_[link_]; }
    // The line point `ahead` seconds after `t` on the current link, running on into the next links.
    lw::AiPathSample sample_ahead(float t, float ahead, V3* velocity = nullptr) const {
        std::size_t k = link_;
        float s = t + ahead;
        while (s > route_[k]->seconds() && k + 1 < route_.size()) { s -= route_[k]->seconds(); ++k; }
        const auto& path = *route_[k];
        s = std::clamp(s, 0.f, path.seconds());
        if (velocity) {
            const auto& n = path.nodes[lw::node_at(path, s)];
            *velocity = {n.velocity[0] * 60.f, n.velocity[1] * 60.f, n.velocity[2] * 60.f};
        }
        return lw::sample_path(path, s);
    }
    // The spatial projection of `p` onto the line near `t` (the approximated node, path.rs approximated_node_index): the nearest point of
    // the segments around t's node, as recorded seconds; `distance` the metres from it.
    float project(const V3& p, float t, float& distance) const {
        const auto& path = line();
        const auto n = path.nodes.size();
        if (n < 2) { distance = length(sub(p, path.nodes.front().position)); return 0.f; }
        const std::size_t i = lw::node_at(path, t);
        const std::size_t lo = i > 0 ? i - 1 : 0, hi = std::min(n - 2, i + 4);
        float best = 1e30f, best_t = t;
        for (std::size_t j = lo; j <= hi; ++j) {
            const auto& a = path.nodes[j].position;
            const auto& b = path.nodes[j + 1].position;
            const V3 ab = sub(b, a), ap = sub(p, a);
            const float l2 = dot(ab, ab);
            const float r = l2 > 1e-6f ? std::clamp(dot(ap, ab) / l2, 0.f, 1.f) : 1.f;
            const V3 q{a[0] + ab[0] * r, a[1] + ab[1] * r, a[2] + ab[2] * r};
            const float d = length(sub(p, q));
            if (d < best) { best = d; best_t = path.time[j] + r * (path.time[j + 1] - path.time[j]); }
        }
        distance = best;
        return best_t;
    }
    std::string name_of(int trick) const { const auto i = names_.find(trick); return i == names_.end() ? std::string() : i->second; }
    float manual_value(const lw::AiPathNode& n) const {
        const auto name = name_of(n.trick);
        return name.find("nose") != std::string::npos ? tuning_.manual : -tuning_.manual;
    }

    // ---- one 60 Hz tick
    void tick(bool pinned, const std::optional<std::array<float, 3>>& follower, bool follower_wiping, const Band& band) {
        const auto& d = lab_.body();
        const V3 position{f(d[4]), f(d[5]), f(d[6])}, velocity{f(d[8]), f(d[9]), f(d[10])};
        const float flip = last_.board_flipped ? -1.f : 1.f;
        V3 forward{f(d[24]) * flip, 0.f, f(d[26]) * flip};          // the effective deck Z, flattened
        { const float l = length(forward); if (l > 1e-4f) for (auto& v : forward) v /= l; }
        V3 push = forward;
        if (last_.riding_fakie) for (auto& v : push) v = -v;         // ACT:119 push_direction: negated riding fakie
        const float speed = dot(velocity, push);

        // The approximated / predicted points (update_nodes, PC:1331).
        float off = 0.f;
        float approx = project(position, std::max(t_, predicted_ - 2.f * kTick), off);
        if (approx >= line().seconds() - 2.f * kTick && link_ + 1 < route_.size()) { // the link's end: the next link (FindNewPath on the route)
            ++link_;
            approx = project(position, 0.f, off);
            predicted_ = -1.f; // the crossing window starts at the new link's beginning
            if (grinding_) end_grind("link end");
        }
        if (link_ + 1 >= route_.size() && approx >= line().seconds() - 2.f * kTick) done_ = true;
        t_ = approx;
        off_ = off;
        const auto& node = line().nodes[lw::node_at(line(), t_)];
        // calculate_path_width_ratio (PC:1704): the width on the side the deck is on (left / right of the line's direction), and the
        // narrowest over the next four nodes for the comfortable test. Units 1/50 m (width_left byte 37, width_right byte 38).
        float width = 0.5f, narrowest = 0.5f;
        {
            V3 dir{node.velocity[0], 0.f, node.velocity[2]};
            const auto at = lw::sample_path(line(), t_).position;
            const V3 offset = sub(position, at);
            const bool left = dir[2] * offset[0] - dir[0] * offset[2] > 0.f; // cross(dir, up) . offset < 0 with +X the line's left
            const auto side = [&](const lw::AiPathNode& n) { const float w = static_cast<float>(left ? (n.width & 0xFF) : (n.width >> 8)) * 0.02f; return w > 1e-4f ? w : 0.5f; };
            width = side(node);
            narrowest = width;
            const std::size_t i = lw::node_at(line(), t_);
            for (std::size_t j = i + 1; j < line().nodes.size() && j <= i + 4; ++j) narrowest = std::min(narrowest, side(line().nodes[j]));
        }
        narrowest_ = narrowest;
        if (joined_ && off > width && off > tuning_.leave_distance) { joined_ = false; std::cout << "PHYSICAL_LEADER left the line (" << off << " m off, width " << width << ")" << std::endl; }
        if (!joined_ && (t_ > 1e-3f) && (off < width || off < tuning_.join_distance)) {
            joined_ = true;
            std::cout << "PHYSICAL_LEADER joined the line at link " << link_ << " t " << t_ << " (" << off << " m off)" << std::endl;
        }

        // Rubber band (CalculateRubberBandingForFollow 8246F300, PC:1286).
        float band_scalar = 0.f;
        if (follower && band.max > band.min) {
            const V3 o = sub(*follower, position);
            const float dist = length(o);
            if (dist > band.min) band_scalar = dist >= band.max ? 1.f : (dist - band.min) / (band.max - band.min);
            if (dot(push, o) < 0.f) band_scalar = -band_scalar;
            if (follower_wiping && band_scalar - band.wipeout >= 0.f) band_scalar = band.wipeout;
        }
        const auto adjusted = [&](float desired) { return desired * (1.f + band.scale * band_scalar); };

        // The predicted point: one frame ahead at the adjusted speed (update_predicted_node, PC:1773).
        V3 node_velocity{};
        sample_ahead(t_, 0.f, &node_velocity);
        const float line_speed = length(node_velocity);
        const float frames = line_speed > 1e-3f ? adjusted(line_speed) / line_speed : 1.f;
        const float last_predicted = predicted_;
        predicted_ = t_ + frames * kTick;

        // Look-aheads: 2 frames (heading), 30 (speed), 45 (steering target).
        const auto soon = sample_ahead(t_, 2.f * kTick);
        V3 speed_velocity{};
        sample_ahead(t_, 30.f * kTick, &speed_velocity);
        const auto far_point = sample_ahead(t_, 45.f * kTick);

        // Deviation (calculate_path_deviation, PC:1860): the signed angle from the push direction to the line's heading two frames
        // ahead and to the 45-frame point; their mean near the line.
        const lw::Mat4 hm = lw::pose_matrix(soon.board, {0.f, 0.f, 0.f});
        V3 heading{hm[8], 0.f, hm[10]};
        if (soon.flags & 1) for (auto& v : heading) v = -v;
        if (joined_ && dot(heading, push) < 0.f) for (auto& v : heading) v = -v;
        const float along = wrap(yaw(heading) - yaw(push));
        V3 to_far = sub(far_point.position, position);
        to_far[1] = 0.f;
        const float toward = dot(to_far, to_far) > 1e-5f ? wrap(yaw(to_far) - yaw(push)) : along;
        const float deviation = off >= tuning_.deviation_blend_distance ? toward : (along + toward) * 0.5f;

        anim::input::IntentMap intents;
        std::string sig;
        const bool active = !pinned && settle_ <= 0;
        if (settle_ > 0 && (!air_)) --settle_;
        if (active && !air_) {
            // Turn (TurnOnGround 82471070): Turn = BodySpin = KickTurn = -sign(dev) min(1, |dev| / full).
            const float full = tuning_.full_turn_deg * 0.017453293f;
            float turn = std::min(1.f, std::fabs(deviation) / full);
            if (deviation > 0.f) turn = -turn;
            if (turn != 0.f) { intents.insert("Turn", turn); intents.insert("BodySpin", turn); intents.insert("KickTurn", turn); }
        }

        // Tricks (CheckForImpendingTrick 824691A0, GenerateTrickIntents 8246A2E0, GeneratePerFrameTrickIntents 824696B8).
        const auto& nodes = line().nodes;
        std::size_t impending = nodes.size();
        for (std::size_t j = lw::node_at(line(), t_) + 1; j < nodes.size() && line().time[j] - t_ < 1.f; ++j)
            if (nodes[j].event == 1) { impending = j; break; }
        if (off > 3.f) impending = nodes.size();
        if (impending < nodes.size() && fired_.count(link_ * 100000 + impending)) impending = nodes.size(); // started early (kPopLatency)
        bool pushed = false;
        if (active) { // the trick nodes the predicted point crossed this tick (trick_node_crossed: the latest; a pop only on the ground)
            std::optional<std::size_t> crossed;
            for (std::size_t j = 0; j < nodes.size(); ++j) {
                if (nodes[j].event != 1 && nodes[j].event != 2) continue;
                // A pop is started so that the graph's launch (its `jump` attribute, kPopLatency after the Trick pulse: the anticipation
                // tree's FromAntic pop) falls on the recording's first airborne node; HOST timing for retail's trajectory launch.
                float when = line().time[j];
                if (nodes[j].event == 1 && (nodes[j].trick_class == 1 || nodes[j].trick_class == 2))
                    for (std::size_t k = j; k < nodes.size() && line().time[k] - line().time[j] < 1.f; ++k)
                        if (nodes[k].flags & 4) { when = std::max(line().time[j] - 0.5f, line().time[k] - kPopLatency); break; }
                if (air_ && nodes[j].event == 1 && (nodes[j].trick_class == 1 || nodes[j].trick_class == 2)) continue;
                if (when > last_predicted && when <= predicted_ && fired_.insert(link_ * 100000 + j).second) crossed = j;
            }
            if (crossed) start_trick(*crossed, intents, deviation, sig);
        }
        if (active && current_class_ == 4 /* grab or slide: held until EndTrick */) for (const auto& [k, v] : held_) intents.insert(k, v);
        if (active && !air_) {
            // Speed (GenerateSpeedIntents 8246BAA8): the recorded speed 30 frames ahead, rubber-banded.
            float desired = length(speed_velocity);
            if (off > tuning_.off_path_distance) desired = std::max(desired, tuning_.off_path_min_speed);
            const float target = adjusted(desired);
            const float gradient = [&] { const V3 dlt = sub(sample_ahead(t_, 30.f * kTick).position, position); const float run = std::hypot(dlt[0], dlt[2]); return run > 1e-3f ? dlt[1] / run : 0.f; }();
            const bool approaching_trick = impending < nodes.size() && (line().time[impending] - t_) * 60.f < 40.f;
            if (speed < target) { // GeneratePushIntents 82469790
                const bool blocked = current_class_ == 4 || current_class_ == 8 || dot(node_velocity, push) < 0.f;
                float fraction = approaching_trick && speed > 2.f ? 0.3f : 0.95f;
                if (gradient < -0.22f) fraction *= 0.3f;
                if (!blocked && speed < fraction * target && std::fabs(deviation) < tuning_.push_gate_deg * 0.017453293f) {
                    const bool right = last_.ground.mirrored_2476_bit2 != last_.riding_fakie;
                    intents.insert(right ? "RightPush" : "LeftPush", 1.f);
                    intents.insert("NewPush", 1.f);
                    intents.insert("Pushing", 1.f);
                    pushed = true;
                    sig += 'P';
                }
            } else { // GenerateBrakeIntents 8246B810
                float fraction = 0.3f;
                if (gradient > 0.22f) fraction *= 0.4f;
                const float braking = speed * fraction;
                if (braking > target && std::fabs(deviation) < tuning_.brake_gate_deg * 0.017453293f) {
                    const float amount = std::min(1.f, (braking - target) / tuning_.full_brake);
                    intents.insert(current_class_ == 8 ? "ManualBrake" : "Brake", amount);
                    sig += 'B';
                }
            }
            // Anticipation for the whole impending window of a pop (AnticMag 1, AnticAngle 0 / pi for a nollie), not while pushing.
            if (impending < nodes.size() && (nodes[impending].trick_class == 1 || nodes[impending].trick_class == 2) && !pushed
                && std::fabs(deviation) < 0.7853982f && current_class_ != 8) {
                const auto name = name_of(nodes[impending].trick);
                intents.insert("AnticMag", 1.f);
                intents.insert("AnticAngle", !name.empty() && (name[0] == 'n' || name[0] == 'N') ? 3.14159265f : 0.f);
                sig += 'A';
            } else if ((node.flags & 2) && !pushed && current_class_ == 0) intents.insert("Crouch", 1.f);
        }
        // Manual: held in the manual; impending while airborne (or just landed) with the board adjust for it.
        if (active) {
            if (current_class_ == 8 && manual_ != 0.f) { intents.insert("Manual", manual_); sig += 'M'; }
            // HOST: once begun in the air it is held to the manual node (the recording reaches it some ticks after this leader's landing;
            // dropping it in between took the graph out of the manual it landed in).
            else if (impending < nodes.size() && nodes[impending].trick_class == 8 && (air_ || since_air_ < 5 || manual_pending_ == link_ * 100000 + impending)) {
                manual_pending_ = link_ * 100000 + impending;
                const float v = manual_value(nodes[impending]);
                intents.insert("Manual", v);
                if (air_) { intents.insert("BoardAdjustAngle", v > 0.f ? -2.677f : 0.257f); intents.insert("BoardAdjustMag", std::fabs(v)); }
                sig += 'm';
            }
        }
        for (const auto& [k, v] : pulses_) intents.insert(k, v);
        pulses_.clear();
        if (air_) sig += '^';

        // ---- the graphs
        graph_->set_intent_override(intents);
        auto phase = air_ ? (takeoff_ ? gs::PhysicalPhase::takeoff : gs::PhysicalPhase::air) : gs::PhysicalPhase::ground;
        // A grind: the grind state's PhysOut (state 400, the grind's animation name: MotionGraph OnBoard.Grinding.<NAME>) and its
        // reckoning call (the rail's heading, world up). HOST: retail's grind owner selects the family / approach / balance.
        std::optional<gs::PhysicalPublication> publication;
        std::optional<gs::GrindReckoningCall> grind_call;
        if (grinding_) {
            phase = gs::PhysicalPhase::grind;
            publication.emplace();
            publication->state_16 = 400u;
            publication->grind_name_156 = anim::encode_name(grind_name_).words;
            publication->grind_scorable_152 = grind_scorable_;
            publication->grind_family_136 = 0u;
            publication->grind_contact_318_322 = true;
            V3 rail{};
            sample_ahead(predicted_, 0.f, &rail);
            rail[1] = 0.f;
            const float l = length(rail);
            V3 rail_heading = l > 1e-3f ? V3{rail[0] / l, 0.f, rail[2] / l} : V3{f(d[24]), 0.f, f(d[26])};
            if (rail_heading[0] * f(d[24]) + rail_heading[2] * f(d[26]) < 0.f) for (auto& v : rail_heading) v = -v;
            grind_call = gs::GrindReckoningCall{{0.f, 1.f, 0.f, 0.f}, {rail_heading[0], 0.f, rail_heading[2], 0.f}, 1.f, false, false, false};
        }
        gs::TickOutput out;
        try {
            out = graph_->tick(lab_, phase, gs::Pads{}, 0, std::nullopt, publication ? &*publication : nullptr, nullptr, grind_call ? &*grind_call : nullptr);
        } catch (const std::exception& e) {
            std::cout << "PHYSICAL_LEADER graph stopped: " << e.what() << std::endl;
            started_ = false;
            return;
        }
        // Ground: the graph's own truck targets (the ported steering) and its push (82D948B8 speed change, HOST velocity).
        if (!air_) lab_.set_truck_targets({std::bit_cast<std::uint32_t>(out.truck_targets[0]), std::bit_cast<std::uint32_t>(out.truck_targets[1])});
        if (out.push_velocity) { const auto& v = *out.push_velocity; lab_.add_velocity({v[0], v[1], v[2]}); }
        prepare_jump(out);
        // The HOST owner's pop (main.cpp --host-air-owner): PrepareJump opens the takeoff, `jump` launches.
        if (!air_ && !grinding_ && (out.jump.prepare_jump || out.jump.jump)) {
            lab_.enter_air();
            air_ = takeoff_ = true;
            takeoff_tick_ = lab_.ticks();
        }
        update_roots(out, !air_);
        if (!air_) capture_board_error();
        else {
            hook_from_animation(out, takeoff_);
            if (takeoff_ && out.jump.jump) launch(out);
            if (takeoff_ && !out.doing_trick && lab_.ticks() > takeoff_tick_) land("no pop");
        }
        // The line pull (AIPhysicsInput, Skateboard::UpdateAIPathFollowing): on the ground once joined, the deck velocity toward the
        // predicted point's recorded velocity (rubber-banded) every tick; outside 0.6 of the width also toward the line itself.
        if (active && joined_ && !air_) assist(position, velocity, off, width, frames);
        if ((current_class_ == 8 || intents.contains("Manual")) && (out.tree != last_.tree || lab_.ticks() % 10 == 0)) // a manual's states (diagnostic)
            std::cout << "PHYSICAL_LEADER manual tick " << lab_.ticks() << " tree " << out.tree << " state " << out.state << " Manual "
                      << intents.get("Manual").value_or(0.f) << " air " << air_ << " speed " << speed << " off " << off << " joined " << joined_
                      << " line speed " << line_speed << std::endl;
        last_ = out;
        sig_ = sig;
        lab_.tick(world_);
        if (grinding_) run_grind(frames);
        if (air_) { since_air_ = 0; }
        else ++since_air_;
        if (air_ && !takeoff_ && lab_.ticks() > launch_tick_ + 10) {
            bool wheels = false;
            for (const auto& c : lab_.last_contacts()) wheels = wheels || (c.body_a < 4 && c.normal.y > 0.5f);
            if (wheels) land("landed");
        }
    }

    void start_trick(std::size_t k, anim::input::IntentMap& intents, float deviation, std::string& sig) {
        const auto& n = line().nodes[k];
        if (n.event == 2) { current_class_ = 0; manual_ = 0.f; held_.clear(); if (grinding_) end_grind("EndTrick"); return; }
        if (grinding_) end_grind("next trick");
        current_class_ = n.trick_class;
        manual_ = 0.f;
        held_.clear();
        const auto name = name_of(n.trick);
        switch (n.trick_class) {
        case 1: case 2: { // the pop: one tick of Trick + the gesture + GestureSpeed + TrickHeight + DontMirrorTrick (SetTrickIntent)
            std::string gesture = npc_graph::gesture_for_scorable(name);
            if (gesture.empty()) gesture = !name.empty() && (name[0] == 'n' || name[0] == 'N') ? "Nollie" : "Ollie";
            pulses_ = {{"Trick", 1.f}, {gesture, 1.f}, {"GestureSpeed", 1.f}, {"TrickHeight", 1.f}, {"DontMirrorTrick", 1.f}};
            // The recorded launch: the velocity of the line's first airborne node within a second (HOST stand-in for the
            // trajectory selector's AI path launch).
            recorded_launch_.reset();
            for (std::size_t j = k; j < line().nodes.size() && line().time[j] - line().time[k] < 1.f; ++j)
                if (line().nodes[j].flags & 4) { const auto& v = line().nodes[j].velocity; recorded_launch_ = V3{v[0] * 60.f, v[1] * 60.f, v[2] * 60.f}; break; }
            sig += 'T';
            std::cout << "PHYSICAL_LEADER trick " << gesture << " (" << name << ") at tick " << lab_.ticks() << std::endl;
            break;
        }
        case 4: // grabs: the held intents until EndTrick
            if (name == "bsgrab" || name == "bsgrab_right" || name == "bsgrab_down") {
                held_.push_back({"RightAirGrab", 1.f});
                if (name == "bsgrab_right") held_.push_back({"TweakX", 1.f});
                if (name == "bsgrab_down") held_.push_back({"TweakY", -1.f});
            } else if (name == "gnd_bsgrab") held_.push_back({"GroundBSGrab", 1.f});
            break;
        case 8: manual_ = manual_value(n); std::cout << "PHYSICAL_LEADER manual " << name << " at tick " << lab_.ticks() << std::endl; break;
        case 9: // powerslide (doc 26 sec. 5): both slide values, the Start side by the steering error's sign
            intents.insert(deviation >= 0.f ? "LeftSlideStart" : "RightSlideStart", 1.f);
            held_ = {{"LeftSlide", -0.42f}, {"RightSlide", 0.42f}};
            current_class_ = 4; // held like a grab until EndTrick
            break;
        case 11: // revert: one tick of Trick + SlideFs180 / SlideBs180 (StartRevertTrick 8246A1E8)
            pulses_ = {{"Trick", 1.f}, {name == "bsrevert" ? "SlideBs180" : "SlideFs180", 1.f}};
            current_class_ = 0;
            break;
        case 5: { // a grind: HOST stand-in for the grind owner (ViewerGrind, grind states 400..405), see run_grind
            std::string up;
            for (char c : name) up.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
            grind_name_ = up;
            grind_scorable_ = n.trick;
            grinding_ = !up.empty();
            air_ = takeoff_ = false;
            lab_.enter_ground();
            lab_.restore_linear_drag();
            if (grinding_) std::cout << "PHYSICAL_LEADER grind " << up << " at tick " << lab_.ticks() << std::endl;
            break;
        }
        default: break;
        }
    }

    // ---- the HOST owner's physics around the graph (main.cpp graph_tick, --host-air-owner)
    void prepare_jump(const gs::TickOutput& out) { // Processed704: the PrepareJump tick's ground velocity, then the slope's gravity
        const auto& d = lab_.body();
        const rf::V4 v{f(d[8]), f(d[9]), f(d[10]), 0.f};
        const rf::V4 n{out.reckoning_ground_normal[0], out.reckoning_ground_normal[1], out.reckoning_ground_normal[2], 0.f};
        const rf::V4 ground = rf::sub(v, rf::scale(n, rf::dot3(v, n)));
        if (out.jump.prepare_jump) { prepared_jump_ = ground; return; }
        const float squared = rf::dot3(ground, ground), inverse = rf::inverse_length_squared(squared, 2);
        const float len = squared == 0.f ? 0.f : squared * inverse;
        const rf::V4 direction = len > rf::bits(0x358637BDu) ? rf::V4{ground[0] * inverse, ground[1] * inverse, ground[2] * inverse, 0.f} : rf::V4{};
        const float acceleration = -direction[1] * rf::bits(0x411CCCCDu);
        for (unsigned i = 0; i < 4; ++i) prepared_jump_[i] = std::fma(direction[i] * acceleration, rf::bits(0x3C888889u), prepared_jump_[i]);
    }
    static rf::Frame frame_of(const research::PoseWords& w) { rf::Frame m{}; for (unsigned c = 0; c < 4; ++c) for (unsigned k = 0; k < 3; ++k) m[c][k] = f(w[4 * c + k]); return m; }
    rf::Frame deck_frame() const {
        const auto& d = lab_.body();
        rf::Frame deck{};
        for (unsigned c = 0; c < 3; ++c) deck[c] = {f(d[16 + 4 * c]), f(d[17 + 4 * c]), f(d[18 + 4 * c]), 0.f};
        deck[3] = {f(d[4]), f(d[5]), f(d[6]), 0.f};
        return deck;
    }
    void update_roots(const gs::TickOutput& out, bool ground) {
        const auto& d = lab_.body();
        if (ground) roots_.initialize_heading = true;
        roots_.update(deck_frame(), {f(d[8]), f(d[9]), f(d[10]), 0.f}, lab_.timestep(), frame_of(out.parts[0]), out.reckoning_system);
        graph_->set_skeleton_root(roots_.animation_to_world);
        part0_ = out.parts[0];
    }
    void capture_board_error() { board_animation_.capture_physics_error(roots_.animated_board_target(frame_of(part0_)), deck_frame()); }
    research::AnimationPoseFrame hook_from_animation(const gs::TickOutput& out, bool fast) {
        const auto raw = roots_.animated_board_target(frame_of(out.parts[0]));
        const auto target = board_animation_.apply(raw, fast, board_animation_settings_);
        research::AnimationPoseFrame pose;
        for (unsigned c = 0; c < 4; ++c) for (unsigned k = 0; k < 4; ++k) pose.board[c][k] = std::bit_cast<std::uint32_t>(target[c][k]);
        const auto com = rf::transform_point(roots_.animation_to_world, {f(out.com[0]), f(out.com[1]), f(out.com[2]), 0.f});
        for (unsigned k = 0; k < 4; ++k) pose.com[k] = std::bit_cast<std::uint32_t>(k < 3 ? com[k] : 0.f);
        lab_.set_hook_target(research::animation_board_quaternion(pose.board, research::reference_joint_build_candidate()), pose.board);
        com_ = {com[0], com[1], com[2]};
        return pose;
    }
    void launch(const gs::TickOutput& out) {
        auto in = lab_.jump_inputs(physics_mode_);
        const auto& deck = lab_.body();
        const auto put = [&](unsigned byte, float x, float y, float z) {
            in.processed[byte / 4] = std::bit_cast<std::uint32_t>(x); in.processed[byte / 4 + 1] = std::bit_cast<std::uint32_t>(y); in.processed[byte / 4 + 2] = std::bit_cast<std::uint32_t>(z); };
        const float control = out.board_flipped ? -1.f : 1.f;
        put(160, f(deck[24]) * control, f(deck[25]) * control, f(deck[26]) * control);
        put(352, f(deck[24]) * control, f(deck[25]) * control, f(deck[26]) * control);
        put(400, f(deck[8]), f(deck[9]), f(deck[10]));
        put(480, f(deck[4]), f(deck[5]), f(deck[6]));
        put(544, 0, 1, 0);
        put(576, 0, 1, 0);
        put(592, com_[0], com_[1], com_[2]);
        put(704, prepared_jump_[0], prepared_jump_[1], prepared_jump_[2]);
        in.processed[2468 / 4] = 0x00400000u | (out.jump.prepare_jump ? 0x00200000u : 0u);
        in.processed[2624 / 4] = std::bit_cast<std::uint32_t>(out.jump.jump_strength);
        in.processed[2648 / 4] = deck[37];
        { const auto& d = lab_.body(); in.processed[2656 / 4] = std::bit_cast<std::uint32_t>(std::hypot(f(d[8]), f(d[10]))); }
        const auto jump = lab_.launch_jump(in);
        if (!research::ground_jump_active(jump)) { std::cout << "PHYSICAL_LEADER jump attribute did not launch" << std::endl; return; }
        takeoff_ = false;
        launch_tick_ = lab_.ticks();
        // HOST: the line's recorded launch (retail's trajectory selector follows the AI path's recorded trajectory).
        if (recorded_launch_) {
            lab_.set_linear_velocity({(*recorded_launch_)[0], (*recorded_launch_)[1], (*recorded_launch_)[2]});
            std::cout << "PHYSICAL_LEADER pop at tick " << lab_.ticks() << ": graph velocity y " << f(jump[1]) << " m/s, recorded launch "
                      << (*recorded_launch_)[0] << ',' << (*recorded_launch_)[1] << ',' << (*recorded_launch_)[2] << std::endl;
        } else std::cout << "PHYSICAL_LEADER pop at tick " << lab_.ticks() << ": velocity y " << f(jump[1]) << " m/s (no recorded launch)" << std::endl;
        recorded_launch_.reset();
    }
    void land(const char* why) {
        lab_.enter_ground();
        lab_.restore_linear_drag();
        if (air_ && !takeoff_) std::cout << "PHYSICAL_LEADER " << why << " at tick " << lab_.ticks() << " (" << (lab_.ticks() - launch_tick_) << " ticks of air)" << std::endl;
        air_ = takeoff_ = false;
        if (current_class_ == 1 || current_class_ == 2 || current_class_ == 4) { current_class_ = 0; held_.clear(); }
    }
    // Skateboard::UpdateAIPathFollowing 82C05EC0 (TU3, after the ground solve in retail; here before this tick's solve), driven by
    // BlendToPath 8246DB50's flags: velocity every grounded joined tick unless off the path (+945: not comfortable and over 0.4 m);
    // position and heading only outside the comfortable zone (0.6 of the width). Each is blend x error, capped per tick.
    void assist(const V3& position, const V3& velocity, float off, float width, float frames) {
        V3 target_velocity{};
        const auto target = sample_ahead(predicted_, 0.f, &target_velocity);
        for (auto& v : target_velocity) v *= frames; // GeneratePhysicsInput: the rubber-banded speed
        const bool comfortable = off < width && off < 0.6f * narrowest_; // is_within_path_width && conservative ratio < 0.6
        const bool off_path = !comfortable && off > tuning_.off_path_flag;
        if (!off_path) { // DO_DECK_VELOCITY (82C05868): horizontal (the ground owns the vertical)
            V3 dv{(target_velocity[0] - velocity[0]) * tuning_.velocity_blend, 0.f, (target_velocity[2] - velocity[2]) * tuning_.velocity_blend};
            const float l = length(dv);
            if (l > tuning_.max_velocity_adjust) for (auto& v : dv) v *= tuning_.max_velocity_adjust / l;
            lab_.add_velocity({dv[0], dv[1], dv[2]});
        }
        if (comfortable) return;
        // DO_DECK_POSITION (82C056B0) and DO_DECK_ORIENTATION (82C05988): the deck moved toward the predicted point and turned toward
        // its heading about the up axis (the deck's facing kept: the target is flipped to it).
        auto deck = bp::body_matrix(lab_.board_body(6));
        V3 dp{(target.position[0] - position[0]) * tuning_.position_blend, 0.f, (target.position[2] - position[2]) * tuning_.position_blend};
        const float l = length(dp);
        if (l > tuning_.max_position_adjust) for (auto& v : dp) v *= tuning_.max_position_adjust / l;
        for (int k : {0, 2}) deck[3][k] += dp[k];
        if (!off_path) {
            const lw::Mat4 tm = lw::pose_matrix(target.board, {0.f, 0.f, 0.f});
            V3 tz{tm[8], 0.f, tm[10]};
            if (tz[0] * deck[2][0] + tz[2] * deck[2][2] < 0.f) { tz[0] = -tz[0]; tz[2] = -tz[2]; }
            const float error = wrap(yaw(tz) - std::atan2(deck[2][0], deck[2][2]));
            const float cap = tuning_.max_heading_deg * 0.017453293f;
            const float a = std::clamp(error * tuning_.heading_blend, -cap, cap);
            const float c = std::cos(a), s = std::sin(a);
            for (int axis = 0; axis < 3; ++axis) { // about world +Y (HOST: retail turns about the ground frame's up)
                const float x = deck[axis][0], z = deck[axis][2];
                deck[axis][0] = c * x + s * z;
                deck[axis][2] = -s * x + c * z;
            }
        }
        bp::set_board_transform(lab_, deck);
    }

    // HOST grind: the board carried along the recorded rail (the line's board pose and velocity at the predicted point) instead of
    // retail's grind physics (Grind 400..405 owner: ViewerGrind in the player's port). Ends at the EndTrick node, the next trick, a
    // recorded airborne node (the pop off the rail: the line's velocity there) or the link's end.
    void run_grind(float frames) {
        V3 v{};
        const auto at = sample_ahead(predicted_, 0.f, &v);
        if (at.flags & 4) { end_grind("off the rail"); return; }
        bp::M deck = rf::kIdentity;
        const auto m = lw::pose_matrix(at.board, at.position);
        for (int c = 0; c < 4; ++c) deck[c] = {m[c * 4], m[c * 4 + 1], m[c * 4 + 2], 0.f};
        if (at.flags & 1) for (int c : {0, 2}) for (int k = 0; k < 3; ++k) deck[c][k] = -deck[c][k];
        const auto& d = lab_.body();
        if (deck[2][0] * f(d[24]) + deck[2][2] * f(d[26]) < 0.f) for (int c : {0, 2}) for (int k = 0; k < 3; ++k) deck[c][k] = -deck[c][k]; // keep the deck's facing
        bp::set_board_transform(lab_, deck);
        lab_.set_linear_velocity({v[0] * frames, v[1] * frames, v[2] * frames});
    }
    void end_grind(const char* why) {
        if (!grinding_) return;
        grinding_ = false;
        std::cout << "PHYSICAL_LEADER grind " << grind_name_ << " ended (" << why << ") at tick " << lab_.ticks() << std::endl;
        V3 v{};
        const auto at = sample_ahead(predicted_, 0.f, &v);
        if (at.flags & 4) { // off the rail into the air: the recorded velocity, the air until the wheels touch
            lab_.enter_air();
            lab_.set_linear_velocity({v[0], v[1], v[2]});
            air_ = true;
            takeoff_ = false;
            launch_tick_ = lab_.ticks();
        }
        if (current_class_ == 5) current_class_ = 0;
    }

    void publish() {
        out_.valid = started_;
        if (!started_) return;
        const auto& d = lab_.body();
        lw::Mat4 deck{};
        for (int c = 0; c < 3; ++c) for (int k = 0; k < 3; ++k) deck[c * 4 + k] = f(d[16 + 4 * c + k]);
        deck[12] = f(d[4]); deck[13] = f(d[5]); deck[14] = f(d[6]); deck[15] = 1.f;
        out_.deck = deck;
        lw::Mat4 root{};
        for (int c = 0; c < 4; ++c) for (int k = 0; k < 3; ++k) root[c * 4 + k] = roots_.animation_to_world[c][k];
        root[15] = 1.f;
        out_.root = root;
        out_.pose = graph_->pose_sqt();
        out_.velocity = {f(d[8]), f(d[9]), f(d[10])};
        out_.airborne = air_;
        out_.link = link_;
        out_.line_seconds = t_;
        out_.tree = last_.tree;
        out_.off_path = off_;
        out_.sig = sig_;
    }

    research::DeckLab lab_;
    std::unique_ptr<gs::GraphSkater> graph_;
    const CollisionWorld& world_;
    std::size_t physics_mode_ = 0;
    Tuning tuning_;
    rf::SkeletonRootFrames roots_;
    rf::BoardAnimation board_animation_;
    rf::BoardAnimationSettings board_animation_settings_{};
    std::vector<const lw::AiPath*> route_;
    std::unordered_map<int, std::string> names_;
    std::size_t link_ = 0;
    float t_ = 0.f, predicted_ = 0.f, accumulator_ = 0.f, manual_ = 0.f, off_ = 0.f, narrowest_ = 0.5f;
    bool started_ = false, joined_ = false, done_ = false, air_ = false, takeoff_ = false;
    int settle_ = 0, since_air_ = 100;
    std::uint8_t current_class_ = 0;
    std::vector<std::pair<std::string, float>> held_, pulses_;
    std::set<std::size_t> fired_;
    bool grinding_ = false;
    std::size_t manual_pending_ = static_cast<std::size_t>(-1); // the manual node whose Manual began early (link x 100000 + node)
    std::string grind_name_;
    std::int32_t grind_scorable_ = -1; // the event nodes already started this run (link x 100000 + node)
    std::optional<V3> recorded_launch_;
    std::uint64_t takeoff_tick_ = 0, launch_tick_ = 0;
    rf::V4 prepared_jump_{};
    research::PoseWords part0_{};
    V3 com_{};
    gs::TickOutput last_;
    std::string sig_;
    Output out_;
};

} // namespace skate3::viewer::physical_leader
