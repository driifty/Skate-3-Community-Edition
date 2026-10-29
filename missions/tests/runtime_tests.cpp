// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/missions/runtime.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace skate3::missions;
namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
Mission synthetic(std::string source){Mission m;m.id="synthetic";m.district="DIST_Test";m.objectives.push_back({"objective","objective","",std::move(source),"synthetic"});return m;}
Frame known(){Frame f;f.in_sequence=f.sequence_completed=f.went_off_board=f.wiping_out=f.used_session_marker=false;f.trick_groups=f.trick_groups_this_frame=std::set<std::string>{};return f;}
}
int main(){try{
    {
        auto m=synthetic("InitVars(vars,'seen',false); if ObjectiveLocomotion.IsInSequence() then vars.seen=true end; return vars.seen and ObjectiveLocomotion.SequenceCompleted()");ObjectiveRuntime r(m);auto f=known();
        require(r.update(f)[0].value==false,"unexpected initial completion");f.in_sequence=true;require(r.update(f)[0].value==false,"sequence start completed");f.in_sequence=false;f.sequence_completed=true;require(r.update(f)[0].value==true,"persistent vars lost");r.reset();require(r.update(f)[0].value==false,"reset retained vars");
    }
    {
        auto m=synthetic("InitVars(vars,'seen',false); if ObjectiveLocomotion.IsInSequence() then vars.seen=true end; local done=ObjectiveLocomotion.SequenceCompleted(); return vars.seen and done");ObjectiveRuntime r(m);auto f=known();f.in_sequence=true;f.sequence_completed.reset();auto result=r.update(f)[0];require(!result.value&&!result.error.empty(),"missing telemetry guessed");f.in_sequence=false;f.sequence_completed=true;require(r.update(f)[0].value==false,"failed frame committed partial vars");
    }
    {
        auto m=synthetic("return UnknownNativeAPI.Check()");ObjectiveRuntime r(m);require(!r.update(known())[0].error.empty(),"unknown native API guessed");
    }
    {
        auto m=synthetic("while true do end; return false");ObjectiveRuntime r(m);require(r.update(known())[0].error.find("budget")!=std::string::npos,"runaway Lua not bounded");
    }
    {
        auto m=synthetic("return ObjectiveTrigger.EnteredVolume('18446744073709551614','DIST_Test|rotated')");Volume v;v.id=18446744073709551614ull;v.name="rotated";v.supported=true;v.center={4,2,1};v.half={2,1,.5f};v.axes={Point{0,0,1},Point{0,1,0},Point{-1,0,0}};m.volumes.push_back(v);ObjectiveRuntime r(m);auto f=known();f.position=v.center;
        require(r.update(f)[0].value==true,"exact GUID/rotated containment failed");require(r.update(f)[0].value==false,"entered edge repeated");f.position={40,2,1};r.update(f);f.position=v.center;require(r.update(f)[0].value==true,"re-entry lost");
        require(!v.contains({4,4,1}),"oriented box outside accepted");
    }
    {
        auto m=synthetic("return ObjectiveTrigger.IsInVolume('17','DIST_Test|missing')");ObjectiveRuntime r(m);require(!r.update(known())[0].error.empty(),"missing trigger guessed outside");
    }
    {
        auto m=synthetic("return 1");ObjectiveRuntime r(m);require(!r.update(known())[0].error.empty(),"nonboolean predicate accepted");
    }
    {
        auto m=synthetic("return false");ObjectiveRuntime r(m);auto f=known();f.position[0]=std::numeric_limits<float>::quiet_NaN();bool rejected=false;try{r.update(f);}catch(const std::invalid_argument&){rejected=true;}require(rejected,"invalid position guessed outside");
    }
    std::cout<<"PASS: persistent/reset vars; missing telemetry rollback; unknown APIs; instruction bound; rotated volumes; exact64-bit GUIDs; entry edges; missing volumes; boolean contract.\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
