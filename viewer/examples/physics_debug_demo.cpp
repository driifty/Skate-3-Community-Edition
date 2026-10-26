// Kinematic controller playtest against the original collision mesh.
// This is a controllable prototype, not Skate 3's recovered rigid-body solver.
#include "skate3/viewer/debug_viewer.hpp"
#include "skate3/assets/apt.hpp"
#include "skate3/assets/apt_renderer.hpp"
#include "skate3/assets/crossbar_menu.hpp"
#include "skate3/assets/challenge_map.hpp"
#include "skate3/assets/rx2_ui_textures.hpp"
#include "skate3/assets/rx2_world.hpp"
#include "skate3/render/camera.hpp"
#include <windows.h>
#include <Xinput.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <iostream>
#include <numbers>
#include <unordered_map>

#pragma comment(lib, "Xinput9_1_0.lib")

using namespace skate3;
using namespace skate3::render;

namespace {
std::array<float, 4> quaternion_from_up_forward(Vec3 up, Vec3 forward) {
    const Vec3 y = normalize(up);
    const Vec3 x = normalize(cross(y, forward));
    const Vec3 z = cross(x, y);
    const float trace = x.x + y.y + z.z;
    std::array<float, 4> q{};
    if (trace > 0.f) {
        const float s = std::sqrt(trace + 1.f) * 2.f;
        q = {(y.z-z.y)/s, (z.x-x.z)/s, (x.y-y.x)/s, 0.25f*s};
    } else if (x.x > y.y && x.x > z.z) {
        const float s = std::sqrt(1.f + x.x - y.y - z.z) * 2.f;
        q = {0.25f*s, (y.x+x.y)/s, (z.x+x.z)/s, (y.z-z.y)/s};
    } else if (y.y > z.z) {
        const float s = std::sqrt(1.f + y.y - x.x - z.z) * 2.f;
        q = {(y.x+x.y)/s, 0.25f*s, (z.y+y.z)/s, (z.x-x.z)/s};
    } else {
        const float s = std::sqrt(1.f + z.z - x.x - y.y) * 2.f;
        q = {(z.x+x.z)/s, (z.y+y.z)/s, 0.25f*s, (x.y-y.x)/s};
    }
    return q;
}

std::filesystem::path resolve_demo_asset(const std::filesystem::path& requested) {
    if (std::filesystem::exists(requested)) return std::filesystem::absolute(requested);
    std::array<wchar_t, 32768> exe{};
    const DWORD length=GetModuleFileNameW(nullptr,exe.data(),static_cast<DWORD>(exe.size()));
    if(length && length<exe.size()) {
        auto dir=std::filesystem::path(std::wstring(exe.data(),length)).parent_path();
        for(unsigned depth=0;depth<8&&!dir.empty();++depth,dir=dir.parent_path()) {
            const auto candidate=dir/requested;
            if(std::filesystem::exists(candidate)) return candidate;
        }
    }
    return requested;
}
float deadzone(SHORT v, SHORT dz) {
    const float x = static_cast<float>(v) / 32767.f;
    if (std::abs(x) <= static_cast<float>(dz) / 32767.f) return 0.f;
    const float scaled = (std::abs(x) - static_cast<float>(dz)/32767.f) /
                         (1.f - static_cast<float>(dz)/32767.f);
    return std::copysign(scaled, x);
}

Vec3 clamp_length(Vec3 value, float maximum) {
    const float magnitude = length(value);
    return magnitude > maximum && magnitude > 0.f ? value * (maximum / magnitude) : value;
}

std::array<float, 4> yaw_rotation(float yaw) {
    return {0.f, std::sin(yaw * 0.5f), 0.f, std::cos(yaw * 0.5f)};
}

std::array<float, 4> axis_rotation(Vec3 axis, float angle) {
    axis = normalize(axis);
    const float s = std::sin(angle * 0.5f);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(angle * 0.5f)};
}

std::array<float, 4> multiply_quaternions(const std::array<float, 4>& a,
                                           const std::array<float, 4>& b) {
    return {
        a[3]*b[0] + a[0]*b[3] + a[1]*b[2] - a[2]*b[1],
        a[3]*b[1] - a[0]*b[2] + a[1]*b[3] + a[2]*b[0],
        a[3]*b[2] + a[0]*b[1] - a[1]*b[0] + a[2]*b[3],
        a[3]*b[3] - a[0]*b[0] - a[1]*b[1] - a[2]*b[2]
    };
}

enum class FlickTrick { none, ollie, kickflip, heelflip, pop_shove_it };

const char* trick_name(FlickTrick trick) {
    switch (trick) {
    case FlickTrick::ollie: return "OLLIE";
    case FlickTrick::kickflip: return "KICKFLIP";
    case FlickTrick::heelflip: return "HEELFLIP";
    case FlickTrick::pop_shove_it: return "POP SHOVE-IT";
    default: return "RIDE";
    }
}
} // namespace

int main(int argc, char** argv) {
    try {
        viewer::DebugViewerOptions options;
        options.map = argc > 1 ? argv[1] : "private/University.skate";
        options.title = "Skate 3 physics playtest [XInput kinematic prototype]";
        std::optional<std::filesystem::path> menu_base;
        std::filesystem::path exe_image;
        std::string crossbar_mode="Career";
        bool open_menu=true;
        assets::CrossbarProgression career_progress;
        std::map<std::uint64_t,WORD> scripted_input;
        std::uint64_t ui_frame=0;
        for (int i = 2; i < argc; ++i) {
            const std::string arg = argv[i];
            if (i + 1 >= argc) throw std::invalid_argument(arg + " needs a value");
            if (arg == "--frames") options.frames = std::stoull(argv[++i]);
            else if (arg == "--screenshot") options.screenshot = argv[++i];
            else if (arg == "--skater") options.skater_model = argv[++i];
            else if (arg == "--skater-scale") options.skater_scale = std::stof(argv[++i]);
            else if (arg == "--menu") menu_base = argv[++i];
            else if (arg == "--exe-image") exe_image = argv[++i];
            else if (arg == "--crossbar-mode") crossbar_mode = argv[++i];
            else if (arg == "--menu-open") open_menu = std::string(argv[++i]) != "0";
            else if (arg == "--menu-input") {
                // Scripted pad presses for captures: "frame:button,..." with up/down/left/right/start/a/b/x/y/lb/rb.
                std::string list=argv[++i]; std::size_t at=0;
                while(at<list.size()){const auto comma=list.find(',',at);const auto item=list.substr(at,comma-at);const auto colon=item.find(':');
                    if(colon!=std::string::npos){const auto name=item.substr(colon+1);WORD b=0;
                        if(name=="up")b=XINPUT_GAMEPAD_DPAD_UP;else if(name=="down")b=XINPUT_GAMEPAD_DPAD_DOWN;else if(name=="left")b=XINPUT_GAMEPAD_DPAD_LEFT;
                        else if(name=="right")b=XINPUT_GAMEPAD_DPAD_RIGHT;else if(name=="start")b=XINPUT_GAMEPAD_START;else if(name=="b")b=XINPUT_GAMEPAD_B;
                        else if(name=="a")b=XINPUT_GAMEPAD_A;else if(name=="x")b=XINPUT_GAMEPAD_X;else if(name=="y")b=XINPUT_GAMEPAD_Y;
                        else if(name=="lb")b=XINPUT_GAMEPAD_LEFT_SHOULDER;else if(name=="rb")b=XINPUT_GAMEPAD_RIGHT_SHOULDER;
                        else throw std::invalid_argument("unknown menu input "+name);
                        scripted_input[std::stoull(item.substr(0,colon))]|=b;}
                    if(comma==std::string::npos)break; at=comma+1;}
            }
            else if (arg == "--career-progress") {
                // GetProgressionData: milestone,count,start,goal,boardsales
                std::string list=argv[++i]; std::size_t at=0;
                for(auto& v:career_progress.values){const auto comma=list.find(',',at);v=std::stoi(list.substr(at,comma-at));if(comma==std::string::npos)break;at=comma+1;}
            }
            else throw std::invalid_argument("unknown option " + arg);
        }
        options.map=resolve_demo_asset(options.map);
        if(menu_base) menu_base=resolve_demo_asset(*menu_base);
        else {
            auto discovered=resolve_demo_asset("work/retail-ui/core_menu.apt");
            if(std::filesystem::exists(discovered)){discovered.replace_extension();menu_base=discovered;}
        }        if (!options.skater_model && options.map.extension() == ".skate") {
            const std::filesystem::path retail_cas = "private/default-cas-retail.s3skater";
            if (std::filesystem::exists(retail_cas)) options.skater_model = retail_cas;
        }
        if (options.screenshot && !options.frames) options.frames = 90;

        std::unique_ptr<assets::AptLocalization> pause_localization;
        std::vector<assets::SkateTexture> pause_textures;
        std::map<std::string,assets::AptFontBinding> pause_fonts;
        std::vector<UiVertex> pause_vertices;
        std::vector<UiBatch> pause_batches;
        std::unique_ptr<assets::CrossbarTables> crossbar_tables;
        std::unique_ptr<assets::CrossbarMenuModel> crossbar_model;
        std::unique_ptr<assets::CrossbarScreen> crossbar;
        assets::ChallengeMapModel challenge_map_model;
        std::map<std::string,assets::AptTextureBinding,std::less<>> fe_images; // fe\source\images\... -> UI texture slot
        std::unique_ptr<assets::ChallengeMapScreen> challenge_map;
        std::unique_ptr<assets::PauseFrontEnd> pause_fe;
        if (menu_base) {
            auto read = [](const std::filesystem::path& path) {
                std::ifstream f(path, std::ios::binary);
                if (!f) throw std::runtime_error("cannot open menu asset: " + path.string());
                return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(f)), {});
            };
            const auto retail_root=resolve_demo_asset("work/retail-ui");
            const auto authored_root=resolve_demo_asset("work/retail-ui/authored");
            const auto global_path=retail_root/"english-global.bin";
            const auto histogram_path=retail_root/"english-histogram.bin";
            if(std::filesystem::exists(global_path)&&std::filesystem::exists(histogram_path))
                pause_localization=std::make_unique<assets::AptLocalization>(assets::AptLocalization::parse(read(global_path),read(histogram_path)));
            // data/fe/fonts/*.bmpFont, bound by their Family field.
            for(const char* font_stem:{"futuraheavy","futurashadow","futuraoverprint","futuraglow"}) {
                const auto metrics_path=retail_root/(std::string(font_stem)+".bmpFont");
                const auto atlas_path=retail_root/(std::string(font_stem)+".rx2");
                if(!std::filesystem::exists(metrics_path)||!std::filesystem::exists(atlas_path)) continue;
                const auto metrics_bytes=read(metrics_path),atlas_bytes=read(atlas_path);
                const auto atlas_meta=assets::parse_rx2(atlas_bytes,atlas_path.string());
                auto decoded=assets::decode_rx2_ui_textures(atlas_bytes,atlas_path.string());
                if(atlas_meta.textures.empty()||decoded.empty()) continue;
                const std::string text(metrics_bytes.begin(),metrics_bytes.end());
                const auto family_at=text.find("Family:");
                if(family_at==std::string::npos) continue;
                auto family=text.substr(family_at+7,text.find_first_of("\r\n",family_at)-family_at-7);
                family.erase(0,family.find_first_not_of(' '));
                const auto slot=static_cast<std::uint32_t>(pause_textures.size());
                const auto texture_info=atlas_meta.textures.front();
                pause_textures.insert(pause_textures.end(),std::make_move_iterator(decoded.begin()),std::make_move_iterator(decoded.end()));
                pause_fonts.emplace(family,assets::AptFontBinding{assets::parse_apt_bitmap_font(metrics_bytes),{slot,texture_info.width,texture_info.height}});
            }
            std::unordered_map<std::string,std::shared_ptr<assets::AptMovieContext>> movie_cache;
            std::function<std::shared_ptr<assets::AptMovieContext>(const std::string&)> load_movie;
            load_movie=[&](const std::string& key)->std::shared_ptr<assets::AptMovieContext>{
                const auto normalized=std::filesystem::path(key).generic_string();
                if(const auto it=movie_cache.find(normalized);it!=movie_cache.end()) return it->second;
                auto apt_path=authored_root/std::filesystem::path(normalized); apt_path.replace_extension(".apt");
                auto const_path=apt_path; const_path.replace_extension(".const");
                auto geo_path=apt_path; geo_path.replace_extension(".geo");
                auto rx2_path=apt_path; rx2_path.replace_extension(".rx2");
                if(!std::filesystem::exists(apt_path)||!std::filesystem::exists(const_path)) return {};
                auto context=std::make_shared<assets::AptMovieContext>();
                context->asset=std::make_shared<assets::AptAsset>(assets::parse_apt(read(apt_path),read(const_path),apt_path.string()));
                if(std::filesystem::exists(geo_path)) context->geometry=std::make_shared<assets::AptGeometry>(assets::parse_apt_geo(read(geo_path)));
                else context->geometry=std::make_shared<assets::AptGeometry>();
                context->fonts=pause_fonts;
                context->fallback_font="Futura Std Medium";
                context->localization=pause_localization.get();
                movie_cache.emplace(normalized,context);
                if(std::filesystem::exists(rx2_path)) {
                    const auto rx2_bytes=read(rx2_path);
                    const auto rx2=assets::parse_rx2(rx2_bytes,rx2_path.string());
                    auto decoded=assets::decode_rx2_ui_textures(rx2_bytes,rx2_path.string());
                    const auto slot_base=static_cast<std::uint32_t>(pause_textures.size());
                    pause_textures.insert(pause_textures.end(),std::make_move_iterator(decoded.begin()),std::make_move_iterator(decoded.end()));
                    for(std::size_t i=0;i<rx2.textures.size()&&i<decoded.size();++i) {
                        const auto& texture=rx2.textures[i];
                        const auto slash=texture.name.find_last_of("/\\");
                        const auto stem=texture.name.substr(slash==std::string::npos?0:slash+1);
                        const auto dot=stem.find(".Texture");
                        if(dot==std::string::npos) continue;
                        try { context->texture_slots[std::stoi(stem.substr(0,dot))]={slot_base+static_cast<std::uint32_t>(i),texture.width,texture.height}; } catch(...) {}
                    }
                }
                for(const auto& imported:context->asset->imports) {
                    auto child=load_movie(std::filesystem::path(imported.file).generic_string());
                    if(!child) { std::cerr << "Unresolved APT import " << imported.file << " (" << imported.name << ")\n"; continue; }
                    const auto target=std::find_if(child->asset->exports.begin(),child->asset->exports.end(),[&](const auto& e){return e.name==imported.name;});
                    if(target==child->asset->exports.end()) { std::cerr << "Missing APT export " << imported.name << " in " << imported.file << "\n"; continue; }
                    context->imports[imported.character_id]={child,target->character_id};
                }
                return context;
            };
            // The crossbar rows come from the executable's tables (TU3 memory image, see docs/rendering/PAUSE_MENU.md).
            if(exe_image.empty()) exe_image=resolve_demo_asset("../skate 3 recomp/.local/tu3-reference/tu3-mapped.bin");
            if(!std::filesystem::exists(exe_image)) throw std::runtime_error("crossbar tables need an unpacked executable image (--exe-image): "+exe_image.string());
            crossbar_tables=std::make_unique<assets::CrossbarTables>(assets::CrossbarTables::extract(read(exe_image),0x82000000u));
            crossbar_model=std::make_unique<assets::CrossbarMenuModel>(*crossbar_tables,pause_localization.get(),crossbar_mode);
            crossbar_model->progression=career_progress;
            const auto root_context=load_movie("source/screens/main/core_menu");
            const auto dimmer_context=load_movie("source/screens/main/dimmer");
            if(!root_context) throw std::runtime_error("core_menu movie not found under "+authored_root.string());
            crossbar=std::make_unique<assets::CrossbarScreen>(assets::CrossbarScreen::Movies{root_context,dimmer_context},*crossbar_model);
            // Career > Main > Challenge Map: map/challengemap.swf and the RX2 images it loads by name
            // (image_renderer LoadRX2Texture "fe\source\images\map\<GetDefaultMapTexture>").
            if(const auto map_context=load_movie("source/screens/map/challengemap")) {
                for(const char* image:{"map/map1024"}) {
                    const auto rx2_path=authored_root/"source/images"/(std::string(image)+".rx2");
                    if(!std::filesystem::exists(rx2_path)) { std::cerr << "Missing FE image " << rx2_path << "\n"; continue; }
                    const auto rx2_bytes=read(rx2_path);
                    const auto rx2=assets::parse_rx2(rx2_bytes,rx2_path.string());
                    auto decoded=assets::decode_rx2_ui_textures(rx2_bytes,rx2_path.string());
                    if(decoded.empty()||rx2.textures.empty()) continue;
                    std::string key=std::string("fe\\source\\images\\")+image;
                    std::replace(key.begin(),key.end(),'/','\\');
                    fe_images[key]={static_cast<std::uint32_t>(pause_textures.size()),rx2.textures.front().width,rx2.textures.front().height};
                    pause_textures.push_back(std::move(decoded.front()));
                }
                // Controller glyphs for CustomButton components ("button_%s.Texture").
                if(const auto buttons_path=retail_root/"buttons.rx2";std::filesystem::exists(buttons_path)) {
                    const auto rx2_bytes=read(buttons_path);
                    const auto rx2=assets::parse_rx2(rx2_bytes,buttons_path.string());
                    auto decoded=assets::decode_rx2_ui_textures(rx2_bytes,buttons_path.string());
                    for(std::size_t t=0;t<decoded.size()&&t<rx2.textures.size();++t) {
                        const auto& name=rx2.textures[t].name;
                        fe_images[name.substr(name.find_last_of("/\\")+1)]={static_cast<std::uint32_t>(pause_textures.size()),rx2.textures[t].width,rx2.textures[t].height};
                        pause_textures.push_back(std::move(decoded[t]));
                    }
                }
                challenge_map=std::make_unique<assets::ChallengeMapScreen>(map_context,challenge_map_model,crossbar_tables.get(),
                    [&fe_images](std::string_view path)->const assets::AptTextureBinding* {
                        const auto it=fe_images.find(path); return it==fe_images.end()?nullptr:&it->second; });
            }
            pause_fe=std::make_unique<assets::PauseFrontEnd>(*crossbar,challenge_map.get());
            std::cout << "Crossbar: mode " << crossbar_model->mode().key << " (" << crossbar_tables->items.size() << " items) movies="
                      << movie_cache.size() << " textures=" << pause_textures.size() << (challenge_map?" challenge map ready":"") << "\n";
            if(open_menu) pause_fe->toggle();
        }
        viewer::DebugViewer viewer(options);
        if(crossbar) viewer.upload_ui_textures(pause_textures);
        const CollisionAsset& asset = viewer.collision().asset();
        constexpr std::uint32_t board_id = 1, skater_id = 2;
        viewer.set_body_shape(board_id, {options.skater_model ? BodyShape::Kind::none : BodyShape::Kind::box, {0.12f, 0.035f, 0.42f}, 0.f, 0.f,
                                         debug_colour::orange, options.skater_model ? "retail board in CAS model" : "board proxy"});
        viewer.set_body_shape(skater_id, {options.skater_model ? BodyShape::Kind::none : BodyShape::Kind::capsule,
                                          {}, 0.28f, 0.55f, debug_colour::cyan,
                                          options.skater_model ? "stock CAS skater" : "skater proxy"});
        viewer.follow(skater_id);

        XINPUT_STATE state{};
        bool controller_connected = false;
        bool pause_open=pause_fe&&pause_fe->active(), start_was_down=false;
        std::size_t logged_events=0, logged_map_events=0, logged_fe_events=0;
        WORD previous_pause_buttons = 0;
        Vec3 position = asset.spawn;
        Vec3 velocity{};
        Vec3 ground_normal{0.f, 1.f, 0.f};
        Vec3 support_point{position.x, position.y - 0.88f, position.z};
        float yaw = asset.heading;
        bool grounded = false;
        bool flick_crouched = false;
        bool push_was_down = false;
        float push_cooldown = 0.f;
        float flick_x_at_crouch = 0.f;
        FlickTrick active_trick = FlickTrick::none;
        float trick_time = 0.f;
        std::uint64_t tick = 0;
        auto previous = std::chrono::steady_clock::now();
        std::cout << "XInput: left stick steer | tap A/X for a push stroke | B brake | RS down then flick up=ollie, up-left=kickflip, up-right=heelflip; scoop sideways then flick up=center=shove-it | Back reset\n"
                     "Flick-It board/rider poses are procedural previews; movement is not the retail solver.\n";

        while (viewer.frame()) {
            const auto now = std::chrono::steady_clock::now();
            const float dt = std::clamp(std::chrono::duration<float>(now - previous).count(), 0.f, 1.f/30.f);
            previous = now;

            XINPUT_STATE current{};
            const bool connected = XInputGetState(0, &current) == ERROR_SUCCESS;
            if (connected != controller_connected) {
                controller_connected = connected;
                std::cout << (connected ? "XInput controller connected\n" : "XInput controller disconnected\n");
            }
            WORD buttons = connected ? current.Gamepad.wButtons : 0;
            if(const auto scripted=scripted_input.find(++ui_frame);scripted!=scripted_input.end()) buttons|=scripted->second;
            const bool start_down=(buttons & XINPUT_GAMEPAD_START)!=0;
            auto pressed=[&](WORD b){return (buttons&b)!=0&&(previous_pause_buttons&b)==0;};
            if (pause_fe) {
                // FE states: Start opens/leaves the pause menu; A, B, Y, X, the shoulders and the D-pad
                // are the FE input events the crossbar and challenge map states handle.
                using assets::FeInput;
                if (start_down && !start_was_down) pause_fe->toggle();
                if (pause_fe->active()) {
                    if (pressed(XINPUT_GAMEPAD_A)) pause_fe->input(FeInput::select);
                    if (pressed(XINPUT_GAMEPAD_B)) pause_fe->input(FeInput::back);
                    if (pressed(XINPUT_GAMEPAD_Y)) pause_fe->input(FeInput::legend);
                    if (pressed(XINPUT_GAMEPAD_X)) pause_fe->input(FeInput::option);
                    if (pressed(XINPUT_GAMEPAD_RIGHT_SHOULDER)) pause_fe->input(FeInput::tab_next);
                    if (pressed(XINPUT_GAMEPAD_LEFT_SHOULDER)) pause_fe->input(FeInput::tab_previous);
                    if (pressed(XINPUT_GAMEPAD_DPAD_UP)) pause_fe->input(FeInput::up);
                    if (pressed(XINPUT_GAMEPAD_DPAD_DOWN)) pause_fe->input(FeInput::down);
                    if (pressed(XINPUT_GAMEPAD_DPAD_LEFT)) pause_fe->input(FeInput::left);
                    if (pressed(XINPUT_GAMEPAD_DPAD_RIGHT)) pause_fe->input(FeInput::right);
                }
                pause_fe->update(options.screenshot ? 1.0/60.0 : static_cast<double>(dt));
                pause_open=pause_fe->active();
                pause_vertices.clear(); pause_batches.clear();
                pause_fe->render(pause_vertices,pause_batches);
                viewer.set_ui_frame(pause_vertices,pause_batches);
                const auto& fe_blur=pause_fe->blur();
                render::ScreenBlur screen_blur;
                screen_blur.enabled=fe_blur.enabled;
                screen_blur.radius[0]=fe_blur.radius[0]; screen_blur.radius[1]=fe_blur.radius[1];
                for(int c=0;c<3;++c) screen_blur.tint[c]=static_cast<float>(fe_blur.tint[c])/255.f;
                screen_blur.tint[3]=0.f;
                viewer.set_screen_blur(screen_blur);
                const auto& events=crossbar->events();
                for(;logged_events<events.size();++logged_events) std::cout << "FE " << events[logged_events] << "\n";
                for(;logged_fe_events<pause_fe->events.size();++logged_fe_events) std::cout << "FE " << pause_fe->events[logged_fe_events] << "\n";
                if (challenge_map) {
                    const auto& map_events=challenge_map->events();
                    if (map_events.size() < logged_map_events) logged_map_events = 0;
                    for(;logged_map_events<map_events.size();++logged_map_events) std::cout << "FE map " << map_events[logged_map_events] << "\n";
                }
            }
            start_was_down=start_down;
            previous_pause_buttons = buttons;
            if (pause_fe) {
                viewer.set_status(pause_open?(pause_fe->in_challenge_map()?"PAUSED | Challenge Map | B back, Y legend":"PAUSED | Start resumes"):"");
                viewer.set_body_debug_visible(!pause_open);
                viewer.set_gizmos_visible(!pause_open);
            }
            const float sim_dt=pause_open?0.f:dt;
            const float steer = connected ? deadzone(current.Gamepad.sThumbLX, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE) : 0.f;
            const bool push = connected && !pause_open && (buttons & (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_X));
            const bool push_pressed = push && !push_was_down && push_cooldown <= 0.f;
            push_was_down = push;
            push_cooldown = std::max(0.f, push_cooldown - dt);
            if (push_pressed) push_cooldown = 0.38f;
            const bool brake = connected && (buttons & XINPUT_GAMEPAD_B);
            const bool reset = connected && (buttons & XINPUT_GAMEPAD_BACK);
            const float flick_x = connected ? deadzone(current.Gamepad.sThumbRX, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE) : 0.f;
            const float flick_y = connected ? deadzone(current.Gamepad.sThumbRY, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE) : 0.f;
            if (!flick_crouched && flick_y < -0.45f) {
                flick_crouched = true;
                flick_x_at_crouch = flick_x;
            } else if (flick_crouched && flick_y < 0.45f &&
                       std::abs(flick_x) > std::abs(flick_x_at_crouch)) {
                // Track a sideways scoop during the crouch, even when it
                // happens after the initial down input.
                flick_x_at_crouch = flick_x;
            }
            const bool pop = flick_crouched && flick_y > 0.45f;
            if (pop && grounded) {
                if (std::abs(flick_x_at_crouch) > 0.42f && std::abs(flick_x) < 0.30f)
                    active_trick = FlickTrick::pop_shove_it;
                // In regular stance, the stock Flick-It direction is heel-side
                // (left) for a kickflip and toe-side (right) for a heelflip.
                else if (flick_x < -0.30f) active_trick = FlickTrick::kickflip;
                else if (flick_x > 0.30f) active_trick = FlickTrick::heelflip;
                else active_trick = FlickTrick::ollie;
                trick_time = 0.f;
                std::cout << "TRICK " << trick_name(active_trick) << '\n';
            }
            if (pop || !connected) flick_crouched = false;

            if (reset) {
                position = asset.spawn;
                velocity = {};
                yaw = asset.heading;
                grounded = false;
                support_point = {position.x, position.y - 0.88f, position.z};
                ground_normal = {0.f, 1.f, 0.f};
                active_trick = FlickTrick::none;
                trick_time = 0.f;
                viewer.follow(skater_id);
            }

            // Apply steering and drive in the supporting surface's tangent
            // plane. Project gravity onto that plane so hills accelerate or
            // resist the rider naturally instead of cancelling all vertical
            // movement at the next ray hit.
            yaw -= steer * sim_dt * (1.15f + std::min(length(velocity) * 0.12f, 1.5f));
            Vec3 forward{std::sin(yaw), 0.f, std::cos(yaw)};
            const bool was_grounded = grounded;
            if (grounded) {
                Vec3 tangent_forward = forward - ground_normal * dot(forward, ground_normal);
                tangent_forward = normalize(tangent_forward);
                // A/X are provisional push strokes, not continuous engine
                // force. Require a fresh button press and a short stroke
                // interval to avoid runaway prototype acceleration. This is a
                // stability guard, not a recovered retail cap or push constant.
                if (push_pressed) velocity = velocity + tangent_forward * 1.4f;
                const Vec3 gravity{0.f, -20.f, 0.f};
                velocity = velocity + (gravity - ground_normal * dot(gravity, ground_normal)) * sim_dt;
                velocity = velocity - ground_normal * dot(velocity, ground_normal);
                velocity = velocity * std::exp(-(brake ? 5.f : 0.28f) * dt);
                velocity = clamp_length(velocity, 12.f);
            } else {
                if (brake) velocity = velocity * std::max(0.f, 1.f - 5.f * dt);
                velocity.y -= 20.f * sim_dt;
            }
            if (pop && grounded) {
                velocity = velocity + ground_normal * 7.f;
                grounded = false;
            }
            position = position + velocity * sim_dt;
            if (active_trick != FlickTrick::none) trick_time += sim_dt;

            // Probe the board centre and both wheel contact points. A single
            // centre ray lets the rider sink/tilt through banked collision.
            const auto support_ray = [&](Vec3 offset) -> std::optional<RayHit> {
                const Vec3 origin = position + offset + Vec3{0.f, 5.f, 0.f};
                auto hit = viewer.collision().debug_raycast(origin, {0.f, -1.f, 0.f}, 30.f, false);
                if (hit && hit->normal.y < 0.f) hit->normal = hit->normal * -1.f;
                if (hit && hit->normal.y < 0.15f) return {};
                return hit;
            };
            const Vec3 wheel_offset = forward * 0.34f;
            const std::array<std::optional<RayHit>, 3> supports{
                support_ray({}), support_ray(wheel_offset), support_ray(wheel_offset * -1.f)};
            Vec3 next_support{}, next_normal{};
            unsigned support_count = 0;
            for (const auto& hit : supports) {
                if (!hit) continue;
                next_support = next_support + hit->point;
                next_normal = next_normal + hit->normal;
                ++support_count;
            }
            if (support_count) {
                next_support = next_support * (1.f / static_cast<float>(support_count));
                next_normal = normalize(next_normal);
                if (length(next_normal) < 0.001f) next_normal = {0.f, 1.f, 0.f};
                const float separation = dot(position - next_support, next_normal);
                const float normal_speed = dot(velocity, next_normal);
                const bool touching = separation <= 0.96f && separation >= -0.20f;
                const bool can_land = normal_speed <= 0.f && touching;
                if (!pop && touching && (was_grounded || can_land)) {
                    support_point = next_support;
                    ground_normal = next_normal;
                    position = support_point + ground_normal * 0.88f;
                    if (normal_speed < 0.f) velocity = velocity - ground_normal * normal_speed;
                    velocity = velocity - ground_normal * dot(velocity, ground_normal);
                    grounded = true;
                    if (active_trick != FlickTrick::none && trick_time > 0.18f) active_trick = FlickTrick::none;
                } else grounded = false;
            } else grounded = false;

            TransformSnapshot snapshot;
            snapshot.sim_tick = ++tick;
            BodyTransform skater{};
            skater.stable_id = skater_id;
            if (reset) skater.flags |= body_flags::teleported;
            const Vec3 actor_origin = grounded ? support_point : position - Vec3{0.f, 0.88f, 0.f};
            skater.position[0] = actor_origin.x;
            skater.position[1] = actor_origin.y;
            skater.position[2] = actor_origin.z;
            const float lean = -steer * 0.18f;
            const float tuck = flick_crouched ? 0.28f : (!grounded ? 0.18f : 0.f);
            const auto skater_base = quaternion_from_up_forward(grounded ? ground_normal : Vec3{0.f,1.f,0.f}, forward);
            const auto skater_q = multiply_quaternions(skater_base,
                multiply_quaternions(axis_rotation({0.f, 0.f, 1.f}, lean), axis_rotation({1.f, 0.f, 0.f}, tuck)));
            std::copy(skater_q.begin(), skater_q.end(), skater.rotation);
            if (flick_crouched) skater.position[1] -= 0.12f;
            snapshot.bodies.push_back(skater);

            BodyTransform board{};
            board.stable_id = board_id;
            if (reset) board.flags |= body_flags::teleported;
            const Vec3 board_origin = grounded ? support_point : position - Vec3{0.f, 0.88f, 0.f};
            board.position[0] = board_origin.x;
            board.position[1] = board_origin.y;
            board.position[2] = board_origin.z;
            auto board_q = quaternion_from_up_forward(grounded ? ground_normal : Vec3{0.f,1.f,0.f}, forward);
            if (active_trick != FlickTrick::none && !grounded) {
                const float blend = std::clamp(trick_time / 0.52f, 0.f, 1.f);
                const float spin = 2.f * std::numbers::pi_v<float> * blend;
                std::array<float, 4> trick_q{};
                switch (active_trick) {
                case FlickTrick::kickflip: trick_q = axis_rotation({0.f, 0.f, 1.f}, spin); break;
                case FlickTrick::heelflip: trick_q = axis_rotation({0.f, 0.f, 1.f}, -spin); break;
                case FlickTrick::pop_shove_it: trick_q = axis_rotation({0.f, 1.f, 0.f}, spin); break;
                case FlickTrick::ollie: trick_q = axis_rotation({1.f, 0.f, 0.f}, 0.25f * std::sin(std::numbers::pi_v<float> * blend)); break;
                default: break;
                }
                board_q = multiply_quaternions(board_q, trick_q);
            }
            std::copy(board_q.begin(), board_q.end(), board.rotation);
            snapshot.bodies.push_back(board);
            viewer.publish(snapshot);
            viewer.set_follow_speed(length(velocity));

            char status[192];
            std::snprintf(status, sizeof status, "%s | %s | speed %.1f | %s",
                          grounded ? "grounded" : "airborne", trick_name(active_trick), length(velocity),
                          controller_connected ? "XInput connected" : "XInput disconnected");
            viewer.set_status(status);
        }
        return viewer.validation_messages() == 0 ? 0 : 5;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
}









