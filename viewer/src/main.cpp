// skate3_viewer: diagnostic map/collision inspection tool.
// Shows ORIGINAL decoded collision geometry read-only. It is not the visual map,
// not Skate 3 UI and not gameplay; the camera is a free-fly debug camera.
#include "skate3/assets/skate_map.hpp"
#include "skate3/collision.hpp"
#include "skate3/render/camera.hpp"
#include "skate3/render/collision_mesh.hpp"
#include "skate3/render/gizmos.hpp"
#include "skate3/render/png_writer.hpp"
#include "skate3/render/query_debug.hpp"
#include "skate3/render/vk_renderer.hpp"
#include "win32_window.hpp"
#include <windows.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

using namespace skate3;
using namespace skate3::render;

namespace {
const char* const colour_names[] = {"shaded", "surface", "group", "mesh", "sidedness", "edges"};
const char* const wire_names[] = {"off", "overlay", "only"};
const char* const filter_names[] = {"none", "surface", "group", "mesh"};

struct Options {
    std::filesystem::path collision = "private/University.s3collision";
    bool include_surfaceless = false, validation = false, vsync = true, resize_test = false, overview = false;
    int width = 1600, height = 900;
    std::optional<std::uint64_t> frames;
    std::optional<std::filesystem::path> screenshot;
    std::optional<std::array<float, 5>> camera;
    ColourMode colour = ColourMode::shaded;
    WireMode wire = WireMode::off;
    RenderResolution resolution{}; // parity 1280x720 by default
    MapView map_view = MapView::lit;
    bool show_collision_with_map = false;
    bool show_decals = true;
    bool glass_response = true;
    float exposure = 1.f;
    std::optional<std::filesystem::path> query_corpus;
    std::uint32_t query_case=0;
    bool query_case_specified=false;
};
const char* const map_view_names[] = {"lit(basic)", "albedo", "lightmap", "material"};

void usage() {
    std::cout <<
        "skate3_viewer [DIAGNOSTIC] - original collision inspection, not the visual map or game UI\n"
        "Usage: skate3_viewer [map.s3collision | map.skate] [options]\n"
        "  A .skate package adds the visual map (converted intermediate, basic shading);\n"
        "  its embedded RWCM archive provides the original collision.\n"
        "  --map-view NAME           lit|albedo|lightmap|material (visual map debug view)\n"
        "  --with-collision          also draw collision over the visual map\n"
        "  --exposure X              basic-lit lightmap scale (approximation, default 1)\n"
        "  --no-decals               disable retail decal channel for comparison\n"
        "  --legacy-glass            compare with the old diffuse-only glass response\n"
        "  --include-surfaceless     keep meshes the Rust bridge policy filters out\n"
        "  --mode NAME               shaded|surface|group|mesh|sidedness|edges\n"
        "  --wire NAME               off|overlay|only\n"
        "  --camera X,Y,Z,YAW,PITCH  authored-space position, radians\n"
        "  --view spawn|overview     initial camera (default spawn)\n"
        "  --size W,H                initial window client size (default 1600,900)\n"
        "  --render-res MODE         parity = 1280x720 (default) | native = render every pass at\n"
        "                            window size (not an upscale) | WxH = fixed internal size\n"
        "  --frames N                exit cleanly after N presented frames\n"
        "  --screenshot FILE.png     capture the last frame (implies --frames 30 if unset)\n"
        "  --resize-test             scripted resize/minimise/restore, then exit\n"
        "  --validation              enable VK_LAYER_KHRONOS_validation\n"
        "  --no-vsync\n";
    std::cout<<"  --query-corpus FILE       read-only SK3WQR01 sphere/triangle test replay\n"
               "  --query-case N            zero-based case; frames camera unless --camera is supplied\n";
}

template <class E, std::size_t N> E parse_enum(const std::string& value, const char* const (&names)[N]) {
    for (std::size_t i = 0; i < N; ++i)
        if (value == names[i]) return static_cast<E>(i);
    throw std::invalid_argument("unknown value: " + value);
}

std::vector<float> parse_floats(const std::string& text) {
    std::vector<float> out;
    std::stringstream ss(text);
    for (std::string part; std::getline(ss, part, ',');) out.push_back(std::stof(part));
    return out;
}

Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) throw std::invalid_argument(a + " needs a value");
            return argv[++i];
        };
        if (a == "--help" || a == "-h") usage(), std::exit(0);
        else if (a == "--include-surfaceless") o.include_surfaceless = true;
        else if (a == "--validation") o.validation = true;
        else if (a == "--no-vsync") o.vsync = false;
        else if (a == "--resize-test") o.resize_test = true;
        else if (a == "--with-collision") o.show_collision_with_map = true;
        else if (a == "--no-decals") o.show_decals = false;
        else if (a == "--legacy-glass") o.glass_response = false;
        else if(a=="--query-corpus")o.query_corpus=next();
        else if(a=="--query-case"){
            const auto index=std::stoull(next());
            if(index>std::numeric_limits<std::uint32_t>::max())throw std::invalid_argument("--query-case exceeds u32");
            o.query_case=static_cast<std::uint32_t>(index);o.query_case_specified=true;
        }
        else if (a == "--exposure") o.exposure = std::stof(next());
        else if (a == "--map-view") {
            const std::string v = next();
            const char* const names[] = {"lit", "albedo", "lightmap", "material"};
            o.map_view = parse_enum<MapView>(v, names);
        }
        else if (a == "--mode") o.colour = parse_enum<ColourMode>(next(), colour_names);
        else if (a == "--wire") o.wire = parse_enum<WireMode>(next(), wire_names);
        else if (a == "--view") {
            const std::string v = next();
            if (v != "spawn" && v != "overview") throw std::invalid_argument("--view expects spawn|overview");
            o.overview = v == "overview";
        } else if (a == "--frames") o.frames = std::stoull(next());
        else if (a == "--screenshot") o.screenshot = next();
        else if (a == "--render-res") {
            const std::string v = next();
            if (v == "parity") o.resolution.mode = RenderResolution::Mode::parity_720p;
            else if (v == "native") o.resolution.mode = RenderResolution::Mode::match_output;
            else {
                const auto x = v.find('x');
                if (x == std::string::npos) throw std::invalid_argument("--render-res expects parity|native|WxH");
                o.resolution.mode = RenderResolution::Mode::fixed;
                o.resolution.fixed_extent = {static_cast<std::uint32_t>(std::stoul(v.substr(0, x))),
                                             static_cast<std::uint32_t>(std::stoul(v.substr(x + 1)))};
                if (!o.resolution.fixed_extent.width || !o.resolution.fixed_extent.height)
                    throw std::invalid_argument("--render-res size must be non-zero");
            }
        } else if (a == "--size") {
            const auto v = parse_floats(next());
            if (v.size() != 2) throw std::invalid_argument("--size expects W,H");
            o.width = static_cast<int>(v[0]);
            o.height = static_cast<int>(v[1]);
        } else if (a == "--camera") {
            const auto v = parse_floats(next());
            if (v.size() != 5) throw std::invalid_argument("--camera expects X,Y,Z,YAW,PITCH");
            o.camera = std::array<float, 5>{v[0], v[1], v[2], v[3], v[4]};
        } else if (!a.empty() && a[0] != '-') o.collision = a;
        else throw std::invalid_argument("unknown option " + a);
    }
    if (o.screenshot && !o.frames) o.frames = 30;
    if(o.query_case_specified && !o.query_corpus)throw std::invalid_argument("--query-case requires --query-corpus");
    return o;
}

void print_controls() {
    std::cout <<
        "Controls (debug camera only - not player movement):\n"
        "  RMB drag look | WASD move | Q/E down/up | Shift x5 | Ctrl x0.2 | wheel base speed\n"
        "  LMB pick triangle (prints surface/group/mesh/edges/sidedness)\n"
        "  1-6 colour: shaded surface group mesh sidedness edges | Z wire off/overlay/only\n"
        "  I isolate picked surface/group/mesh (by colour mode) | O clear isolation\n"
        "  C collision on/off | G gizmos on/off | X gizmos x-ray | R spawn view | B overview\n"
        "  F2 render resolution: parity 1280x720 <-> native window size\n"
        "  M visual map on/off | V map view lit/albedo/lightmap/material | J decals | K glass response | [ ] exposure\n"
        "  P screenshot (internal render image, unscaled) | F1 help | Esc quit\n";
    std::cout<<"  Query replay: PgUp/PgDn case | H frame query | F3 overlay on/off | F4 both/candidate/Rust\n"
               "  Query colours: white sphere/triangle, green candidate accepted, red candidate rejected, magenta Rust\n"
               "  Replay is a synthetic test, NOT a wheel or gameplay simulation.\n";
}

void view_spawn(FreeFlyCamera& camera, const CollisionAsset& asset) {
    const Vec3 forward = heading_forward(asset.heading);
    camera.position = asset.spawn - forward * 12.f + Vec3{0.f, 6.f, 0.f};
    camera.look_at(asset.spawn);
}
void view_query(FreeFlyCamera& camera,const QueryDebugView& view){
    const Vec3 center=query_debug_focus(view);const float span=query_debug_span(view);
    camera.near_plane=std::clamp(span*.01f,.0001f,.05f);
    camera.position=center+Vec3{span*2.f,span*1.3f,span*2.f};camera.look_at(center);
}

void view_overview(FreeFlyCamera& camera, const Bounds& bounds) {
    const Vec3 centre = (bounds.minimum + bounds.maximum) * 0.5f;
    const float extent = length(bounds.maximum - bounds.minimum);
    camera.position = centre + Vec3{-0.35f, 0.45f, -0.35f} * extent;
    camera.look_at(centre);
}

std::wstring widen(const std::string& s) { return {s.begin(), s.end()}; }

} // namespace

int main(int argc, char** argv) {
    try {
        const Options options = parse(argc, argv);
        const auto load_start = std::chrono::steady_clock::now();
        DecodeOptions decode;
        decode.include_surfaceless_meshes = options.include_surfaceless;
        // A .skate package (converted intermediate) supplies visual geometry AND its
        // embedded original RWCM collision archive; a .s3collision supplies collision only.
        std::optional<assets::SkateMap> skate;
        CollisionAsset collision_asset;
        if (options.collision.extension() == ".skate") {
            skate = assets::load_skate_map(options.collision);
            const auto rwcm = std::find_if(skate->extensions.begin(), skate->extensions.end(), [](const auto& e) {
                return std::string_view(e.tag.data(), 4) == "RWCM" && e.schema == 1;
            });
            if (rwcm == skate->extensions.end()) throw std::runtime_error("package has no RWCM collision archive");
            collision_asset = decode_rwcmset(rwcm->payload, decode);
            collision_asset.name = skate->name;
            collision_asset.spawn = {skate->spawn[0], skate->spawn[1], skate->spawn[2]};
            collision_asset.heading = skate->heading;
            std::cout << "SKATE package v" << skate->version << " materials=" << skate->materials.size()
                      << " textures=" << skate->textures.size() << " vertices=" << skate->geometry.vertices.size()
                      << " triangles=" << skate->geometry.indices.size() / 3 << " parse_ms="
                      << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - load_start).count()
                      << " [CONVERTED INTERMEDIATE - not the parity asset path]\n";
        } else {
            collision_asset = load_collision_asset(options.collision, decode);
        }
        const CollisionWorld world(std::move(collision_asset));
        const CollisionAsset& asset = world.asset();
        const CollisionMeshData mesh = build_collision_mesh(asset.triangles);

        // Winding diagnostic: which way do one-sided, near-horizontal faces point
        // when their authored corner order is read counter-clockwise (right-handed)?
        std::uint64_t up = 0, down = 0;
        for (const Triangle& t : asset.triangles) {
            if (!t.one_sided) continue;
            const Vec3 n = normalize(corner_order_normal(t));
            if (n.y > 0.7f) ++up;
            else if (n.y < -0.7f) ++down;
        }
        std::cout << "VIEWER [DIAGNOSTIC] map=" << asset.name << " triangles=" << asset.triangles.size()
                  << " meshes=" << asset.mesh_names.size() << " filtered_meshes=" << asset.filtered_meshes
                  << " decoded_fnv64=" << std::hex << collision_fingerprint(asset.triangles) << std::dec << '\n'
                  << "spawn=" << asset.spawn.x << ',' << asset.spawn.y << ',' << asset.spawn.z
                  << " heading=" << asset.heading << '\n'
                  << "bounds=" << mesh.bounds.minimum.x << ',' << mesh.bounds.minimum.y << ',' << mesh.bounds.minimum.z
                  << " .. " << mesh.bounds.maximum.x << ',' << mesh.bounds.maximum.y << ',' << mesh.bounds.maximum.z << '\n'
                  << "one_sided=" << mesh.one_sided_triangles << " with_edges=" << mesh.triangles_with_edges
                  << " with_surface=" << mesh.triangles_with_surface << '\n'
                  << "one_sided_ccw_normal_up=" << up << " one_sided_ccw_normal_down=" << down << '\n';

        std::vector<LineVertex> lines;
        append_axes(lines, {0.f, 0.f, 0.f}, 50.f);
        append_spawn_marker(lines, asset.spawn, asset.heading, 2.5f);
        append_bounds(lines, mesh.bounds);
        const auto base_lines=lines;
        std::optional<QueryDebugView> query_view;
        bool show_query=true;unsigned query_policy=0;
        if(options.query_corpus){
            query_view=evaluate_query_debug_case(read_query_debug_case(*options.query_corpus,options.query_case));
            std::cout<<describe_query_debug(*query_view);
            append_query_debug_lines(lines,*query_view);
        }

        viewer::Win32Window window(L"skate3_viewer [DIAGNOSTIC - not game UI]", options.width, options.height);
        VulkanRenderer renderer(window.native(), window.width(), window.height(), {options.validation, options.vsync, options.resolution});
        renderer.upload_collision(mesh.vertices);
        renderer.upload_lines(lines);
        const auto rebuild_query_lines=[&](){
            lines=base_lines;
            if(query_view && show_query)append_query_debug_lines(lines,*query_view,query_policy!=2,query_policy!=1);
            renderer.upload_lines(lines);
        };
        if (skate) {
            const VisualMapData visual = build_visual_map(*skate);
            const VisualMapStats s = renderer.upload_visual_map(visual, skate->textures);
            std::cout << "VISUAL_MAP textures=" << s.textures << " materials=" << s.materials << " vertices=" << s.vertices
                      << " opaque_triangles=" << s.opaque_triangles << " blend_triangles=" << s.blend_triangles
                      << " decal_materials=" << s.decal_materials << " decal_triangles=" << s.decal_triangles
                      << " texture_gpu_mb=" << s.texture_bytes / (1024 * 1024) << '\n';
            skate.reset(); // CPU copies are no longer needed once uploaded
        }
        std::cout << "device=" << renderer.device_name() << " vertex_bytes=" << mesh.vertices.size() * sizeof(CollisionVertex)
                  << " load_upload_ms="
                  << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - load_start).count()
                  << '\n';
        print_controls();

        FreeFlyCamera camera;
        if (options.camera) {
            const auto& c = *options.camera;
            camera.position = {c[0], c[1], c[2]};
            camera.yaw = c[3];
            camera.pitch = c[4];
        } else if(query_view)view_query(camera,*query_view);
        else if (options.overview) view_overview(camera, mesh.bounds);
        else view_spawn(camera, asset);

        FrameParams params;
        params.colour = options.colour;
        params.wire = options.wire;
        const bool has_map = renderer.has_visual_map();
        params.show_collision = !has_map || options.show_collision_with_map;
        params.map_view = options.map_view;
        params.exposure = options.exposure;
        params.show_decals = options.show_decals;
        params.glass_response = options.glass_response;
        if (has_map) params.clear_colour = {0.45f, 0.6f, 0.78f}; // flat placeholder, not the original sky
        float base_speed = 10.f; // authored units per second (presentation only)
        std::uint64_t presented = 0, fps_frames = 0;
        auto last = std::chrono::steady_clock::now(), fps_start = last;
        double fps = 0.0;
        int screenshot_index = 0;
        int resize_step = 0;

        while (window.pump()) {
            const auto now = std::chrono::steady_clock::now();
            const float dt = std::min(std::chrono::duration<float>(now - last).count(), 0.1f);
            last = now;
            if (window.key_pressed(VK_ESCAPE)) window.close();
            if (window.key_pressed(VK_F1)) print_controls();
            if(query_view){
                if(window.key_pressed(VK_F3)){show_query=!show_query;rebuild_query_lines();}
                if(window.key_pressed(VK_F4)){query_policy=(query_policy+1)%3;rebuild_query_lines();}
                if(window.key_pressed('H'))view_query(camera,*query_view);
                if(window.key_pressed(VK_PRIOR)||window.key_pressed(VK_NEXT)){
                    const auto count=query_view->input.count,index=query_view->input.index;
                    const auto next=window.key_pressed(VK_NEXT)?(index+1)%count:(index+count-1)%count;
                    query_view=evaluate_query_debug_case(read_query_debug_case(*options.query_corpus,next));
                    std::cout<<describe_query_debug(*query_view);rebuild_query_lines();view_query(camera,*query_view);
                }
            }
            for (int k = 0; k < 6; ++k)
                if (window.key_pressed('1' + k)) params.colour = static_cast<ColourMode>(k);
            if (window.key_pressed('Z')) params.wire = static_cast<WireMode>((static_cast<int>(params.wire) + 1) % 3);
            if (window.key_pressed('C')) params.show_collision = !params.show_collision;
            if (window.key_pressed('G')) params.show_gizmos = !params.show_gizmos;
            if (window.key_pressed('X')) params.gizmos_on_top = !params.gizmos_on_top;
            if (window.key_pressed('R')) view_spawn(camera, asset);
            if (window.key_pressed('B')) view_overview(camera, mesh.bounds);
            if (window.key_pressed('O')) params.filter = FilterKind::none;
            if (window.key_pressed('M')) params.show_map = !params.show_map;
            if (window.key_pressed('J')) { params.show_decals = !params.show_decals; std::cout << "Decals " << (params.show_decals ? "on" : "off") << '\n'; }
            if (window.key_pressed('K')) { params.glass_response = !params.glass_response; std::cout << "Glass response " << (params.glass_response ? "on" : "off") << '\n'; }
            if (window.key_pressed('V')) params.map_view = static_cast<MapView>((static_cast<int>(params.map_view) + 1) % 4);
            if (window.key_pressed(VK_OEM_4)) params.exposure = std::max(0.25f, params.exposure - 0.25f); // [
            if (window.key_pressed(VK_OEM_6)) params.exposure = std::min(8.f, params.exposure + 0.25f);   // ]
            if (window.key_pressed(VK_F2)) {
                RenderResolution r = renderer.resolution();
                r.mode = r.mode == RenderResolution::Mode::parity_720p ? RenderResolution::Mode::match_output
                                                                        : RenderResolution::Mode::parity_720p;
                renderer.set_resolution(r);
                std::cout << "RENDER_RESOLUTION " << mode_name(r.mode) << '\n';
            }
            if (window.key_pressed('I') && params.picked_triangle != no_pick) {
                const Triangle& t = asset.triangles[params.picked_triangle];
                switch (params.colour) {
                case ColourMode::group: params.filter = FilterKind::group, params.filter_value = t.group; break;
                case ColourMode::mesh: params.filter = FilterKind::mesh, params.filter_value = t.mesh; break;
                default: params.filter = FilterKind::surface, params.filter_value = t.surface; break;
                }
                std::cout << "ISOLATE " << filter_names[static_cast<int>(params.filter)] << '=' << params.filter_value << '\n';
            }

            const auto [mdx, mdy] = window.consume_mouse_delta();
            if (window.look_active()) camera.rotate(-mdx * 0.0035f, -mdy * 0.0035f);
            const float wheel = window.consume_wheel();
            if (wheel != 0.f) base_speed = std::clamp(base_speed * std::pow(1.25f, wheel), 0.5f, 2000.f);
            float speed = base_speed * (window.key_down(VK_SHIFT) ? 5.f : 1.f) * (window.key_down(VK_CONTROL) ? 0.2f : 1.f);
            Vec3 move{};
            if (window.key_down('W')) move.z += 1.f;
            if (window.key_down('S')) move.z -= 1.f;
            if (window.key_down('D')) move.x += 1.f;
            if (window.key_down('A')) move.x -= 1.f;
            if (window.key_down('E')) move.y += 1.f;
            if (window.key_down('Q')) move.y -= 1.f;
            camera.move_local(move * (speed * dt));

            // Clicks are mapped through the presented rectangle into internal render pixels.
            const Extent internal = renderer.render_extent();
            const auto click = window.consume_click();
            const auto click_px = click ? output_to_internal(static_cast<float>(click->x), static_cast<float>(click->y),
                                                             renderer.presented_rect(), internal)
                                        : std::nullopt;
            if (click_px && internal.width && internal.height) {
                const Ray ray = pixel_ray(camera, click_px->first, click_px->second,
                                          static_cast<float>(internal.width), static_cast<float>(internal.height));
                // Inspection query only: one-sidedness ignored so every face can be picked.
                if (const auto hit = world.debug_raycast(ray.origin, ray.direction, 10000.f, false)) {
                    const Triangle& t = asset.triangles[hit->triangle];
                    params.picked_triangle = hit->triangle;
                    std::printf("PICK tri=%u point=%.4f,%.4f,%.4f dist=%.3f surface=%u%s group=%u mesh=%u(%s) "
                                "cluster=%u unit=%u one_sided=%d edges=%s%02x,%02x,%02x\n",
                                hit->triangle, hit->point.x, hit->point.y, hit->point.z, hit->distance, t.surface,
                                t.has_surface ? "" : "(none)", t.group, t.mesh, asset.mesh_names.at(t.mesh).c_str(),
                                t.cluster, t.unit, t.one_sided ? 1 : 0, t.has_edges ? "" : "(none)",
                                t.edges[0], t.edges[1], t.edges[2]);
                } else {
                    params.picked_triangle = no_pick;
                    std::cout << "PICK miss\n";
                }
            }

            if (window.consume_resized()) renderer.resize(window.width(), window.height());
            if (options.resize_test) {
                // Scripted: shrink, grow, minimise, restore; each step held for a few frames.
                const std::uint64_t step = presented / 15;
                if (step > static_cast<std::uint64_t>(resize_step)) {
                    resize_step = static_cast<int>(step);
                    switch (resize_step) {
                    case 1: window.set_client_size(640, 360); break;
                    case 2: window.set_client_size(1920, 1080); break;
                    case 3: window.minimize(); Sleep(300); window.restore(); break;
                    case 4: window.set_client_size(options.width, options.height); break;
                    default:
                        std::cout << "RESIZE_TEST ok recreations=" << renderer.swapchain_recreations()
                                  << " final=" << renderer.width() << 'x' << renderer.height() << '\n';
                        window.close();
                    }
                }
            }

            if (window.minimized() || window.width() == 0 || window.height() == 0) {
                Sleep(16);
                continue;
            }
            if (!internal.width || !internal.height) {
                Sleep(16);
                continue;
            }
            // Aspect follows the INTERNAL render size (16:9 in parity mode), not the window.
            params.view_projection = camera.view_projection(static_cast<float>(internal.width) / static_cast<float>(internal.height));
            params.camera_position = camera.position;

            const bool last_frame = options.frames && presented + 1 >= *options.frames;
            const bool want_capture = window.key_pressed('P') || (last_frame && options.screenshot);
            Capture capture;
            if (renderer.draw_frame(params, want_capture ? &capture : nullptr)) {
                ++presented;
                ++fps_frames;
                if (want_capture) {
                    std::filesystem::path out = options.screenshot && last_frame
                        ? *options.screenshot
                        : std::filesystem::path("viewer-capture-" + std::to_string(screenshot_index++) + ".png");
                    write_png_rgba(out, capture.rgba, capture.width, capture.height);
                    std::cout << "SCREENSHOT " << out.string() << ' ' << capture.width << 'x' << capture.height << '\n';
                }
                if (last_frame) window.close();
            }

            if (const double elapsed = std::chrono::duration<double>(now - fps_start).count(); elapsed >= 0.5) {
                fps = static_cast<double>(fps_frames) / elapsed;
                fps_frames = 0;
                fps_start = now;
                char title[512];
                const std::string query_status=query_view?(" | case "+std::to_string(query_view->input.index)+
                    " C:"+(query_view->candidate.result.native_return?"ACCEPT":"REJECT")+
                    " R:"+(query_view->rust.result.native_return?"ACCEPT":"REJECT")):"";
                std::snprintf(title, sizeof title,
                              "skate3_viewer [DIAGNOSTIC - not game UI] | render %ux%u %s | map %s x%.2f | "
                              "collision %s | wire %s | filter %s | pos %.2f, %.2f, %.2f | speed %.1f | %.0f fps%s",
                              internal.width, internal.height, mode_name(renderer.resolution().mode),
                              has_map && params.show_map ? map_view_names[static_cast<int>(params.map_view)] : "off",
                              params.exposure, params.show_collision ? colour_names[static_cast<int>(params.colour)] : "off", wire_names[static_cast<int>(params.wire)],
                              filter_names[static_cast<int>(params.filter)], camera.position.x, camera.position.y,
                              camera.position.z, base_speed, fps,query_status.c_str());
                window.set_title(widen(title));
            }
        }
        renderer.wait_idle();
        std::cout << "SHUTDOWN clean presented=" << presented << " swapchain_recreations=" << renderer.swapchain_recreations()
                  << " validation_messages=" << renderer.validation_messages() << '\n';
        return renderer.validation_messages() == 0 ? 0 : 5;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
}
