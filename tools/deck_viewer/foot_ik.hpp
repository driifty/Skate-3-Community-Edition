#pragma once
// Skeleton IK (foot IK) for the deck viewer, ported from the Rust reference
// (read only), same arithmetic policy as riding_reference.hpp (exact IEEE
// reciprocal / reciprocal-square-root stand-ins for the Xenon estimates, the
// recovered refinement steps kept, std::fma exactly where the reference uses
// mul_add; nothing here is hardware-verified Xenon arithmetic):
//   math            skate-core animation/foot_ik/math.rs       (82BD3150 / 82BD2E60, 827B7400,
//                                                               82BD34E0 Rodrigues, 8296FB50 inverse)
//   status          foot_ik/status.rs     (UpdateStatus 82BEDCF8, UpdateBlendValues 82BEEC00)
//   transforms      foot_ik/transforms.rs (CalculateInitialPartTransforms 82BEDF08)
//   external        foot_ik/external.rs   (CalculateExternalIKOffset 82BEE390)
//   blend           foot_ik/blend.rs      (BlendTransforms 82BEEEB8)
//   contact         foot_ik/contact.rs    (foot contact 82BEFC80, 82BF04C8 / 82BF0558)
//   two_bone        foot_ik/two_bone.rs   (Math::_TwoBoneIKSolve 8296F8C0)
//   drive           foot_ik/drive.rs      (UpdateDriveFrames 82BF0198, SolveDrives 82BF0FA8)
//   physical_solve  foot_ik/physical_solve.rs (SolvePhysical 82BF1480)
//   post_contact    foot_ik/post_contact.rs   (CheckFootAgainstBoard 82BF0D70)
//   post_physics    foot_ik/post_physics.rs   (PostWipeoutCheck feet 82BF0680, hands 82BF0C28,
//                                              external 82BEDC10)
//   state           foot_ik/state.rs      (GeneralUpdate 82BDCA38 stage order)
//   FootIk          skate-game physics/foot_ik.rs (load: settings, physical-ancestor parents
//                   82BD3720; update -> drive frames; post_physics; physical toe positions)
// Settings come from db.big through the reference loader's class/field names
// (physics_skeletonik, physics_animation, physicsdeck, animation).
#include "skeleton_root.hpp"
#include "skate3/anim/action/conditions.hpp"
#include "skate3/anim/input/native_math.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace skate3::viewer::reference::foot_ik {
using reference::Frame;
using reference::kIdentity;
using reference::V4;

// ======================================================================= math.rs
inline float reciprocal(float value, int refinements) {
    float inverse = anim::input::reciprocal_estimate(value);
    for (int i = 0; i < refinements; ++i) {
        const float error = std::fma(-inverse, value, 1.f);
        inverse = std::fma(inverse, error, inverse);
    }
    return inverse;
}
inline float length(const V4& value) {
    const float squared = dot3(value, value);
    const float result = squared * inverse_length_squared(squared, 2);
    return squared == 0.f ? 0.f : result;
}
// All four lanes scaled (math.rs normalize keeps the stored fourth lane).
inline V4 normalize(const V4& value) {
    const float inverse = inverse_length_squared(dot3(value, value), 2);
    return {value[0] * inverse, value[1] * inverse, value[2] * inverse, value[3] * inverse};
}
// Fourth lane computed like the others (native vector cross).
inline V4 cross(const V4& l, const V4& r) {
    return {std::fma(-l[2], r[1], l[1] * r[2]), std::fma(-l[0], r[2], l[2] * r[0]), std::fma(-l[1], r[0], l[0] * r[1]),
            std::fma(-l[3], r[3], l[3] * r[3])};
}
inline V4 subtract(const V4& a, const V4& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3]}; }
inline V4 scaled_add(const V4& a, float scale, const V4& b) {
    return {std::fma(a[0], scale, b[0]), std::fma(a[1], scale, b[1]), std::fma(a[2], scale, b[2]), std::fma(a[3], scale, b[3])};
}
// 82BD3D90. The very short-vector branch preserves the original fourth lane.
inline V4 limit_length(const V4& value, float limit) {
    const float magnitude = length(value);
    if (!(magnitude >= bits(0x37800000u))) return value;
    const float capped = limit - magnitude >= 0.f ? magnitude : limit;
    const float inverse = reciprocal(magnitude, 2);
    V4 out{};
    for (std::size_t i = 0; i < 4; ++i) out[i] = (value[i] * capped) * inverse;
    return out;
}
// trigonometry.rs cos (one range reduction, the explicit even power tree).
inline float cos(float angle) {
    const float turns = std::nearbyint(angle * bits(0x3E22F983u));
    const float x = std::fma(-bits(0x40C90FDBu), turns, angle);
    const float x2 = x * x, x4 = x2 * x2, x6 = x4 * x2, x8 = x4 * x4, x10 = x6 * x4, x12 = x6 * x6, x14 = x8 * x6;
    const float x16 = x8 * x8, x18 = x10 * x8, x22 = x12 * x10, x20 = x10 * x10;
    float value = std::fma(-0.5f, x2, 1.f);
    const std::pair<float, std::uint32_t> terms[] = {{x4, 0x3D2AAAABu},  {x6, 0xBAB60B61u},  {x8, 0x37D00D01u},  {x10, 0xB493F27Eu},
                                                     {x12, 0x310F76C8u}, {x14, 0xAD49CBA5u}, {x16, 0x29573F9Fu}, {x18, 0xA53413C3u},
                                                     {x20, 0x20F2A15Du}, {x22, 0x9C8671CBu}};
    for (const auto& [power, coefficient] : terms) value = std::fma(bits(coefficient), power, value);
    return value;
}
// trigonometry.rs asin / acos (the shared inverse-sine polynomial).
inline float asin(float value) { return anim::action::native_asin(value); }
inline float acos(float value) { return native_acos(value); }

// 827B7400 selects the greatest diagonal; its selected component is squared
// before normalization. Native formula and tie order preserved.
inline V4 half_turn_axis(const Frame& r) {
    const std::size_t s = r[0][0] > r[1][1] ? (r[0][0] > r[2][2] ? 0 : 2) : (r[1][1] > r[2][2] ? 1 : 2);
    V4 axis{};
    for (std::size_t lane = 0; lane < 3; ++lane) {
        if (lane == s) {
            const float diagonal = 1.f + r[s][s];
            axis[lane] = diagonal * diagonal;
        } else {
            axis[lane] = r[s][lane] + r[lane][s];
        }
    }
    axis[3] = axis[0];
    return normalize(axis);
}
// 82BD2E60's axis/angle outputs (the unused screw-pivot output omitted).
inline std::pair<V4, float> rotation_axis_angle(const Frame& r) {
    const V4 skew{r[1][2] - r[2][1], r[2][0] - r[0][2], r[0][1] - r[1][0], 0.f};
    const float sine_twice = length(skew);
    const float cosine_twice = ((r[0][0] + r[1][1]) + r[2][2]) - 1.f;
    V4 axis{};
    if (sine_twice > 0.f) {
        const float inverse = reciprocal(sine_twice, 2) * 1.f;
        for (std::size_t i = 0; i < 4; ++i) axis[i] = skew[i] * inverse;
    }
    const float ratio = std::fma(sine_twice, reciprocal(cosine_twice, 1), 0.f);
    float angle = anim::input::native_atan(ratio);
    if (cosine_twice < 0.f) angle += std::copysign(bits(0x40490FDBu), sine_twice);
    if (cosine_twice == 0.f) angle = std::copysign(bits(0x3FC90FDBu), sine_twice);
    // Literal word 820CFC28 (lvlx); not a conventional numerical tolerance.
    if (sine_twice <= bits(0x00200000u) && cosine_twice <= 0.f) axis = half_turn_axis(r);
    return {axis, angle};
}
// Rodrigues construction 82BD34E0..3548: each column's X duplicated into W.
inline Frame axis_rotation(const V4& axis, float angle) {
    const auto [sine, cosine] = sin_cos(angle);
    const float complement = 1.f - cosine;
    const float x = axis[0], y = axis[1], z = axis[2];
    const float sx = sine * x, sy = sine * y, sz = sine * z;
    const float tx = complement * x, ty = complement * y, tz = complement * z;
    const float xx = std::fma(tx, x, cosine), yy = std::fma(ty, y, cosine), zz = std::fma(tz, z, cosine);
    const float xy_positive = std::fma(tx, y, sz);
    const float xy_negative = ty * x - sz;
    const float xz_positive = std::fma(tz, x, sy);
    const float xz_negative = tx * z - sy;
    const float yz_positive = std::fma(ty, z, sx);
    const float yz_negative = tz * y - sx;
    return {{{xx, xy_positive, xz_negative, xx},
             {xy_negative, yy, yz_positive, xy_negative},
             {xz_positive, yz_negative, zz, xz_positive},
             {0.f, 0.f, 0.f, 0.f}}};
}
// 82BD3150: the blended frame and the remaining rotation angle.
inline std::pair<Frame, float> interpolate(const Frame& a, const Frame& b, float weight) {
    if (weight >= 1.f) return {b, 0.f};
    Frame relative = kIdentity;
    for (std::size_t column = 0; column < 3; ++column)
        for (std::size_t lane = 0; lane < 4; ++lane) {
            const float x = a[0][column] * b[0][lane];
            const float y = std::fma(a[1][column], b[1][lane], x);
            relative[column][lane] = std::fma(a[2][column], b[2][lane], y);
        }
    const auto [axis, angle] = rotation_axis_angle(relative);
    if (weight <= 0.f) return {a, angle};
    Frame output = kIdentity;
    if (angle < bits(0x3D0EFA35u)) {
        for (std::size_t column = 0; column < 3; ++column) {
            V4 v{};
            for (std::size_t lane = 0; lane < 4; ++lane) v[lane] = std::fma(b[column][lane] - a[column][lane], weight, a[column][lane]);
            output[column] = normalize(v);
        }
    } else {
        const Frame rotation = axis_rotation(axis, angle * weight);
        for (std::size_t column = 0; column < 3; ++column)
            for (std::size_t lane = 0; lane < 4; ++lane) {
                const float x = a[column][0] * rotation[0][lane];
                const float y = std::fma(a[column][1], rotation[1][lane], x);
                output[column][lane] = std::fma(a[column][2], rotation[2][lane], y);
            }
    }
    for (std::size_t lane = 0; lane < 4; ++lane) output[3][lane] = std::fma(b[3][lane] - a[3][lane], weight, a[3][lane]);
    return {output, angle - angle * weight};
}
// 82E0A570 replaces the translation with its weighted sum, at every weight.
inline Frame interpolate_affine(const Frame& a, const Frame& b, float weight) {
    V4 translation{};
    for (std::size_t lane = 0; lane < 4; ++lane) translation[lane] = std::fma(a[3][lane], 1.f - weight, b[3][lane] * weight);
    auto output = interpolate(a, b, weight).first;
    output[3] = translation;
    return output;
}
// General inverse 8296FB50..FD14 / SkeletonData Init 82BD6E9C: the transpose
// permutation retains the second cofactor in the fourth lane.
inline Frame inverse_affine(const Frame& frame) {
    const std::array<V4, 3> cofactors{cross(frame[1], frame[2]), cross(frame[2], frame[0]), cross(frame[0], frame[1])};
    const float inverse = reciprocal(dot3(frame[0], cofactors[0]), 2);
    Frame result{};
    for (std::size_t column = 0; column < 3; ++column)
        result[column] = {cofactors[0][column] * inverse, cofactors[1][column] * inverse, cofactors[2][column] * inverse,
                          cofactors[1][column] * inverse};
    const V4 negative{-frame[3][0], -frame[3][1], -frame[3][2], -frame[3][3]};
    for (std::size_t lane = 0; lane < 4; ++lane) {
        const float x = negative[0] * result[0][lane];
        const float y = std::fma(negative[1], result[1][lane], x);
        result[3][lane] = std::fma(negative[2], result[2][lane], y);
    }
    return result;
}

// ===================================================================== status.rs
enum class Mode { disabled, on_deck, external, local };

struct LimbStatus {
    Mode mode = Mode::disabled;
    float board_blend{};    // SkeletonIK+468+4*limb
    float external_blend{}; // SkeletonIK+484+4*limb
    float target_blend{};
    bool external_target_set{}, local_target_set{};
    V4 external_target_local_delta{};
    V4 part_position{}; // target in animation-deck space (CalculateInitialPartTransforms)
};

namespace detail {
inline float select(float condition, float nonnegative, float negative) { return condition >= 0.f ? nonnegative : negative; }
inline float positive(float value) { return select(-value, 0.f, value); }
inline void approach(float& value, float target, float step) {
    float delta = target - value;
    delta = select(-step - delta, -step, delta);
    value = select(step - delta, delta, step) + value;
}
} // namespace detail

// Native limb order: left foot, right foot, left hand, right hand. Foot enable
// is SkeletonIK464 (reset 82BED780 sets it).
inline void update_modes(std::array<LimbStatus, 4>& limbs, bool feet_enabled, std::uint32_t flags_2472) {
    const std::array<bool, 4> enabled{feet_enabled, feet_enabled, (flags_2472 & 0x80u) != 0u, (flags_2472 & 0x100u) != 0u};
    for (std::size_t i = 0; i < 4; ++i) {
        auto& limb = limbs[i];
        const Mode fallback = enabled[i] ? Mode::on_deck : Mode::disabled;
        switch (limb.mode) {
        case Mode::disabled:
            limb.board_blend = 0.f;
            if (limb.external_target_set) {
                limb.mode = Mode::external;
                limb.external_blend = limb.target_blend;
            } else if (limb.local_target_set) {
                limb.mode = Mode::local;
                limb.external_blend = limb.target_blend;
                limb.external_target_local_delta = {};
            } else {
                limb.mode = fallback;
                limb.external_blend = 0.f;
            }
            break;
        case Mode::on_deck:
            if (limb.external_target_set) {
                limb.mode = Mode::external;
                limb.external_blend = limb.target_blend;
            } else if (limb.local_target_set) {
                limb.mode = Mode::local;
                limb.external_blend = limb.target_blend;
                limb.external_target_local_delta = {};
            } else if (limb.board_blend == 0.f) {
                limb.mode = fallback;
                limb.external_blend = 0.f;
            }
            break;
        case Mode::external:
            if (!limb.external_target_set) limb.mode = Mode::local;
            break;
        case Mode::local:
            if (limb.external_target_set) {
                limb.mode = Mode::external;
                limb.external_blend = limb.target_blend;
            }
            // A second independent test, even after switching to External above.
            if (!limb.local_target_set && limb.external_blend == 0.f) {
                limb.mode = fallback;
                limb.external_target_local_delta = {};
            }
            break;
        }
    }
}

struct BlendSettings {
    V4 hand_inner_padding{}, hand_outer_padding{}; // physics_skeletonik cached layout 16 / 32
    float external_blend_step{}, board_blend_step{}; // layout 84 / 88, per update (no dt)
};

// Board dimensions: the constructor-derived half width and total half length.
inline void update_blends(std::array<LimbStatus, 4>& limbs, float deck_half_width, float deck_total_half_length,
                          std::uint32_t flags_2480, const BlendSettings& settings) {
    using detail::approach;
    using detail::positive;
    using detail::select;
    const V4 base{deck_half_width, 0.f, deck_total_half_length, 0.f};
    V4 inner{}, outer{};
    for (std::size_t i = 0; i < 4; ++i) inner[i] = base[i] + settings.hand_inner_padding[i];
    for (std::size_t i = 0; i < 4; ++i) outer[i] = inner[i] + settings.hand_outer_padding[i];
    const float step = settings.board_blend_step;
    for (std::size_t index = 0; index < 4; ++index) {
        auto& limb = limbs[index];
        switch (limb.mode) {
        case Mode::disabled: break;
        case Mode::external:
            limb.external_blend = limb.target_blend;
            limb.board_blend = positive(limb.board_blend - step);
            break;
        case Mode::local:
            limb.external_blend = limb.local_target_set ? 1.f : positive(limb.external_blend - settings.external_blend_step);
            limb.board_blend = positive(limb.board_blend - step);
            break;
        case Mode::on_deck:
            if (index < 2) {
                const float target = (flags_2480 & 0x0800'0000u) != 0u ? 0.f : 1.f;
                approach(limb.board_blend, target, step);
            } else {
                V4 p{};
                for (std::size_t i = 0; i < 4; ++i) p[i] = std::fabs(limb.part_position[i]);
                if (limb.board_blend > 0.f || (p[0] < outer[0] && p[1] < outer[1] && p[2] < outer[2])) {
                    float target = 1.f;
                    // Native order X, Z, Y; fsel preserves equality and NaNs.
                    for (const std::size_t axis : {std::size_t{0}, std::size_t{2}, std::size_t{1}}) {
                        if (p[axis] > inner[axis]) {
                            const float candidate = 1.f - (p[axis] - inner[axis]) / settings.hand_outer_padding[axis];
                            if (axis == 0) target = candidate;
                            else if (axis == 2) target = select(target - candidate, candidate, target);
                            else target = select(candidate - target, target, candidate);
                        }
                    }
                    target = positive(target);
                    target = select(1.f - target, target, 1.f);
                    approach(limb.board_blend, target, step);
                }
            }
            break;
        }
    }
}

// ================================================================= transforms.rs
struct LimbBinding {
    std::size_t part;  // SkeletonIK1120: the physics volume driven by this target
    int parent_part;   // SkeletonIK1136: adjacent volume receiving the same adjustment (-1 none)
};
// 82BED688: toe targets bound to foot/toe volumes, hand targets to hand volumes.
inline constexpr std::array<LimbBinding, 4> kLimbs{{{15, 16}, {19, 20}, {3, -1}, {7, -1}}};

struct LimbFrames {
    Frame target = kIdentity;                // SkeletonIK864, the reparented animation target
    Frame world = kIdentity;                 // 1152, animated world frame, then blended / contact-adjusted
    Frame external_world = kIdentity;        // 1408
    Frame board = kIdentity;                 // 1664, target relative to the animated board
    Frame parent_world = kIdentity;          // 2240
    Frame external_parent_world = kIdentity; // 2496
    Frame parent_board = kIdentity;          // 2752
    bool within_contact_bounds{};            // 3120
};

// Animated portion of 82BEDF08, after this limb's CalculateExternalIKOffset.
inline void prepare_animation_target(LimbStatus& status, LimbFrames& frames, const LimbBinding& binding,
                                     const std::array<Frame, 24>& animation, const Frame& animation_to_world,
                                     const Frame& inverse_animation_board, const V4& contact_bounds) {
    if (status.mode != Mode::on_deck && !(status.board_blend > 0.f) && status.external_blend >= 1.f) return;
    const Frame& animated = animation[binding.part];
    frames.board = compose_affine(inverse_animation_board, frames.target);
    status.part_position = frames.board[3];
    frames.world = compose_affine(animation_to_world, animated);
    // Only a strict bound violation rejects; NaNs are not excluded. Lane 3 ignored.
    bool within = true;
    for (std::size_t i = 0; i < 3; ++i)
        within = within && !(status.part_position[i] > contact_bounds[i] || -contact_bounds[i] > status.part_position[i]);
    frames.within_contact_bounds = within;
    if (binding.parent_part >= 0) {
        const Frame relative = compose_affine(inverse_rigid(animated), animation[static_cast<std::size_t>(binding.parent_part)]);
        frames.parent_board = compose_affine(frames.board, relative);
        frames.parent_world = compose_affine(frames.world, relative);
    }
}

// =================================================================== external.rs
struct ExternalTarget {
    V4 world_position{}, animation_position{}; // SkeletonIK544 / 608
    V4 normal{};                               // 736, measured against world up
    bool normal_set{};                         // 800
    float normal_blend{};                      // 828
};

inline void update_external(ExternalTarget& target, LimbStatus& status, LimbFrames& frames, const LimbBinding& binding,
                            const std::array<Frame, 24>& animation, const Frame& animation_to_world, const Frame& world_to_animation) {
    const Frame& animated = animation[binding.part];
    const Frame original = compose_affine(animation_to_world, animated);
    Frame rotation = kIdentity;
    if (target.normal_blend > 0.f) {
        // Native v16 is the fixed Y basis 82139A20, not the animated limb's up.
        V4 axis = cross({0.f, 1.f, 0.f, 0.f}, target.normal);
        const float magnitude = length(axis);
        if (magnitude > 0.05f) {
            const float inverse = reciprocal(magnitude, 2);
            for (auto& v : axis) v = inverse * v;
            float angle = asin(magnitude);
            angle = -0.71f - angle >= 0.f ? -0.71f : angle;
            angle = 0.71f - angle >= 0.f ? angle : 0.71f;
            rotation = axis_rotation(axis, angle * target.normal_blend);
        }
        if (!target.normal_set) {
            const float next = target.normal_blend - 0.2f;
            target.normal_blend = -next >= 0.f ? 0.f : next;
        }
    }
    if (status.mode == Mode::local) {
        const float weight = status.target_blend;
        V4 desired{}, change_request{};
        for (std::size_t lane = 0; lane < 4; ++lane)
            desired[lane] = std::fma(target.animation_position[lane] - animated[3][lane], weight,
                                     status.external_target_local_delta[lane] * (1.f - weight));
        for (std::size_t lane = 0; lane < 4; ++lane) change_request[lane] = desired[lane] - status.external_target_local_delta[lane];
        const V4 change = limit_length(change_request, 0.025f);
        for (std::size_t lane = 0; lane < 4; ++lane) {
            status.external_target_local_delta[lane] += change[lane];
            // The source publishes desired before its history limit.
            target.animation_position[lane] = animated[3][lane] + desired[lane];
        }
        target.world_position = transform_point(animation_to_world, target.animation_position);
    } else {
        target.animation_position = transform_point(world_to_animation, target.world_position);
    }
    const V4 offset = limit_length(subtract(target.world_position, original[3]), 0.7f);
    Frame from_origin = kIdentity;
    from_origin[3] = {-original[3][0], -original[3][1], -original[3][2], -original[3][3]};
    const Frame rotated = compose_affine(rotation, from_origin);
    Frame to_origin = kIdentity;
    for (std::size_t lane = 0; lane < 4; ++lane) to_origin[3][lane] = original[3][lane] + offset[lane];
    const Frame adjustment = compose_affine(to_origin, rotated);
    frames.external_world = compose_affine(adjustment, original);
    if (binding.parent_part >= 0) {
        const Frame relative = compose_affine(inverse_rigid(animated), animation[static_cast<std::size_t>(binding.parent_part)]);
        frames.external_parent_world = compose_affine(frames.external_world, relative);
    }
}

// ====================================================================== blend.rs
inline Frame board_blend(const Frame& original, const Frame& target, float weight) {
    V4 translation{};
    for (std::size_t lane = 0; lane < 4; ++lane) translation[lane] = std::fma(target[3][lane], weight, original[3][lane] * (1.f - weight));
    // Each source frame orthonormalized independently (Z / Y / X) before the
    // matrix interpolation; the translation is replaced afterwards.
    Frame a = orthonormalize(original), b = orthonormalize(target);
    a[3] = {};
    b[3] = {};
    auto output = interpolate(a, b, weight).first;
    output[3] = translation;
    return output;
}
inline void update_blend(const std::array<LimbStatus, 4>& statuses, std::array<LimbFrames, 4>& frames,
                         const std::array<LimbBinding, 4>& bindings, const Frame& physical_board, const Frame& animation_to_world,
                         const Frame& animated_board) {
    // IK160 supplies only the physical board rotation; the translation is the
    // animation record's board through IK32.
    Frame board = physical_board;
    board[3] = transform_point(animation_to_world, animated_board[3]);
    for (std::size_t i = 0; i < 4; ++i) {
        const auto& status = statuses[i];
        auto& frame = frames[i];
        if (status.mode == Mode::disabled) continue;
        if (status.board_blend > 0.f) {
            frame.world = board_blend(frame.world, compose_affine(board, frame.board), status.board_blend);
            if (bindings[i].parent_part >= 0)
                frame.parent_world = board_blend(frame.parent_world, compose_affine(board, frame.parent_board), status.board_blend);
        }
        if (status.mode == Mode::external || status.mode == Mode::local) {
            if (status.external_blend >= 1.f) {
                frame.world = frame.external_world;
                frame.parent_world = frame.external_parent_world;
            } else {
                // The native stage also updates the retained parent frame for a
                // limb without a parent, including at zero weight.
                frame.world = interpolate_affine(frame.world, frame.external_world, status.external_blend);
                frame.parent_world = interpolate_affine(frame.parent_world, frame.external_parent_world, status.external_blend);
            }
        }
    }
}

// ==================================================================== contact.rs
struct FootContact {
    std::uint32_t query_state{}; // SkeletonIK3104: 0 pending, 1 previous query hit, 2 previous query missed
    V4 position{};
    float desired_offset{}, offset{};
};
struct ContactInput {
    std::uint32_t flags_2468{};
    std::int64_t contact_bone{};               // Processed2560 (GetBone -1 never equals a toe)
    std::array<std::int64_t, 2> foot_bones{};
    V4 hips_world_position{};
    // ==== skate3-phys ==== SkeletonIK DataIn mMostVerticalToeContactNormal (UpdateIKData from SkeletonCollision+1152)
    V4 toe_contact_normal{0.f, 1.f, 0.f, 0.f};
    Frame inverse_board = kIdentity, board = kIdentity;
    // Actual cached line tests Processed960 / 1008; they replace the retained
    // query only AFTER the previous query is consumed.
    std::array<std::optional<V4>, 2> current_contacts{};
};

namespace detail {
inline V4 contact_offset(const Frame& board, float offset) {
    V4 out{};
    for (std::size_t i = 0; i < 4; ++i) {
        const float x = board[0][i] * 0.f;
        const float y = std::fma(board[1][i], offset, x);
        out[i] = std::fma(board[2][i], 0.f, y);
    }
    return out;
}
inline void add_offset(LimbFrames& frame, const Frame& board, float offset) {
    const V4 delta = contact_offset(board, offset);
    for (std::size_t i = 0; i < 4; ++i) {
        frame.world[3][i] += delta[i];
        frame.parent_world[3][i] += delta[i];
    }
}
inline float limit_offset(float value) {
    const float minimum = bits(0xBDCCCCCDu), maximum = bits(0x3DCCCCCDu);
    const float lower = select(minimum - value, minimum, value);
    return select(maximum - lower, lower, maximum);
}
inline void approach_offset(FootContact& contact) {
    const float minimum = bits(0xBC75C28Fu), maximum = bits(0x3C75C28Fu);
    const float delta = contact.desired_offset - contact.offset;
    const float lower = select(minimum - delta, minimum, delta);
    contact.offset = select(maximum - lower, lower, maximum) + contact.offset;
}
// 82BF0558: both positions in inverse-board space; the .025 foot-surface adjustment.
inline float distance_to_contact(const FootContact& contact, const LimbFrames& frame, const Frame& board, const Frame& inverse) {
    const V4 local_contact = transform_point(inverse, contact.position);
    const V4 delta = contact_offset(board, contact.offset);
    V4 foot{};
    for (std::size_t i = 0; i < 4; ++i) foot[i] = frame.world[3][i] + delta[i];
    const V4 local_foot = transform_point(inverse, foot);
    return (local_foot[1] - bits(0x3CCCCCCDu)) - local_contact[1];
}
} // namespace detail

struct ContactState {
    std::array<FootContact, 2> feet{};
    bool support_failed{};             // 3184, persists until Reset
    bool support_failed_this_update{}; // 3185, cleared at each UpdateContact entry

    void update(const std::array<LimbStatus, 4>& statuses, std::array<LimbFrames, 4>& frames, const ContactInput& input) {
        using namespace detail;
        support_failed_this_update = false;
        const bool requires_support = (input.flags_2468 & 0x4200'0000u) != 0u;
        for (std::size_t foot = 0; foot < 2; ++foot) {
            auto& contact = feet[foot];
            auto& frame = frames[foot];
            bool failed = false;
            if (statuses[foot].mode == Mode::on_deck && input.contact_bone == input.foot_bones[foot]) {
                switch (contact.query_state) {
                case 1: {
                    const V4 local = transform_point(input.inverse_board, contact.position);
                    const float height = local[1] + bits(0x3DA8F5C3u);
                    if (height <= bits(0x3E99999Au)) {
                        contact.desired_offset = (input.flags_2468 & 0x0180'0000u) == 0u ? limit_offset(height) : 0.f;
                        approach_offset(contact);
                        const float distance = distance_to_contact(contact, frame, input.board, input.inverse_board);
                        // 82BEFFB4..FFCC: fix modest penetration immediately.
                        if (distance < 0.f && distance > bits(0xBE99999Au)) contact.offset -= distance;
                        add_offset(frame, input.board, contact.offset);
                        failed = requires_support && distance > bits(0x3CF5C28Fu) && contact.offset < bits(0xBC23D70Au);
                    } else {
                        contact.desired_offset = limit_offset(contact.desired_offset);
                        approach_offset(contact);
                        add_offset(frame, input.board, contact.offset);
                        // ==== skate3-phys ==== 82BEFC80 (RECOVERED): vspltw lane 1 of DataIn mMostVerticalToeContactNormal,
                        // vcmpgtfp against 0.7 -> TellAnimDontPushOrBrake / SkateboardDontPush (the Skate 2 port's Skate 3
                        // contact.rs). The Rust reference compared the hips' world Y, which is a height in metres.
                        failed = requires_support || input.toe_contact_normal[1] > bits(0x3F333333u);
                    }
                    break;
                }
                case 0:
                case 2:
                    contact.desired_offset = limit_offset(contact.desired_offset);
                    approach_offset(contact);
                    add_offset(frame, input.board, contact.offset);
                    failed = contact.query_state == 2 && requires_support;
                    break;
                default: break;
                }
                if (input.current_contacts[foot]) {
                    contact.position = *input.current_contacts[foot];
                    contact.query_state = 1;
                } else {
                    contact.query_state = 2;
                }
            } else {
                contact.query_state = 0;
                contact.desired_offset = 0.f;
                approach_offset(contact);
                add_offset(frame, input.board, contact.offset);
            }
            if (failed) {
                support_failed = true;
                support_failed_this_update = true;
            }
        }
    }
};

// =================================================================== two_bone.rs
enum class SolveResult { solved, extended, invalid };
struct AngleLimits {
    float minimum_degrees{}, maximum_degrees{};
};

namespace two_bone_detail {
inline constexpr std::uint32_t kEpsilon = 0x3A03126Fu;   // 830BD4B0 <- 821A0318
inline constexpr std::uint32_t kToDegrees = 0x42652EE1u; // 830BD390
inline constexpr std::uint32_t kToRadians = 0x3C8EFA35u; // 830BD360
// 830BD310 = 0 and 830BD430 = 1 (the lower bound is not minus one).
inline float clamp_native_cosine(float value) { return std::fmin(1.f, std::fmax(0.f, value)); }
inline float square_root(float squared) {
    const float inverse = inverse_length_squared(squared, 2);
    const float value = squared * inverse;
    return squared == 0.f ? 0.f : value;
}
inline V4 candidate(const V4& delta, float angle, float upper_length, const V4& root, const Frame& basis) {
    const auto [sine, cosine] = sin_cos(angle);
    const Frame rotation{{{cosine, sine, 0.f, cosine}, {-sine, cosine, 0.f, -sine}, {0.f, 0.f, 1.f, 0.f}, {0.f, 0.f, 0.f, 0.f}}};
    const V4 rotated = normalize(transform_point(rotation, delta));
    return transform_point(basis, scaled_add(rotated, upper_length, root));
}
} // namespace two_bone_detail

// Math::_TwoBoneIKSolve 8296F8C0: the reachable / recursive / invalid paths.
// Plane construction uses the native general inverse, not a rigid transpose.
inline SolveResult two_bone_solve(const V4& root, const V4& middle, const V4& end, V4& solved_middle, V4& target,
                                  const AngleLimits& limits, bool override_maximum_with_original, std::uint32_t recursion_budget) {
    using namespace two_bone_detail;
    const float epsilon = bits(kEpsilon);
    if (recursion_budget == 0) {
        target = end;
        solved_middle = middle;
        return SolveResult::invalid;
    }
    const V4 upper = subtract(middle, root), lower = subtract(end, middle);
    const float upper_length = length(upper), lower_length = length(lower);
    if (epsilon > upper_length || epsilon > lower_length) {
        solved_middle = middle;
        return SolveResult::invalid;
    }
    const V4 requested_delta = subtract(target, root);
    const V4 forward = normalize(subtract(end, root));
    const V4 normal = normalize(cross(upper, lower));
    const Frame original_basis{forward, cross(forward, normal), normal, root};
    const V4 target_forward = normalize(requested_delta);
    const V4 target_lateral = cross(target_forward, normal);
    const V4 target_normal = cross(target_lateral, target_forward);
    const Frame target_basis{target_forward, target_lateral, target_normal, root};
    const Frame original_inverse = inverse_affine(original_basis);
    const Frame target_inverse = inverse_affine(target_basis);
    // Each point transformed separately (the original origin's rounding kept).
    const V4 local_root = transform_point(original_inverse, root);
    const V4 local_middle = transform_point(original_inverse, middle);
    const V4 local_end = transform_point(original_inverse, end);
    const V4 local_target = transform_point(target_inverse, target);
    const V4 target_delta = subtract(local_target, local_root);
    const float planar_squared = std::fma(target_delta[0], target_delta[0], target_delta[1] * target_delta[1]);
    const float distance = square_root(planar_squared);
    const float upper_squared = upper_length * upper_length;
    const float lower_squared = lower_length * lower_length;
    const float twice_upper = 2.f * upper_length;
    const float twice_product = twice_upper * lower_length;
    const float sum_squared = upper_squared + lower_squared;
    const V4 negative_lower{-lower[0], -lower[1], -lower[2], -lower[3]};
    const float negative_length = -lower_length;
    const float original_angle = acos(reciprocal(upper_length * negative_length, 2) * dot3(upper, negative_lower)) * bits(kToDegrees);
    float maximum = limits.maximum_degrees;
    if (original_angle > maximum && override_maximum_with_original) maximum = original_angle;
    const float minimum_distance = square_root(sum_squared - twice_product * cos(limits.minimum_degrees * bits(kToRadians)));
    const float maximum_distance = square_root(sum_squared - twice_product * cos(maximum * bits(kToRadians)));
    if (minimum_distance > distance || distance > maximum_distance) {
        if (distance > upper_length + lower_length && maximum == 180.f) {
            const V4 direction = normalize(target_delta);
            const V4 middle_local = scaled_add(direction, upper_length, local_root);
            const V4 end_local = scaled_add(direction, lower_length, middle_local);
            solved_middle = transform_point(target_basis, middle_local);
            target = transform_point(target_basis, end_local);
            return SolveResult::extended;
        }
        const float clamped = distance > maximum_distance ? maximum_distance - epsilon : minimum_distance + epsilon;
        target = scaled_add(normalize(requested_delta), clamped, root);
        return two_bone_solve(root, middle, end, solved_middle, target, limits, override_maximum_with_original, recursion_budget - 1);
    }
    const float cosine = clamp_native_cosine(reciprocal(twice_product, 2) * (sum_squared - planar_squared));
    const float interior_angle = acos(cosine) * bits(kToDegrees);
    if (limits.minimum_degrees >= interior_angle) {
        target = scaled_add(normalize(requested_delta), minimum_distance + epsilon, root);
        return two_bone_solve(root, middle, end, solved_middle, target, limits, override_maximum_with_original, recursion_budget - 1);
    }
    float target_angle = acos(clamp_native_cosine(reciprocal(distance, 2) * target_delta[0]));
    if ((local_middle[1] < 0.f && local_target[1] > 0.f) || (local_middle[1] > 0.f && local_target[1] < 0.f)) target_angle *= -1.f;
    // The target heading is an addend inside this acos (vmaddfp 82970088).
    const float ratio = std::fma(reciprocal(twice_upper * distance, 2), (upper_squared + planar_squared) - lower_squared, target_angle);
    const float angle = acos(clamp_native_cosine(ratio));
    const V4 original_delta = subtract(local_end, local_root);
    const V4 positive = candidate(original_delta, angle, upper_length, local_root, target_basis);
    const V4 negative = candidate(original_delta, bits(0x40C90FDBu) - angle, upper_length, local_root, target_basis);
    solved_middle = local_end[1] > local_middle[1] ? negative : positive;
    return SolveResult::solved;
}

// ====================================================================== drive.rs
struct Geometry {
    std::array<int, 24> parents{};             // SkeletonData4704: nearest physical ancestor (-1 none)
    std::array<Frame, 24> inverse_part_frames{}; // SkeletonData1536: native cofactor inverse of the part frames

    // SkeletonData Init 82BD6C40: inverses built once from the PhysicsParamBoneData
    // frames, without assuming an orthogonal basis.
    static Geometry make(const std::array<int, 24>& parents, const std::array<Frame, 24>& part_frames) {
        for (std::size_t part = 0; part < 24; ++part) {
            std::array<bool, 24> visited{};
            visited[part] = true;
            for (int parent = parents[part]; parent >= 0; parent = parents[static_cast<std::size_t>(parent)]) {
                if (parent >= 24 || visited[static_cast<std::size_t>(parent)])
                    throw std::runtime_error("Invalid physical ancestor chain for IK part " + std::to_string(part));
                visited[static_cast<std::size_t>(parent)] = true;
            }
        }
        Geometry g;
        g.parents = parents;
        for (std::size_t i = 0; i < 24; ++i) g.inverse_part_frames[i] = inverse_affine(part_frames[i]);
        return g;
    }
    void validate_limbs(const std::array<LimbBinding, 4>& bindings) const {
        for (const auto& binding : bindings) {
            const std::size_t end = binding.parent_part >= 0 ? static_cast<std::size_t>(binding.parent_part) : binding.part;
            if (binding.part >= 24 || end >= 24 || parents[end] < 0 || parents[static_cast<std::size_t>(parents[end])] < 0)
                throw std::runtime_error("IK part " + std::to_string(end) + " has no two-bone physical ancestor chain");
        }
    }
};

namespace drive_detail {
// 82BD6? normalize with the 830BD350 (<- 82181A88) threshold on the length; no
// arbitrary fallback axis for a degenerate line.
inline V4 normalize_safe(const V4& value) {
    const float magnitude = length(value);
    const V4 normalized = normalize(value);
    return magnitude > bits(0x358637BDu) ? normalized : V4{};
}
inline std::optional<Frame> line_frame(const V4& start, const V4& end, const V4& normal) {
    const V4 line = subtract(end, start);
    const V4 across = cross(line, normal);
    const V4 third = cross(across, line);
    const V4 x = normalize_safe(across), z = normalize_safe(third), y = normalize_safe(line);
    const float product = (dot3(z, z) * dot3(x, x)) * dot3(y, y);
    // 830BD300 <- 821647E0, initializer 82F82690.
    if (product > bits(0x37800000u)) return Frame{x, y, z, start};
    return std::nullopt;
}
// 82BF1F20: two 82BF1D28 frames, target x rigidInverse(original).
inline std::optional<Frame> line_mapping(const V4& start, const V4& end, const V4& normal, const V4& new_start, const V4& new_end,
                                         const V4& new_normal) {
    const auto original = line_frame(start, end, normal);
    if (!original) return std::nullopt;
    const auto target = line_frame(new_start, new_end, new_normal);
    if (!target) return std::nullopt;
    return compose_affine(*target, inverse_rigid(*original));
}
// 82BD41B0: scalar division after the two-refinement length (not limit_length).
inline V4 clamp_point(const V4& point, const V4& origin, float maximum) {
    const V4 delta = subtract(point, origin);
    const float distance = length(delta);
    if (maximum >= distance) return point;
    const float scale = maximum / distance;
    return scaled_add(delta, scale, origin);
}
inline void add_translation(Frame& frame, const V4& offset) {
    for (std::size_t lane = 0; lane < 4; ++lane) frame[3][lane] += offset[lane];
}
// 82BF0FA8, from the original animation joint centres onto the mutable volume frames.
inline std::optional<V4> solve_drives(std::size_t end_part, const V4& offset, float maximum_distance, const Geometry& geometry,
                                      const std::array<Frame, 24>& original, std::array<Frame, 24>& drives, const AngleLimits& limits) {
    if (geometry.parents[end_part] < 0) return std::nullopt;
    const auto middle_part = static_cast<std::size_t>(geometry.parents[end_part]);
    if (geometry.parents[middle_part] < 0) return std::nullopt;
    const auto root_part = static_cast<std::size_t>(geometry.parents[middle_part]);
    const V4 root = original[root_part][3], middle = original[middle_part][3], end = original[end_part][3];
    V4 requested{};
    for (std::size_t i = 0; i < 4; ++i) requested[i] = end[i] + offset[i];
    V4 target = clamp_point(requested, root, maximum_distance);
    V4 solved_middle{};
    if (two_bone_solve(root, middle, end, solved_middle, target, limits, true, 2) == SolveResult::invalid) return std::nullopt;
    const V4 residual = subtract(target, requested);
    const V4 original_normal = cross(subtract(root, middle), subtract(end, middle));
    const V4 solved_normal = cross(subtract(root, solved_middle), subtract(target, solved_middle));
    V4 sum{};
    for (std::size_t i = 0; i < 4; ++i) sum[i] = original_normal[i] + solved_normal[i];
    const V4 normal = normalize_safe(sum);
    const auto middle_mapping = line_mapping(middle, end, normal, solved_middle, target, normal);
    if (!middle_mapping) return std::nullopt;
    const auto root_mapping = line_mapping(root, middle, normal, root, solved_middle, normal);
    if (!root_mapping) return std::nullopt;
    drives[root_part] = orthonormalize(compose_affine(*root_mapping, drives[root_part]));
    drives[middle_part] = orthonormalize(compose_affine(*middle_mapping, drives[middle_part]));
    return residual;
}
} // namespace drive_detail

// UpdateDriveFrames 82BF0198 and its solve / mapping chain.
inline std::array<bool, 4> update_drives(const std::array<LimbStatus, 4>& statuses, std::array<LimbFrames, 4>& frames,
                                         const std::array<LimbBinding, 4>& bindings, const Geometry& geometry,
                                         const std::array<Frame, 24>& original_animation, std::array<Frame, 24>& drives,
                                         const Frame& world_to_animation, const AngleLimits& limits) {
    using namespace drive_detail;
    std::array<bool, 4> updated{};
    for (std::size_t limb = 0; limb < 4; ++limb) {
        if (statuses[limb].mode == Mode::disabled) continue;
        const auto& binding = bindings[limb];
        const Frame target = compose_affine(world_to_animation, frames[limb].world);
        std::optional<Frame> parent_target;
        if (binding.parent_part >= 0) parent_target = compose_affine(world_to_animation, frames[limb].parent_world);
        const std::size_t driven = binding.parent_part >= 0 ? static_cast<std::size_t>(binding.parent_part) : binding.part;
        const Frame& driven_target = parent_target ? *parent_target : target;
        const V4 endpoint = transform_point(driven_target, geometry.inverse_part_frames[driven][3]);
        const V4 offset = subtract(endpoint, original_animation[driven][3]);
        // 82BF01DC..1F4: maximum root-to-target distances passed through f1
        // into 82BD41B0, not animation blend weights.
        const float maximum_distance = limb < 2 ? bits(0x3F4CCCCDu) : 1.f;
        if (const auto residual = solve_drives(driven, offset, maximum_distance, geometry, original_animation, drives, limits)) {
            drives[binding.part] = target;
            add_translation(drives[binding.part], *residual);
            // The same delta goes onto the retained world targets (82BF0458);
            // no extra rotation.
            add_translation(frames[limb].world, *residual);
            if (binding.parent_part >= 0) {
                const auto parent = static_cast<std::size_t>(binding.parent_part);
                drives[parent] = *parent_target;
                add_translation(drives[parent], *residual);
                add_translation(frames[limb].parent_world, *residual);
            }
            updated[limb] = true;
        }
    }
    return updated;
}

// ===================================================================== settings.rs
struct Settings {
    AngleLimits angle_limits;  // physics_animation/default layout 876 / 880 (82BF0FA8)
    BlendSettings blend;
    V4 post_ik_padding{}, contact_bounds{}, foot_on_deck_padding{}; // physics_skeletonik layout 0 / 48 / 64 / 80
    float wipeout_feet_offset{};
    // 82BED418 physicsdeck hashes EE1FD008 / 1DCB828B / 932190E7.
    float deck_half_width{}, deck_half_length{}, deck_total_half_length{};
    float deck_front_angle_degrees{}; // physicsdeck DeckFrontEndAngle (F9B732CA), authored degrees
};
// post_contact.rs SettingsPost.
struct SettingsPost {
    float minimum_board_up{}; // physics_animation/default layout 780 (PostIKMinYAxisVal)
    float wipeout_height{}, riding_height{}; // Global212 layout 412 / 416 (FeetRelativeHeight*)
};

// 82BED418 class F2BD493E -> physics_skeletonik/default; each vector keeps its
// authored fourth word.
inline Settings load_settings(const anim::StockCollections& d) {
    const auto vector = [&](const char* name) {
        const auto w = d.words<4>("physics_skeletonik", "default", name);
        return V4{bits(w[0]), bits(w[1]), bits(w[2]), bits(w[3])};
    };
    const auto scalar = [&](const char* name) { return d.real("physics_skeletonik", "default", name); };
    const float half_width = d.real("physicsdeck", "default", "DeckWidth") * 0.5f;
    const float half_length = d.real("physicsdeck", "default", "DeckMidLength") * 0.5f;
    Settings s;
    s.angle_limits = {d.real("physics_animation", "default", "IKMinAngle"), d.real("physics_animation", "default", "IKMaxAngle")};
    s.blend.hand_inner_padding = vector("IKOnPadding");
    s.blend.hand_outer_padding = vector("IKOffPadding");
    s.blend.external_blend_step = scalar("FeetIKMaxBlendDeltaOut");
    s.blend.board_blend_step = scalar("FeetIKMaxBlendDelta");
    s.post_ik_padding = vector("PostIKPadding");
    s.contact_bounds = vector("IKBoneOnDeckBBox");
    s.foot_on_deck_padding = vector("FootOnDeckPadding");
    s.wipeout_feet_offset = scalar("WipeoutFeetOffset");
    s.deck_half_width = half_width;
    s.deck_half_length = half_length;
    // FrontEndSize here; the deck collider's fan loop uses BackEndSize (distinct parameters).
    s.deck_total_half_length = d.real("physicsdeck", "default", "DeckFrontEndSize") + half_length;
    s.deck_front_angle_degrees = d.real("physicsdeck", "default", "DeckFrontEndAngle");
    return s;
}
inline SettingsPost load_post_settings(const anim::StockCollections& d) {
    return {d.real("physics_animation", "default", "PostIKMinYAxisVal"), d.real("animation", "default", "FeetRelativeHeightWipeout"),
            d.real("animation", "default", "FeetRelativeHeightOnDeck")};
}

// ==== hippy ==== SkeletonIK::FillPhysOut_FeetDeckInteraction 82BF22A0 (skate-core
// physics/foot_physical_output.rs FootPhysicalState::update), the PhysOut skeleton bytes +600 / +601
// that ProcessInput 82DB4D00..4D34 copies to Processed2480 bit 10 / bit 9 (read only by
// CalcSuggestedState's PhysicsGround -> LandingOnDeck branch 82D8B214..B238). Called every tick by
// Skeleton::FillPhysOut 82BE2140 after the post-physics IK. Each physical toe part (record part 15 / 19
// translation, 82BF2350 / 2364: physical record +2560 / +2816) in the physical record's board frame
// (part 0, record +1552: the transposed rotation and the -P.z, -P.y, -P.x translation, 82BF2318..23C8,
// 241C) is strictly inside the box (IK+3168 = DeckWidth / 2, 82165A10 = 0, IK+3176 = DeckFrontEndSize +
// DeckMidLength / 2; 82BED4F8..5A4) plus FootOnDeckPadding (settings layout 64; 82BF239C vaddfp);
// compares 82BF2484..2500 (fcmpu / bge: strict, NaN outside). The other outputs of 82BF22A0 (the local /
// world toe velocities, PhysOut skeleton 192..240, previous toes IK+3136 / 3152) feed audio only and are
// not ported. Returns {part 15 (+600, bit 10), part 19 (+601, bit 9)}.
inline std::array<bool, 2> feet_in_deck_box(const Settings& s, const std::array<Frame, 24>& record) {
    const Frame& board = record[0];
    Frame inverse{};
    for (std::size_t axis = 0; axis < 3; ++axis)
        for (std::size_t lane = 0; lane < 3; ++lane) inverse[axis][lane] = board[lane][axis];
    for (std::size_t lane = 0; lane < 4; ++lane) {
        const float z = -board[3][2] * inverse[2][lane];
        const float yz = std::fma(-board[3][1], inverse[1][lane], z);
        inverse[3][lane] = std::fma(-board[3][0], inverse[0][lane], yz);
    }
    const V4 bounds{s.deck_half_width + s.foot_on_deck_padding[0], 0.f + s.foot_on_deck_padding[1],
                    s.deck_total_half_length + s.foot_on_deck_padding[2], 0.f + s.foot_on_deck_padding[3]};
    std::array<bool, 2> within{};
    for (std::size_t foot = 0; foot < 2; ++foot) {
        const V4& toe = record[foot == 0 ? 15 : 19][3];
        V4 p{};
        for (std::size_t lane = 0; lane < 4; ++lane) {
            const float x = std::fma(inverse[0][lane], toe[0], inverse[3][lane]);
            const float xy = std::fma(inverse[1][lane], toe[1], x);
            p[lane] = std::fma(inverse[2][lane], toe[2], xy);
        }
        within[foot] = std::fabs(p[0]) < bounds[0] && std::fabs(p[1]) < bounds[1] && std::fabs(p[2]) < bounds[2];
    }
    return within;
}

// ======================================================================= state.rs
struct UpdateInput {
    std::uint32_t flags_2468{}, flags_2472{}, flags_2480{};
    Frame animation_to_world = kIdentity, world_to_animation = kIdentity; // DataIn32 / 96 (Skeleton root)
    Frame physical_board = kIdentity;                                     // DataIn160 <- Skeleton12496
    Frame contact_board = kIdentity, inverse_contact_board = kIdentity;   // DataIn352 <- Skeleton12304
    const std::array<Frame, 24>* animation{};          // animation record: volume frames after board offset
    const std::array<Frame, 24>* original_animation{}; // ProcessData14160: selected globals before volume composition
    std::array<Frame, 4> targets{};                    // board-parented targets after their type-5 volume composition
    V4 hips_world_position{};
    V4 toe_contact_normal{0.f, 1.f, 0.f, 0.f};          // ==== skate3-phys ==== DataIn most vertical toe normal
    std::int64_t contact_bone{};
    std::array<std::int64_t, 2> foot_bones{};
    std::array<std::optional<V4>, 2> current_contacts{};
};

struct FootIkState {
    std::array<LimbStatus, 4> limbs{};
    std::array<LimbFrames, 4> frames{};
    std::array<ExternalTarget, 4> external_targets{};
    ContactState contacts{};
    // Hands corrected against the deck on the preceding solved tick.
    std::array<bool, 2> landing_grab{};
    bool feet_enabled = true; // 82BED780 enables the feet

    // Ground::Enter writes (*(Skeleton+16432))+464 directly.
    void enable_feet(bool enabled) { feet_enabled = enabled; }
    // Ground collision handling can also set the per-update 3185 flag.
    void mark_support_failed_this_update() { contacts.support_failed_this_update = true; }

    // `drives` is Skeleton12624 consumed by SkeletonDrives; the original
    // animation and the volume record stay separate.
    std::array<bool, 4> update(const UpdateInput& input, const Geometry& geometry, const Settings& settings,
                               std::array<Frame, 24>& drives) {
        const auto& animation = *input.animation;
        for (std::size_t limb = 0; limb < 4; ++limb) frames[limb].target = input.targets[limb];
        update_modes(limbs, feet_enabled, input.flags_2472);
        update_blends(limbs, settings.deck_half_width, settings.deck_total_half_length, input.flags_2480, settings.blend);
        const Frame inverse_animation_board = inverse_rigid(animation[0]);
        for (std::size_t limb = 0; limb < 4; ++limb) {
            frames[limb].within_contact_bounds = false;
            if (limbs[limb].mode == Mode::external || limbs[limb].mode == Mode::local)
                update_external(external_targets[limb], limbs[limb], frames[limb], kLimbs[limb], animation, input.animation_to_world,
                                input.world_to_animation);
            prepare_animation_target(limbs[limb], frames[limb], kLimbs[limb], animation, input.animation_to_world,
                                     inverse_animation_board, settings.contact_bounds);
        }
        update_blend(limbs, frames, kLimbs, input.physical_board, input.animation_to_world, animation[0]);
        ContactInput contact;
        contact.flags_2468 = input.flags_2468;
        contact.contact_bone = input.contact_bone;
        contact.foot_bones = input.foot_bones;
        contact.hips_world_position = input.hips_world_position;
        contact.toe_contact_normal = input.toe_contact_normal;
        contact.inverse_board = input.inverse_contact_board;
        contact.board = input.contact_board;
        contact.current_contacts = input.current_contacts;
        contacts.update(limbs, frames, contact);
        return update_drives(limbs, frames, kLimbs, geometry, *input.original_animation, drives, input.world_to_animation,
                             settings.angle_limits);
    }
};

// ============================================================= physical_solve.rs
// The physical skeleton record the post-physics pass reads and writes. A write
// is Skeleton::SetPartTransform 82BE2A38: the live part is moved to the frame
// (82BD4318) and the record keeps the ORIGINAL requested frame; the caller
// applies `written` parts to its live bodies afterwards (only the final frame
// matters: the setter derives the pose from the requested frame alone and
// solved velocities survive).
struct PhysicalPose {
    std::array<Frame, 24> pose{};
    std::array<bool, 24> written{};
    std::array<bool, 2> out_of_reach{}; // HOST: a planted foot whose deck target SolvePhysical rejected (planted_feet_for_drawing)
    void set_part_transform(std::size_t part, const Frame& frame) {
        pose[part] = frame;
        written[part] = true;
    }
};

// SolvePhysical 82BF1480: physical joint centres, not drive targets.
inline bool solve_physical(PhysicalPose& body, const Geometry& geometry, std::size_t end_part, const V4& offset) {
    using namespace drive_detail;
    if (geometry.parents[end_part] < 0) return false;
    const auto middle_part = static_cast<std::size_t>(geometry.parents[end_part]);
    if (geometry.parents[middle_part] < 0) return false;
    const auto root_part = static_cast<std::size_t>(geometry.parents[middle_part]);
    const auto point = [&](std::size_t part) { return transform_point(body.pose[part], geometry.inverse_part_frames[part][3]); };
    const V4 root = point(root_part), middle = point(middle_part), end = point(end_part);
    V4 target{};
    for (std::size_t i = 0; i < 4; ++i) target[i] = end[i] + offset[i];
    V4 solved_middle{};
    // Literal 0 and 180, no original-angle override and recursion budget 1;
    // the extended and invalid paths both reject.
    if (two_bone_solve(root, middle, end, solved_middle, target, AngleLimits{0.f, 180.f}, false, 1) != SolveResult::solved) return false;
    const V4 original_normal = cross(subtract(root, middle), subtract(end, middle));
    const V4 solved_normal = cross(subtract(root, solved_middle), subtract(target, solved_middle));
    V4 sum{};
    for (std::size_t i = 0; i < 4; ++i) sum[i] = original_normal[i] + solved_normal[i];
    const V4 normal = normalize_safe(sum);
    const auto middle_map = line_mapping(middle, end, normal, solved_middle, target, normal);
    if (!middle_map) return false;
    const auto root_map = line_mapping(root, middle, normal, root, solved_middle, normal);
    if (!root_map) return false;
    const Frame middle_frame = compose_affine(*middle_map, body.pose[middle_part]);
    const Frame root_frame = compose_affine(*root_map, body.pose[root_part]);
    // No extra orthonormalization before the setter (unlike pre-physics drives).
    body.set_part_transform(middle_part, middle_frame);
    body.set_part_transform(root_part, root_frame);
    return true;
}

// =============================================================== post_contact.rs
namespace post_contact_detail {
// Scalar constructor path through 8252D980; argument clamped to [.01, 1.5607964],
// coefficients 822FE3C0..E0.
inline float tangent(float angle) {
    const float quadrant = std::nearbyint(angle * bits(0x3F22F983u));
    float reduced = std::fma(-quadrant, bits(0x3FC90FDBu), angle);
    reduced = std::fma(-quadrant, bits(0x2E85A309u), reduced);
    const float squared = reduced * reduced;
    float denominator = std::fma(squared, bits(0x3505BBA8u), bits(0xB9A37B25u));
    denominator = std::fma(squared, denominator, bits(0x3CD23CF5u));
    denominator = std::fma(squared, denominator, bits(0xBEEEF582u));
    denominator = std::fma(squared, denominator, 1.f);
    float numerator = std::fma(squared, bits(0xB795D5B9u), bits(0x3B607415u));
    numerator = std::fma(squared, numerator, bits(0xBE0895AFu));
    numerator = std::fma(reduced, squared * numerator, reduced);
    // vcmpbfp's two high result bits select the corresponding sign/exponent bits.
    const float bound = bits(0x39800000u);
    const std::uint32_t mask = (reduced > bound ? 0x8000'0000u : 0u) | (reduced < -bound ? 0x4000'0000u : 0u);
    const auto word = [](float v) { return std::bit_cast<std::uint32_t>(v); };
    denominator = bits((word(denominator) & ~mask) | (word(1.f) & mask));
    numerator = bits((word(numerator) & ~mask) | (word(reduced) & mask));
    if ((static_cast<std::int32_t>(std::fabs(quadrant)) & 1) == 0) return numerator * reciprocal(denominator, 2);
    return denominator * reciprocal(-numerator, 2);
}
} // namespace post_contact_detail

// CheckFootAgainstBoard 82BF0D70, including the raised deck ends.
inline std::optional<V4> post_contact_target(const Frame& board, const V4& foot, const V4& adjacent, const V4& animated_board_position,
                                             bool wipeout, const Settings& settings, const SettingsPost& post) {
    const Frame inverse = inverse_rigid(board);
    const V4 local_foot = transform_point(inverse, foot);
    const V4 local_adjacent = transform_point(inverse, adjacent);
    V4 midpoint{};
    for (std::size_t i = 0; i < 4; ++i) midpoint[i] = (local_foot[i] + local_adjacent[i]) * 0.5f;
    // vrlimi mask 4 keeps the foot's Y; X / Z test both foot and midpoint.
    midpoint[1] = local_foot[1];
    const float x = std::fmin(std::fabs(local_foot[0]), std::fabs(midpoint[0]));
    const float z = std::fmin(std::fabs(local_foot[2]), std::fabs(midpoint[2]));
    if (x >= settings.deck_half_width + settings.post_ik_padding[0] || z >= settings.deck_total_half_length + settings.post_ik_padding[2])
        return std::nullopt;
    float height = wipeout ? post.wipeout_height : post.riding_height;
    if (z > settings.deck_half_length) {
        float distance = z - settings.deck_half_length;
        const float end = settings.deck_total_half_length - settings.deck_half_length;
        distance = end - distance >= 0.f ? distance : end;
        // Constructor 82BED418 caches tan(clamp(authored degrees * .01745...)).
        float angle = settings.deck_front_angle_degrees * bits(0x3C8EFA35u);
        angle = 0.01f - angle >= 0.f ? 0.01f : angle;
        const float maximum = bits(0x3FC7C82Du);
        angle = maximum - angle >= 0.f ? angle : maximum;
        height = std::fma(distance, post_contact_detail::tangent(angle), height);
    }
    if (midpoint[1] >= height || midpoint[1] <= height - bits(0x3E99999Au)) return std::nullopt;
    V4 result = animated_board_position;
    result[1] = height;
    return transform_point(board, result);
}

// =============================================================== post_physics.rs
struct PostPhysicsInput {
    std::uint32_t state_id{}, category_id{};
    bool board_body_flag_868{}; // actual BoardBody868 (state 200 / 201 hand / foot gates)
    bool wipeout{};
    std::uint32_t flags_2468{}, flags_2484{};
    float value_2664{};         // Processed2664, read only when 2468 bit 18 is set
    std::uint32_t state_2520{}; // Processed2520, read only when 2468 bit 18 is set
    Frame world_to_animation = kIdentity;
    Frame board = kIdentity;    // actual board GetPartTransform (wobble-adjusted record when sampled)
};

namespace post_physics_detail {
inline void feet(FootIkState& state, PhysicalPose& body, const Geometry& geometry, const Settings& settings, const SettingsPost& post,
                 const PostPhysicsInput& input, std::array<bool, 4>& updated) {
    Frame effective_board = input.board;
    if ((input.flags_2484 & (1u << 21)) != 0u) {
        for (auto& v : effective_board[0]) v = v * -1.f;
        for (auto& v : effective_board[1]) v = v * -1.f;
    }
    const V4 up = effective_board[1];
    float up_y = up[0] * input.world_to_animation[0][1];
    up_y = std::fma(up[1], input.world_to_animation[1][1], up_y);
    up_y = std::fma(up[2], input.world_to_animation[2][1], up_y);
    const bool constrained = (input.flags_2468 & (1u << 18)) != 0u;
    if ((input.flags_2484 & (1u << 20)) != 0u || post.minimum_board_up > up_y || (constrained && input.value_2664 > bits(0x3D23D70Au)) ||
        (constrained && input.state_2520 == 500u))
        return;
    for (std::size_t limb = 0; limb < 2; ++limb) {
        const auto& binding = kLimbs[limb];
        const auto adjacent = static_cast<std::size_t>(binding.parent_part);
        auto& frames = state.frames[limb];
        if (frames.within_contact_bounds && !input.wipeout) {
            frames.world = compose_affine(input.board, frames.board);
            frames.parent_world = compose_affine(input.board, frames.parent_board);
            const V4 offset = subtract(frames.parent_world[3], body.pose[adjacent][3]);
            if (solve_physical(body, geometry, adjacent, offset)) {
                body.set_part_transform(binding.part, frames.world);
                body.set_part_transform(adjacent, frames.parent_world);
                updated[limb] = true;
            } else body.out_of_reach[limb] = true;
        } else if (!state.limbs[limb].external_target_set) {
            Frame foot = body.pose[binding.part];
            if (dot3(foot[1], up) <= 0.f) continue;
            const auto target = post_contact_target(effective_board, foot[3], body.pose[adjacent][3], state.limbs[limb].part_position,
                                                    input.wipeout, settings, post);
            if (!target) continue;
            const float distance = dot3(up, subtract(*target, foot[3]));
            const V4 offset{up[0] * distance, up[1] * distance, up[2] * distance, up[3] * distance};
            if (solve_physical(body, geometry, adjacent, offset)) {
                foot[3] = *target;
                body.set_part_transform(binding.part, foot);
                Frame adjacent_frame = body.pose[adjacent];
                for (std::size_t lane = 0; lane < 4; ++lane) adjacent_frame[3][lane] += offset[lane];
                body.set_part_transform(adjacent, adjacent_frame);
                updated[limb] = true;
            }
        }
    }
}
} // namespace post_physics_detail

// PostWipeoutCheck's feet 82BF0680, hands 82BF0C28 and external 82BEDC10.
inline std::array<bool, 4> post_physics_update(FootIkState& state, PhysicalPose& body, const Geometry& geometry,
                                               const Settings& settings, const SettingsPost& post, const PostPhysicsInput& input) {
    std::array<bool, 4> updated{};
    if (input.state_id != 702u) {
        const bool airborne = input.state_id == 200u || input.state_id == 201u;
        if ((!airborne || input.board_body_flag_868) && input.category_id != 500u)
            post_physics_detail::feet(state, body, geometry, settings, post, input, updated);
        const bool landing = (input.state_id == 100u || input.state_id == 103u) &&
                             input.board_body_flag_868 && !input.wipeout;
        for (std::size_t limb = 2; limb < 4; ++limb) {
            const auto& status = state.limbs[limb];
            auto& frames = state.frames[limb];
            const bool carry_grab = landing && state.landing_grab[limb - 2] &&
                                    status.mode == Mode::on_deck && status.board_blend > 0.f;
            const bool air_contact = airborne && input.board_body_flag_868 && frames.within_contact_bounds;
            if (!air_contact && !carry_grab) continue;

            const std::size_t part = kLimbs[limb].part;
            const Frame deck_target = compose_affine(input.board, frames.board);
            // A hard landing can put the full grip target outside the arm's reach.
            // Keep the existing release weight and try smaller corrections on touchdown.
            float weight = carry_grab ? status.board_blend : 1.f;
            const unsigned attempts = carry_grab ? 6u : 1u;
            for (unsigned attempt = 0; attempt < attempts; ++attempt, weight *= 0.5f) {
                const Frame target = carry_grab ? board_blend(body.pose[part], deck_target, weight) : deck_target;
                const V4 offset = subtract(target[3], body.pose[part][3]);
                if (!solve_physical(body, geometry, part, offset)) continue;
                frames.world = target;
                body.set_part_transform(part, target);
                updated[limb] = true;
                break;
            }
        }
    }
    state.landing_grab = {updated[2], updated[3]};
    // The external-target pass always runs, including state 702.
    for (std::size_t limb = 0; limb < 2; ++limb) {
        if (state.limbs[limb].external_blend <= 0.f) continue;
        const auto& binding = kLimbs[limb];
        const auto adjacent = static_cast<std::size_t>(binding.parent_part);
        const V4 offset = subtract(state.frames[limb].parent_world[3], body.pose[adjacent][3]);
        if (solve_physical(body, geometry, adjacent, offset)) {
            body.set_part_transform(binding.part, state.frames[limb].world);
            body.set_part_transform(adjacent, state.frames[limb].parent_world);
            updated[limb] = true;
            body.out_of_reach[limb] = false;
        }
    }
    for (std::size_t limb = 0; limb < 4; ++limb) {
        state.external_targets[limb].normal_set = false;
        state.limbs[limb].external_target_set = false;
        state.limbs[limb].local_target_set = false;
    }
    return updated;
}

// HOST, drawing only (research/FOOT_FLOAT.md): SolvePhysical moves a planted foot onto the deck only when the leg reaches; a leg a
// few mm short leaves the foot hovering (TU3 does the same). This is the pose to DRAW for such a tick: the body moved by the least
// that lets the leg reach (none at the edge of its reach, so it joins TU3's own correction without a step), both feet where they
// belong, the legs solved by TU3's own solve. nullopt: nothing to change, or no such pose. The physics pose is not touched.
struct DrawnFeet {
    std::array<Frame, 24> pose{};
    V4 moved{}; // the body's move
};
inline std::optional<DrawnFeet> planted_feet_for_drawing(const FootIkState& state, const PhysicalPose& body, const Geometry& geometry) {
    if (!body.out_of_reach[0] && !body.out_of_reach[1]) return std::nullopt;
    struct Leg {
        V4 hip{}, ankle{};  // the ankle where the foot belongs
        float reach{};
        Frame toe{}, foot{};
    };
    std::array<Leg, 2> legs{};
    for (std::size_t limb = 0; limb < 2; ++limb) {
        const auto toe = kLimbs[limb].part, foot = static_cast<std::size_t>(kLimbs[limb].parent_part);
        const auto knee = static_cast<std::size_t>(geometry.parents[foot]), hip = static_cast<std::size_t>(geometry.parents[knee]);
        const auto point = [&](std::size_t part) { return transform_point(body.pose[part], geometry.inverse_part_frames[part][3]); };
        auto& leg = legs[limb];
        const bool planted = body.out_of_reach[limb];
        leg.toe = planted ? state.frames[limb].world : body.pose[toe];
        leg.foot = planted ? state.frames[limb].parent_world : body.pose[foot];
        const V4 ankle = point(foot), offset = subtract(leg.foot[3], body.pose[foot][3]);
        leg.hip = point(hip);
        leg.ankle = scaled_add(offset, 1.f, ankle);
        // the solver's own epsilon inside the straight leg (8296F8C0 backs off by it too)
        leg.reach = length(subtract(point(knee), leg.hip)) + length(subtract(ankle, point(knee))) - bits(two_bone_detail::kEpsilon);
        // a leg TU3 left straighter than that stays as it is
        if (!planted) leg.reach = std::fmax(leg.reach, length(subtract(leg.ankle, leg.hip)));
    }
    // The least move: onto each leg's reach in turn until both hold (one pass when one leg is short).
    V4 moved{};
    bool reached = false;
    for (unsigned pass = 0; pass < 32 && !reached; ++pass) {
        reached = true;
        for (const auto& leg : legs) {
            const V4 to_ankle = subtract(leg.ankle, scaled_add(moved, 1.f, leg.hip));
            const float distance = length(to_ankle);
            if (distance <= leg.reach + 1e-5f) continue;
            moved = scaled_add(to_ankle, (distance - leg.reach) / distance, moved);
            reached = false;
        }
    }
    if (!reached) return std::nullopt;
    moved[3] = 0.f;
    PhysicalPose drawn = body;
    for (std::size_t part = 1; part < 24; ++part)
        for (std::size_t lane = 0; lane < 3; ++lane) drawn.pose[part][3][lane] += moved[lane];
    for (std::size_t limb = 0; limb < 2; ++limb) {
        const auto toe = kLimbs[limb].part, foot = static_cast<std::size_t>(kLimbs[limb].parent_part);
        if (!solve_physical(drawn, geometry, foot, subtract(legs[limb].foot[3], drawn.pose[foot][3]))) return std::nullopt;
        drawn.pose[toe] = legs[limb].toe;
        drawn.pose[foot] = legs[limb].foot;
    }
    return DrawnFeet{drawn.pose, moved};
}

// ======================================================= skate-game physics/foot_ik.rs
// The production skeleton's IK owner: authored physics volumes and the real
// reparented animation targets.
struct FootIk {
    FootIkState state;
    Geometry geometry;
    Settings settings;
    SettingsPost post_settings;
    std::array<std::size_t, 24> bone_indices{};
    std::array<std::size_t, 4> target_bones{}; // 82BED688: {Left,Right}ToeBase_Reparented, {Left,Right}Hand_Reparented
    std::array<Frame, 24> physics_frames{};    // forward PhysicsParamBoneData frames

    // `parents`: the animation hierarchy (-1 root); `part_bones` / `part_frames`:
    // per physical part its hierarchy bone and forward physics frame.
    static FootIk load(const anim::StockCollections& data, std::span<const std::string> bone_names,
                       std::span<const std::int32_t> parents, const std::array<std::size_t, 24>& part_bones,
                       const std::array<Frame, 24>& part_frames) {
        // 82BD3720 walks parents until a represented physical part; intermediate
        // hierarchy bones do not become phantom physical joints.
        std::array<int, 24> part_parents{};
        part_parents.fill(-1);
        for (std::size_t part = 0; part < 24; ++part) {
            if (part_bones[part] >= parents.size()) throw std::runtime_error("IK bone exceeds stock hierarchy");
            std::int32_t ancestor = parents[part_bones[part]];
            std::vector<bool> visited(parents.size(), false);
            while (ancestor >= 0) {
                const auto index = static_cast<std::size_t>(ancestor);
                if (index >= visited.size() || visited[index])
                    throw std::runtime_error("Invalid stock IK hierarchy ancestor for part " + std::to_string(part));
                visited[index] = true;
                const auto found = std::find(part_bones.begin(), part_bones.end(), index);
                if (found != part_bones.end()) {
                    part_parents[part] = static_cast<int>(found - part_bones.begin());
                    break;
                }
                ancestor = parents[index];
            }
        }
        FootIk ik;
        ik.geometry = Geometry::make(part_parents, part_frames);
        ik.geometry.validate_limbs(kLimbs);
        ik.settings = load_settings(data);
        ik.post_settings = load_post_settings(data);
        ik.bone_indices = part_bones;
        ik.physics_frames = part_frames;
        const auto lower = [](std::string s) {
            for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return s;
        };
        const char* names[4] = {"LeftToeBase_Reparented", "RightToeBase_Reparented", "LeftHand_Reparented", "RightHand_Reparented"};
        for (std::size_t i = 0; i < 4; ++i) {
            const auto wanted = lower(names[i]);
            const auto it = std::find_if(bone_names.begin(), bone_names.end(), [&](const std::string& n) { return lower(n) == wanted; });
            if (it == bone_names.end()) throw std::runtime_error(std::string("Stock physics bone ") + names[i] + " is absent from the animation hierarchy");
            ik.target_bones[i] = static_cast<std::size_t>(it - bone_names.begin());
        }
        return ik;
    }

    void enable_feet(bool enabled) { state.enable_feet(enabled); }

    // ProcessData's IK targets (AnimatedSkeleton::process_pose): each reparented
    // target bone's global times the forward frame of parts 15 / 19 / 3 / 7.
    template <class Globals>
    std::array<Frame, 4> animation_targets(const Globals& globals) const {
        constexpr std::array<std::size_t, 4> parts{15, 19, 3, 7};
        std::array<Frame, 4> targets{};
        for (std::size_t t = 0; t < 4; ++t) {
            if (target_bones[t] >= globals.size()) throw std::runtime_error("Missing animation IK target bone");
            targets[t] = compose_affine(globals[target_bones[t]], physics_frames[parts[t]]);
        }
        return targets;
    }

    // Skeleton Fill 82BE1D98..1E00: each physical toe frame applied to the
    // adjacent authored inverse-part translation, not its volume COM. Returns
    // {right toe, left toe}.
    std::array<V4, 2> physical_toe_positions(const std::array<Frame, 24>& record) const {
        return {transform_point(record[19], geometry.inverse_part_frames[20][3]),
                transform_point(record[15], geometry.inverse_part_frames[16][3])};
    }

    // Physical observations from the processed state and the body owner.
    struct PhysicalInput {
        std::uint32_t state_id{}, flags_2468{}, flags_2472{}, flags_2480{};
        std::int64_t contact_bone{};
        Frame physical_board = kIdentity; // Skeleton12496 from the current board-update branch
        V4 hips_world_position{};         // body skeleton hips (DataIn416)
        V4 toe_contact_normal{0.f, 1.f, 0.f, 0.f}; // ==== skate3-phys ==== SkeletonCollision+1152 (kept through 702)
        std::array<std::optional<V4>, 2> current_contacts{}; // processed foot queries 960 / 1008
    };

    // `animation`: the record's mapped volume frames; `globals`: the animation
    // hierarchy globals; `targets`: animation_targets(globals) after the board
    // offset. Returns the drive frames (DriveOutput.frames).
    template <class Globals>
    std::array<Frame, 24> update(const std::array<Frame, 24>& animation, const Globals& globals, const std::array<Frame, 4>& targets,
                                 const SkeletonRootFrames& roots, const PhysicalInput& input) {
        std::array<Frame, 24> drives = animation;
        // GeneralUpdate skips every IK stage for 702 but still submits the mapped
        // animation drives; histories survive the skipped update.
        if (input.state_id == 702u) return drives;
        std::array<Frame, 24> originals = animation;
        for (std::size_t part = 0; part < 24; ++part) {
            if (bone_indices[part] >= globals.size()) throw std::runtime_error("IK original joint is absent from the current pose");
            originals[part] = globals[bone_indices[part]];
        }
        // UpdateIKData's 503 branch uses the animated board in world space for
        // both board inputs; every other state consumes distinct caches.
        const Frame animated_world = compose_affine(roots.animation_to_world, animation[0]);
        UpdateInput in;
        in.flags_2468 = input.flags_2468;
        in.flags_2472 = input.flags_2472;
        in.flags_2480 = input.flags_2480;
        in.animation_to_world = roots.animation_to_world;
        in.world_to_animation = roots.world_to_animation;
        if (input.state_id == 503u) {
            in.physical_board = in.contact_board = animated_world;
            in.inverse_contact_board = inverse_rigid(animated_world);
        } else {
            in.physical_board = input.physical_board;
            in.contact_board = roots.board;
            in.inverse_contact_board = roots.inverse_board;
        }
        in.animation = &animation;
        in.original_animation = &originals;
        in.targets = targets;
        in.hips_world_position = input.hips_world_position;
        in.toe_contact_normal = input.toe_contact_normal;
        in.contact_bone = input.contact_bone;
        in.foot_bones = {static_cast<std::int64_t>(bone_indices[15]), static_cast<std::int64_t>(bone_indices[19])};
        in.current_contacts = input.current_contacts;
        state.update(in, geometry, settings, drives);
        return drives;
    }

    // After the native post-physics record / COM publication and board wobble,
    // before the skeleton output publish replaces the final pose buffers.
    std::array<bool, 4> post_physics(PhysicalPose& body, const PostPhysicsInput& input) {
        return post_physics_update(state, body, geometry, settings, post_settings, input);
    }
};

// skate-game physics/foot_ik_queries.rs StartSkeletonLineTests 82DB63C0: the
// radius-bearing trajectory tests from the physical toes (parts 15 / 19),
// raised 0x3EA8F5C3 and swept by (0, -1.5, 0) - raised over one second
// (radius 0x3CF5C28F, no gravity: one segment). The subtraction is kept
// separate (not a rounded -1.83 literal).
struct FootQuery {
    V4 start{}, end{};
    float radius{};
};
inline std::array<FootQuery, 2> foot_queries(const std::array<Frame, 24>& physical) {
    const V4 raised{0.f, bits(0x3EA8F5C3u), 0.f, 0.f}, lowered{0.f, -1.5f, 0.f, 0.f};
    V4 velocity{};
    for (std::size_t lane = 0; lane < 4; ++lane) velocity[lane] = lowered[lane] - raised[lane];
    std::array<FootQuery, 2> out{};
    const std::array<std::size_t, 2> parts{15, 19};
    for (std::size_t foot = 0; foot < 2; ++foot) {
        for (std::size_t lane = 0; lane < 4; ++lane) out[foot].start[lane] = physical[parts[foot]][3][lane] + raised[lane];
        // TrajectoryQuery::evaluate(1.0) with zero gravity: position + velocity x 1.
        for (std::size_t lane = 0; lane < 4; ++lane) out[foot].end[lane] = std::fma(velocity[lane], 1.f, out[foot].start[lane]);
        out[foot].radius = bits(0x3CF5C28Fu);
    }
    return out;
}

} // namespace skate3::viewer::reference::foot_ik
