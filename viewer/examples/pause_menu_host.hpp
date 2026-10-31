#pragma once
// HOST: retail pause frontend (core_menu crossbar + Challenge Map) driven from an
// XInput button word and composited by a DebugViewer. Shared by the kinematic
// playtest and the deck viewer; presentation and FE state only, never simulation.
#include "skate3/viewer/debug_viewer.hpp"
#include "skate3/assets/apt.hpp"
#include "skate3/assets/apt_renderer.hpp"
#include "skate3/assets/crossbar_menu.hpp"
#include "skate3/assets/challenge_map.hpp"
#include "skate3/assets/mission_entry.hpp"
#include "skate3/assets/loading_screen.hpp"
#include "skate3/assets/trick_display.hpp"
#include "skate3/assets/freeskate_options.hpp"
#include "skate3/assets/welcome_setup.hpp"
#include "skate3/assets/spawn_skater.hpp"
#include "skate3/assets/rx2_ui_textures.hpp"
#include "skate3/assets/rx2_world.hpp"
#include "skate3/assets/game_data.hpp"
#include <windows.h>
#include <Xinput.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <thread>
#include <filesystem>
#include <fstream>
#include "skate3/assets/native_unlock_save.hpp"
#include <functional>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace skate3::viewer::host {

// Looks next to the request first, then up to eight parents of the executable.
inline std::filesystem::path resolve_demo_asset(const std::filesystem::path& requested) {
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

struct PauseMenuOptions {
    std::optional<std::filesystem::path> menu_base; // core_menu without extension; discovered under work/retail-ui when unset
    std::filesystem::path exe_image;                // TU3 memory image for the crossbar tables
    std::string crossbar_mode="Career";
    assets::CrossbarProgression career_progress;
    bool mission_entries=false;
    bool setup_resources=false; // Explicit startup/setup host only; no gameplay reload overhead.
    bool all_skaters=false; // Explicit content inspection only; never normal new-profile admission.
    std::vector<std::string> unlocked_skater_recipes; // Profile producer supplies genuine later unlocks; empty starts from native seeds.
};

// Gates come from native Observatory reward references, never NPC spawn lists.
inline std::vector<std::string> completion_character_unlocks(const std::filesystem::path& path,const std::set<std::string>& completed){
    std::ifstream input(path);std::set<std::string> earned;
    for(std::string line;std::getline(input,line);){
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        const auto split=line.find('|');
        if(split==std::string::npos||split==0||split+1==line.size())throw std::runtime_error("Invalid original character reward gate");
        if(completed.contains(line.substr(0,split)))earned.insert(line.substr(split+1));
    }
    return {earned.begin(),earned.end()};
}

inline std::vector<std::string> saved_character_unlocks(const assets::NativeUnlockChunk& chunk,const std::filesystem::path& roster){
    std::ifstream input(roster);std::set<std::string> names;
    for(std::string line;std::getline(input,line);){
        std::istringstream row(line);std::string group,recipe;
        if(!std::getline(row,group,'|')||!std::getline(row,recipe,'|'))continue;
        if(chunk.contains(1,assets::native_unlock_name_hash(recipe)))names.insert(recipe);
    }
    return {names.begin(),names.end()};
}

class PauseMenuHost {
public:
    // Returns null when no core_menu movie is available (the host runs without a menu).
    static std::unique_ptr<PauseMenuHost> load(PauseMenuOptions o) {
        if(o.menu_base) o.menu_base=resolve_demo_asset(*o.menu_base);
        else {
            auto discovered=resolve_demo_asset("work/retail-ui/core_menu.apt");
            if(std::filesystem::exists(discovered)){discovered.replace_extension();o.menu_base=discovered;}
        }
        if(!o.menu_base) return {};
        auto host=std::unique_ptr<PauseMenuHost>(new PauseMenuHost);
        host->build(o);
        return host;
    }

    assets::WelcomeSetupScreen* welcome_setup_screen() const {return welcome_setup.get();}
    assets::WelcomeSetupModel& welcome_setup_model() {return welcome_model;}
    void upload(DebugViewer& viewer) const { viewer.upload_ui_textures(pause_textures); }
    bool same_ui_textures(const PauseMenuHost& other) const {
        if(pause_textures.size()!=other.pause_textures.size())return false;
        for(std::size_t i=0;i<pause_textures.size();++i){const auto& a=pause_textures[i];const auto& b=other.pause_textures[i];
            if(a.name!=b.name||a.width!=b.width||a.height!=b.height||a.rgba!=b.rgba)return false;
        }
        return true;
    }
    assets::TrickDisplayScreen* trick_display_screen()const{return trick_display.get();}
    assets::FreeSkateOptionsScreen* freeskate_options_screen()const{return freeskate_options.get();}
    assets::FreeSkateOptionsModel& freeskate_options_model(){return freeskate_model;}
    bool can_reuse_for(const PauseMenuOptions& o)const{return (!o.mission_entries||bool(entry_screen))&&roster_unlocks_==o.unlocked_skater_recipes&&roster_all_==o.all_skaters;}
    void prepare_mode(std::string_view mode){
        if(pause_fe->active())pause_fe->toggle();
        if(crossbar_model->mode().key!=mode){
            const auto progress=crossbar_model->progression;const auto facts=crossbar_model->facts;
            *crossbar_model=assets::CrossbarMenuModel(*crossbar_tables,pause_localization.get(),std::string(mode));
            crossbar_model->progression=progress;crossbar_model->facts=facts;
        }
        loading_outro=false;previous_buttons=0;
    }
    assets::SpawnSkaterScreen* spawn_skater_screen()const{return spawn_skater.get();}
    assets::SpawnSkaterModel& spawn_skater_model(){return spawn_model;}
    bool take_resume_career_request(){return pause_fe->take_resume_career_request();}
    bool in_spawn_skater()const{return pause_fe->in_spawn_skater();}
    void open_spawn_picker(){pause_fe->open_spawn_picker();}
    void toggle() { pause_fe->toggle(); }
    void update_for_test(double seconds){pause_fe->update(seconds);}
    void input(assets::FeInput key){pause_fe->input(key); }
    assets::MissionEntryModel& mission_entry_model(){return entry_model;}
    assets::MissionEntryScreen* mission_entry_screen(){return entry_screen.get();}
    const assets::MissionEntryScreen* mission_entry_screen()const{return entry_screen.get();}
    bool active() const { return pause_fe->active(); }
    assets::ChallengeMapModel& mission_map_model(){return challenge_map_model;}
    assets::ChallengeMapScreen* mission_map_screen(){return challenge_map.get();}
    bool in_challenge_map() const { return pause_fe->in_challenge_map(); }
    std::string selected_crossbar_item()const{const auto* i=crossbar->selected_item();return i?i->name:std::string{};}
    bool in_free_skate_options()const{return pause_fe->in_free_skate_options();}
    bool freeskate_open() const { return freeskate_options&&freeskate_options->is_open()&&!pause_fe->active(); }

    // One frame: Start opens/leaves the pause menu; A, B, Y, X, the shoulders and the D-pad
    // are the FE input events the crossbar and challenge map states handle.
    void frame(DebugViewer& viewer, WORD buttons, double dt) {
        using assets::FeInput;
        const auto pressed=[&](WORD b){return (buttons&b)!=0&&(previous_buttons&b)==0;};
        if (freeskate_options&&freeskate_options->is_open()&&!pause_fe->active()) { // opened without the pause menu (--freeskate-options): the pad drives only this screen
            if (pressed(XINPUT_GAMEPAD_B)) freeskate_options->input(FeInput::back);
            if (pressed(XINPUT_GAMEPAD_DPAD_UP)) freeskate_options->input(FeInput::up);
            if (pressed(XINPUT_GAMEPAD_DPAD_DOWN)) freeskate_options->input(FeInput::down);
            if (pressed(XINPUT_GAMEPAD_DPAD_LEFT)) freeskate_options->input(FeInput::left);
            if (pressed(XINPUT_GAMEPAD_DPAD_RIGHT)) freeskate_options->input(FeInput::right);
            previous_buttons=buttons;
        } else
        if (pressed(XINPUT_GAMEPAD_START)&&entry_model.view!=assets::MissionEntryModel::View::confirmation) pause_fe->toggle();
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
        previous_buttons=buttons;
        pause_fe->update(dt);
        pause_vertices.clear(); pause_batches.clear();
        if(trick_display&&!pause_fe->active()&&!loading_outro){trick_display->update(dt);trick_display->render(pause_vertices,pause_batches);}
        if(entry_screen){entry_screen->update(dt);if(!pause_fe->active())entry_screen->render(pause_vertices,pause_batches);}
        pause_fe->render(pause_vertices,pause_batches);
        if(loading_outro&&loading_screen){
            if(compact_loading_){if(viewer.character_pose_ready())loading_outro=false;else{loading_screen->update(dt);loading_screen->render_black_transition(pause_vertices,pause_batches);}}
            else{loading_screen->update(dt);loading_screen->render(pause_vertices,pause_batches);if(loading_screen->outro_complete())loading_outro=false;}
        }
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
    // ---- Original loading screen (screens/main/tiploader + the autosave wheel) ----
    void compact_loading(bool value){compact_loading_=value;}
    bool has_loading_screen() const { return static_cast<bool>(loading_screen); }
    void begin_loading() { if(loading_screen) { loading_screen->restart(); loading_clock = std::chrono::steady_clock::now();loading_frames=0;loading_max_gap=0; } }
    // One animated loading frame on `viewer` (a placeholder viewer that owns the window). Returns false once the window was closed.
    bool tick_loading(DebugViewer& viewer) {
        if(!loading_screen) return true;
        const auto now=std::chrono::steady_clock::now();
        const double elapsed=std::chrono::duration<double>(now-loading_clock).count();
        loading_max_gap=(std::max)(loading_max_gap,elapsed);++loading_frames;
        const double dt=(std::min)(0.1,elapsed);
        loading_clock=now;
        loading_screen->update(dt);
        pause_vertices.clear(); pause_batches.clear();
        if(compact_loading_)loading_screen->render_black_transition(pause_vertices,pause_batches);else loading_screen->render(pause_vertices,pause_batches);
        viewer.set_ui_frame(pause_vertices,pause_batches);
        viewer.set_screen_blur(render::ScreenBlur{});
        const bool open=viewer.frame();
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
        return open;
    }
    // Fade the loading screen out over the world that just finished loading (its own outro timeline).
    void begin_loading_outro() { if(compact_loading_){loading_outro=true;return;} if(loading_screen) { loading_screen->begin_outro(); loading_outro=true; } }
    void adopt_loading(PauseMenuHost& other) { compact_loading_=other.compact_loading_;loading_screen=std::move(other.loading_screen);loading_clock=other.loading_clock;loading_frames=other.loading_frames;loading_max_gap=other.loading_max_gap; }
    void report_loading() const { std::cout<<"LOADING presentation frames="<<loading_frames<<" max_gap_ms="<<loading_max_gap*1000.0<<'\n'; }
    // Legacy blocking presentation (kept for reference): plays the intro for at least `minimum_frames` presented frames.
    bool show_loading(DebugViewer& viewer, unsigned minimum_frames = 72) {
        if(!loading_screen) return true;
        loading_screen->restart();
        render::ScreenBlur no_blur;
        for(unsigned n=0;n<300&&(n<minimum_frames||!loading_screen->intro_complete());++n) {
            loading_screen->update(1.0/60.0);
            pause_vertices.clear(); pause_batches.clear();
            if(compact_loading_)loading_screen->render_black_transition(pause_vertices,pause_batches);else loading_screen->render(pause_vertices,pause_batches);
            viewer.set_ui_frame(pause_vertices,pause_batches);
            viewer.set_screen_blur(no_blur);
            if(!viewer.frame()) return false;
        }
        std::cout << "LOADING screen shown (original tiploader movie)\n";
        for(const auto& m:loading_screen->missing())std::cout<<"LOADING unhandled host call "<<m<<"\n";
        for(const auto& w:loading_screen->warnings())std::cout<<"LOADING warning "<<w<<"\n";
        return true;
    }
    const char* status() const {
        return pause_fe->active()?(pause_fe->in_challenge_map()?"PAUSED | Challenge Map | B back, Y legend":"PAUSED | Start resumes"):"";
    }

private:
    std::vector<std::string> roster_unlocks_;
    bool roster_all_=false;
    assets::WelcomeSetupModel welcome_model;
    std::unique_ptr<assets::WelcomeSetupScreen> welcome_setup;
    PauseMenuHost()=default;

    static std::vector<std::uint8_t> read(const std::filesystem::path& path) {
        std::ifstream f(path, std::ios::binary);
        if (!f) throw std::runtime_error("cannot open menu asset: " + path.string());
        return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(f)), {});
    }

    void build(PauseMenuOptions& o) {
        roster_unlocks_=o.unlocked_skater_recipes;roster_all_=o.all_skaters;
        const auto retail_root=resolve_demo_asset("work/retail-ui");
        const auto authored_root=resolve_demo_asset("work/retail-ui/authored");
        const auto global_path=retail_root/"english-global.bin";
        const auto histogram_path=retail_root/"english-histogram.bin";
        if(std::filesystem::exists(global_path)&&std::filesystem::exists(histogram_path))
            pause_localization=std::make_shared<assets::AptLocalization>(assets::AptLocalization::parse(read(global_path),read(histogram_path)));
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
        // Native fe_fonts rows supply APT aliases and scales. Bitmap Family/Size
        // alone do not describe the runtime font (notably FuturaOuterGlow).
        auto font_db=resolve_demo_asset("private/game-data/big/db.big");
        if(std::filesystem::is_regular_file(font_db)){
            const auto database=assets::load_attrib_database(font_db);
            for(const char* file:{"futuraheavy","futurashadow","futuraoverprint","futuraglow","futuraouterglow"}){
                const auto* row=database.find_collection("fe_fonts",file);if(!row)continue;
                const auto value=[&](std::string_view field){auto f=database.resolve_field(*row,field);if(!f)throw std::runtime_error("Missing native font field "+std::string(field));return *f->value;};
                const auto source=value("FileName").text();
                const auto bank=std::string(source=="futuraheavy"?"Futura Std Medium":source=="futurashadow"?"Futura Shadow":source=="futuraoverprint"?"Futura Overprint":"Futura Glow");
                const auto found=pause_fonts.find(bank);if(found==pause_fonts.end())continue;
                auto binding=found->second;
                binding.native_layout=assets::AptFontLayout{value("ScaleX").as_float(),value("ScaleY").as_float(),value("OffsetX").as_float(),value("OffsetY").as_float()};
                pause_fonts.insert_or_assign(value("AptName").text(),std::move(binding));
            }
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
            context->localization_owner=pause_localization;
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
        if(o.exe_image.empty()){
            const auto local=resolve_demo_asset("private/menu/tu3-mapped.bin");
            o.exe_image=std::filesystem::is_regular_file(local)?local:resolve_demo_asset("../skate 3 recomp/.local/tu3-reference/tu3-mapped.bin");
        }
        if(!std::filesystem::exists(o.exe_image)) throw std::runtime_error("crossbar tables need an unpacked executable image (--exe-image): "+o.exe_image.string());
        crossbar_tables=std::make_unique<assets::CrossbarTables>(assets::CrossbarTables::extract(read(o.exe_image),0x82000000u));
        crossbar_model=std::make_unique<assets::CrossbarMenuModel>(*crossbar_tables,pause_localization.get(),o.crossbar_mode);
        crossbar_model->progression=o.career_progress;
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
                [this](std::string_view path)->const assets::AptTextureBinding* {
                    const auto it=fe_images.find(path); return it==fe_images.end()?nullptr:&it->second; });
        }
        if(o.mission_entries){
            const auto overlay=load_movie("source/screens/hud2/actionoverlay2");
            const auto poster=load_movie("source/screens/challenge/challenge_signup");
            entry_screen=std::make_unique<assets::MissionEntryScreen>(overlay,poster,entry_model,[this](std::string_view name)->const assets::AptTextureBinding*{const auto i=fe_images.find(name);return i==fe_images.end()?nullptr:&i->second;});
        }
        if(const auto hud=load_movie("source/screens/hud2/trickdisplay2"))trick_display=std::make_unique<assets::TrickDisplayScreen>(hud);
        if(o.setup_resources){if(const auto welcome=load_movie("source/screens/bootflow/welcomescreen"))welcome_setup=std::make_unique<assets::WelcomeSetupScreen>(welcome,welcome_model);}
        if(const auto fso=load_movie("source/screens/main/freeskate_options"))freeskate_options=std::make_unique<assets::FreeSkateOptionsScreen>(fso,freeskate_model);
        if(const auto loading_context=load_movie("source/screens/main/tiploader")){loading_screen=std::make_unique<assets::LoadingScreen>(loading_context,load_movie("source/controls/autosave"));
            // HOST placeholder: the retail screen shows five lifetime stats of the player's profile (names/format from a retail capture); there is no profile here, so a new career's zeros are shown.
            loading_screen->set_stats({{"Groin Hits","0"},{"Total Invert Time","00:00.00 s"},{"Distance Travelled","0.0 ft"},{"Total Bail Distance","0.0 ft"},{"Total Spread Eagle Time","00:00.00 s"}});
            loading_screen->restart();}
        pause_fe=std::make_unique<assets::PauseFrontEnd>(*crossbar,challenge_map.get());
        const auto fe_lookup=[this](std::string_view name)->const assets::AptTextureBinding*{const auto i=fe_images.find(name);return i==fe_images.end()?nullptr:&i->second;};
        if(welcome_setup){welcome_setup->textures=fe_lookup;
            welcome_setup->key_up=static_cast<int>(crossbar_tables->apt_keys.at("AptUp"));
            welcome_setup->key_down=static_cast<int>(crossbar_tables->apt_keys.at("AptDown"));
        }
        if(freeskate_options)freeskate_options->textures=fe_lookup;
        pause_fe->set_free_skate_options(freeskate_options.get());
        // Free Play skater picker (cas/spawnskater). HOST rows: private/menu/skater-roster.txt (tools/skater_roster.py).
        if(const auto picker=load_movie("source/screens/cas/spawnskater")){
            std::ifstream roster(resolve_demo_asset("private/menu/freeplay-roster.txt"));
            const auto text16=[](std::string_view s){std::u16string out;for(char c:s)out.push_back(static_cast<char16_t>(static_cast<unsigned char>(c)));return out;};
            // Retail capture: header 'You' / the player's skater 'The Legend' / header 'Pro Skaters:' / the pros alphabetically.
            // HOST: the strings are literal (their FE label ids are not recovered).
            spawn_model.rows.push_back({"",text16("You"),true,false});
            spawn_model.rows.push_back({"player",text16("The Legend"),false,false});
            std::vector<assets::SpawnSkaterModel::Row> pros,others;
            for(std::string line;std::getline(roster,line);){
                if(!line.empty()&&line.back()=='\r')line.pop_back();
                std::vector<std::string> fields;std::istringstream stream(line);for(std::string field;std::getline(stream,field,'|');)fields.push_back(std::move(field));
                if(fields.size()!=6)throw std::runtime_error("Invalid original FreePlay roster; regenerate tools/cas/export_freeplay_roster.py");
                const bool unlocked=fields[3]=="1"||o.all_skaters||std::find(o.unlocked_skater_recipes.begin(),o.unlocked_skater_recipes.end(),fields[1])!=o.unlocked_skater_recipes.end();
                if(!unlocked)continue;
                assets::SpawnSkaterModel::Row row;row.recipe=fields[1];row.regular_stance=fields[4]=="1";
                row.name=pause_localization->find(fields[2]).value_or(text16(fields[1]));
                const auto native=resolve_demo_asset(std::filesystem::path("private/npcs/pros_f")/(row.recipe+".s3skater"));
                row.enabled=std::filesystem::exists(native); // Missing local conversion must never select a different/broken character.
                if(fields[0]=="pro")pros.push_back(std::move(row));else if(fields[0]=="other")others.push_back(std::move(row));
            }
            const auto append_group=[&](auto& rows,std::u16string title){if(rows.empty())return;std::sort(rows.begin(),rows.end(),[](const auto& a,const auto& b){return a.name<b.name;});spawn_model.rows.push_back({"",std::move(title),true,false});for(auto& row:rows)spawn_model.rows.push_back(std::move(row));};
            append_group(pros,u"Pro Skaters:");append_group(others,u"Other Skaters:");
            if(!roster.is_open())std::cerr<<"FREEPLAY_ROSTER original inputs missing; only player available (export_freeplay_roster.py)\n";
            spawn_model.highlight=1; // 'The Legend'
            if(spawn_model.rows.size()>1){
                spawn_skater=std::make_unique<assets::SpawnSkaterScreen>(picker,spawn_model);
                spawn_skater->textures=fe_lookup;
                if(const auto up=crossbar_tables->apt_keys.find("AptUp");up!=crossbar_tables->apt_keys.end())spawn_skater->key_up=up->second;
                if(const auto down=crossbar_tables->apt_keys.find("AptDown");down!=crossbar_tables->apt_keys.end())spawn_skater->key_down=down->second;
                pause_fe->set_spawn_skater(spawn_skater.get());
            }
        }
        std::cout << "FrontEnd screen registry: " << crossbar_tables->screen_templates.size() << " templates";
        for(const auto& screen : crossbar_tables->screen_templates) if(screen.name=="TeamManagement"||screen.name=="OfflineProfile"||screen.name=="FreeSkateOption"||screen.name=="PartyPlay") std::cout << " [" << screen.name << "=" << screen.movie << "]";
        std::cout << std::endl;
        std::cout << "Crossbar: mode " << crossbar_model->mode().key << " (" << crossbar_tables->items.size() << " items) movies="
                  << movie_cache.size() << " textures=" << pause_textures.size() << (challenge_map?" challenge map ready":"") << "\n";
    }

    assets::MissionEntryModel entry_model;
    std::shared_ptr<assets::AptLocalization> pause_localization;
    std::vector<assets::SkateTexture> pause_textures;
    std::map<std::string,assets::AptFontBinding> pause_fonts;
    std::vector<render::UiVertex> pause_vertices;
    std::vector<render::UiBatch> pause_batches;
    std::unique_ptr<assets::CrossbarTables> crossbar_tables;
    std::unique_ptr<assets::CrossbarMenuModel> crossbar_model;
    std::unique_ptr<assets::CrossbarScreen> crossbar;
    assets::ChallengeMapModel challenge_map_model;
    std::map<std::string,assets::AptTextureBinding,std::less<>> fe_images; // fe\source\images\... -> UI texture slot
    std::unique_ptr<assets::ChallengeMapScreen> challenge_map;
    std::unique_ptr<assets::PauseFrontEnd> pause_fe;
    std::unique_ptr<assets::MissionEntryScreen> entry_screen;
    std::unique_ptr<assets::LoadingScreen> loading_screen;
    std::unique_ptr<assets::TrickDisplayScreen> trick_display;
    assets::FreeSkateOptionsModel freeskate_model;
    std::unique_ptr<assets::FreeSkateOptionsScreen> freeskate_options;
    assets::SpawnSkaterModel spawn_model;
    std::unique_ptr<assets::SpawnSkaterScreen> spawn_skater;
    std::chrono::steady_clock::time_point loading_clock=std::chrono::steady_clock::now();
    bool loading_outro=false,compact_loading_=false;
    unsigned loading_frames=0;double loading_max_gap=0;
    WORD previous_buttons=0;
    std::size_t logged_events=0, logged_map_events=0, logged_fe_events=0;
};

} // namespace skate3::viewer::host
