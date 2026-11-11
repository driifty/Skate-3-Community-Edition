#include "../../viewer/examples/pause_menu_host.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
using namespace skate3;
void check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
int main(){try{
    auto resources=viewer::host::PauseMenuHost::load({});check(bool(resources),"Frontend unavailable");
    const auto& starter=resources->spawn_skater_model().rows;
    check(starter.size()==6,"New profile must contain player plus three native starter recipes and two headers");
    check(starter[2].name==u"Other Skaters:","Locked pros must not produce an empty Pro Skaters header");
    check(starter[3].recipe=="cuz"&&starter[4].recipe=="seb"&&starter[5].recipe=="shingo","New-profile roster does not match native unlock seeds");
    const auto gates=viewer::host::resolve_demo_asset("private/mission-data/character-unlocks.tsv");
    const auto terry=viewer::host::completion_character_unlocks(gates,{"film_indu_05"});
    check(terry==std::vector<std::string>{"terry_kennedy"},"Terry must come from his original first-completion reward");
    const auto tour=viewer::host::completion_character_unlocks(gates,{"ftl_indu_02"});
    check(std::find(tour.begin(),tour.end(),"terry_kennedy")==tour.end(),"NPC presence must not grant a character unlock");
    assets::NativeUnlockChunk saved;saved.unlock(1,assets::native_unlock_name_hash("terry_kennedy"));
    check(viewer::host::saved_character_unlocks(saved,viewer::host::resolve_demo_asset("private/menu/freeplay-roster.txt"))==terry,"Native saved category/hash admission differs from original reward admission");
    viewer::host::PauseMenuOptions earned;earned.unlocked_skater_recipes=terry;
    check(!resources->can_reuse_for(earned),"Newly earned character kept stale cached roster");
    const auto unlocked=viewer::host::PauseMenuHost::load(earned);
    check(std::any_of(unlocked->spawn_skater_model().rows.begin(),unlocked->spawn_skater_model().rows.end(),[](const auto& row){return row.recipe=="terry_kennedy";}),"Genuine completion reward missing from roster");
    auto* screen=resources->freeskate_options_screen();check(screen!=nullptr,"Original freeskate_options unavailable");
    check(resources->freeskate_options_model().traffic==1.f&&resources->freeskate_options_model().pedestrians==1.f&&resources->freeskate_options_model().ai_skaters,"Fresh population settings differ from native common backend defaults");
    resources->freeskate_options_model().traffic=0.5f;resources->freeskate_options_model().pedestrians=0.5f; // Non-default saved-profile fixture.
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
    check(assets::FreeSkateOptionsScreen::displayed_bars(screen->editing().traffic)==6,"Right did not raise traffic");
    screen->input(assets::FeInput::down);screen->input(assets::FeInput::left);
    check(assets::FreeSkateOptionsScreen::displayed_bars(screen->editing().pedestrians)==4,"Pedestrian row did not change");
    screen->input(assets::FeInput::down);screen->input(assets::FeInput::left);
    check(!screen->editing().ai_skaters,"AI skaters did not switch off");
    screen->input(assets::FeInput::left);check(screen->editing().ai_skaters,"Repeated left must toggle AI on");
    screen->input(assets::FeInput::right);check(!screen->editing().ai_skaters,"Right must toggle AI off");
    screen->input(assets::FeInput::right);check(screen->editing().ai_skaters,"Repeated right must toggle AI on");
    check(resources->freeskate_options_model().traffic==0.5f&&resources->freeskate_options_model().pedestrians==0.5f,"Edits leaked into saved settings before Back");
    screen->input(assets::FeInput::back);for(int i=0;i<60;++i)screen->update(.016);screen->open();for(int i=0;i<60;++i)screen->update(.016);
    check(resources->freeskate_options_model().selection==0,"Options entry must reset selection to Traffic");
    check(assets::FreeSkateOptionsScreen::displayed_bars(screen->editing().traffic)==6&&assets::FreeSkateOptionsScreen::displayed_bars(screen->editing().pedestrians)==4,"Options reopening must retain saved values");
    for(int i=0;i<20;++i)screen->input(assets::FeInput::left);
    check(screen->editing().traffic==0.f,"Density underflow did not snap to zero");
    for(int i=0;i<20;++i)screen->input(assets::FeInput::right);
    check(screen->editing().traffic==1.f,"Density overflow did not clamp to one");
    screen->close();for(int i=0;i<60;++i)screen->update(.016);screen->open();for(int i=0;i<60;++i)screen->update(.016);
    check(assets::FreeSkateOptionsScreen::displayed_bars(screen->editing().traffic)==6,"Non-Back screen teardown incorrectly committed edits");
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
            const auto highlighted=[&](std::u16string_view name){
                bool selected=false;
                const auto visit=[&](const auto& self,const assets::AptInstance& node)->void{
                    const auto* title_container=node.child("mTitle");
                    const auto* title=title_container?title_container->child("TEXTLABEL"):nullptr;const auto* glow=node.child("mGlow");
                    if(title&&glow&&title->text()==name&&glow->visible())selected=true;
                    node.for_each_child([&](const assets::AptInstance& c){self(self,c);});
                };visit(visit,host->spawn_skater_screen()->player()->root());return selected;
            };
            check(highlighted(u"The Legend"),"Initial player highlight missing");
            step(assets::FeInput::down);check(host->spawn_skater_model().highlight==3,"Picker highlight did not move past the header");
            check(highlighted(u"Cuz"),"Selected starter skater's original glow did not move");
            check(!highlighted(u"The Legend"),"Previous skater retained its selected glow");

            step(assets::FeInput::option); // X = Settings
        }
        check(host->in_free_skate_options(),"Settings (X) did not reach the options screen");
        step(assets::FeInput::back);
        if(host->spawn_skater_screen()){check(host->in_spawn_skater(),"Back from options did not return to the picker");step(assets::FeInput::back);}
        check(!host->in_spawn_skater()&&!host->in_free_skate_options(),"Back did not return to the crossbar");
        std::cout<<"FSO_CAREER_ROUTE ok\n";
        // The character-creator set: the viewer reopens the picker there (open_spawn_picker). TU3 B (8264DF18 key 3 -> Flow message 140
        // -> 827064D8 PopState(62)) re-enters the crossbar under it, which keeps its tab and row (OnEnter 8261ACA8), over the world the set
        // was loaded over. The set is its own scene here: B there must not reopen the crossbar over the set; the arrival back in the
        // world opens it (deck viewer --menu-open 1) on the Free Play row.
        if(host->spawn_skater_screen()){
            check(host->in_crossbar()&&host->selected_crossbar_item()=="SoloFreeskate","Crossbar lost the Free Play row");
            step(assets::FeInput::select);check(host->in_spawn_skater(),"Free Play row did not push the picker again");
            host->prepare_mode("Career"); // entering the set (main.cpp: the reused host)
            host->open_spawn_picker();for(int i=0;i<90;++i)host->update_for_test(.016);
            check(host->in_spawn_skater(),"The set did not open the picker");
            step(assets::FeInput::back);
            check(!host->in_spawn_skater()&&!host->in_crossbar()&&!host->active(),"B in the set must close the picker without opening the crossbar over the set");
            host->prepare_mode("Career"); // back in the world (main.cpp: the reused host), --menu-open 1
            host->toggle();for(int i=0;i<90;++i)host->update_for_test(.016);
            check(host->in_crossbar()&&host->active(),"Back from the set did not land on the pause menu");
            check(host->selected_crossbar_item()=="SoloFreeskate","The pause menu did not come back on the Free Play row");
            std::cout<<"FSO_SET_BACK ok\n";
        }
    }
    // Crossbar route: the SoloFreeskateOptions row of the Free Play crossbar pushes this screen.
    {
        viewer::host::PauseMenuOptions o;o.crossbar_mode="FreePlay";
        auto host=viewer::host::PauseMenuHost::load({});check(bool(host),"Free Play frontend unavailable");
        host->prepare_mode(o.crossbar_mode); // Reused movies must select the original FreePlay tables/routes.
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
            check(host->in_spawn_skater(),"Free Play row must reopen character selection");
            host->input(assets::FeInput::option);for(int i=0;i<90;++i)host->update_for_test(.016);
            check(host->in_free_skate_options(),"Picker X must open settings");
            host->input(assets::FeInput::back);for(int i=0;i<90;++i)host->update_for_test(.016);
            check(!host->in_free_skate_options(),"Back did not pop the screen");
        }
    }
    {
        viewer::host::PauseMenuOptions o;o.crossbar_mode="FreePlay";
        auto host=viewer::host::PauseMenuHost::load(o);host->toggle();
        const auto wait=[&]{for(int i=0;i<90;++i)host->update_for_test(.016);};wait();
        bool found=false;
        for(int tab=0;tab<12&&!found;++tab){
            for(int row=0;row<16&&!found;++row){
                if(host->selected_crossbar_item()=="ResumeCareer"){found=true;break;}
                host->input(assets::FeInput::down);wait();
            }
            if(!found){host->input(assets::FeInput::right);wait();}
        }
        check(found,"FreePlay has no Resume Career route");
        host->input(assets::FeInput::select);wait();
        check(host->take_resume_career_request(),"Resume Career did not publish a mode transition");
        check(!host->take_resume_career_request(),"Resume Career request was not consumed");
    }
    std::cout<<"PASS original freeskate options host\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
