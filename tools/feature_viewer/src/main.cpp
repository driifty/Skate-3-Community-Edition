// skate3_feature_viewer: physics-owned DIAGNOSTIC view of the native triangle
// feature candidates on ORIGINAL collision. Uses the renderer only through its
// public API (VulkanRenderer, FreeFlyCamera, gizmos) and the viewer's unmodified
// Win32 window wrapper. Not gameplay, not a wheel model, no parity claim.
#include "feature_debug.hpp"
#include "skate3/assets/skate_map.hpp"
#include "skate3/collision.hpp"
#include "skate3/render/camera.hpp"
#include "skate3/render/collision_mesh.hpp"
#include "skate3/render/gizmos.hpp"
#include "skate3/render/png_writer.hpp"
#include "skate3/render/vk_renderer.hpp"
#include "win32_window.hpp"
#include <windows.h>
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

using namespace skate3;
using namespace skate3::render;

namespace {
constexpr float degrees = 3.14159265f / 180.f;

struct Options {
    std::filesystem::path collision = "private/University.s3collision";
    std::optional<Vec3> focus;
    float radius = 10.f, tilt = 0.f, azimuth = 0.f;
    float bend = -1.f, epsilon = 0.f;
    bool object = false, probe = false, validation = false, vsync = true, native_res = false;
    int width = 1600, height = 900;
    std::optional<std::array<float, 5>> camera;
    std::optional<std::uint64_t> frames;
    std::optional<std::filesystem::path> screenshot;
};

void usage() {
    std::cout <<
        "skate3_feature_viewer [DIAGNOSTIC] - native triangle feature candidates on original collision\n"
        "Usage: skate3_feature_viewer [map.s3collision | map.skate] [options]\n"
        "  --focus X,Y,Z            feature focus point (default: spawn); LMB re-focuses\n"
        "  --radius R               triangles whose centroid is within R units (default 10)\n"
        "  --probe TILT,AZIMUTH     enable the fixup probe; degrees from +Y and about +Y\n"
        "  --bend X --epsilon X     probe FixupSettings (caller-supplied, NOT recovered values;\n"
        "                           defaults -1 and 0 disable one-sided concave bends/epsilon)\n"
        "  --object                 probe is_object=1\n"
        "  --camera X,Y,Z,YAW,PITCH --size W,H --render-res parity|native\n"
        "  --frames N --screenshot FILE.png --validation --no-vsync\n";
}
void controls() {
    std::cout <<
        "Controls (debug camera only):\n"
        "  RMB look | WASD/QE move | Shift x5 | Ctrl x0.2 | wheel speed | LMB pick + focus + describe\n"
        "  T probe on/off | Up/Down tilt 5deg | Left/Right azimuth 15deg | Home reset probe to +Y | J is_object\n"
        "  [ ] radius | F edges | K disabled vertices | N GP normals | X lines x-ray | C collision | M map\n"
        "  1-6 collision colour | Z wire | R spawn view | P screenshot | F1 help | Esc quit\n"
        "Legend: green convex edge, orange concave, grey < 1 deg; magenta disabled vertex; blue GP normal;\n"
        "        probe: yellow accepted, cyan accepted after bend (shows bent normal), dark red rejected,\n"
        "        white line = classified region feature. Probe uses ONE normal for all triangles.\n";
}
std::vector<float> floats(const std::string& text) {
    std::vector<float> out; std::stringstream ss(text);
    for (std::string part; std::getline(ss, part, ',');) out.push_back(std::stof(part));
    return out;
}
Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { if (i + 1 >= argc) throw std::invalid_argument(a + " needs a value"); return argv[++i]; };
        if (a == "--help" || a == "-h") usage(), std::exit(0);
        else if (a == "--focus") { const auto v = floats(next()); if (v.size() != 3) throw std::invalid_argument("--focus expects X,Y,Z"); o.focus = Vec3{v[0], v[1], v[2]}; }
        else if (a == "--radius") o.radius = std::stof(next());
        else if (a == "--probe") { const auto v = floats(next()); if (v.size() != 2) throw std::invalid_argument("--probe expects TILT,AZIMUTH"); o.probe = true; o.tilt = v[0] * degrees; o.azimuth = v[1] * degrees; }
        else if (a == "--bend") o.bend = std::stof(next());
        else if (a == "--epsilon") o.epsilon = std::stof(next());
        else if (a == "--object") o.object = true;
        else if (a == "--validation") o.validation = true;
        else if (a == "--no-vsync") o.vsync = false;
        else if (a == "--render-res") { const auto v = next(); if (v != "parity" && v != "native") throw std::invalid_argument("--render-res parity|native"); o.native_res = v == "native"; }
        else if (a == "--size") { const auto v = floats(next()); if (v.size() != 2) throw std::invalid_argument("--size expects W,H"); o.width = static_cast<int>(v[0]); o.height = static_cast<int>(v[1]); }
        else if (a == "--camera") { const auto v = floats(next()); if (v.size() != 5) throw std::invalid_argument("--camera expects X,Y,Z,YAW,PITCH"); o.camera = std::array<float, 5>{v[0], v[1], v[2], v[3], v[4]}; }
        else if (a == "--frames") o.frames = std::stoull(next());
        else if (a == "--screenshot") o.screenshot = next();
        else if (!a.empty() && a[0] != '-') o.collision = a;
        else throw std::invalid_argument("unknown option " + a);
    }
    if (o.screenshot && !o.frames) o.frames = 30;
    if (!(o.radius >= 0.f)) throw std::invalid_argument("--radius must be nonnegative");
    return o;
}
std::wstring widen(const std::string& s) { return {s.begin(), s.end()}; }
} // namespace

int main(int argc, char** argv) {
    try {
        const Options options = parse(argc, argv);
        const auto start = std::chrono::steady_clock::now();
        std::optional<assets::SkateMap> skate;
        CollisionAsset loaded;
        if (options.collision.extension() == ".skate") {
            skate = assets::load_skate_map(options.collision);
            const auto rwcm = std::find_if(skate->extensions.begin(), skate->extensions.end(), [](const auto& e) {
                return std::string_view(e.tag.data(), 4) == "RWCM" && e.schema == 1;
            });
            if (rwcm == skate->extensions.end()) throw std::runtime_error("package has no RWCM collision archive");
            loaded = decode_rwcmset(rwcm->payload);
            loaded.name = skate->name;
            loaded.spawn = {skate->spawn[0], skate->spawn[1], skate->spawn[2]};
            loaded.heading = skate->heading;
        } else loaded = load_collision_asset(options.collision);
        const CollisionWorld world(std::move(loaded));
        const CollisionAsset& asset = world.asset();
        const CollisionMeshData mesh = build_collision_mesh(asset.triangles);

        const auto ops = research::reference_feature_candidate();
        research::WorldFeatureSurvey survey;
        const auto gp = research::build_world_gp_triangles(asset.triangles, research::tu3_words::crt_normal_threshold, ops, &survey);
        std::cout << "FEATURE_VIEWER [DIAGNOSTIC] map=" << asset.name << " triangles=" << survey.triangles
                  << " decoded_fnv64=" << std::hex << collision_fingerprint(asset.triangles) << std::dec
                  << " edge_bytes=" << survey.with_edge_bytes << " convex_edges=" << survey.convex_edges
                  << " disabled_vertices=" << survey.disabled_vertices << " unnormalized=" << survey.unnormalized_normals
                  << " gp_build_ms=" << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count() << '\n'
                  << "NUMERICS reference_feature_candidate (software-FTZ VMX, ReXGlue rsqrte table) - NOT hardware-verified\n";

        featureviz::DebugOptions debug;
        debug.focus = options.focus.value_or(asset.spawn);
        debug.radius = options.radius;
        debug.probe.enabled = options.probe;
        float tilt = options.tilt, azimuth = options.azimuth;
        debug.probe.toward = featureviz::probe_direction(tilt, azimuth);
        debug.probe.fixup = {std::bit_cast<std::uint32_t>(options.bend), std::bit_cast<std::uint32_t>(options.epsilon), options.object,
                             research::tu3_words::initial_face_tolerance, research::tu3_words::initial_face_tolerance};

        viewer::Win32Window window(L"skate3_feature_viewer [DIAGNOSTIC]", options.width, options.height);
        RenderResolution resolution{};
        if (options.native_res) resolution.mode = RenderResolution::Mode::match_output;
        VulkanRenderer renderer(window.native(), window.width(), window.height(), {options.validation, options.vsync, resolution});
        renderer.upload_collision(mesh.vertices);
        if (skate) {
            renderer.upload_visual_map(build_visual_map(*skate), skate->textures);
            skate.reset();
        }
        featureviz::DebugStats stats;
        const auto rebuild = [&] {
            std::vector<LineVertex> lines;
            append_axes(lines, {0.f, 0.f, 0.f}, 50.f);
            append_spawn_marker(lines, asset.spawn, asset.heading, 2.5f);
            stats = featureviz::append_feature_lines(lines, asset.triangles, gp, debug, ops);
            renderer.upload_lines(lines);
            std::printf("FEATURES focus=%.3f,%.3f,%.3f radius=%.1f triangles=%u convex=%u concave=%u disabled=%u",
                        debug.focus.x, debug.focus.y, debug.focus.z, debug.radius, stats.triangles, stats.convex_edges,
                        stats.concave_edges, stats.disabled_vertices);
            if (debug.probe.enabled)
                std::printf(" PROBE toward=%.4f,%.4f,%.4f bend=%g eps=%g object=%d accepted=%u bent=%u rejected=%u",
                            debug.probe.toward.x, debug.probe.toward.y, debug.probe.toward.z, options.bend, options.epsilon,
                            debug.probe.fixup.is_object ? 1 : 0, stats.accepted, stats.bent, stats.rejected);
            std::printf("\n");
        };
        rebuild();
        controls();

        FreeFlyCamera camera;
        const auto spawn_view = [&] {
            const Vec3 forward = heading_forward(asset.heading);
            camera.position = debug.focus - forward * 8.f + Vec3{0.f, 4.f, 0.f};
            camera.look_at(debug.focus);
        };
        if (options.camera) {
            const auto& c = *options.camera;
            camera.position = {c[0], c[1], c[2]}; camera.yaw = c[3]; camera.pitch = c[4];
        } else spawn_view();

        FrameParams params;
        params.gizmos_on_top = false;
        params.show_map = renderer.has_visual_map();
        params.show_collision = true;
        if (params.show_map) params.clear_colour = {0.45f, 0.6f, 0.78f};
        float speed = 6.f;
        std::uint64_t presented = 0;
        auto last = std::chrono::steady_clock::now(), title_time = last;
        int capture_index = 0;
        while (window.pump()) {
            const auto now = std::chrono::steady_clock::now();
            const float dt = std::min(std::chrono::duration<float>(now - last).count(), 0.1f);
            last = now;
            bool dirty = false;
            if (window.key_pressed(VK_ESCAPE)) window.close();
            if (window.key_pressed(VK_F1)) controls();
            for (int k = 0; k < 6; ++k) if (window.key_pressed('1' + k)) params.colour = static_cast<ColourMode>(k);
            if (window.key_pressed('Z')) params.wire = static_cast<WireMode>((static_cast<int>(params.wire) + 1) % 3);
            if (window.key_pressed('C')) params.show_collision = !params.show_collision;
            if (window.key_pressed('M')) params.show_map = !params.show_map;
            if (window.key_pressed('X')) params.gizmos_on_top = !params.gizmos_on_top;
            if (window.key_pressed('R')) spawn_view();
            if (window.key_pressed('T')) { debug.probe.enabled = !debug.probe.enabled; dirty = true; }
            if (window.key_pressed('J')) { debug.probe.fixup.is_object = !debug.probe.fixup.is_object; dirty = true; }
            if (window.key_pressed('F')) { debug.edges = !debug.edges; dirty = true; }
            if (window.key_pressed('K')) { debug.vertices = !debug.vertices; dirty = true; }
            if (window.key_pressed('N')) { debug.normals = !debug.normals; dirty = true; }
            if (window.key_pressed(VK_OEM_4)) { debug.radius = std::max(1.f, debug.radius - 2.f); dirty = true; }
            if (window.key_pressed(VK_OEM_6)) { debug.radius = std::min(60.f, debug.radius + 2.f); dirty = true; }
            if (window.key_pressed(VK_UP)) { tilt = std::min(180.f * degrees, tilt + 5.f * degrees); dirty = true; }
            if (window.key_pressed(VK_DOWN)) { tilt = std::max(0.f, tilt - 5.f * degrees); dirty = true; }
            if (window.key_pressed(VK_LEFT)) { azimuth -= 15.f * degrees; dirty = true; }
            if (window.key_pressed(VK_RIGHT)) { azimuth += 15.f * degrees; dirty = true; }
            if (window.key_pressed(VK_HOME)) { tilt = azimuth = 0.f; dirty = true; }
            debug.probe.toward = featureviz::probe_direction(tilt, azimuth);

            const auto [mdx, mdy] = window.consume_mouse_delta();
            if (window.look_active()) camera.rotate(-mdx * 0.0035f, -mdy * 0.0035f);
            const float wheel = window.consume_wheel();
            if (wheel != 0.f) speed = std::clamp(speed * std::pow(1.25f, wheel), 0.5f, 2000.f);
            const float s = speed * (window.key_down(VK_SHIFT) ? 5.f : 1.f) * (window.key_down(VK_CONTROL) ? 0.2f : 1.f);
            Vec3 move{};
            if (window.key_down('W')) move.z += 1.f;
            if (window.key_down('S')) move.z -= 1.f;
            if (window.key_down('D')) move.x += 1.f;
            if (window.key_down('A')) move.x -= 1.f;
            if (window.key_down('E')) move.y += 1.f;
            if (window.key_down('Q')) move.y -= 1.f;
            camera.move_local(move * (s * dt));

            const Extent internal = renderer.render_extent();
            if (const auto click = window.consume_click()) {
                const auto px = output_to_internal(static_cast<float>(click->x), static_cast<float>(click->y),
                                                   renderer.presented_rect(), internal);
                if (px && internal.width && internal.height) {
                    const Ray ray = pixel_ray(camera, px->first, px->second, static_cast<float>(internal.width), static_cast<float>(internal.height));
                    // Inspection query only (one-sidedness ignored so every face is pickable).
                    if (const auto hit = world.debug_raycast(ray.origin, ray.direction, 10000.f, false)) {
                        params.picked_triangle = hit->triangle;
                        debug.focus = hit->point;
                        dirty = true;
                        std::printf("PICK tri=%u point=%.4f,%.4f,%.4f mesh=%s\n%s\n", hit->triangle, hit->point.x, hit->point.y,
                                    hit->point.z, asset.mesh_names.at(asset.triangles[hit->triangle].mesh).c_str(),
                                    featureviz::describe_triangle(asset.triangles[hit->triangle], gp[hit->triangle], debug.probe, ops).c_str());
                    } else std::cout << "PICK miss\n";
                }
            }
            if (dirty) rebuild();
            if (window.consume_resized()) renderer.resize(window.width(), window.height());
            if (window.minimized() || !window.width() || !window.height() || !internal.width || !internal.height) { Sleep(16); continue; }
            params.view_projection = camera.view_projection(static_cast<float>(internal.width) / static_cast<float>(internal.height));
            params.camera_position = camera.position;
            const bool last_frame = options.frames && presented + 1 >= *options.frames;
            const bool want_capture = window.key_pressed('P') || (last_frame && options.screenshot);
            Capture capture;
            if (renderer.draw_frame(params, want_capture ? &capture : nullptr)) {
                ++presented;
                if (want_capture) {
                    const auto out = options.screenshot && last_frame ? *options.screenshot
                        : std::filesystem::path("feature-capture-" + std::to_string(capture_index++) + ".png");
                    write_png_rgba(out, capture.rgba, capture.width, capture.height);
                    std::cout << "SCREENSHOT " << out.string() << ' ' << capture.width << 'x' << capture.height << '\n';
                }
                if (last_frame) window.close();
            }
            if (std::chrono::duration<double>(now - title_time).count() >= 0.5) {
                title_time = now;
                char title[384];
                std::snprintf(title, sizeof title,
                              "skate3_feature_viewer [DIAGNOSTIC] | radius %.0f tris %u | probe %s tilt %.0f az %.0f obj %d: ok %u bent %u rej %u | pos %.1f,%.1f,%.1f",
                              debug.radius, stats.triangles, debug.probe.enabled ? "on" : "off", tilt / degrees, azimuth / degrees,
                              debug.probe.fixup.is_object ? 1 : 0, stats.accepted, stats.bent, stats.rejected,
                              camera.position.x, camera.position.y, camera.position.z);
                window.set_title(widen(title));
            }
        }
        renderer.wait_idle();
        std::cout << "SHUTDOWN clean presented=" << presented << " validation_messages=" << renderer.validation_messages() << '\n';
        return renderer.validation_messages() == 0 ? 0 : 5;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
}
