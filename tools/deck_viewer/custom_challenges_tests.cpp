// SPDX-License-Identifier: GPL-3.0-only
// ==== custom maps ==== The parts of a custom map's challenges that are written here rather than taken from the retail
// records (viewer/examples/custom_challenges.hpp, custom_challenge_lines.hpp), with made-up telemetry and no game data:
//  - the objective tests: a Hall of Meat bail in the box worth a score, a trick of a group landed in the box;
//  - the AI line made from a drawn curve (the leader's route, a racer's line);
//  - the small rules (ids, lists, corner cutting).
// Usage: skate3_custom_challenges_tests   (exit 0 when every check holds)
#include "custom_challenge_lines.hpp"
#include "skate3/missions/runtime.hpp"

#include <cstdio>

using namespace skate3;
namespace cc = viewer::host::custom_challenges;
namespace lw = viewer::living_world;

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); ++failures; }
}
constexpr std::uint64_t kBox = 77;
// One objective with `source`, and the box (id kBox): 4 m cube around (0, 2, 0).
missions::Mission one(std::string source) {
    missions::Mission m;
    m.id = "cm_test";
    m.district = "DIST_Test";
    m.objectives.push_back({"objective", "objective", "", std::move(source), "custom"});
    missions::Volume v;
    v.id = kBox;
    v.name = "box";
    v.supported = true;
    v.center = {0.f, 2.f, 0.f};
    v.half = {2.f, 2.f, 2.f};
    v.axes = {missions::Point{1.f, 0.f, 0.f}, missions::Point{0.f, 1.f, 0.f}, missions::Point{0.f, 0.f, 1.f}};
    m.volumes.push_back(v);
    return m;
}
// A tick of plain riding at `at`: every native the tests' predicates read has an answer.
missions::Frame riding(missions::Point at) {
    missions::Frame f;
    f.position = at;
    f.in_sequence = f.sequence_completed = f.went_off_board = f.wiping_out = f.used_session_marker = false;
    f.trick_groups = f.trick_groups_this_frame = std::set<std::string>{};
    f.values["ObjectiveHOM.GetScore"] = 0;
    f.values["Wipeout.IsWipeoutOver"] = 0;
    f.booleans.insert("Wipeout.IsWipeoutOver");
    return f;
}
// The objective's answer this tick: 1 true, 0 false, -1 the script failed (its error is printed).
int answer(missions::ObjectiveRuntime& runtime, const missions::Frame& frame) {
    const auto results = runtime.update(frame);
    if (results.empty() || !results[0].error.empty() || !results[0].value) {
        std::printf("objective error: %s\n", results.empty() ? "no result" : results[0].error.c_str());
        return -1;
    }
    return *results[0].value ? 1 : 0;
}
const missions::Point inside{0.f, 1.f, 0.f}, outside{40.f, 1.f, 0.f};

void hall_of_meat() {
    const auto mission = one(cc::detail::bail_in_volume(kBox, 1000));
    { // a bail in the box: it counts once its score is reached and the bail is over
        missions::ObjectiveRuntime r(mission);
        auto f = riding(inside);
        check(answer(r, f) == 0, "hall of meat: riding through the box is not a bail");
        f.wiping_out = true;
        f.values["ObjectiveHOM.GetScore"] = 500;
        check(answer(r, f) == 0, "hall of meat: a bail under the score");
        f.values["ObjectiveHOM.GetScore"] = 1500;
        check(answer(r, f) == 0, "hall of meat: the score is reached but the bail is still going");
        f.values["Wipeout.IsWipeoutOver"] = 1;
        check(answer(r, f) == 1, "hall of meat: a bail in the box worth the score, over");
    }
    { // a bail that never touches the box
        missions::ObjectiveRuntime r(mission);
        auto f = riding(outside);
        f.wiping_out = true;
        f.values["ObjectiveHOM.GetScore"] = 9000;
        f.values["Wipeout.IsWipeoutOver"] = 1;
        check(answer(r, f) == 0, "hall of meat: a bail outside the box");
    }
    { // a bail that starts outside and tumbles into the box
        missions::ObjectiveRuntime r(mission);
        auto f = riding(outside);
        f.wiping_out = true;
        f.values["ObjectiveHOM.GetScore"] = 400;
        check(answer(r, f) == 0, "hall of meat: the bail starts outside");
        f.position = inside;
        f.values["ObjectiveHOM.GetScore"] = 2000;
        check(answer(r, f) == 0, "hall of meat: in the box, not over yet");
        f.position = outside; // and out again: it passed through the box
        f.values["Wipeout.IsWipeoutOver"] = 1;
        check(answer(r, f) == 1, "hall of meat: a bail that passed through the box");
    }
    { // a second bail starts clean: the first one's score in the box does not carry over
        missions::ObjectiveRuntime r(mission);
        auto f = riding(inside);
        f.wiping_out = true;
        f.values["ObjectiveHOM.GetScore"] = 300;
        check(answer(r, f) == 0, "hall of meat: a small bail in the box");
        f = riding(outside);
        check(answer(r, f) == 0, "hall of meat: back on the board");
        f.wiping_out = true;
        f.values["ObjectiveHOM.GetScore"] = 5000;
        f.values["Wipeout.IsWipeoutOver"] = 1;
        check(answer(r, f) == 0, "hall of meat: the next bail is outside the box");
    }
}

void tricks() {
    const auto land = [](const missions::Mission& mission, missions::Point at, const char* group) { // a trick of `group` at `at`, then the landing
        missions::ObjectiveRuntime r(mission);
        auto f = riding(at);
        f.in_sequence = true;
        f.trick_groups_this_frame = std::set<std::string>{group};
        const int during = answer(r, f);
        f = riding(at);
        f.sequence_completed = true;
        const int after = answer(r, f);
        return during == 0 ? after : -2; // (never complete before the landing)
    };
    const auto grinds = one(cc::detail::trick_in_volume(kBox, {"grinds"}));
    check(land(grinds, inside, "grinds") == 1, "trick: a grind in the box, landed");
    check(land(grinds, inside, "fliptricks") == 0, "trick: another group's trick in the box");
    check(land(grinds, outside, "grinds") == 0, "trick: a grind outside the box");
    const auto either = one(cc::detail::trick_in_volume(kBox, {"grinds", "fliptricks"}));
    check(land(either, inside, "fliptricks") == 1, "trick: any of the listed groups");
    const auto any = one(cc::detail::trick_in_volume(kBox, {}));
    check(land(any, inside, "ollies") == 1, "trick: no group = any trick in the box");
    check(land(any, outside, "ollies") == 0, "trick: any trick, outside the box");
    { // a bail before the landing starts the line over
        missions::ObjectiveRuntime r(grinds);
        auto f = riding(inside);
        f.in_sequence = true;
        f.trick_groups_this_frame = std::set<std::string>{"grinds"};
        check(answer(r, f) == 0, "trick: the grind is under way");
        f = riding(inside);
        f.wiping_out = true;
        check(answer(r, f) == 0, "trick: a bail");
        f = riding(inside);
        f.sequence_completed = true;
        check(answer(r, f) == 0, "trick: the bailed line does not count when the next one ends");
    }
    check(cc::detail::trick_test({"bad\"name"}) == "ObjectiveLocomotion.IsInSequence()", "trick: a name that is not a plain word is left out");
}

void lines() {
    const std::vector<std::array<float, 3>> drawn{{0.f, 0.1f, 0.f}, {0.f, 0.1f, 40.f}, {30.f, 0.1f, 40.f}};
    const auto path = lw::path_from_polyline(drawn, 7.f);
    check(path.nodes.size() > 50 && path.nodes.size() == path.time.size(), "line: a node about every 0.7 m of 70 m");
    check(!path.time.empty() && path.time.front() == 0.f && path.nodes.front().frames == 0, "line: it starts at time 0");
    bool rising = true, on_curve = true;
    for (std::size_t i = 1; i < path.time.size(); ++i) rising = rising && path.time[i] > path.time[i - 1];
    for (const auto& n : path.nodes) on_curve = on_curve && (std::fabs(n.position[0]) < 1e-3f || std::fabs(n.position[2] - 40.f) < 1e-3f);
    check(rising, "line: time rises node by node");
    check(on_curve, "line: every node lies on the drawn curve");
    const auto speed = [](const lw::AiPathNode& n) { return 60.f * std::hypot(n.velocity[0], n.velocity[1], n.velocity[2]); };
    check(std::fabs(speed(path.nodes.front()) - 7.f) < 0.01f, "line: ridden at its speed");
    check(speed(path.nodes.back()) < 2.f, "line: it slows down at its end");
    check(path.time.back() > 70.f / 7.f && path.time.back() < 70.f / 7.f + 4.f, "line: 70 m at 7 m/s takes 10 s and the slow end a little more");
    const auto& first = path.nodes.front().board; // facing +Z: no turn
    check(std::fabs(first[1]) < 1e-3f && std::fabs(first[3] - 1.f) < 1e-3f, "line: the board faces along the line");
    check(std::fabs(path.nodes.back().position[0] - 30.f) < 1e-3f, "line: it ends on the curve's last point");

    std::map<std::string, std::vector<cc::Route>, std::less<>> routes;
    routes["cm_follow"] = {cc::Route{drawn, 7.f, true}};
    routes["cm_race"] = {cc::Route{drawn, 7.f}, cc::Route{drawn, 6.5f}};
    const auto follow = lw::custom_challenge_lines(routes, "cm_follow");
    check(follow && follow->lines.paths.size() == 1 && follow->route.size() == 1 && follow->serials.size() == 1, "lines: a follow challenge has the leader's chain");
    const auto race = lw::custom_challenge_lines(routes, "cm_race");
    check(race && race->lines.paths.size() == 2 && race->routes.size() == 2 && race->route.empty(), "lines: a race has one chain per racer and no leader");
    check(!lw::custom_challenge_lines(routes, "ftl_univ_02"), "lines: a retail challenge keeps the game's own lines");
}

void rules() {
    check(cc::challenge_id("Example Plaza", "Own The-Spot.001") == "cm_example_plaza_own_the_spot_001", "id: lower case letters, digits and underscores");
    check(cc::detail::split(" grinds, fliptricks ,,manual_group ") == std::vector<std::string>{"grinds", "fliptricks", "manual_group"}, "list: comma separated, blanks dropped");
    check(cc::detail::split("").empty(), "list: empty");
    check(cc::detail::words("grabs_tweak") == "Grabs Tweak", "words: a group's name for a label");
    const std::vector<std::array<float, 3>> corner{{0.f, 0.f, 0.f}, {0.f, 0.f, 10.f}, {10.f, 0.f, 10.f}};
    const auto smooth = cc::detail::smoothed(corner);
    check(smooth.size() > corner.size() && smooth.front() == corner.front() && smooth.back() == corner.back(), "curve: corner cutting keeps the ends");
    bool cut = true;
    for (std::size_t i = 1; i + 1 < smooth.size(); ++i) cut = cut && !(smooth[i] == corner[1]);
    check(cut, "curve: the corner itself is cut");
    const auto box = cc::upright({0.f, 2.f, 0.f}, 2.f, 2.f, 2.f);
    check(cc::inside(box, {1.f, 3.f, -1.f}) && !cc::inside(box, {3.f, 1.f, 0.f}), "box: inside / outside");
}
} // namespace

int main() {
    hall_of_meat();
    tricks();
    lines();
    rules();
    std::printf(failures ? "custom challenges: %d check(s) failed\n" : "custom challenges: every check holds\n", failures);
    return failures ? 1 : 0;
}
