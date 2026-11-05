#include "skate3/scoring.hpp"

#include <algorithm>
#include <cmath>

// Port of the Score2 module. Section references are to research/SCORING_SPEC_SCORE2.md.
// Evidence class of the structure: CONFIRMED in Skate 1 source / Skate 2 rewrite, INFERRED for Skate 3.
namespace skate3::scoring {

float PointGraph::evaluate(float v) const {
    if (count <= 0) return 0.f;
    if (v <= x[0] || count == 1) return y[0];
    for (int i = 1; i < count; ++i)
        if (v <= x[i]) {
            const float span = x[i] - x[i - 1];
            const float f = span > 0.f ? (v - x[i - 1]) / span : 1.f;
            return y[i - 1] + (y[i] - y[i - 1]) * f;
        }
    return y[count - 1]; // clamp above the last point (outside-range behaviour is UNKNOWN in the evidence)
}
PointGraph PointGraph::constant(float value) { PointGraph g; g.count = 1; g.x[0] = 0; g.y[0] = value; return g; }
PointGraph PointGraph::linear(float x0, float y0, float x1, float y1) {
    PointGraph g; g.count = 2; g.x[0] = x0; g.y[0] = y0; g.x[1] = x1; g.y[1] = y1; return g;
}

ScoringTuning ScoringTuning::provisional_for_tests() {
    ScoringTuning t;
    t.DuplicateTrickPenalty = PointGraph::linear(0.f, 1.f, 4.f, 0.2f);
    t.MomentumMeterFirstMultiplier = 1.5f; t.MomentumMeterSecondMultiplier = 2.f; t.MomentumMeterThirdMultiplier = 3.f;
    t.MomentumMeterFirstMultiplierPointThreshold = 100.f;
    t.MomentumMeterSecondMultiplierPointThreshold = 400.f;
    t.MomentumMeterThirdMultiplierPointThreshold = 1000.f;
    t.MomentumMeterMinSequenceScore = 50.f; t.MomentumMeterMaxPoints = 2000.f; t.MomentumMeterPointsPerSecond = 20.f;
    t.LineTimerPointsPerSecond = 10.f; t.LineTimerMaxPoints = 300.f;
    t.TapTrickPointScalar = 0.5f; t.WipeoutSequencePenalty = 0.f; t.ManualMinSpeed = 1.f;
    t.ManualTimeScore = PointGraph::constant(20.f); t.ManualDistScore = PointGraph::linear(0.f, 0.f, 100.f, 100.f);
    t.PowerslideTimeScore = PointGraph::constant(10.f); t.PoweslideDistScore = PointGraph::constant(0.f);
    t.GrindTimeScore = PointGraph::constant(30.f); t.GrindLengthScore = PointGraph::linear(0.f, 0.f, 100.f, 100.f);
    t.AirHorizontalTravelScore = PointGraph::linear(0.f, 0.f, 20.f, 40.f);
    t.AirGrabTimeScore = PointGraph::constant(40.f);
    t.AirPlayerSpinScore = PointGraph::linear(0.f, 0.f, 720.f, 400.f);
    t.AirHeightToPeakScore = PointGraph::linear(0.f, 0.f, 5.f, 50.f);
    t.AirTotalHeightGainScore = PointGraph::linear(0.f, 0.f, 5.f, 50.f);
    t.AirPointsPerFlip = 100.f; t.AirThresholdFor180Spins = 40.f; t.AirLaunchMinGroundSpeedForNonStationary = 1.f;
    t.AirFromStationaryBonusScale = 0.5f; t.AirToSwitchedBonusScale = 1.25f; t.AirToFakieBonusScale = 1.1f;
    t.AirFromManualBonusScale = 1.5f; t.AirFromGrindBonusScale = 1.5f;
    t.AirLineCountdown = 0.5f; t.AirMomentumCountdown = 0.5f; t.GrindLineCountdown = 0.5f; t.GrindMomentumCountdown = 0.5f;
    t.GroundTrickLineCountdown = 0.5f; t.GroundTrickMomentumCountdown = 0.5f;
    t.MaxSecondsGroundSequenceMaintainsLine = 1.f; t.RevertPoints = 50.f;
    return t;
}

ScoringTuning ScoringTuning::from_vault(const Fields& g, const Fields& st, std::vector<std::string>* missing) {
    ScoringTuning t;
    auto sc = [&](const Fields& f, const char* n, float& out) {
        if (const auto it = f.scalars.find(n); it != f.scalars.end()) out = it->second; else if (missing) missing->push_back(n);
    };
    auto gr = [&](const Fields& f, const char* n, PointGraph& out) {
        if (const auto it = f.graphs.find(n); it != f.graphs.end()) out = it->second; else if (missing) missing->push_back(n);
    };
#define G_SC(n) sc(g, #n, t.n)
#define S_SC(n) sc(st, #n, t.n)
    gr(g, "DuplicateTrickPenalty", t.DuplicateTrickPenalty); gr(g, "PointRateScalarVsBaseScore", t.PointRateScalarVsBaseScore);
    G_SC(MomentumMeterFirstMultiplier); G_SC(MomentumMeterSecondMultiplier); G_SC(MomentumMeterThirdMultiplier);
    G_SC(MomentumMeterFirstMultiplierPointThreshold); G_SC(MomentumMeterSecondMultiplierPointThreshold);
    G_SC(MomentumMeterThirdMultiplierPointThreshold); G_SC(MomentumMeterMinSequenceScore); G_SC(MomentumMeterMaxPoints);
    G_SC(MomentumMeterPointsPerSecond); G_SC(LineTimerPointsPerSecond); G_SC(LineTimerMaxPoints); G_SC(TapTrickPointScalar);
    G_SC(WipeoutSequencePenalty); G_SC(ManualMinSpeed); G_SC(MinSideSpeedForSketchyLanding); G_SC(TweakThreshold);
    gr(st, "ManualTimeScore", t.ManualTimeScore); gr(st, "ManualDistScore", t.ManualDistScore);
    gr(st, "PowerslideTimeScore", t.PowerslideTimeScore); gr(st, "PoweslideDistScore", t.PoweslideDistScore);
    gr(st, "GrindTimeScore", t.GrindTimeScore); gr(st, "GrindLengthScore", t.GrindLengthScore);
    gr(st, "AirHorizontalTravel", t.AirHorizontalTravelScore); gr(st, "AirGrabTimeScore", t.AirGrabTimeScore);
    gr(st, "AirPlayerSpin", t.AirPlayerSpinScore); gr(st, "AirHeightToPeak", t.AirHeightToPeakScore);
    gr(st, "AirTotalHeightGain", t.AirTotalHeightGainScore);
    S_SC(AirFromManualBonusScale); S_SC(AirFromGrindBonusScale); S_SC(AirFromStationaryBonusScale); S_SC(AirFromSwitchBonusScale);
    S_SC(AirFromFakieBonusScale); S_SC(AirToSwitchedBonusScale); S_SC(AirToFakieBonusScale); S_SC(AirToGrindBonusScale);
    S_SC(AirToManualBonusScale); S_SC(AirToSketchyLandingPointScale); S_SC(AirPointsPerFlip); S_SC(AirThresholdFor180Spins);
    S_SC(AirLaunchMinGroundSpeedForNonStationary); S_SC(AdditionalMinTrickTimeForTappedGrabTransitions);
    S_SC(AirLineCountdown); S_SC(AirMomentumCountdown); S_SC(GrindLineCountdown); S_SC(GrindMomentumCountdown);
    S_SC(GroundTrickLineCountdown); S_SC(GroundTrickMomentumCountdown); S_SC(MaxSecondsGroundSequenceMaintainsLine); S_SC(RevertPoints);
#undef G_SC
#undef S_SC
    // Unnamed fields; roles from the Skate 2 rewrite's use of the same key (INFERRED, spec 3.11).
    gr(st, "Hash_9C9EFF9DB25BF70A", t.HandplantTimeScore); gr(st, "Hash_004A238881254FB5", t.HandplantHeightScore);
    sc(st, "Hash_AD14550EFF3920DE", t.HandplantLineCountdown); sc(st, "Hash_04A1775CB52A8E4D", t.HandplantMomentumCountdown);
    sc(st, "Hash_0BA6F149F1462EB0", t.GapSmallDropHeight); sc(st, "Hash_44746535286E1613", t.GapLargeDropHeight);
    gr(st, "Hash_91529F3BD9F4DD25", t.GapGrassScore); gr(st, "Hash_2D52116C69E3E1BE", t.GapStairsScore);
    gr(st, "Hash_1F647002596E4157", t.GapSmallDropScore); gr(st, "Hash_7E17CC5298BBA36E", t.GapLargeDropScore);
    sc(st, "Hash_16CB3F5D3D560676", t.OverEntityBonusScale[0]); sc(st, "Hash_2BE55EDC393F3D9B", t.OverEntityBonusScale[1]);
    sc(st, "Hash_3BD67FAE1E671F26", t.OverEntityBonusScale[2]); sc(st, "Hash_BA0B9725B1F7ABA7", t.OverEntityBonusScale[3]);
    sc(st, "Hash_67EBCA6DBB3EE9F1", t.OverEntityPoints[0]); sc(st, "Hash_F1F451420D10D2C5", t.OverEntityPoints[1]);
    sc(st, "Hash_F577378023AADAA2", t.OverEntityPoints[2]); sc(st, "Hash_C5BEC05471041171", t.OverEntityPoints[3]);
    return t;
}

void TrickDatabase::add(TrickSettings t) { const auto key = t.id; tricks_[key] = std::move(t); }
const TrickSettings* TrickDatabase::find(ScorableId id) const {
    const auto it = tricks_.find(id); return it == tricks_.end() ? nullptr : &it->second;
}
Category TrickDatabase::category(ScorableId id) const { const auto* t = find(id); return t ? t->category : Category::invalid; }

namespace {
struct Scorable {
    TrickSettings s;
    float point_scalar = 1.f, rate_scalar = 0.f;
    std::int32_t start_tick = 0, min_ticks = 0;
    float score = 0.f;
    bool begun = false, ended = false, tap = false;
};

struct Timed { // TimedArcLengthScorable (§3.1)
    bool in_state = false;
    float dist = 0, time = 0, score = 0, lx = 0, ly = 0, lz = 0;
    // Returns true on the tick the tracker exits; `banked` receives the accumulated score.
    bool update(bool state, bool eligible, float rate, const PointGraph& tg, const PointGraph& dg,
                float x, float y, float z, float& banked) {
        bool exited = false;
        if (!state) {
            if (in_state) { exited = true; banked = score; }
            score = 0.f;
        } else {
            const float prev = dist;
            if (!in_state) { dist = 0; time = 0; }
            else if (eligible) {
                dist += std::sqrt((x - lx) * (x - lx) + (y - ly) * (y - ly) + (z - lz) * (z - lz));
                time += kUpdateDelta;
            }
            lx = x; ly = y; lz = z;
            if (eligible) {
                const float dd = std::max(dg.evaluate(dist) - dg.evaluate(prev), 0.f);
                score += (kUpdateDelta * tg.evaluate(time) + dd) * rate;
            }
        }
        in_state = state;
        return exited;
    }
};
} // namespace

struct ScoreModule::Impl {
    ScoreModule& m; const TrickDatabase& db; const ScoringTuning& t;
    FrameInput in;

    // ScoreHolder
    float session = 0, line = 0, seq = 0, air_seq = 0, air_pending = 0, trick_score = 0;
    std::array<std::int8_t, kMaxScorableIds> line_acc{};
    // Sequence
    bool in_seq = false, just_began = false, just_finished = false;
    int trick_count = 0, tapped = 0;
    TrickType last_type = TrickType::none;
    // Meters
    struct Meter { float points = 0, rate = 1, max = 1; bool just_zero = false; float seconds() const { return rate > 0 ? points / rate : 0; } };
    Meter line_meter, momentum; float multiplier = 1.f;
    // Collector
    bool have_cur = false; CollectorState cur = CollectorState::other;
    int frames_on_ground = 0, ground_hold = 0, air_frames = 0;
    // Air
    Scorable air_trick; bool air_active = false; int tweak_count = 0;
    float in_air_scalar = 1.f, recent_scalar = 1.f, tx = 0, ty = 0, tz = 0, highest = 0;
    float player_angle = 0, board_angle = 0, grab_time = 0;
    int num_flips = 0, spin_count = 0;
    float p_hd = 0, p_hp = 0, p_thg = 0, p_spin = 0, p_flip = 0;
    bool reward_pending = false, sketchy = false; int reward_frames = 0;
    float m_horizontal = 0, m_height = 0, m_gain = 0; // last air trajectory metrics (for FinishedMetrics)
    Scorable hp_s; bool hp_active = false; int hp_frames = 0; float hp_max_height = 0;
    std::array<float, 4> gap_acc{}, gap_cur{}; float lastx = 0, lastz = 0; std::uint8_t ent_seen = 0, ent_takeoff = 0;
    // Ground / grind
    Scorable manual_s, power_s, revert_s, grind_s;
    bool manual_active = false, power_active = false, revert_active = false, grind_active = false;
    Timed manual_t, power_t, grind_t;
    std::int8_t power_dir = 0;
    float live_ground = 0;

    Impl(ScoreModule& mod, const TrickDatabase& d, const ScoringTuning& tun) : m(mod), db(d), t(tun) { reset(); }

    void reset() {
        session = line = seq = air_seq = air_pending = trick_score = 0; line_acc.fill(0);
        in_seq = just_began = just_finished = false; trick_count = tapped = 0; last_type = TrickType::none;
        line_meter = {}; line_meter.rate = t.LineTimerPointsPerSecond; line_meter.max = t.LineTimerMaxPoints;
        momentum = {}; momentum.rate = t.MomentumMeterPointsPerSecond; momentum.max = t.MomentumMeterMaxPoints;
        multiplier = 1.f; have_cur = false; frames_on_ground = ground_hold = air_frames = 0;
        air_active = grind_active = manual_active = power_active = revert_active = false;
        reward_pending = false; manual_t = {}; power_t = {}; grind_t = {}; m.recent_.clear(); m.state_ = {};
    }

    void emit(EventType type, ScorableId id = kInvalidId, float v = 0, float v2 = 0, bool tap = false) {
        m.events_.push_back({type, id, m.tick_, v, v2, tap});
    }

    // ---- scorable lifecycle (§1.3) ----
    float penalty(ScorableId id) const {
        if (id < 0 || id >= kMaxScorableIds || db.category(id) == Category::metric || db.category(id) == Category::invalid) return 1.f;
        return t.DuplicateTrickPenalty.evaluate(static_cast<float>(line_acc[id]));
    }
    Scorable start(ScorableId id, float scalar, float add_min_time) const {
        Scorable s; s.start_tick = m.tick_;
        if (const auto* ts = db.find(id)) {
            s.s = *ts; s.point_scalar = penalty(id) * scalar;
            s.rate_scalar = s.point_scalar * t.PointRateScalarVsBaseScore.evaluate(static_cast<float>(ts->base_score));
            s.min_ticks = static_cast<std::int32_t>((ts->min_trick_time + add_min_time) * kUpdateHz);
        }
        return s;
    }
    float base(const Scorable& s) const {
        const float v = static_cast<float>(s.s.base_score) * s.point_scalar;
        return s.tap ? v * t.TapTrickPointScalar : v;
    }
    void update_active(Scorable& s) {
        if (!s.begun && !s.ended && s.s.valid() && m.tick_ - s.start_tick >= s.min_ticks) {
            s.begun = true; s.score += base(s); emit(EventType::trick_begun, s.s.id, base(s));
        }
    }
    void announce_ending(Scorable& s) {
        if (!s.s.valid() || s.ended) return;
        if (!s.begun) { s.tap = true; s.score += base(s); }
        s.ended = true; emit(EventType::trick_ended, s.s.id, s.score, 0, s.tap);
        ++trick_count; if (s.tap) ++tapped;
        last_type = s.s.type; m.recent_.push_back(s.s); if (m.recent_.size() > 4) m.recent_.erase(m.recent_.begin());
    }
    void count(ScorableId id) { if (id >= 0 && id < kMaxScorableIds && line_acc[id] < 127) ++line_acc[id]; }
    void end_trick(ScorableId id, float pts) { count(id); seq += pts; }
    void end_air_trick(ScorableId id, float pts) {
        count(id);
        if (db.category(id) != Category::metric) { air_seq += air_pending; air_pending = 0; }
        if (db.category(id) == Category::flips) air_pending += pts; else air_seq += pts;
    }
    void end_line_trick(Scorable& s, bool& active) {
        if (!active) return;
        announce_ending(s); end_trick(s.s.id, s.score); active = false;
    }

    // ---- air (§3.5-3.8) ----
    void enter_air() {
        reward_air(true);
        in_air_scalar = 1.f;
        if (last_type == TrickType::manual) in_air_scalar *= t.AirFromManualBonusScale;
        if (last_type == TrickType::grind) in_air_scalar *= t.AirFromGrindBonusScale;
        const float thr = t.AirLaunchMinGroundSpeedForNonStationary;
        if (thr * thr > in.takeoff_tangential_speed * in.takeoff_tangential_speed) in_air_scalar *= t.AirFromStationaryBonusScale;
        bool sw = in.riding_switch, fk = in.riding_fakie; if (sw && fk) sw = fk = false;
        if (sw) in_air_scalar *= t.AirFromSwitchBonusScale;
        if (fk) in_air_scalar *= t.AirFromFakieBonusScale;
        air_frames = 0; tx = in.deck_x; ty = in.deck_y; tz = in.deck_z; highest = in.deck_y;
        player_angle = board_angle = grab_time = 0; num_flips = 0; spin_count = 0; recent_scalar = 1.f;
        p_hd = p_hp = p_thg = p_spin = p_flip = 0; air_active = false; tweak_count = 0; sketchy = false;
        gap_acc.fill(0); gap_cur.fill(0); lastx = in.deck_x; lastz = in.deck_z; ent_seen = 0; ent_takeoff = in.entities_under;
    }
    void end_air_trick_current() {
        if (!air_active) return;
        announce_ending(air_trick); end_air_trick(air_trick.s.id, air_trick.score); air_active = false;
    }
    void exit_air(bool score_in_progress) {
        if (!score_in_progress) { air_active = false; return; }
        end_air_trick_current();
        // Over-entity bonus (S2 air_lifecycle): groups crossed in the air, minus takeoff/landing context.
        const std::uint8_t crossed = static_cast<std::uint8_t>(ent_seen & ~ent_takeoff & ~in.entities_at_landing);
        float bonus = 1.f;
        for (int g = 0; g < 4; ++g) {
            if (!(crossed & (1u << g)) || (g == 2 && !t.score_over_skaters)) continue;
            if (g == 1) bonus = t.OverEntityBonusScale[1]; else bonus *= t.OverEntityBonusScale[g];
        }
        p_hd *= bonus; p_hp *= bonus; p_thg *= bonus; p_spin *= bonus; p_flip *= bonus;
        for (int g = 0; g < 4; ++g)
            if ((crossed & (1u << g)) && (g != 2 || t.score_over_skaters)) {
                const float pts = t.OverEntityPoints[g] * in_air_scalar * recent_scalar * bonus;
                end_air_trick(id::gap_or_context, pts); emit(EventType::entity_cleared, id::gap_or_context, pts, static_cast<float>(g));
            }
        const float gap = gap_score();
        if (gap > 0.f) { end_air_trick(id::gap_or_context, gap); emit(EventType::gap, id::gap_or_context, gap); }
        end_air_trick(id::air_horizontal_distance, p_hd); end_air_trick(id::air_height_to_peak, p_hp);
        end_air_trick(id::air_total_height_gain, p_thg); end_air_trick(id::air_player_spin, p_spin);
        end_air_trick(id::air_player_flip, p_flip);
        reward_pending = true; reward_frames = 2;
        auto& f = m.state_.finished;
        f.air_horizontal = m_horizontal; f.air_height = m_height; f.air_total_height_gain = m_gain;
        f.air_time = static_cast<float>(air_frames) * kUpdateDelta; f.grab_time = grab_time;
        for (int i = 0; i < 4; ++i) f.gaps[static_cast<std::size_t>(i)] = gap_acc[static_cast<std::size_t>(i)] + gap_cur[static_cast<std::size_t>(i)];
        finished(MetricKind::air);
    }
    void finished(MetricKind k) { emit(EventType::metrics_finished, kInvalidId, static_cast<float>(k)); }
    void update_air() {
        ++air_frames;
        const bool trick_on = air_active && air_trick.s.valid();
        player_angle += in.player_spin_delta_deg;
        if (!trick_on) board_angle += in.board_spin_delta_deg; // board spin ignored during flips/grabs (§3.6)
        const float a = player_angle + board_angle;
        const int c = static_cast<int>((std::fabs(a) + t.AirThresholdFor180Spins) * (1.f / 180.f));
        spin_count = a < 0 ? -c : c;
        const float S = in_air_scalar * recent_scalar;
        const float dx = in.deck_x - tx, dy = in.deck_y - ty, dz = in.deck_z - tz;
        const float gain = dx * in.takeoff_nx + dy * in.takeoff_ny + dz * in.takeoff_nz;
        highest = std::max(highest, in.deck_y);
        m_horizontal = std::sqrt(dx * dx + dz * dz); m_height = highest - ty; m_gain = gain;
        p_hd = t.AirHorizontalTravelScore.evaluate(std::sqrt(dx * dx + dz * dz)) * S;
        p_hp = t.AirHeightToPeakScore.evaluate(highest - ty) * S;
        p_thg = t.AirTotalHeightGainScore.evaluate(gain) * S;
        p_spin = t.AirPlayerSpinScore.evaluate(std::fabs(180.f * spin_count)) * S;
        if (in.body_flip != 0 && air_active && air_trick.begun && air_trick.s.category == Category::grabs) num_flips = in.body_flip;
        p_flip = std::fabs(static_cast<float>(num_flips)) * t.AirPointsPerFlip * S;
        // gap trackers: 0 grass, 1 stairs, 2 small drop, 3 large drop (S2 air_gaps; INFERRED for S3)
        const float step = std::sqrt((in.deck_x - lastx) * (in.deck_x - lastx) + (in.deck_z - lastz) * (in.deck_z - lastz));
        lastx = in.deck_x; lastz = in.deck_z;
        const bool active[4] = {in.over_grass && !in.took_off_from_grass, in.over_stairs,
                                in.height_above_ground > t.GapSmallDropHeight, in.height_above_ground > t.GapLargeDropHeight};
        for (int i = 0; i < 4; ++i) {
            if (active[i]) gap_cur[i] += step; else { gap_acc[i] += gap_cur[i]; gap_cur[i] = 0; }
        }
        ent_seen |= in.entities_under;
        trick_score += p_hd + p_hp + p_spin + p_flip + gap_score(); // TotalHeightGain is not part of the live score (§3.6)

        // tricks (§3.7)
        const ScorableId nid = in.trick_id, cid = air_active ? air_trick.s.id : kInvalidId;
        if (nid != cid) {
            if (nid == kInvalidId) end_air_trick_current();
            else if (air_active && db.converts(cid, nid)) {
                air_trick.ended = true; emit(EventType::trick_converted, nid, 0, static_cast<float>(cid));
                air_trick = start(nid, in_air_scalar, 0.f); air_trick.begun = true; air_trick.score += base(air_trick); air_active = air_trick.s.valid();
            } else if (air_active && air_trick.s.category == Category::grabs && !air_trick.begun && db.category(nid) == Category::grabs) {
                ++tweak_count;
                const auto st = air_trick.start_tick;
                air_trick = start(nid, in_air_scalar, tweak_count > 1 ? t.AdditionalMinTrickTimeForTappedGrabTransitions : 0.f);
                air_trick.start_tick = st; air_active = air_trick.s.valid();
            } else {
                tweak_count = 0; end_air_trick_current();
                air_trick = start(nid, in_air_scalar, 0.f); air_active = air_trick.s.valid();
                if (air_active) recent_scalar = penalty(nid);
            }
        }
        if (air_active) {
            update_active(air_trick);
            if (air_trick.begun && air_trick.s.category == Category::grabs) {
                grab_time += kUpdateDelta;
                air_trick.score += air_trick.rate_scalar * t.AirGrabTimeScore.evaluate(grab_time) * kUpdateDelta;
            }
            trick_score += air_trick.score;
        }
    }
    float gap_score() const {
        const PointGraph* g[4] = {&t.GapGrassScore, &t.GapStairsScore, &t.GapSmallDropScore, &t.GapLargeDropScore};
        float sum = 0; for (int i = 0; i < 4; ++i) sum += g[i]->evaluate(gap_acc[i] + gap_cur[i]); return sum;
    }
    bool check_reward() {
        if (!reward_pending) return false;
        if (in.landing_sketchy && in.side_speed > t.MinSideSpeedForSketchyLanding) sketchy = true;
        if (reward_frames == 0) return true;
        --reward_frames; return false;
    }
    void reward_air(bool force_one) {
        if (!reward_pending) return;
        float f = 1.f;
        bool sw = in.riding_switch, fk = in.riding_fakie; if (sw && fk) sw = fk = false;
        if (!force_one) {
            if (sw) f = t.AirToSwitchedBonusScale; // assignment, not multiply (S1/S2)
            if (fk) f *= t.AirToFakieBonusScale;
            if (cur == CollectorState::grind) f *= t.AirToGrindBonusScale;
            if (cur == CollectorState::ground && manual_t.in_state) f *= t.AirToManualBonusScale;
            if (sketchy) f *= t.AirToSketchyLandingPointScale;
        }
        const float pts = (air_seq + air_pending) * f;
        seq += pts; air_seq = air_pending = 0; reward_pending = false;
        emit(EventType::air_rewarded, kInvalidId, pts, f);
    }

    // ---- ground / grind (§3.2-3.4, 3.9) ----
    void enter_ground() { frames_on_ground = 0; ground_hold = 0; }
    void exit_ground() {
        float b = 0;
        if (manual_t.update(false, false, 0, t.ManualTimeScore, t.ManualDistScore, 0, 0, 0, b)) { seq += b; m.state_.finished.manual_length = manual_t.dist; finished(MetricKind::manual); }
        if (power_t.update(false, false, 0, t.PowerslideTimeScore, t.PoweslideDistScore, 0, 0, 0, b)) { seq += b; m.state_.finished.powerslide_length = power_t.dist; finished(MetricKind::powerslide); }
        end_line_trick(manual_s, manual_active); end_line_trick(power_s, power_active);
        if (revert_active) { announce_ending(revert_s); seq += revert_s.score; end_trick(revert_s.s.id, t.RevertPoints); revert_active = false; }
    }
    void update_ground() {
        ++frames_on_ground;
        float live = 0, b = 0;
        // manual (S1 groundcollector.cpp:434-518): the in-state gates run BEFORE StartNewManual, so a manual they reject
        // never exists (no tap award). Only an announced manual survives the slow / connector gates.
        bool mstate = in.nose_manual || in.tail_manual;
        const ScorableId mid = in.nose_manual ? id::manual_nose : id::manual_tail;
        bool announced = manual_active && manual_s.begun;
        if (mstate && !announced && !in_seq && !(in.deck_speed > t.ManualMinSpeed)) mstate = false;
        if (!in.manuals_are_connectors && mstate && in_seq && trick_count > 0 && live_ground < 0.0001f && !in.reverting && !in.anim_is_trick) mstate = false;
        if (!mstate && manual_active && !manual_s.begun) manual_active = false; // gated out before it was ever a manual
        if (mstate && !manual_active) { manual_s = start(mid, 1.f, 0.f); manual_active = manual_s.s.valid(); }
        else if (mstate && manual_active && manual_s.s.id != mid) { // nose<->tail change
            end_line_trick(manual_s, manual_active);
            manual_s = start(mid, 1.f, 0.f); manual_active = manual_s.s.valid();
        }
        if (mstate && manual_active) update_active(manual_s);
        announced = manual_active && manual_s.begun;
        const bool elig = mstate && announced && in.deck_speed > t.ManualMinSpeed;
        if (manual_t.update(mstate, elig, manual_s.rate_scalar, t.ManualTimeScore, t.ManualDistScore, in.deck_x, in.deck_y, in.deck_z, b)) { seq += b; m.state_.finished.manual_length = manual_t.dist; finished(MetricKind::manual); }
        if (!mstate) end_line_trick(manual_s, manual_active);
        if (manual_active) live += manual_s.score;
        live += manual_t.score;
        // powerslide
        const bool pstate = in.powerslide != 0;
        if (pstate && power_active && power_dir != in.powerslide) {
            if (power_t.update(false, false, 0, t.PowerslideTimeScore, t.PoweslideDistScore, 0, 0, 0, b)) { seq += b; m.state_.finished.powerslide_length = power_t.dist; finished(MetricKind::powerslide); }
            end_line_trick(power_s, power_active);
        }
        if (pstate && !power_active) {
            power_dir = in.powerslide; power_s = start(power_dir == 1 ? id::powerslide_fs : id::powerslide_bs, 1.f, 0.f);
            power_active = power_s.s.valid();
        }
        if (power_active) update_active(power_s);
        if (power_t.update(pstate && power_active, pstate && power_active && power_s.begun, power_s.rate_scalar, t.PowerslideTimeScore,
                           t.PoweslideDistScore, in.deck_x, in.deck_y, in.deck_z, b)) { seq += b; m.state_.finished.powerslide_length = power_t.dist; finished(MetricKind::powerslide); }
        if (!pstate) end_line_trick(power_s, power_active);
        if (power_active) live += power_s.score;
        live += power_t.score;
        // revert
        if (in.revert_started && !revert_active) {
            revert_s = start(in.revert_backside ? id::revert_bs : id::revert_fs, 1.f, 0.f); revert_active = revert_s.s.valid();
        }
        if (revert_active) {
            update_active(revert_s); live += revert_s.score;
            if (!in.reverting && !in.revert_started) {
                announce_ending(revert_s); seq += revert_s.score; end_trick(revert_s.s.id, t.RevertPoints); revert_active = false;
            }
        }
        live_ground = live; trick_score += live;
    }
    // Handplant collector (S2 handplant.rs, retail S2 82dfad90/0708/c078/c1f8; INFERRED for Skate 3).
    void enter_handplant() { hp_frames = 0; hp_max_height = 0; hp_active = false; }
    void update_handplant() {
        ++hp_frames;
        if (!hp_active && in.trick_id != kInvalidId) { hp_s = start(in.trick_id, 1.f, 0.f); hp_active = hp_s.s.valid(); }
        if (hp_active) {
            update_active(hp_s);
            if (hp_s.begun) hp_s.score += hp_s.rate_scalar * t.HandplantTimeScore.evaluate(static_cast<float>(hp_frames) * kUpdateDelta) * kUpdateDelta;
            trick_score += hp_s.score;
        }
        hp_max_height = std::max(hp_max_height, in.height_above_ground);
        trick_score += t.HandplantHeightScore.evaluate(hp_max_height);
    }
    void exit_handplant() {
        if (hp_active) { announce_ending(hp_s); end_trick(hp_s.s.id, hp_s.score); hp_active = false; }
        end_trick(id::handplant_height, t.HandplantHeightScore.evaluate(hp_max_height));
        m.state_.finished.handplant_height = hp_max_height; finished(MetricKind::handplant);
    }
    void exit_grind() {
        float b = 0;
        if (grind_t.update(false, false, 0, t.GrindTimeScore, t.GrindLengthScore, 0, 0, 0, b)) { seq += b; m.state_.finished.grind_length = grind_t.dist; finished(MetricKind::grind); }
        end_line_trick(grind_s, grind_active);
    }
    void update_grind() {
        const ScorableId nid = in.grind_id;
        if (grind_active && grind_s.s.id != nid) end_line_trick(grind_s, grind_active);
        if (!grind_active && nid != kInvalidId) { grind_s = start(nid, 1.f, 0.f); grind_active = grind_s.s.valid(); }
        if (grind_active) update_active(grind_s);
        float b = 0;
        // The tracker keeps running across grind-type changes (§3.9).
        if (grind_t.update(true, grind_active && grind_s.begun, grind_s.rate_scalar, t.GrindTimeScore, t.GrindLengthScore,
                           in.deck_x, in.deck_y, in.deck_z, b)) seq += b;
        trick_score += grind_t.score + (grind_active ? grind_s.score : 0.f);
    }

    // ---- collector switching ----
    void switch_collector() {
        if (have_cur && in.state == cur) return;
        const bool to_other = in.state == CollectorState::other || in.state == CollectorState::wipeout;
        if (have_cur) {
            switch (cur) {
            case CollectorState::air: exit_air(!to_other); break;
            case CollectorState::ground: exit_ground(); break;
            case CollectorState::grind: exit_grind(); break;
            case CollectorState::handplant: exit_handplant(); break;
            default: break;
            }
        }
        cur = in.state; have_cur = true;
        switch (cur) {
        case CollectorState::air: enter_air(); break;
        case CollectorState::ground: enter_ground(); break;
        case CollectorState::handplant: enter_handplant(); break;
        default: break;
        }
    }

    bool worthy() const {
        switch (cur) {
        case CollectorState::air: return in_seq || air_frames > 5 || in.anim_is_trick;
        case CollectorState::grind: return true;
        case CollectorState::handplant: return true;
        case CollectorState::ground:
            return trick_score > 0.f || in.reverting || in.anim_is_trick || in.powerslide != 0 ||
                   (in_seq && (in.wheels_in_contact < 3 && (in.manuals_are_connectors || trick_count == 0))) ||
                   (in_seq && frames_on_ground < 3) || (in_seq && in.pumping_accel > 0.1f);
        default: return false;
        }
    }

    // ---- meters (§6) ----
    static bool decrement(Meter& mt, float frac, bool prevent_zero) {
        mt.just_zero = false;
        if (mt.points <= 0.f) return false;
        const float prev = mt.points;
        mt.points -= mt.rate * kUpdateDelta * frac;
        if (prevent_zero && mt.points < 1.001f && prev > 1.000001f) { mt.points = prev; return true; }
        if (mt.points <= 0.f) { mt.points = 0.f; mt.just_zero = true; }
        return false;
    }
    void momentum_end(float raw) {
        momentum.points = std::min(momentum.points + raw, momentum.max);
        float tier = 1.f;
        if (momentum.points >= t.MomentumMeterThirdMultiplierPointThreshold) tier = t.MomentumMeterThirdMultiplier;
        else if (momentum.points >= t.MomentumMeterSecondMultiplierPointThreshold) tier = t.MomentumMeterSecondMultiplier;
        else if (momentum.points >= t.MomentumMeterFirstMultiplierPointThreshold) tier = t.MomentumMeterFirstMultiplier;
        if (tier > multiplier || raw > t.MomentumMeterMinSequenceScore) multiplier = tier;
    }

    void wipeout_holder() {
        air_pending = 0.f; if (t.wipeout_loses_all_air) air_seq = 0.f;
    }

    void check_sequence(bool just_wiped) {
        float scale = 1.f; bool w = false;
        if (just_wiped) { wipeout_holder(); scale = t.WipeoutSequencePenalty; w = true; emit(EventType::bailed, kInvalidId, trick_score); }
        const bool wo = just_wiped ? false : worthy();
        just_began = just_finished = false;
        if (!in_seq) { if (wo) { in_seq = just_began = true; } }
        else if (wo) { if (in.reset_sequence) { just_finished = true; } }
        else { in_seq = false; just_finished = true; }
        if (just_began) emit(EventType::sequence_began);
        if (!just_finished) return;
        if (check_reward_forced()) {}
        const float raw = air_pending + air_seq + seq;
        const float pts = scale >= 1.f ? raw : raw * scale;
        float mult = 1.f;
        if (in.multiplier_active) {
            mult = multiplier; momentum_end(pts);
            if (multiplier > 1.01f) line_meter.points = std::min(line_meter.points + pts, line_meter.max);
        }
        const float banked = mult * pts;
        const bool line_active = in.multiplier_active && line_meter.points > 0.f;
        if (line_active) { if (line <= 0.f && banked > 0.f) emit(EventType::line_started); line += banked; }
        emit(EventType::sequence_finished, kInvalidId, banked, mult, w);
        if (!w) { m.state_.finished.sequence_size = trick_count - tapped; finished(MetricKind::sequence); }
        seq = air_seq = air_pending = 0; trick_count = tapped = 0;
        if (in.reset_sequence && wo) { in_seq = true; just_began = true; emit(EventType::sequence_began); }
    }
    bool check_reward_forced() { if (reward_pending) { reward_air(false); } return false; }

    void check_line(bool just_wiped) {
        if (just_wiped || line_meter.just_zero) {
            emit(EventType::line_finished, kInvalidId, line);
            line_meter.points = 0; multiplier = 1.f; session += line; line = 0; line_acc.fill(0);
        } else if (line_meter.seconds() <= 0.f) {
            session += line; line = 0; if (!in_seq) line_acc.fill(0);
        }
    }

    void step(const FrameInput& frame) {
        m.events_.clear(); in = frame;
        if (in.reset) reset();
        const float old_mult = multiplier;
        trick_score = 0; live_ground = 0;
        const bool just_wiped = in.state == CollectorState::wipeout && (!have_cur || cur != CollectorState::wipeout);
        switch_collector();
        switch (cur) {
        case CollectorState::air: update_air(); break;
        case CollectorState::ground: update_ground(); break;
        case CollectorState::grind: update_grind(); break;
        case CollectorState::handplant: update_handplant(); break;
        default: break;
        }
        if (check_reward()) reward_air(false);
        // Meter drain rates depend on the collector (§6.2).
        float lf = 1.f, mf = 1.f;
        if (cur == CollectorState::air) { lf = t.AirLineCountdown; mf = t.AirMomentumCountdown; }
        else if (cur == CollectorState::handplant) { lf = t.HandplantLineCountdown; mf = t.HandplantMomentumCountdown; }
        else if (cur == CollectorState::grind) { lf = t.GrindLineCountdown; mf = t.GrindMomentumCountdown; }
        else if (cur == CollectorState::ground && trick_score > 0.f) { lf = t.GroundTrickLineCountdown; mf = t.GroundTrickMomentumCountdown; }
        if (cur == CollectorState::ground && in_seq) ++ground_hold; else if (cur != CollectorState::ground) ground_hold = 0;
        const bool prevent = in_seq && (cur != CollectorState::ground || ground_hold < static_cast<int>(t.MaxSecondsGroundSequenceMaintainsLine * kUpdateHz));
        decrement(line_meter, lf, prevent); decrement(momentum, mf, false);
        check_sequence(just_wiped);
        check_line(just_wiped);
        if (multiplier != old_mult) emit(EventType::multiplier_changed, kInvalidId, multiplier, old_mult);

        auto& s = m.state_;
        s.session_score = session; s.line_score = line; s.sequence_score = air_seq + air_pending + seq; s.trick_score = trick_score;
        s.hud_sequence_score = s.sequence_score + trick_score; s.multiplier = multiplier;
        s.pre_multiplied_hud_score = multiplier * s.hud_sequence_score;
        s.momentum_points = momentum.points; s.line_points = line_meter.points; s.line_seconds = line_meter.seconds();
        s.in_sequence = in_seq; s.trick_count = trick_count; s.tapped_trick_count = tapped; s.collector = cur;
        s.current_trick = air_active ? air_trick.s.id : (grind_active ? grind_s.s.id : kInvalidId);
        s.current_trick_announced = air_active ? air_trick.begun : (grind_active ? grind_s.begun : false);
        s.spin_180_count = spin_count;
        s.manualing = manual_t.in_state; s.nose_manual = manual_t.in_state && manual_active && manual_s.s.id == id::manual_nose;
        s.manual_length = manual_t.in_state ? manual_t.dist : 0.f; s.manual_time = manual_t.in_state ? manual_t.time : 0.f;
        s.grinding = cur == CollectorState::grind; s.grind_length = s.grinding ? grind_t.dist : 0.f;
        s.air_spin_degrees = cur == CollectorState::air ? std::fabs(player_angle + board_angle) : 0.f;
        ++m.tick_;
    }
};

ScoreModule::ScoreModule(const TrickDatabase& db, const ScoringTuning& tuning)
    : db_(db), t_(tuning), impl_(std::make_unique<Impl>(*this, db, tuning)) {}
ScoreModule::~ScoreModule() = default;
void ScoreModule::reset() { impl_->reset(); tick_ = 0; events_.clear(); }
void ScoreModule::step(const FrameInput& in) { impl_->step(in); }

} // namespace skate3::scoring
