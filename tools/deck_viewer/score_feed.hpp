// SPDX-License-Identifier: GPL-3.0-only
// Retail scoring for the deck viewer: the physical state, the graph skater's published scoring packet and this tick's
// physics -> skate3::scoring::ScoreModule (the TU3 ScoreModule port, tuned from the owned db.big vault and the
// user's TU3 image) -> the original trickdisplay2 HUD. Evidence: research/SCORING_1TO1.md (per-input labels),
// research/TRICKDISPLAY2_HUD.md.
// Points are only ever decided by ScoreModule; this file is the PhysOut -> scoring adapter plus the HUD glue. Each input
// says where TU3 reads it and whether the viewer supplies the same value (REF), an approximation (HOST) or nothing.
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
    std::uint32_t physical_state = 100;           // PhysicalStateId value (PhysOut_State +0x10)
    std::array<float, 3> deck_position{}, deck_velocity{};
    std::array<float, 3> deck_right{1.f, 0.f, 0.f}, deck_up{0.f, 1.f, 0.f}, deck_forward{0.f, 0.f, 1.f}; // deck body rows
    float deck_yaw_radians = 0.f;
    bool reset = false;                            // respawn / session reset
    int wheels_in_contact = 4;                     // physics wheel contacts (Collision +0)
    std::int32_t grind_scorable = -1;              // Grinds 152 (the filtered grind's scorable id)
    bool requests_runout = false;                  // State 78 (IsRunout 82DB9188)
    bool retrieving_board = false;                 // OffBoard 323
    // Ground line tests (PhysOut_Ground below-hips +0xC0/+0xD0/+0x104/+0x140, below-deck +0x90/+0xA0/+0x13F). HOST:
    // the viewer's collision ray straight down from the hips / the deck; surface = the triangle's raw surface word.
    bool hips_valid = false, deck_valid = false;
    std::array<float, 3> hips_start{}, hips_hit{}, deck_start{}, deck_hit{};
    std::uint32_t hips_surface = 0;
    std::uint8_t entities_under = 0;               // living world: bit 0 pedestrians, 1 vehicles, 2 AI skaters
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
    // Loads tuning and tricks from db.big and the scorable table from the user's TU3 image. `names` supplies the
    // localized trick names (tricks.csv). Returns false (scoring off) when either source is missing.
    bool load(const std::filesystem::path& db_big, const std::filesystem::path& tu3_image, const TrickFeed* names) {
        names_ = names;
        retail_ = std::make_unique<viewer::RetailScoring>();
        viewer::load_retail_scoring(db_big, tu3_image, *retail_);
        if (!retail_->ready()) { why_ = !retail_->catalog.loaded() ? "TU3 scorable table not found in " + tu3_image.string()
                                                                     : "scoring vault incomplete in " + db_big.string();
                                 module_.reset(); return false; }
        module_ = std::make_unique<scoring::ScoreModule>(retail_->catalog, retail_->tricks, retail_->tuning);
        return true;
    }
    const std::string& why() const { return why_; }
    void set_localize(Localize l) { localize_ = std::move(l); }
    // --score-trace: one TSV row per scoring tick (diagnostics).
    void set_trace(const std::filesystem::path& p) {
        trace_ = std::make_unique<std::ofstream>(p);
        *trace_ << "tick\tphys\tfiltered\tcollector\tanim\tbits\tgrind\tseq\ttrick\thud\tmult\tline\tline_pts\tmomentum\tsession\tlanding\tland_side\tland_spin\thud_land\tevents\tanim_state\n";
    }
    bool loaded() const { return module_ != nullptr; }
    const scoring::ScoreModule& module() const { return *module_; }
    const std::string& last_log() const { return log_; }
    const std::string& current_identifier() const { return current_identifier_; }
    const MissionTelemetry& telemetry() const { return telemetry_; }
    const viewer::TrickGroups& trick_groups() const { return retail_->trick_groups; }

    // The scoring module input of one tick (public for tests and the replay tools).
    scoring::FrameInput input(const TickOutput& out, const ScoreFrame& f) {
        scoring::FrameInput in;
        // Respawn / marker teleport: entering Teleporting 702 resets scoring like the S2 PhysOut reset
        // (Scoring2.SetResetValues -> ScoreModule::Reset; INFERRED for Skate 3: the external reset bit 0x2000000).
        const bool teleport = f.physical_state == 702u;
        in.reset = f.reset || (teleport && !was_teleporting_);
        was_teleporting_ = teleport;
        // FilteredState 82DE5BA0 (REF, graph_skater FilteredState: 1 ground .. 7 offboard air).
        using FS = scoring::FilteredState;
        switch (out.filtered_category) {
        case 1: in.filtered = FS::ground; break;
        case 2: in.filtered = FS::air; break;
        case 3: in.filtered = FS::grind; break;
        case 4: in.filtered = FS::wipeout; break;
        case 5: in.filtered = FS::teleport; break;
        case 6: in.filtered = FS::offboard; break;
        case 7: in.filtered = FS::offboard_air; break;
        default: in.filtered = FS::other; break;
        }
        in.physical_state = f.physical_state;
        const std::uint32_t category = f.physical_state / 100u * 100u;
        in.on_ground_category = category == 100u;
        in.on_grind_category = category == 400u;
        in.requested_runout = f.requests_runout;   // REF State 78
        in.retrieving_board = f.retrieving_board;  // REF OffBoard 323
        in.wheels_in_contact = f.wheels_in_contact;
        // PhysOut_Trick current animation (AnimOutTrickData): the ScoringTrick name and the Score bits (REF motion.score_packet);
        // a ScoringGrabs descriptor enters through bit 25 (Skate 2 port's adapter, INFERRED); a ScoringHandplant name
        // through bit 24 (HOST).
        in.anim_bits = out.score_flags;
        if (out.score_trick) in.anim_name = out.score_trick_name;
        else if (out.score_grab) { in.anim_name = out.score_grab_name; in.anim_bits |= 0x02000000u; }
        else if (out.score_handplant) { in.anim_name = out.score_handplant_name; in.anim_bits |= 0x01000000u; }
        in.switched = out.riding_switch; // animation +0x9D (REF packet riding_switch)
        in.fakie = out.riding_fakie;     // animation +0x9B (REF packet byte 10372)
        in.grind_id = static_cast<scoring::ScorableId>(f.grind_scorable);
        in.reverting = f.physical_state == 102u; // State +0x46 is set by RevertGround (INFERRED)
        const auto v3 = [](const std::array<float, 3>& a) { return scoring::Vec3{a[0], a[1], a[2]}; };
        in.deck_position = v3(f.deck_position);
        const float speed = std::sqrt(f.deck_velocity[0] * f.deck_velocity[0] + f.deck_velocity[1] * f.deck_velocity[1] +
                                      f.deck_velocity[2] * f.deck_velocity[2]);
        if (speed > 0.f) in.board_velocity_direction = {f.deck_velocity[0] / speed, f.deck_velocity[1] / speed, f.deck_velocity[2] / speed};
        in.damped_com_velocity = v3(out.com_velocity); // HOST: skeleton COM velocity for SystemReckoning's damped one
        in.system_up = v3(out.reckoning_up);           // REF Reckoning96
        const auto& rs = out.reckoning_system;         // HOST: the system reckoning frame for the skeleton root matrix
        in.player = {{rs[0][0], rs[0][1], rs[0][2]}, {rs[1][0], rs[1][1], rs[1][2]}, {rs[2][0], rs[2][1], rs[2][2]}};
        in.board = {v3(f.deck_right), v3(f.deck_up), v3(f.deck_forward)};
        in.ground_normal = {out.wheel_normal[0], out.wheel_normal[1], out.wheel_normal[2]}; // HOST: wheel normal for Ground+0x50
        in.grind_normal = in.system_up;                                                    // HOST
        in.pumping_acceleration = out.ground.pump_acceleration; // Pumping (Ground +0x10C)
        in.deck_up_y = f.deck_up[1];
        in.air_locked = false; // REF: Air 452 is never set while riding in the viewer (README "Air 452")
        in.flipping = out.body_flipping;                                   // Air 441
        in.front_flipping = (out.attribute_flags_2468 & 0x80u) != 0u;     // FrontFlip attribute
        in.below_hips = {f.hips_valid, v3(f.hips_start), v3(f.hips_hit), f.hips_surface};
        in.below_deck = {f.deck_valid, v3(f.deck_start), v3(f.deck_hit), 0u};
        in.landing_half_turns = 0; // MISSING: PhysOut_Ground +0x138 is not published (hippy-jump spin points stay 0)
        in.landing_analyzed = out.landing_analyzed; in.landing_result = out.landing_type;   // REF CalcLandingQuality
        in.landing_side_speed = out.landing_side_speed; in.landing_anim_scalar = out.landing_spin;
        in.entities_under = f.entities_under; // HOST living-world group bits
        return in;
    }

    // One fixed 60 Hz tick. Returns true when the display input changed.
    bool tick(const TickOutput& out, const ScoreFrame& f, assets::TrickDisplayInput& input, assets::TrickDisplayEvents& events) {
        events = {};
        log_.clear();
        const auto in = this->input(out, f);
        const bool teleport = f.physical_state == 702u;
        module_->step(in);
        const auto& s = module_->state();
        using namespace skate3::viewer::reference;
        using PS = PhysicalStateId;
        const auto ps = physical_state(f.physical_state);
        telemetry_ = {};
        telemetry_.in_sequence = s.in_sequence;
        telemetry_.wiping_out = s.collector == scoring::CollectorState::wipeout;
        const bool off_board = ps == PS::BipedGround || ps == PS::OffBoardPushing;
        telemetry_.went_off_board = off_board && !was_off_board_; // WentOffBoard: on board / hippy jumping -> off board
        telemetry_.off_board = off_board;
        telemetry_.on_ground = s.collector == scoring::CollectorState::ground;
        telemetry_.grinding = s.grinding; telemetry_.manualing = s.manualing; telemetry_.nose_manual = s.nose_manual;
        telemetry_.manual_length = s.manual_length; telemetry_.manual_time = s.manual_time; telemetry_.grind_length = s.grind_length;
        telemetry_.current_spin_degrees = s.air_spin_degrees;
        was_off_board_ = off_board;
        for (const auto& e : module_->events()) {
            if (e.type == scoring::EventType::sequence_finished && !e.tap && !teleport) { telemetry_.sequence_completed = true; telemetry_.sequence_points = e.value; }
            if (e.type == scoring::EventType::air_rewarded) {
                telemetry_.air_finished = true;
                telemetry_.air_spin_degrees = std::fabs(180.f * static_cast<float>(s.finished.air_spin_180));
                telemetry_.air_height = s.finished.air_height; telemetry_.air_body_flips = s.finished.air_body_flips;
            }
            if (e.type == scoring::EventType::metrics_finished && static_cast<scoring::MetricKind>(static_cast<int>(e.value)) == scoring::MetricKind::grind)
                telemetry_.grind_finished_length = s.finished.grind_length;
            if (e.type == scoring::EventType::trick_ended && !e.tap && !e.name.empty()) telemetry_.tricks_completed.push_back(e.name);
        }
        bool bailed = false;
        for (const auto& e : module_->events()) if (e.type == scoring::EventType::bailed) bailed = true;
        for (const auto& e : module_->events()) {
            using scoring::EventType;
            // TU3 TricksBackEnd +152 sketchy / +153 clean (GetGeneralInfo 825C2D90 [2]/[3]): sub_82773C00 copies
            // AirFinished landing flags when the air finished with just_landed; PhysOutModule_Hud::Update 82775328
            // clears both only when a trick begins. Banking or bailing the combo leaves them up (RECOVERED).
            if (e.type == EventType::trick_begun || (e.type == EventType::trick_ended && e.tap)) {
                events.new_trick = true; set_name(e.name);
                if (e.type == EventType::trick_begun) { clean_ = false; sketchy_ = false; }
            } else if (e.type == EventType::trick_converted) { events.modified_trick = true; set_name(e.name); }
            else if (e.type == EventType::air_rewarded && e.tap) { sketchy_ = s.landing_sketchy; clean_ = s.landing_clean; }
            else if (e.type == EventType::sequence_finished || e.type == EventType::bailed) {
                if (e.type == EventType::sequence_finished)
                    append_log("SCORE combo banked " + std::to_string(static_cast<int>(e.value)) + " at x" + std::to_string(e.value2).substr(0, 4) +
                               (e.tap ? " (bailed)" : "") + " | line " + std::to_string(s.line_points_int));
            } else if (e.type == EventType::multiplier_changed) append_log("SCORE multiplier x" + std::to_string(e.value).substr(0, 4));
            // CheckLine 82DA3B38 ends the line on every tick of a wipeout / runout / board retrieval; log only real lines.
            else if (e.type == EventType::line_finished && e.value > 0.f) append_log("SCORE line finished " + std::to_string(static_cast<int>(e.value)) +
                                                                   " | session " + std::to_string(s.session_points));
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
        next.sequence_score = s.hud_points;       // ScoreHolder::FillPhysOut: (int)sequence + (int)trick
        next.line_score = s.line_points_int;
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
            for (const auto& e : module_->events())
                ev += std::to_string(static_cast<int>(e.type)) + ":" + std::to_string(e.id) + (e.name.empty() ? "" : "(" + e.name + ")") + "=" + std::to_string(e.value) + " ";
            char bits[16]; std::snprintf(bits, sizeof bits, "%08X", in.anim_bits);
            *trace_ << module_->tick() << '\t' << f.physical_state << '\t' << static_cast<int>(in.filtered) << '\t' << static_cast<int>(s.collector) << '\t'
                    << (in.anim_name.empty() ? "-" : in.anim_name) << '\t' << bits << '\t' << in.grind_id << '\t'
                    << s.sequence_score << '\t' << s.trick_score << '\t' << s.hud_points << '\t' << s.multiplier << '\t' << s.line_score << '\t'
                    << s.line_points << '\t' << s.momentum_points << '\t' << s.session_score << '\t'
                    << (in.landing_analyzed ? std::to_string(in.landing_result) : std::string("-")) << '\t' << in.landing_side_speed << '\t'
                    << in.landing_anim_scalar << '\t' << (clean_ ? "clean" : sketchy_ ? "sketchy" : "-") << '\t' << ev << '\t' << out.state << '\n';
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
    void set_name(const std::string& collection) {
        name_.clear(); current_identifier_.clear();
        if (collection.empty()) return;
        if (names_) if (const auto* r = names_->find(anim::encode_name(collection))) { name_ = r->display_name; current_identifier_ = r->identifier; return; }
        if (const auto* t = retail_->tricks.find(collection); t && !t->label.empty()) name_ = text(t->label);
        else name_ = collection;
    }
    const TrickFeed* names_ = nullptr;
    Localize localize_;
    std::unique_ptr<viewer::RetailScoring> retail_;
    std::unique_ptr<scoring::ScoreModule> module_;
    MissionTelemetry telemetry_;
    bool was_off_board_ = false;
    std::string name_, current_identifier_, log_, why_;
    std::vector<Popup> popups_;
    bool context_dirty_ = false;
    bool clean_ = false, sketchy_ = false, was_teleporting_ = false;
    std::unique_ptr<std::ofstream> trace_;
};

} // namespace skate3::viewer::graph_skater
