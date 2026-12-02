// SPDX-License-Identifier: GPL-3.0-only
// ==== replay ==== the take (take.hpp): ICELITE channels, their curves and the camera a key describes. research/REPLAY_EDITOR.md.
#include "skate3/replay/take.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <sstream>
#include <string>

namespace skate3::replay {


float length(V3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

namespace {
constexpr double kParamScale = 65535.0; // u16 interval ends (0.000015259022 = 1 / 65535)
std::uint16_t quantize(double p) { return static_cast<std::uint16_t>(std::clamp(std::lround(p * kParamScale), 0l, 65535l)); }

// ICELITETake::SetParameter 0x82C89A50: v = ((a t + b) t + c) t + d, a = -(2dv - (s0 + s1)), b = -(2 s0 - (3 dv - s1)), c = s0, d = v0.
float hermite(float v0, float v1, float s0, float s1, float t) {
    const float dv = v1 - v0;
    const float a = -(2.f * dv - (s0 + s1)), b = -(2.f * s0 - (3.f * dv - s1));
    return ((a * t + b) * t + s0) * t + v0;
}
// GetSlope 0x82C89828: a key shared with the neighbouring interval takes the non-uniform Catmull-Rom slope
// dvn * wNb + dv * wOwn (wOwn = sN / (sN + sI), wNb = sI / sN * (1 - wOwn)); a hard cut or a take end the chord dv.
// Scaled by the key's TANGENT_EYE / TANGENT_LOOK (default 1.0; the editor never writes it); CUBIC_EYE / CUBIC_LOOK
// (84 / 85, per interval, default 1) are never cleared by the editor, so the curve is always cubic.
float slope(float dv, std::optional<float> neighbour_dv, double own_size, double neighbour_size) {
    if (!neighbour_dv || own_size <= 0.0 || neighbour_size <= 0.0) return dv;
    const double own = neighbour_size / (neighbour_size + own_size);
    const double nb = own_size / neighbour_size * (1.0 - own);
    return static_cast<float>(*neighbour_dv * nb + dv * own);
}
float round_half_up(float v) { return std::floor(v + 0.5f); }

// Per-element access for the Hermite evaluation.
template <class K> constexpr int element_count();
template <> constexpr int element_count<CameraKey>() { return 8; }
template <> constexpr int element_count<TimeKey>() { return 1; }
template <> constexpr int element_count<ShakeKey>() { return 3; }
float& element(CameraKey& k, int e) {
    switch (e) {
    case 0: return k.eye.x; case 1: return k.eye.y; case 2: return k.eye.z;
    case 3: return k.look.x; case 4: return k.look.y; case 5: return k.look.z;
    case 6: return k.dutch; default: return k.lens;
    }
}
float& element(TimeKey& k, int) { return k.scale; }
float& element(ShakeKey& k, int e) { return e == 0 ? k.type : e == 1 ? k.amplitude : k.frequency; }
template <> constexpr int element_count<BrightnessKey>() { return 2; }
template <> constexpr int element_count<ContrastKey>() { return 2; }
template <> constexpr int element_count<SaturateKey>() { return 2; }
template <> constexpr int element_count<TintKey>() { return 4; }
float& element(BrightnessKey& k, int e) { return e == 0 ? k.near_value : k.far_value; }
float& element(ContrastKey& k, int e) { return e == 0 ? k.near_value : k.far_value; }
float& element(SaturateKey& k, int e) { return e == 0 ? k.near_value : k.far_value; }
float& element(TintKey& k, int e) { return e == 0 ? k.near_x : e == 1 ? k.near_y : e == 2 ? k.far_x : k.far_y; }
template <class K> float element_value(const K& k, int e) { return element(const_cast<K&>(k), e); }
// TIME_SCALE (25) has no CUBIC flag: linear between keys. SHAKE_TYPE (102) is an integer key element.
// INFERRED (replay-camera-menu): the colour elements are taken as linear too (no CUBIC_* interval element covers channels
// 18..22; the descriptors' cubicLinear field was not read). Only the editor's ReadEffects inside a ramp depends on it here.
template <class K> bool linear_element(int) { return false; }
template <> bool linear_element<TimeKey>(int) { return true; }
template <> bool linear_element<BrightnessKey>(int) { return true; }
template <> bool linear_element<ContrastKey>(int) { return true; }
template <> bool linear_element<SaturateKey>(int) { return true; }
template <> bool linear_element<TintKey>(int) { return true; }
template <class K> bool integer_element(int) { return false; }
template <> bool integer_element<TimeKey>(int) { return true; }
template <> bool integer_element<ShakeKey>(int e) { return e == 0; }
} // namespace

template <class K, class S>
int Channel<K, S>::at(double param) const {
    for (int i = 0; i + 1 < count(); ++i)
        if (param < end(i)) return i;
    return count() - 1;
}
template <class K, class S>
bool Channel<K, S>::hard_cut_after(int i) const {
    if (i < 0 || i + 1 >= count()) return true;
    return intervals[static_cast<std::size_t>(i)].key1 != intervals[static_cast<std::size_t>(i + 1)].key0;
}
template <class K, class S>
K Channel<K, S>::value_in(int i, double param) const {
    i = std::clamp(i, 0, count() - 1);
    const auto& in = intervals[static_cast<std::size_t>(i)];
    const double s = start(i), e = end(i), size = e - s;
    const float t = size > 0.0 ? static_cast<float>(std::clamp((param - s) / size, 0.0, 1.0)) : 0.f;
    const K& k0 = keys[static_cast<std::size_t>(in.key0)];
    const K& k1 = keys[static_cast<std::size_t>(in.key1)];
    K out = k0;
    const bool shared_before = i > 0 && !hard_cut_after(i - 1), shared_after = i + 1 < count() && !hard_cut_after(i);
    for (int el = 0; el < element_count<K>(); ++el) {
        const float v0 = element_value(k0, el), v1 = element_value(k1, el), dv = v1 - v0;
        float v;
        if (linear_element<K>(el)) v = v0 + dv * t;
        else {
            std::optional<float> before, after;
            double before_size = 0.0, after_size = 0.0;
            if (shared_before) {
                const auto& p = intervals[static_cast<std::size_t>(i - 1)];
                before = element_value(k0, el) - element_value(keys[static_cast<std::size_t>(p.key0)], el);
                before_size = start(i) - start(i - 1);
            }
            if (shared_after) {
                const auto& n = intervals[static_cast<std::size_t>(i + 1)];
                after = element_value(keys[static_cast<std::size_t>(n.key1)], el) - element_value(k1, el);
                after_size = end(i + 1) - end(i);
            }
            v = hermite(v0, v1, slope(dv, before, size, before_size), slope(dv, after, size, after_size), t);
        }
        element(out, el) = integer_element<K>(el) ? round_half_up(v) : v;
    }
    return out;
}
template <class K, class S>
bool Channel<K, S>::can_insert(double param, double frame_delta) const {
    if (intervals.empty() || !std::isfinite(param) || param <= 0.0 || param >= 1.0) return false;
    // ICELITETake stores boundaries as u16. Allow a full frame even if rounding
    // the two endpoints reduced their stored separation by one parameter unit.
    const auto point = quantize(param);
    const int i = at(param);
    const double begin = i == 0 ? 0.0 : intervals[static_cast<std::size_t>(i - 1)].end;
    const double finish = intervals[static_cast<std::size_t>(i)].end;
    const double gap = std::min(point - begin, finish - point);
    return gap > 0.0 && gap + 1.0 >= frame_delta * kParamScale;
}
template <class K, class S>
bool Channel<K, S>::insert(double param, bool hard, double frame_delta) {
    if (!can_insert(param, frame_delta)) return false;
    param = quantize(param) / kParamScale;
    const int i = at(param);
    const K v = value_in(i, param);
    auto& in = intervals[static_cast<std::size_t>(i)];
    Interval right = in;
    const int left_end = static_cast<int>(keys.size());
    keys.push_back(v);
    int right_start = left_end;
    if (hard) { right_start = static_cast<int>(keys.size()); keys.push_back(v); } // a hard cut: two keys (ChangeSize +2 keys, +1 interval)
    right.key0 = right_start;
    in.end = quantize(param);
    in.key1 = left_end;
    intervals.insert(intervals.begin() + i + 1, right);
    return true;
}
template <class K, class S>
void Channel<K, S>::harden(int i) {
    if (i < 0 || i >= count()) return;
    auto& in = intervals[static_cast<std::size_t>(i)];
    if (i > 0 && intervals[static_cast<std::size_t>(i - 1)].key1 == in.key0) { keys.push_back(keys[static_cast<std::size_t>(in.key0)]); in.key0 = static_cast<int>(keys.size()) - 1; }
    if (i + 1 < count() && intervals[static_cast<std::size_t>(i + 1)].key0 == in.key1) { keys.push_back(keys[static_cast<std::size_t>(in.key1)]); in.key1 = static_cast<int>(keys.size()) - 1; }
}
template <class K, class S>
void Channel<K, S>::remove_boundary(int i) {
    if (i < 0 || i + 1 >= count()) return;
    auto& in = intervals[static_cast<std::size_t>(i)];
    const auto& next = intervals[static_cast<std::size_t>(i + 1)];
    in.end = next.end;
    in.key1 = next.key1;
    intervals.erase(intervals.begin() + i + 1);
}
template <class K, class S>
void Channel<K, S>::reset(const K& k) {
    keys = {k, k};
    intervals = {Interval{}};
}
template struct Channel<CameraKey, CameraSelectors>;
template struct Channel<TimeKey, NoSelectors>;
template struct Channel<ShakeKey, NoSelectors>;
template struct Channel<BrightnessKey, OverrideSelector>;
template struct Channel<ContrastKey, OverrideSelector>;
template struct Channel<SaturateKey, OverrideSelector>;
template struct Channel<TintKey, OverrideSelector>;

CameraType camera_type(const CameraSelectors& s) { // GetCamera 0x82508CE8
    if (s.eye_space == 0) return s.look_avatar == 4 ? CameraType::follow : CameraType::game;
    if (s.eye_space != 1) return CameraType::tripod;
    return s.look_space == 1 ? CameraType::free : CameraType::tripod;
}

// GetAvatarPosition 0x82681870 for an AVATAR_* value v (v == 0: the camera anchor; v >= 1: scene avatar v - 1 = 0 CenterOfBoard,
// 1 ReplayCamera, 2 ReplayLookat, 3 FocusPlayer). Orientation: identity for 1 and 2 (GetAvatarOrientation 0x826813C0);
// INFERRED identity for the skater avatars too (the editor zeroes LOOK_X / LOOK_Y, only LOOK_Z = the height offset is used).
V3 avatar_position(int v, const Avatars& a) {
    switch (v) {
    case 2: return a.replay_camera;
    case 3: return a.replay_lookat;
    default: return a.hips; // 0 / 1 / 4: the skater (INFERRED: anchor and CenterOfBoard taken at the hips)
    }
}
V3 to_world(int space, int avatar, V3 v, const Avatars& a) { return space == 1 ? v : avatar_position(avatar, a) + v; } // 0 player, 1 world (TransformToWorld 0x82C8C470)
V3 to_space(int space, int avatar, V3 w, const Avatars& a) { return space == 1 ? w : w - avatar_position(avatar, a); }

CameraPose evaluate_camera(const Take& take, double param, const Avatars& a, int interval) {
    const int i = interval >= 0 && interval < take.camera.count() ? interval : take.camera.at(param);
    const auto& sel = take.camera.intervals[static_cast<std::size_t>(i)].selectors;
    const CameraKey k = take.camera.value_in(i, param);
    CameraPose pose;
    pose.eye = to_world(sel.eye_space, sel.eye_avatar, k.eye, a);
    pose.look = to_world(sel.look_space, sel.look_avatar, k.look, a);
    pose.dutch = k.dutch;
    pose.lens = std::clamp(k.lens, kReplayLensMin, kReplayLensMax); // CE: retail element 9 limits are 10..500 (ICELITEUserChannelLens::UpdateFrameEnd 0x82684C68)
    pose.avoid_static = sel.avoid_static != 0;
    return pose;
}
float lens_fov_degrees(float lens) { return 2.f * std::atan(15.960001f / lens) * 57.29578f; }

namespace {
// Text form: "take LENGTH PARAM START END" (doubles in hex bits), then per channel "channel NAME KEYS INTERVALS", a "k" line per key
// (its elements, float bits in hex) and an "i" line per interval (end, key0, key1, its selectors as integers).
template <class K> constexpr int text_elements() { return element_count<K>(); }
std::string hex32(float v) { char b[12]; std::snprintf(b, sizeof b, "%08x", std::bit_cast<std::uint32_t>(v)); return b; }
std::string hex64(double v) { char b[20]; std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(std::bit_cast<std::uint64_t>(v))); return b; }
float float_of(const std::string& h) { return std::bit_cast<float>(static_cast<std::uint32_t>(std::stoul(h, nullptr, 16))); }
double double_of(const std::string& h) { return std::bit_cast<double>(static_cast<std::uint64_t>(std::stoull(h, nullptr, 16))); }
std::vector<int> selector_values(const NoSelectors&) { return {}; }
std::vector<int> selector_values(const OverrideSelector& s) { return {s.on}; }
std::vector<int> selector_values(const CameraSelectors& s) { return {s.eye_space, s.look_space, s.eye_avatar, s.look_avatar, s.orbit_avatar, s.avoid_static}; }
void set_selectors(NoSelectors&, const std::vector<int>&) {}
void set_selectors(OverrideSelector& s, const std::vector<int>& v) { if (!v.empty()) s.on = v[0]; }
void set_selectors(CameraSelectors& s, const std::vector<int>& v) {
    if (v.size() < 6) return;
    s.eye_space = v[0]; s.look_space = v[1]; s.eye_avatar = v[2]; s.look_avatar = v[3]; s.orbit_avatar = v[4]; s.avoid_static = v[5];
}
template <class K, class S> void write_channel(std::ostringstream& out, const char* name, const Channel<K, S>& c) {
    out << "channel " << name << ' ' << c.keys.size() << ' ' << c.intervals.size() << '\n';
    for (const auto& k : c.keys) {
        out << 'k';
        for (int e = 0; e < element_count<K>(); ++e) out << ' ' << hex32(element_value(k, e));
        out << '\n';
    }
    for (const auto& in : c.intervals) {
        out << "i " << in.end << ' ' << in.key0 << ' ' << in.key1;
        for (const int v : selector_values(in.selectors)) out << ' ' << v;
        out << '\n';
    }
}
template <class K, class S> bool read_channel(std::istringstream& in, const char* name, Channel<K, S>& c) {
    std::string word, got;
    std::size_t keys = 0, intervals = 0;
    if (!(in >> word >> got >> keys >> intervals) || word != "channel" || got != name || keys > 100000 || intervals > 100000) return false;
    c.keys.assign(keys, K{});
    c.intervals.assign(intervals, typename Channel<K, S>::Interval{});
    for (auto& k : c.keys) {
        if (!(in >> word) || word != "k") return false;
        for (int e = 0; e < element_count<K>(); ++e) {
            std::string h;
            if (!(in >> h)) return false;
            element(k, e) = float_of(h);
        }
    }
    const auto selector_count = selector_values(S{}).size();
    for (auto& iv : c.intervals) {
        unsigned end = 0;
        if (!(in >> word >> end >> iv.key0 >> iv.key1) || word != "i" || end > 65535) return false;
        iv.end = static_cast<std::uint16_t>(end);
        std::vector<int> values(selector_count);
        for (auto& v : values) if (!(in >> v)) return false;
        set_selectors(iv.selectors, values);
        if (iv.key0 < 0 || iv.key1 < 0 || static_cast<std::size_t>(iv.key0) >= keys || static_cast<std::size_t>(iv.key1) >= keys) return false;
    }
    return !c.intervals.empty();
}
} // namespace

std::string take_text(const Take& t) {
    std::ostringstream out;
    out << "take " << hex64(t.length) << ' ' << hex64(t.param) << ' ' << hex64(t.start_head) << ' ' << hex64(t.end_head) << '\n';
    write_channel(out, "camera", t.camera);
    write_channel(out, "time", t.time);
    write_channel(out, "shake", t.shake);
    write_channel(out, "brightness", t.brightness);
    write_channel(out, "contrast", t.contrast);
    write_channel(out, "saturation", t.saturation);
    write_channel(out, "tint", t.tint);
    return out.str();
}
std::optional<Take> take_from_text(std::string_view text) {
    try {
        std::istringstream in{std::string(text)};
        std::string word, a, b, c, d;
        if (!(in >> word >> a >> b >> c >> d) || word != "take") return std::nullopt;
        Take t;
        t.length = double_of(a); t.param = double_of(b); t.start_head = double_of(c); t.end_head = double_of(d);
        if (!read_channel(in, "camera", t.camera) || !read_channel(in, "time", t.time) || !read_channel(in, "shake", t.shake)
            || !read_channel(in, "brightness", t.brightness) || !read_channel(in, "contrast", t.contrast) || !read_channel(in, "saturation", t.saturation)
            || !read_channel(in, "tint", t.tint))
            return std::nullopt;
        return t;
    } catch (const std::exception&) { return std::nullopt; }
}

} // namespace skate3::replay
