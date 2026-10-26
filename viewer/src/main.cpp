// skate3_viewer: diagnostic map/collision inspection tool (thin CLI over DebugViewer).
// Shows ORIGINAL decoded collision geometry read-only, plus the visual map when a
// .skate package is given. Not Skate 3 UI and not gameplay; the camera is a debug camera.
#include "skate3/viewer/debug_viewer.hpp"
#include <cstdlib>
#include <exception>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace skate3::render;
using skate3::viewer::DebugViewer;
using skate3::viewer::DebugViewerOptions;

namespace {
const char* const colour_names[] = {"shaded", "surface", "group", "mesh", "sidedness", "edges"};
const char* const wire_names[] = {"off", "overlay", "only"};
const char* const map_view_names[] = {"lit", "albedo", "lightmap", "material", "decal"};

void usage() {
    std::cout <<
        "skate3_viewer [DIAGNOSTIC] - original collision / visual map inspection, not game UI\n"
        "Usage: skate3_viewer [map.s3collision | map.skate] [options]\n"
        "  A .skate package adds the visual map (converted intermediate, basic shading);\n"
        "  its embedded RWCM archive provides the original collision.\n"
        "  --map-view NAME           lit|albedo|lightmap|material|decal (visual map debug view)\n"
        "  --skater FILE             load a local .s3skater static CAS preview bundle\n"
        "  --skater-scale X          model scale (default 2)\n"
        "  --with-collision          also draw collision over the visual map\n"
        "  --exposure X              basic-lit lightmap scale (approximation, default 1)\n"
        "  --no-bloom               final output without highlight bloom\n"
        "  --no-grade               disable colour LUT lookup\n"
        "  --shipped-colour-cube    opt into unverified unique shipped LUT candidate\n"
        "  --legacy-exposure        authored default world scale instead of reference startup\n"
        "  --legacy-world           diagnostic world shading for comparison\n"
        "  --legacy-foliage         converted package alpha cutoff for comparison\n"
        "  --game-data DIR          owned db.big/miscboot.big folder\n"
        "  --render-location KEY    Attribulator render_locations key (default university)\n"
        "  --legacy-glass            previous diffuse-only family 13/16 glass (comparison)\n"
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

DebugViewerOptions parse(int argc, char** argv) {
    DebugViewerOptions o;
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
        else if (a == "--exposure") o.exposure = std::stof(next());
        else if(a=="--no-bloom") o.bloom=false;
        else if(a=="--shipped-colour-cube") o.shipped_cube_candidate=true;
        else if(a=="--no-grade") o.colour_grade=false;
        else if(a=="--legacy-exposure") o.reference_world_exposure=false;
        else if(a=="--legacy-world") o.native_world=false;
        else if(a=="--legacy-foliage") o.reference_foliage=false;
        else if(a=="--render-location") o.shadow_location=next();
        else if(a=="--game-data") o.game_big_dir=next();
        else if (a == "--legacy-glass") o.glass_response = false;
        else if (a == "--skater") o.skater_model = next();
        else if (a == "--skater-scale") o.skater_scale = std::stof(next());
        else if (a == "--map-view") o.map_view = parse_enum<MapView>(next(), map_view_names);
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
        } else if (!a.empty() && a[0] != '-') o.map = a;
        else throw std::invalid_argument("unknown option " + a);
    }
    if (o.screenshot && !o.frames) o.frames = 30;
    return o;
}
} // namespace

int main(int argc, char** argv) {
    std::cout << std::unitbuf;
    try {
        DebugViewer viewer(parse(argc, argv));
        while (viewer.frame()) {
        }
        return viewer.validation_messages() == 0 ? 0 : 5;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
}
