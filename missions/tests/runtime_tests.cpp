// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/missions/runtime.hpp"
#include <filesystem>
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
    { // ==== career chain ==== ObjectiveFlow type 1 (82C6D168): one objective active at a time; hints share the objective's vars
      // (ExecuteHintObjectives 82C755B8, first true hint only) and start their presentation events; host natives with arguments.
        Mission m;m.id="flow";m.district="DIST_Test";m.flow_type=1;m.flow_count=1;
        m.objectives.push_back({"a","a","","return vars.hint==true","flow"});
        m.objectives.back().hints.push_back({"h1","InitVars(vars,'hint',false); if ObjectDropper.IsInDropper() then vars.hint=true; return true end return false",{{20,"","ID_HINT_ONE"}}});
        m.objectives.back().hints.push_back({"h2","return true",{{21,"",""}}});
        m.objectives.back().hints_first=true;
        m.objectives.push_back({"b","b","","InitVars(vars,'list',{'x'}); return DMOs.IsGrabbingDMO()","flow"});
        m.objectives.back().activation_events.push_back({20,"","ID_ACTIVATE_B"});
        m.owned_objectives={0,1};
        ObjectiveRuntime r(m);require(r.status(0)==ObjectiveStatus::active&&r.status(1)==ObjectiveStatus::disabled,"flow 1 activated more than one objective");
        auto f=known();bool dropper=false,grab=false;
        f.host=[&](std::string_view api,const std::vector<NativeValue>&)->std::optional<NativeValue>{
            if(api=="ObjectDropper.IsInDropper")return NativeValue{dropper};if(api=="DMOs.IsGrabbingDMO")return NativeValue{grab};return std::nullopt;};
        r.update(f);auto ev=r.take_events();
        require(ev.size()==1&&ev[0].source=="h2"&&ev[0].event.type==21,"hint order / first-true rule broken");
        dropper=true;r.update(f); // h1 fires (sets vars.hint) before the completion predicate (hints_first): a completes this tick
        require(r.status(0)==ObjectiveStatus::complete&&r.status(1)==ObjectiveStatus::active,"hint vars not shared or flow not advanced");
        ev=r.take_events();require(ev.size()==2&&ev[0].event.arg2=="ID_HINT_ONE"&&ev[1].event.arg2=="ID_ACTIVATE_B","presentation events lost");
        require(!r.group_complete(),"group complete early");grab=true;r.update(f);require(r.group_complete(),"table vars / host native failed");
        f.host=nullptr;ObjectiveRuntime missing(m);missing.update(f);require(missing.status(0)==ObjectiveStatus::active,"missing host native guessed");
        ObjectiveRuntime forced(m);require(forced.force_next()&&forced.status(1)==ObjectiveStatus::active&&forced.force_next()&&forced.group_complete()&&!forced.force_next(),"force_next broken");
    }
    { // FailureObjectives (EvaluateFailureObjectives 0x82C75490): the first true handler fails the objective; reset_objective revives it
        Mission m;m.id="fail";m.district="DIST_Test";m.objectives.push_back({"a","a","","return false","fail"});
        m.objectives.back().failures.push_back({"a_failure_0","return Leader.GetDistanceToNearestAISkater() >= 50","ID_FAIL"});m.owned_objectives={0};
        ObjectiveRuntime r(m);auto f=known();f.distance_to_nearest_ai_skater=10.f;r.update(f);require(r.status(0)==ObjectiveStatus::active,"failure fired early");
        f.distance_to_nearest_ai_skater=60.f;r.update(f);auto ev=r.take_events();
        require(r.status(0)==ObjectiveStatus::failed&&ev.size()==1&&ev[0].event.type==kObjectiveFailedEvent&&ev[0].event.arg2=="ID_FAIL","failure objective not run");
        r.reset_objective(0);require(r.status(0)==ObjectiveStatus::active,"reset_objective did not revive");
        Mission t;t.id="tester";t.district="DIST_Test";t.objectives.push_back({"t","t","","return DMOs.InvalidTesterID()==-1","t"});t.owned_objectives={0};
        ObjectiveRuntime tr(t);tr.update(known());require(tr.group_complete(),"DMOs.InvalidTesterID() not callable");
    }
    { // the retail bundle (private, optional): Movin' On Up runs its real scripts through the flow without a host crash
        const std::filesystem::path bundle="private/missions/University.s3mission";
        if(std::filesystem::exists(bundle)){
            const auto catalog=Catalog::read(bundle);const auto* m=catalog.find("film_univ_09");require(m&&m->flow_type==1&&m->world=="dist_startpark_progression"&&m->asset_group=="tut_univ_01","film_univ_09 S3MIS020 fields");
            ObjectiveRuntime r(*m);auto f=known();f.position={-51.6f,0.5f,4.9f};f.set_session_marker=false;
            for(const auto& [k,v]:std::initializer_list<std::pair<const char*,double>>{{"ObjectiveLocomotion.IsOffBoard",0},{"ObjectiveLocomotion.IsOnBoard",1},{"ObjectiveLocomotion.IsOnGround",1}}){f.values[k]=v;f.booleans.insert(k);}
            f.host=[](std::string_view api,const std::vector<NativeValue>& args)->std::optional<NativeValue>{
                if(api=="DMOs.AddDMOVolumeTester")return NativeValue{0.0};if(api=="DMOs.IsDMOTesterReady")return NativeValue{true};
                if(api=="DMOs.IsDMOInVolume"||api=="DMOs.IsGrabbingDMO"||api=="DMOs.IsOverDMO")return NativeValue{false};(void)args;return std::nullopt;};
            for(int pass=0;pass<4;++pass){for(int t=0;t<5;++t)for(const auto& res:r.update(f))(void)res;r.take_events();r.force_next();}
            require(r.group_complete(),"film_univ_09 flow did not finish");
            const auto* diy=catalog.find("film_skpk_univ_01");require(diy&&!diy->objectives.empty()&&diy->objectives[1].hints.size()==2,"film_skpk_univ_01 hints");
            const auto* tut=catalog.find("tut_skpk_01");require(tut&&!tut->owned_objectives.empty(),"tutorial objective list not owned");
        }
    }
    std::cout<<"PASS: persistent/reset vars; missing telemetry rollback; unknown APIs; instruction bound; rotated volumes; exact64-bit GUIDs; entry edges; missing volumes; boolean contract.\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
