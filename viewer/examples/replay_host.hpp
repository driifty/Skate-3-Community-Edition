// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== replay editor ==== The recording and the take's presentation (research/REPLAY_EDITOR.md).
// TU3 DataSysMan (0x82726170) keeps 5400 frames, one per 60 Hz sim tick, of every presentation system; each rendered frame
// (GameModule::Render 0x826D7E20) the time controller gives a frame and a blend delta and every system restores frames
// N-1 / N blended by it (camera: CameraFrame::Lerp 0x828E0FD8, skater: UpdateSkater 0x8278D5A0 / joints 0x8278C9E8; quaternions
// nlerp above cos 5 degrees, slerp below; positions lerp; a hard-cut / teleport frame is not blended).
// The port records the solved board, skater palette, gameplay camera and hips on the simulation clock.
// Playback interpolates those tick poses; particles and audio are not recorded. The living-world
// population rides along as an opaque extra record per frame (ReplayExtra: the deck viewer's pedestrians and vehicles,
// LivingWorldPresentation::DoSimSubmit 827BF090 / research/LIVING_WORLD_REPLAY.md).
#include "skate3/assets/replay_editor.hpp"
#include "skate3/render/camera.hpp"
#include "skate3/render/snapshot.hpp"
#include "skate3/viewer/debug_viewer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace skate3::viewer::host {
namespace replay = assets::replay;

// Another presentation system's record for one frame (the host defines what it holds).
struct ReplayExtra { virtual ~ReplayExtra() = default; };
using ReplayExtraPtr = std::shared_ptr<const ReplayExtra>;

struct ReplaySample {
    double time = 0.0;  // sample time on the recording clock
    bool cut = false;   // reset / teleport this frame: not blended from the previous sample (wasTeleported)
    render::TransformSnapshot snapshot;
    std::vector<render::Mat4> joints;
    std::optional<render::FreeFlyCamera> camera;
    Vec3 hips{};
    // The extra records: `extra` this frame's (sample(): the newer of the two around t), `extra_prev` the older one and
    // `extra_percent` the blend between them (1 = `extra` alone: a cut, the ends of the recording or one frame).
    ReplayExtraPtr extra, extra_prev;
    float extra_percent = 1.f;
};

namespace replay_math {
using Quat = std::array<float, 4>; // x y z w
inline Quat blend(Quat a, Quat b, float t) { // CameraFrame::Lerp 0x828E0FD8: shortest path, nlerp when dot > 0.9961947, else slerp
    float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    if (d < 0.f) { for (auto& v : b) v = -v; d = -d; }
    Quat out{};
    if (d > 0.9961947f) {
        for (int i = 0; i < 4; ++i) out[static_cast<std::size_t>(i)] = a[static_cast<std::size_t>(i)] + (b[static_cast<std::size_t>(i)] - a[static_cast<std::size_t>(i)]) * t;
    } else {
        const float angle = std::acos(std::min(1.f, d)), s = std::sin(angle);
        const float wa = std::sin((1.f - t) * angle) / s, wb = std::sin(t * angle) / s;
        for (int i = 0; i < 4; ++i) out[static_cast<std::size_t>(i)] = a[static_cast<std::size_t>(i)] * wa + b[static_cast<std::size_t>(i)] * wb;
    }
    const float n = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2] + out[3] * out[3]);
    if (n > 0.f) for (auto& v : out) v /= n;
    return out;
}
// Rotation part of a column-major Mat4 (columns 0..2) -> quaternion, and back, with the column scale kept.
inline Quat quat_of(const render::Mat4& m, float scale) {
    const float r00 = m[0] / scale, r10 = m[1] / scale, r20 = m[2] / scale, r01 = m[4] / scale, r11 = m[5] / scale, r21 = m[6] / scale,
                r02 = m[8] / scale, r12 = m[9] / scale, r22 = m[10] / scale;
    Quat q{};
    const float tr = r00 + r11 + r22;
    if (tr > 0.f) { const float s = std::sqrt(tr + 1.f) * 2.f; q = {(r21 - r12) / s, (r02 - r20) / s, (r10 - r01) / s, 0.25f * s}; }
    else if (r00 > r11 && r00 > r22) { const float s = std::sqrt(1.f + r00 - r11 - r22) * 2.f; q = {0.25f * s, (r01 + r10) / s, (r02 + r20) / s, (r21 - r12) / s}; }
    else if (r11 > r22) { const float s = std::sqrt(1.f + r11 - r00 - r22) * 2.f; q = {(r01 + r10) / s, 0.25f * s, (r12 + r21) / s, (r02 - r20) / s}; }
    else { const float s = std::sqrt(1.f + r22 - r00 - r11) * 2.f; q = {(r02 + r20) / s, (r12 + r21) / s, 0.25f * s, (r10 - r01) / s}; }
    return q;
}
inline render::Mat4 joint_blend(const render::Mat4& a, const render::Mat4& b, float t) {
    const float sa = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]), sb = std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    if (sa <= 1e-6f || sb <= 1e-6f) return t < 0.5f ? a : b;
    const Quat q = blend(quat_of(a, sa), quat_of(b, sb), t);
    const float s = sa + (sb - sa) * t;
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    render::Mat4 m = a;
    m[0] = (1 - 2 * (y * y + z * z)) * s; m[1] = (2 * (x * y + z * w)) * s; m[2] = (2 * (x * z - y * w)) * s;
    m[4] = (2 * (x * y - z * w)) * s; m[5] = (1 - 2 * (x * x + z * z)) * s; m[6] = (2 * (y * z + x * w)) * s;
    m[8] = (2 * (x * z + y * w)) * s; m[9] = (2 * (y * z - x * w)) * s; m[10] = (1 - 2 * (x * x + y * y)) * s;
    for (int k = 12; k < 15; ++k) m[static_cast<std::size_t>(k)] = a[static_cast<std::size_t>(k)] + (b[static_cast<std::size_t>(k)] - a[static_cast<std::size_t>(k)]) * t;
    return m;
}
inline replay::V3 ice(Vec3 v) { return replay::ice_from_skate(v.x, v.y, v.z); }
inline Vec3 skate(replay::V3 v) { const auto s = replay::skate_from_ice(v); return {s[0], s[1], s[2]}; }
inline Vec3 cross3(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float dot3(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 unit(Vec3 v) { const float n = std::sqrt(dot3(v, v)); return n > 0.f ? Vec3{v.x / n, v.y / n, v.z / n} : v; }
} // namespace replay_math

class ReplayRecorder {
public:
    static constexpr std::size_t kFrames = 5400; // DataSysMan numframes (0x82726170)
    static constexpr double kStep = 1.0 / 60.0;  // one recorded frame per sim tick

    // `time` is the game's presentation time, which restarts near 0 whenever the board is reset (a respawn, the wipeout
    // teleport, Go To Marker: DeckLab::reset clears its tick count). DataSysMan keeps recording across those (no
    // ResetSystem), so the recording keeps its own clock: a cut that would go back in time continues one step after the
    // last frame (offset_), and the frames stay in time order for sample()'s binary search and first() / seconds().
    // `extra` (optional) builds the frame's extra record; it is called only for a frame that is kept, with true for the first
    // frame after clear() (a recording that starts over).
    bool wants_capture(double time, bool cut) const {
        return samples_.empty() || cut || time + offset_ >= samples_.back().time + kStep * 0.999;
    }
    void capture(double time, bool cut, const render::TransformSnapshot& snapshot, const std::vector<render::Mat4>& joints,
                 const std::optional<render::FreeFlyCamera>& camera, Vec3 hips, const std::function<ReplayExtraPtr(bool)>& extra = {}) {
        if (!wants_capture(time, cut)) return;
        time += offset_;
        if (!samples_.empty() && time <= samples_.back().time) { // time ran backwards (a reset / reload): a cut, on the recording's clock
            offset_ += samples_.back().time + kStep - time;
            time = samples_.back().time + kStep;
            cut = true;
        }
        ReplaySample s{time, cut, snapshot, joints, camera, hips};
        if (extra) s.extra = extra(samples_.empty());
        samples_.push_back(std::move(s));
        while (samples_.size() > kFrames) samples_.pop_front();
    }
    void clear() { samples_.clear(); offset_ = 0.0; } // DataSysMan::ResetSystem 0x82726B68 (StateReplay leave 0x8271BE40)
    bool ordered() const { // every frame later than the one before (sample()'s binary search needs it)
        for (std::size_t i = 1; i < samples_.size(); ++i) if (!(samples_[i].time > samples_[i - 1].time)) return false;
        return true;
    }
    bool empty() const { return samples_.size() < 2; }
    double first() const { return samples_.empty() ? 0.0 : samples_.front().time; }
    double seconds() const { return samples_.size() < 2 ? 0.0 : samples_.back().time - samples_.front().time; }
    std::size_t size() const { return samples_.size(); }

    // The presentation at time t (first() .. first() + seconds()), blended between the two recorded samples around it.
    ReplaySample sample(double t) const {
        using namespace replay_math;
        if (samples_.empty()) return {};
        if (t <= samples_.front().time) return samples_.front();
        if (t >= samples_.back().time) return samples_.back();
        const auto it = std::upper_bound(samples_.begin(), samples_.end(), t, [](double v, const ReplaySample& s) { return v < s.time; });
        const ReplaySample& b = *it;
        const ReplaySample& a = *(it - 1);
        if (b.cut) return b; // hard cut: the newer frame unblended (CameraPresentation::DoSimRestore 0x827A0080, t = 1)
        const float f = static_cast<float>((t - a.time) / std::max(1e-9, b.time - a.time));
        ReplaySample out;
        out.time = t;
        out.extra = b.extra;
        out.extra_prev = a.extra;
        out.extra_percent = f;
        out.snapshot = b.snapshot;
        if (a.snapshot.bodies.size() == b.snapshot.bodies.size())
            for (std::size_t i = 0; i < out.snapshot.bodies.size(); ++i) {
                const auto& pa = a.snapshot.bodies[i];
                auto& o = out.snapshot.bodies[i];
                if (o.flags & render::body_flags::teleported) continue;
                for (int k = 0; k < 3; ++k) o.position[k] = pa.position[k] + (o.position[k] - pa.position[k]) * f;
                const Quat q = blend({pa.rotation[0], pa.rotation[1], pa.rotation[2], pa.rotation[3]}, {o.rotation[0], o.rotation[1], o.rotation[2], o.rotation[3]}, f);
                for (int k = 0; k < 4; ++k) o.rotation[k] = q[static_cast<std::size_t>(k)];
            }
        out.joints = b.joints;
        if (a.joints.size() == b.joints.size())
            for (std::size_t i = 0; i < out.joints.size(); ++i) out.joints[i] = joint_blend(a.joints[i], b.joints[i], f);
        out.camera = b.camera;
        if (a.camera && b.camera) {
            auto& c = *out.camera;
            const auto& ca = *a.camera;
            c.position = {ca.position.x + (c.position.x - ca.position.x) * f, ca.position.y + (c.position.y - ca.position.y) * f, ca.position.z + (c.position.z - ca.position.z) * f};
            c.yaw = ca.yaw + std::remainder(c.yaw - ca.yaw, 6.28318531f) * f;
            c.pitch = ca.pitch + (c.pitch - ca.pitch) * f;
            c.roll = ca.roll + (c.roll - ca.roll) * f;
            c.fov_y = ca.fov_y + (c.fov_y - ca.fov_y) * f;
        }
        out.hips = {a.hips.x + (b.hips.x - a.hips.x) * f, a.hips.y + (b.hips.y - a.hips.y) * f, a.hips.z + (b.hips.z - a.hips.z) * f};
        return out;
    }
    // GetAvatarPosition 0x82681870 at a take parameter: 1 the replay (game) camera, 2 three metres along its forward, 3 the hips.
    replay::Avatars avatars(const ReplaySample& s) const {
        using namespace replay_math;
        replay::Avatars a;
        a.hips = ice(s.hips);
        if (s.camera) {
            const Vec3 p = s.camera->position, f = s.camera->forward();
            a.replay_camera = ice(p);
            a.replay_lookat = ice({p.x + f.x * 3.f, p.y + f.y * 3.f, p.z + f.z * 3.f}); // (0, 0, 3) in the replay matrix (0x40400000)
        } else a.replay_camera = a.replay_lookat = a.hips;
        return a;
    }

private:
    std::deque<ReplaySample> samples_;
    double offset_ = 0.0; // recording clock - game presentation time (grows at each reset, see capture)
};

// The ICE camera of the editor for one rendered frame: the take's eye / look / lens, the shake of the clip, as the
// FreeFlyCamera the renderer draws (User_ICELITECamera::SetCameraMatrix 0x82682170 -> CameraPresentation::SetICEMatrix).
inline render::FreeFlyCamera replay_camera(const replay::CameraPose& pose, replay::V3 eye_ice, const replay::Take& take,
                                           const std::vector<replay::ShakeTake>& shakes) {
    using namespace replay_math;
    const float fov_deg = replay::lens_fov_degrees(pose.lens);
    // CreateWorldCameraMatrix 0x82C8C210: forward = look - eye, up reference = world up, side = forward x up, dutch about forward.
    Vec3 eye = skate(eye_ice);
    const Vec3 look = skate(pose.look);
    Vec3 fwd = unit({look.x - eye.x, look.y - eye.y, look.z - eye.z});
    if (dot3(fwd, fwd) < 1e-8f) fwd = {0.f, 0.f, 1.f};
    Vec3 side = unit(cross3(fwd, {0.f, 1.f, 0.f}));
    if (dot3(side, side) < 1e-8f) side = {1.f, 0.f, 0.f};
    Vec3 up = cross3(side, fwd);
    if (pose.dutch != 0.f) {
        const float r = pose.dutch * 6.2831853f, c = std::cos(r), s = std::sin(r);
        const Vec3 u2{up.x * c + side.x * s, up.y * c + side.y * s, up.z * c + side.z * s};
        side = unit(cross3(fwd, u2));
        up = u2;
    }
    // UpdateShake 0x82C8AF50: the clip's recorded shake take (type 1..13), frames at 30 per second of take time x frequency,
    // scaled by amplitude * sin(fov / 2) / sin(30 deg), applied in camera axes (ICE x forward, y side, z up).
    const auto sh = take.shake.value(take.param);
    const int type = static_cast<int>(sh.type);
    if (type > 0 && type < static_cast<int>(shakes.size()) && !shakes[static_cast<std::size_t>(type)].frames.empty() && sh.amplitude > 0.f) {
        const auto& frames = shakes[static_cast<std::size_t>(type)].frames;
        const double x = take.param * take.length * sh.frequency * 30.0;
        const auto idx = static_cast<long long>(std::floor(x));
        const float frac = static_cast<float>(x - static_cast<double>(idx));
        const auto n = static_cast<long long>(frames.size());
        const auto& f0 = frames[static_cast<std::size_t>(((idx % n) + n) % n)];
        const auto& f1 = frames[static_cast<std::size_t>((((idx + 1) % n) + n) % n)];
        std::array<float, 6> v{};
        for (std::size_t k = 0; k < 6; ++k) v[k] = f0[k] + (f1[k] - f0[k]) * frac;
        const float scale = sh.amplitude * std::sin(fov_deg * 0.5f * 0.017453292f) / 0.5f;
        const float qx = v[0] * scale, qy = v[1] * scale, qz = v[2] * scale, qw = std::sqrt(std::max(0.f, 1.f - qx * qx - qy * qy - qz * qz));
        // rotated local axes (ICE camera frame): columns of R(q)
        const auto rot = [&](float lx, float ly, float lz) {
            const float rx = (1 - 2 * (qy * qy + qz * qz)) * lx + (2 * (qx * qy - qz * qw)) * ly + (2 * (qx * qz + qy * qw)) * lz;
            const float ry = (2 * (qx * qy + qz * qw)) * lx + (1 - 2 * (qx * qx + qz * qz)) * ly + (2 * (qy * qz - qx * qw)) * lz;
            const float rz = (2 * (qx * qz - qy * qw)) * lx + (2 * (qy * qz + qx * qw)) * ly + (1 - 2 * (qx * qx + qy * qy)) * lz;
            return Vec3{fwd.x * rx + side.x * ry + up.x * rz, fwd.y * rx + side.y * ry + up.y * rz, fwd.z * rx + side.z * ry + up.z * rz};
        };
        const Vec3 nf = rot(1.f, 0.f, 0.f), nu = rot(0.f, 0.f, 1.f);
        const float tx = v[3] * scale, ty = v[4] * scale, tz = v[5] * scale;
        eye = {eye.x + fwd.x * tx + side.x * ty + up.x * tz, eye.y + fwd.y * tx + side.y * ty + up.y * tz, eye.z + fwd.z * tx + side.z * ty + up.z * tz};
        fwd = unit(nf);
        up = unit(nu);
    }
    render::FreeFlyCamera cam;
    cam.position = eye;
    cam.yaw = std::atan2(fwd.x, fwd.z);
    cam.pitch = std::asin(std::clamp(fwd.y, -1.f, 1.f));
    const Vec3 world_up{0.f, 1.f, 0.f};
    const Vec3 u0 = unit({world_up.x - fwd.x * fwd.y, world_up.y - fwd.y * fwd.y, world_up.z - fwd.z * fwd.y});
    cam.roll = std::atan2(dot3(up, cross3(fwd, u0)), dot3(up, u0));
    if (std::abs(cam.roll) < 1e-6f) cam.roll = 0.f;
    cam.fov_y = fov_deg * 0.017453292f;
    cam.near_plane = 0.1f; // CLIPPING_NEAR 0.1 (UpdateCameraZoom 0x82C80B48)
    return cam;
}

} // namespace skate3::viewer::host
