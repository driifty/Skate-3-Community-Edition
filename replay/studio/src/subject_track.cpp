// SPDX-License-Identifier: GPL-3.0-only
// ==== replay studio ==== subject_track.hpp. HOST (Community Edition).
#include "skate3/replay/studio/subject_track.hpp"

#include <algorithm>
#include <cmath>

namespace skate3::replay::studio {

SubjectFrame SubjectTrack::at(double t) const {
    if (frames_.empty()) return {};
    if (t <= frames_.front().t) return frames_.front();
    if (t >= frames_.back().t) return frames_.back();
    const auto it = std::upper_bound(frames_.begin(), frames_.end(), t, [](double v, const SubjectFrame& f) { return v < f.t; });
    const auto& b = *it;
    const auto& a = *(it - 1);
    const float u = static_cast<float>((t - a.t) / std::max(b.t - a.t, 1e-6));
    SubjectFrame out;
    out.t = t;
    out.hips = lerp(a.hips, b.hips, u);
    out.eye = lerp(a.eye, b.eye, u);
    out.forward = lerp(a.forward, b.forward, u);
    out.fov = studio::lerp(a.fov, b.fov, u);
    out.roll = studio::lerp(a.roll, b.roll, u);
    return out;
}

Subject SubjectTrack::subject(double t, float smoothing) const {
    Subject s;
    if (frames_.empty()) return s;
    V3 hips{};
    if (smoothing > 0.f) {
        constexpr int n = 9;
        for (int i = 0; i < n; ++i) hips = hips + at(t - smoothing * static_cast<double>(i) / (n - 1)).hips * (1.f / n);
    } else hips = at(t).hips;
    const auto now = at(t);
    s.hips = hips;
    s.head = hips + V3{0.f, .72f, 0.f};
    const double lag = smoothing * .5;
    const V3 ahead = at(t - lag + .2).hips, behind = at(t - lag - .2).hips;
    const float dx = ahead.x - behind.x, dz = ahead.z - behind.z;
    s.heading = dx * dx + dz * dz > .15f * .15f ? std::atan2(dx, dz) : std::atan2(now.forward.x, now.forward.z);
    s.game_eye = now.eye;
    s.game_forward = now.forward;
    s.game_fov = now.fov;
    s.game_roll = now.roll;
    return s;
}

} // namespace skate3::replay::studio
