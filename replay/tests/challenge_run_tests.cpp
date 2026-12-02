// ==== demo files v2 ==== challenge_run.hpp: which range F10 saves in a challenge (the whole last run, not the two minutes).
#include "skate3/replay/challenge_run.hpp"

#include <cstdio>

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); ++failures; }
}
using Range = std::optional<std::pair<std::uint64_t, std::uint64_t>>;
bool is(const Range& r, std::uint64_t from, std::uint64_t to) { return r && r->first == from && r->second == to; }
} // namespace

int main() {
    using skate3::replay::demo::ChallengeRun;
    { // outside a challenge there is no run: F10 keeps the two minutes
        ChallengeRun run;
        for (std::uint64_t t = 0; t < 1000; ++t) run.tick(t, -1);
        check(!run.pick(1000), "no challenge, no run");
    }
    { // online: this player's turn from tick 300 to 1500, then another's
        ChallengeRun run;
        for (std::uint64_t t = 0; t < 300; ++t) run.tick(t, -1);
        for (std::uint64_t t = 300; t < 1500; ++t) run.tick(t, 0);
        check(is(run.pick(1500), 300, 1500), "during the turn: from its start to now");
        for (std::uint64_t t = 1500; t < 2400; ++t) run.tick(t, -2);
        check(is(run.pick(2400), 300, 1500), "after the turn, in the challenge: the whole turn");
        for (std::uint64_t t = 2400; t < 6000; ++t) run.tick(t, -2);
        check(is(run.pick(6000), 300, 1500), "a long wait for the other players: still the turn");
    }
    { // the challenge ends: the run stays for 20 s, then F10 is the two minutes again
        ChallengeRun run;
        for (std::uint64_t t = 0; t < 1200; ++t) run.tick(t, 0);
        for (std::uint64_t t = 1200; t < 1260; ++t) run.tick(t, -1);
        check(is(run.pick(1260), 0, 1200), "just after the challenge");
        for (std::uint64_t t = 1260; t < 1200 + ChallengeRun::kept_after; ++t) run.tick(t, -1);
        check(is(run.pick(1200 + ChallengeRun::kept_after), 0, 1200), "20 s after it ended: still kept");
        check(!run.pick(1200 + ChallengeRun::kept_after + 1), "20 s and a tick after: gone");
    }
    { // Party Play: a run a player's turn; the next player's turn has just begun: F10 means the round that just ended
        ChallengeRun run;
        for (std::uint64_t t = 0; t < 900; ++t) run.tick(t, 0);
        for (std::uint64_t t = 900; t < 960; ++t) run.tick(t, 1);
        check(is(run.pick(960), 0, 900), "the next player's turn is a second old: the round that ended");
        for (std::uint64_t t = 960; t < 900 + ChallengeRun::fresh; ++t) run.tick(t, 1);
        check(is(run.pick(900 + ChallengeRun::fresh - 1), 0, 900), "nine and a half seconds into the next turn: still the earlier one");
        for (std::uint64_t t = 900 + ChallengeRun::fresh; t < 2000; ++t) run.tick(t, 1);
        check(is(run.pick(2000), 900, 2000), "well into the next player's turn: that one, to now");
    }
    { // the first run of a challenge has no earlier one: it counts at once
        ChallengeRun run;
        for (std::uint64_t t = 0; t < 30; ++t) run.tick(t, 0);
        check(is(run.pick(30), 0, 30), "the first run counts from its first tick");
    }
    { // a turn handed over and back in a blink, and a stretch under two seconds, are not runs
        ChallengeRun run;
        for (std::uint64_t t = 0; t < 2000; ++t) run.tick(t, 0);
        for (std::uint64_t t = 2000; t < 2010; ++t) run.tick(t, 1);
        for (std::uint64_t t = 2010; t < 2100; ++t) run.tick(t, 0);
        check(is(run.pick(2100), 0, 2000), "the turn handed back after ten ticks: the earlier run is still the last");
        for (std::uint64_t t = 2100; t < 4000; ++t) run.tick(t, -2);
        check(is(run.pick(4000), 0, 2000), "a 90-tick stretch is no run either");
    }
    { // a new challenge after a pause: its first turn replaces nothing until it is ten seconds old
        ChallengeRun run;
        for (std::uint64_t t = 0; t < 1000; ++t) run.tick(t, 0);
        for (std::uint64_t t = 1000; t < 1100; ++t) run.tick(t, -1);
        for (std::uint64_t t = 1100; t < 1300; ++t) run.tick(t, 2);
        check(is(run.pick(1300), 0, 1000), "a new challenge's first seconds: the earlier run");
        for (std::uint64_t t = 1300; t < 3000; ++t) run.tick(t, 2);
        check(is(run.pick(3000), 1100, 3000), "and then its own run");
    }
    { // the run is the time the skater is free: the intro scene, the round prompt and the 3-2-1 (pinned: -2) are not in it
      // (user: "it saves the last like 50 s when the run was 35")
        ChallengeRun run;
        for (std::uint64_t t = 0; t < 100; ++t) run.tick(t, -1);
        for (std::uint64_t t = 100; t < 1000; ++t) run.tick(t, -2);      // the intro, "Round 1", 3-2-1
        for (std::uint64_t t = 1000; t < 3100; ++t) run.tick(t, 0);      // the 35 s round
        check(is(run.pick(3100), 1000, 3100), "during the round: from the moment the skater was free");
        for (std::uint64_t t = 3100; t < 3200; ++t) run.tick(t, -2);     // time expired: pinned again
        check(is(run.pick(3200), 1000, 3100), "just after the round: exactly the round, 35 s");
        for (std::uint64_t t = 3200; t < 4100; ++t) run.tick(t, -2);     // results, the next round's intro
        for (std::uint64_t t = 4100; t < 4300; ++t) run.tick(t, 0);      // round 2 has just begun
        check(is(run.pick(4300), 1000, 3100), "a few seconds into the next round: still the round that ended");
        for (std::uint64_t t = 4300; t < 6200; ++t) run.tick(t, 0);
        check(is(run.pick(6200), 4100, 6200), "well into the next round: that one");
    }
    { // a respawn pins the skater for a moment: still one run
        ChallengeRun run;
        for (std::uint64_t t = 0; t < 1000; ++t) run.tick(t, 0);
        for (std::uint64_t t = 1000; t < 1180; ++t) run.tick(t, -2);     // three seconds
        for (std::uint64_t t = 1180; t < 2400; ++t) run.tick(t, 0);
        check(is(run.pick(2400), 0, 2400), "back within five seconds: the run goes on");
        for (std::uint64_t t = 2400; t < 2500; ++t) run.tick(t, -2);
        check(is(run.pick(2500), 0, 2400), "and ends where the skater was pinned for good");
        for (std::uint64_t t = 2500; t < 3000; ++t) run.tick(t, -2);
        check(is(run.pick(3000), 0, 2400), "the run is still the last once the gap has passed");
    }
    { // pinned for longer than five seconds: two runs
        ChallengeRun run;
        for (std::uint64_t t = 0; t < 1000; ++t) run.tick(t, 0);
        for (std::uint64_t t = 1000; t < 1600; ++t) run.tick(t, -2);     // ten seconds
        for (std::uint64_t t = 1600; t < 1700; ++t) run.tick(t, 0);
        check(is(run.pick(1700), 0, 1000), "a new run a second old: the earlier one is the last");
        for (std::uint64_t t = 1700; t < 3000; ++t) run.tick(t, 0);
        check(is(run.pick(3000), 1600, 3000), "and ten seconds in: the new one");
    }
    if (failures) std::printf("challenge_run_tests: %d failure(s)\n", failures);
    else std::printf("challenge_run_tests: all passed\n");
    return failures == 0 ? 0 : 1;
}
