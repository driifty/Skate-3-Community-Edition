// SPDX-License-Identifier: GPL-3.0-only
// HOST (Community Edition): reads Skater XL maps the way the game does (assets/skaterxl_map.hpp) and prints what it found, with
// checks on the result: drawn floors face up (the left-to-right-handed turn), rails lie on the collision, the spawn.
// Usage: skate3_skaterxl_inspect [--bake] [--lightmaps] <map file> [<map file> ...]
// --dump-lightmaps DIR: also writes the occlusion images the load made from the lightmaps (DIR/lightmap N.bmp, grey).
// --lightmaps: instead of loading, prints the scene's baked-lighting setup: LightmapSettings and RenderSettings (fields), the
// lights (type, bake type, intensity, colour), the lightmap textures (format, size) and the renderers' lightmap indices.
// --volumes: instead of loading, prints the post-processing stack (HDRP Volumes, their profiles and components) and the scripts used.
// --shaders: instead of loading, prints each shader's properties with the names its materials' inspector shows.
// --rails / --rails-verbose: instead of the usual report, how the loaded rails lie against the solid triangles (touching, buried under a
// top face, hovering over one, nothing near); verbose adds a line a rail. SKATERXL_RAIL_DIAG=1 in the environment logs each spline's object.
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
#include <array>
#include <map>
#include <unordered_map>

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
// --rails: how each loaded rail lies against the solid triangles (game space). Every rail is sampled every 0.25 m; a sample is
// "touching" when a solid triangle is within 5 cm, "isolated" when none is within 60 cm; otherwise the first up-facing surface
// straight above it (the rail is buried under a top face) or straight below it (the rail floats over a top face) is measured.
void print_rail_clearance(const custom_map::File& file, bool verbose) {
    using P = std::array<double, 3>;
    struct Tri { P a, b, c; double ny; };
    std::vector<Tri> tris;
    tris.reserve(file.collision.size());
    for (const auto& t : file.collision) {
        if (t.flags & 1u) continue; // the respawn floor
        Tri tri;
        tri.a = {t.points[0][0], t.points[0][1], t.points[0][2]};
        tri.b = {t.points[1][0], t.points[1][1], t.points[1][2]};
        tri.c = {t.points[2][0], t.points[2][1], t.points[2][2]};
        const P u{tri.b[0] - tri.a[0], tri.b[1] - tri.a[1], tri.b[2] - tri.a[2]}, v{tri.c[0] - tri.a[0], tri.c[1] - tri.a[1], tri.c[2] - tri.a[2]};
        const double nx = u[1] * v[2] - u[2] * v[1], ny = u[2] * v[0] - u[0] * v[2], nz = u[0] * v[1] - u[1] * v[0];
        const double len = std::sqrt(nx * nx + ny * ny + nz * nz);
        tri.ny = len > 0 ? ny / len : 0.0;
        tris.push_back(tri);
    }
    const double cell = 2.0;
    std::unordered_map<std::int64_t, std::vector<std::uint32_t>> grid;
    std::vector<std::uint32_t> big;
    const auto key = [](std::int64_t x, std::int64_t z) { return (x << 32) ^ (z & 0xffffffffll); };
    for (std::uint32_t i = 0; i < tris.size(); ++i) {
        const auto& t = tris[i];
        const auto x0 = static_cast<std::int64_t>(std::floor(std::min({t.a[0], t.b[0], t.c[0]}) / cell)), x1 = static_cast<std::int64_t>(std::floor(std::max({t.a[0], t.b[0], t.c[0]}) / cell));
        const auto z0 = static_cast<std::int64_t>(std::floor(std::min({t.a[2], t.b[2], t.c[2]}) / cell)), z1 = static_cast<std::int64_t>(std::floor(std::max({t.a[2], t.b[2], t.c[2]}) / cell));
        if ((x1 - x0 + 1) * (z1 - z0 + 1) > 400) { big.push_back(i); continue; }
        for (auto x = x0; x <= x1; ++x)
            for (auto z = z0; z <= z1; ++z) grid[key(x, z)].push_back(i);
    }
    const auto sub = [](const P& a, const P& b) { return P{a[0] - b[0], a[1] - b[1], a[2] - b[2]}; };
    const auto dot = [](const P& a, const P& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const auto closest = [&](const P& p, const Tri& t) { // closest point on a triangle (Ericson, Real-Time Collision Detection)
        const P ab = sub(t.b, t.a), ac = sub(t.c, t.a), ap = sub(p, t.a);
        const double d1 = dot(ab, ap), d2 = dot(ac, ap);
        P q;
        const auto at = [&](double s, double u) { return P{t.a[0] + ab[0] * s + ac[0] * u, t.a[1] + ab[1] * s + ac[1] * u, t.a[2] + ab[2] * s + ac[2] * u}; };
        if (d1 <= 0 && d2 <= 0) q = t.a;
        else {
            const P bp = sub(p, t.b);
            const double d3 = dot(ab, bp), d4 = dot(ac, bp);
            if (d3 >= 0 && d4 <= d3) q = t.b;
            else {
                const double vc = d1 * d4 - d3 * d2;
                if (vc <= 0 && d1 >= 0 && d3 <= 0) q = at(d1 / (d1 - d3), 0);
                else {
                    const P cp = sub(p, t.c);
                    const double d5 = dot(ab, cp), d6 = dot(ac, cp);
                    if (d6 >= 0 && d5 <= d6) q = t.c;
                    else {
                        const double vb = d5 * d2 - d1 * d6;
                        if (vb <= 0 && d2 >= 0 && d6 <= 0) q = at(0, d2 / (d2 - d6));
                        else {
                            const double va = d3 * d6 - d5 * d4;
                            if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) { const double w = (d4 - d3) / ((d4 - d3) + (d5 - d6)); q = at(1 - w, w); }
                            else { const double den = 1.0 / (va + vb + vc); q = at(vb * den, vc * den); }
                        }
                    }
                }
            }
        }
        return q;
    };
    const auto distance2 = [&](const P& p, const Tri& t) { const P d = sub(p, closest(p, t)); return dot(d, d); };
    const auto each_near = [&](double x, double z, double radius, const auto& visit) {
        const auto x0 = static_cast<std::int64_t>(std::floor((x - radius) / cell)), x1 = static_cast<std::int64_t>(std::floor((x + radius) / cell));
        const auto z0 = static_cast<std::int64_t>(std::floor((z - radius) / cell)), z1 = static_cast<std::int64_t>(std::floor((z + radius) / cell));
        for (auto cx = x0; cx <= x1; ++cx)
            for (auto cz = z0; cz <= z1; ++cz)
                if (const auto it = grid.find(key(cx, cz)); it != grid.end()) for (const auto i : it->second) visit(i);
        for (const auto i : big) visit(i);
    };
    const auto first = [](std::vector<double> v) { std::sort(v.begin(), v.end()); return v.empty() ? -1.0 : v[v.size() / 2]; };
    std::size_t samples = 0, touching = 0, isolated = 0, buried = 0, hover = 0, other = 0;
    std::size_t buried_bins[6]{}, hover_bins[6]{}; // < 2, 5, 15, 30, 60 cm, more
    const auto bin = [](double g) { return g < 0.02 ? 0 : g < 0.05 ? 1 : g < 0.15 ? 2 : g < 0.30 ? 3 : g < 0.60 ? 4 : 5; };
    std::size_t rails_touching = 0, rails_buried = 0, rails_hover = 0, rails_isolated = 0, rails_mixed = 0;
    // the signed height of a sample over the nearest top face straight below or above it (within 60 cm): the grind line belongs on it
    std::size_t signed_bins[9]{}; // < -30, -30..-15, -15..-5, -5..-2, -2..2, 2..5, 5..15, 15..30, > 30 cm (and none)
    std::size_t no_top = 0;
    const auto signed_bin = [](double d) { return d < -0.30 ? 0 : d < -0.15 ? 1 : d < -0.05 ? 2 : d < -0.02 ? 3 : d <= 0.02 ? 4 : d <= 0.05 ? 5 : d <= 0.15 ? 6 : d <= 0.30 ? 7 : 8; };
    std::size_t rails_low = 0, rails_on = 0, rails_high = 0, rails_no_top = 0;
    for (const auto& rail : file.rails) {
        std::vector<P> pts;
        for (std::size_t i = 0; i + 1 < rail.points.size(); ++i) {
            const P a{rail.points[i][0], rail.points[i][1], rail.points[i][2]}, b{rail.points[i + 1][0], rail.points[i + 1][1], rail.points[i + 1][2]};
            const double len = std::sqrt(dot(sub(b, a), sub(b, a)));
            const int steps = std::max(1, static_cast<int>(std::ceil(len / 0.25)));
            for (int s = 0; s < steps; ++s) { const double t = static_cast<double>(s) / steps; pts.push_back({a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t}); }
        }
        if (!rail.points.empty()) pts.push_back({rail.points.back()[0], rail.points.back()[1], rail.points.back()[2]});
        std::size_t r_touch = 0, r_iso = 0, r_buried = 0, r_hover = 0;
        std::vector<double> buried_gaps, hover_gaps, signed_heights;
        for (const auto& p : pts) {
            double near2 = 1e30, up_above = 1e30, up_below = 1e30;
            double top_signed = 1e30; // p.y minus the nearest top face's height at p's x / z
            each_near(p[0], p[2], 0.6, [&](std::uint32_t i) {
                const auto& t = tris[i];
                near2 = std::min(near2, distance2(p, t));
                if (std::abs(t.ny) < 1e-6) return;
                if (t.ny > 0.3) { // a top face within 6 cm of p in x / z (a ledge's line runs along its top face's border): its height there
                    const Tri flat{{t.a[0], 0, t.a[2]}, {t.b[0], 0, t.b[2]}, {t.c[0], 0, t.c[2]}, 1.0};
                    const P pf{p[0], 0, p[2]}, q = closest(pf, flat);
                    const P dq = sub(pf, q);
                    if (dot(dq, dq) <= 0.06 * 0.06) {
                        const P ab = sub(t.b, t.a), ac = sub(t.c, t.a);
                        const P nn{ab[1] * ac[2] - ab[2] * ac[1], ab[2] * ac[0] - ab[0] * ac[2], ab[0] * ac[1] - ab[1] * ac[0]};
                        const double y = t.a[1] - (nn[0] * (q[0] - t.a[0]) + nn[2] * (q[2] - t.a[2])) / nn[1];
                        if (std::abs(p[1] - y) < std::abs(top_signed) && std::abs(p[1] - y) <= 0.6) top_signed = p[1] - y;
                    }
                }
                // straight above / below: the barycentric test in x / z
                const double d = (t.b[2] - t.c[2]) * (t.a[0] - t.c[0]) + (t.c[0] - t.b[0]) * (t.a[2] - t.c[2]);
                if (std::abs(d) < 1e-12) return;
                const double l1 = ((t.b[2] - t.c[2]) * (p[0] - t.c[0]) + (t.c[0] - t.b[0]) * (p[2] - t.c[2])) / d;
                const double l2 = ((t.c[2] - t.a[2]) * (p[0] - t.c[0]) + (t.a[0] - t.c[0]) * (p[2] - t.c[2])) / d;
                const double l3 = 1.0 - l1 - l2;
                if (l1 < 0 || l2 < 0 || l3 < 0) return;
                const double y = l1 * t.a[1] + l2 * t.b[1] + l3 * t.c[1];
                if (t.ny <= 0.3) return; // top faces only
                if (y >= p[1]) up_above = std::min(up_above, y - p[1]);
                else up_below = std::min(up_below, p[1] - y);
            });
            ++samples;
            if (top_signed > 1e29) ++no_top;
            else { ++signed_bins[signed_bin(top_signed)]; signed_heights.push_back(top_signed); }
            if (near2 <= 0.05 * 0.05) { ++touching; ++r_touch; }
            else if (near2 > 0.6 * 0.6) { ++isolated; ++r_iso; }
            else if (up_above < 1.0 && up_above <= up_below) { ++buried; ++r_buried; ++buried_bins[bin(up_above)]; buried_gaps.push_back(up_above); }
            else if (up_below < 1.0) { ++hover; ++r_hover; ++hover_bins[bin(up_below)]; hover_gaps.push_back(up_below); }
            else ++other;
        }
        const auto n = static_cast<double>(pts.size());
        const char* verdict = r_touch >= 0.8 * n ? "on the surface" : r_iso >= 0.5 * n ? "NO COLLISION near" : r_buried >= 0.5 * n ? "BURIED under a top face" :
                              r_hover >= 0.5 * n ? "HOVERS over a top face" : "mixed";
        if (r_touch >= 0.8 * n) ++rails_touching; else if (r_iso >= 0.5 * n) ++rails_isolated; else if (r_buried >= 0.5 * n) ++rails_buried; else if (r_hover >= 0.5 * n) ++rails_hover; else ++rails_mixed;
        const double median_height = signed_heights.size() * 2 >= pts.size() ? first(signed_heights) : 1e30;
        if (median_height > 1e29) ++rails_no_top;
        else if (median_height < -0.02) ++rails_low;
        else if (median_height > 0.05) ++rails_high;
        else ++rails_on;
        const auto& ahead = pts[std::min<std::size_t>(1, pts.size() - 1)]; // the next sample (0.25 m along, on the line): its way at its start
        if (verbose)
            std::printf("    rail '%s' %zu samples (%.3f, %.3f, %.3f) next (%.3f, %.3f, %.3f) -> (%.2f, %.2f, %.2f) [%zu points]: touching %.0f %%, isolated %.0f %%, buried %.0f %% (median gap %.0f cm), hovering %.0f %% (median gap %.0f cm),"
                        " over the top face %.1f cm -> %s\n",
                        rail.name.c_str(), pts.size(), pts.front()[0], pts.front()[1], pts.front()[2], ahead[0], ahead[1], ahead[2], pts.back()[0], pts.back()[1],
                        pts.back()[2], rail.points.size(),
                        100.0 * r_touch / n, 100.0 * r_iso / n, 100.0 * r_buried / n,
                        100.0 * first(buried_gaps), 100.0 * r_hover / n, 100.0 * first(hover_gaps), median_height > 1e29 ? -999.0 : 100.0 * median_height, verdict);
    }
    std::printf("    height over the top face (<-30, -30..-15, -15..-5, -5..-2, -2..2, 2..5, 5..15, 15..30, >30 cm; none within 60 cm): %zu %zu %zu %zu %zu %zu %zu %zu %zu; %zu\n",
                signed_bins[0], signed_bins[1], signed_bins[2], signed_bins[3], signed_bins[4], signed_bins[5], signed_bins[6], signed_bins[7], signed_bins[8], no_top);
    std::printf("    rails by median height: low (< -2 cm) %zu, on top %zu, high (> 5 cm) %zu, no top face %zu\n", rails_low, rails_on, rails_high, rails_no_top);
    std::printf("  rail clearance: %zu rails, %zu samples: touching %zu, isolated %zu, buried %zu, hovering %zu, other %zu\n", file.rails.size(), samples, touching, isolated, buried, hover, other);
    std::printf("    rails by verdict: on the surface %zu, NO COLLISION near %zu, buried %zu, hovering %zu, mixed %zu\n", rails_touching, rails_isolated, rails_buried, rails_hover, rails_mixed);
    std::printf("    buried gap bins (<2, <5, <15, <30, <60 cm, more): %zu %zu %zu %zu %zu %zu; hover gap bins: %zu %zu %zu %zu %zu %zu\n", buried_bins[0], buried_bins[1],
                buried_bins[2], buried_bins[3], buried_bins[4], buried_bins[5], hover_bins[0], hover_bins[1], hover_bins[2], hover_bins[3], hover_bins[4], hover_bins[5]);
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: skate3_skaterxl_inspect <Skater XL map file> ...\n");
        return 2;
    }
    int status = 0;
    bool bake = false, lightmaps = false, shaders = false, volumes = false, rails = false, rails_verbose = false, probing = false;
    double probe[3]{};
    std::filesystem::path dump_dir;
    for (int a = 1; a < argc; ++a) {
        if (std::strcmp(argv[a], "--bake") == 0) { bake = true; continue; }
        if (std::strcmp(argv[a], "--probe") == 0 && a + 1 < argc) { // --probe X,Y,Z: the solid triangles within 0.6 m of a game-space point
            if (sscanf_s(argv[++a], "%lf,%lf,%lf", &probe[0], &probe[1], &probe[2]) == 3) probing = true;
            continue;
        }
        if (std::strcmp(argv[a], "--rails") == 0) { rails = true; continue; }
        if (std::strcmp(argv[a], "--rails-verbose") == 0) { rails = rails_verbose = true; continue; }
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
            if (probing) { // each solid triangle within 0.6 m: corners, normal, object, surface material (with --bake: of the baked collision)
                std::printf("%s: solid near (%.2f, %.2f, %.2f)%s\n", path.filename().string().c_str(), probe[0], probe[1], probe[2], bake ? ", after the bake" : "");
                std::vector<custom_map::CollisionTriangle> shown = file.collision;
                if (bake) {
                    std::vector<skate3::WorldBakeTriangle> in;
                    for (const auto& t : file.collision) {
                        skate3::WorldBakeTriangle b;
                        for (std::size_t k = 0; k < 3; ++k) b.points[k] = skate3::Vec3{t.points[k][0], t.points[k][1], t.points[k][2]};
                        b.surface = (t.flags & 1u) ? static_cast<std::uint16_t>(6u << 7) : std::uint16_t{1u << 7};
                        b.mesh = t.object;
                        in.push_back(b);
                    }
                    skate3::ParkFuseStats st;
                    shown.clear();
                    for (const auto& b : skate3::bake_world_collision(in, 0.02f, &st)) {
                        custom_map::CollisionTriangle t;
                        for (std::size_t k = 0; k < 3; ++k) t.points[k] = {b.points[k].x, b.points[k].y, b.points[k].z};
                        t.object = b.mesh;
                        t.material = static_cast<std::uint32_t>(-1);
                        shown.push_back(t);
                    }
                }
                for (const auto& t : shown) {
                    // distance to the triangle: sampled on a 16 x 16 barycentric grid (a look-up aid, not exact)
                    double best = 1e30;
                    for (int i = 0; i <= 16; ++i)
                        for (int j = 0; i + j <= 16; ++j) {
                            const double wa = i / 16.0, wb = j / 16.0, wc = 1.0 - wa - wb;
                            const double x = t.points[0][0] * wc + t.points[1][0] * wa + t.points[2][0] * wb, y = t.points[0][1] * wc + t.points[1][1] * wa + t.points[2][1] * wb,
                                         z = t.points[0][2] * wc + t.points[1][2] * wa + t.points[2][2] * wb;
                            best = std::min(best, (x - probe[0]) * (x - probe[0]) + (y - probe[1]) * (y - probe[1]) + (z - probe[2]) * (z - probe[2]));
                        }
                    if (std::sqrt(best) > 0.6) continue;
                    const double u[3] = {t.points[1][0] - t.points[0][0], t.points[1][1] - t.points[0][1], t.points[1][2] - t.points[0][2]};
                    const double v[3] = {t.points[2][0] - t.points[0][0], t.points[2][1] - t.points[0][1], t.points[2][2] - t.points[0][2]};
                    double n[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
                    const double len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                    if (len > 0) for (auto& c : n) c /= len;
                    std::printf("  object %u material '%s': (%.3f %.3f %.3f) (%.3f %.3f %.3f) (%.3f %.3f %.3f) normal (%.2f %.2f %.2f)\n", t.object,
                                t.material < file.materials.size() ? file.materials[t.material].name.c_str() : "?", t.points[0][0], t.points[0][1], t.points[0][2],
                                t.points[1][0], t.points[1][1], t.points[1][2], t.points[2][0], t.points[2][1], t.points[2][2], n[0], n[1], n[2]);
                }
                continue;
            }
            if (rails) {
                std::printf("%s\n", path.filename().string().c_str());
                print_rail_clearance(file, rails_verbose);
                continue;
            }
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
