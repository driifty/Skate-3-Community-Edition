// SPDX-License-Identifier: GPL-3.0-only
// Retail Score2 scoring for the deck viewer: physical state + the graph skater's published scoring names ->
// skate3::scoring::ScoreModule (tuned from the owned db.big vault) -> the original trickdisplay2 HUD.
// Replaces trick_feed.hpp's provisional sequence/line/multiplier. Evidence: research/SCORING_SPEC_SCORE2.md,
// research/SCORING_RETAIL_DATA_S3.md, research/SCORING_INTEGRATION.md.
// Points are only ever decided by ScoreModule; this file is the TricksBackEnd/HUD-manager glue. Adapter choices
// that are not recovered from TU3 are marked INFERRED or PROVISIONAL.
#pragma once
#include "graph_skater.hpp"
#include "scoring_retail.hpp"
#include "state_selector.hpp"
#include "trick_feed.hpp"
#include "skate3/assets/trick_display.hpp"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace skate3::viewer::graph_skater {

// Host-side facts of one 60 Hz game tick that TickOutput does not carry.
struct ScoreFrame {
    std::uint32_t physical_state = 100;           // PhysicalStateId value
    std::array<float, 3> deck_position{}, deck_velocity{};
    float deck_yaw_radians = 0.f;
    bool reset = false;                            // respawn / session reset
    // Ground below the deck (collision ray): physics surface type ((Triangle::surface >> 7) & 31, -1 = none) and height.
    int surface_below = -1;
    float height_above_ground = 0.f;
    std::uint8_t entities_under = 0;               // living world: bit 0 pedestrians, 1 vehicles, 2 AI skaters
    float side_speed = 0.f;                        // deck velocity along the deck right axis (sketchy landing test)
    int wheels_in_contact = 4;                     // physics wheel contacts (Processed2556)
};

// Per-tick facts the mission objectives read (ObjectiveLocomotion / Wipeout / Tricks natives; S2 objective_natives.rs
// semantics, INFERRED for Skate 3). Produced from the scoring module, never from controller input.
struct MissionTelemetry {
    bool in_sequence = false, sequence_completed = false, wiping_out = false, went_off_board = false;
    std::vector<std::string> tricks_completed; // scoring_trick collections of this tick's valid, non-tap ended tricks
    bool off_board = false, on_ground = false, grinding = false, manualing = false, nose_manual = false;
    float manual_length = 0, manual_time = 0, grind_length = 0, current_spin_degrees = 0;
    std::optional<float> grind_finished_length;           // a grind ended this tick (PhysOut mFinishedGrindLength)
    bool air_finished = false;                             // air reward banked this tick (mAirFinished)
    float air_spin_degrees = 0, air_height = 0; int air_body_flips = 0; // AirPeriodData of the finished air
    std::optional<float> sequence_points;                  // banked points of a sequence that finished this tick
};

class ScoreFeed {
public:
    using Localize = std::function<std::string(std::string_view)>;
    // Loads tuning and tricks from db.big. `names` supplies the localized trick names (tricks.csv).
    bool load(const std::filesystem::path& db_big, const TrickFeed* names) {
        names_ = names;
        const auto vault = assets::load_scoring_vault(db_big);
        retail_ = std::make_unique<viewer::RetailScoring>();
        viewer::fill_retail_scoring(vault, *retail_);
        for (const auto& t : vault.tricks) {
            const auto encoded = anim::encode_name(t.collection);
            ids_.emplace(encoded, static_cast<scoring::ScorableId>(t.scorable_id));
            collections_.emplace(encoded, t.collection);
            first_collection_.emplace(static_cast<scoring::ScorableId>(t.scorable_id), t.collection);
        }
        module_ = std::make_unique<scoring::ScoreModule>(retail_->tricks, retail_->tuning);
        return true;
    }
    void set_localize(Localize l) { localize_ = std::move(l); }
    // --score-trace: one TSV row per scoring tick (diagnostics).
    void set_trace(const std::filesystem::path& p) {
        trace_ = std::make_unique<std::ofstream>(p);
        *trace_ << "tick\tphys\tcollector\ttrick\tgrind\tmanual\tsketchy_anim\tside\thud\tseq_banked\tlive\tmult\tline\tevents\tanim_state\n";
    }
    bool loaded() const { return module_ != nullptr; }
    const scoring::ScoreModule& module() const { return *module_; }
    const std::string& last_log() const { return log_; }
    const std::string& current_identifier() const { return current_identifier_; }
    const MissionTelemetry& telemetry() const { return telemetry_; }
    const viewer::TrickGroups& trick_groups() const { return retail_->trick_groups; }

    // One fixed 60 Hz tick. Returns true when the display input changed.
    bool tick(const TickOutput& out, const ScoreFrame& f, assets::TrickDisplayInput& input, assets::TrickDisplayEvents& events) {
        events = {};
        log_.clear();
        scoring::FrameInput in;
        // Respawn / marker teleport: entering Teleporting 702 resets scoring like the S2 PhysOut reset
        // (Scoring2.SetResetValues 82e2a3f8 -> ScoreModule.Reset; INFERRED for Skate 3).
        const bool teleport = f.physical_state == 702u;
        in.reset = f.reset || (teleport && !was_teleporting_);
        was_teleporting_ = teleport;
        using namespace skate3::viewer::reference;
        using PS = PhysicalStateId;
        const auto ps = physical_state(f.physical_state);
        const std::uint32_t cat = f.physical_state / 100u * 100u;
        // Collector selection (S2 module_selection.rs): GROUND/AIR/GRIND/WIPEOUT categories, Handplant 600.
        // INFERRED: FootPlant 601 / Boneless 602 and the hippy jump (BipedAir 501, LandingOnDeck 503) score as air;
        // walking / running off board (500, 502) is Other, which ends the sequence (S2's Offboard collector is not ported).
        in.state = cat == 100 ? scoring::CollectorState::ground
                 : cat == 200 ? scoring::CollectorState::air
                 : cat == 300 ? scoring::CollectorState::wipeout
                 : (ps && is_grind_state(*ps)) ? scoring::CollectorState::grind
                 : scoring::CollectorState::other;
        if (ps == PS::HandPlant) in.state = scoring::CollectorState::handplant;
        if (ps == PS::FootPlant || ps == PS::Boneless || ps == PS::BipedAir || ps == PS::LandingOnDeck) in.state = scoring::CollectorState::air;
        if (ps == PS::Skitching || ps == PS::FollowPath) in.state = scoring::CollectorState::other;

        const scoring::ScorableId trick = lookup(out.score_trick), grab = lookup(out.score_grab), plant = lookup(out.score_handplant);
        // The collection actually published for each scorable id (several collections share an id).
        for (const auto* n : {&out.score_trick, &out.score_grab, &out.score_handplant})
            if (*n) if (const auto it = collections_.find(**n); it != collections_.end()) published_[lookup(*n)] = it->second;
        const bool scoring_node = (out.score_flags & 0x01000000u) != 0u; // bit 24: a ScoringTrick node ran
        if (in.state == scoring::CollectorState::grind) in.grind_id = trick;
        else if (in.state == scoring::CollectorState::handplant) in.trick_id = plant != scoring::kInvalidId ? plant : trick;
        else in.trick_id = grab != scoring::kInvalidId ? grab : trick; // INFERRED: a grab replaces the flip it follows
        in.anim_is_trick = scoring_node || in.trick_id != scoring::kInvalidId;
        if (in.state == scoring::CollectorState::ground) {
            // Manual: the Balance attribute (Processed2720) is non-zero in a manual; nose/tail from the scorable id.
            const bool manual = out.ground.balance_2720 != 0.f;
            in.nose_manual = manual && trick == scoring::id::manual_nose;
            in.tail_manual = manual && !in.nose_manual;
            in.wheels_in_contact = f.wheels_in_contact; // physics contacts: a tilted landing into a manual keeps the sequence
            if (ps == PS::SlideGround) in.powerslide = out.slide_2732 >= 0.f ? 1 : 2;  // direction sign INFERRED
            in.reverting = ps == PS::RevertGround;
            in.revert_started = in.reverting && !was_reverting_;
            in.revert_backside = out.revert_direction_2744 < 0.f;                      // INFERRED
            if (in.nose_manual || in.tail_manual || in.powerslide || in.reverting) in.trick_id = scoring::kInvalidId;
        }
        was_reverting_ = in.reverting;
        in.riding_fakie = out.riding_fakie;
        in.riding_switch = out.riding_switch;
        in.deck_x = f.deck_position[0]; in.deck_y = f.deck_position[1]; in.deck_z = f.deck_position[2];
        const float vx = f.deck_velocity[0], vy = f.deck_velocity[1], vz = f.deck_velocity[2];
        in.deck_speed = std::sqrt(vx * vx + vy * vy + vz * vz);
        // Retail samples the damped centre-of-mass velocity at takeoff (spec 3.5). The deck's own velocity dips on the
        // pop tick (tail strike), so this uses a damped average of the grounded horizontal deck speed instead
        // (INFERRED stand-in; damping 0.15 per tick is not a recovered constant).
        if (in.state == scoring::CollectorState::ground) {
            damped_ground_speed_ += 0.15f * (std::hypot(vx, vz) - damped_ground_speed_);
            ground_surface_ = f.surface_below;
        }
        if (in.state == scoring::CollectorState::air && last_state_ != scoring::CollectorState::air) {
            takeoff_speed_ = damped_ground_speed_;
            takeoff_surface_ = ground_surface_;
        }
        in.takeoff_tangential_speed = takeoff_speed_;
        // Gap context: physics surface 8 = stairs (FilteredState stairs counter, RECOVERED), 9 = grass (audio material 9,
        // INFERRED for scoring); drop gaps use the deck height above the ground below (S2 air_gaps.rs relHeight).
        in.over_stairs = f.surface_below == 8;
        in.over_grass = f.surface_below == 9;
        in.took_off_from_grass = takeoff_surface_ == 9;
        in.height_above_ground = f.height_above_ground;
        in.entities_under = f.entities_under;
        in.entities_at_landing = f.entities_under;
        // Sketchy landing (spec 3.8): the landing animation analysis chose the sketchy landing and the side speed passes
        // MinSideSpeedForSketchyLanding. The analysis result is read from the motion graph state the stock graphs enter
        // (Motion.OnBoard.Land.Normal.Sketchy; INFERRED equivalent of the S1 justAnalyzedSketchyness result 1).
        const bool sketchy_anim = out.state.find(".Land.Normal.Sketchy") != std::string::npos;
        in.landing_sketchy = sketchy_anim;
        in.side_speed = std::abs(f.side_speed);
        if (sketchy_anim && in.side_speed > retail_->tuning.MinSideSpeedForSketchyLanding) sketchy_seen_ = true;
        if (in.state == scoring::CollectorState::air) sketchy_seen_ = false;
        // Body spin: retail tracks the skeleton root and ignores board spin during flips (spec 3.6). The graph skater's
        // reckoning heading (Reckoning1200) is the body heading; the deck yaw would count a shove-it's board rotation.
        const auto& h = out.reckoning_heading;
        const float yaw = (h[0] * h[0] + h[2] * h[2]) > 1e-6f ? std::atan2(h[0], h[2]) : f.deck_yaw_radians;
        float d = (yaw - last_yaw_) * 57.29578f;
        while (d > 180.f) d -= 360.f;
        while (d < -180.f) d += 360.f;
        in.player_spin_delta_deg = in.state == scoring::CollectorState::air ? d : 0.f; // deck yaw as body spin: INFERRED
        last_yaw_ = yaw;
        last_state_ = in.state;

        module_->step(in);
        const auto& s = module_->state();
        if (s.collector == scoring::CollectorState::air) last_air_spin_ = s.spin_180_count; // spin of the air being finished
        telemetry_ = {};
        telemetry_.in_sequence = s.in_sequence;
        telemetry_.wiping_out = in.state == scoring::CollectorState::wipeout;
        const bool off_board = ps == PS::BipedGround || ps == PS::OffBoardPushing;
        telemetry_.went_off_board = off_board && !was_off_board_; // WentOffBoard: on board / hippy jumping -> off board
        telemetry_.off_board = off_board;
        telemetry_.on_ground = in.state == scoring::CollectorState::ground;
        telemetry_.grinding = s.grinding; telemetry_.manualing = s.manualing; telemetry_.nose_manual = s.nose_manual;
        telemetry_.manual_length = s.manual_length; telemetry_.manual_time = s.manual_time; telemetry_.grind_length = s.grind_length;
        telemetry_.current_spin_degrees = s.air_spin_degrees;
        was_off_board_ = off_board;
        for (const auto& e : module_->events()) {
            if (e.type == scoring::EventType::sequence_finished && !e.tap && !teleport) { telemetry_.sequence_completed = true; telemetry_.sequence_points = e.value; }
            if (e.type == scoring::EventType::air_rewarded) {
                telemetry_.air_finished = true;
                telemetry_.air_spin_degrees = std::fabs(180.f * static_cast<float>(last_air_spin_)); telemetry_.air_height = s.finished.air_height;
            }
            if (e.type == scoring::EventType::metrics_finished && static_cast<scoring::MetricKind>(static_cast<int>(e.value)) == scoring::MetricKind::grind)
                telemetry_.grind_finished_length = s.finished.grind_length;
            if (e.type == scoring::EventType::trick_ended && !e.tap) {
                const auto it = published_.find(e.id);
                if (it != published_.end()) telemetry_.tricks_completed.push_back(it->second);
                else if (const auto first = first_collection_.find(e.id); first != first_collection_.end()) telemetry_.tricks_completed.push_back(first->second);
            }
        }
        bool bailed = false;
        for (const auto& e : module_->events()) if (e.type == scoring::EventType::bailed) bailed = true;
        for (const auto& e : module_->events()) {
            using scoring::EventType;
            if (e.type == EventType::trick_begun || (e.type == EventType::trick_ended && e.tap)) {
                events.new_trick = true; set_name(e.id);
            } else if (e.type == EventType::trick_converted) { events.modified_trick = true; set_name(e.id); }
            else if (e.type == EventType::air_rewarded) { sketchy_ = sketchy_seen_; clean_ = !sketchy_seen_; } // UpdateTrickScoring [2]/[3]
            else if (e.type == EventType::sequence_finished || e.type == EventType::bailed) {
                clean_ = false; sketchy_ = false;
                if (e.type == EventType::sequence_finished)
                    append_log("SCORE combo banked " + std::to_string(static_cast<int>(e.value)) + " at x" + std::to_string(e.value2).substr(0, 4) +
                               (e.tap ? " (bailed)" : "") + " | line " + std::to_string(static_cast<int>(s.line_score)));
            } else if (e.type == EventType::multiplier_changed) append_log("SCORE multiplier x" + std::to_string(e.value).substr(0, 4));
            else if (e.type == EventType::entity_cleared && !bailed) {
                static constexpr const char* groups[4] = {"ID_CONTEXTENTITYGROUP_PEDESTRIAN", "ID_CONTEXTENTITYGROUP_VEHICLE",
                                                          "ID_CONTEXTENTITYGROUP_SKATER", "ID_CONTEXTENTITYGROUP_DYNAMICOBJECT"};
                const std::string label = text(groups[static_cast<int>(e.value2) & 3]);
                popup(label);
                append_log("SCORE cleared " + label + " +" + std::to_string(static_cast<int>(e.value)));
            } else if (e.type == EventType::gap && !bailed) append_log("SCORE gap +" + std::to_string(static_cast<int>(e.value)));
            else if (e.type == EventType::metrics_finished && !bailed) big_tricks(static_cast<scoring::MetricKind>(static_cast<int>(e.value)), s.finished);
        }
        // Context popup lifetime: 2000 ms (S2 TricksBackEnd UpdateContextTimers 8255c438; INFERRED for Skate 3).
        for (auto& p : popups_) if (p.ticks > 0 && --p.ticks == 0) context_dirty_ = true;
        if (context_dirty_) { events.context_changed = true; context_dirty_ = false; }

        assets::TrickDisplayInput next = input;
        next.available = true; // the movie hides its root until RefreshTrickName and fades its own score
        next.sequence_score = static_cast<int>(s.hud_sequence_score);
        next.line_score = static_cast<int>(s.line_score);
        const float rate = retail_->tuning.MomentumMeterPointsPerSecond;
        next.sequence_timer = rate > 0.f ? static_cast<int>(s.momentum_points / rate) : 0;
        next.line_time = s.line_seconds;
        next.line_capacity = retail_->tuning.LineTimerMaxPoints;
        next.multiplier = s.multiplier;
        next.clean = clean_; next.sketchy = sketchy_;
        // GetCurrentTrickStance [0],[1],[3]: the movie shows 'switch' for (1,1,_,0) and 'fakie' for (0,1,_,0)
        // (research/TRICKDISPLAY2_HUD.md UpdateStance). The flag meanings are UNKNOWN; these inputs produce the
        // matching label (PROVISIONAL).
        bool sw = out.riding_switch, fk = out.riding_fakie;
        if (sw && fk) sw = fk = false;
        next.stance = {sw, sw || fk, false, false};
        next.localized_trick_name = name_;
        next.context_tricks.clear();
        next.context_tricks.push_back(assets::AptValue::of(static_cast<double>(kSlots)));
        for (std::size_t i = 0; i < kSlots; ++i) {
            const bool on = i < popups_.size() && popups_[i].ticks > 0;
            next.context_tricks.push_back(assets::AptValue::of(on));
            next.context_tricks.push_back(assets::AptValue::of(i < popups_.size() ? "#" + popups_[i].text : std::string("#")));
        }
        // Expired entries leave the list once every slot is off, so the slot order stays stable while popups show.
        if (!popups_.empty() && std::all_of(popups_.begin(), popups_.end(), [](const Popup& p) { return p.ticks == 0; })) popups_.clear();
        const bool changed = events.new_trick || events.modified_trick || events.context_changed || next.available != input.available ||
                             next.sequence_score != input.sequence_score || next.line_score != input.line_score ||
                             next.sequence_timer != input.sequence_timer || next.multiplier != input.multiplier ||
                             next.clean != input.clean || next.sketchy != input.sketchy || next.stance != input.stance || std::trunc(next.line_time) != std::trunc(input.line_time);
        if (trace_) {
            std::string ev;
            for (const auto& e : module_->events()) ev += std::to_string(static_cast<int>(e.type)) + ":" + std::to_string(e.id) + "=" + std::to_string(e.value) + " ";
            *trace_ << module_->tick() << '\t' << f.physical_state << '\t' << static_cast<int>(s.collector) << '\t' << in.trick_id << '\t' << in.grind_id << '\t'
                    << (in.nose_manual ? "nose" : in.tail_manual ? "tail" : "-") << '\t' << sketchy_anim << '\t' << in.side_speed << '\t'
                    << s.hud_sequence_score << '\t' << s.sequence_score << '\t' << s.trick_score << '\t' << s.multiplier << '\t' << s.line_score << '\t'
                    << ev << '\t' << out.state << '\n';
        }
        input = std::move(next);
        return changed;
    }

private:
    static constexpr std::size_t kSlots = 7;  // bigTrick_mc0..6
    static constexpr int kPopupTicks = 120;   // 2000 ms at 60 Hz
    struct Popup { std::string text; int ticks = 0; };

    std::string text(std::string_view key) const { return localize_ ? localize_(key) : std::string(key); }
    void append_log(const std::string& line) { log_ += (log_.empty() ? "" : " | ") + line; }
    void popup(std::string t) {
        if (popups_.size() >= kSlots) popups_.erase(popups_.begin());
        popups_.push_back({std::move(t), kPopupTicks});
        context_dirty_ = true;
    }
    // Big-trick thresholds (scoring2_general ScoreThresholdDataSet; values CONFIRMED from db.big; EScoreThresholdType
    // order from the Skate 2 binding table, INFERRED for Skate 3). A metric above its 'big' value shows its localized
    // label. Big versus huge presentation is UNKNOWN (both show the label). GrabTime (4) and AirTime (5) have no label
    // string in the localisation and are not shown.
    void big_tricks(scoring::MetricKind kind, const scoring::FinishedMetrics& m) {
        static constexpr const char* keys[15] = {
            "ID_SCORETHRESHOLDTYPE_MANUAL", "ID_SCORETHRESHOLDTYPE_GRIND", "ID_SCORETHRESHOLDTYPE_POWERSLIDE",
            "ID_SCORETHRESHOLDTYPE_HANDPLANT", nullptr, nullptr, "ID_SCORETHRESHOLDTYPE_AIRHORDISTANCE",
            "ID_SCORETHRESHOLDTYPE_AIRHEIGHT", "ID_SCORETHRESHOLDTYPE_AIRSTEPUP", "ID_SCORETHRESHOLDTYPE_AIRSTEPDOWN",
            "ID_SCORETHRESHOLDTYPE_SEQUENCESIZE", "ID_SCORETHRESHOLDTYPE_GRASSGAP", "ID_SCORETHRESHOLDTYPE_STAIRGAP",
            "ID_SCORETHRESHOLDTYPE_HIGHGAP", "ID_SCORETHRESHOLDTYPE_VERYHIGHGAP"};
        auto check = [&](int type, float value) {
            for (const auto& th : retail_->thresholds)
                if (th.type == type && value > th.big && keys[type]) {
                    popup(format(text(keys[type]), value, type == 10));
                    append_log("SCORE big trick " + popups_.back().text);
                }
        };
        using K = scoring::MetricKind;
        switch (kind) {
        case K::manual: check(0, m.manual_length); break;
        case K::grind: check(1, m.grind_length); break;
        case K::powerslide: check(2, m.powerslide_length); break;
        case K::handplant: check(3, m.handplant_height); break;
        case K::sequence: check(10, static_cast<float>(m.sequence_size)); break;
        case K::air:
            check(6, m.air_horizontal); check(7, m.air_height);
            if (m.air_total_height_gain > 0.f) check(8, m.air_total_height_gain); else check(9, -m.air_total_height_gain);
            check(11, m.gaps[0]); check(12, m.gaps[1]); check(13, m.gaps[2]); check(14, m.gaps[3]);
            break;
        }
    }
    // "{0:distance.1}" -> one decimal and the localized distance unit (ID_COMMON_METRIC_DISTANCE); "{0:d}" -> integer.
    // The space before the unit is INFERRED from ID_COMMON_METRIC_TIME_FLOAT ('{0:f.1} s').
    std::string format(const std::string& templ, float v, bool integer) const {
        const auto open = templ.find('{'), close = templ.find('}');
        if (open == std::string::npos || close == std::string::npos) return templ;
        char buf[48];
        if (integer) std::snprintf(buf, sizeof buf, "%d", static_cast<int>(v));
        else std::snprintf(buf, sizeof buf, "%.1f %s", v, text("ID_COMMON_METRIC_DISTANCE").c_str());
        return templ.substr(0, open) + buf + templ.substr(close + 1);
    }
    scoring::ScorableId lookup(const std::optional<anim::AttributeName>& n) const {
        if (!n) return scoring::kInvalidId;
        const auto it = ids_.find(*n);
        return it == ids_.end() ? scoring::kInvalidId : it->second;
    }
    void set_name(scoring::ScorableId id) {
        name_.clear(); current_identifier_.clear();
        for (const auto& [encoded, sid] : ids_) if (sid == id) {
            if (names_) if (const auto* r = names_->find(encoded)) { name_ = r->display_name; current_identifier_ = r->identifier; return; }
        }
        if (const auto* t = retail_->tricks.find(id)) name_ = text(t->name);
    }
    const TrickFeed* names_ = nullptr;
    Localize localize_;
    std::unique_ptr<viewer::RetailScoring> retail_;
    std::unique_ptr<scoring::ScoreModule> module_;
    std::map<anim::AttributeName, scoring::ScorableId> ids_;
    std::map<anim::AttributeName, std::string> collections_;
    std::map<scoring::ScorableId, std::string> first_collection_, published_;
    MissionTelemetry telemetry_;
    bool was_off_board_ = false;
    int last_air_spin_ = 0;
    std::string name_, current_identifier_, log_;
    std::vector<Popup> popups_;
    bool context_dirty_ = false;
    scoring::CollectorState last_state_ = scoring::CollectorState::ground;
    float takeoff_speed_ = 0.f, last_yaw_ = 0.f, damped_ground_speed_ = 0.f;
    int ground_surface_ = -1, takeoff_surface_ = -1;
    bool clean_ = false, sketchy_ = false, sketchy_seen_ = false, was_reverting_ = false, was_teleporting_ = false;
    std::unique_ptr<std::ofstream> trace_;
};

} // namespace skate3::viewer::graph_skater
