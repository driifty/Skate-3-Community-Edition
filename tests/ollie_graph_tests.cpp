// Clip clock/attributes, Height op, jump finalization and the T_Ollie runner.
// `--stock FILE` uses the private export of the stock ollie clips.
#include "skate3/ollie_graph.hpp"
#include <bit>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace skate3::research;
unsigned checks = 0;
void require(bool ok, const char* why) { ++checks; if (!ok) throw std::runtime_error(why); }

void analytic() {
    require(encode_attribute_name("jump")[0] == 0x6262CD00u && encode_attribute_name("JUMP") == encode_attribute_name("jump"),
            "823C3C78 encoding of jump, case-folded");
    require(encode_attribute_name("TrickHeight")[0] == 0x913A0E0Cu && encode_attribute_name("TrickHeight")[1] == 0x4942A7A4u, "Two-word name");
    auto c = ClipClock::from_clip(13.f, 60.f, 1.f, 0x008C6804u);
    require(c.length == 0.2f && !c.looping && !c.phase_controlled, "13 frames at 60 fps -> 0.2 s, one-shot");
    auto r = add_time(c, 0.25f);
    require(r.crossed_end && std::fabs(r.overshoot - 0.05f) < 1e-6f, "One-shot clip crosses its end without wrapping");
    auto l = ClipClock::from_clip(13.f, 60.f, 1.f, 0x10000000u); add_time(l, 0.45f);
    require(l.loops_since_evaluation == 2 && std::fabs(l.time - 0.05f) < 1e-6f, "Looping clip subtracts its length per wrap");
    ClipClock s = ClipClock::from_clip(13.f, 60.f, 1.f, 0); s.previous_time = 0.05f; s.time = 0.1f;
    require(attribute_status(s, -1.f, -1.f) == 6 && attribute_status(s, 0.25f, 0.75f) == 5 && attribute_status(s, 0.75f, 0.9f) == 17 &&
            attribute_status(s, 0.f, 0.3f) == 9, "Status 6 untimed, 5 inside, 17 no overlap, 9 overlap but outside");
    std::vector<ClipAttribute> attrs{{encode_attribute_name("jump"), 0, -1.f, -1.f, {0x3F800000u}},
                                     {encode_attribute_name("ManualInto"), 0, 2.f / 3, 2.f / 3, {0x3F800000u}}};
    require(clip_attributes(s, attrs, 0x05).size() == 1 && clip_attributes(s, attrs, 0x1F).size() == 2, "Mask 0x05 keeps only active timed attributes (untimed always pass)");
    TrickHeightSettings off{}, bound{true, true, false, 0, 0, true}, replace{true, false, false, 0, 0, true};
    require(height_op({}, {{"GestureSpeed", 0.6f}}, 0.9f, off).height == 0.9f, "Height from the 'from' attribute");
    require(height_op({}, {{"GestureSpeed", 0.6f}}, 0.9f, bound).height == 0.6f, "min(height, max(gesture,0)) when bounded");
    require(height_op({}, {{"GestureSpeed", 0.6f}}, 0.3f, replace).height == 0.6f, "Gesture replaces height");
    require(height_op({}, {{"GestureSpeed", 0.6f}, {"TrickHeight", 0.4f}}, 0.9f, bound).height == 0.4f, "TrickHeight intent wins over 'from'");
    HeightNode fixed; fixed.set_to_value = 0.5f; fixed.grind = true;
    const auto g = height_op(fixed, {{"GestureSpeed", 0.6f}}, 0.9f, bound);
    require(g.height == 0.5f && g.jump_height_override == 0.6f, "setToValue; grind override = gesture");
    require(height_op({}, {{"GestureSpeed", 1.f}}, 1.f, off).jump_height_override == 0.2f, "Default override = gesture * 0.2");
    AnimationAttribute jump; jump.name = encode_attribute_name("JUMP");
    AnimationAttribute th; th.name = encode_attribute_name("TrickHeight"); th.payload[0] = std::bit_cast<std::uint32_t>(0.7f);
    auto j = finalize_jump({jump, th}, 0.2f, true, off);
    require(j.jump && j.jump_strength == 0.7f, "jump flag; strength = TrickHeight");
    j = finalize_jump({jump, th}, 0.9f, true, off);
    require(j.jump_strength == 0.9f, "Larger JumpHeightOverride wins");
    require(!finalize_jump({th}, 0.9f, true, off).jump, "No jump attribute, no flag");
}

void stock(const std::string& path) {
    const auto lib = ClipLibrary::read(path);
    require(lib.blends.count("B_OLLIE_G") && lib.blends.count("B_OLLIE_A"), "Stock ollie trees exported");
    OllieRunner run(lib, {});
    run.start({{"Ollie", 1.f}, {"GestureSpeed", 1.f}}, 1.f);
    int first_jump = -1; float strength = 0;
    for (int t = 1; t <= 60 && first_jump < 0; ++t) {
        const auto j = run.tick(1.f / 60.f);
        if (j.jump) { first_jump = t; strength = j.jump_strength; }
    }
    std::cout << "OLLIE_GRAPH first JUMP at tick " << first_jump << " (" << first_jump / 60.0 << " s after Takeoff) strength "
              << strength << " state " << run.state() << " [stock clips; host sequencing PROVISIONAL]\n";
    require(first_jump > 0 && strength == 1.f, "Stock B_OLLIE_A carries JUMP; full-strength takeoff");
}
} // namespace

int main(int argc, char** argv) {
    try {
        analytic();
        if (argc == 3 && std::string(argv[1]) == "--stock") stock(argv[2]);
        else if (argc != 1) { std::cerr << "Usage: skate3_ollie_graph_tests [--stock FILE]\n"; return 2; }
        std::cout << "PASS " << checks << " ollie graph checks [candidate; not Xbox captures]\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL " << e.what() << '\n'; return 1; }
}
