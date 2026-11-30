// SPDX-License-Identifier: GPL-3.0-only
// ==== replay studio ==== the look, FX packs and FX clips (fx.hpp). HOST (Community Edition).
#include "skate3/replay/studio/fx.hpp"

#include "skate3/io/long_path.hpp"
#include "skate3/replay/studio/json.hpp"

#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace skate3::replay::studio {

const LookField* look_field(std::string_view id) {
    for (const auto& f : kLookFields) if (f.id == id) return &f;
    return nullptr;
}

Look lerp(const Look& a, const Look& b, float t) {
    Look out = a;
    for (const auto& f : kLookFields) out.*f.member = studio::lerp(a.*f.member, b.*f.member, t);
    if (t >= .5f || a.lut.empty()) out.lut = b.lut.empty() ? a.lut : b.lut;
    if (t >= .5f || a.overlay.empty()) out.overlay = b.overlay.empty() ? a.overlay : b.overlay;
    return out;
}

Look evaluate_look(const LookTrack& track, double t) {
    const auto& k = track.keys;
    if (k.empty()) return {};
    const int i = track.segment(t);
    if (i < 0) return k.front().value;
    if (i >= static_cast<int>(k.size()) - 1) return k.back().value;
    const auto ia = static_cast<std::size_t>(i);
    const auto& a = k[ia];
    const auto& b = k[ia + 1];
    if (a.ease == Ease::hold) return a.value;
    const double dt = std::max(b.time - a.time, 1e-6);
    const float u = static_cast<float>((t - a.time) / dt);
    if (a.ease != Ease::smooth) return lerp(a.value, b.value, ease_weight(a.ease, u));
    // smooth: each number on its own Catmull-Rom curve through the keys (as a FloatTrack would)
    Look out = lerp(a.value, b.value, u);
    for (const auto& f : kLookFields) {
        const float va = a.value.*f.member, vb = b.value.*f.member;
        const float m0 = ia > 0 ? catmull_slope(k[ia - 1].value.*f.member, k[ia - 1].time, va, a.time, vb, b.time) : 0.f;
        const float m1 = ia + 2 < k.size() ? catmull_slope(va, a.time, vb, b.time, k[ia + 2].value.*f.member, k[ia + 2].time) : 0.f;
        out.*f.member = std::clamp(hermite(va, m0, vb, m1, u, static_cast<float>(dt)), f.min, f.max);
    }
    return out;
}

// ------------------------------------------------------------------ packs
namespace {

bool valid_id(std::string_view id) {
    if (id.empty() || id.size() > 64) return false;
    return std::all_of(id.begin(), id.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.'; });
}

std::string lower_id(std::string s) {
    std::string out;
    for (char c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.') out.push_back(c);
        else if (c == ' ' && !out.empty() && out.back() != '-') out.push_back('-');
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out;
}

// A file a pack names: relative, inside the pack (no "..", no drive / root).
bool safe_relative(std::string_view file) {
    if (file.empty() || file.size() > 200) return false;
    const std::filesystem::path p{std::string(file)};
    if (p.is_absolute() || p.has_root_name() || p.has_root_directory()) return false;
    for (const auto& part : p) if (part == "..") return false;
    return true;
}

V3 vec3(const json::Value* v, V3 fallback) {
    if (!v || !v->is_array() || v->a.size() != 3) return fallback;
    for (const auto& e : v->a) if (!e.is_number()) return fallback;
    return {static_cast<float>(v->a[0].n), static_cast<float>(v->a[1].n), static_cast<float>(v->a[2].n)};
}

CamMode cam_mode(std::string_view id, CamMode fallback) {
    for (std::size_t i = 0; i < kCamModeIds.size(); ++i) if (kCamModeIds[i] == id) return static_cast<CamMode>(i);
    return fallback;
}

std::string read_text(const std::filesystem::path& file) {
    skate3::io::ifstream in(file, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + file.filename().string());
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

// What a pack's file reference becomes: "<pack>/<file>", checked to be there.
std::string pack_ref(const FxPack& pack, const std::string& file, std::string_view what) {
    if (file.empty()) return {};
    if (!safe_relative(file)) throw std::runtime_error(std::string(what) + " \"" + file + "\" must be a file inside the pack");
    const auto rel = std::filesystem::path(file).make_preferred(); // "\?\" long paths take no '/'
    if (!skate3::io::is_regular_file(pack.folder / "mod" / rel) && !skate3::io::is_regular_file(pack.folder / rel))
        throw std::runtime_error(std::string(what) + " \"" + file + "\" is not in the pack");
    return pack.id + "/" + file;
}

} // namespace

FxPack load_fx_pack(const std::filesystem::path& folder) {
    const auto info_path = folder / "info.json";
    if (!skate3::io::is_regular_file(info_path)) throw std::runtime_error("no info.json");
    json::Value info;
    try { info = json::parse(read_text(info_path)); }
    catch (const std::exception& e) { throw std::runtime_error(std::string("info.json ") + e.what()); }
    if (!info.is_object()) throw std::runtime_error("info.json must hold a JSON object");
    const auto type = info.string("type", "replay_fx");
    if (type != "replay_fx") throw std::runtime_error("info.json type is \"" + type + "\", not \"replay_fx\"");
    FxPack pack;
    pack.folder = folder;
    pack.id = info.string("id", lower_id(folder.filename().string()));
    if (!valid_id(pack.id)) throw std::runtime_error("pack id \"" + pack.id + "\": use a-z, 0-9, '-', '_' or '.'");
    if (pack.id == "builtin") throw std::runtime_error("the pack id \"builtin\" is the game's own");
    pack.name = info.string("name", pack.id);
    pack.author = info.string("author");
    pack.version = info.string("version");
    pack.description = info.string("description");
    if (const auto* presets = info.get("presets"); presets && presets->is_array()) {
        for (const auto& p : presets->a) {
            if (!p.is_object()) throw std::runtime_error("each preset must be a JSON object");
            FxPreset preset;
            const auto local = p.string("id", lower_id(p.string("name")));
            if (!valid_id(local)) throw std::runtime_error("preset id \"" + local + "\": use a-z, 0-9, '-', '_' or '.'");
            preset.id = pack.id + "/" + local;
            preset.name = p.string("name", local);
            preset.category = p.string("category", "Effects");
            preset.description = p.string("description");
            if (const auto* look = p.get("look"); look && look->is_object()) {
                for (const auto& [key, value] : look->o) {
                    const auto* f = look_field(key);
                    if (!f) throw std::runtime_error("preset \"" + local + "\": unknown look value \"" + key + "\"");
                    if (!value.is_number()) throw std::runtime_error("preset \"" + local + "\": \"" + key + "\" must be a number");
                    preset.values.emplace_back(f, std::clamp(static_cast<float>(value.n), f->min, f->max));
                }
            }
            preset.lut = pack_ref(pack, p.string("lut"), "lut");
            preset.overlay = pack_ref(pack, p.string("overlay"), "overlay");
            if (const auto* v = p.get("lut_strength"); v && v->is_number()) preset.lut_strength = std::clamp(static_cast<float>(v->n), 0.f, 1.f);
            if (const auto* v = p.get("overlay_opacity"); v && v->is_number()) preset.overlay_opacity = std::clamp(static_cast<float>(v->n), 0.f, 1.f);
            for (const auto& other : pack.presets)
                if (other.id == preset.id) throw std::runtime_error("two presets are called \"" + local + "\"");
            pack.presets.push_back(std::move(preset));
        }
    }
    if (const auto* cameras = info.get("cameras"); cameras && cameras->is_array()) {
        for (const auto& c : cameras->a) {
            if (!c.is_object()) throw std::runtime_error("each camera must be a JSON object");
            CameraPreset cam;
            const auto local = c.string("id", lower_id(c.string("name")));
            if (!valid_id(local)) throw std::runtime_error("camera id \"" + local + "\": use a-z, 0-9, '-', '_' or '.'");
            cam.id = pack.id + "/" + local;
            cam.name = c.string("name", local);
            cam.description = c.string("description");
            const auto mode = c.string("mode", "orbit");
            cam.camera.mode = cam_mode(mode, static_cast<CamMode>(255));
            if (cam.camera.mode == static_cast<CamMode>(255)) throw std::runtime_error("camera \"" + local + "\": unknown mode \"" + mode + "\"");
            cam.camera.offset = vec3(c.get("offset"), cam.camera.offset);
            cam.camera.aim = vec3(c.get("aim"), cam.camera.aim);
            cam.camera.yaw = static_cast<float>(c.number("yaw", 0.0)) * kDeg;
            cam.camera.pitch = static_cast<float>(c.number("pitch", 0.0)) * kDeg;
            cam.camera.roll = static_cast<float>(c.number("roll", 0.0)) * kDeg;
            cam.camera.fov = std::clamp(static_cast<float>(c.number("fov", 60.0)), kFovMin, kFovMax);
            cam.camera.smoothing = std::clamp(static_cast<float>(c.number("smoothing", 0.0)), 0.f, 3.f);
            if (const auto* s = c.get("shake"); s && s->is_object())
                cam.shake = ShakeValue{std::clamp(static_cast<float>(s->number("amount", 0.0)), 0.f, 2.f), std::clamp(static_cast<float>(s->number("speed", 1.0)), .05f, 8.f)};
            cam.fx = c.string("fx");
            if (!cam.fx.empty() && cam.fx.find('/') == std::string::npos) cam.fx = pack.id + "/" + cam.fx; // a preset of this pack
            pack.cameras.push_back(std::move(cam));
        }
    }
    if (pack.presets.empty() && pack.cameras.empty()) throw std::runtime_error("info.json has no presets and no cameras");
    return pack;
}

std::vector<FxPack> load_fx_packs(const std::vector<std::filesystem::path>& roots, std::vector<std::string>* problems) {
    std::vector<FxPack> packs;
    for (const auto& root : roots) {
        std::error_code ec;
        if (root.empty() || !skate3::io::is_directory(root, ec)) continue;
        std::vector<std::filesystem::path> folders;
        for (skate3::io::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
            const auto folder = it->path();
            std::error_code fe;
            if (skate3::io::is_directory(folder, fe) && skate3::io::is_regular_file(folder / "info.json", fe)) folders.push_back(folder);
        }
        std::sort(folders.begin(), folders.end());
        for (const auto& folder : folders) {
            try {
                auto pack = load_fx_pack(folder);
                const bool dup = std::any_of(packs.begin(), packs.end(), [&](const FxPack& p) { return p.id == pack.id; });
                if (dup) { if (problems) problems->push_back(folder.filename().string() + ": a pack called \"" + pack.id + "\" is already loaded"); continue; }
                packs.push_back(std::move(pack));
            } catch (const std::exception& e) {
                if (problems) problems->push_back(folder.filename().string() + ": " + e.what());
            }
        }
    }
    return packs;
}

FxPack builtin_fx_pack() {
    FxPack pack;
    pack.id = "builtin";
    pack.name = "Community Edition";
    pack.author = "Skate 3 Community Edition";
    const auto preset = [&](std::string id, std::string name, std::string category, std::string description,
                            std::initializer_list<std::pair<std::string_view, float>> values) {
        FxPreset p;
        p.id = "builtin/" + id;
        p.name = std::move(name);
        p.category = std::move(category);
        p.description = std::move(description);
        for (const auto& [field, value] : values) p.values.emplace_back(look_field(field), value);
        pack.presets.push_back(std::move(p));
    };
    preset("fisheye", "Fisheye", "Lens", "A fisheye lens: bent edges, dark corners.", {{"fisheye", .75f}, {"vignette", .3f}});
    preset("vx", "VX Fisheye 4:3", "Lens", "The classic skate video look: a 4:3 frame through a fisheye.",
           {{"fisheye", .85f}, {"letterbox", 1.3333f}, {"vignette", .45f}, {"grain", .12f}, {"contrast", 1.08f}, {"saturation", 1.1f}, {"sharpen", .25f}});
    preset("camcorder", "Camcorder", "Film", "A home video tape: scan lines, colour bleed, grain.",
           {{"scanlines", .55f}, {"chromatic", .35f}, {"grain", .35f}, {"saturation", 1.2f}, {"sharpen", .2f}, {"letterbox", 1.3333f}});
    preset("film", "Film", "Film", "Warm film stock in a wide frame.",
           {{"grain", .3f}, {"temperature", .15f}, {"contrast", 1.1f}, {"vignette", .25f}, {"letterbox", 2.39f}});
    preset("black-white", "Black & White", "Colour", "No colour, more contrast, some grain.", {{"saturation", 0.f}, {"contrast", 1.25f}, {"grain", .25f}});
    preset("warm", "Warm", "Colour", "A late-afternoon warmth.", {{"temperature", .45f}, {"saturation", 1.1f}});
    preset("cool", "Cool", "Colour", "A cold, blue grade.", {{"temperature", -.45f}, {"tint", -.08f}, {"contrast", 1.05f}});
    preset("dream", "Dream", "Colour", "Soft and bright.", {{"bloom", 2.4f}, {"exposure", .35f}, {"saturation", .85f}, {"contrast", .9f}});
    preset("punchy", "Punchy", "Colour", "Strong colour and contrast.", {{"saturation", 1.45f}, {"contrast", 1.2f}, {"sharpen", .3f}});
    preset("scope", "Widescreen 2.39", "Frame", "Black bars for a cinema frame.", {{"letterbox", 2.39f}});
    preset("four-three", "4:3 Frame", "Frame", "Black bars at the sides for a 4:3 frame.", {{"letterbox", 1.3333f}});
    const auto camera = [&](std::string id, std::string name, std::string description, CamMode mode, V3 offset, float fov,
                            float smoothing, std::optional<ShakeValue> shake, std::string fx, float pitch = 0.f) {
        CameraPreset c;
        c.id = "builtin/" + id;
        c.name = std::move(name);
        c.description = std::move(description);
        c.camera.mode = mode;
        c.camera.offset = offset;
        c.camera.fov = fov;
        c.camera.smoothing = smoothing;
        c.camera.pitch = pitch;
        c.shake = shake;
        c.fx = std::move(fx);
        pack.cameras.push_back(std::move(c));
    };
    camera("filmer-fisheye", "Fisheye Filmer", "Close behind and low, a fisheye on a board: the classic follow line.", CamMode::follow,
           {.35f, -.15f, -1.5f}, 100.f, .12f, ShakeValue{.25f, 1.4f}, "builtin/vx");
    camera("filmer-long", "Long Lens Filmer", "Far off to the side on a long lens, smooth.", CamMode::follow, {3.5f, .6f, -5.5f}, 26.f, .35f,
           ShakeValue{.12f, .8f}, "");
    camera("orbit", "Orbit", "Circles the skater at a set distance.", CamMode::orbit, {0.f, 1.2f, -3.5f}, 60.f, 0.f, std::nullopt, "");
    camera("chase", "Chase", "Behind the skater, turning with them.", CamMode::follow, {0.f, .9f, -3.2f}, 70.f, .25f, std::nullopt, "");
    camera("tripod", "Tripod", "Stays where the camera is and turns to keep the skater in frame.", CamMode::tripod, {}, 55.f, .15f,
           std::nullopt, "");
    camera("head", "Head Cam (POV)", "Through the skater's eyes.", CamMode::head, {0.f, .05f, .12f}, 95.f, .05f, ShakeValue{.15f, 1.6f}, "",
           -8.f * kDeg);
    camera("game", "Game Camera", "The camera as it was while skating.", CamMode::game, {}, 60.f, 0.f, std::nullopt, "");
    return pack;
}

std::optional<std::filesystem::path> pack_file(const std::vector<FxPack>& packs, std::string_view ref) {
    const auto slash = ref.find('/');
    if (slash == std::string_view::npos) return std::nullopt;
    const auto id = ref.substr(0, slash), file = ref.substr(slash + 1);
    if (!safe_relative(file)) return std::nullopt;
    for (const auto& p : packs) {
        if (p.id != id || p.folder.empty()) continue;
        const auto rel = std::filesystem::path(std::string(file)).make_preferred();
        for (const auto& candidate : {p.folder / "mod" / rel, p.folder / rel})
            if (skate3::io::is_regular_file(candidate)) return candidate;
    }
    return std::nullopt;
}

Look apply_preset(const Look& base, const FxPreset& preset, float strength) {
    strength = std::clamp(strength, 0.f, 1.f);
    Look out = base;
    for (const auto& [f, value] : preset.values) {
        if (!f) continue;
        if (f->member == &Look::letterbox) { // a frame shape does not blend through other shapes: it is there or not
            if (strength >= .5f) out.letterbox = value;
            continue;
        }
        out.*f->member = studio::lerp(base.*f->member, value, strength);
    }
    if (!preset.lut.empty()) {
        out.lut = preset.lut;
        out.lut_strength = studio::lerp(base.lut == preset.lut ? base.lut_strength : 0.f, preset.lut_strength.value_or(1.f), strength);
    }
    if (!preset.overlay.empty()) {
        out.overlay = preset.overlay;
        out.overlay_opacity = studio::lerp(base.overlay == preset.overlay ? base.overlay_opacity : 0.f, preset.overlay_opacity.value_or(1.f), strength);
    }
    return out;
}

float clip_weight(const FxClip& c, double t) {
    if (!c.enabled || t < c.start || t > c.end || c.end <= c.start) return 0.f;
    float w = std::clamp(c.intensity, 0.f, 1.f);
    if (c.fade_in > 0.f) w *= static_cast<float>(std::clamp((t - c.start) / c.fade_in, 0.0, 1.0));
    if (c.fade_out > 0.f) w *= static_cast<float>(std::clamp((c.end - t) / c.fade_out, 0.0, 1.0));
    return w;
}

} // namespace skate3::replay::studio
