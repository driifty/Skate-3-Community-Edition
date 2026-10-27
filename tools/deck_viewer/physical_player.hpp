#pragma once
// PhysicalPlayer per-tick inputs around the ported state selector
// (state_selector.hpp) and air trajectory owners (air_trajectory.hpp) in the
// deck viewer, ported from the Rust reference (read only):
//   run_post_input            skate-core player/post_input.rs (PostInput 82DB5588)
//   update_flag_latches       skate-core player/post_input.rs (82DB5CF8)
//   ground_position_82c02840  skate-game physics/player_input/ground_position.rs
//                             (Skateboard::CalculateGroundPosition 82C02840)
//   GroundHistory             skate-core player/input_phase/runtime.rs
//                             update_ground_history / publish_ground_history and
//                             motion_math.rs ground_history (82DB5184..51D4)
// Not run (no viewer owner): the grind manager update 82D8AB08, the heading
// scalar 82DB5E10 (Processed2740) and the candidate publication 82D740F8 that
// PostInput also calls; their outputs are not read by the viewer.
// Arithmetic: the reference host policy (riding_reference.hpp).
#include "riding_reference.hpp"
#include <array>
#include <cstdint>

namespace skate3::viewer::reference {

namespace physical_player_detail {
inline void replace_bit(std::uint32_t& word, unsigned bit, std::uint32_t value) {
    word = (word & ~(1u << bit)) | ((value & 1u) << bit);
}
} // namespace physical_player_detail

// Player fields owned by PostInput (constructor 82DB1AAC / initial.rs).
struct PostInputPlayer {
    V4 jump_reference_1264{};               // captured from PhysOut Air 128 under Air 442
    std::uint32_t flags_1296{};
    std::uint32_t state_frames_1304{100};   // 100 after construction and after every state change
    std::uint32_t jump_fix_frames_1308{1000};
    std::uint32_t latch_frames_1320{};
};
// ProcessedPhysIn / PhysOut fields read and written by 82DB5588.
struct PostInputFrame {
    std::uint32_t flags_2468{}, flags_2472{}, flags_2480{}, flags_2484{};
    std::uint32_t current_state_2508{};
    // Outputs.
    std::uint32_t state_frames_2572{};
    std::uint32_t jump_fix_frames_2576{};
    V4 jump_reference_848{};
    // PhysOut of the preceding tick.
    bool reset_state_frames_316{};      // Ground 316 wall-ride exit
    bool capture_jump_reference_442{};  // GroundAnimation Fill 82D34150 launched
    V4 jump_reference_128{};            // its launch velocity
};

// 82DB5CF8: scalar bit transfers and the PrepareJump / jump latch lifetime.
inline void update_flag_latches_82db5cf8(PostInputPlayer& player, PostInputFrame& p) {
    using physical_player_detail::replace_bit;
    if ((p.flags_2468 & 0x0020'0000u) != 0u) {
        player.latch_frames_1320 = 0;
        player.flags_1296 |= 0x0200'0000u;
    }
    if ((p.flags_2472 & 0x20u) != 0u || (p.flags_2468 & 0x0040'0000u) != 0u) {
        player.latch_frames_1320 = 0;
        player.flags_1296 |= 0x0600'0000u;
    }
    const std::uint32_t before = player.flags_1296;
    if ((before & 0x0200'0000u) != 0u) {
        if ((p.flags_2472 & 0x10u) != 0u || ((before & 0x0800'0000u) != 0u && (p.flags_2472 & 0x8000u) == 0u))
            player.flags_1296 &= 0xF9FF'FFFFu;
        const std::uint32_t frames = player.latch_frames_1320;
        if (frames > 20u && (player.flags_1296 & 0x0800'0000u) == 0u) player.flags_1296 &= 0xF9FF'FFFFu;
        player.latch_frames_1320 = frames + 1u;
    }
    replace_bit(player.flags_1296, 28, (p.flags_2472 >> 4) & 1u);
    replace_bit(player.flags_1296, 27, (p.flags_2472 >> 15) & 1u);
    replace_bit(player.flags_1296, 17, (p.flags_2480 >> 17) & 1u);
    replace_bit(p.flags_2472, 3, (player.flags_1296 >> 26) & 1u);
    replace_bit(p.flags_2472, 2, (player.flags_1296 >> 25) & 1u);
}

// 82DB5588 for the PhysicalPlayer-owned fields, in the native order.
// `update_trajectory()` is TrajectorySelector::Update 82D68800 (returns the
// selector's valid flag, Processed2468 bit 10).
template <class TrajectoryUpdate>
void run_post_input(PostInputPlayer& player, PostInputFrame& p, TrajectoryUpdate&& update_trajectory) {
    using physical_player_detail::replace_bit;
    // update_grind_manager_82d8ab08: no grind owner (not run).
    if (p.reset_state_frames_316) player.state_frames_1304 = 0;
    player.state_frames_1304 += 1u;
    // Jump edge filter: the `jump` attribute (2468 bit 22) survives only on the
    // tick it rises while Player1296 bit 30 is armed; FootJump (2480 bit 13)
    // also restarts the state-frame counter.
    const bool reset_state_frames = (p.flags_2480 & 0x2000u) != 0u ||
                                    ((p.flags_2468 & 0x0040'0000u) != 0u && (player.flags_1296 & 0x4000'0000u) != 0u);
    if (reset_state_frames) {
        player.state_frames_1304 = 0;
        player.flags_1296 &= ~0x4000'0000u;
    } else {
        replace_bit(player.flags_1296, 30, (p.flags_2468 & 0x0040'0000u) == 0u ? 1u : 0u);
        p.flags_2468 &= ~0x0040'0000u;
    }
    p.state_frames_2572 = player.state_frames_1304;
    if (p.capture_jump_reference_442) {
        player.jump_fix_frames_1308 = 1;
        player.jump_reference_1264 = p.jump_reference_128;
    } else {
        player.jump_fix_frames_1308 += 1u;
    }
    p.jump_fix_frames_2576 = player.jump_fix_frames_1308;
    p.jump_reference_848 = player.jump_reference_1264;
    replace_bit(p.flags_2468, 10, update_trajectory() ? 1u : 0u);
    // calculate_scalar_2740_82db5e10: Processed2740 has no viewer consumer (not run).
    replace_bit(p.flags_2484, 25, (player.flags_1296 >> 24) & 1u);
    if ((p.flags_2484 & 0x800u) != 0u) player.flags_1296 |= 0x0020'0000u;
    else if (p.current_state_2508 == 103u) replace_bit(p.flags_2484, 11, (player.flags_1296 >> 21) & 1u);
    else player.flags_1296 &= ~0x0020'0000u;
    update_flag_latches_82db5cf8(player, p);
    // publish_candidates_82d740f8: no grab-scene owner (not run).
}

// 82C02840: the four wheel centres in the reckoning ground frame (Reckoning752),
// averaged laterally/longitudinally, placed at the lowest wheel centre.
inline V4 ground_position_82c02840(const std::array<V4, 4>& wheels, const Frame& ground) {
    const auto rotate = [](const std::array<V4, 3>& basis, const V4& point) {
        V4 out{};
        for (std::size_t i = 0; i < 4; ++i) {
            const float x = basis[0][i] * point[0];
            const float xy = std::fma(basis[1][i], point[1], x);
            out[i] = std::fma(basis[2][i], point[2], xy);
        }
        return out;
    };
    std::array<V4, 3> transpose{};
    for (std::size_t axis = 0; axis < 3; ++axis) transpose[axis] = {ground[0][axis], ground[1][axis], ground[2][axis], 0.f};
    std::array<V4, 4> local{};
    for (std::size_t w = 0; w < 4; ++w) local[w] = rotate(transpose, wheels[w]);
    V4 mean{};
    for (std::size_t i = 0; i < 4; ++i) mean[i] = (((local[0][i] + local[1][i]) + local[2][i]) + local[3][i]) * 0.25f;
    const float first_minimum = local[1][1] > local[0][1] ? local[0][1] : local[1][1];
    const float next_minimum = local[2][1] - first_minimum >= 0.f ? first_minimum : local[2][1];
    mean[1] = local[3][1] - next_minimum >= 0.f ? next_minimum : local[3][1];
    return rotate({ground[0], ground[1], ground[2]}, mean);
}

// Player 1200 / 1216 / 1232 / 1248 -> Processed480 / 496 / 512.
struct GroundHistory {
    V4 previous_1200{}, current_1216{}, delta_1232{}, damped_delta_1248{};
    // update_ground_position (category != 500) then update_ground_history.
    void update(const V4& ground_position, std::uint32_t captured_category, std::uint32_t state_frames_1304,
                std::uint32_t frames_since_teleport_2584, float timestep_2604) {
        current_1216 = ground_position;
        if (captured_category != 200u && captured_category != 600u && static_cast<std::int32_t>(state_frames_1304) > 0) {
            const V4 previous = previous_1200;
            previous_1200 = current_1216;
            if (frames_since_teleport_2584 > 1u) {
                V4 delta{};
                for (std::size_t i = 0; i < 4; ++i) delta[i] = current_1216[i] - previous[i];
                float reciprocal = anim::input::reciprocal_estimate(timestep_2604);
                for (int k = 0; k < 2; ++k) {
                    const float error = std::fma(-reciprocal, timestep_2604, 1.f);
                    reciprocal = std::fma(reciprocal, error, reciprocal);
                }
                const float retention = bits(0x3F733333u); // literal 82072818
                const float change = 1.f - retention;
                V4 filtered{};
                for (std::size_t i = 0; i < 4; ++i)
                    filtered[i] = std::fma(damped_delta_1248[i], retention, reciprocal * (delta[i] * change));
                delta_1232 = delta;
                damped_delta_1248 = filtered;
            }
        }
    }
};

} // namespace skate3::viewer::reference
