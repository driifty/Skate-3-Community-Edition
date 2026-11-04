// Loads the owned retail vault (db.big) into the Score2 port and checks scenario results that follow
// directly from CONFIRMED vault values. Usage: skate3_scoring_retail_tests <path to data/big/db.big>
#include "../tools/deck_viewer/scoring_retail.hpp"

#include <cmath>
#include <cstdio>

using namespace skate3;
using namespace skate3::scoring;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)
static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f * std::max(1.f, std::fabs(b)); }

struct Run {
    ScoreModule m; std::vector<ScoreEvent> log;
    Run(const TrickDatabase& db, const ScoringTuning& t) : m(db, t) {}
    void ticks(int n, const FrameInput& f) { for (int i = 0; i < n; ++i) { m.step(f); log.insert(log.end(), m.events().begin(), m.events().end()); } }
    std::vector<float> values(EventType ty) const { std::vector<float> v; for (auto& e : log) if (e.type == ty) v.push_back(e.value); return v; }
};
static FrameInput ground(float speed = 6) { FrameInput f; f.deck_speed = speed; f.takeoff_tangential_speed = speed; return f; }
static FrameInput air(ScorableId trick, float speed = 6) { FrameInput f = ground(speed); f.state = CollectorState::air; f.trick_id = trick; return f; }

int main(int argc, char** argv) {
    const char* path = argc > 1 ? argv[1] : "../data/big/db.big";
    viewer::RetailScoring rs;
    try { viewer::load_retail_scoring(path, rs); }
    catch (const std::exception& e) { std::printf("cannot load %s: %s\n", path, e.what()); return 2; }
    const auto& t = rs.tuning;
    std::printf("tricks %zu, missing fields %zu\n", rs.trick_count, rs.missing_fields.size());
    for (const auto& f : rs.missing_fields) std::printf("  missing %s\n", f.c_str());
    CHECK(rs.missing_fields.empty());

    // CONFIRMED vault values (research/SCORING_RETAIL_DATA_S3.md 2.1/2.2).
    CHECK(t.MomentumMeterFirstMultiplier == 1.5f && t.MomentumMeterSecondMultiplier == 2.f && t.MomentumMeterThirdMultiplier == 3.f);
    CHECK(t.MomentumMeterFirstMultiplierPointThreshold == 50.f && t.MomentumMeterSecondMultiplierPointThreshold == 450.f &&
          t.MomentumMeterThirdMultiplierPointThreshold == 800.f);
    CHECK(t.TapTrickPointScalar == 0.3f && t.ManualMinSpeed == 2.f && t.AirPointsPerFlip == 300.f && t.AirThresholdFor180Spins == 80.f);
    CHECK(near(t.DuplicateTrickPenalty.evaluate(1), 0.5f) && near(t.DuplicateTrickPenalty.evaluate(4), 0.06125f));
    CHECK(near(t.AirPlayerSpinScore.evaluate(360), 360.f));
    CHECK(t.OverEntityPoints[1] == 500.f && t.OverEntityBonusScale[1] == 1.5f);

    const auto* kick = rs.tricks.find(96);
    CHECK(kick && kick->base_score == 100 && kick->category == Category::flips);
    if (!kick) return 1;

    { // kickflip: base 100, then the same trick again in the line scores x0.5 (DuplicateTrickPenalty)
        Run r(rs.tricks, t);
        auto flip = [&] { r.ticks(5, ground()); r.ticks(40, air(96)); r.ticks(30, ground()); };
        flip();
        const auto first = r.values(EventType::sequence_finished);
        CHECK(first.size() == 1 && near(first[0], 100.f));   // banked at the pre-combo multiplier x1
        CHECK(r.m.state().multiplier == 1.5f);                // 100 momentum points >= 50 -> x1.5
        flip();
        const auto ends = r.values(EventType::trick_ended);
        CHECK(ends.size() == 2 && near(ends[1], 50.f));
        const auto banked = r.values(EventType::sequence_finished);
        CHECK(banked.size() == 2 && near(banked[1], 75.f));   // 50 * x1.5
        std::printf("kickflip x2: banked %.1f then %.1f, multiplier %.2f, line %.1f\n", banked[0], banked.size() > 1 ? banked[1] : 0.f,
                    r.m.state().multiplier, r.m.state().line_score);
    }
    { // stationary takeoff (tangential speed below 4) scales air points by 0.2
        Run r(rs.tricks, t); r.ticks(5, ground(1)); r.ticks(40, air(96, 1)); r.ticks(30, ground(1));
        const auto b = r.values(EventType::sequence_finished);
        CHECK(b.size() == 1 && near(b[0], 20.f));
    }
    { // 360 body spin with an 80 degree allowance: 280 degrees counts as a 360 -> AirPlayerSpin(360)=360
        Run r(rs.tricks, t); r.ticks(5, ground());
        for (int i = 0; i < 40; ++i) { auto f = air(kInvalidId); f.player_spin_delta_deg = 7.f; r.ticks(1, f); }
        CHECK(r.m.state().spin_180_count == 2);
        r.ticks(30, ground());
        const auto b = r.values(EventType::sequence_finished);
        CHECK(b.size() == 1 && near(b[0], 360.f));
    }
    { // bail: WipeoutSequencePenalty 0 -> combo worth nothing; line ends; multiplier back to x1
        Run r(rs.tricks, t); r.ticks(5, ground()); r.ticks(40, air(96)); r.ticks(30, ground());
        r.ticks(5, ground()); r.ticks(40, air(96));
        FrameInput w; w.state = CollectorState::wipeout; r.ticks(10, w);
        const auto b = r.values(EventType::sequence_finished);
        CHECK(b.size() == 2 && b[1] == 0.f);
        CHECK(r.m.state().multiplier == 1.f && r.m.state().session_score == 100.f);
    }
    { // clearing a moving vehicle: x1.5 air metrics and a flat 500 reward, itself scaled by the bonus (S2 rule)
        Run r(rs.tricks, t); r.ticks(5, ground());
        for (int i = 0; i < 40; ++i) { auto f = air(96); f.entities_under = (i > 10 && i < 25) ? 0x2 : 0; r.ticks(1, f); }
        r.ticks(30, ground());
        const auto e = r.values(EventType::entity_cleared);
        CHECK(e.size() == 1 && near(e[0], 750.f));
        const auto b = r.values(EventType::sequence_finished);
        CHECK(b.size() == 1 && near(b[0], 850.f));
    }
    CHECK(rs.thresholds.size() == 15);
    { // stair gap: 4 m of air over stairs (physics surface 8) -> GapStairsScore(4) = 100 (Hash_2D52116C69E3E1BE graph)
        Run r(rs.tricks, t); r.ticks(5, ground());
        for (int i = 0; i <= 40; ++i) { auto f = air(kInvalidId); f.deck_x = 0.1f * static_cast<float>(i); f.over_stairs = true; r.ticks(1, f); }
        auto g = ground(); g.deck_x = 4.f; r.ticks(30, g);
        const auto gaps = r.values(EventType::gap);
        CHECK(gaps.size() == 1 && near(gaps[0], 100.f));
        CHECK(near(r.m.state().finished.gaps[1], 4.f));
        const auto b = r.values(EventType::sequence_finished);
        CHECK(b.size() == 1 && near(b[0], 100.f));
    }
    { // handplant collector: fs_handplant (id 139, base 100) held 1 s at 4.5 m -> base 100 + HandplantHeightScore(4.5) 150
        Run r(rs.tricks, t); r.ticks(5, ground());
        FrameInput h; h.state = CollectorState::handplant; h.trick_id = 139; h.height_above_ground = 4.5f;
        r.ticks(60, h); r.ticks(30, ground());
        const auto b = r.values(EventType::sequence_finished);
        CHECK(b.size() == 1 && near(b[0], 250.f));
        CHECK(near(r.m.state().finished.handplant_height, 4.5f));
    }
    { // kickflip landed into a manual: the displayed combo score must never go down while the combo is alive
        Run r(rs.tricks, t); r.ticks(5, ground());
        float last = 0.f; int drops = 0;
        auto watch = [&](const FrameInput& f, int n) {
            for (int i = 0; i < n; ++i) {
                r.ticks(1, f);
                const float hud = r.m.state().hud_sequence_score;
                if (r.m.state().in_sequence && hud + 1e-3f < last) { ++drops; std::printf("  drop %.2f -> %.2f at tick %d\n", last, hud, r.m.tick()); }
                last = r.m.state().in_sequence ? hud : 0.f;
            }
        };
        watch(air(96), 40);
        FrameInput m = ground(5); m.tail_manual = true; m.wheels_in_contact = 2;
        for (int i = 0; i < 180; ++i) { m.deck_x = 0.08f * static_cast<float>(i); watch(m, 1); }
        CHECK(drops == 0);
    }
    { // slow manual outside a combo (speed 1 < ManualMinSpeed 2): never a manual, no tap awards, nothing banked
        Run r(rs.tricks, t); r.ticks(5, ground(1));
        FrameInput m = ground(1); m.tail_manual = true; m.wheels_in_contact = 2;
        r.ticks(60, m); r.ticks(30, ground(1));
        CHECK(r.values(EventType::trick_ended).empty());
        CHECK(r.m.state().hud_sequence_score == 0.f && r.m.state().line_score == 0.f);
    }
    { // challenge_trick_group membership used by the mission objectives (Tricks.DidSpecificTrickGroup)
        const auto& g = rs.trick_groups;
        std::printf("trick groups %zu; kickflip in %zu groups, fs_50_50 in %zu, nosemanual in %zu\n", g.group_count(),
                    g.of("kickflip").size(), g.of("fs_50_50").size(), g.of("nosemanual").size());
        CHECK(g.group_count() >= 80);
        CHECK(g.of("kickflip").count("fliptricks") == 1);
        CHECK(g.of("fs_50_50").count("grinds") == 1);
        CHECK(g.of("nosemanual").count("manual_group") == 1);
        CHECK(g.of("bs_tailslide").count("just_slides") == 1 && g.of("bs_tailslide").count("grinds") == 1);
        CHECK(g.of("kickflip").count("grinds") == 0);
    }
    std::printf(failures ? "retail scoring: %d failure(s)\n" : "retail scoring: all passed\n", failures);
    return failures ? 1 : 0;
}
