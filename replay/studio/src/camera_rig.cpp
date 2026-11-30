// SPDX-License-Identifier: GPL-3.0-only
// ==== replay studio ==== the cameras (camera_rig.hpp). HOST (Community Edition).
#include "skate3/replay/studio/camera_rig.hpp"

#include <cmath>

namespace skate3::replay::studio {

namespace {

// How far along its direction a camera that looks freely aims: at the skater's depth when they are in front, else 4 m.
float aim_depth(V3 eye, V3 dir, V3 aim) {
    const float d = dot(aim - eye, dir);
    return d > 1.5f ? std::min(d, 60.f) : 4.f;
}

// Slope (per second) of a vector at the middle of three keys (non-uniform Catmull-Rom: the mean of the two chords).
V3 vec_slope(V3 p0, double t0, V3 p1, double t1, V3 p2, double t2) {
    const float a = 1.f / static_cast<float>(std::max(t1 - t0, 1e-6)), b = 1.f / static_cast<float>(std::max(t2 - t1, 1e-6));
    return ((p1 - p0) * a + (p2 - p1) * b) * .5f;
}
V3 hermite3(V3 p0, V3 m0, V3 p1, V3 m1, float u, float dt) {
    return {hermite(p0.x, m0.x, p1.x, m1.x, u, dt), hermite(p0.y, m0.y, p1.y, m1.y, u, dt), hermite(p0.z, m0.z, p1.z, m1.z, u, dt)};
}

Subject subject_for(const SubjectSource& source, double t, const CameraValue& key) {
    return source ? source(t, key.smoothing) : Subject{};
}

} // namespace

Placed place(const CameraValue& key, const Subject& s) {
    const V3 aim = s.hips + key.aim;
    Placed p;
    p.roll = key.roll;
    p.fov = key.fov;
    switch (key.mode) {
    case CamMode::free: {
        p.eye = key.offset;
        const V3 dir = direction(key.yaw, key.pitch);
        p.look = p.eye + dir * aim_depth(p.eye, dir, aim);
        break;
    }
    case CamMode::orbit:
    case CamMode::tripod: {
        p.eye = key.mode == CamMode::orbit ? aim + key.offset : key.offset;
        p.look = aim;
        if (key.yaw != 0.f || key.pitch != 0.f) { // turned / tilted off the skater (the Pitch slider)
            const V3 base = aim - p.eye;
            const float dist = std::max(length(base), .25f);
            p.look = p.eye + direction(yaw_of(base) + key.yaw, std::clamp(pitch_of(base) + key.pitch, -1.55f, 1.55f)) * dist;
        }
        break;
    }
    case CamMode::follow: {
        p.eye = aim + travel_to_world(key.offset, s.heading);
        const V3 base = aim - p.eye;
        const float dist = std::max(length(base), .25f);
        const V3 dir = direction(yaw_of(base) + key.yaw, std::clamp(pitch_of(base) + key.pitch, -1.55f, 1.55f));
        p.look = p.eye + dir * dist;
        break;
    }
    case CamMode::game: {
        p.eye = s.game_eye;
        V3 dir = normalized(s.game_forward);
        if (key.yaw != 0.f || key.pitch != 0.f) dir = direction(yaw_of(dir) + key.yaw, std::clamp(pitch_of(dir) + key.pitch, -1.55f, 1.55f));
        p.look = p.eye + dir * aim_depth(p.eye, dir, aim);
        p.fov = s.game_fov;
        p.roll = s.game_roll + key.roll;
        break;
    }
    case CamMode::head: {
        p.eye = s.head + travel_to_world(key.offset, s.heading);
        const V3 dir = direction(s.heading + key.yaw, std::clamp(key.pitch, -1.55f, 1.55f));
        p.look = p.eye + dir * 4.f;
        break;
    }
    }
    if (length(p.look - p.eye) < 1e-3f) p.look = p.eye + V3{0.f, 0.f, 1.f};
    return p;
}

CameraPose pose_of(const Placed& p) {
    CameraPose c;
    c.eye = p.eye;
    const V3 d = p.look - p.eye;
    c.look_distance = std::max(length(d), .05f);
    c.forward = normalized(d);
    c.roll = p.roll;
    c.fov = std::clamp(p.fov, kFovMin, kFovMax);
    return c;
}

CameraPose evaluate_camera(const CameraTrack& track, double t, const SubjectSource& source) {
    const auto& k = track.keys;
    if (k.empty()) {
        CameraValue game;
        game.mode = CamMode::game;
        return pose_of(place(game, source ? source(t, 0.f) : Subject{}));
    }
    const auto placed = [&](std::size_t index) { return place(k[index].value, subject_for(source, t, k[index].value)); };
    const int i = track.segment(t);
    if (i < 0) return pose_of(placed(0));
    const auto n = k.size();
    const auto ia = static_cast<std::size_t>(i);
    if (ia >= n - 1) return pose_of(placed(n - 1));
    const auto& a = k[ia];
    const auto& b = k[ia + 1];
    if (b.value.cut || a.ease == Ease::hold) return pose_of(placed(ia));
    const Placed pa = placed(ia), pb = placed(ia + 1);
    const double dt = std::max(b.time - a.time, 1e-6);
    const float u = static_cast<float>(std::clamp((t - a.time) / dt, 0.0, 1.0));
    Placed out;
    if (a.ease == Ease::smooth) {
        // the keys around this pair (none across a cut): their slopes make the path pass through every key on one curve
        const bool has_prev = ia > 0 && !a.value.cut;
        const bool has_next = ia + 2 < n && !k[ia + 2].value.cut;
        V3 me0{}, ml0{}, me1{}, ml1{};
        float mf0 = 0.f, mr0 = 0.f, mf1 = 0.f, mr1 = 0.f;
        if (has_prev) {
            const auto& z = k[ia - 1];
            const Placed pz = placed(ia - 1);
            me0 = vec_slope(pz.eye, z.time, pa.eye, a.time, pb.eye, b.time);
            ml0 = vec_slope(pz.look, z.time, pa.look, a.time, pb.look, b.time);
            mf0 = catmull_slope(pz.fov, z.time, pa.fov, a.time, pb.fov, b.time);
            mr0 = catmull_slope(pz.roll, z.time, pa.roll, a.time, pb.roll, b.time);
        }
        if (has_next) {
            const auto& c = k[ia + 2];
            const Placed pc = placed(ia + 2);
            me1 = vec_slope(pa.eye, a.time, pb.eye, b.time, pc.eye, c.time);
            ml1 = vec_slope(pa.look, a.time, pb.look, b.time, pc.look, c.time);
            mf1 = catmull_slope(pa.fov, a.time, pb.fov, b.time, pc.fov, c.time);
            mr1 = catmull_slope(pa.roll, a.time, pb.roll, b.time, pc.roll, c.time);
        }
        const auto fdt = static_cast<float>(dt);
        out.eye = hermite3(pa.eye, me0, pb.eye, me1, u, fdt);
        out.look = hermite3(pa.look, ml0, pb.look, ml1, u, fdt);
        out.fov = hermite(pa.fov, mf0, pb.fov, mf1, u, fdt);
        out.roll = hermite(pa.roll, mr0, pb.roll, mr1, u, fdt);
    } else {
        const float w = ease_weight(a.ease, u);
        out.eye = lerp(pa.eye, pb.eye, w);
        out.look = lerp(pa.look, pb.look, w);
        out.fov = lerp(pa.fov, pb.fov, w);
        out.roll = lerp(pa.roll, pb.roll, w);
    }
    if (length(out.look - out.eye) < 1e-3f) out.look = out.eye + normalized(pa.look - pa.eye);
    return pose_of(out);
}

CameraValue key_from_pose(const CameraPose& pose, CamMode mode, const Subject& s, const CameraValue& like) {
    CameraValue k = like;
    k.mode = mode;
    k.roll = pose.roll;
    k.fov = pose.fov;
    k.cut = false;
    const V3 aim = s.hips + like.aim;
    const V3 fwd = normalized(pose.forward);
    switch (mode) {
    case CamMode::free:
        k.offset = pose.eye;
        k.yaw = yaw_of(fwd);
        k.pitch = pitch_of(fwd);
        break;
    case CamMode::orbit:
    case CamMode::tripod: { // how far the view turns off the skater (0 when it looks straight at them)
        k.offset = mode == CamMode::orbit ? pose.eye - aim : pose.eye;
        const V3 base = aim - pose.eye;
        k.yaw = unwrap(yaw_of(fwd) - yaw_of(base), 0.f);
        k.pitch = pitch_of(fwd) - pitch_of(base);
        if (std::abs(k.yaw) < 1e-4f) k.yaw = 0.f;
        if (std::abs(k.pitch) < 1e-4f) k.pitch = 0.f;
        break;
    }
    case CamMode::follow: {
        k.offset = world_to_travel(pose.eye - aim, s.heading);
        const V3 base = aim - pose.eye;
        k.yaw = unwrap(yaw_of(fwd) - yaw_of(base), 0.f);
        k.pitch = pitch_of(fwd) - pitch_of(base);
        break;
    }
    case CamMode::game:
        k.roll = 0.f;
        k.yaw = k.pitch = 0.f;
        break;
    case CamMode::head:
        k.offset = world_to_travel(pose.eye - s.head, s.heading);
        k.yaw = unwrap(yaw_of(fwd) - s.heading, 0.f);
        k.pitch = pitch_of(fwd);
        break;
    }
    return k;
}

ShakeValue evaluate_shake(const ShakeTrack& track, double t) {
    const auto& k = track.keys;
    if (k.empty()) return {};
    const int i = track.segment(t);
    if (i < 0) return k.front().value;
    if (i >= static_cast<int>(k.size()) - 1) return k.back().value;
    const auto& a = k[static_cast<std::size_t>(i)];
    const auto& b = k[static_cast<std::size_t>(i) + 1];
    if (a.ease == Ease::hold) return a.value;
    const float w = ease_weight(a.ease, static_cast<float>((t - a.time) / std::max(b.time - a.time, 1e-6)));
    return {lerp(a.value.amount, b.value.amount, w), lerp(a.value.speed, b.value.speed, w)};
}

CameraPose apply_shake(CameraPose c, const ShakeValue& s, double t) {
    if (s.amount <= 0.f) return c;
    // a smooth, never-repeating wobble: three sines per axis at unrelated rates (a handheld's slow sway, its walk, its jitter)
    const double x = t * std::max(s.speed, .05f);
    const auto wobble = [&](double seed) {
        return static_cast<float>(std::sin(x * 1.31 + seed) * .55 + std::sin(x * 3.73 + seed * 2.1) * .3 + std::sin(x * 9.17 + seed * 3.7) * .15);
    };
    const float rot = s.amount * 1.6f * kDeg, move = s.amount * .035f;
    const float yaw = yaw_of(c.forward) + wobble(1.0) * rot, pitch = pitch_of(c.forward) + wobble(4.0) * rot;
    c.forward = direction(yaw, std::clamp(pitch, -1.55f, 1.55f));
    c.roll += wobble(7.0) * rot * .6f;
    const V3 right = normalized(cross(c.forward, {0.f, 1.f, 0.f}), {1.f, 0.f, 0.f});
    c.eye = c.eye + right * (wobble(11.0) * move) + V3{0.f, wobble(13.0) * move, 0.f};
    return c;
}

} // namespace skate3::replay::studio
