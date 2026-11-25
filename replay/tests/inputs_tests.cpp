// ==== demo files ==== inputs.hpp: a demo's inputs as text (View Inputs): the presses with their times, the clip marked, and the
// summary's shortest hold and gap between presses.
#include "skate3/replay/inputs.hpp"

#include <cstdio>

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); ++failures; }
}
} // namespace

int main() {
    using namespace skate3::replay::demo;
    File f;
    f.header.map = "University.skate";
    f.header.physics = "easy";
    f.header.build = "test";
    f.header.clip = std::make_pair(std::uint64_t{60}, std::uint64_t{180});
    f.rows.resize(240);
    for (std::uint64_t t = 90; t < 94; ++t) f.rows[t].buttons = 0x1000; // A held 4 ticks from 1.5 s
    for (std::uint64_t t = 100; t < 103; ++t) f.rows[t].buttons = 0x1000; // A again 6 ticks later: a gap of 10 ticks from press to press
    f.rows[120].right_trigger = 200;
    f.rows[120].left_x = 32767;
    const auto text = inputs_text(f, "test.s3demo");
    check(text.find("0:01.500        90  +A") != std::string::npos, "A pressed at 1.5 s, tick 90");
    check(text.find("0:01.566        94  -A") != std::string::npos, "A released at tick 94");
    check(text.find("A: 2 presses, shortest hold 3 ticks (50 ms), shortest gap between presses 10 ticks (166 ms)") != std::string::npos, "the summary of A");
    check(text.find("+RT") != std::string::npos && text.find(" 1.00 ") != std::string::npos, "the trigger and the stick at its tick");
    check(text.find("--- the clip starts ---") < text.find("+A") && text.find("--- the clip ends ---") > text.find("-RT"), "the clip marked around its presses");
    if (failures) std::printf("%s\n", text.c_str());
    else std::printf("inputs_tests: all passed\n");
    return failures == 0 ? 0 : 1;
}
