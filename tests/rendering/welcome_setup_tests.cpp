// SPDX-License-Identifier: GPL-3.0-only
#include "../../viewer/examples/pause_menu_host.hpp"
#include <iostream>
#include <stdexcept>
using namespace skate3;
void check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
int main(){try{
    viewer::host::PauseMenuOptions options;options.setup_resources=true;
    auto host=viewer::host::PauseMenuHost::load(options);check(bool(host),"Original frontend missing");
    auto* screen=host->welcome_setup_screen();check(screen!=nullptr,"Original welcome movie unavailable");
    auto& model=host->welcome_setup_model();screen->open();
    for(int i=0;i<90;++i)screen->update(.016);
    check(screen->ready()&&screen->state()==0,"Fresh welcome did not reach native difficulty state0");
    check(!screen->input(assets::FeInput::back),"Welcome invented a Back transition");
    std::vector<render::UiVertex> vertices;std::vector<render::UiBatch> batches;screen->render(vertices,batches);
    check(!vertices.empty(),"Original welcome produced no geometry");
    screen->input(assets::FeInput::down);screen->input(assets::FeInput::up);screen->input(assets::FeInput::select);
    std::cout<<"SELECTED difficulty="<<model.difficulty<<" state="<<screen->state()<<" keys="<<screen->key_up<<","<<screen->key_down<<"\n";
    check(model.difficulty==1&&screen->state()==1,"Authored selected row did not commit difficulty then low camera");
    screen->input(assets::FeInput::left);check(screen->state()==2,"Native camera14 input did not toggle high");
    screen->input(assets::FeInput::right);check(screen->state()==1,"Native camera15 input did not toggle low");
    screen->input(assets::FeInput::right);screen->input(assets::FeInput::select);
    check(model.camera_height==1&&screen->state()==3&&!model.welcome_complete,"Camera confirmation skipped native completion wait");
    screen->preview_released(1);check(!model.welcome_complete,"Only one released preview incorrectly completed welcome");
    screen->preview_released(1);check(!model.welcome_complete,"Duplicate release incorrectly completed welcome");
    screen->preview_released(0);check(model.welcome_complete,"Both released previews did not complete welcome");
    screen->open();check(screen->state()==10,"Original completed-welcome new-team state is not10");
    for(const auto& s:screen->missing())std::cout<<"SETUP_MISSING "<<s<<'\n';
    for(const auto& s:screen->player()->warnings())std::cout<<"SETUP_WARNING "<<s<<'\n';
    check(screen->player()->warnings().empty(),"Original welcome has script execution warnings");
    check(screen->missing().empty(),"Welcome contains unhandled native callbacks");
    std::cout<<"PASS original welcome difficulty/camera/backend boundary\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
