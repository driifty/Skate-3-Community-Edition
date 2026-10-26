#include "skate3/render/shadows.hpp"
#include <cfloat>
#include <cmath>
#include <optional>
#include <stdexcept>

// Transcribed from TU3 routines (research/SHADOWS.md). HOST float policy:
// MSVC/IEEE float with std::fma where the VMX code uses vmaddfp, and exact
// 1/sqrt in place of vrsqrtefp + two Newton steps (differs in the last ulp).
namespace skate3::render {
namespace {

Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float dot3(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 normalized(Vec3 v) {
    const float n = dot3(v, v);
    if (!(n > 0.f)) throw std::invalid_argument("shadow basis: zero vector");
    const float r = 1.f / std::sqrt(n);
    return {v.x * r, v.y * r, v.z * r};
}
// t = a * b.yzx - a.yzx * b, result t.yzx (827FFFB0's vpermwi 99 sequence) = a x b.
Vec3 cross_vmx(Vec3 a, Vec3 b) {
    const float tx = std::fma(-a.y, b.x, a.x * b.y);
    const float ty = std::fma(-a.z, b.y, a.y * b.z);
    const float tz = std::fma(-a.x, b.z, a.z * b.x);
    return {ty, tz, tx};
}

GameMat4 multiply_game(const GameMat4& a, const GameMat4& b) {
    GameMat4 out{};
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) {
            float v = a[r * 4] * b[c];
            v = std::fma(a[r * 4 + 1], b[4 + c], v);
            v = std::fma(a[r * 4 + 2], b[8 + c], v);
            v = std::fma(a[r * 4 + 3], b[12 + c], v);
            out[r * 4 + c] = v;
        }
    return out;
}

// General 4x4 inverse (cofactors), used where TU3 calls its general inverse.
GameMat4 inverse_game(const GameMat4& m) {
    GameMat4 inv{};
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    const float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (!(std::abs(det) > 0.f)) throw std::invalid_argument("shadow: singular matrix");
    const float r = 1.f / det;
    for (float& v : inv) v *= r;
    return inv;
}

// 82F4DE80 (floor through fctidz/fcfid), then frsp and the 1/256 multiply.
float snap_texel(float v) {
    const double f = std::floor(static_cast<double>(v * 256.f));
    return static_cast<float>(f) * 0.00390625f;
}

// 827FB200 (light camera and ortho scale) + 827FB608 (height-ramp depth, snap).
GameMat4 cascade_matrix(const std::array<Vec3, 3>& basis, Vec3 centre, float half_extent, float near_h, float far_h) {
    const Vec3 x = basis[0], y = basis[1], z = basis[2];
    const GameMat4 light{x.x, x.y, x.z, 0.f, y.x, y.y, y.z, 0.f, z.x, z.y, z.z, 0.f, centre.x, centre.y, centre.z, 1.f};
    GameMat4 view = inverse_game(light); // 82530A70
    const float range = far_h - near_h;
    if (!(std::abs(range) > 0.f)) throw std::invalid_argument("shadow: empty depth range");
    const float inv_range = 1.f / range;
    view[2] = 0.f;
    view[6] = inv_range * -1.f;
    view[10] = 0.f;
    view[14] = inv_range * far_h;
    const float s = 1.f / half_extent;
    const GameMat4 projection{s, 0, 0, 0, 0, s, 0, 0, 0, 0, 1.f, 0, 0, 0, 0, 1.f}; // row 2 after the +128 z insert
    GameMat4 m = multiply_game(view, projection);
    m[12] = snap_texel(m[12]);
    m[13] = snap_texel(m[13]);
    return m;
}

// Column-vector rows of a game matrix: r-th output = dot(p, column r).
std::array<float, 4> column(const GameMat4& m, int c) { return {m[c], m[4 + c], m[8 + c], m[12 + c]}; }

} // namespace

std::array<Vec3, 3> shadow_light_basis(Vec3 sun) {
    const Vec3 z = normalized(Vec3{-sun.x, -sun.y, -sun.z});
    const Vec3 x = normalized(cross_vmx(z, Vec3{0.f, 1.f, 0.f}));
    const Vec3 y = normalized(cross_vmx(z, x));
    return {x, y, z};
}

std::array<float, 4> shadow_blur_weights(float sigma, int taps) {
    if (taps != 3 && taps != 5) throw std::invalid_argument("shadow blur: taps must be 3 or 5");
    // 827F81E0: exp2(-x^2 / (2 sigma^2) * log2(e)) / (sigma * sqrt(2 pi)).
    const auto gaussian = [sigma](float x) {
        const float exponent = -(x * x) / (sigma * sigma * 2.f);
        const float scale = 1.f / (sigma * std::sqrt(6.2831854820251465f));
        return scale * std::exp2(exponent * 1.4426950216293335f);
    };
    std::array<float, 4> w{gaussian(0.f), gaussian(1.f), taps == 5 ? gaussian(2.f) : 0.f, 0.f};
    float sum = std::fma(w[1], 2.f, w[0]);
    if (taps == 5) sum = std::fma(w[2], 2.f, sum);
    const float inv = 1.f / sum;
    for (int i = 0; i < 3; ++i) w[i] *= inv;
    return w;
}

CascadeShadowFrame fit_cascade_shadows(const CascadeShadowSettings& settings, Vec3 sun, Vec3 camera_row2,
                                       Vec3 camera_position, const CasterBounds& casters) {
    CascadeShadowFrame out;
    const auto basis = shadow_light_basis(sun);
    // Depth range. 827FC4D0 normally centres the range on the flagged scene
    // instance's AABB (INFERRED: the player skater); `casters` stands in for it.
    // HOST: the vertex AABB of the posed skater + board replaces the instance's
    // stored bounds.
    if (settings.fixed_depth_range) {
        out.depth_near = settings.fixed_near;
        out.depth_far = settings.fixed_far;
    } else {
        const float centre = (casters.minimum.y + casters.maximum.y) * 0.5f;
        out.depth_far = std::fma(settings.depth_margin, 0.5f, centre);
        out.depth_near = -std::fma(settings.depth_margin, 0.5f, -centre);
    }
    for (int i = 0; i < 3; ++i) {
        const float s = settings.half_extent[static_cast<std::size_t>(i)];
        const Vec3 centre{std::fma(camera_row2.x * s, settings.centre_mask.x, camera_position.x),
                          std::fma(camera_row2.y * s, settings.centre_mask.y, camera_position.y),
                          std::fma(camera_row2.z * s, settings.centre_mask.z, camera_position.z)};
        out.game_cascade[static_cast<std::size_t>(i)] = cascade_matrix(basis, centre, s, out.depth_near, out.depth_far);
    }
    // 827F82F8 transposed rows, then 827F94AC..827F9880 sub-box packing.
    const auto& c0 = out.game_cascade[0];
    out.row0[0] = column(c0, 0);
    out.row1 = column(c0, 1);
    out.row2 = column(c0, 2);
    const auto as_rows = [](const GameMat4& m) {
        const auto a = column(m, 0), b = column(m, 1), c = column(m, 2);
        return GameMat4{a[0], a[1], a[2], a[3], b[0], b[1], b[2], b[3], c[0], c[1], c[2], c[3], 0, 0, 0, 1.f};
    };
    const GameMat4 inv0 = inverse_game(as_rows(c0));
    for (int i = 1; i < 3; ++i) {
        const GameMat4 rel = multiply_game(as_rows(out.game_cascade[static_cast<std::size_t>(i)]), inv0);
        out.row0[static_cast<std::size_t>(i)] = {rel[0], rel[5], rel[3], rel[7]};
    }
    for (int i = 0; i < 3; ++i) {
        const auto& m = out.game_cascade[static_cast<std::size_t>(i)];
        Mat4& vp = out.caster_view_projection[static_cast<std::size_t>(i)];
        for (int c = 0; c < 4; ++c) {
            vp[static_cast<std::size_t>(c * 4 + 0)] = m[c * 4 + 0];
            vp[static_cast<std::size_t>(c * 4 + 1)] = -m[c * 4 + 1];
            vp[static_cast<std::size_t>(c * 4 + 2)] = m[c * 4 + 2];
            vp[static_cast<std::size_t>(c * 4 + 3)] = m[c * 4 + 3];
        }
    }
    out.weights_5 = shadow_blur_weights(settings.blur_sigma_5, 5);
    out.weights_3 = shadow_blur_weights(settings.blur_sigma_3, 3);
    return out;
}

} // namespace skate3::render
