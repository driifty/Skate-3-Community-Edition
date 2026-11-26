// SPDX-License-Identifier: GPL-3.0-only
// HOST (Community Edition): reads Skater XL maps the way the game does (assets/skaterxl_map.hpp) and prints what it found, with
// checks on the result: drawn floors face up (the left-to-right-handed turn), rails lie on the collision, the spawn.
// Usage: skate3_skaterxl_inspect [--bake] [--lightmaps] <map file> [<map file> ...]
// --dump-lightmaps DIR: also writes the occlusion images the load made from the lightmaps (DIR/lightmap N.bmp, grey).
// --lightmaps: instead of loading, prints the scene's baked-lighting setup: LightmapSettings and RenderSettings (fields), the
// lights (type, bake type, intensity, colour), the lightmap textures (format, size) and the renderers' lightmap indices.
// --volumes: instead of loading, prints the post-processing stack (HDRP Volumes, their profiles and components) and the scripts used.
// --shaders: instead of loading, prints each shader's properties with the names its materials' inspector shows.
// --bake: also runs the game's collision bake on the map's solid triangles (bake_world_collision, as custom_map_collision does) and
// prints its time (with SKATE3_BAKE_TIMING set in the environment, each stage's).
#include "skate3/assets/skaterxl_map.hpp"
#include "skate3/assets/unity_bundle.hpp"
#include "skate3/assets/xenos_texture.hpp"
#include <fstream>
#include "skate3/park_collision.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <map>

using namespace skate3::assets;

namespace {
// A Value as indented text, `depth` levels deep; byte arrays and long lists summarized.
void print_value(const unity::Value& v, const std::string& name, int indent, int depth) {
    const std::string pad(static_cast<std::size_t>(indent) * 2, ' ');
    using K = unity::Value::Kind;
    switch (v.kind) {
    case K::integer: std::printf("%s%s = %lld\n", pad.c_str(), name.c_str(), static_cast<long long>(v.integer)); return;
    case K::real: std::printf("%s%s = %g\n", pad.c_str(), name.c_str(), v.real); return;
    case K::string: std::printf("%s%s = \"%s\"\n", pad.c_str(), name.c_str(), v.text.c_str()); return;
    case K::bytes: std::printf("%s%s = %s[%zu]\n", pad.c_str(), name.c_str(), v.element.c_str(), v.size()); return;
    case K::list:
        std::printf("%s%s: list of %zu\n", pad.c_str(), name.c_str(), v.items.size());
        if (depth > 0) for (std::size_t i = 0; i < v.items.size() && i < 6; ++i) print_value(v.items[i], "[" + std::to_string(i) + "]", indent + 1, depth - 1);
        return;
    case K::record:
        if (v["m_PathID"].present() && v.fields.size() == 2) { std::printf("%s%s = PPtr(%d, %lld)\n", pad.c_str(), name.c_str(), v.file_id(), static_cast<long long>(v.path_id())); return; }
        std::printf("%s%s:\n", pad.c_str(), name.c_str());
        if (depth > 0) for (const auto& [n, f] : v.fields) print_value(f, n, indent + 1, depth - 1);
        return;
    default: std::printf("%s%s = (none)\n", pad.c_str(), name.c_str()); return;
    }
}
void print_lightmaps(const std::filesystem::path& path) {
    unity::Bundle bundle(path);
    std::vector<std::unique_ptr<unity::SerializedFile>> files;
    for (const auto& node : bundle.nodes())
        if (node.flags & 4u) files.push_back(std::make_unique<unity::SerializedFile>(bundle, node));
    std::printf("%s: Unity %s\n", path.filename().string().c_str(), bundle.unity_revision().c_str());
    const auto find = [&](const unity::SerializedFile& from, const unity::Value& pptr) -> std::pair<const unity::SerializedFile*, const unity::ObjectInfo*> {
        if (pptr.path_id() == 0) return {nullptr, nullptr};
        const unity::SerializedFile* target = nullptr;
        if (pptr.file_id() == 0) target = &from;
        else if (pptr.file_id() > 0 && static_cast<std::size_t>(pptr.file_id()) <= from.externals().size()) {
            std::string name = from.externals()[static_cast<std::size_t>(pptr.file_id()) - 1];
            if (const auto slash = name.find_last_of('/'); slash != std::string::npos) name = name.substr(slash + 1);
            for (const auto& f : files) if (_stricmp(f->name().c_str(), name.c_str()) == 0) target = f.get();
        }
        return target ? std::pair{target, target->find(pptr.path_id())} : std::pair<const unity::SerializedFile*, const unity::ObjectInfo*>{nullptr, nullptr};
    };
    const auto texture = [&](const unity::SerializedFile& from, const unity::Value& pptr) {
        const auto [f, o] = find(from, pptr);
        if (!o) return std::string("none");
        const auto t = f->read(*o);
        return "'" + t["m_Name"].as_string() + "' format " + std::to_string(t["m_TextureFormat"].as_int()) + " " + std::to_string(t["m_Width"].as_int()) + "x" +
               std::to_string(t["m_Height"].as_int()) + " mips " + std::to_string(t["m_MipCount"].as_int()) + " colour space " + std::to_string(t["m_ColorSpace"].as_int()) +
               " lightmap format " + std::to_string(t["m_LightmapFormat"].as_int());
    };
    std::map<std::int64_t, std::size_t> by_index;
    std::size_t renderers = 0;
    for (const auto& f : files) {
        const bool scene = f->name().find(".sharedAssets") == std::string::npos && f->name().find(".sharedassets") == std::string::npos;
        for (const auto& o : f->objects()) {
            if (o.class_id == 157 || o.class_id == 104) { // LightmapSettings, RenderSettings
                const auto v = f->read(o);
                print_value(v, o.class_id == 157 ? "LightmapSettings (" + f->name() + ")" : "RenderSettings (" + f->name() + ")", 1, 3);
                if (o.class_id == 157)
                    for (std::size_t i = 0; i < v["m_Lightmaps"].items.size(); ++i) {
                        const auto& d = v["m_Lightmaps"].items[i];
                        std::printf("    lightmap %zu: light %s\n", i, texture(*f, d["m_Lightmap"]).c_str());
                        std::printf("                dir %s\n", texture(*f, d["m_DirLightmap"]).c_str());
                        std::printf("                shadowmask %s\n", texture(*f, d["m_ShadowMask"]).c_str());
                    }
            } else if (o.class_id == 108 && scene) { // Light
                const auto v = f->read(o);
                std::printf("  light: type %lld lightmapping %lld bake type %lld intensity %g colour (%g %g %g) shadows %lld enabled %lld\n",
                            static_cast<long long>(v["m_Type"].as_int()), static_cast<long long>(v["m_Lightmapping"].as_int(-1)),
                            static_cast<long long>(v["m_BakingOutput"]["lightmapBakeType"].as_int(-1)), v["m_Intensity"].as_float(),
                            v["m_Color"]["r"].as_float(), v["m_Color"]["g"].as_float(), v["m_Color"]["b"].as_float(),
                            static_cast<long long>(v["m_Shadows"]["m_Type"].as_int()), static_cast<long long>(v["m_Enabled"].as_int()));
                if (v["m_BakingOutput"].present()) print_value(v["m_BakingOutput"], "m_BakingOutput", 2, 2);
            } else if (o.class_id == 218 && scene) { // Terrain
                const auto v = f->read(o);
                std::printf("  terrain: lightmap index %lld tiling offset (%g %g %g %g)\n", static_cast<long long>(v["m_LightmapIndex"].as_int(-1)),
                    v["m_LightmapTilingOffset"]["x"].as_float(), v["m_LightmapTilingOffset"]["y"].as_float(), v["m_LightmapTilingOffset"]["z"].as_float(), v["m_LightmapTilingOffset"]["w"].as_float());
            } else if (o.class_id == 23 && scene) { // MeshRenderer
                const auto v = f->read(o);
                ++renderers;
                ++by_index[v["m_LightmapIndex"].as_int(-1)];
                if (renderers == 1) std::printf("  first renderer: lightmap index %lld tiling offset (%g %g %g %g)\n", static_cast<long long>(v["m_LightmapIndex"].as_int(-1)),
                    v["m_LightmapTilingOffset"]["x"].as_float(), v["m_LightmapTilingOffset"]["y"].as_float(), v["m_LightmapTilingOffset"]["z"].as_float(), v["m_LightmapTilingOffset"]["w"].as_float());
            }
        }
    }
    std::printf("  renderers by lightmap index:");
    for (const auto& [i, n] : by_index) std::printf(" %lld:%zu", static_cast<long long>(i), n);
    std::printf(" (%zu renderers)\n", renderers);
}
// --shaders: each shader's properties as its material inspector names them (m_ParsedForm.m_PropInfo: the property, its
// description and type), for the Shader Graphs whose properties have generated names (Texture2D_28528A1A = "Albedo" ...)
void print_shaders(const std::filesystem::path& path) {
    unity::Bundle bundle(path);
    std::vector<std::unique_ptr<unity::SerializedFile>> files;
    for (const auto& node : bundle.nodes())
        if (node.flags & 4u) files.push_back(std::make_unique<unity::SerializedFile>(bundle, node));
    std::printf("%s\n", path.filename().string().c_str());
    for (const auto& f : files)
        for (const auto& o : f->objects()) {
            if (o.class_id != 48) continue; // Shader
            unity::Value v;
            try { v = f->read(o); } catch (const std::exception& e) { std::printf("  shader %lld: unreadable (%s)\n", static_cast<long long>(o.path_id), e.what()); continue; }
            const auto& form = v["m_ParsedForm"];
            std::printf("  shader '%s'\n", form["m_Name"].as_string().c_str());
            for (const auto& p : form["m_PropInfo"]["m_Props"].items)
                std::printf("    %s = \"%s\" type %lld default (%g %g %g %g)\n", p["m_Name"].as_string().c_str(), p["m_Description"].as_string().c_str(),
                            static_cast<long long>(p["m_Type"].as_int()), p["m_DefValue[0]"].as_float(), p["m_DefValue[1]"].as_float(),
                            p["m_DefValue[2]"].as_float(), p["m_DefValue[3]"].as_float());
        }
}
// --volumes: the scripted objects of the post-processing stack (HDRP's Volume, its VolumeProfile and the profile's components:
// ColorAdjustments, Tonemapping, Exposure, Bloom ...): each with its script's class name and fields
void print_volumes(const std::filesystem::path& path) {
    unity::Bundle bundle(path);
    std::vector<std::unique_ptr<unity::SerializedFile>> files;
    for (const auto& node : bundle.nodes())
        if (node.flags & 4u) files.push_back(std::make_unique<unity::SerializedFile>(bundle, node));
    std::printf("%s\n", path.filename().string().c_str());
    std::map<std::string, std::size_t> classes;
    for (const auto& f : files)
        for (const auto& o : f->objects()) {
            if (o.class_id != 114) continue; // MonoBehaviour
            unity::Value v;
            try { v = f->read(o); } catch (const std::exception&) { continue; }
            const auto& script = v["m_Script"];
            std::string cls;
            const unity::SerializedFile* target = script.file_id() == 0 ? f.get() : nullptr;
            if (script.file_id() > 0 && static_cast<std::size_t>(script.file_id()) <= f->externals().size()) {
                std::string name = f->externals()[static_cast<std::size_t>(script.file_id()) - 1];
                if (const auto slash = name.find_last_of('/'); slash != std::string::npos) name = name.substr(slash + 1);
                for (const auto& g : files) if (_stricmp(g->name().c_str(), name.c_str()) == 0) target = g.get();
            }
            if (target) if (const auto* so = target->find(script.path_id())) try { cls = target->read(*so)["m_ClassName"].as_string(); } catch (const std::exception&) {}
            ++classes[cls];
            static const char* const wanted[] = {"Volume", "VolumeProfile", "ColorAdjustments", "Tonemapping", "Exposure", "Bloom", "WhiteBalance",
                                                 "ShadowsMidtonesHighlights", "LiftGammaGain", "ColorCurves", "SplitToning", "ChannelMixer",
                                                 "Vignette", "AmbientOcclusion", "HDRISky", "PhysicallyBasedSky", "GradientSky", "VisualEnvironment",
                                                 "Fog", "IndirectLightingController", "ContactShadows", "HDShadowSettings", "MicroShadowing",
                                                 "ScreenSpaceReflection", "ProceduralSky", "StaticLightingSky", "HDAdditionalLightData"};
            bool show = false;
            for (const char* w : wanted) if (cls == w) show = true;
            if (show) print_value(v, cls + " (" + std::to_string(o.path_id) + ")", 1, 3);
        }
    std::printf("  scripts:");
    for (const auto& [c, n] : classes) std::printf(" %s x%zu;", c.empty() ? "?" : c.c_str(), n);
    std::printf("\n");
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: skate3_skaterxl_inspect <Skater XL map file> ...\n");
        return 2;
    }
    int status = 0;
    bool bake = false, lightmaps = false, shaders = false, volumes = false;
    std::filesystem::path dump_dir;
    for (int a = 1; a < argc; ++a) {
        if (std::strcmp(argv[a], "--bake") == 0) { bake = true; continue; }
        if (std::strcmp(argv[a], "--lightmaps") == 0) { lightmaps = true; continue; }
        if (std::strcmp(argv[a], "--shaders") == 0) { shaders = true; continue; }
        if (std::strcmp(argv[a], "--volumes") == 0) { volumes = true; continue; }
        if (std::strcmp(argv[a], "--dump-lightmaps") == 0 && a + 1 < argc) { dump_dir = argv[++a]; continue; }
        const std::filesystem::path path = argv[a];
        if (volumes) {
            try { print_volumes(path); } catch (const std::exception& e) { std::printf("%s: FAILED %s\n", path.filename().string().c_str(), e.what()); status = 1; }
            continue;
        }
        if (shaders) {
            try { print_shaders(path); } catch (const std::exception& e) { std::printf("%s: FAILED %s\n", path.filename().string().c_str(), e.what()); status = 1; }
            continue;
        }
        if (lightmaps) {
            try { print_lightmaps(path); } catch (const std::exception& e) { std::printf("%s: FAILED %s\n", path.filename().string().c_str(), e.what()); status = 1; }
            continue;
        }
        try {
            skaterxl::LoadOptions options;
            options.log = [](const std::string& line) { std::cout << line << '\n'; };
            skaterxl::LoadStats stats;
            const auto file = skaterxl::load_map(path, options, &stats);
            if (!dump_dir.empty()) { // the occlusion images as 24-bit BMPs (rows bottom-up, as stored)
                std::filesystem::create_directories(dump_dir);
                for (const auto& t : file.textures) {
                    if (t.kind != 1 || !t.original) continue;
                    const auto rgba = decode_texture_level(*t.original, 0);
                    const std::uint32_t w = t.original->width, h = t.original->height, row = (w * 3 + 3) & ~3u;
                    std::ofstream out(dump_dir / (t.name + ".bmp"), std::ios::binary);
                    const std::uint32_t size = 54 + row * h;
                    const std::uint8_t header[54] = {'B', 'M', static_cast<std::uint8_t>(size), static_cast<std::uint8_t>(size >> 8), static_cast<std::uint8_t>(size >> 16),
                        static_cast<std::uint8_t>(size >> 24), 0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0, static_cast<std::uint8_t>(w), static_cast<std::uint8_t>(w >> 8),
                        static_cast<std::uint8_t>(w >> 16), static_cast<std::uint8_t>(w >> 24), static_cast<std::uint8_t>(h), static_cast<std::uint8_t>(h >> 8),
                        static_cast<std::uint8_t>(h >> 16), static_cast<std::uint8_t>(h >> 24), 1, 0, 24, 0};
                    out.write(reinterpret_cast<const char*>(header), 54);
                    std::vector<std::uint8_t> line(row, 0);
                    for (std::uint32_t y = 0; y < h; ++y) { // BMP rows are bottom-up too
                        for (std::uint32_t x = 0; x < w; ++x)
                            for (int c = 0; c < 3; ++c) line[x * 3 + static_cast<std::uint32_t>(c)] = rgba[(std::size_t{y} * w + x) * 4];
                        out.write(reinterpret_cast<const char*>(line.data()), row);
                    }
                }
            }
            // drawn triangles: area-weighted mean normal y of the faces (right-handed cross) of opaque materials
            double up = 0.0, area_sum = 0.0;
            for (std::size_t t = 0; t + 2 < file.indices.size(); t += 3) {
                if (file.materials[file.vertices[file.indices[t]].material].flags & 1u) continue; // two sided: both windings drawn
                const auto& a0 = file.vertices[file.indices[t]].position;
                const auto& b0 = file.vertices[file.indices[t + 1]].position;
                const auto& c0 = file.vertices[file.indices[t + 2]].position;
                const double u[3] = {b0[0] - a0[0], b0[1] - a0[1], b0[2] - a0[2]}, v[3] = {c0[0] - a0[0], c0[1] - a0[1], c0[2] - a0[2]};
                const double n[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
                const double area = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                if (area <= 0) continue;
                // the face's own vertex normal agrees with its winding?
                const auto& vn = file.vertices[file.indices[t]].normal;
                up += (n[0] * vn[0] + n[1] * vn[1] + n[2] * vn[2]) > 0 ? area : -area;
                area_sum += area;
            }
            double floor_up = 0.0, floor_area = 0.0;
            for (const auto& t : file.collision) {
                if (t.flags & 1u) continue;
                const double u[3] = {t.points[1][0] - t.points[0][0], t.points[1][1] - t.points[0][1], t.points[1][2] - t.points[0][2]};
                const double v[3] = {t.points[2][0] - t.points[0][0], t.points[2][1] - t.points[0][1], t.points[2][2] - t.points[0][2]};
                const double n[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
                const double area = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                if (area <= 0 || std::abs(n[1]) < 0.9 * area) continue; // only near-flat faces: floors face up, ceilings down
                floor_up += n[1] > 0 ? area : -area;
                floor_area += area;
            }
            std::printf("%s\n  winding agrees with vertex normals: %.1f %% of drawn area\n  flat collision facing up: %.1f %% of flat area\n",
                        path.filename().string().c_str(), area_sum > 0 ? 50.0 * (1.0 + up / area_sum) : 0.0,
                        floor_area > 0 ? 50.0 * (1.0 + floor_up / floor_area) : 0.0);
            std::size_t points = 0;
            for (const auto& r : file.rails) points += r.points.size();
            std::printf("  rails %zu (%zu points)", file.rails.size(), points);
            if (!file.rails.empty()) {
                const auto& r = file.rails.front();
                std::printf(", first '%s' (%.2f, %.2f, %.2f) -> (%.2f, %.2f, %.2f)", r.name.c_str(), r.points.front()[0], r.points.front()[1],
                            r.points.front()[2], r.points.back()[0], r.points.back()[1], r.points.back()[2]);
            }
            std::printf("\n");
            if (const auto* s = file.default_spawn())
                std::printf("  spawn '%s' at (%.2f, %.2f, %.2f), heading %.1f deg\n", s->name.c_str(), s->origin[0], s->origin[1], s->origin[2], s->heading() * 57.29578f);
            else std::printf("  no spawn marker (the game's geometric guess)\n");
            std::printf("  materials %zu, vertices %zu, triangles %zu, collision %zu\n", file.materials.size(), file.vertices.size(), file.indices.size() / 3,
                        file.collision.size());
            { // a checksum of what the load made (FNV-1a over the drawn mesh, the materials, the textures' pixels and the collision): two
              // builds of the loader that read a map alike print the same one
                std::uint64_t h = 1469598103934665603ull;
                const auto mix = [&](const void* data, std::size_t size) {
                    const auto* b = static_cast<const std::uint8_t*>(data);
                    for (std::size_t i = 0; i < size; ++i) h = (h ^ b[i]) * 1099511628211ull;
                };
                const auto text = [&](const std::string& s) { mix(s.data(), s.size()); mix("\0", 1); };
                mix(file.vertices.data(), file.vertices.size() * sizeof(file.vertices[0]));
                mix(file.indices.data(), file.indices.size() * sizeof(file.indices[0]));
                for (const auto& m : file.materials) {
                    text(m.name); text(m.surface);
                    mix(&m.albedo, sizeof m.albedo); mix(&m.lightmap, sizeof m.lightmap); mix(m.colour.data(), sizeof m.colour);
                    mix(&m.alpha_mode, sizeof m.alpha_mode); mix(&m.cutoff, sizeof m.cutoff); mix(&m.flags, sizeof m.flags);
                    mix(&m.normal_texture, sizeof m.normal_texture); mix(&m.mask_texture, sizeof m.mask_texture); mix(&m.height_texture, sizeof m.height_texture);
                    mix(&m.parallax, sizeof m.parallax); mix(&m.mask_layout, sizeof m.mask_layout);
                }
                for (const auto& t : file.textures) {
                    text(t.name); mix(&t.width, sizeof t.width); mix(&t.height, sizeof t.height); mix(&t.kind, sizeof t.kind);
                    mix(t.rgba.data(), t.rgba.size());
                    if (t.original) {
                        mix(&t.original->format, sizeof t.original->format);
                        mix(t.original->data.data(), t.original->data.size());
                    }
                }
                for (const auto& c : file.collision) mix(&c, sizeof c);
                std::printf("  checksum %016llx (%zu textures, %llu MB)\n", static_cast<unsigned long long>(h), file.textures.size(),
                            static_cast<unsigned long long>(stats.texture_bytes >> 20));
            }
            if (bake) {
                std::vector<skate3::WorldBakeTriangle> in;
                in.reserve(file.collision.size());
                for (const auto& t : file.collision) {
                    skate3::WorldBakeTriangle b;
                    for (std::size_t k = 0; k < 3; ++k) b.points[k] = skate3::Vec3{t.points[k][0], t.points[k][1], t.points[k][2]};
                    b.surface = (t.flags & 1u) ? static_cast<std::uint16_t>(6u << 7) : std::uint16_t{1u << 7};
                    b.mesh = t.object;
                    in.push_back(b);
                }
                skate3::ParkFuseStats st;
                const auto began = std::chrono::steady_clock::now();
                const auto out = skate3::bake_world_collision(in, 0.02f, &st);
                std::printf("  collision bake: %zu -> %zu triangles in %.0f ms (%zu welded, %zu degenerate, %zu coincident, %zu matched / %zu open edges, %zu resting)\n",
                            in.size(), out.size(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count(), st.welded,
                            st.degenerate, st.coincident, st.matched_edges, st.unmatched_edges, st.resting_edges);
            }
        } catch (const std::exception& e) {
            std::printf("%s: FAILED %s\n", path.filename().string().c_str(), e.what());
            status = 1;
        }
    }
    return status;
}
