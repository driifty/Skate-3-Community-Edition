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
    std::cout<<"PASS original freeskate options host\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
