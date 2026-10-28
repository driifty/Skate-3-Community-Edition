#include "../../viewer/examples/pause_menu_host.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
using namespace skate3;
void check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
int main(){try{
    auto resources=viewer::host::PauseMenuHost::load({});check(bool(resources),"Frontend unavailable");
    auto* screen=resources->freeskate_options_screen();check(screen!=nullptr,"Original freeskate_options unavailable");
    screen->open();for(int i=0;i<60;++i)screen->update(.016);
    check(screen->ready(),"Intro never completed");
    std::vector<std::u16string> text;
    const auto collect=[&](const auto& self,const assets::AptInstance& node)->void{if(!node.visible()||node.alpha()<=0)return;if(node.is_text())text.push_back(node.text());node.for_each_child([&](const assets::AptInstance& c){self(self,c);});};
    const auto dump=[&]{text.clear();collect(collect,screen->player()->root());for(const auto& t:text){std::string a;for(char16_t c:t)a.push_back(c<128?static_cast<char>(c):'?');std::cout<<"FSO_TEXT "<<a<<'\n';}};
    dump();
    for(const auto& w:screen->missing())std::cout<<"FSO_MISSING "<<w<<'\n';
    for(const auto& w:screen->player()->warnings())std::cout<<"FSO_WARNING "<<w<<'\n';
    check(!text.empty(),"Original movie drew no text");
    std::vector<render::UiVertex> v;std::vector<render::UiBatch> b;screen->render(v,b);check(!v.empty(),"No geometry");
    screen->input(assets::FeInput::right);for(int i=0;i<10;++i)screen->update(.016);
    check(resources->freeskate_options_model().traffic==6,"Right did not raise traffic");
    screen->input(assets::FeInput::down);screen->input(assets::FeInput::left);
    check(resources->freeskate_options_model().pedestrians==4,"Pedestrian row did not change");
    screen->input(assets::FeInput::down);screen->input(assets::FeInput::left);
    check(!resources->freeskate_options_model().ai_skaters,"AI skaters did not switch off");
    for(int i=0;i<10;++i)screen->update(.016);dump();
    { // Career pause menu: Free Play row -> skater picker (spawnskater) -> options -> back -> back
        auto host=viewer::host::PauseMenuHost::load({});host->toggle();for(int i=0;i<90;++i)host->update_for_test(.016);
        for(int row=0;row<8&&host->selected_crossbar_item()!="SoloFreeskate";++row){host->input(assets::FeInput::down);for(int i=0;i<20;++i)host->update_for_test(.016);}
        check(host->selected_crossbar_item()=="SoloFreeskate","Career crossbar has no SoloFreeskate row");
        const auto step=[&](assets::FeInput k){host->input(k);for(int i=0;i<90;++i)host->update_for_test(.016);};
        step(assets::FeInput::select);
        if(host->spawn_skater_screen()){
            check(host->in_spawn_skater(),"Career Free Play row did not push the skater picker");
            std::vector<std::u16string> picker_text;
            const auto collect_picker=[&](const auto& self,const assets::AptInstance& node)->void{if(!node.visible()||node.alpha()<=0)return;if(node.is_text())picker_text.push_back(node.text());node.for_each_child([&](const assets::AptInstance& c){self(self,c);});};
            collect_picker(collect_picker,host->spawn_skater_screen()->player()->root());
            for(const auto& t:picker_text){std::string a;for(char16_t c:t)a.push_back(c<128?static_cast<char>(c):'?');std::cout<<"SPAWN_TEXT "<<a<<'\n';}
            for(const auto& w:host->spawn_skater_screen()->missing())std::cout<<"SPAWN_MISSING "<<w<<'\n';
            std::cout<<"SPAWN_KEYS "<<host->spawn_skater_screen()->key_up<<" "<<host->spawn_skater_screen()->key_down<<'\n';
            step(assets::FeInput::down);check(host->spawn_skater_model().highlight==3,"Picker highlight did not move past the header");
            step(assets::FeInput::option); // X = Settings
        }
        check(host->in_free_skate_options(),"Settings (X) did not reach the options screen");
        step(assets::FeInput::back);
        if(host->spawn_skater_screen()){check(host->in_spawn_skater(),"Back from options did not return to the picker");step(assets::FeInput::back);}
        check(!host->in_spawn_skater()&&!host->in_free_skate_options(),"Back did not return to the crossbar");
        std::cout<<"FSO_CAREER_ROUTE ok\n";
    }
    // Crossbar route: the SoloFreeskateOptions row of the Free Play crossbar pushes this screen.
    {
        viewer::host::PauseMenuOptions o;o.crossbar_mode="FreePlay";
        auto host=viewer::host::PauseMenuHost::load(o);check(bool(host),"Free Play frontend unavailable");
        host->toggle();for(int i=0;i<90;++i)host->update_for_test(.016);
        bool found=false;
        for(int tab=0;tab<12&&!found;++tab){
            for(int row=0;row<16&&!found;++row){
                std::cout<<"FSO_ROW "<<host->selected_crossbar_item()<<'\n';
                if(host->selected_crossbar_item()=="SoloFreeskateOptions"){found=true;break;}
                host->input(assets::FeInput::down);for(int i=0;i<30;++i)host->update_for_test(.016);
            }
            if(!found){host->input(assets::FeInput::right);for(int i=0;i<30;++i)host->update_for_test(.016);}
        }
        std::cout<<(found?"FSO_ROUTE row found\n":"FSO_ROUTE row NOT reachable in FreePlay mode\n");
        if(found){
            host->input(assets::FeInput::select);for(int i=0;i<90;++i)host->update_for_test(.016);
            check(host->in_free_skate_options(),"Selecting the row did not push the screen");
            host->input(assets::FeInput::back);for(int i=0;i<90;++i)host->update_for_test(.016);
            check(!host->in_free_skate_options(),"Back did not pop the screen");
        }
    }
    std::cout<<"PASS original freeskate options host\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
