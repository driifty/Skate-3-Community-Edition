#pragma once
// Board physics-to-animation blend for the deck viewer, ported from the Rust
// reference (read only), same arithmetic policy as riding_reference.hpp:
//   BoardAnimation   skate-core physics/board_animation.rs (error capture
//                    82C04368, blend 82C041C0; Board240 / 288)
//   quaternion_from_basis  skate-core physics/drive_frames.rs retail_quaternion_from_basis
//   basis_from_quaternion  skate-core physics/constraint_frames.rs basis (sqrt 2 kernel)
// Every PhysicsGround tick captures the rotation from the animated board target
// to the actual deck; when an animated state (GroundAnimation, PhysicsAir,
// KnownAir) drives the board, the hook target is the animated target rotated by
// that error, slerped toward identity by PhysToAnimSlow/Fast (physics_airstates)
// until the curve reaches 0x3F733333, so the board does not snap.
#include "skeleton_root.hpp"
#include "skate3/anim/input/native_math.hpp"

namespace skate3::viewer::reference {

inline float dot4(const V4& a, const V4& b) { return dot3(a, b) + a[3] * b[3]; }
// constraint_frames.rs reciprocal / reciprocal_sqrt and drive_frames.rs
// refined_reciprocal_square_root: two refinements of the host estimates.
inline float refined_reciprocal(float value) {
    float r = anim::input::reciprocal_estimate(value);
    for (int i = 0; i < 2; ++i) r = std::fma(r, std::fma(-r, value, 1.f), r);
    return r;
}
inline float refined_reciprocal_sqrt(float value) {
    float r = anim::input::reciprocal_square_root_estimate(value);
    for (int i = 0; i < 2; ++i) {
        const float squared = r * r, half = r * 0.5f;
        r = std::fma(half, std::fma(-value, squared, 1.f), r);
    }
    return r;
}
// retail_quaternion_from_basis (x, y, z, w) of a frame's basis columns.
inline V4 quaternion_from_basis(const Frame& m) {
    const float m00 = m[0][0], m01 = m[1][0], m02 = m[2][0];
    const float m10 = m[0][1], m11 = m[1][1], m12 = m[2][1];
    const float m20 = m[0][2], m21 = m[1][2], m22 = m[2][2];
    const auto candidate = [](float sum, V4 companion, std::size_t dominant) {
        const float inverse_root = refined_reciprocal_sqrt(sum);
        const float half_inverse_root = inverse_root * 0.5f, half_root = (sum * inverse_root) * 0.5f;
        for (auto& v : companion) v *= half_inverse_root;
        companion[dominant] = half_root;
        return companion;
    };
    const float trace = (m00 + m11) + m22;
    if (trace > 0.f) return candidate((m00 + m11) + (m22 + 1.f), {m21 - m12, m02 - m20, m10 - m01, 0.f}, 3);
    if (m00 > m11 && m00 > m22) return candidate((m00 - m11) + ((0.f - m22) + 1.f), {0.f, m01 + m10, m02 + m20, m21 - m12}, 0);
    if (m11 > m22) return candidate(((0.f - m00) + m11) + ((0.f - m22) + 1.f), {m01 + m10, 0.f, m12 + m21, m02 - m20}, 1);
    return candidate(((0.f - m00) - m11) + (m22 + 1.f), {m02 + m20, m12 + m21, 0.f, m10 - m01}, 2);
}
// constraint_frames.rs basis: columns of the rotation (sqrt 2 kernel, no normalisation).
inline Frame basis_from_quaternion(const V4& q) {
    const float root_two = bits(0x3FB504F3u);
    const float x = q[0] * root_two, y = q[1] * root_two, z = q[2] * root_two, w = q[3] * root_two;
    const float dx = std::fma(-x, x, 0.5f), dy = std::fma(-y, y, 0.5f), dz = std::fma(-z, z, 0.5f);
    const float xy = x * y, yz = y * z, zx = z * x, wz = w * z, wx = w * x, wy = w * y;
    Frame f = kIdentity;
    f[0] = {dy + dz, xy + wz, zx - wy, 0.f};
    f[1] = {xy - wz, dz + dx, yz + wx, 0.f};
    f[2] = {zx + wy, yz - wx, dx + dy, 0.f};
    return f;
}

struct BoardAnimationSettings {
    PointGraph<8> slow, fast;
    static BoardAnimationSettings load(const anim::StockCollections& d) {
        return {graph20(d, "physics_airstates", "PhysToAnimSlow"), graph20(d, "physics_airstates", "PhysToAnimFast")};
    }
};

struct BoardAnimation {
    V4 rotation_error{0.f, 0.f, 0.f, 1.f}; // Board240 (constructor 82C01100)
    bool blending{};                       // Board288
    // 82C0606C resets the quaternion; byte 288 is not cleared.
    void reset() { rotation_error = {0.f, 0.f, 0.f, 1.f}; }
    // 82C04368: target inverse x actual deck part frame, orthonormalised, as a quaternion.
    void capture_physics_error(const Frame& target, const Frame& deck_part) {
        rotation_error = quaternion_from_basis(orthonormalize(compose_affine(inverse_rigid(target), deck_part)));
        blending = true;
    }
    // 82C041C0: the target unchanged while inactive; otherwise one curve step per call.
    Frame apply(const Frame& target, bool fast, const BoardAnimationSettings& s) {
        if (!blending) return target;
        const float angle = native_acos(rotation_error[3]) * 2.f;
        const float turns = angle * bits(0x3E22F983u);
        const float wrapped = turns - std::floor(turns);
        const float folded = wrapped - (wrapped > 0.5f ? 1.f : 0.f);
        const float distance = std::fabs(folded * bits(0x40C90FDBu));
        const float fraction = (fast ? s.fast : s.slow).evaluate(distance);
        if (!(fraction < bits(0x3F733333u))) { // unordered output also completes the blend
            blending = false;
            return target;
        }
        const V4 identity{0.f, 0.f, 0.f, 1.f};
        const float dot = dot4(rotation_error, identity);
        const bool reverse = 0.f > dot;
        const float magnitude = reverse ? -dot : dot;
        V4 q = rotation_error;
        if (reverse) for (auto& v : q) v = -v;
        if (magnitude > bits(0x3F7F069Eu)) {
            const bool same_sign = dot4(q, identity) > 0.f;
            V4 mixed{};
            for (std::size_t i = 0; i < 4; ++i)
                mixed[i] = same_sign ? std::fma(fraction, identity[i] - q[i], q[i]) : std::fma(-(identity[i] + q[i]), fraction, q[i]);
            const float inverse = refined_reciprocal_sqrt(dot4(mixed, mixed));
            for (std::size_t i = 0; i < 4; ++i) q[i] = mixed[i] * inverse;
        } else {
            const float theta = native_acos(magnitude);
            const float a = anim::input::native_sin((1.f - fraction) * theta), b = anim::input::native_sin(fraction * theta);
            const float inverse = refined_reciprocal(anim::input::native_sin(theta));
            const float weight_a = a * inverse, weight_b = b * inverse;
            for (std::size_t i = 0; i < 4; ++i) q[i] = std::fma(identity[i], weight_b, q[i] * weight_a);
        }
        rotation_error = q;
        return compose_affine(target, basis_from_quaternion(q));
    }
};

// skate-core board_animation.rs target_velocity 82C04270.
inline V4 target_velocity(const V4& target, const V4& deck_body_position, float dt) {
    const float inverse = 1.f / dt;
    V4 out{};
    for (std::size_t i = 0; i < 4; ++i) out[i] = (target[i] - deck_body_position[i]) * inverse;
    return out;
}

} // namespace skate3::viewer::reference
