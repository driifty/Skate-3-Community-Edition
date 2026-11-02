#pragma once
#include "skate3/missions/entry.hpp"
#include "skate3/assets/mission_entry.hpp"
#include "skate3/assets/challenge_map.hpp"
#include "skate3/viewer/debug_viewer.hpp"
#include <windows.h>
#include <Xinput.h>
#include <iostream>
#include <limits>
#include <memory>
#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <map>
#include <optional>
namespace skate3::viewer::host {
class MissionHost {
    missions::Catalog catalog_;
    missions::CareerProgression career_;
    bool content_browser_{};
    std::string active_district_;
    missions::EntryController entries_;
    const missions::Mission* initial_{};
    std::unique_ptr<missions::ObjectiveRuntime> runtime_;
    std::uint64_t last_tick_=(std::numeric_limits<std::uint64_t>::max)();
    std::vector<missions::PredicateResult> results_;
    std::string error_,last_log_;
    WORD previous_buttons_{};
    bool freeplay_{};
    // The challenge map's world -> map transform (sub_8268DB68): world tMapInfo {A, B, C, D, E, F} (field 20BBC594CD2FAEF8)
    // and Vector2 (B88A4034D63E905E), keyed by lower-case world name. private/mission-data/world-mapinfo.tsv, read from
    // the attrib world collections (inherited fields resolved).
    std::map<std::string,std::array<float,8>> map_info_;
    void read_map_info(const std::filesystem::path& file){
        std::ifstream in(file);std::string line;
        while(std::getline(in,line)){
            std::vector<std::string> f;std::size_t at=0;
            for(std::size_t tab;(tab=line.find('\t',at))!=std::string::npos;at=tab+1)f.push_back(line.substr(at,tab-at));
            f.push_back(line.substr(at));
            if(f.size()<11||f[0]=="world")continue;
            std::array<float,8> v{};
            try{for(std::size_t k=0;k<8;++k)v[k]=std::stof(f[3+k]);}catch(const std::exception&){continue;}
            map_info_[lower_ascii(f[0])]=v;
        }
    }
    static std::string lower_ascii(std::string v){for(auto& c:v)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return v;}
    // pos = (x, z) + Vector2; out = (E / (A - B) * (pos.x - centre.x) * 0.99, F / (C - D) * (pos.y - centre.y) * 0.95)
    // (0.99 @820ED5E8, 0.95 @82072818), no clamp; added to the map component clip's stage origin.
    std::optional<std::array<float,2>> map_offset(const std::string& world,float x,float z)const{
        const auto it=map_info_.find(lower_ascii(world));
        if(it==map_info_.end())return std::nullopt;
        const auto& [a,b,c,d,e,f,ox,oy]=it->second;
        const float w=a-b,h=c-d;
        if(w==0.f||h==0.f)return std::nullopt;
        return std::array<float,2>{e/w*(x+ox-(b+w*.5f))*.99f,f/h*(z+oy-(d+h*.5f))*.95f};
    }
public:
    MissionHost(const std::filesystem::path& bundle,std::string_view id,std::string district="DIST_University",bool content_browser=false,bool freeplay=false):catalog_(missions::Catalog::read(bundle)),career_(catalog_),content_browser_(content_browser),active_district_(std::move(district)),entries_(catalog_,active_district_),freeplay_(freeplay){
        if(!content_browser_&&catalog_.career_start.empty())throw std::runtime_error("Career startup data missing; regenerate the mission bundle");
        read_map_info(bundle.parent_path().parent_path()/"mission-data"/"world-mapinfo.tsv");
        entries_.set_admission([this](std::string_view mission){return content_browser_||career_.available(mission);});
        initial_=catalog_.find(id);
        if(id.empty()||id.starts_with("fe:")||(!content_browser_&&!career_.available(id)))for(const auto& m:catalog_.missions)if((content_browser_||career_.available(m.id))&&m.district==active_district_&&m.start&&!m.owned_objectives.empty()){initial_=&m;break;}
        // A map location (fe:) opens its district even when no mission there is unlocked yet: any mission of the district only serves as the placeholder definition.
        if(!initial_&&(id.empty()||id.starts_with("fe:")))for(const auto& m:catalog_.missions)if(m.district==active_district_&&m.start){initial_=&m;break;}
        if(!initial_&&(id.empty()||id.starts_with("fe:"))&&!catalog_.missions.empty())initial_=&catalog_.missions.front();
        if(!initial_)throw std::runtime_error("Mission not in bundle district: "+std::string(id));
        std::cout<<"MISSION_ENTRY district="<<active_district_<<" initial="<<initial_->id<<"; original signup HUD/poster; native progression admission and mission completion pending\n";
    }
    missions::CareerProgression::Snapshot career_snapshot() const { return career_.snapshot(); }
    void restore_career(const missions::CareerProgression::Snapshot& state) { career_.restore(state); }
    const std::string& active_district()const{return active_district_;}
    std::string destination_district(std::string_view id)const{
        for(const auto& location:catalog_.locations)if(location.id==id)return catalog_.district;
        for(const auto& d:catalog_.map_districts)for(const auto& location:d.locations)if(location.id==id)return d.world;
        if(const auto* m=catalog_.find(id))return m->district;
        throw std::runtime_error("Unknown map destination");
    }
    static bool iequals(std::string_view a,std::string_view b){return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),[](char x,char y){return std::tolower(static_cast<unsigned char>(x))==std::tolower(static_cast<unsigned char>(y));});}
    static std::filesystem::path district_map(std::string_view district){
        if(district=="DIST_University")return "private/University.skate";
        const auto name=std::string(district.starts_with("DIST_")?district.substr(5):district);
        const auto root=std::filesystem::path("private/missions/city-maps");
        if(!std::filesystem::exists(root/(name+".json")))return {};
        return root/"maps"/(name+".skate");
    }
    const missions::Mission& definition()const{return runtime_?runtime_->mission():entries_.selected()?*entries_.selected():*initial_;}
    void populate_map(assets::ChallengeMapModel& model)const{
        const auto text=[](const std::string& value){
            const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0);
            std::wstring out(static_cast<std::size_t>(n),L'\0');
            if(n)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),out.data(),n);
            return std::u16string(out.begin(),out.end());
        };
        model.items.clear();model.super_categories={u"ID_MAP_FILTER_CHALLENGE_ACTIVE",u"ID_MAP_FILTER_CHALLENGE_COMPLETED",u"ID_MAP_FILTER_LOCATION"};model.listings.assign(3,{});model.super_category=0;
        for(const auto& filter:catalog_.map_filters){
            assets::ChallengeMapModel::Item category;category.text=text(filter.label);category.helper=text(filter.helper);
            for(const auto& m:catalog_.missions){
                if(!content_browser_&&!career_.available(m.id))continue;
                if(!m.start||m.title.empty()||m.id=="ots_ind_01")continue;
                const auto match=missions::evaluate_map_filter(m,filter);
                if(!match.error.empty())throw std::runtime_error("Original map filter "+filter.id+" failed: "+match.error);
                if(!match.value.value_or(false))continue;
                assets::ChallengeMapModel::Item row;row.mission_id=m.id;row.text=text(m.title);row.description=text(m.description);row.helper=category.helper;
                row.can_travel=m.district==active_district_||!district_map(m.district).empty();row.can_sign_up=row.can_travel&&(!m.owned_objectives.empty()||(m.family=="tutorial"&&!m.objectives.empty()));
                for(auto index:m.owned_objectives)if(index<m.objectives.size()&&!m.objectives[index].label_hint.empty())row.objectives.push_back(text(m.objectives[index].label_hint));
                if(m.start)row.map_offset=map_offset(m.district,(*m.start)[12],(*m.start)[14]); // the cursor; its ChallengeIcon is not ported
                category.children.push_back(std::move(row));
            }
            if(!category.children.empty())model.listings[0].items.push_back(std::move(category));
        }
        const auto lower=[](std::string v){for(auto& c:v)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return v;};
        for(const auto& d:catalog_.map_districts){ // retail listing order; destinations in another district need cross-district travel (not wired for locations yet)
            assets::ChallengeMapModel::Item district;district.text=text(d.title);district.helper=text(d.helper);
            for(const auto& location:d.locations){assets::ChallengeMapModel::Item row;row.mission_id=location.id;row.text=text(location.title);row.description=text(location.description);row.helper=row.description;row.can_travel=iequals(d.world,active_district_)||!district_map(d.world).empty();
                row.map_offset=map_offset(d.world,location.transform[12],location.transform[14]);row.map_icon="teleport"; // fe_locations.Icon default
                district.children.push_back(std::move(row));}
            std::stable_sort(district.children.begin(),district.children.end(),[](const auto& a,const auto& b){return a.text<b.text;});
            if(!district.children.empty())model.listings[2].items.push_back(std::move(district));
        }
        // Original map_listing progression_active/completed predicates reject
        // NoProfileFreeSkate and ProfileFreeSkate. Completed also needs genuine
        // completed challenges. Content inspection deliberately shows all data.
        if(!content_browser_){
            if(freeplay_){model.super_categories.erase(model.super_categories.begin(),model.super_categories.begin()+2);model.listings.erase(model.listings.begin(),model.listings.begin()+2);}
            else if(std::none_of(catalog_.missions.begin(),catalog_.missions.end(),[&](const auto& m){return career_.completed(m.id);})){model.super_categories.erase(model.super_categories.begin()+1);model.listings.erase(model.listings.begin()+1);}
        }
        model.items=model.listings[0].items;model.selected=0;model.sub_listing=false;model.teleport_request.clear();model.signup_request=false;model.stuff_title.clear();
    }

    missions::Point teleport_to(std::string_view id){
        for(const auto& location:catalog_.locations)if(location.id==id){runtime_.reset();entries_.leave();reset();const auto& s=location.transform;std::cout<<"MISSION_MAP location "<<location.id<<" locator="<<location.locator<<'\n';return {s[12],s[13],s[14]};}
        for(const auto& d:catalog_.map_districts)if(iequals(d.world,active_district_))for(const auto& location:d.locations)if(location.id==id){runtime_.reset();entries_.leave();reset();const auto& s=location.transform;std::cout<<"MISSION_MAP location "<<location.id<<" locator="<<location.locator<<" district="<<d.world<<'\n';return {s[12],s[13],s[14]};}
        const auto* m=catalog_.find(id);if(freeplay_||!m||!m->start||m->district!=active_district_||(!content_browser_&&!career_.available(id)))throw std::runtime_error("Invalid or locked map mission entry");
        runtime_.reset();entries_.leave();initial_=m;reset();const auto& s=*m->start;
        std::cout<<"MISSION_MAP teleport "<<m->id<<" (HOST locator reset; native travel pending)\n";return {s[12],s[13],s[14]};
    }
    void map_signup(std::string_view id){if(freeplay_||!entries_.open(id))throw std::runtime_error("Map challenge has no source-backed signup in this mode");std::cout<<"MISSION_ENTRY map confirmation "<<id<<'\n';}
    bool modal()const{return entries_.state()==missions::EntryController::State::confirmation;}
    void reset(){if(runtime_)runtime_->reset();results_.clear();error_.clear();last_tick_=(std::numeric_limits<std::uint64_t>::max)();}
    bool input(WORD buttons,bool key_up,bool key_accept,bool key_decline,bool paused,std::string_view scripted={}){
        if(freeplay_)return false;
        const auto pressed=[&](WORD bit){return (buttons&bit)&&!(previous_buttons_&bit);};
        const bool open=key_up||pressed(XINPUT_GAMEPAD_DPAD_UP)||scripted=="up";
        const bool accept=key_accept||pressed(XINPUT_GAMEPAD_A)||scripted=="accept";
        const bool decline=key_decline||pressed(XINPUT_GAMEPAD_B)||scripted=="decline";
        previous_buttons_=buttons;if(paused)return false;
        if(modal()){
            if(decline){std::cout<<"MISSION_ENTRY decline "<<definition().id<<'\n';entries_.decline();}
            else if(accept){runtime_=std::make_unique<missions::ObjectiveRuntime>(*entries_.selected());entries_.accept();results_.clear();last_tick_=(std::numeric_limits<std::uint64_t>::max)();std::cout<<"MISSION_ENTRY accept "<<definition().id<<" (objective probe; native mission admission pending)\n";}
            return true;
        }
        if(open&&entries_.open()){std::cout<<"MISSION_ENTRY confirmation "<<definition().id<<'\n';return true;}
        return false;
    }
    void fill(assets::MissionEntryModel& model)const{
        model={};if(freeplay_||runtime_)return;
        const auto* selected=entries_.selected();if(!selected)return;
        model.view=modal()?assets::MissionEntryModel::View::confirmation:assets::MissionEntryModel::View::nearby;
        model.title=selected->title;model.description=selected->description;model.family=selected->family;model.can_accept=!selected->objectives.empty();
        for(auto index:selected->owned_objectives)if(index<selected->objectives.size()&&!selected->objectives[index].label_hint.empty())model.objectives.push_back(selected->objectives[index].label_hint);
    }
    void step(missions::Point point,std::uint64_t tick){
        if(freeplay_)return;
        if(tick==last_tick_)return;last_tick_=tick;entries_.update(point);
        if(runtime_){missions::Frame frame;frame.position=point;try{results_=runtime_->update(frame);error_.clear();}catch(const std::exception& e){error_=e.what();}}
        const auto next=status();if(next!=last_log_){std::cout<<next<<'\n';last_log_=next;}
    }
    std::string status()const{
        if(freeplay_)return "Free Play";
        if(modal())return definition().title+" | A accept | B decline";
        if(!runtime_)return entries_.selected()?definition().title+" | D-pad Up / F3 sign up":"University mission entries | skate to a start location";
        if(definition().family=="own_the_spots")return "OWN THE SPOT: "+definition().title+" | own "+std::to_string(definition().spot?int(definition().spot->own):0)+" / kill "+std::to_string(definition().spot?int(definition().spot->kill):0)+" | live scoring/admission pending";
        std::size_t blocked=0;for(const auto& r:results_)blocked+=!r.error.empty();
        return "MISSION: "+definition().title+" | awaiting gameplay APIs "+std::to_string(blocked)+(error_.empty()?"":" | "+error_);
    }
    void draw(render::DebugDraw&)const{} // Original world-ribbon renderer not ported; no substitute marker art.
};
}
