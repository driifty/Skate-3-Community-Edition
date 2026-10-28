// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/missions/entry.hpp"
#include <iostream>
#include <stdexcept>
using namespace skate3::missions;
void check(bool result,const char* message){if(!result)throw std::runtime_error(message);}
int main(){try{
    Catalog catalog;catalog.district="test";Mission a;a.id="a";a.district="test";a.signup_half_extent=3;a.start=std::array<float,16>{};a.start->at(12)=10;a.owned_objectives={0};a.objectives.push_back({"a","a","","return false",""});
    Mission b=a;b.id="b";b.start->at(12)=12;Mission missing=a;missing.id="unsupported";missing.owned_objectives.clear();
    catalog.missions={a,b,missing};EntryController entries(catalog);
    entries.update({0,0,0});check(!entries.open(),"signup outside entry box");
    entries.update({8,0,0});check(entries.selected()->id=="a","wrong nearest entry");check(entries.nearby().size()==1,"unsupported/outside entry listed");
    check(entries.open(),"failed to open confirmation");entries.update({100,0,0});check(entries.selected()->id=="a","confirmation selection changed underneath player");
    entries.decline();entries.update({11.5f,0,0});check(entries.selected()->id=="b","nearby entry selection did not refresh");check(!entries.accept(),"accept without confirmation");
    check(entries.open()&&entries.accept(),"accept flow failed");entries.update({0,0,0});check(entries.state()==EntryController::State::active&&entries.selected()->id=="b","active entry lost on movement");
    entries.leave();entries.update({10,3.01f,0});check(!entries.selected(),"entry ignores vertical extent");entries.update({10,3,0});check(entries.selected()&&entries.open(),"authored boundary excluded");
    entries.decline();entries.update({100,0,0});check(!entries.selected(),"stale entry after leave");
    std::cout<<"PASS: authored entry bounds, nearest selection, unsupported entries, confirmation lock, accept/decline/re-entry and vertical limits\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
