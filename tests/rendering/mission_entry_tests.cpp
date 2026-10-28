#include "../../viewer/examples/pause_menu_host.hpp"
#include <iostream>
#include "skate3/assets/apt_script.hpp"
#include <stdexcept>
using namespace skate3;
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(){try{
    viewer::host::PauseMenuOptions options;options.mission_entries=true;auto resources=viewer::host::PauseMenuHost::load(options);check(bool(resources),"Original frontend resources missing");
    auto* screen=resources->mission_entry_screen();check(screen!=nullptr,"entry screen unavailable");auto& model=resources->mission_entry_model();model.title="Mission Entry Test";model.description="A description long enough to wrap across multiple lines in the original text field so its following objective section must move down correctly.";model.objectives={"First objective test","Second objective test"};model.can_accept=true;
    const auto tick=[&]{for(int i=0;i<90;++i)screen->update(1./60.);};
    const auto contains=[&](std::u16string_view wanted){for(const auto& text:screen->visible_texts())if(text.find(wanted)!=std::u16string::npos)return true;return false;};
    model.view=assets::MissionEntryModel::View::nearby;tick();check(contains(u"Mission Entry Test"),"Nearby HUD title missing");
    model.view=assets::MissionEntryModel::View::confirmation;tick();check(contains(u"Mission Entry Test"),"Poster title missing");check(contains(u"First objective test")&&contains(u"Second objective test"),"Original poster objective list not populated");check(!contains(u"Reward:"),"Unavailable reward label leaked into runtime");check(!contains(u"1234"),"Authored sample reward leaked into runtime");
    auto* poster=screen->poster_player();auto* description=poster->root().find("mContent.mChallengeInfo.mDescription");auto* objectives=poster->root().find("mContent.mChallengeInfo.mObjectives");
    check(description&&objectives,"Original layout clips missing");auto* text=description->child("labelText");
    check(text&&text->text_lines().size()>1&&text->text_max_scroll()>1,"Wrapped text reports only one line");
    check(objectives->y()>=description->y()+text->text_height(),"Objectives overlap the wrapped description");
    std::vector<render::UiVertex> vertices;std::vector<render::UiBatch> batches;screen->render(vertices,batches);check(vertices.size()>100&&!batches.empty(),"Original poster geometry empty");
    model.view=assets::MissionEntryModel::View::nearby;tick();check(contains(u"Mission Entry Test"),"Decline did not return to signup prompt");
    model.view=assets::MissionEntryModel::View::confirmation;tick();check(contains(u"Second objective test"),"Reopening poster lost data");
    model.view=assets::MissionEntryModel::View::hidden;tick();vertices.clear();batches.clear();screen->render(vertices,batches);check(vertices.empty(),"Accepted poster did not finish its authored outro");
    auto& map_model=resources->mission_map_model();assets::ChallengeMapModel::Item row;row.text=u"First map mission";row.mission_id="first";row.description=u"Map description test";row.objectives={u"Map objective test"};map_model.items.push_back(row);
    row.text=u"Second map mission";row.mission_id="second";row.description=u"Second map description";map_model.items.push_back(row);map_model.super_categories={u"ID_CHALLENGE_MAP_ACTIVE_CHALLENGES"};
    map_model.super_categories.push_back(u"ID_MAP_OWN_THE_SPOT");map_model.listings.resize(2);map_model.listings[0].items=map_model.items;
    auto spot=row;spot.text=u"Spot test";spot.mission_id="spot";map_model.listings[1].items={spot};
    auto* map=resources->mission_map_screen();check(map!=nullptr,"Original map screen missing");map->open();
    std::vector<render::UiVertex> entry_vertices;std::vector<render::UiBatch> entry_batches;
    map->render(entry_vertices,entry_batches);check(entry_vertices.empty(),"Authored sample map frame visible before provider initialization");
    const auto map_tick=[&]{for(int i=0;i<90;++i)map->update(1./60.);};map_tick();check(map->ready(),"Map intro incomplete");
    map->input(assets::FeInput::down);map_tick();
    check(map_model.selected==1,"Map highlight did not select next mission");
    map->input(assets::FeInput::select);map_tick();check(map->showing_details(),"Map mission details did not open");
    auto* map_info=map->player()->root().find("mcChallengeInfo");check(map_info&&map_info->visible(),"Map details clip hidden");
    auto* map_desc=map_info->find("mDescription.labelText");check(map_desc&&map_desc->text()==u"Second map description","Map details use stale/wrong mission text");
    check(map_info->find("mObjectives.mOwnedObjectives.mObjective0.labelText")->text()==u"Map objective test","Map original objective rows unbound");
    map->input(assets::FeInput::back);map_tick();check(!map->showing_details()&&map_model.teleport_request.empty(),"Back did not return to mission listing");
    map->input(assets::FeInput::select);map_tick();map->input(assets::FeInput::select);check(map_model.teleport_request=="second","Teleport did not request selected mission");
    map_model.teleport_request.clear();map->input(assets::FeInput::back);map_tick();
    map->input(assets::FeInput::tab_next);map_tick();check(map_model.super_category==1&&map_model.items.size()==1&&map_model.items[0].mission_id=="spot","Spot tab did not filter listings");
    map->input(assets::FeInput::select);map_tick();map->input(assets::FeInput::select);check(map_model.teleport_request=="spot","Spot travel uses wrong mission ID");
    map->input(assets::FeInput::tab_previous);map_tick();check(map_model.super_category==0&&map_model.selected==1,"Returning tab lost mission selection");
    for(const auto& warning:screen->warnings())std::cout<<"ENTRY_UI "<<warning<<'\n';
    std::cout<<"PASS: original signup text layout; map listing/navigation/details/objectives/back/teleport; signup decline/reopen/outro\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
