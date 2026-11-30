// SPDX-License-Identifier: GPL-3.0-only
// ==== replay studio ==== project.hpp. HOST (Community Edition).
#include "skate3/replay/studio/project.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace skate3::replay::studio {

float speed_at(const Project& p, double t) { return std::clamp(evaluate(p.speed, t, 100.f), kSpeedMin, kSpeedMax); }

Frame evaluate(const Project& p, double t, const SubjectSource& subject, const PresetLookup& presets) {
    Frame f;
    f.camera = evaluate_camera(p.camera, t, subject);
    f.camera = apply_shake(f.camera, evaluate_shake(p.shake, t), t);
    f.look = evaluate_look(p.look, t);
    // FX clips, lower lanes first, each laid over what is there at its strength
    std::vector<const FxClip*> active;
    for (const auto& c : p.fx) if (clip_weight(c, t) > 0.f) active.push_back(&c);
    std::stable_sort(active.begin(), active.end(), [](const FxClip* a, const FxClip* b) { return a->lane < b->lane; });
    for (const auto* c : active)
        if (const auto* preset = presets ? presets(c->preset) : nullptr) f.look = apply_preset(f.look, *preset, clip_weight(*c, t));
    f.speed = speed_at(p, t);
    return f;
}

double advance(const Project& p, double t, double seconds) {
    if (p.speed.empty()) return t + seconds;
    // sub-steps of at most 1/240 s of playback, so a speed ramp is followed closely
    const int steps = std::max(1, static_cast<int>(std::ceil(std::abs(seconds) * 240.0)));
    const double h = seconds / steps;
    for (int i = 0; i < steps; ++i) t += h * speed_at(p, t) / 100.0;
    return t;
}

double play_length(const Project& p) {
    const double a = p.in_point(), b = p.out_point();
    if (b <= a) return 0.0;
    if (p.speed.empty()) return b - a;
    double total = 0.0;
    const int steps = std::max(16, static_cast<int>((b - a) * 120.0));
    const double h = (b - a) / steps;
    for (int i = 0; i < steps; ++i) total += h * 100.0 / speed_at(p, a + (i + .5) * h);
    return total;
}

std::string ease_id(Ease e) { return std::string(kEaseIds[static_cast<std::size_t>(e)]); }
std::optional<Ease> ease_from_id(std::string_view id) {
    for (std::size_t i = 0; i < kEaseIds.size(); ++i) if (kEaseIds[i] == id) return static_cast<Ease>(i);
    return std::nullopt;
}

// ------------------------------------------------------------------ the file
namespace {

json::Value vec(V3 v) {
    auto a = json::Value::array();
    a.push(v.x); a.push(v.y); a.push(v.z);
    return a;
}
V3 vec(const json::Value* v, V3 fallback) {
    if (!v || !v->is_array() || v->a.size() != 3) return fallback;
    return {static_cast<float>(v->a[0].n), static_cast<float>(v->a[1].n), static_cast<float>(v->a[2].n)};
}
json::Value key_base(const KeyBase& k) {
    auto o = json::Value::object();
    o.set("id", k.id);
    o.set("time", k.time);
    o.set("ease", ease_id(k.ease));
    return o;
}
template <class Value>
void read_base(const json::Value& o, Key<Value>& k, std::uint32_t& next_id) {
    k.id = static_cast<std::uint32_t>(o.number("id", 0.0));
    if (k.id == 0) k.id = next_id + 1;
    next_id = std::max(next_id, k.id);
    k.time = o.number("time", 0.0);
    k.ease = ease_from_id(o.string("ease", "smooth")).value_or(Ease::smooth);
}
const json::Value& array_of(const json::Value& root, std::string_view key) {
    static const json::Value empty = json::Value::array();
    const auto* v = root.get(key);
    if (!v) return empty;
    if (!v->is_array()) throw std::runtime_error("\"" + std::string(key) + "\" must be a list");
    return *v;
}

} // namespace

json::Value project_json(const Project& p) {
    auto root = json::Value::object();
    root.set("format", "skate3-replay-edit");
    root.set("version", 1);
    root.set("length", p.length);
    root.set("in", p.in);
    root.set("out", p.out);
    root.set("next_id", p.next_id);
    auto& cams = root.set("camera", json::Value::array());
    for (const auto& k : p.camera.keys) {
        auto o = key_base(k);
        const auto& v = k.value;
        o.set("mode", std::string(kCamModeIds[static_cast<std::size_t>(v.mode)]));
        o.set("offset", vec(v.offset));
        o.set("yaw", v.yaw);
        o.set("pitch", v.pitch);
        o.set("aim", vec(v.aim));
        o.set("roll", v.roll);
        o.set("fov", v.fov);
        o.set("smoothing", v.smoothing);
        o.set("cut", v.cut);
        o.set("avoid_walls", v.avoid_walls);
        cams.push(std::move(o));
    }
    auto& shakes = root.set("shake", json::Value::array());
    for (const auto& k : p.shake.keys) {
        auto o = key_base(k);
        o.set("amount", k.value.amount);
        o.set("speed", k.value.speed);
        shakes.push(std::move(o));
    }
    auto& speeds = root.set("speed", json::Value::array());
    for (const auto& k : p.speed.keys) {
        auto o = key_base(k);
        o.set("percent", k.value);
        speeds.push(std::move(o));
    }
    auto& looks = root.set("look", json::Value::array());
    for (const auto& k : p.look.keys) {
        auto o = key_base(k);
        for (const auto& f : kLookFields)
            if (k.value.*f.member != f.neutral) o.set(f.id, k.value.*f.member);
        if (!k.value.lut.empty()) o.set("lut", k.value.lut);
        if (!k.value.overlay.empty()) o.set("overlay", k.value.overlay);
        looks.push(std::move(o));
    }
    auto& clips = root.set("fx", json::Value::array());
    for (const auto& c : p.fx) {
        auto o = json::Value::object();
        o.set("id", c.id);
        o.set("preset", c.preset);
        o.set("start", c.start);
        o.set("end", c.end);
        o.set("intensity", c.intensity);
        o.set("fade_in", c.fade_in);
        o.set("fade_out", c.fade_out);
        o.set("lane", c.lane);
        if (c.shot) o.set("shot", true);
        if (!c.enabled) o.set("enabled", false);
        clips.push(std::move(o));
    }
    if (!(p.graphics == Graphics{})) root.set("graphics", graphics_json(p.graphics));
    return root;
}

Project project_from_json(const json::Value& root) {
    if (!root.is_object() || root.string("format") != "skate3-replay-edit") throw std::runtime_error("not a replay edit file");
    if (root.number("version", 0.0) > 1.0) throw std::runtime_error("made by a newer version of the game");
    Project p;
    p.length = root.number("length", 0.0);
    p.in = root.number("in", 0.0);
    p.out = root.number("out", 0.0);
    p.next_id = static_cast<std::uint32_t>(root.number("next_id", 0.0));
    for (const auto& o : array_of(root, "camera").a) {
        Key<CameraValue> k;
        read_base(o, k, p.next_id);
        auto& v = k.value;
        const auto mode = o.string("mode", "orbit");
        bool found = false;
        for (std::size_t i = 0; i < kCamModeIds.size(); ++i) if (kCamModeIds[i] == mode) { v.mode = static_cast<CamMode>(i); found = true; }
        if (!found) throw std::runtime_error("camera key with an unknown mode \"" + mode + "\"");
        v.offset = vec(o.get("offset"), v.offset);
        v.yaw = static_cast<float>(o.number("yaw", 0.0));
        v.pitch = static_cast<float>(o.number("pitch", 0.0));
        v.aim = vec(o.get("aim"), v.aim);
        v.roll = static_cast<float>(o.number("roll", 0.0));
        v.fov = std::clamp(static_cast<float>(o.number("fov", 60.0)), kFovMin, kFovMax);
        v.smoothing = std::clamp(static_cast<float>(o.number("smoothing", 0.0)), 0.f, 3.f);
        v.cut = o.boolean("cut", false);
        v.avoid_walls = o.boolean("avoid_walls", true);
        p.camera.keys.push_back(k);
    }
    for (const auto& o : array_of(root, "shake").a) {
        Key<ShakeValue> k;
        read_base(o, k, p.next_id);
        k.value.amount = static_cast<float>(o.number("amount", 0.0));
        k.value.speed = static_cast<float>(o.number("speed", 1.0));
        p.shake.keys.push_back(k);
    }
    for (const auto& o : array_of(root, "speed").a) {
        Key<float> k;
        read_base(o, k, p.next_id);
        k.value = std::clamp(static_cast<float>(o.number("percent", 100.0)), kSpeedMin, kSpeedMax);
        p.speed.keys.push_back(k);
    }
    for (const auto& o : array_of(root, "look").a) {
        Key<Look> k;
        read_base(o, k, p.next_id);
        for (const auto& f : kLookFields) k.value.*f.member = std::clamp(static_cast<float>(o.number(f.id, f.neutral)), f.min, f.max);
        k.value.lut = o.string("lut");
        k.value.overlay = o.string("overlay");
        p.look.keys.push_back(k);
    }
    for (const auto& o : array_of(root, "fx").a) {
        FxClip c;
        c.id = static_cast<std::uint32_t>(o.number("id", 0.0));
        if (c.id == 0) c.id = p.next_id + 1;
        p.next_id = std::max(p.next_id, c.id);
        c.preset = o.string("preset");
        c.start = o.number("start", 0.0);
        c.end = o.number("end", c.start + 1.0);
        c.intensity = std::clamp(static_cast<float>(o.number("intensity", 1.0)), 0.f, 1.f);
        c.fade_in = std::max(0.f, static_cast<float>(o.number("fade_in", 0.0)));
        c.fade_out = std::max(0.f, static_cast<float>(o.number("fade_out", 0.0)));
        c.lane = std::clamp(static_cast<int>(o.number("lane", 0.0)), 0, 7);
        c.shot = o.boolean("shot", false);
        c.enabled = o.boolean("enabled", true);
        p.fx.push_back(c);
    }
    if (const auto* g = root.get("graphics")) p.graphics = graphics_from_json(*g);
    p.camera.sort();
    p.shake.sort();
    p.speed.sort();
    p.look.sort();
    return p;
}

} // namespace skate3::replay::studio
