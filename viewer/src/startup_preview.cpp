// Original TU3 boot presentation: ESRB -> EA/Black Box -> press-start.
#include "win32_window.hpp"
#include "startup_movie.hpp"
#include "startup_fe_sound.hpp"
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/apt_script.hpp"
#include "skate3/assets/rx2_ui_textures.hpp"
#include "skate3/assets/rx2_world.hpp"
#include "skate3/render/png_writer.hpp"
#include <windows.h>
#include <Xinput.h>
#include <chrono>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <set>
using namespace skate3;
namespace {
std::vector<std::uint8_t> read(const std::filesystem::path& path){
    std::ifstream f(path,std::ios::binary);if(!f)throw std::runtime_error("Missing original FE asset: "+path.string());
    return {(std::istreambuf_iterator<char>(f)),{}};
}
struct Library {
    std::filesystem::path base;
    std::vector<assets::SkateTexture> textures;
    std::map<std::string,assets::AptFontBinding> fonts;
    std::map<std::string,assets::AptTextureBinding> buttons;
    assets::AptLocalization localization;
    std::map<std::string,std::shared_ptr<assets::AptMovieContext>> movies;
    explicit Library(std::filesystem::path root):base(std::move(root)),localization(assets::AptLocalization::parse(read(base/"english-global.bin"),read(base/"english-histogram.bin"))){
        for(const char* name:{"futuraheavy","futurashadow","futuraoverprint","futuraglow"}){
            const auto metrics=read(base/(std::string(name)+".bmpFont")),rx2=read(base/(std::string(name)+".rx2"));
            const auto meta=assets::parse_rx2(rx2);auto decoded=assets::decode_rx2_ui_textures(rx2);
            if(meta.textures.empty()||decoded.empty())throw std::runtime_error("Missing original font atlas");
            const std::string text(metrics.begin(),metrics.end());const auto at=text.find("Family:");if(at==std::string::npos)throw std::runtime_error("Missing font family");
            auto family=text.substr(at+7,text.find_first_of("\r\n",at)-at-7);family.erase(0,family.find_first_not_of(' '));
            fonts.emplace(family,assets::AptFontBinding{assets::parse_apt_bitmap_font(metrics),{static_cast<std::uint32_t>(textures.size()),meta.textures.front().width,meta.textures.front().height}});
            textures.insert(textures.end(),std::make_move_iterator(decoded.begin()),std::make_move_iterator(decoded.end()));
        }
    }
    void load_buttons(){
        const auto bytes=read(base/"buttons.rx2");const auto meta=assets::parse_rx2(bytes);auto decoded=assets::decode_rx2_ui_textures(bytes);
        if(meta.textures.size()!=decoded.size())throw std::runtime_error("Incomplete original button textures");
        for(std::size_t i=0;i<decoded.size();++i){const auto name=std::filesystem::path(meta.textures[i].name).filename().string();buttons.emplace(name,assets::AptTextureBinding{static_cast<std::uint32_t>(textures.size()),decoded[i].width,decoded[i].height});textures.push_back(std::move(decoded[i]));}
        if(!buttons.contains("button_Start.Texture"))throw std::runtime_error("Original Start button glyph is missing");
    }
    std::shared_ptr<assets::AptMovieContext> load(std::string key){
        std::replace(key.begin(),key.end(),'\\','/');auto relative=std::filesystem::path(key);relative.replace_extension();key=relative.generic_string();
        if(movies.contains(key))return movies.at(key);
        auto file=base/"authored"/relative;file.replace_extension(".apt");auto constants=file;constants.replace_extension(".const");
        auto movie=std::make_shared<assets::AptMovieContext>();movie->asset=std::make_shared<assets::AptAsset>(assets::parse_apt(read(file),read(constants),file.string()));
        auto geometry=file;geometry.replace_extension(".geo");movie->geometry=std::make_shared<assets::AptGeometry>(assets::parse_apt_geo(read(geometry)));
        movie->fonts=fonts;movie->fallback_font="Futura Std Medium";movie->localization=&localization;movies.emplace(key,movie);
        auto image=file;image.replace_extension(".rx2");
        if(std::filesystem::is_regular_file(image)){
            const auto data=read(image);const auto meta=assets::parse_rx2(data);auto decoded=assets::decode_rx2_ui_textures(data);const auto first=static_cast<std::uint32_t>(textures.size());
            for(std::size_t i=0;i<meta.textures.size()&&i<decoded.size();++i){auto name=std::filesystem::path(meta.textures[i].name).filename().string();const auto dot=name.find(".Texture");if(dot==std::string::npos)continue;movie->texture_slots[std::stoi(name.substr(0,dot))]={first+static_cast<std::uint32_t>(i),decoded[i].width,decoded[i].height};}
            textures.insert(textures.end(),std::make_move_iterator(decoded.begin()),std::make_move_iterator(decoded.end()));
        }
        for(const auto& imported:movie->asset->imports){auto child=load(imported.file);const auto symbol=std::find_if(child->asset->exports.begin(),child->asset->exports.end(),[&](const auto& e){return e.name==imported.name;});if(symbol==child->asset->exports.end())throw std::runtime_error("Missing original APT import: "+imported.name);movie->imports[imported.character_id]={child,symbol->character_id};}
        return movie;
    }
};
struct Host:assets::AptHost {
    bool edge_offset=false,intro_complete=false,outro_complete=false;std::set<std::string> callbacks;std::vector<std::string> sounds;
    const std::map<std::string,assets::AptTextureBinding>* buttons=nullptr;
    const assets::AptTextureBinding* image_texture(std::string_view name)const override{if(!buttons)return nullptr;const auto i=buttons->find(std::string(name));return i==buttons->end()?nullptr:&i->second;}
    assets::AptValue global(std::string_view name)override{
        // Symbolic platform identities preserve the authored Xbox/PS3 comparison;
        // these are HOST symbols, not guessed numeric platform enum values.
        if(name=="PlatformCurrent")return assets::AptValue::of("Xbox360");
        if(name=="Platform_PS3")return assets::AptValue::of("PS3");
        if(name=="Screen_EdgeOffset")return assets::AptValue::of(edge_offset);
        if(name=="ScreenManager"||name=="Game"||name=="Audio")return assets::AptValue::path("_global."+std::string(name));
        // TU3 resolves FE_SOUND_* natively (no such string in the image); keep the authored name
        // as a HOST symbol and map it to its `fe` record when played.
        if(name.starts_with("FE_SOUND_"))return assets::AptValue::of(std::string(name));
        return {};
    }
    void call(const assets::AptValue& object,std::string_view method,std::span<const assets::AptValue> args)override{
        if(object.text=="_global.ScreenManager"){if(method=="IntroComplete")intro_complete=true;if(method=="OutroComplete")outro_complete=true;}
        if(object.text=="_global.Audio"&&method=="PlaySound"&&!args.empty())sounds.push_back(args[0].to_string());
        auto event=object.text+"."+std::string(method);
        if(object.text=="_global.Audio"){event+="(";for(std::size_t i=0;i<args.size();++i)event+=(i?",":"")+args[i].to_string();event+=")";}
        if(callbacks.insert(event).second)std::cout<<"APT_CALLBACK "<<event<<'\n';
    }
};
}
int main(int argc,char** argv){try{
    std::cout<<std::unitbuf;
    std::filesystem::path root="work/retail-ui",screenshot,data="../skate 3 data/game/data",fe_audio="private/startup-audio/sk8_menu",fe_wav;
    std::string preview;unsigned frames=0,ticks=0;double limit_seconds=0;int state=1,test_start_ms=-1;bool validation=false,freeze=false,edge=false,mute=false,fixed=false;
    for(int i=1;i<argc;++i){const std::string arg=argv[i];auto next=[&](){if(++i>=argc)throw std::runtime_error("Missing argument for "+arg);return std::string(argv[i]);};
        if(arg=="--seconds")limit_seconds=std::stod(next());else if(arg=="--frames")frames=static_cast<unsigned>(std::stoul(next()));else if(arg=="--ticks")ticks=static_cast<unsigned>(std::stoul(next()));else if(arg=="--screenshot")screenshot=next();else if(arg=="--assets")root=next();else if(arg=="--game-data")data=next();else if(arg=="--movie")preview=next();else if(arg=="--state")state=std::stoi(next());else if(arg=="--validation")validation=true;else if(arg=="--freeze")freeze=true;else if(arg=="--edge-offset")edge=true;else if(arg=="--mute")mute=true;else if(arg=="--fixed-step")fixed=true;else if(arg=="--test-start-ms")test_start_ms=std::stoi(next());else if(arg=="--fe-audio")fe_audio=next();else if(arg=="--fe-sound-wav")fe_wav=next();else if(arg=="--help"){std::cout<<"VIEW_STARTUP: native ESRB / EA-Black Box / press-start. Enter or controller Start; Escape closes.\n--movie pressstart|esrb|welcomescreen|coachfrank: authored screen diagnostic\n--mute --validation --frames N --ticks N --freeze --screenshot PATH\n--fixed-step: 16ms diagnostic clock, requires --mute; --test-start-ms N: diagnostic Start gesture after N ms at press-start.\n--fe-audio DIR: decoded sk8_menu samples (tools/prepare_startup_audio.py; default private/startup-audio/sk8_menu)\n--fe-sound-wav PATH: also write each rendered front-end sound (5.1 PCM16) for comparison.\n";return 0;}else throw std::runtime_error("Unknown startup argument: "+arg);
    }
    if(fixed&&!mute)throw std::runtime_error("--fixed-step requires --mute (diagnostic clock)");
    if(!screenshot.empty()&&!frames)frames=120;
    if(!preview.empty()&&preview!="pressstart"&&preview!="esrb"&&preview!="welcomescreen"&&preview!="coachfrank")throw std::runtime_error("Unknown original bootflow screen");
    Library library(root);library.load_buttons();
    auto legal=library.load("source/screens/bootflow/esrb"),press=library.load("source/screens/bootflow/pressstart");
    auto context=preview.empty()?legal:library.load("source/screens/bootflow/"+preview);
    std::unique_ptr<viewer::StartupMovie> movie;
    float interrupt_ms=0;
    const auto movie_slot=static_cast<std::uint32_t>(library.textures.size());
    auto db=assets::load_attrib_database(data/"big/db.big");
    std::unique_ptr<viewer::FrontendSound> fe_sound;
    if(std::filesystem::is_directory(fe_audio))fe_sound=std::make_unique<viewer::FrontendSound>(data/"audio/audiofiles.big",fe_audio);
    else std::cout<<"FE_SOUND_UNAVAILABLE decoded sk8_menu samples missing at "<<fe_audio.string()<<" (tools/prepare_startup_audio.py); front-end sounds stay silent\n";
    // sub_824955B8: an `fe` record's +8 sk8_menu sound (>=1 plays) at its +4 level (>0 plays).
    // Master volume word: free-skate MixMap output 0 (14568/32767), INFERRED for the FE state.
    auto play_record=[&](const std::string& record){
        const auto* c=db.find_collection("fe",record);
        if(!c){std::cout<<"FE_SOUND_NO_RECORD "<<record<<'\n';return;}
        const auto id=db.resolve_field(*c,0x8FCC7EF9B9208858ull),level=db.resolve_field(*c,0x875BA75341DC8391ull);
        if(!id||!id->value||!level||!level->value)throw std::runtime_error("fe record without sound id/level: "+record);
        const auto sound=id->value->as_int32();const float gain=level->value->as_float();
        if(sound<1||gain<=0.f){std::cout<<"FE_SOUND_SILENT "<<record<<'\n';return;}
        if(!fe_sound)return;
        const auto seconds=fe_sound->render(static_cast<std::uint32_t>(sound),gain*(14568.f/32767.f));
        int peak=0;for(auto s:fe_sound->pcm())peak=std::max(peak,std::abs(int(s)));
        std::cout<<"FE_SOUND "<<record<<" sk8_menu="<<sound<<" level="<<gain<<" seconds="<<seconds<<" peak="<<peak<<'\n';
        if(!fe_wav.empty()){auto file=fe_wav;file.replace_filename(fe_wav.stem().string()+"_"+record+fe_wav.extension().string());std::ofstream w(file,std::ios::binary);const auto& p=fe_sound->pcm();const std::uint32_t bytes=static_cast<std::uint32_t>(p.size()*2);
            auto u32=[&](std::uint32_t v){w.write(reinterpret_cast<const char*>(&v),4);};auto u16=[&](std::uint16_t v){w.write(reinterpret_cast<const char*>(&v),2);};
            w.write("RIFF",4);u32(36+bytes);w.write("WAVEfmt ",8);u32(16);u16(1);u16(6);u32(48000);u32(48000*12);u16(12);u16(16);w.write("data",4);u32(bytes);w.write(reinterpret_cast<const char*>(p.data()),bytes);}
        if(!mute)fe_sound->play();
    };
    auto play_fe=[&](const std::string& constant){
        if(!constant.starts_with("FE_SOUND_")){std::cout<<"FE_SOUND_IGNORED "<<constant<<'\n';return;}
        auto record=constant.substr(9);std::transform(record.begin(),record.end(),record.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
        play_record(record);
    };
    // Press-start ambience: zone 5EADF1818A721AF9 of class 656AAE7BB40F6C7F (see AmbienceBed).
    std::unique_ptr<viewer::AmbienceBed> bed;
    if(const auto* zone=db.find_collection(0x656AAE7BB40F6C7Full,0x5EADF1818A721AF9ull)){
        auto value=[&](std::uint64_t key){const auto v=db.resolve_field(*zone,key);if(!v||!v->value)throw std::runtime_error("Press-start ambience zone field missing");return v->value;};
        const auto number=value(0x4042D2F96C4E4B8Cull)->as_int32();const float volume=value(assets::attrib_hash64("volume"))->as_float();
        const float time_a=value(0x17C3EB9C543E1210ull)->as_float(),time_b=value(0x2E2ABEBF53F107ECull)->as_float();
        if(number!=23)throw std::runtime_error("Press-start ambience zone does not name bed 23");
        const auto path=fe_audio.parent_path()/"ambience"/"23_Press_start_screen.wav";
        if(std::filesystem::is_regular_file(path)){bed=std::make_unique<viewer::AmbienceBed>(path,volume,time_b,time_a);
            std::cout<<"AMBIENCE_ZONE press-start bed=23 volume="<<volume<<" fade_in="<<time_b<<" fade_out="<<time_a<<" seconds="<<bed->seconds()<<'\n';}
        else std::cout<<"AMBIENCE_UNAVAILABLE "<<path.string()<<" (tools/prepare_startup_audio.py)\n";
    }else throw std::runtime_error("Original press-start ambience zone is missing");
    if(preview.empty()){
        const auto* config=db.find_collection("fe_movie","ea_intro");
        if(!config)throw std::runtime_error("Original fe_movie/ea_intro is missing");
        auto field=[&](std::uint64_t key)->const assets::AttribValue&{const auto v=db.resolve_field(*config,key);if(!v||!v->value)throw std::runtime_error("Missing original boot movie field");return *v->value;};
        const auto name=field(0x1971fb20f9154669ull).text();const auto folder=field(0xc4b18d4b2056ccf1ull).text();const auto volume=field(0x4d518fdebf91b7feull).as_float();interrupt_ms=field(0x0ac11eda5b6e4e50ull).as_float();
        movie=std::make_unique<viewer::StartupMovie>(data/folder/(name+"_english_ntsc.vp6"),mute,volume);
        library.textures.push_back(movie->frame);
        std::cout<<"BOOT_CONFIG ea_intro="<<name<<" frames="<<movie->frame_count()<<" seconds="<<movie->duration()<<" volume="<<volume<<" audio_seconds="<<movie->audio_duration()<<" interrupt_ms="<<interrupt_ms<<'\n';
    }
    Host host;host.edge_offset=edge;host.buttons=&library.buttons;
    std::unique_ptr<assets::AptPlayer> player;
    auto screen_call=[&](std::string_view method,std::span<const assets::AptValue> args={}){const auto screen=player->variable(player->root(),"screen");if(screen.is_undefined())throw std::runtime_error("Original screen class did not construct");player->call_method(screen,method,args);player->flush_actions();};
    auto set_state=[&](int value){const std::array<assets::AptValue,1> args{assets::AptValue::of(value)};screen_call("SetState",args);std::cout<<"SCREEN SetState("<<value<<")\n";};
    auto open=[&](std::shared_ptr<assets::AptMovieContext> asset,const char* name){host.intro_complete=host.outro_complete=false;player=std::make_unique<assets::AptPlayer>(asset,&host);player->root().goto_label("intro",true);player->flush_actions();std::cout<<"BOOT_STAGE "<<name<<'\n';};
    open(context,preview.empty()?"ESRB":preview.c_str());if(!preview.empty())set_state(state);
    viewer::Win32Window window(L"Skate 3 - original boot sequence",1280,720);render::VulkanRenderer::Options options;options.validation=validation;
    render::VulkanRenderer renderer(window.native(),window.width(),window.height(),options);renderer.upload_ui_textures(library.textures);
    render::FrameParams params;params.show_collision=params.show_gizmos=params.show_map=params.show_skater=false;params.clear_colour={0,0,0};
    enum class Stage{legal,movie,press,accepted,preview};Stage stage=preview.empty()?Stage::legal:Stage::preview;
    double stage_ms=0,apt_ms=0;bool ready=false,start_down=false,admission_reported=false;
    // Backend 22 -> audio mode 10 with +1204 set: the ambience zone override fades bed 23 in.
    auto press_start=[&](){stage=Stage::press;stage_ms=apt_ms=0;ready=false;start_down=false;open(press,"press-start");
        if(bed){std::cout<<"AMBIENCE press-start bed fade-in\n";if(!mute)bed->start();}};
    // 82609238: Start plays `titlescreen_start` (no repeat); 82495D54 then clears +1204, so the
    // zone override ends and the bed fades out over the zone's fade-out time.
    auto accept=[&](){if(stage==Stage::press&&ready&&stage_ms>1500){play_record("titlescreen_start");if(bed){std::cout<<"AMBIENCE press-start bed fade-out\n";if(!mute)bed->fade_out();}
        set_state(2);stage=Stage::accepted;stage_ms=0;std::cout<<"BOOT_START_ACCEPTED original FE codes 0/44; controller/profile/storage admission remains outside this presentation viewer\n";}};
    auto advance=[&](double dt){
        stage_ms+=dt;
        if(stage==Stage::legal&&stage_ms>=4000){stage=Stage::movie;stage_ms=apt_ms=0;player.reset();movie->start();std::cout<<"BOOT_STAGE EA/Black Box\n";}
        if(stage==Stage::movie){const auto time=movie->position(stage_ms/1000.);if(movie->advance(time))renderer.update_ui_texture(movie_slot,movie->frame);if(time>=movie->duration()){movie->close();press_start();}return;}
        apt_ms+=dt;const auto step=player->milliseconds_per_frame();if(!step)throw std::runtime_error("Invalid original APT frame duration");
        while(apt_ms>=step){player->advance();apt_ms-=step;}
        // 82608FB0 also requests `titlescreen_startfx` (repeat); it has no sk8_menu/HOM/moment
        // sound, so 825DFAF0 sends nothing: logged as silent, as retail.
        if(stage==Stage::press&&host.intro_complete&&!ready){host.intro_complete=false;play_record("titlescreen_startfx");set_state(1);ready=true;std::cout<<"BOOT_PRESS_INTRO_COMPLETE\n";}
        if(stage==Stage::press&&test_start_ms>=0&&stage_ms>=test_start_ms){start_down=true;accept();test_start_ms=-1;start_down=false;}
        if(stage==Stage::accepted&&!player->root().playing()&&!admission_reported){admission_reported=true;std::cout<<"BOOT_PRESENTATION_COMPLETE; awaiting native profile/storage flow (not fabricated)\n";}
    };
    for(unsigned i=0;i<ticks;++i)advance(16);
    std::vector<render::UiVertex> vertices;std::vector<render::UiBatch> batches;auto last=std::chrono::steady_clock::now();unsigned presented=0;bool previous=false;const auto run_begin=last;
    std::cout<<"Controls: Enter / controller Start; R restarts a screen preview; Escape closes. Original APT, fonts, button art and VP6.\n";
    while(window.pump()&&!window.key_pressed(VK_ESCAPE)){
        if(window.consume_resized())renderer.resize(window.width(),window.height());
        if(window.minimized()){Sleep(16);last=std::chrono::steady_clock::now();continue;}
        XINPUT_STATE pad{};XInputGetState(0,&pad);const bool down=window.key_down(VK_RETURN)||(pad.Gamepad.wButtons&XINPUT_GAMEPAD_START)!=0;
        if(stage==Stage::press){if(down&&!previous)start_down=true;if(!down&&previous&&start_down){accept();start_down=false;}}
        else if(stage==Stage::movie&&down&&!previous&&stage_ms>=interrupt_ms){movie->close();press_start();}
        else if(stage==Stage::preview){if((down&&!previous)||window.key_pressed('2'))set_state(2);if(window.key_pressed('R')||window.key_pressed('1'))set_state(1);}
        previous=down;
        const auto now=std::chrono::steady_clock::now();const auto elapsed=std::chrono::duration<double,std::milli>(now-last).count();last=now;
        if(!freeze)advance(fixed?16.:elapsed);
        for(const auto& sound:host.sounds)play_fe(sound);host.sounds.clear();
        vertices.clear();batches.clear();
        assets::set_apt_screen(renderer.render_extent()); // widescreen: UI and the 16:9 movie keep their proportions
        if(stage==Stage::movie){
            const std::array<std::array<float,4>,6> quad{{{-1,-1,0,0},{1,-1,1,0},{1,1,1,1},{-1,-1,0,0},{1,1,1,1},{-1,1,0,1}}};
            const auto frame=render::reference_frame(renderer.render_extent());
            for(const auto& q:quad){render::UiVertex v;v.position[0]=q[0]*frame.x_scale;v.position[1]=q[1]*frame.y_scale;v.uv[0]=q[2];v.uv[1]=q[3];std::fill(std::begin(v.colour),std::end(v.colour),1.f);v.texture=movie_slot;vertices.push_back(v);}batches.push_back({0,6,false});
        }else player->render(vertices,batches);
        params.ui={vertices,batches};const bool capture=!screenshot.empty()&&presented+1==frames;render::Capture image;
        if(renderer.draw_frame(params,capture?&image:nullptr)){++presented;if(capture){render::write_png_rgba(screenshot,image.rgba,image.width,image.height);std::cout<<"SCREENSHOT "<<screenshot.string()<<" vertices="<<vertices.size()<<'\n';}}
        if((frames&&presented>=frames)||(limit_seconds>0&&std::chrono::duration<double>(now-run_begin).count()>=limit_seconds))break;
    }
    renderer.wait_idle();if(player)for(const auto& warning:player->warnings())std::cout<<"APT_WARNING "<<warning<<'\n';
    std::cout<<"SHUTDOWN clean presented="<<presented<<" validation_messages="<<renderer.validation_messages()<<'\n';return renderer.validation_messages()?5:0;
}catch(const std::exception& e){std::cerr<<"STARTUP_ERROR "<<e.what()<<'\n';return 1;}}
