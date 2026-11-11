#pragma once
// PhysicalPlayerStateChanger::CalcSuggestedState (TU3 82D8ADE8) and the
// predicates it calls, ported for the deck viewer from the Rust reference
// (read only). Run by the deck viewer's state selection (main.cpp
// game_owner_tick; --host-air-owner restores the old HOST owner).
//   StateSelector::calculate   skate-core player/selector/mod.rs (82D8ADE8)
//   ground family 100..105     skate-core player/selector/ground.rs
//   200/201/202 and grinds     skate-core player/selector/air.rs
//   off-board and plants       skate-core player/selector/offboard.rs
//   predicates                 skate-core player/selector/conditions.rs
//                              (82D8BBB8, 82D8BD50, 82BDC6C8)
//   PhysicalStateId            skate-core player/state.rs
//   settings                   skate-game physics/player_state.rs PlayerState::load
//   reset_systems              skate-game physics/player_state.rs reset_for_teleport
//                              (ResetSystems 82DB92D0, state-changer fields only)
// Operation order, strict/non-strict float compares, wrapping i32 counters and
// the from_bits constants follow the reference exactly; the replay test
// (state_selector_tests.cpp, CTest state_selector_vs_rust) checks every result,
// counter and flag against the Rust StateSelector.
//
// How the game drives it (skate-game physics/frame.rs, player_state/*.rs):
// once per tick after ProcessInput 82DB4048 and PostInput 82DB5588, before the
// selected state's PreState 82DB6050 / update; `current` is the active state.
// When the result differs, Player+1304 (PostInput's state-frame counter, read
// next tick as Processed2572) is set to 100 and SetPhysicsState 82DB8540 runs:
// Player1312/1344 and Processed2664/2564 are zeroed, Processed2504/2508/2512/
// 2516/2520 are published, then the old state's Exit, then the new Enter.
// state_timer_2664 is Player1344, advanced by the timestep after each state update.
#include "skate3/anim/stock_collections.hpp"
#include <array>
#include <bit>
#include <cstdint>
#include <optional>

namespace skate3::viewer::reference {

// ---- player/state.rs ----
enum class PhysicalStateId : std::uint32_t {
    PhysicsGround = 100, SlideGround = 101, RevertGround = 102, GroundAnimation = 103, Skitching = 104, FollowPath = 105,
    PhysicsAir = 200, KnownAir = 201, PhysicsAirSecondary = 202,
    WipeoutGround = 300,
    GrindBoardslide = 400, GrindFiftyFifty = 401, GrindTipslide = 402, GrindFiveO = 403, GrindBackslash = 404, GrindDarkslide = 405,
    BipedGround = 500, BipedAir = 501, OffBoardPushing = 502, LandingOnDeck = 503,
    HandPlant = 600, FootPlant = 601, Boneless = 602,
    Sleeping = 700, Nonspecific = 701, Teleporting = 702,
};
inline constexpr std::array<PhysicalStateId, 26> kPhysicalStates{
    PhysicalStateId::PhysicsGround, PhysicalStateId::SlideGround, PhysicalStateId::RevertGround,
    PhysicalStateId::GroundAnimation, PhysicalStateId::Skitching, PhysicalStateId::FollowPath,
    PhysicalStateId::PhysicsAir, PhysicalStateId::KnownAir, PhysicalStateId::PhysicsAirSecondary,
    PhysicalStateId::WipeoutGround,
    PhysicalStateId::GrindBoardslide, PhysicalStateId::GrindFiftyFifty, PhysicalStateId::GrindTipslide,
    PhysicalStateId::GrindFiveO, PhysicalStateId::GrindBackslash, PhysicalStateId::GrindDarkslide,
    PhysicalStateId::BipedGround, PhysicalStateId::BipedAir, PhysicalStateId::OffBoardPushing, PhysicalStateId::LandingOnDeck,
    PhysicalStateId::HandPlant, PhysicalStateId::FootPlant, PhysicalStateId::Boneless,
    PhysicalStateId::Sleeping, PhysicalStateId::Nonspecific, PhysicalStateId::Teleporting};
inline constexpr std::uint32_t state_value(PhysicalStateId s) { return static_cast<std::uint32_t>(s); }
// TryFrom<u32>: unknown ids are rejected, never mapped to a fallback.
inline constexpr std::optional<PhysicalStateId> physical_state(std::uint32_t value) {
    for (const auto s : kPhysicalStates)
        if (state_value(s) == value) return s;
    return std::nullopt;
}
// GetStateCategory (ProcessedPhysIn 2512 / PhysOut State12).
inline constexpr std::uint32_t state_category(PhysicalStateId s) { return state_value(s) / 100u * 100u; }
inline constexpr bool is_grind_state(PhysicalStateId s) { return state_value(s) >= 400u && state_value(s) <= 405u; }

// ---- player/selector/conditions.rs ----
struct BoardBodyState {
    float field_856{};  // SkateboardBody + 856 (reference: wheel line minimum distance)
    float field_7692{}; // SkateboardBody + 7692 (reference: time without wheel contact)
};
struct TwoStageThresholds {
    float field_856_primary{}, field_856_secondary{}, field_7692{};
};
// 82D8BBB8. All comparisons are strict (fcmpu/bgt).
inline bool condition_is_off_ground_skitching(const BoardBodyState& body, const TwoStageThresholds& t) {
    return body.field_856 > t.field_856_primary || (body.field_856 > t.field_856_secondary && body.field_7692 > t.field_7692);
}
// 82D8BD50 (thresholds from the physics-mode collection, Globals260 392/396/400).
inline bool condition_is_off_ground(const BoardBodyState& body, const TwoStageThresholds& t) {
    return body.field_856 > t.field_856_primary || (body.field_856 > t.field_856_secondary && body.field_7692 > t.field_7692);
}
struct SkeletonAnimationState {
    std::uint32_t mode_16420{};    // Skeleton + 16420 (reference: ForcePhysics mode 0/1/2)
    float back_chain_lane_12656{}; // lane one of the vector at Skeleton + 12624 + 32
    float threshold_800{};         // *(Skeleton + 24) + 800
};
// 82BDC6C8. The native absolute value clears the scalar sign bit.
inline bool is_skateboard_animated(const SkeletonAnimationState& in) {
    if (in.mode_16420 == 2u) return true;
    const float magnitude = std::bit_cast<float>(std::bit_cast<std::uint32_t>(in.back_chain_lane_12656) & 0x7FFFFFFFu);
    if (magnitude <= in.threshold_800) return false;
    return in.mode_16420 != 1u;
}

// ---- player/selector/input.rs ----
struct ProcessedStateInput {
    std::uint32_t grind_type_1248{};
    bool grind_candidate_1488{};
    std::int32_t field_1776{};
    std::uint32_t flags_2468{}, flags_2472{}, flags_2476{}, flags_2480{}, flags_2484{}, flags_2488{};
    std::uint32_t category_2512{};
    std::int32_t wheel_contact_count_2556{};
    std::uint32_t field_2572{};
    float state_timer_2664{};
    float field_2732{};
    float field_2744{};
    float trajectory_collision_time_2772{};
    std::uint32_t grind_investigation_flags_1516{};

    bool has_2468(std::uint32_t mask) const { return (flags_2468 & mask) != 0u; }
    bool has_2472(std::uint32_t mask) const { return (flags_2472 & mask) != 0u; }
    bool has_2476(std::uint32_t mask) const { return (flags_2476 & mask) != 0u; }
    bool has_2480(std::uint32_t mask) const { return (flags_2480 & mask) != 0u; }
    bool has_2484(std::uint32_t mask) const { return (flags_2484 & mask) != 0u; }
    bool has_2488(std::uint32_t mask) const { return (flags_2488 & mask) != 0u; }
    PhysicalStateId air_variant_from_2468() const {
        return has_2468(0x400u) ? PhysicalStateId::KnownAir : PhysicalStateId::PhysicsAir;
    }
};
struct StateSelectionInput {
    ProcessedStateInput processed{};
    std::uint8_t skateboard_contact_count_869{}; // byte at SkateboardBody + 869
    BoardBodyState board_body{};
    SkeletonAnimationState skeleton{};
    TwoStageThresholds skitching_off_ground{}; // three collection values consumed by 82D8BBB8
    TwoStageThresholds normal_off_ground{};    // three physics-mode values consumed by 82D8BD50
};

// ---- skate-game physics/player_state.rs PlayerState::load (reference class/field names) ----
struct StateSelectorSettings {
    TwoStageThresholds normal_off_ground{};    // physics_airstates (82D8BD50)
    TwoStageThresholds skitching_off_ground{}; // physics_state_skitching (82D8BBB8)
    float animated_board_threshold{};          // physics_animation MaxDeckZAxisYForAnimatedDeck (Skeleton+24 layout 800)
    static TwoStageThresholds thresholds(const anim::StockCollections& d, const char* c) {
        return {d.real(c, "default", "NaturalAirMaxDist"), d.real(c, "default", "NaturalAirMinDist"),
                d.real(c, "default", "NaturalAirTime")};
    }
    static StateSelectorSettings load(const anim::StockCollections& d) {
        return {thresholds(d, "physics_airstates"), thresholds(d, "physics_state_skitching"),
                d.real("physics_animation", "default", "MaxDeckZAxisYForAnimatedDeck")};
    }
};

namespace state_selector_detail {
inline std::int32_t wrapping_add(std::int32_t value, std::uint32_t delta) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(value) + delta);
}
inline std::int32_t wrapping_sub(std::int32_t value, std::uint32_t delta) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(value) - delta);
}
inline float from_bits(std::uint32_t w) { return std::bit_cast<float>(w); }
} // namespace state_selector_detail

// ---- player/selector/{mod,ground,air,offboard}.rs ----
struct StateSelector {
    std::optional<PhysicalStateId> current_state;
    std::int32_t nonspecific_collision_free_frames{};
    std::int32_t nonspecific_collision_frames{};
    std::int32_t something_colliding_frames{};
    std::int32_t two_wheel_counter{};
    std::int32_t three_wheel_counter{};
    std::int32_t post_grind_jump_counter{};
    std::int32_t air_frames{};
    std::int32_t teleport_countdown{};
    std::int32_t skitch_exit_countdown{};
    bool revert_exited_normally{};
    bool request_teleport{}; // published as PhysOut State69 by ProcessOutput 82DB7104..7128
    // ==== v10 bounce pop ==== HOST option (not a state-changer field): KnownAir selection as the 1.0 base default.xex
    // (82D5FF10) has it, without TU3's two late-dismount wipeout gates (82D8B5B0..B5DC, 82D8B69C..B6BC). Off = TU3.
    // research/V10_BOUNCE_POP.md.
    bool v10_known_air{};

    bool operator==(const StateSelector&) const = default;

    // ResetSystems 82DB92D0: clears 20..44, sets 48 = 10 and 52 = 0. The current
    // pointer (16) and flags 56/57 survive until calculate writes them.
    void reset_systems() {
        nonspecific_collision_free_frames = nonspecific_collision_frames = something_colliding_frames = 0;
        two_wheel_counter = three_wheel_counter = post_grind_jump_counter = air_frames = 0;
        teleport_countdown = 10;
        skitch_exit_countdown = 0;
    }

    // The complete decision tree and every state-changer-local counter/flag
    // write performed by 82D8ADE8.
    PhysicalStateId calculate(PhysicalStateId current, const StateSelectionInput& input) {
        using namespace state_selector_detail;
        using S = PhysicalStateId;
        const ProcessedStateInput& p = input.processed;
        if (teleport_countdown > 0) teleport_countdown = wrapping_sub(teleport_countdown, 1u);
        current_state = current;
        revert_exited_normally = false;
        request_teleport = false;

        const bool colliding = p.wheel_contact_count_2556 > 0 || p.has_2468(0x10000u) || p.has_2468(0x20000u);
        nonspecific_collision_free_frames =
            current == S::Nonspecific && !colliding ? wrapping_add(nonspecific_collision_free_frames, 1u) : 0;
        nonspecific_collision_frames = current == S::Nonspecific && colliding ? wrapping_add(nonspecific_collision_frames, 1u) : 0;
        two_wheel_counter = input.skateboard_contact_count_869 > 1 ? wrapping_add(two_wheel_counter, 1u) : 0;
        three_wheel_counter = input.skateboard_contact_count_869 > 2 ? wrapping_add(three_wheel_counter, 1u) : 0;
        something_colliding_frames = colliding ? wrapping_add(something_colliding_frames, 1u) : 0;
        const bool special_grind = p.category_2512 == 400u && p.has_2468(0x400000u);
        post_grind_jump_counter = special_grind ? 0 : wrapping_add(post_grind_jump_counter, 1u);
        air_frames = p.category_2512 == 200u ? (p.has_2468(8u) ? air_frames : wrapping_add(air_frames, 1u)) : 0;
        skitch_exit_countdown = current == S::Skitching ? 10 : (skitch_exit_countdown > 0 ? wrapping_sub(skitch_exit_countdown, 1u) : 0);

        if (p.has_2468(2u) || p.has_2472(0x40000u)) return S::Teleporting;
        if (air_frames > 300) {
            request_teleport = true;
            return current;
        }
        if (p.field_1776 < 0 && (static_cast<std::uint32_t>(p.field_1776) & 0x2000000u) == 0u && teleport_countdown == 0)
            return S::FollowPath;

        FrameFacts facts;
        facts.colliding = colliding;
        facts.wipeout = p.has_2468(0x40000u);
        facts.force_known_air = p.has_2472(0x40u);
        facts.skateboard_animated = is_skateboard_animated(input.skeleton);
        facts.off_ground = condition_is_off_ground(input.board_body, input.normal_off_ground);
        facts.off_ground_skitching = condition_is_off_ground_skitching(input.board_body, input.skitching_off_ground);
        facts.grind = check_for_grind(p);

        switch (current) {
        case S::PhysicsGround:
        case S::SlideGround:
        case S::RevertGround:
        case S::GroundAnimation:
        case S::Skitching:
        case S::FollowPath: return select_ground_family(current, input, facts);
        case S::PhysicsAir: return select_physics_air(current, input, facts);
        case S::KnownAir: return select_known_air(current, input, facts);
        case S::PhysicsAirSecondary:
            if (facts.wipeout) return S::WipeoutGround;
            if (!p.has_2484(0x100000u)) return S::PhysicsAir;
            return current;
        case S::WipeoutGround:
        case S::Sleeping:
        case S::Teleporting: return current;
        case S::GrindBoardslide:
        case S::GrindFiftyFifty:
        case S::GrindTipslide:
        case S::GrindFiveO:
        case S::GrindBackslash:
        case S::GrindDarkslide: return select_grind(input, facts);
        case S::BipedGround:
        case S::BipedAir:
        case S::OffBoardPushing:
        case S::LandingOnDeck:
        case S::HandPlant:
        case S::FootPlant:
        case S::Boneless: return select_biped_or_plant(current, input, facts);
        case S::Nonspecific: return select_nonspecific(current, input, facts);
        }
        return current; // every PhysicalStateId is handled above
    }

private:
    struct FrameFacts {
        bool colliding{}, wipeout{}, force_known_air{}, skateboard_animated{}, off_ground{}, off_ground_skitching{};
        std::optional<PhysicalStateId> grind;
    };

    static std::optional<PhysicalStateId> check_for_grind(const ProcessedStateInput& p) {
        if (!p.grind_candidate_1488 || p.has_2480(0x20000u) || p.has_2480(0x4000000u)) return std::nullopt;
        switch (p.grind_type_1248) {
        case 0u: return PhysicalStateId::GrindFiftyFifty;
        case 1u: return PhysicalStateId::GrindBoardslide;
        case 2u: return PhysicalStateId::GrindTipslide;
        case 3u: return PhysicalStateId::GrindFiveO;
        case 4u: return PhysicalStateId::GrindBackslash;
        case 5u: return PhysicalStateId::GrindDarkslide;
        default: return std::nullopt;
        }
    }

    PhysicalStateId select_nonspecific(PhysicalStateId current, const StateSelectionInput& input, const FrameFacts& facts) const {
        using S = PhysicalStateId;
        const ProcessedStateInput& p = input.processed;
        if (p.has_2484(0x100000u)) return S::PhysicsAirSecondary;
        if (facts.wipeout) return S::WipeoutGround;
        if (p.has_2468(0x100u)) return p.air_variant_from_2468();
        if (p.has_2468(0x400000u)) return current;
        if (p.has_2472(8u)) return p.has_2484(0x200000u) ? S::WipeoutGround : S::PhysicsAir;
        if (p.has_2472(4u)) return current;
        if (facts.grind) return *facts.grind;
        if ((p.grind_investigation_flags_1516 & 0x8000000u) != 0u) {
            if (three_wheel_counter > 10) return S::PhysicsGround;
        } else if (two_wheel_counter > 2) {
            return facts.skateboard_animated ? S::GroundAnimation : S::PhysicsGround;
        }
        if (nonspecific_collision_free_frames > 2) return S::PhysicsAir;
        const std::int32_t collision_exit_frames = p.has_2484(0x200000u) ? 30 : 60;
        return nonspecific_collision_frames > collision_exit_frames ? S::PhysicsGround : current;
    }

    PhysicalStateId select_ground_family(PhysicalStateId current, const StateSelectionInput& input, const FrameFacts& facts) {
        using S = PhysicalStateId;
        const ProcessedStateInput& p = input.processed;
        switch (current) {
        case S::PhysicsGround: {
            // TU3 calls sk83_na_f_01a4 at 82D8B23C here; its target 82B61BB8 is a lone blr.
            if (p.has_2480(0x1000u) && (!p.has_2480(0x400u) || !p.has_2480(0x200u))) return S::LandingOnDeck;
            const bool handplant_contact = p.has_2480(0x40000000u) && input.skateboard_contact_count_869 <= 2;
            if (p.has_2476(1u) && (handplant_contact || input.skateboard_contact_count_869 == 0)) return S::HandPlant;
            if (p.has_2476(0x8000u)) return S::BipedGround;
            if (p.has_2476(0x80u)) return S::BipedAir;
            if (facts.wipeout) return S::WipeoutGround;
            if (p.field_2572 == 1u) return p.air_variant_from_2468();
            if (p.field_2744 != 0.f) return S::RevertGround;
            if (facts.grind) return *facts.grind;
            if (!facts.colliding && facts.off_ground && teleport_countdown == 0) return S::PhysicsAir;
            if (facts.skateboard_animated && teleport_countdown == 0) return S::GroundAnimation;
            if (p.has_2476(0x200000u) && p.has_2480(0x400000u) && skitch_exit_countdown == 0) return S::Skitching;
            return p.field_2732 != 0.f ? S::SlideGround : current;
        }
        case S::SlideGround:
            if (facts.wipeout) return S::WipeoutGround;
            if (p.field_2744 != 0.f) return S::RevertGround;
            if (facts.grind) return *facts.grind;
            if (!facts.colliding && facts.off_ground) return S::PhysicsAir;
            return p.field_2732 == 0.f ? S::PhysicsGround : current;
        case S::RevertGround:
            if (!facts.colliding && facts.off_ground) return S::PhysicsAir;
            if (p.has_2468(0x10000u) || p.has_2472(0x20000u)) return S::PhysicsGround;
            if (!p.has_2472(0x200000u)) {
                revert_exited_normally = true;
                return S::PhysicsGround;
            }
            return facts.wipeout ? S::WipeoutGround : current;
        case S::GroundAnimation:
            if (facts.wipeout) return S::WipeoutGround;
            if (p.has_2480(0x4000u)) return S::Boneless;
            if (p.has_2476(0x8000u)) return S::BipedGround;
            if (p.has_2476(0x80u)) return S::BipedAir;
            if (p.field_2572 == 1u) return p.air_variant_from_2468();
            if (!facts.colliding && facts.off_ground) return S::PhysicsAir;
            return facts.skateboard_animated ? current : S::PhysicsGround;
        case S::Skitching:
            if (!p.has_2476(0x200000u)) return S::PhysicsGround;
            if (facts.wipeout) return S::WipeoutGround;
            return facts.off_ground_skitching && teleport_countdown == 0 ? S::PhysicsGround : current;
        case S::FollowPath:
            return (static_cast<std::uint32_t>(p.field_1776) & 0x2000000u) != 0u ? S::PhysicsGround : current;
        default: return current; // the dispatch passes states 100..105 only
        }
    }

    PhysicalStateId select_physics_air(PhysicalStateId current, const StateSelectionInput& input, const FrameFacts& facts) const {
        using S = PhysicalStateId;
        using state_selector_detail::from_bits;
        const ProcessedStateInput& p = input.processed;
        if (facts.wipeout) return S::WipeoutGround;
        if (p.has_2476(0x8000u)) return S::BipedGround;
        // 82D8B490 lbz 2484 reads the high byte of the big-endian flag word.
        if (p.has_2476(0x80u) && !p.has_2484(0x01000000u)) return S::BipedAir;
        if (facts.force_known_air) {
            if (facts.colliding || p.has_2468(0x8000u)) return S::WipeoutGround;
            return p.has_2468(0x400u) ? S::KnownAir : current;
        }
        if (p.state_timer_2664 > from_bits(0x3DA3D70Au)) { // STATE_SETTLE_SECONDS
            if (facts.colliding) {
                if (p.has_2472(4u)) return S::PhysicsAir;
                return facts.skateboard_animated ? S::GroundAnimation : S::PhysicsGround;
            }
            if (post_grind_jump_counter > 10 && facts.grind) return *facts.grind;
        }
        return p.has_2468(0x400u) ? S::KnownAir : current;
    }

    PhysicalStateId select_known_air(PhysicalStateId current, const StateSelectionInput& input, const FrameFacts& facts) const {
        using S = PhysicalStateId;
        using state_selector_detail::from_bits;
        const ProcessedStateInput& p = input.processed;
        if (p.has_2480(0x2000000u)) return S::FootPlant;
        // TU3 only (82D8B5B0..B5DC; absent from the 1.0 base 82D5FF10, research/V10_BOUNCE_POP.md): an off-board request
        // (OB_Air / OB_Traj) with the predicted trajectory collision under 0.05 s away wipes out instead of leaving the board.
        if (!v10_known_air && p.trajectory_collision_time_2772 < from_bits(0x3D4CCCCDu) /* TRAJECTORY_WIPEOUT_SECONDS */ &&
            (p.has_2476(0x80u) || p.has_2476(0x8000u)))
            return S::WipeoutGround;
        // 82D8B5F0 uses the same byte load for the off-board dismount gate.
        if (p.has_2476(0x80u) && !p.has_2484(0x01000000u)) return S::BipedAir;
        if (p.has_2476(0x8000u)) return S::BipedGround;
        if (facts.wipeout) return S::WipeoutGround;
        if (facts.force_known_air) return facts.colliding || p.has_2468(0x8000u) ? S::WipeoutGround : current;
        if (p.state_timer_2664 > from_bits(0x3DA3D70Au) /* STATE_SETTLE_SECONDS */ && post_grind_jump_counter > 10 && facts.grind)
            return *facts.grind;
        if (!facts.colliding || p.state_timer_2664 < from_bits(0x3D23D70Au) /* KNOWN_AIR_COLLISION_GRACE_SECONDS */) {
            if (p.trajectory_collision_time_2772 < from_bits(0xBE4CCCCDu) /* TRAJECTORY_EXPIRED_SECONDS */)
                return p.has_2476(0x4000000u) ? S::KnownAir : S::PhysicsAir;
            if (p.has_2468(0x8000u)) return p.has_2476(0x4000000u) ? S::WipeoutGround : S::PhysicsAir;
            return current;
        }
        if (p.has_2472(4u)) return S::PhysicsAir;
        // TU3 only (82D8B69C..B6BC; 1.0 lands into 100 / 103 here): landing while OB_Unmounting, OB_Dismount or the
        // preceding tick's OB_Dismount (0x10000, ProcessInput 82DB4128..4138, a TU3 addition) is set wipes out.
        if (!v10_known_air && (p.has_2480(0x40000u) || p.has_2480(0x20000u) || p.has_2480(0x10000u))) return S::WipeoutGround;
        return !p.has_2472(0x8000u) && !p.has_2472(0x4000u) ? S::PhysicsGround : S::GroundAnimation;
    }

    static PhysicalStateId select_grind(const StateSelectionInput& input, const FrameFacts& facts) {
        using S = PhysicalStateId;
        const ProcessedStateInput& p = input.processed;
        if (facts.wipeout) return S::WipeoutGround;
        if (p.has_2484(0x100000u)) return S::PhysicsAirSecondary;
        if (p.has_2476(0x80u)) return S::BipedAir;
        if (p.has_2476(0x8000u)) return S::BipedGround;
        if (p.has_2468(0x100u)) return p.air_variant_from_2468();
        return facts.grind ? *facts.grind : S::Nonspecific;
    }

    static PhysicalStateId select_biped_or_plant(PhysicalStateId current, const StateSelectionInput& input, const FrameFacts& facts) {
        using S = PhysicalStateId;
        using state_selector_detail::from_bits;
        const ProcessedStateInput& p = input.processed;
        switch (current) {
        case S::BipedGround:
            if (facts.wipeout) return S::WipeoutGround;
            if (p.has_2484(0x10000u)) return S::BipedAir;
            if (p.has_2476(0x200000u)) return S::OffBoardPushing;
            if (p.has_2476(0x8000u) || p.has_2480(0x40000u)) return current;
            if (!p.has_2484(1u) && !p.has_2488(0x10000000u) && !p.has_2488(0x80000000u)) return S::PhysicsAir;
            return S::PhysicsGround;
        case S::BipedAir:
            if (facts.wipeout) return S::WipeoutGround;
            if (!p.has_2480(0x10u)) {
                // 82D8B8D4 loads a big-endian halfword at 2484, then B8D8 tests its
                // low bit: bit 16 of the stored word (OffBoard328, not
                // BipedBoardOnGround bit 0).
                if (p.has_2484(0x10000u)) return p.has_2476(0x8000u) || p.has_2476(0x80u) ? current : S::PhysicsAir;
                return S::BipedGround;
            }
            return S::LandingOnDeck;
        case S::OffBoardPushing:
            if (facts.wipeout) return S::WipeoutGround;
            return !p.has_2476(0x200000u) ? S::BipedGround : current;
        case S::LandingOnDeck:
            if (facts.wipeout) return S::WipeoutGround;
            if (p.has_2476(0x10000u)) return S::PhysicsGround;
            if (p.has_2476(0x80u)) return S::BipedAir;
            return current;
        case S::HandPlant:
            if (facts.wipeout) return S::WipeoutGround;
            if ((facts.colliding && p.state_timer_2664 > from_bits(0x3E4CCCCDu) /* HANDPLANT_GROUND_DELAY_SECONDS */) ||
                static_cast<std::int32_t>(p.flags_2480) >= 0)
                return S::PhysicsGround;
            return current;
        case S::FootPlant:
            if (facts.wipeout) return S::WipeoutGround;
            // 82D8B970 loads the first byte of the big-endian word, then tests its
            // low bit: full-word bit 24 is Air448.
            if (!p.has_2480(0x01000000u)) return p.air_variant_from_2468();
            return current;
        case S::Boneless:
            if (facts.wipeout) return S::WipeoutGround;
            if (p.has_2468(0x400u)) return S::KnownAir;
            if (p.has_2476(0x80u)) return S::BipedAir;
            if (!p.has_2480(0x4000u) && !p.has_2480(0x2000u)) return S::PhysicsAir;
            return current;
        default: return current; // the dispatch passes 500..503 and 600..602 only
        }
    }
};

} // namespace skate3::viewer::reference
