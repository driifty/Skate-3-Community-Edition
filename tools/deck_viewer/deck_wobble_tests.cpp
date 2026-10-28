// deck_wobble_rust_tests: the read-only Rust skeleton_output tests for the deck
// wobble (skate-core physics/skeleton_output/tests.rs), ported to
// tools/deck_viewer/deck_wobble.hpp. With DB.BIG, also loads the stock
// physics_deck_wobble settings and checks the landing curves start at time 0.
// Usage: skate3_deck_wobble_tests [DB.BIG]
#include "deck_wobble.hpp"
#include <cstdio>
#include <filesystem>
#include <numbers>

namespace {
namespace ref = skate3::viewer::reference;
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL %s\n", what);
        ++failures;
    }
}
bool near(float a, float b, float tolerance) { return std::abs(a - b) < tolerance; }

ref::PointGraph<8> curve(float value) {
    ref::PointGraph<8> g;
    for (std::size_t i = 0; i < 8; ++i) g.x[i] = static_cast<float>(i), g.y[i] = value;
    return g;
}

// wobble_emits_final_sample_before_expiry_and_selects_real_phase_curves
void final_sample_and_phase_curves() {
    const ref::DeckWobbleSettings settings{curve(2.f), curve(3.f), curve(4.f), curve(5.f), 0.f};
    ref::DeckWobble state;
    check(!state.update(settings).sampled, "idle wobble does not sample");
    state.trigger(true, true);
    const auto final_sample = state.update(settings);
    check(final_sample.sampled, "expiring update still samples");
    check(!final_sample.remains_active, "expiring update reports inactive");
    check(final_sample.tilt == -3.f, "landing tilt reversed");
    check(final_sample.squish == 5.f, "landing squish");
    check(state.time == 0.f, "expiry clears the clock");
    check(!state.update(settings).sampled, "expired wobble does not sample");
    state.trigger(false, false);
    check(state.update(settings).tilt == 2.f, "takeoff tilt");
}

// wobble_rotates_about_deck_forward_then_compresses_along_new_up
void rotates_about_forward_then_squishes() {
    ref::Frame board{{{1.f, 0.f, 0.f, 0.f}, {0.f, 1.f, 0.f, 0.f}, {0.f, 0.f, 1.f, 0.f}, {4.f, 5.f, 6.f, 0.f}}};
    ref::apply_deck_wobble({true, std::numbers::pi_v<float> / 2.f, .25f, true}, board);
    check(near(board[0][0], 0.f, 2e-6f), "X.x");
    check(near(board[0][1], 1.f, 2e-6f), "X.y");
    check(near(board[1][0], -1.f, 2e-6f), "Y.x");
    check(board[2][0] == 0.f && board[2][1] == 0.f && board[2][2] == 1.f, "Z kept");
    check(near(board[3][0], 3.75f, 2e-6f), "squish along rolled Y (x)");
    check(near(board[3][1], 5.f, 2e-6f), "squish along rolled Y (y)");
    check(board[3][2] == 6.f, "translation z kept");
}
} // namespace

int main(int argc, char** argv) {
    final_sample_and_phase_curves();
    rotates_about_forward_then_squishes();
    if (argc > 1 && std::filesystem::exists(argv[1])) {
        const auto collections = skate3::anim::StockCollections::load(argv[1]);
        const auto s = ref::DeckWobbleSettings::load(collections);
        check(s.maximum_time > 0.f, "stock MaxTime positive");
        ref::DeckWobble state;
        state.trigger(true, false);
        const auto first = state.update(s);
        check(first.sampled && first.tilt == s.landing_tilt.evaluate(0.f) && first.squish == s.landing_squish.evaluate(0.f),
              "stock landing sample at time 0");
        std::printf("stock deck wobble: MaxTime %g, landing tilt(0) %g squish(0) %g\n", static_cast<double>(s.maximum_time),
                    static_cast<double>(first.tilt), static_cast<double>(first.squish));
    } else if (argc > 1) std::printf("SKIP stock settings: %s not found\n", argv[1]);
    if (failures) return 1;
    std::printf("deck wobble: all checks passed\n");
    return 0;
}
