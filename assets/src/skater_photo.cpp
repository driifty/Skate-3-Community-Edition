#include "skate3/assets/skater_photo.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace skate3::assets {
namespace {
// skater_photo / photo_effects / cac_body fields (db.big field keys, research/CAS_SKATER_PHOTO.md 3).
constexpr std::uint64_t kName = 0x942AB8AEE4B414EDull;
constexpr std::uint64_t kEye = 0xC4C58FBAC3110A0Aull, kLookAt = 0x4E6809A1F98D140Eull, kUp = 0x5E92BA7F92DED45Aull;
constexpr std::uint64_t kFov = 0x7D4D6707B0A9DBE0ull, kNear = 0xDC0918318BABCF5Aull, kFar = 0x0D5D86EE00191ACCull;
constexpr std::uint64_t kClear = 0xA9D0E661C487506Cull, kBackground = 0x486F0AA534688275ull;
constexpr std::uint64_t kWidth = 0xEF42F81B54671521ull, kHeight = 0x2A7DB174EAAAF951ull, kMips = 0xEE1F29B12374EE72ull;
constexpr std::uint64_t kRenderLocation = 0x7E23D10785C43717ull, kPoseCas = 0xEE2537852C08E316ull;
constexpr std::uint64_t kLayers = 0x0D381BFD790DB130ull;     // photo_effects: Sk8::Render::PhotoEffectLayer[] (64-byte elements)
constexpr std::uint64_t kBodyAnimation = 0x249D0D4624998D68ull; // cac_body: the animation name

std::uint32_t be32(std::span<const std::uint8_t> b, std::size_t at) {
    if (at + 4 > b.size()) throw std::runtime_error("skater_photo: short attribute value");
    return std::uint32_t(b[at]) << 24 | std::uint32_t(b[at + 1]) << 16 | std::uint32_t(b[at + 2]) << 8 | b[at + 3];
}
float bef(std::span<const std::uint8_t> b, std::size_t at) { return std::bit_cast<float>(be32(b, at)); }
std::uint64_t be64(std::span<const std::uint8_t> b, std::size_t at) { return std::uint64_t(be32(b, at)) << 32 | be32(b, at + 4); }

const AttribValue* field(const AttribDatabase& db, const AttribCollection& c, std::uint64_t key) {
    const auto r = db.resolve_field(c, key);
    return r && r->value ? r->value : nullptr;
}
const AttribValue& require(const AttribDatabase& db, const AttribCollection& c, std::uint64_t key, const char* what) {
    if (const auto* v = field(db, c, key)) return *v;
    throw std::runtime_error(std::string("skater_photo: missing ") + what);
}
std::array<float, 3> vec3(const AttribValue& v) { return {bef(v.raw, 0), bef(v.raw, 4), bef(v.raw, 8)}; }
std::string collection_name(const AttribDatabase& db, const AttribCollection& c) {
    // Own `Name` (skater_photo, photo_effects) or `name` (render_locations, 0x9762E24B44E4FF5A); else the name table.
    for (const std::uint64_t key : {kName, 0x9762E24B44E4FF5Aull})
        if (const auto* n = c.own(key); n && n->is_text() && !n->text().empty()) return n->text();
    return db.name(c.key);
}
} // namespace

SkaterPhotoSpec load_skater_photo(const AttribDatabase& db, std::string_view photo, unsigned member) {
    const auto* base = db.find_collection("skater_photo", photo);
    if (!base) throw std::runtime_error("skater_photo: no record " + std::string(photo));
    // 827CB8E8: Snprintf("%s_%02u", Name, member) -> that collection when it exists, else the base record.
    const std::string base_name = collection_name(db, *base);
    char child_name[96];
    std::snprintf(child_name, sizeof child_name, "%s_%02u", base_name.c_str(), member);
    const auto* child = db.find_collection("skater_photo", child_name);
    const AttribCollection& c = child ? *child : *base;

    SkaterPhotoSpec s;
    s.name = child ? std::string(child_name) : base_name;
    s.eye = vec3(require(db, c, kEye, "eye"));
    s.look_at = vec3(require(db, c, kLookAt, "look-at"));
    if (const auto* v = field(db, c, kUp)) s.up = vec3(*v);
    s.fov_degrees = require(db, c, kFov, "fov").as_float();
    s.near_plane = require(db, c, kNear, "near plane").as_float();
    s.far_plane = require(db, c, kFar, "far plane").as_float();
    const auto& clear = require(db, c, kClear, "clear colour");
    s.clear_rgba = {bef(clear.raw, 4), bef(clear.raw, 8), bef(clear.raw, 12), bef(clear.raw, 0)};
    if (const auto* v = field(db, c, kBackground); v && v->is_text()) s.background = v->text();
    s.width = static_cast<std::uint32_t>(require(db, c, kWidth, "width").as_int32());
    s.height = static_cast<std::uint32_t>(require(db, c, kHeight, "height").as_int32());
    if (const auto* v = field(db, c, kMips)) s.mips = v->as_u32();
    if (const auto* v = field(db, c, kRenderLocation)) {
        const auto ref = v->refspec();
        s.render_location_key = ref.key;
        if (const auto* loc = db.find_collection(ref.class_key, ref.key)) s.render_location = collection_name(db, *loc);
    }
    if (const auto* v = field(db, c, kPoseCas); v && v->raw.size() >= 8) { // Attrib::Gen::ClassRefSpec_cac_body: u64 key, u64 0
        const std::uint64_t key = be64(v->raw, 0);
        if (const auto* body = db.find_collection(attrib_hash64("cac_body"), key)) {
            s.pose_body = collection_name(db, *body);
            if (const auto* a = field(db, *body, kBodyAnimation); a && a->is_text()) s.pose_animation = a->text();
        }
    }
    // photo_effects of the base key (8278E960: FindCollection(photo_effects class, request key)): the first type-1 layer is the
    // crop (827E35B8 takes every type-1 layer; the authored records have one). No layers: the whole frame.
    if (const auto* fx = db.find_collection(attrib_hash64("photo_effects"), base->key))
        if (const auto* layers = field(db, *fx, kLayers); layers && layers->array)
            for (const auto& item : layers->array->items)
                if (item.size() >= 32 && be32(item, 0) == 1u) {
                    s.crop = {bef(item, 16), bef(item, 20), bef(item, 24), bef(item, 28)};
                    break;
                }
    if (s.width == 0 || s.height == 0) throw std::runtime_error("skater_photo: " + s.name + " has no size");
    return s;
}

PhotoPixelRect photo_crop_pixels(const SkaterPhotoSpec::Rect& r, std::uint32_t tw, std::uint32_t th) {
    // 827E2020 scales by (w * 0.00078125, h * 0.0013888889); 827E2E30 rounds (int)(v + 0.5) and clips to the target.
    const float sx = static_cast<float>(tw) * 0.00078125f, sy = static_cast<float>(th) * 0.0013888889f;
    const auto round = [](float v) { return std::max(0, static_cast<int>(v + 0.5f)); };
    PhotoPixelRect p;
    p.x = std::min<std::uint32_t>(tw, static_cast<std::uint32_t>(round(r.x * sx)));
    p.y = std::min<std::uint32_t>(th, static_cast<std::uint32_t>(round(r.y * sy)));
    p.w = std::min<std::uint32_t>(tw - p.x, static_cast<std::uint32_t>(round(r.w * sx)));
    p.h = std::min<std::uint32_t>(th - p.y, static_cast<std::uint32_t>(round(r.h * sy)));
    return p;
}
std::array<float, 4> photo_crop_fractions(const SkaterPhotoSpec::Rect& r) {
    return {r.x / 1280.f, r.y / 720.f, (r.x + r.w) / 1280.f, (r.y + r.h) / 720.f};
}

std::vector<std::uint8_t> photo_extract(std::span<const std::uint8_t> rgba, std::uint32_t w, std::uint32_t h, PhotoPixelRect r,
                                        std::uint32_t ow, std::uint32_t oh) {
    if (rgba.size() < std::size_t(w) * h * 4 || r.w == 0 || r.h == 0 || r.x + r.w > w || r.y + r.h > h || ow == 0 || oh == 0)
        throw std::runtime_error("skater_photo: bad extract");
    std::vector<std::uint8_t> out(std::size_t(ow) * oh * 4);
    // Bilinear: output pixel centres mapped onto the crop's pixel centres (P: ApplyResizeFilter_Bilinear's exact sample
    // positions are not traced).
    const float fx = static_cast<float>(r.w) / ow, fy = static_cast<float>(r.h) / oh;
    for (std::uint32_t y = 0; y < oh; ++y) {
        const float sy = std::clamp((y + 0.5f) * fy - 0.5f, 0.f, static_cast<float>(r.h - 1));
        const auto y0 = static_cast<std::uint32_t>(sy), y1 = std::min(y0 + 1, r.h - 1);
        const float ty = sy - static_cast<float>(y0);
        for (std::uint32_t x = 0; x < ow; ++x) {
            const float sx = std::clamp((x + 0.5f) * fx - 0.5f, 0.f, static_cast<float>(r.w - 1));
            const auto x0 = static_cast<std::uint32_t>(sx), x1 = std::min(x0 + 1, r.w - 1);
            const float tx = sx - static_cast<float>(x0);
            const auto at = [&](std::uint32_t px, std::uint32_t py, int ch) {
                return static_cast<float>(rgba[(std::size_t(r.y + py) * w + (r.x + px)) * 4 + ch]);
            };
            for (int ch = 0; ch < 4; ++ch) {
                const float top = at(x0, y0, ch) + (at(x1, y0, ch) - at(x0, y0, ch)) * tx;
                const float bottom = at(x0, y1, ch) + (at(x1, y1, ch) - at(x0, y1, ch)) * tx;
                out[(std::size_t(y) * ow + x) * 4 + ch] = static_cast<std::uint8_t>(std::clamp(top + (bottom - top) * ty + 0.5f, 0.f, 255.f));
            }
        }
    }
    return out;
}

std::vector<std::uint8_t> photo_to_target_size(std::span<const std::uint8_t> rgba, std::uint32_t w, std::uint32_t h,
                                               std::uint32_t tw, std::uint32_t th) {
    if (rgba.size() < std::size_t(w) * h * 4 || w == 0 || h == 0) throw std::runtime_error("skater_photo: bad image");
    if (w == tw && h == th) return {rgba.begin(), rgba.begin() + std::size_t(w) * h * 4};
    std::vector<std::uint8_t> out(std::size_t(tw) * th * 4);
    for (std::uint32_t y = 0; y < th; ++y) {
        const double y0 = double(y) * h / th, y1 = double(y + 1) * h / th;
        for (std::uint32_t x = 0; x < tw; ++x) {
            const double x0 = double(x) * w / tw, x1 = double(x + 1) * w / tw;
            double sum[4]{}, area = 0;
            for (auto sy = static_cast<std::uint32_t>(y0); sy < std::min<double>(y1, h); ++sy) {
                const double wy = std::min<double>(sy + 1, y1) - std::max<double>(sy, y0);
                for (auto sx = static_cast<std::uint32_t>(x0); sx < std::min<double>(x1, w); ++sx) {
                    const double wgt = wy * (std::min<double>(sx + 1, x1) - std::max<double>(sx, x0));
                    for (int ch = 0; ch < 4; ++ch) sum[ch] += wgt * rgba[(std::size_t(sy) * w + sx) * 4 + ch];
                    area += wgt;
                }
            }
            for (int ch = 0; ch < 4; ++ch)
                out[(std::size_t(y) * tw + x) * 4 + ch] = static_cast<std::uint8_t>(std::clamp(sum[ch] / std::max(area, 1e-9) + 0.5, 0.0, 255.0));
        }
    }
    return out;
}

SaveTeamData::Slot team_photo_slot(std::span<const std::uint8_t> rgba, std::uint32_t w, std::uint32_t h) {
    if (rgba.size() != std::size_t(w) * h * 4) throw std::runtime_error("skater_photo: photo size mismatch");
    SaveTeamData::Slot s;
    s.width = w; s.height = h; s.format = kTeamPhotoFormatArgb; s.mips = 1;
    s.bytes.resize(rgba.size());
    for (std::size_t i = 0; i < rgba.size(); i += 4) { // A8R8G8B8 word, big-endian: A R G B
        s.bytes[i] = rgba[i + 3]; s.bytes[i + 1] = rgba[i]; s.bytes[i + 2] = rgba[i + 1]; s.bytes[i + 3] = rgba[i + 2];
    }
    return s;
}
std::optional<std::vector<std::uint8_t>> team_photo_rgba(const SaveTeamData::Slot& s) {
    if (s.width == 0 || s.height == 0 || s.format != kTeamPhotoFormatArgb || s.bytes.size() != std::size_t(s.width) * s.height * 4)
        return std::nullopt;
    std::vector<std::uint8_t> rgba(s.bytes.size());
    for (std::size_t i = 0; i < rgba.size(); i += 4) {
        rgba[i] = s.bytes[i + 1]; rgba[i + 1] = s.bytes[i + 2]; rgba[i + 2] = s.bytes[i + 3]; rgba[i + 3] = s.bytes[i];
    }
    return rgba;
}

PhotoCamera photo_camera(const std::array<float, 16>& m, const SkaterPhotoSpec& s) {
    using V = std::array<float, 3>;
    const auto sub = [](V a, V b) { return V{a[0] - b[0], a[1] - b[1], a[2] - b[2]}; };
    const auto cross = [](V a, V b) { return V{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; };
    const auto norm = [](V a) { const float l = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); return l > 0.f ? V{a[0] / l, a[1] / l, a[2] / l} : a; };
    V axis[3];
    for (int c = 0; c < 3; ++c) axis[c] = norm(V{m[c * 4], m[c * 4 + 1], m[c * 4 + 2]});
    const V origin{m[12], m[13], m[14]};
    // RotY(pi / 2) row vectors: data = (local z, local y, -local x), so a data vector d is the local (-d.z, d.y, d.x).
    const auto to_world_dir = [&](V d) {
        const float l[3] = {-d[2], d[1], d[0]};
        V w{};
        for (int c = 0; c < 3; ++c) for (int k = 0; k < 3; ++k) w[k] += axis[c][k] * l[c];
        return w;
    };
    PhotoCamera cam;
    const V eye = to_world_dir(s.eye);
    cam.position = {origin[0] + eye[0], origin[1] + eye[1], origin[2] + eye[2]};
    // LookAtRH (827E3838): z = normalize(eye - look_at), x = normalize(up x z), y = z x x.
    const V z = norm(sub(s.eye, s.look_at));
    const V x = norm(cross(s.up, z));
    const V y = cross(z, x);
    cam.forward = norm(to_world_dir(z)); // towards the skater (research/CAS_SKATER_PHOTO.md 3: the direction of view is I)
    cam.up = norm(to_world_dir(y));
    cam.host_fov_y = 2.f * std::atan(s.fov_degrees * 3.14159265358979f / 180.f * 2.f / 3.14159265358979f);
    return cam;
}

} // namespace skate3::assets
