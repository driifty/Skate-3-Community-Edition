// Structural tests of the Score2 port. They use ScoringTuning::provisional_for_tests(), so they check
// rules and determinism, not retail point values.
#include "skate3/scoring.hpp"

#include <cmath>
#include <cstdio>
#include <functional>

using namespace skate3::scoring;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static TrickDatabase make_db() {
    TrickDatabase db;
    db.add({10, Category::flips, TrickType::flip, 100, 0.2f, "Kickflip"});
    db.add({11, Category::flips, TrickType::flip, 100, 0.2f, "Heelflip"});
    db.add({20, Category::grabs, TrickType::grab, 50, 0.1f, "Indy"});
    db.add({30, Category::grinds, TrickType::grind, 80, 0.1f, "50-50"});
    db.add({id::manual_tail, Category::ground, TrickType::manual, 20, 0.1f, "Manual"});
    for (ScorableId m : {id::air_horizontal_distance, id::air_height_to_peak, id::air_total_height_gain, id::air_player_spin, id::air_player_flip})
        db.add({m, Category::metric, TrickType::none, 0, 0.f, "metric"});
    return db;
}

struct Run {
    TrickDatabase db = make_db();
    ScoringTuning t = ScoringTuning::provisional_for_tests();
    ScoreModule m{db, t};
    std::vector<ScoreEvent> log;
    void ticks(int n, const FrameInput& f) { for (int i = 0; i < n; ++i) { m.step(f); log.insert(log.end(), m.events().begin(), m.events().end()); } }
    float banked() const { float b = 0; for (auto& e : log) if (e.type == EventType::sequence_finished) b += e.value; return b; }
    int count(EventType ty) const { int c = 0; for (auto& e : log) if (e.type == ty) ++c; return c; }
};

static FrameInput ground(float speed = 5) { FrameInput f; f.state = CollectorState::ground; f.deck_speed = speed; f.takeoff_tangential_speed = speed; return f; }
static FrameInput air(ScorableId trick = kInvalidId) { FrameInput f; f.state = CollectorState::air; f.trick_id = trick; f.takeoff_tangential_speed = 5; return f; }

// One kickflip: 40 air ticks then land and roll.
static void kickflip(Run& r, ScorableId trick = 10) { r.ticks(5, ground()); r.ticks(40, air(trick)); r.ticks(30, ground()); }

int main() {
    { // graph
        auto g = PointGraph::linear(0, 0, 10, 100);
        CHECK(g.evaluate(5) == 50.f); CHECK(g.evaluate(-1) == 0.f); CHECK(g.evaluate(20) == 100.f);
    }
    { // a flip is begun once, ended once, banked once, and its base reaches the combo
        Run r; kickflip(r);
        CHECK(r.count(EventType::trick_begun) == 1); CHECK(r.count(EventType::trick_ended) == 1);
        CHECK(r.count(EventType::sequence_began) == 1); CHECK(r.count(EventType::sequence_finished) == 1);
        CHECK(r.banked() >= 100.f);
    }
    { // tap trick: ends before MinTrickTime -> base * TapTrickPointScalar
        Run r; r.ticks(5, ground()); r.ticks(3, air(10)); r.ticks(40, air()); r.ticks(30, ground());
        bool tap = false; for (auto& e : r.log) if (e.type == EventType::trick_ended) { tap = e.tap; CHECK(std::fabs(e.value - 50.f) < 1e-3f); }
        CHECK(tap);
    }
    { // repetition penalty: the same trick in the same line scores less
        Run r; kickflip(r); kickflip(r);
        std::vector<float> ends; for (auto& e : r.log) if (e.type == EventType::trick_ended) ends.push_back(e.value);
        CHECK(ends.size() == 2 && ends[1] < ends[0]);
    }
    { // multiplier: x1 for the first combo, tier rises afterwards, applied to whole combos
        Run r; kickflip(r);
        CHECK(r.m.state().multiplier == 1.5f); // 100+ points reached First threshold (test tuning)
        float first_mult = 0; for (auto& e : r.log) if (e.type == EventType::sequence_finished) first_mult = e.value2;
        CHECK(first_mult == 1.f);
        for (int i = 0; i < 12; ++i) kickflip(r, i % 2 ? 10 : 11);
        CHECK(r.m.state().multiplier >= 2.f);
        CHECK(r.m.state().multiplier <= 3.f);
    }
    { // bail: combo multiplied by WipeoutSequencePenalty (0 in test tuning), line ends, multiplier resets
        Run r; kickflip(r); r.ticks(5, ground()); r.ticks(40, air(11));
        FrameInput w; w.state = CollectorState::wipeout; r.ticks(10, w);
        CHECK(r.count(EventType::bailed) == 1);
        CHECK(r.log.back().type != EventType::sequence_finished || r.log.back().value == 0.f);
        CHECK(r.m.state().multiplier == 1.f);
        CHECK(r.m.state().line_score == 0.f);
    }
    { // grind + manual accumulate continuous points, only above ManualMinSpeed
        Run fast, slow;
        for (Run* r : {&fast, &slow}) {
            r->ticks(5, ground()); r->ticks(10, air());
            FrameInput g; g.state = CollectorState::grind; g.grind_id = 30;
            for (int i = 0; i < 60; ++i) { g.deck_x = i * 0.1f; r->ticks(1, g); }
            r->ticks(10, air());
        }
        FrameInput mf = ground(5), ms = ground(0.5f); mf.tail_manual = ms.tail_manual = true; mf.wheels_in_contact = ms.wheels_in_contact = 2;
        fast.ticks(60, mf); slow.ticks(60, ms); fast.ticks(10, ground()); slow.ticks(10, ground());
        CHECK(fast.banked() > slow.banked());
        CHECK(fast.count(EventType::sequence_finished) == 1);
    }
    { // spin quantisation: 150 deg counts as a 180 with a 40 deg allowance, 130 does not
        Run a, b;
        for (int i = 0; i < 30; ++i) { auto f = air(); f.player_spin_delta_deg = 5.f; a.ticks(1, f); f.player_spin_delta_deg = 130.f / 30.f; b.ticks(1, f); }
        CHECK(a.m.state().spin_180_count == 1); CHECK(b.m.state().spin_180_count == 0);
    }
    { // frame-rate independence: same gameplay timeline at different render rates -> identical result
        float results[6]; int idx = 0;
        for (double fps : {30.0, 60.0, 120.0, 144.0, 240.0, 333.0}) {
            Run r; FixedStepper clock;
            const double total = 6.0, dt = 1.0 / fps;
            for (double tt = 0; tt < total; tt += dt) {
                for (int n = clock.advance(dt); n > 0; --n) {
                    const auto tick = clock.ticks() - n; // timeline is a function of sim ticks only
                    const int phase = static_cast<int>(tick % 120);
                    r.ticks(1, phase < 50 ? air(phase < 30 ? 20 : kInvalidId) : ground());
                }
            }
            results[idx++] = r.m.state().session_score + r.m.state().line_score + r.banked();
        }
        for (int i = 1; i < 6; ++i) CHECK(results[i] == results[0]);
    }
    std::printf(failures ? "scoring tests: %d failure(s)\n" : "scoring tests: all passed\n", failures);
    return failures ? 1 : 0;
}
