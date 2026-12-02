// SPDX-License-Identifier: GPL-3.0-only
// ==== replay studio ==== (Community Edition, 2026-11-30; user: "i want u to be able to keyframe properly") The keyframe model of
// the reworked Replay Editor: tracks of keys at any time of the recording (seconds from its first frame), each key with its own
// ease into the next one. No game, movie or renderer code: the editor (studio_screen) edits these, the game draws what they give.
// research/REPLAY_STUDIO.md has the design. All of it is HOST (Community Edition), not TU3: TU3's take (replay/take) is the
// retail editor's model and stays as it is.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

namespace skate3::replay::studio {

// ------------------------------------------------------------------ small maths (the game's world axes: y up, metres)
struct V3 {
    float x = 0.f, y = 0.f, z = 0.f;
};
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 normalized(V3 a, V3 fallback = {0.f, 0.f, 1.f}) {
    const float l = length(a);
    return l > 1e-6f ? a * (1.f / l) : fallback;
}
inline V3 lerp(V3 a, V3 b, float t) { return a + (b - a) * t; }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
constexpr float kPi = 3.14159265358979f;
constexpr float kDeg = kPi / 180.f;
// The direction a yaw / pitch (radians) looks along: the renderer's FreeFlyCamera (yaw = atan2(x, z), pitch = asin(y)).
inline V3 direction(float yaw, float pitch) {
    return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
}
inline float yaw_of(V3 d) { return std::atan2(d.x, d.z); }
inline float pitch_of(V3 d) { return std::asin(std::clamp(normalized(d).y, -1.f, 1.f)); }
// An angle moved by a whole number of turns to lie within half a turn of `near` (so a blend takes the short way round).
inline float unwrap(float angle, float around) {
    while (angle - around > kPi) angle -= 2.f * kPi;
    while (angle - around < -kPi) angle += 2.f * kPi;
    return angle;
}

// ------------------------------------------------------------------ eases
// How a key goes into the next one. `smooth` passes through every key on a curve (Catmull-Rom tangents across the neighbours,
// flat at the first and last key, so a move starts and stops softly); the others go straight to the next key with that timing;
// `hold` keeps the value until the next key (a jump there: a cut).
enum class Ease : std::uint8_t { smooth = 0, linear = 1, ease_in = 2, ease_out = 3, ease_in_out = 4, hold = 5 };
constexpr std::array<std::string_view, 6> kEaseNames{"Smooth", "Linear", "Ease In", "Ease Out", "Ease In Out", "Hold"};
constexpr std::array<std::string_view, 6> kEaseIds{"smooth", "linear", "ease_in", "ease_out", "ease_in_out", "hold"};
inline std::string_view ease_name(Ease e) { return kEaseNames[static_cast<std::size_t>(e)]; }
// The time warp of a straight ease (u, w in 0..1).
inline float ease_weight(Ease e, float u) {
    u = std::clamp(u, 0.f, 1.f);
    switch (e) {
    case Ease::linear: return u;
    case Ease::ease_in: return u * u * u;
    case Ease::ease_out: { const float v = 1.f - u; return 1.f - v * v * v; }
    case Ease::ease_in_out: return u < .5f ? 4.f * u * u * u : 1.f - std::pow(-2.f * u + 2.f, 3.f) * .5f;
    case Ease::hold: return 0.f;
    case Ease::smooth: return u * u * (3.f - 2.f * u);
    }
    return u;
}

// Cubic Hermite on a segment of length `dt` (seconds) with slopes per second.
inline float hermite(float p0, float m0, float p1, float m1, float u, float dt) {
    const float u2 = u * u, u3 = u2 * u;
    return (2.f * u3 - 3.f * u2 + 1.f) * p0 + (u3 - 2.f * u2 + u) * dt * m0 + (-2.f * u3 + 3.f * u2) * p1 + (u3 - u2) * dt * m1;
}
// The slope at the middle of three values at times t0 < t1 < t2 (the mean of the two chords; 0 at a turn so the curve does not
// overshoot a key that is a peak or a dip).
inline float catmull_slope(float v0, double t0, float v1, double t1, float v2, double t2) {
    const float a = (v1 - v0) / static_cast<float>(std::max(t1 - t0, 1e-6)), b = (v2 - v1) / static_cast<float>(std::max(t2 - t1, 1e-6));
    if (a * b <= 0.f) return 0.f;
    return (a + b) * .5f;
}

// ------------------------------------------------------------------ keys and tracks
// Every key has an id (stable across moves and undo) so the editor can keep a selection while keys are moved past each other.
struct KeyBase {
    std::uint32_t id = 0;
    double time = 0.0; // seconds from the recording's first frame
    Ease ease = Ease::smooth;
};

template <class Value>
struct Key : KeyBase {
    Value value{};
};

// Keys of one property, kept in time order (two keys never share a time: adding one at the time of another replaces it).
template <class Value>
struct Track {
    std::vector<Key<Value>> keys;

    bool empty() const { return keys.empty(); }
    std::size_t size() const { return keys.size(); }
    void sort() { std::stable_sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) { return a.time < b.time; }); }
    // The key at index i of the segment holding t: -1 before the first key, size() - 1 at / after the last.
    int segment(double t) const {
        const auto it = std::upper_bound(keys.begin(), keys.end(), t, [](double v, const auto& k) { return v < k.time; });
        return static_cast<int>(it - keys.begin()) - 1;
    }
    Key<Value>* find(std::uint32_t id) {
        for (auto& k : keys) if (k.id == id) return &k;
        return nullptr;
    }
    const Key<Value>* find(std::uint32_t id) const {
        for (const auto& k : keys) if (k.id == id) return &k;
        return nullptr;
    }
    // The key within `tolerance` seconds of t (the nearest), or nullptr.
    Key<Value>* key_near(double t, double tolerance) {
        Key<Value>* best = nullptr;
        double d = tolerance;
        for (auto& k : keys) if (std::abs(k.time - t) <= d) { d = std::abs(k.time - t); best = &k; }
        return best;
    }
    // Adds a key (or replaces the value of the one within half a frame of its time); returns its id.
    std::uint32_t set(double t, const Value& v, std::uint32_t& next_id, Ease ease = Ease::smooth, double same = 1.0 / 120.0) {
        if (auto* k = key_near(t, same)) { k->value = v; return k->id; }
        Key<Value> k;
        k.id = ++next_id;
        k.time = t;
        k.ease = ease;
        k.value = v;
        keys.push_back(k);
        sort();
        return k.id;
    }
    bool remove(std::uint32_t id) {
        const auto it = std::find_if(keys.begin(), keys.end(), [&](const auto& k) { return k.id == id; });
        if (it == keys.end()) return false;
        keys.erase(it);
        return true;
    }
};

// A number that blends (FOV, roll, speed, the look's values).
using FloatTrack = Track<float>;

// The value of a float track at t (`fallback` with no keys). Before the first key / after the last: that key's value.
inline float evaluate(const FloatTrack& track, double t, float fallback) {
    const auto& k = track.keys;
    if (k.empty()) return fallback;
    const int i = track.segment(t);
    if (i < 0) return k.front().value;
    if (i >= static_cast<int>(k.size()) - 1) return k.back().value;
    const auto& a = k[static_cast<std::size_t>(i)];
    const auto& b = k[static_cast<std::size_t>(i) + 1];
    const double dt = std::max(b.time - a.time, 1e-6);
    const float u = static_cast<float>((t - a.time) / dt);
    if (a.ease == Ease::hold) return a.value;
    if (a.ease != Ease::smooth) return lerp(a.value, b.value, ease_weight(a.ease, u));
    const float m0 = i > 0 ? catmull_slope(k[static_cast<std::size_t>(i) - 1].value, k[static_cast<std::size_t>(i) - 1].time, a.value, a.time, b.value, b.time) : 0.f;
    const float m1 = i + 2 < static_cast<int>(k.size())
                         ? catmull_slope(a.value, a.time, b.value, b.time, k[static_cast<std::size_t>(i) + 2].value, k[static_cast<std::size_t>(i) + 2].time)
                         : 0.f;
    return hermite(a.value, m0, b.value, m1, u, static_cast<float>(dt));
}

} // namespace skate3::replay::studio
