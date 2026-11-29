// SPDX-License-Identifier: GPL-3.0-only
// HOST (Community Edition): the reader of a custom map exported from Blender (custom_map.hpp, research/CUSTOM_MAPS.md).
#include "skate3/assets/custom_map.hpp"
#include "skate3/assets/xenos_texture.hpp"
#include "skate3/assets/zlib_inflate.hpp"
#include "skate3/io/long_path.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <stdexcept>

namespace skate3::assets::custom_map {
namespace {

[[noreturn]] void fail(const std::string& what) { throw std::runtime_error("custom map: " + what); }

struct Cursor {
    std::span<const std::uint8_t> data;
    std::size_t at = 0;
    std::span<const std::uint8_t> take(std::size_t n) {
        if (n > data.size() - at) fail("the file is cut short");
        const auto out = data.subspan(at, n);
        at += n;
        return out;
    }
    template <class T> T pod() {
        T value;
        std::memcpy(&value, take(sizeof(T)).data(), sizeof(T));
        return value;
    }
    std::uint32_t u32() { return pod<std::uint32_t>(); }
    float f32() { return pod<float>(); }
    std::string string() {
        const auto n = pod<std::uint16_t>();
        const auto bytes = take(n);
        return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }
    std::array<float, 3> vec3() { std::array<float, 3> v{}; for (float& c : v) c = f32(); return v; }
    bool done() const { return at == data.size(); }
};

float length(const std::array<float, 3>& v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

Texture picture_chunk(Cursor& chunk) {
    Texture t;
    t.name = "picture";
    t.width = chunk.u32();
    t.height = chunk.u32();
    const auto packed = chunk.u32();
    if (t.width == 0 || t.height == 0 || t.width > 4096 || t.height > 4096) fail("the map's picture has a bad size");
    t.rgba = zlib_decompress(chunk.take(packed), std::size_t(t.width) * t.height * 4);
    return t;
}

} // namespace

std::string Object::prop(std::string_view key, std::string_view fallback) const {
    const auto it = props.find(std::string(key));
    return it != props.end() && !it->second.empty() ? it->second : std::string(fallback);
}
float Object::number(std::string_view key, float fallback) const {
    const auto it = props.find(std::string(key));
    if (it == props.end() || it->second.empty()) return fallback;
    char* end = nullptr;
    const float value = std::strtof(it->second.c_str(), &end);
    return end != it->second.c_str() && std::isfinite(value) ? value : fallback;
}
bool Object::flag(std::string_view key) const {
    const auto text = prop(key);
    return !text.empty() && text != "0" && text != "false" && text != "False" && text != "off";
}
Object::Box Object::box() const {
    Box b;
    const std::array<const std::array<float, 3>*, 3> local{&x, &y, &z};
    for (std::size_t k = 0; k < 3; ++k) b.centre[k] = origin[k] + x[k] * centre[0] + y[k] * centre[1] + z[k] * centre[2];
    for (std::size_t a = 0; a < 3; ++a) {
        const float scale = length(*local[a]);
        b.half[a] = half[a] * scale;
        for (std::size_t k = 0; k < 3; ++k) b.axes[a][k] = scale > 1e-9f ? (*local[a])[k] / scale : (a == k ? 1.f : 0.f);
    }
    return b;
}
float Object::heading() const {
    // heading_forward(h) = (sin h, 0, cos h): the marker's local +Y in the ground plane
    if (std::fabs(y[0]) < 1e-6f && std::fabs(y[2]) < 1e-6f) return 0.f;
    return std::atan2(y[0], y[2]);
}

const Object* File::default_spawn() const {
    const Object* first = nullptr;
    for (const auto& o : objects) {
        if (o.role != "spawn") continue;
        if (o.flag("s3_default")) return &o;
        if (!first) first = &o;
    }
    return first;
}
std::vector<const Object*> File::children(const Object& parent) const {
    std::vector<const Object*> out;
    for (const auto& o : objects) if (o.parent == parent.name) out.push_back(&o);
    return out;
}

namespace {
// What a map file's chunks build up, one chunk at a time (parse and load read the same chunks).
struct Reading {
    File file;
    bool markers_only = false;
    std::vector<std::uint32_t> lite_source; // per kept LITE light: its index in the chunk (LITX is in that order)
    std::vector<Light> lite_extra;          // LITX's records, applied after the chunks
};
// The chunks a markers-only read takes (the title, sky and markers).
bool wanted(std::string_view tag, bool markers_only) { return !markers_only || tag == "INFO" || tag == "OBJS"; }

void read_chunk(Reading& reading, const std::string& tag, Cursor chunk) {
    File& file = reading.file;
    auto& lite_source = reading.lite_source;
    auto& lite_extra = reading.lite_extra;
    if (!wanted(tag, reading.markers_only)) return;
    if (tag == "TEXB") { // a map pack's textures (viewer/map_pack.cpp): stored as the GPU takes them, with their mips
        const auto count = chunk.u32();
        for (std::uint32_t i = 0; i < count; ++i) {
            Texture t;
            t.name = chunk.string();
            t.width = chunk.u32();
            t.height = chunk.u32();
            t.kind = chunk.u32();
            const auto format = chunk.u32(), levels = chunk.u32();
            if (t.width == 0 || t.height == 0 || t.width > 16384 || t.height > 16384) fail("texture " + t.name + " has a bad size");
            if (levels == 0 || levels > 15) fail("texture " + t.name + " has a bad number of levels");
            if (format == 0) { // RGBA8, level 0 only (the renderer makes its mips, as for an export's)
                for (std::uint32_t k = 0; k < levels; ++k) {
                    const auto w = chunk.u32(), h = chunk.u32(), n = chunk.u32();
                    const auto bytes = chunk.take(n);
                    if (k > 0) continue;
                    if (w != t.width || h != t.height || n != std::size_t(w) * h * 4) fail("texture " + t.name + " has a bad size");
                    t.rgba.assign(bytes.begin(), bytes.end());
                }
            } else if (format == 1 || format == 2) { // BC1 / BC3, rows bottom-up as Blender's (sampled as stored, like rgba)
                auto gpu = std::make_shared<GpuTexture>();
                gpu->format = format == 1 ? GpuTextureFormat::bc1 : GpuTextureFormat::bc3;
                gpu->width = t.width;
                gpu->height = t.height;
                const std::size_t block = format == 1 ? 8 : 16;
                for (std::uint32_t k = 0; k < levels; ++k) {
                    const auto w = chunk.u32(), h = chunk.u32(), n = chunk.u32();
                    if (w != std::max(t.width >> k, 1u) || h != std::max(t.height >> k, 1u) || n != std::size_t((w + 3) / 4) * ((h + 3) / 4) * block)
                        fail("texture " + t.name + " has a bad level " + std::to_string(k));
                    const auto bytes = chunk.take(n);
                    GpuTextureLevel level;
                    level.width = w;
                    level.height = h;
                    level.offset = gpu->data.size();
                    level.face_size = n;
                    gpu->data.insert(gpu->data.end(), bytes.begin(), bytes.end());
                    gpu->data.resize((gpu->data.size() + 15) & ~std::size_t{15}, 0);
                    gpu->levels.push_back(level);
                }
                t.original = std::move(gpu);
            } else fail("texture " + t.name + " is in a format this game does not know (" + std::to_string(format) + ")");
            file.textures.push_back(std::move(t));
        }
    } else if (tag == "LODS") { // a map pack's levels of detail (custom_map.hpp LodIsland)
        const auto count = chunk.u32();
        file.lod_cell_size = chunk.f32();
        file.lods.resize(count);
        for (auto& l : file.lods) {
            l.first_triangle = chunk.u32();
            l.triangle_count = chunk.u32();
            l.cell = chunk.u32();
            l.level = chunk.u32();
            l.from_distance = chunk.f32();
            l.to_distance = chunk.f32();
            l.minimum = chunk.vec3();
            l.maximum = chunk.vec3();
        }
    } else if (tag == "INFO") {
        file.title = chunk.string();
        file.sky = chunk.string();
        file.blend = chunk.string();
        file.blender_version = chunk.string();
    } else if (tag == "TEXS") {
        const auto count = chunk.u32();
        for (std::uint32_t i = 0; i < count; ++i) {
            Texture t;
            t.name = chunk.string();
            t.width = chunk.u32();
            t.height = chunk.u32();
            t.kind = chunk.u32();
            const auto packed = chunk.u32();
            if (t.width == 0 || t.height == 0 || t.width > 16384 || t.height > 16384) fail("texture " + t.name + " has a bad size");
            t.rgba = zlib_decompress(chunk.take(packed), std::size_t(t.width) * t.height * 4);
            file.textures.push_back(std::move(t));
        }
    } else if (tag == "MATS") {
        const auto count = chunk.u32();
        for (std::uint32_t i = 0; i < count; ++i) {
            Material m;
            m.name = chunk.string();
            m.albedo = chunk.pod<std::int32_t>();
            m.lightmap = chunk.pod<std::int32_t>();
            for (float& v : m.colour) v = chunk.f32();
            m.alpha_mode = chunk.u32();
            m.cutoff = chunk.f32();
            m.flags = chunk.u32();
            m.surface = chunk.string();
            file.materials.push_back(std::move(m));
        }
    } else if (tag == "MESH") {
        const auto vertices = chunk.u32(), indices = chunk.u32();
        file.vertices.resize(vertices);
        const auto vb = chunk.take(std::size_t(vertices) * sizeof(Vertex));
        if (vertices) std::memcpy(file.vertices.data(), vb.data(), vb.size());
        file.indices.resize(indices);
        const auto ib = chunk.take(std::size_t(indices) * 4);
        if (indices) std::memcpy(file.indices.data(), ib.data(), ib.size());
    } else if (tag == "COLL") {
        const auto count = chunk.u32();
        file.collision.resize(count);
        for (auto& t : file.collision)
            for (auto& p : t.points) p = chunk.vec3();
        for (auto& t : file.collision) t.material = chunk.u32();
        for (auto& t : file.collision) t.object = chunk.u32();
        for (auto& t : file.collision) t.flags = chunk.u32();
    } else if (tag == "RAIL") {
        const auto count = chunk.u32();
        for (std::uint32_t i = 0; i < count; ++i) {
            Rail r;
            r.name = chunk.string();
            r.type = chunk.string();
            r.closed = chunk.pod<std::uint8_t>() != 0;
            const auto points = chunk.u32();
            r.points.resize(points);
            for (auto& p : r.points) p = chunk.vec3();
            file.rails.push_back(std::move(r));
        }
    } else if (tag == "OBJS") {
        const auto count = chunk.u32();
        for (std::uint32_t i = 0; i < count; ++i) {
            Object o;
            o.name = chunk.string();
            o.role = chunk.string();
            o.parent = chunk.string();
            o.kind = chunk.string();
            o.origin = chunk.vec3();
            o.x = chunk.vec3();
            o.y = chunk.vec3();
            o.z = chunk.vec3();
            o.centre = chunk.vec3();
            o.half = chunk.vec3();
            const auto points = chunk.u32();
            o.points.resize(points);
            for (auto& p : o.points) p = chunk.vec3();
            o.fov = chunk.f32();
            const auto props = chunk.u32();
            for (std::uint32_t k = 0; k < props; ++k) {
                auto key = chunk.string();
                o.props[std::move(key)] = chunk.string();
            }
            file.objects.push_back(std::move(o));
        }
    } else if (tag == "PREV") {
        file.picture = picture_chunk(chunk);
    } else if (tag == "EMIS") { // emission per material, in MATS order (an older export has none: nothing glows)
        const auto count = chunk.u32();
        for (std::uint32_t i = 0; i < count; ++i) {
            std::array<float, 3> colour{};
            for (float& v : colour) v = chunk.f32();
            const float strength = chunk.f32();
            const auto texture = chunk.pod<std::int32_t>();
            if (i < file.materials.size()) {
                auto& m = file.materials[i];
                m.emission = colour;
                m.emission_strength = std::isfinite(strength) ? std::max(strength, 0.f) : 0.f;
                m.emission_texture = texture;
            }
        }
    } else if (tag == "LITE") {
        const auto count = chunk.u32();
        for (std::uint32_t i = 0; i < count; ++i) {
            Light l;
            l.position = chunk.vec3();
            l.size = chunk.f32();
            l.spot = chunk.u32() != 0;
            l.direction = chunk.vec3();
            if (std::isfinite(l.size) && std::isfinite(l.position[0]) && std::isfinite(l.position[1]) && std::isfinite(l.position[2])) {
                file.lights.push_back(l);
                lite_source.push_back(i);
            }
        }
    } else if (tag == "LITX") {
        const auto count = chunk.u32();
        for (std::uint32_t i = 0; i < count; ++i) {
            Light x;
            const auto flags = chunk.u32();
            x.blender = (flags & 1u) != 0;
            x.night_only = (flags & 2u) != 0;
            x.kind = chunk.u32();
            x.colour = chunk.vec3();
            x.watts = chunk.f32();
            x.radius = chunk.f32();
            x.spot_angle = chunk.f32();
            x.spot_blend = chunk.f32();
            x.half_u = chunk.vec3();
            x.half_v = chunk.vec3();
            x.cutoff = chunk.f32();
            lite_extra.push_back(x);
        }
    } else if (tag == "GLOW") {
        const auto count = chunk.u32();
        for (std::uint32_t i = 0; i < count; ++i) {
            Glow g;
            g.centre = chunk.vec3();
            g.radius = chunk.f32();
            g.colour = chunk.vec3();
            g.strength = chunk.f32();
            if (std::isfinite(g.radius) && g.radius > 0.f && std::isfinite(g.strength) && std::isfinite(g.centre[0]) &&
                std::isfinite(g.centre[1]) && std::isfinite(g.centre[2]))
                file.glows.push_back(g);
        }
    } // an unknown chunk is skipped (a newer exporter may add some)
}

File finish(Reading& reading) {
    File& file = reading.file;
    const auto& lite_source = reading.lite_source;
    const auto& lite_extra = reading.lite_extra;
    for (std::size_t k = 0; k < file.lights.size() && k < lite_source.size(); ++k) { // LITX's settings onto their LITE lights
        if (lite_source[k] >= lite_extra.size()) continue;
        const Light& x = lite_extra[lite_source[k]];
        const auto finite3 = [](const std::array<float, 3>& v) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); };
        if (!x.blender || x.kind > 2 || !finite3(x.colour) || !finite3(x.half_u) || !finite3(x.half_v) || !std::isfinite(x.watts) ||
            !std::isfinite(x.radius) || !std::isfinite(x.spot_angle) || !std::isfinite(x.spot_blend) || !std::isfinite(x.cutoff))
            continue; // an emissive object's (flags 0) or a damaged record: the LITE lamp as before
        Light& l = file.lights[k];
        l.blender = true;
        l.night_only = x.night_only;
        l.kind = x.kind;
        for (std::size_t c = 0; c < 3; ++c) l.colour[c] = std::max(x.colour[c], 0.f);
        l.watts = std::max(x.watts, 0.f);
        l.radius = std::max(x.radius, 0.f);
        l.spot_angle = std::clamp(x.spot_angle, 0.f, 3.14159265f);
        l.spot_blend = std::clamp(x.spot_blend, 0.f, 1.f);
        l.half_u = x.half_u;
        l.half_v = x.half_v;
        l.cutoff = std::max(x.cutoff, 0.f);
    }
    for (const auto& m : file.materials)
        if (m.albedo >= static_cast<std::int32_t>(file.textures.size()) || m.lightmap >= static_cast<std::int32_t>(file.textures.size()) ||
            m.emission_texture >= static_cast<std::int32_t>(file.textures.size()))
            fail("material " + m.name + " names a texture the file does not have");
    if (file.indices.size() % 3 != 0) fail("the drawn mesh is not a triangle list");
    for (const auto i : file.indices) if (i >= file.vertices.size()) fail("the drawn mesh has an index past its vertices");
    for (const auto& v : file.vertices) if (v.material >= file.materials.size()) fail("a vertex names a material the file does not have");
    for (const auto& t : file.collision) if (t.material >= file.materials.size()) fail("a collision triangle names a material the file does not have");
    if (!file.lods.empty()) { // every triangle in exactly one run, in order
        std::uint64_t next = 0;
        for (const auto& l : file.lods) {
            if (l.first_triangle != next || !(l.from_distance >= 0.f) || !(l.to_distance > l.from_distance)) fail("the levels of detail do not cover the mesh");
            next += l.triangle_count;
        }
        if (next * 3 != file.indices.size()) fail("the levels of detail do not cover the mesh");
    }
    return std::move(file);
}

// A map file on disk read a chunk at a time, so only the chunks wanted are read: a markers-only read or the picture skips the
// textures and the mesh. `each` gets each chunk's tag and size with the stream at its payload.
void each_chunk(const std::filesystem::path& path, const std::function<void(const std::string&, std::uint32_t, io::ifstream&)>& each) {
    io::ifstream in(path, std::ios::binary);
    if (!in) fail("cannot open " + path.string());
    in.seekg(0, std::ios::end);
    const auto file_size = static_cast<std::uint64_t>(in.tellg());
    const auto read = [&](std::uint64_t at, std::size_t n) {
        if (at > file_size || n > file_size - at) fail("the file is cut short");
        std::vector<std::uint8_t> out(n);
        in.clear();
        in.seekg(static_cast<std::streamoff>(at));
        if (n && !in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(n))) fail("the file could not be read");
        return out;
    };
    struct { std::uint64_t offset = 0, size = 0; } map{0, file_size};
    if (map.size < 12) fail("not a map file (no S3CM header)");
    const auto head = read(map.offset, 12);
    Cursor h{head};
    if (std::memcmp(h.take(4).data(), "S3CM", 4) != 0) fail("not a map file (no S3CM header)");
    const auto version = h.u32();
    if (version != format_version) fail("the file is version " + std::to_string(version) + ", this game reads version " + std::to_string(format_version));
    const auto chunks = h.u32();
    std::uint64_t at = 12;
    for (std::uint32_t c = 0; c < chunks; ++c) {
        if (map.size - at < 8) fail("the file is cut short");
        const auto header = read(map.offset + at, 8);
        const std::string tag(reinterpret_cast<const char*>(header.data()), 4);
        std::uint32_t size;
        std::memcpy(&size, header.data() + 4, 4);
        at += 8;
        if (size > map.size - at) fail("the file is cut short");
        in.clear();
        in.seekg(static_cast<std::streamoff>(map.offset + at));
        each(tag, size, in);
        at += size;
    }
}
std::vector<std::uint8_t> payload(io::ifstream& in, std::size_t size) {
    std::vector<std::uint8_t> out(size);
    if (size && !in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(size))) fail("the file could not be read");
    return out;
}

} // namespace

File parse(std::span<const std::uint8_t> bytes, bool markers_only) {
    Cursor in{bytes};
    if (bytes.size() < 12 || std::memcmp(in.take(4).data(), "S3CM", 4) != 0) fail("not a map file (no S3CM header)");
    const auto version = in.u32();
    if (version != format_version) fail("the file is version " + std::to_string(version) + ", this game reads version " + std::to_string(format_version));
    const auto chunks = in.u32();
    Reading r;
    r.markers_only = markers_only;
    for (std::uint32_t c = 0; c < chunks; ++c) {
        const auto tag_bytes = in.take(4);
        const std::string tag(reinterpret_cast<const char*>(tag_bytes.data()), 4);
        const auto size = in.u32();
        read_chunk(r, tag, Cursor{in.take(size)});
    }
    return finish(r);
}

File load(const std::filesystem::path& path, bool markers_only) {
    Reading r;
    r.markers_only = markers_only;
    each_chunk(path, [&](const std::string& tag, std::uint32_t size, io::ifstream& in) {
        if (!wanted(tag, markers_only)) return;
        const auto bytes = payload(in, size);
        read_chunk(r, tag, Cursor{bytes});
    });
    return finish(r);
}

std::optional<Texture> load_picture(const std::filesystem::path& path) {
    try {
        std::optional<Texture> out;
        each_chunk(path, [&](const std::string& tag, std::uint32_t size, io::ifstream& in) {
            if (out || tag != "PREV") return;
            const auto bytes = payload(in, size);
            Cursor chunk{bytes};
            out = picture_chunk(chunk);
        });
        return out;
    } catch (const std::exception&) {}
    return std::nullopt;
}

std::span<const Surface> surfaces() {
    // physics: Easy maps types 1..3 to the smooth profile, so the type matters most in Normal / Hardcore (surfaces.hpp).
    static constexpr Surface list[] = {
        {"concrete", 1, 4},      {"concrete_rough", 2, 2}, {"asphalt", 1, 3}, {"asphalt_rough", 2, 1}, {"brick", 2, 6},
        {"tile", 1, 4},          {"wood", 1, 5},           {"wood_ramp", 1, 5}, {"metal", 1, 9},       {"metal_grate", 2, 9},
        {"glass", 4, 4},         {"plastic", 1, 5},        {"grass", 5, 7},   {"dirt", 3, 7},          {"sand", 5, 7},
        {"gravel", 3, 6},        {"water", 12, 7},         {"stairs", 8, 4},  {"slippery", 4, 4},
    };
    return list;
}
const Surface& surface(std::string_view name) {
    for (const auto& s : surfaces()) if (s.name == name) return s;
    return surfaces().front();
}

std::vector<LodIsland> visual_lods(const File& file) {
    std::vector<LodIsland> out;
    if (file.lods.empty()) return out;
    // visual_map's rule: a blended material with no opacity at all is not drawn (its triangles are left out)
    const auto unseen = [&](std::uint32_t triangle) {
        const auto corner = file.indices[std::size_t{triangle} * 3];
        if (corner >= file.vertices.size()) return false;
        const auto m = file.vertices[corner].material;
        return m < file.materials.size() && file.materials[m].alpha_mode == 2 && file.materials[m].colour[3] < 0.5f / 255.f;
    };
    std::uint32_t dropped = 0;
    for (const auto& l : file.lods) {
        if (l.triangle_count && unseen(l.first_triangle)) { dropped += l.triangle_count; continue; } // (one material per run)
        LodIsland moved = l;
        moved.first_triangle -= dropped;
        out.push_back(moved);
    }
    return out;
}

SkateMap visual_map(const File& file, std::string name) {
    SkateMap map;
    map.version = 14;
    map.name = std::move(name);
    for (const auto& t : file.textures) {
        SkateTexture out;
        out.name = t.name;
        out.width = t.width;
        out.height = t.height;
        out.rgba = t.rgba;
        out.original = t.original; // a Skater XL map's stored BC data (skaterxl_map.hpp)
        map.textures.push_back(std::move(out));
    }
    // A plain colour is a 1 x 1 texture (the world path multiplies albedo by nothing else).
    const auto colour_texture = [&](const std::array<float, 4>& c, const std::string& material) {
        SkateTexture out;
        out.name = material + ":colour";
        out.width = out.height = 1;
        for (const float v : c) out.rgba.push_back(static_cast<std::uint8_t>(std::lround(std::clamp(std::sqrt(std::max(v, 0.f)), 0.f, 1.f) * 255.f)));
        out.rgba[3] = static_cast<std::uint8_t>(std::lround(std::clamp(c[3], 0.f, 1.f) * 255.f));
        map.textures.push_back(std::move(out));
        return static_cast<std::uint32_t>(map.textures.size()); // one-based
    };
    std::uint32_t white = 0; // one-based id of the shared 1 x 1 white texture, made on first use
    // ==== transparency ==== A blended surface's opacity is its albedo texel's alpha (map.frag: the renderer has no separate material
    // opacity). A material with an image on Base Color and its own Alpha below 1 (glass: Alpha 0.13, the image opaque) therefore
    // draws a copy of the image whose alpha is the image's x the material's; one copy per image and opacity, shared.
    std::map<std::pair<std::int32_t, int>, std::uint32_t> faded;
    const auto faded_texture = [&](std::int32_t texture, float opacity) {
        const int step = static_cast<int>(std::lround(std::clamp(opacity, 0.f, 1.f) * 255.f));
        const auto [slot, added] = faded.try_emplace({texture, step}, 0u);
        if (added) {
            SkateTexture t = map.textures[static_cast<std::size_t>(texture)];
            t.name += ":alpha" + std::to_string(step);
            for (std::size_t i = 3; i < t.rgba.size(); i += 4) t.rgba[i] = static_cast<std::uint8_t>((t.rgba[i] * step + 127) / 255);
            map.textures.push_back(std::move(t));
            slot->second = static_cast<std::uint32_t>(map.textures.size());
        }
        return slot->second;
    };
    std::vector<bool> unseen(file.materials.size()); // blended with no opacity at all (a collision-only helper): never drawn
    for (std::size_t index = 0; index < file.materials.size(); ++index) {
        const auto& m = file.materials[index];
        SkateMaterial out;
        out.name = m.name;
        out.colour = {m.colour[0], m.colour[1], m.colour[2]};
        out.roughness = 1.f;
        out.textures[0] = m.albedo >= 0 ? static_cast<std::uint32_t>(m.albedo) + 1 : colour_texture(m.colour, m.name);
        if (m.alpha_mode == 2) {
            unseen[index] = m.colour[3] < 0.5f / 255.f;
            if (m.albedo >= 0 && m.colour[3] < 0.999f && !unseen[index]) out.textures[0] = faded_texture(m.albedo, m.colour[3]);
        }
        // The lightmap slot: the image baked in Blender (occlusion), else plain white (open everywhere).
        if (m.lightmap >= 0) out.textures[1] = static_cast<std::uint32_t>(m.lightmap) + 1;
        else {
            if (!white) {
                SkateTexture t;
                t.name = "custom_map:white";
                t.width = t.height = 1;
                t.rgba = {255, 255, 255, 255};
                map.textures.push_back(std::move(t));
                white = static_cast<std::uint32_t>(map.textures.size());
            }
            out.textures[1] = white;
        }
        out.alpha_mode = m.alpha_mode;
        out.alpha_cutoff = m.cutoff;
        out.physics = surface(m.surface).physics;
        // surface detail (Skater XL maps): the Graphics Overhaul's Surface Detail path draws it (map.frag host_detail)
        const auto one_based = [&](std::int32_t t) { return t >= 0 && static_cast<std::size_t>(t) < file.textures.size() ? static_cast<std::uint32_t>(t) + 1 : 0u; };
        out.host_detail_normal = one_based(m.normal_texture);
        out.host_detail_mask = one_based(m.mask_texture);
        out.host_detail_height = one_based(m.height_texture);
        out.host_parallax = m.parallax;
        out.host_mask_layout = m.mask_layout;
        if (m.emissive() && m.alpha_mode != 2) {
            // ==== emission ==== a Principled BSDF's emission: the retail lit signs' program (material_incandescent default, effect
            // baseincandescent: i_diffuse x its authored m_params, unlit: bright by day and by night; viewer/src/retail_world.cpp
            // layout 8). Its i_diffuse is the emission image, else the emission colour at full brightness with its hue kept (an 8-bit
            // texture cannot hold more: strength x colour clipped to 1 bleached an orange to white); a strength below 1 dims it.
            // The program brightens i_diffuse about 5x in linear light in an open world (measured: (1, 0.45, 0.05) came out
            // (255, 255, 134) on screen), so the colour's brightest channel is set to 0.2: it reaches full brightness, the hue stays.
            constexpr float kIncandescentGain = 4.f; // 5 left the brightest channel at 220 / 255: 4 reaches full, so it blooms
            const float peak = std::max({m.emission[0], m.emission[1], m.emission[2], 1e-6f});
            const float scale = std::min(m.emission_strength, 1.f) / (peak * kIncandescentGain);
            const std::array<float, 4> glow{m.emission[0] * scale, m.emission[1] * scale, m.emission[2] * scale, 1.f};
            if (m.emission_texture >= 0) {
                // an image on Emission Color: a copy scaled by the same gain (stored values are the square root of the light)
                SkateTexture t = map.textures[static_cast<std::size_t>(m.emission_texture)];
                t.name = m.name + ":emission";
                const float k = std::sqrt(std::min(m.emission_strength, 1.f) / kIncandescentGain);
                for (std::size_t i = 0; i + 3 < t.rgba.size(); i += 4)
                    for (std::size_t c = 0; c < 3; ++c) t.rgba[i + c] = static_cast<std::uint8_t>(std::lround(t.rgba[i + c] * k));
                map.textures.push_back(std::move(t));
                out.textures[0] = static_cast<std::uint32_t>(map.textures.size());
            } else out.textures[0] = colour_texture(glow, m.name + ":emission");
            out.emissive = m.emission_strength;
            out.host_emissive = true;
            RetailMaterial retail;
            retail.shader = "incandescent.default";
            retail.bindings.push_back({"diffuse", out.textures[0], 0, false, false});
            retail.bindings.push_back({"lightmap", out.textures[1], 1, true, true});
            out.retail = std::move(retail);
            map.materials.push_back(std::move(out));
            continue;
        }
        out.host_sun_lit = true; // no retail lightmap: lit by the world's sun and sky (map.frag host_dynamic)
        // Opaque and cut-out materials draw with the retail worlds' own simple programs (the game's material
        // "environmentsimple.diffuse" / ".alphatest": diffuse x lightmap, the frame's exposure and tone curve, back faces
        // culled), found in the player's db.big by name when the world's materials are set up (viewer/src/retail_world.cpp).
        // A blended material keeps the renderer's plain path.
        if (m.alpha_mode != 2) {
            RetailMaterial retail;
            retail.shader = m.alpha_mode == 1 ? "environmentsimple.alphatest" : "environmentsimple.diffuse";
            retail.bindings.push_back({"diffuse", out.textures[0], 0, false, false});
            retail.bindings.push_back({"lightmap", out.textures[1], 1, true, true});
            out.retail = std::move(retail);
        }
        map.materials.push_back(std::move(out));
    }
    map.geometry.vertices.reserve(file.vertices.size());
    for (const auto& v : file.vertices) {
        SkateVertex out{};
        std::memcpy(out.position, v.position, sizeof out.position);
        std::memcpy(out.normal, v.normal, sizeof out.normal);
        std::memcpy(out.uv, v.uv, sizeof out.uv);
        // map.vert takes abs() of the second UV set (its sign bits carry frame data in retail meshes): keep it inside 0..1
        out.lightmap_uv[0] = std::clamp(v.lightmap_uv[0], 0.f, 1.f);
        out.lightmap_uv[1] = std::clamp(v.lightmap_uv[1], 0.f, 1.f);
        out.material = v.material + 1;
        map.geometry.vertices.push_back(out);
    }
    // Triangles of a material with no opacity are left out (they would be sorted and blended every frame to draw nothing).
    map.geometry.indices.reserve(file.indices.size());
    for (std::size_t t = 0; t + 2 < file.indices.size(); t += 3) {
        const auto corner = file.indices[t];
        if (corner < file.vertices.size() && file.vertices[corner].material < unseen.size() && unseen[file.vertices[corner].material]) continue;
        map.geometry.indices.insert(map.geometry.indices.end(), {file.indices[t], file.indices[t + 1], file.indices[t + 2]});
    }
    return map;
}

} // namespace skate3::assets::custom_map
