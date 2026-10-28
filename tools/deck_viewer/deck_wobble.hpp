#pragma once
// Deck wobble for the deck viewer, ported from the Rust reference (read only),
// same arithmetic policy as riding_reference.hpp:
//   DeckWobble   skate-core physics/skeleton_output/wobble.rs
//                (SkateboardWobble constructor 82BF2E48, trigger 82BF2F18,
//                update 82BF2FB8, apply PostWipeoutCheck 82BD857C..86D4)
//   settings     skate-game physics/skeleton_output.rs (physics_deck_wobble)
// Ground entry from an air category (GroundState::enter, entry.rs) triggers the
// landing curves with the stance bit ((2468 >> 20) ^ (2476 >> 2)) & 1. Every
// post-physics tick samples the curves; the sample rolls the observed board
// record about its forward (Z) axis and moves it along the rolled up axis. It
// is presentation only: never a force or a SetPartTransform on the deck, and
// board.rs reads the same tilt (TruckTiltWobbleScalar) and squish.
#include "skeleton_root.hpp"

namespace skate3::viewer::reference {

struct DeckWobbleSettings {
    PointGraph<8> takeoff_tilt, landing_tilt, takeoff_squish, landing_squish;
    float maximum_time{};
    static DeckWobbleSettings load(const anim::StockCollections& d) {
        return {graph20(d, "physics_deck_wobble", "TiltVsTimeTakeOff"), graph20(d, "physics_deck_wobble", "TiltVsTimeLanding"),
                graph20(d, "physics_deck_wobble", "SquishVsTimeTakeOff"), graph20(d, "physics_deck_wobble", "SquishVsTimeLanding"),
                d.real("physics_deck_wobble", "default", "MaxTime")};
    }
};

struct DeckWobbleOutput {
    bool sampled{};        // out0: this update evaluated the effect (including the expiring sample)
    float tilt{}, squish{};
    bool remains_active{}; // return value: active after the update
};

struct DeckWobble {
    bool active{}, landing{};
    float time{}, amplitude{}, direction{1.f};
    bool selected_landing_curves{true}; // the constructor copies the landing curves (type17 = false)

    void trigger(bool landing_curves, bool reverse) {
        selected_landing_curves = landing_curves;
        landing = landing_curves;
        active = true;
        time = 0.f;
        amplitude = 1.f;
        direction = reverse ? -1.f : 1.f;
    }
    DeckWobbleOutput update(const DeckWobbleSettings& s) {
        if (!active) return {};
        const auto& tilt_curve = selected_landing_curves ? s.landing_tilt : s.takeoff_tilt;
        const auto& squish_curve = selected_landing_curves ? s.landing_squish : s.takeoff_squish;
        const float squish = squish_curve.evaluate(time) * amplitude;
        const float tilt = (tilt_curve.evaluate(time) * direction) * amplitude;
        time += bits(0x3C888889u);
        if (time > s.maximum_time) {
            active = false;
            time = 0.f;
        }
        return {true, tilt, squish, active};
    }
};

// wobble.rs apply: board x R_z(tilt) (822FB890 keeps the native packed W lanes),
// then the translation moves along the rolled Y axis by the squish.
inline void apply_deck_wobble(const DeckWobbleOutput& output, Frame& board) {
    if (!output.sampled) return;
    const auto [sine, cosine] = sin_cos(output.tilt);
    const Frame rotation{{{cosine, sine, 0.f, cosine}, {-sine, cosine, 0.f, -sine}, {0.f, 0.f, 1.f, 0.f}, {0.f, 0.f, 0.f, 0.f}}};
    board = compose_affine(board, rotation);
    for (std::size_t lane = 0; lane < 4; ++lane) board[3][lane] = std::fma(board[1][lane], output.squish, board[3][lane]);
}

} // namespace skate3::viewer::reference
