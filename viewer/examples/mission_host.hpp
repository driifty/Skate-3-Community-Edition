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
namespace skate3::viewer::host {
class MissionHost {
    missions::Catalog catalog_;
    missions::EntryController entries_;
    const missions::Mission* initial_{};
    std::unique_ptr<missions::ObjectiveRuntime> runtime_;
    std::uint64_t last_tick_=std::numeric_limits<std::uint64_t>::max();
    std::vector<missions::PredicateResult> results_;
    std::string error_,last_log_;
    WORD previous_buttons_{};
public:
    MissionHost(const std::filesystem::path& bundle,std::string_view id):catalog_(missions::Catalog::read(bundle)),entries_(catalog_){
        initial_=catalog_.find(id);
        if(id.empty())for(const auto& m:catalog_.missions)if(m.start&&!m.owned_objectives.empty()){initial_=&m;break;}
        if(!initial_)throw std::runtime_error("Mission not in bundle district: "+std::string(id));
        std::cout<<"MISSION_ENTRY district="<<catalog_.district<<" initial="<<initial_->id<<"; original signup HUD/poster; native progression admission and mission completion pending\n";
    }
    const missions::Mission& definition()const{return runtime_?runtime_->mission():entries_.selected()?*entries_.selected():*initial_;}
    void populate_map(assets::ChallengeMapModel& model)const{
        const auto text=[](const std::string& value){
            const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0);
            std::wstring out(static_cast<std::size_t>(n),L'\0');
            if(n)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),out.data(),n);
            return std::u16string(out.begin(),out.end());
        };
        model.items.clear();model.super_categories={u"ID_CHALLENGE_MAP_ACTIVE_CHALLENGES",u"ID_MAP_OWN_THE_SPOT"};model.listings.resize(2);model.super_category=0;
        for(auto& listing:model.listings){listing.items.clear();listing.selected=0;}
        for(const auto& m:catalog_.missions){
            if(!m.start||m.owned_objectives.empty()||m.title.empty()||m.family=="own_the_spots_battles")continue;
            assets::ChallengeMapModel::Item row;row.mission_id=m.id;row.text=text(m.title);row.description=text(m.description);row.helper=text(m.description);
            for(auto index:m.owned_objectives)if(index<m.objectives.size())row.objectives.push_back(text(m.objectives[index].label_hint));
            const std::size_t tab=m.family=="own_the_spots"?1:0;auto& listing=model.listings[tab];
            if(&m==initial_){model.super_category=static_cast<int>(tab);listing.selected=static_cast<int>(listing.items.size());}
            listing.items.push_back(std::move(row));
        }
        const auto& listing=model.listings[static_cast<std::size_t>(model.super_category)];model.items=listing.items;model.selected=listing.selected;
    }
    missions::Point teleport_to(std::string_view id){
        const auto* m=catalog_.find(id);if(!m||!m->start||m->owned_objectives.empty())throw std::runtime_error("Invalid map mission entry");
        runtime_.reset();entries_.leave();initial_=m;reset();const auto& s=*m->start;
        std::cout<<"MISSION_MAP teleport "<<m->id<<" (HOST locator reset; native travel pending)\n";return {s[12],s[13],s[14]};
    }
    bool modal()const{return entries_.state()==missions::EntryController::State::confirmation;}
    void reset(){if(runtime_)runtime_->reset();results_.clear();error_.clear();last_tick_=std::numeric_limits<std::uint64_t>::max();}
    bool input(WORD buttons,bool key_up,bool key_accept,bool key_decline,bool paused,std::string_view scripted={}){
        const auto pressed=[&](WORD bit){return (buttons&bit)&&!(previous_buttons_&bit);};
        const bool open=key_up||pressed(XINPUT_GAMEPAD_DPAD_UP)||scripted=="up";
        const bool accept=key_accept||pressed(XINPUT_GAMEPAD_A)||scripted=="accept";
        const bool decline=key_decline||pressed(XINPUT_GAMEPAD_B)||scripted=="decline";
        previous_buttons_=buttons;if(paused)return false;
        if(modal()){
            if(decline){std::cout<<"MISSION_ENTRY decline "<<definition().id<<'\n';entries_.decline();}
            else if(accept){runtime_=std::make_unique<missions::ObjectiveRuntime>(*entries_.selected());entries_.accept();results_.clear();last_tick_=std::numeric_limits<std::uint64_t>::max();std::cout<<"MISSION_ENTRY accept "<<definition().id<<" (objective probe; native mission admission pending)\n";}
            return true;
        }
        if(open&&entries_.open()){std::cout<<"MISSION_ENTRY confirmation "<<definition().id<<'\n';return true;}
        return false;
    }
    void fill(assets::MissionEntryModel& model)const{
        model={};if(runtime_)return;
        const auto* selected=entries_.selected();if(!selected)return;
        model.view=modal()?assets::MissionEntryModel::View::confirmation:assets::MissionEntryModel::View::nearby;
        model.title=selected->title;model.description=selected->description;model.family=selected->family;model.can_accept=!selected->owned_objectives.empty();
        for(auto index:selected->owned_objectives)if(index<selected->objectives.size())model.objectives.push_back(selected->objectives[index].label_hint);
    }
    void step(missions::Point point,std::uint64_t tick){
        if(tick==last_tick_)return;last_tick_=tick;entries_.update(point);
        if(runtime_){missions::Frame frame;frame.position=point;try{results_=runtime_->update(frame);error_.clear();}catch(const std::exception& e){error_=e.what();}}
        const auto next=status();if(next!=last_log_){std::cout<<next<<'\n';last_log_=next;}
    }
    std::string status()const{
        if(modal())return definition().title+" | A accept | B decline";
        if(!runtime_)return entries_.selected()?definition().title+" | D-pad Up / F3 sign up":"University mission entries | skate to a start location";
        if(definition().family=="own_the_spots")return "OWN THE SPOT: "+definition().title+" | own "+std::to_string(definition().spot?int(definition().spot->own):0)+" / kill "+std::to_string(definition().spot?int(definition().spot->kill):0)+" | live scoring/admission pending";
        std::size_t blocked=0;for(const auto& r:results_)blocked+=!r.error.empty();
        return "MISSION: "+definition().title+" | awaiting gameplay APIs "+std::to_string(blocked)+(error_.empty()?"":" | "+error_);
    }
    void draw(render::DebugDraw&)const{} // Original world-ribbon renderer not ported; no substitute marker art.
};
}
