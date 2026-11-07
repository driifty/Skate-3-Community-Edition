#pragma once
// Skeleton root frames for the deck viewer, ported from the Rust reference
// (read only), same arithmetic policy as riding_reference.hpp:
//   SkeletonRootFrames    skate-core physics/skeleton_root.rs
//                         (Skeleton::UpdateRootTransforms 82BE0318, 825C5710)
//   prepare_animated      skate-core physics/skeleton_air_frames.rs (82BDDA5C..DBBC)
//   sin_cos               skate-core trigonometry.rs (the SinCos power tree)
//   compose_affine        skate-core physics/skeleton_animation_record.rs
// The skater's animation space is placed by the reckoning frame (not the deck):
// animation_to_world = orthonormalize(T(predicted board) x reckoning x
// heading_alignment x T(-animation board translation)). The ground update
// re-derives heading_alignment from the animation board's forward every tick
// (82BDF550 sets initialize_heading); the animated air update keeps it.
#include "riding_reference.hpp"
#include <optional>
#include <utility>

namespace skate3::viewer::reference {

// transform_point: columns X, Y, Z fused onto the translation.
inline V4 transform_point(const Frame& t, const V4& p) {
    V4 out{};
    for (std::size_t i = 0; i < 4; ++i) out[i] = std::fma(t[2][i], p[2], std::fma(t[1][i], p[1], std::fma(t[0][i], p[0], t[3][i])));
    return out;
}
inline Frame compose_affine(const Frame& parent, const Frame& child) {
    Frame out{};
    for (std::size_t column = 0; column < 3; ++column)
        for (std::size_t lane = 0; lane < 4; ++lane)
            out[column][lane] = std::fma(child[column][2], parent[2][lane],
                                         std::fma(child[column][1], parent[1][lane], child[column][0] * parent[0][lane]));
    out[3] = transform_point(parent, child[3]);
    return out;
}
// 825C5710: reverse-axis Gram-Schmidt, two refinements, translation copied.
inline Frame orthonormalize(const Frame& source) {
    Frame result = source;
    for (std::size_t axis = 3; axis-- > 0;) {
        V4 vector = source[axis];
        for (std::size_t prior = 3; prior-- > axis + 1;) {
            const float projection = dot3(result[prior], source[axis]);
            for (std::size_t lane = 0; lane < 4; ++lane) vector[lane] -= result[prior][lane] * projection;
        }
        const float squared = dot3(vector, vector);
        if (squared <= bits(0x358637BDu)) {
            result[axis] = kIdentity[axis];
        } else {
            const float reciprocal = inverse_length_squared(squared, 2);
            for (std::size_t lane = 0; lane < 4; ++lane) result[axis][lane] = vector[lane] * reciprocal;
        }
    }
    return result;
}
// Inline rigid inverse: transpose XYZ, zero stored W, translation Z, Y, X fused.
inline Frame inverse_rigid(const Frame& source) {
    Frame result = kIdentity;
    for (std::size_t axis = 0; axis < 3; ++axis) result[axis] = {source[0][axis], source[1][axis], source[2][axis], 0.f};
    V4 translation{};
    for (std::size_t i = 0; i < 4; ++i) translation[i] = 0.f - source[3][i];
    for (std::size_t i = 0; i < 4; ++i) {
        const float z = translation[2] * result[2][i];
        const float y = std::fma(translation[1], result[1][i], z);
        result[3][i] = std::fma(translation[0], result[0][i], y);
    }
    return result;
}
// trigonometry.rs sin_cos (one range reduction, the explicit power tree).
inline std::pair<float, float> sin_cos(float angle) {
    const float turns = std::nearbyint(angle * bits(0x3E22F983u));
    const float x = std::fma(-bits(0x40C90FDBu), turns, angle);
    const float x2 = x * x, x3 = x2 * x, x4 = x2 * x2, x5 = x3 * x2, x6 = x3 * x3, x7 = x4 * x3, x8 = x4 * x4;
    const float x9 = x5 * x4, x10 = x5 * x5, x11 = x6 * x5, x12 = x6 * x6, x13 = x7 * x6, x15 = x8 * x7, x14 = x7 * x7;
    const float x16 = x8 * x8, x17 = x9 * x8, x19 = x10 * x9, x18 = x9 * x9, x21 = x11 * x10, x20 = x10 * x10;
    const float x23 = x12 * x11, x22 = x11 * x11;
    float s = std::fma(bits(0xBE2AAAABu), x3, x);
    s = std::fma(bits(0x3C088889u), x5, s);
    s = std::fma(x7, bits(0xB9500D01u), s);
    s = std::fma(bits(0x3638EF1Du), x9, s);
    s = std::fma(bits(0xB2D7322Bu), x11, s);
    s = std::fma(bits(0x2F309231u), x13, s);
    s = std::fma(bits(0xAB573F9Fu), x15, s);
    s = std::fma(bits(0x274A963Cu), x17, s);
    s = std::fma(bits(0xA317A4DAu), x19, s);
    s = std::fma(bits(0x1EB8DC78u), x21, s);
    s = std::fma(bits(0x9A3B0DA1u), x23, s);
    float c = std::fma(-0.5f, x2, 1.f);
    c = std::fma(bits(0x3D2AAAABu), x4, c);
    c = std::fma(bits(0xBAB60B61u), x6, c);
    c = std::fma(bits(0x37D00D01u), x8, c);
    c = std::fma(bits(0xB493F27Eu), x10, c);
    c = std::fma(bits(0x310F76C8u), x12, c);
    c = std::fma(bits(0xAD49CBA5u), x14, c);
    c = std::fma(bits(0x29573F9Fu), x16, c);
    c = std::fma(bits(0xA53413C3u), x18, c);
    c = std::fma(bits(0x20F2A15Du), x20, c);
    c = std::fma(bits(0x9C8671CBu), x22, c);
    return {s, c};
}

struct SkeletonRootFrames {
    // Skeleton ctor 82BD7260 seeds: identity frames, initialize_heading set.
    Frame board = kIdentity, inverse_board = kIdentity;
    V4 previous_board_position{}, predicted_board_position{};
    std::optional<V4> supplied_prediction;
    Frame animation_to_board = kIdentity, animation_to_world = kIdentity, world_to_animation = kIdentity;
    Frame heading_alignment = kIdentity;
    bool initialize_heading = true;

    void update(const Frame& deck, const V4& velocity, float time_step, const Frame& animation_board, const Frame& reckoning) {
        previous_board_position = board[3];
        board = deck;
        inverse_board = inverse_rigid(deck);
        if (supplied_prediction) {
            predicted_board_position = *supplied_prediction;
            supplied_prediction.reset();
        } else {
            for (std::size_t i = 0; i < 4; ++i) predicted_board_position[i] = std::fma(velocity[i], time_step, deck[3][i]);
        }
        if (initialize_heading) {
            rederive_heading(animation_board);
            initialize_heading = false;
        }
        Frame remove_board_translation = kIdentity;
        for (std::size_t i = 0; i < 4; ++i) remove_board_translation[3][i] = -animation_board[3][i];
        animation_to_board = compose_affine(reckoning, compose_affine(heading_alignment, remove_board_translation));
        Frame world_translation = kIdentity;
        world_translation[3] = predicted_board_position;
        animation_to_world = orthonormalize(compose_affine(world_translation, animation_to_board));
        world_to_animation = inverse_rigid(animation_to_world);
    }
    // UpdateRootTransforms 82BE0318, its branch on the re-derivation byte Skeleton+16417 (RECOVERED, TU3 decompile): the
    // heading alignment from the board heading Skeleton11760 alone (Y zeroed, AngleBetweenVectors against +Z wound about
    // +Y, XMVectorSinCos). It reads no reckoning.
    void rederive_heading(const Frame& animation_board) {
        // 8296EC98: angle in [0, 2pi] from +Z, one refinement, not atan2.
        const V4 at{animation_board[2][0], 0.f, animation_board[2][2], 0.f};
        float angle = angle_between(at, V4{0.f, 0.f, 1.f, 0.f});
        const float squared = dot3(at, at);
        if (squared > bits(0x38D1B717u)) {
            const float x = at[0] * inverse_length_squared(squared, 1);
            if (0.f > -x) angle = bits(0x40C90FDBu) - angle; // dot(cross(at, forward), up) == -x
        }
        const auto [sin, cos] = sin_cos(angle);
        heading_alignment = {{{cos, 0.f, -sin, 0.f}, {0.f, 1.f, 0.f, 0.f}, {sin, 0.f, cos, 0.f}, {0.f, 0.f, 0.f, 0.f}}};
    }
    // 82BDDA5C..DBBC: the animated air board target (the hook target).
    Frame animated_board_target(const Frame& mapped_board) const {
        Frame placement = kIdentity;
        placement[3] = predicted_board_position;
        return compose_affine(placement, compose_affine(animation_to_board, mapped_board));
    }

    // skeleton_air_frames.rs update_known_air_roots 82BDE7B8: KnownAir keeps the
    // prior heading (initialised on entry from the current root), applies an
    // authored dismount revert, then places the animation COM at the integrated
    // target COM. It does not touch animation_to_board / inverse_board or the
    // board prediction.
    void update_known_air(const Frame& reckoning, const V4& target_com, const V4& animation_com, bool revert_requested,
                          std::uint32_t revert_frames, bool revert_goofy) {
        if (initialize_heading) {
            heading_alignment = compose_affine(inverse_rigid(reckoning), animation_to_world);
            heading_alignment[3] = {0.f, 0.f, 0.f, 0.f}; // 82BDE8EC zeroes the whole translation
            initialize_heading = false;
        }
        if (revert_requested) {
            float angle = bits(0x40490FDBu) / static_cast<float>(revert_frames);
            if (!revert_goofy) angle = -angle;
            const auto [sin, cos] = sin_cos(angle);
            const Frame rotation{{{cos, 0.f, -sin, 0.f}, {0.f, 1.f, 0.f, 0.f}, {sin, 0.f, cos, 0.f}, {0.f, 0.f, 0.f, 0.f}}};
            heading_alignment = orthonormalize(compose_affine(heading_alignment, rotation));
        }
        Frame world = compose_affine(reckoning, heading_alignment);
        // 82BDEB98..BB8: rotate the COM without adding the prior translation.
        for (std::size_t lane = 0; lane < 4; ++lane) {
            const float x = world[0][lane] * animation_com[0];
            const float y = std::fma(world[1][lane], animation_com[1], x);
            world[3][lane] = target_com[lane] - std::fma(world[2][lane], animation_com[2], y);
        }
        animation_to_world = orthonormalize(world);
        world_to_animation = inverse_rigid(animation_to_world);
    }
    // prepare_known_air 82BDE634..6DC: the board target is animation_to_world x board part.
    Frame known_air_board_target(const Frame& mapped_board) const { return compose_affine(animation_to_world, mapped_board); }
    // finish_known_air 82BDE748..7A4 stores the applied board in Skeleton16112 (+ flag 16416). Only this tick's post-physics
    // error (82BD80D8, deck minus prediction at 82BD8194) reads it: the next tick's PreState 82DB6050 (82DB60A4..60C0, after the
    // selection, before the state update) overwrites 16112 with the state's +24 board frame, 82D2D860 = deck position + deck
    // velocity x Processed2604, before UpdateRootTransforms 82BE0318 consumes the flag. RECOVERED. That is update()'s own
    // prediction, so no supplied value carries over (host_carry_prediction: the previous behaviour, --host-prestate).
    bool host_carry_prediction = false;
    void finish_known_air(const Frame& effective_board) {
        predicted_board_position = effective_board[3];
        if (host_carry_prediction) supplied_prediction = effective_board[3];
    }
};

} // namespace skate3::viewer::reference
