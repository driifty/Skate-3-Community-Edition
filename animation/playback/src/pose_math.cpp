#include "skate3/anim/pose_math.hpp"
#include <bit>
#include <cmath>
#include <stdexcept>
#include <string>

namespace skate3::anim {
namespace {
// Reference host policy (skate-core physics/native_arithmetic.rs).
float dot3(const std::array<float, 4>& a, const std::array<float, 4>& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
float dot4(const std::array<float, 4>& a, const std::array<float, 4>& b) { return dot3(a, b) + a[3] * b[3]; }
float rsqrte(float value) { return 1.f / std::sqrt(value); }

std::array<float, 3> cross(const std::array<float, 4>& a, const std::array<float, 4>& b) {
    return {std::fma(-a[2], b[1], a[1] * b[2]), std::fma(-a[0], b[2], a[2] * b[0]), std::fma(-a[1], b[0], a[0] * b[1])};
}
std::array<float, 4> lerp4(const std::array<float, 4>& first, const std::array<float, 4>& second, float weight) {
    std::array<float, 4> r{};
    for (int i = 0; i < 4; ++i) r[i] = std::fma(second[i] - first[i], weight, first[i]);
    return r;
}
// Two Newton refinements of the estimate, as 828D6BA8 does.
float refined_inverse(float squared) {
    float inverse = rsqrte(squared);
    for (int i = 0; i < 2; ++i) inverse = std::fma(inverse * 0.5f, std::fma(-squared, inverse * inverse, 1.f), inverse);
    return inverse;
}
void reflect(Sqt& pose) {
    pose.rotation[0] *= -1.f;
    pose.rotation[1] *= -1.f;
    pose.translation[2] *= -1.f;
}
} // namespace

std::array<float, 3> rotate(const Quaternion& q, const std::array<float, 3>& v) {
    const std::array<float, 4> vector{v[0], v[1], v[2], 0.f};
    const auto first = cross(q, vector);
    const std::array<float, 4> intermediate{std::fma(q[3], v[0], first[0]), std::fma(q[3], v[1], first[1]),
                                            std::fma(q[3], v[2], first[2]), 0.f};
    const auto second = cross(q, intermediate);
    return {std::fma(2.f, second[0], v[0]), std::fma(2.f, second[1], v[1]), std::fma(2.f, second[2], v[2])};
}

Quaternion multiply(const Quaternion& a, const Quaternion& b) {
    const auto vector = cross(a, b);
    return {std::fma(a[0], b[3], std::fma(b[0], a[3], vector[0])), std::fma(a[1], b[3], std::fma(b[1], a[3], vector[1])),
            std::fma(a[2], b[3], std::fma(b[2], a[3], vector[2])), a[3] * b[3] - dot3(a, b)};
}

Sqt add(const Sqt& a, const Sqt& b, bool motion_is_a) {
    const auto rotated = rotate(b.rotation, {a.translation[0], a.translation[1], a.translation[2]});
    Sqt r;
    for (int i = 0; i < 4; ++i) r.scale[i] = b.scale[i] * a.scale[i];
    r.rotation = multiply(b.rotation, a.rotation);
    r.translation = {rotated[0] + b.translation[0], rotated[1] + b.translation[1], rotated[2] + b.translation[2],
                     motion_is_a ? a.translation[3] : b.translation[3]};
    return r;
}

Sqt blend_sample(const Sqt& first, const Sqt& second, float weight) {
    const bool positive = dot4(first.rotation, second.rotation) > 0.f;
    Quaternion rotation{};
    for (int lane = 0; lane < 4; ++lane)
        rotation[lane] = positive ? std::fma(second.rotation[lane] - first.rotation[lane], weight, first.rotation[lane])
                                  : std::fma(-(second.rotation[lane] + first.rotation[lane]), weight, first.rotation[lane]);
    const float inverse = refined_inverse(dot4(rotation, rotation));
    Sqt r;
    r.scale = lerp4(first.scale, second.scale, weight);
    for (int lane = 0; lane < 4; ++lane) r.rotation[lane] = rotation[lane] * inverse;
    r.translation = lerp4(first.translation, second.translation, weight);
    return r;
}

Sqt channel_blend_sample(const Sqt& first, const Sqt& second, float weight, bool use_first_weights) {
    const float channel = use_first_weights ? first.translation[3] : second.translation[3];
    float coefficient = weight * channel;
    if (coefficient > 1.f) coefficient = 1.f;
    if (0.f > coefficient) coefficient = 0.f;
    return blend_sample(first, second, coefficient);
}

Pose weighted(std::span<const Pose> poses, std::span<const float> weights) {
    if (poses.empty() || poses.size() != weights.size()) throw std::runtime_error("Weighted blend: short input");
    for (const auto& pose : poses)
        if (pose.size() != poses[0].size()) throw std::runtime_error("Weighted blend: bone counts differ");
    for (const float w : weights)
        if (!std::isfinite(w)) throw std::runtime_error("Weighted blend: non-finite weight");
    Pose output(poses[0].size());
    for (std::size_t b = 0; b < output.size(); ++b)
        for (int lane = 0; lane < 4; ++lane) {
            output[b].scale[lane] = poses[0][b].scale[lane] * weights[0];
            output[b].rotation[lane] = poses[0][b].rotation[lane] * weights[0];
            output[b].translation[lane] = poses[0][b].translation[lane] * weights[0];
        }
    for (std::size_t p = 1; p < poses.size(); ++p)
        for (std::size_t b = 0; b < output.size(); ++b)
            for (int lane = 0; lane < 4; ++lane) {
                output[b].scale[lane] = std::fma(poses[p][b].scale[lane], weights[p], output[b].scale[lane]);
                output[b].rotation[lane] = std::fma(poses[p][b].rotation[lane], weights[p], output[b].rotation[lane]);
                output[b].translation[lane] = std::fma(poses[p][b].translation[lane], weights[p], output[b].translation[lane]);
            }
    for (auto& out : output) {
        const float squared = dot4(out.rotation, out.rotation);
        if (!std::isfinite(squared) || squared <= 0.f) throw std::runtime_error("Weighted blend: invalid quaternion");
        const float inverse = refined_inverse(squared);
        for (auto& v : out.rotation) {
            v *= inverse;
            if (!std::isfinite(v)) throw std::runtime_error("Weighted blend: invalid quaternion");
        }
    }
    return output;
}

void mirror(Pose& pose, std::span<const std::int32_t> parents, std::span<const std::int32_t> partners,
            std::uint32_t trajectory_mode) {
    if (pose.size() != parents.size() || pose.size() != partners.size())
        throw std::runtime_error("Mirror pose and hierarchy dimensions differ");
    for (std::size_t i = 0; i < partners.size(); ++i) {
        const auto partner = partners[i];
        if (partner < -1 || partner >= static_cast<std::int32_t>(pose.size()))
            throw std::runtime_error("Invalid mirror partner for bone " + std::to_string(i));
        // -1 excludes a bone; the smaller index processes both sides of a pair.
        if (partner < static_cast<std::int32_t>(i)) continue;
        if (trajectory_mode == 1 && (i == 0 || parents[i] == 0)) {
            // Literal quaternion 8232F740, before the alternate reflection.
            if (i != 0) pose[i].rotation = multiply(pose[i].rotation, {0.f, 1.f, 0.f, 0.f});
            pose[i].rotation[1] *= -1.f;
            pose[i].rotation[2] *= -1.f;
            pose[i].translation[0] *= -1.f;
        } else {
            reflect(pose[i]);
        }
        if (partner > static_cast<std::int32_t>(i)) {
            std::swap(pose[i], pose[static_cast<std::size_t>(partner)]);
            reflect(pose[i]);
        }
    }
}

Sqt trajectory_delta(const Sqt& current, const Sqt& previous, const LoopTransform* loop) {
    // BatchFetch 82D20A40 selects the authored transform when looped, else identity.
    const LoopTransform identity;
    const LoopTransform& transform = loop ? *loop : identity;
    const Quaternion inverse_previous{-previous.rotation[0], -previous.rotation[1], -previous.rotation[2], previous.rotation[3]};
    const auto loop_displacement = rotate(current.rotation, transform.translation);
    std::array<float, 3> displacement{};
    for (int i = 0; i < 3; ++i) displacement[i] = (loop_displacement[i] + current.translation[i]) - previous.translation[i];
    const auto translation = rotate(inverse_previous, displacement);
    Sqt r;
    r.scale = current.scale;
    r.rotation = multiply(multiply(transform.rotation, current.rotation), inverse_previous);
    // The extractor restores the channel weight separately for channel clips.
    r.translation = {translation[0], translation[1], translation[2], current.translation[3]};
    return r;
}

FrameSelection select_frames(float time, float fps, std::size_t frames, bool blend_frames, float truncation_offset) {
    if (frames == 0 || !std::isfinite(time) || time < 0.f || !std::isfinite(fps) || fps <= 0.f)
        throw std::runtime_error("Invalid stock animation sampling input");
    const float last = static_cast<float>(frames - 1);
    float position = time * fps;
    if (position - last >= 0.f) position = last;
    const float offset = blend_frames ? 0.f : truncation_offset;
    const auto first = static_cast<std::size_t>(position + offset);
    if (first >= frames) throw std::runtime_error("Stock frame selection exceeds decoded samples");
    const std::size_t second = blend_frames ? std::min(first + 1, frames - 1) : first;
    const auto fraction = static_cast<std::uint16_t>((position - static_cast<float>(first)) * 65535.f);
    return {first, second, static_cast<float>(fraction) * std::bit_cast<float>(0x37800080u)};
}

Sqt sample_key(const Sqt& first, const Sqt& second, const FrameSelection& selection) {
    return selection.first == selection.second ? first : blend_sample(first, second, selection.coefficient);
}

Sqt sample_key_vbr(const Sqt& first, const Sqt& second, const FrameSelection& selection) {
    const bool crosses_block = selection.first / 8 != selection.second / 8;
    const bool copies_second = crosses_block && (selection.first % 8 == 7 || selection.second % 8 == 0);
    return sample_key(copies_second ? second : first, second, selection);
}

Matrix sqt_to_matrix(const Sqt& input) {
    const auto [x, y, z, w] = input.rotation;
    const float sx = input.scale[0], sy = input.scale[1], sz = input.scale[2];
    // Separate products and sums reflect the native VMX instruction order.
    const float xx = x * x, yy = y * y, zz = z * z, xy = x * y, wz = w * z, xz = x * z, wy = w * y, yz = y * z, wx = w * x;
    return {{{std::fma(-(yy + zz), 2.f, 1.f) * sx, ((xy + wz) * 2.f) * sx, ((xz - wy) * 2.f) * sx, 0.f},
             {((xy - wz) * 2.f) * sy, std::fma(-(xx + zz), 2.f, 1.f) * sy, ((yz + wx) * 2.f) * sy, 0.f},
             {((xz + wy) * 2.f) * sz, ((yz - wx) * 2.f) * sz, std::fma(-(xx + yy), 2.f, 1.f) * sz, 0.f},
             {input.translation[0], input.translation[1], input.translation[2], 1.f}}};
}

void compose_hierarchy_in_place(std::span<const std::int32_t> parents, std::int32_t detached_parent, std::vector<Matrix>& m) {
    if (parents.size() < m.size()) throw std::runtime_error("Hierarchy: short parents");
    for (std::size_t bone = 0; bone < m.size(); ++bone) {
        const auto parent = parents[bone];
        if (parent == -1 || parent == detached_parent) continue;
        if (parent < 0 || static_cast<std::size_t>(parent) >= m.size())
            throw std::runtime_error("Hierarchy: invalid parent of bone " + std::to_string(bone));
        const Matrix local = m[bone], p = m[static_cast<std::size_t>(parent)];
        for (int row = 0; row < 4; ++row)
            for (int lane = 0; lane < 4; ++lane) {
                const float first = row == 3 ? std::fma(p[0][lane], local[row][0], p[3][lane]) : p[0][lane] * local[row][0];
                const float second = std::fma(p[1][lane], local[row][1], first);
                m[bone][row][lane] = std::fma(p[2][lane], local[row][2], second);
            }
    }
}

} // namespace skate3::anim
