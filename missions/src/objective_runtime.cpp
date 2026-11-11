// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/missions/runtime.hpp"
extern "C" {
#include "lua.h"
#include "lauxlib.h"
}
#include <algorithm>
#include <charconv>
#include <initializer_list>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <utility>

namespace skate3::missions {
namespace {
enum Api { in_sequence, sequence_completed, off_board, wiping_out, session_marker, group_current, group_this_frame, in_volume, entered_volume,
           follow_add, follow_remove, leader_distance, nearest_ai_distance, generic_value, generic_member, set_fraction, set_marker, host_call,
           create_guid };
// Host natives that are side-effect requests: the scripts ignore their result (ObjectDropper.SetCatalogFilter, Terrain.Lock ...).
// They are recorded for the host and never fail for missing telemetry.
bool request_only(std::string_view key){
    for(const char* k:{"ObjectDropper.SetCatalogFilter","ObjectDropper.SetCachedOrientation","Terrain.Lock","Terrain.Unlock","Terrain.UnlockTerrain",
                       "Terrain.LockTerrainPiecesInVolume","Terrain.CullTerrainPiecesInVolume","DMOs.ReleaseDMOVolumeTester"})if(key==k)return true;
    return false;
}
struct Shared {                                   // runtime state the Lua natives write
    std::optional<int> follow_indicator, fraction;
    std::vector<std::pair<std::string,std::vector<NativeValue>>> requests;
    std::uint64_t effects{}; // host natives that changed the world (Terrain.Spawn / Lock / Cull ..., the dropper's filter)
};
// One objective's Lua state: its completion predicate and its hint callbacks, compiled into the same state with one `vars` table
// (TU3 pushes the objective's persistent vars for every script it runs: DoFullCompletionTest 0x82C752A8 -> PushVars 0x82E93068).
struct Script {
    lua_State* lua{};
    const Mission* mission{};
    const Frame* frame{};
    const std::set<std::uint64_t>* inside{};
    const std::set<std::uint64_t>* entered{};
    Shared* shared{};
    std::size_t allocated{};
    int budget{}, vars_ref{LUA_NOREF};
    std::vector<int> function_refs;               // [0] completion, [1..] hints
    std::vector<std::string> compile_errors;
    static void* allocate(void* context,void* pointer,std::size_t old_size,std::size_t new_size){
        auto& p=*static_cast<Script*>(context);if(!pointer)old_size=0;
        if(!new_size){std::free(pointer);p.allocated-=old_size;return nullptr;}
        if(new_size>8*1024*1024||p.allocated-old_size>8*1024*1024-new_size)return nullptr;
        void* result=std::realloc(pointer,new_size);if(result)p.allocated=p.allocated-old_size+new_size;return result;
    }
    static int init_vars(lua_State* l){
        luaL_checktype(l,1,LUA_TTABLE);luaL_checktype(l,2,LUA_TSTRING);
        lua_pushvalue(l,2);lua_rawget(l,1);const bool missing=lua_isnil(l,-1)!=0;lua_pop(l,1);
        if(missing){lua_pushvalue(l,2);lua_pushvalue(l,3);lua_rawset(l,1);}return 0;
    }
    static Script& self(lua_State* l){return *static_cast<Script*>(lua_touserdata(l,lua_upvalueindex(1)));}
    static NativeValue to_native(lua_State* l,int index){
        switch(lua_type(l,index)){
        case LUA_TBOOLEAN:return NativeValue{lua_toboolean(l,index)!=0};
        case LUA_TNUMBER:return NativeValue{static_cast<double>(lua_tonumber(l,index))};
        case LUA_TSTRING:{std::size_t n{};const char* s=lua_tolstring(l,index,&n);return NativeValue{std::string(s,n)};}
        case LUA_TTABLE:{ // a list argument (SetCatalogFilter({model})): its items joined with ',' (HOST encoding)
            std::string joined;const int count=static_cast<int>(lua_objlen(l,index));
            for(int i=1;i<=count;++i){lua_rawgeti(l,index,i);std::size_t n{};const char* s=lua_tolstring(l,-1,&n);if(s){if(!joined.empty())joined+=',';joined.append(s,n);}lua_pop(l,1);}
            return NativeValue{joined};}
        default:return NativeValue{};
        }
    }
    static void push_native(lua_State* l,const NativeValue& v){
        if(std::holds_alternative<bool>(v))lua_pushboolean(l,std::get<bool>(v));
        else if(std::holds_alternative<double>(v))lua_pushnumber(l,std::get<double>(v));
        else if(std::holds_alternative<std::string>(v)){const auto& s=std::get<std::string>(v);lua_pushlstring(l,s.data(),s.size());}
        else if(const auto* t=std::get_if<std::map<std::string,double>>(&v)){lua_newtable(l);for(const auto& [k,n]:*t){lua_pushlstring(l,k.data(),k.size());lua_pushnumber(l,n);lua_rawset(l,-3);}}
        else lua_pushnil(l);
    }
    // -1 missing telemetry, -2 host exception, else the number of values pushed.
    __declspec(noinline) static int host_call_impl(lua_State* l,Script& p,const char* key){
        try{
            std::vector<NativeValue> args;for(int i=1,n=lua_gettop(l);i<=n;++i)args.push_back(to_native(l,i));
            const bool request=request_only(key);
            if(request)p.shared->requests.emplace_back(key,args);
            if(request||std::string_view(key)=="Terrain.Spawn")++p.shared->effects;
            std::optional<NativeValue> value;if(p.frame->host)value=p.frame->host(key,args);
            if(value){push_native(l,*value);return 1;}
            return request?0:-1;
        }catch(...){return -2;}
    }
    static int dispatch(lua_State* l){
        auto& p=self(l);const auto api=static_cast<Api>(lua_tointeger(l,lua_upvalueindex(2)));
        if(!p.frame)return luaL_error(l,"mission frame unavailable");
        const std::optional<bool>* scalar=nullptr;
        switch(api){
        case in_sequence:scalar=&p.frame->in_sequence;break;
        case sequence_completed:scalar=&p.frame->sequence_completed;break;
        case off_board:scalar=&p.frame->went_off_board;break;
        case wiping_out:scalar=&p.frame->wiping_out;break;
        case session_marker:scalar=&p.frame->used_session_marker;break;
        case set_marker:scalar=&p.frame->set_session_marker;break;
        default:break;
        }
        if(api==create_guid){luaL_checkstring(l,1);lua_pushvalue(l,1);return 1;} // DMOs / WorldScripting.CreateGuid("decimal"): the GUID token itself (HOST)
        if(api==host_call){
            // Lua is built as C: luaL_error longjmps, and MSVC x64 must not unwind a longjmp through a frame with C++ EH state. The
            // host call (vectors, std::function, try / catch) runs in host_call_impl, which returns before any error is raised here.
            const char* key=lua_tostring(l,lua_upvalueindex(3));
            const int pushed=host_call_impl(l,p,key);
            if(pushed==-2)return luaL_error(l,"host native %s failed",key);
            if(pushed<0)return luaL_error(l,"missing gameplay telemetry %s",key);
            return pushed;
        }
        if(api==generic_value||api==generic_member){
            const char* key=lua_tostring(l,lua_upvalueindex(3));
            if(api==generic_value){
                const auto it=p.frame->values.find(key);
                if(it==p.frame->values.end())return luaL_error(l,"missing gameplay telemetry %s",key);
                if(p.frame->booleans.contains(key))lua_pushboolean(l,it->second!=0.0);else lua_pushnumber(l,it->second);return 1;
            }
            const auto it=p.frame->memberships.find(key);
            if(it==p.frame->memberships.end())return luaL_error(l,"missing gameplay telemetry %s",key);
            lua_pushboolean(l,it->second.contains(luaL_checkstring(l,1)));return 1;
        }
        if(api==set_fraction){p.shared->fraction=static_cast<int>(luaL_optinteger(l,1,0));return 0;}
        if(api==follow_add){p.shared->follow_indicator=static_cast<int>(luaL_checkinteger(l,1));return 0;}
        if(api==follow_remove){luaL_checkinteger(l,1);p.shared->follow_indicator.reset();return 0;}
        if(api==leader_distance||api==nearest_ai_distance){
            const auto& d=api==leader_distance?p.frame->distance_to_leader:p.frame->distance_to_nearest_ai_skater;
            if(!d)return luaL_error(l,"missing leader AI telemetry");lua_pushnumber(l,*d);return 1;
        }
        if(scalar){if(!scalar->has_value())return luaL_error(l,"missing semantic gameplay telemetry (API %d)",int(api));lua_pushboolean(l,**scalar);return 1;}
        if(api==group_current||api==group_this_frame){
            const auto& groups=api==group_current?p.frame->trick_groups:p.frame->trick_groups_this_frame;
            if(!groups)return luaL_error(l,"missing semantic trick-group telemetry");
            const char* name=luaL_checkstring(l,1);lua_pushboolean(l,groups->find(name)!=groups->end());return 1;
        }
        std::uint64_t id{};
        if(lua_type(l,1)==LUA_TSTRING){
            std::size_t length{};const char* s=lua_tolstring(l,1,&length);const auto result=std::from_chars(s,s+length,id);
            if(result.ec!=std::errc{}||result.ptr!=s+length)return luaL_error(l,"invalid decimal trigger GUID");
        }else if(lua_type(l,1)==LUA_TNUMBER){
            const double n=lua_tonumber(l,1);
            if(!std::isfinite(n)||n<0||n>9007199254740991.0||std::floor(n)!=n)return luaL_error(l,"trigger GUID requires an exact decimal string");
            id=static_cast<std::uint64_t>(n);
        }else return luaL_error(l,"trigger GUID must be string or exact number");
        const char* label=luaL_checkstring(l,2);const std::string_view full(label);const auto separator=full.find('|');
        if(separator==std::string_view::npos||full.substr(0,separator)!=p.mission->district)return luaL_error(l,"trigger district mismatch");
        const Volume* volume=nullptr;for(const auto& v:p.mission->volumes)if(v.id==id){volume=&v;break;}
        if(!volume||full.substr(separator+1)!=volume->name)return luaL_error(l,"unresolved trigger GUID/name pair");
        if(!volume->supported)return luaL_error(l,"authored trigger query disabled: %s",volume->unsupported_reason.c_str());
        const auto* set=api==in_volume?p.inside:p.entered;
        lua_pushboolean(l,set->find(id)!=set->end());return 1;
    }
    static void hook(lua_State* l,lua_Debug*){
        lua_getfield(l,LUA_REGISTRYINDEX,"mission.predicate");auto* p=static_cast<Script*>(lua_touserdata(l,-1));lua_pop(l,1);
        p->budget-=1000;if(p->budget<=0)luaL_error(l,"mission instruction budget exceeded");
    }
    void module(const char* name,std::initializer_list<std::pair<const char*,Api>> functions){
        lua_getglobal(lua,name);if(lua_isnil(lua,-1)){lua_pop(lua,1);lua_newtable(lua);lua_pushvalue(lua,-1);lua_setglobal(lua,name);}
        for(const auto& [method,api]:functions){lua_pushlightuserdata(lua,this);lua_pushinteger(lua,api);lua_pushcclosure(lua,dispatch,2);lua_setfield(lua,-2,method);}lua_pop(lua,1);
    }
    // Natives answered from Frame::values / Frame::memberships, added to the module tables by name.
    void generic(const char* module_name,const char* method,Api api){
        lua_getglobal(lua,module_name);if(lua_isnil(lua,-1)){lua_pop(lua,1);lua_newtable(lua);lua_pushvalue(lua,-1);lua_setglobal(lua,module_name);}
        const std::string key=std::string(module_name)+"."+method;
        lua_pushlightuserdata(lua,this);lua_pushinteger(lua,api);lua_pushstring(lua,key.c_str());lua_pushcclosure(lua,dispatch,3);lua_setfield(lua,-2,method);lua_pop(lua,1);
    }
    // A module whose every function is a host native: an __index metamethod hands out a host_call closure per name.
    static int host_index(lua_State* l){
        auto* p=static_cast<Script*>(lua_touserdata(l,lua_upvalueindex(1)));
        luaL_checkstring(l,2);
        lua_pushlightuserdata(l,p);lua_pushinteger(l,host_call);
        lua_pushvalue(l,lua_upvalueindex(2));lua_pushliteral(l,".");lua_pushvalue(l,2);lua_concat(l,3); // "Module.Function" (no C++ string: see host_call)
        lua_pushcclosure(l,dispatch,3);
        lua_pushvalue(l,2);lua_pushvalue(l,-2);lua_rawset(l,1);return 1;
    }
    void host_module(const char* name){
        lua_getglobal(lua,name);if(lua_isnil(lua,-1)){lua_pop(lua,1);lua_newtable(lua);lua_pushvalue(lua,-1);lua_setglobal(lua,name);}
        lua_newtable(lua);lua_pushlightuserdata(lua,this);lua_pushstring(lua,name);lua_pushcclosure(lua,host_index,2);lua_setfield(lua,-2,"__index");
        lua_setmetatable(lua,-2);lua_pop(lua,1);
    }
    // A deep copy of a vars value (tables up to 4 levels: the park tutorials keep lists such as catalogFilter in vars).
    static void copy_value(lua_State* l,int index,int depth){
        index=index<0?lua_gettop(l)+index+1:index;
        if(lua_type(l,index)!=LUA_TTABLE){lua_pushvalue(l,index);return;}
        if(depth>4)luaL_error(l,"mission vars nested too deeply");
        lua_newtable(l);const int out=lua_gettop(l);lua_pushnil(l);
        while(lua_next(l,index)){
            const int kind=lua_type(l,-1);
            if(kind!=LUA_TBOOLEAN&&kind!=LUA_TNUMBER&&kind!=LUA_TSTRING&&kind!=LUA_TTABLE)luaL_error(l,"mission vars hold a non-data value");
            lua_pushvalue(l,-2);copy_value(l,-2,depth+1);lua_rawset(l,out);lua_pop(l,1);
        }
    }
    // Protected transaction: the vars are copied before the call; a missing API / error must not leave partially changed vars.
    static int transaction(lua_State* l){
        auto& p=self(l);luaL_checktype(l,1,LUA_TTABLE);const int function_ref=static_cast<int>(lua_tointeger(l,2));
        copy_value(l,1,0);const int copy=lua_gettop(l);
        lua_pushvalue(l,copy);lua_setfield(l,LUA_REGISTRYINDEX,"mission.pending"); // the working copy, kept if the script errors after a world change
        lua_rawgeti(l,LUA_REGISTRYINDEX,function_ref);lua_pushvalue(l,copy);lua_call(l,1,1);
        if(!lua_isboolean(l,-1))return luaL_error(l,"objective script did not return boolean");
        lua_pushvalue(l,copy);(void)p;return 2; // result, transactional vars
    }
    Script(const Mission& m,const Objective& o,Shared* s):mission(&m),shared(s){
        lua=lua_newstate(allocate,this);if(!lua)throw std::runtime_error("Cannot create mission Lua state");
        lua_pushlightuserdata(lua,this);lua_setfield(lua,LUA_REGISTRYINDEX,"mission.predicate");
        lua_pushcfunction(lua,init_vars);lua_setglobal(lua,"InitVars");
        module("ObjectiveLocomotion",{{"IsInSequence",in_sequence},{"SequenceCompleted",sequence_completed},{"WentOffBoard",off_board}});
        module("ObjectiveTrigger",{{"IsInVolume",in_volume},{"EnteredVolume",entered_volume}});
        module("ObjectiveSessionMarker",{{"JustUsedSessionMarker",session_marker},{"JustSetSessionMarker",set_marker}});
        module("Tricks",{{"DidSpecificTrickGroup",group_current},{"DidSpecificTrickGroupThisFrame",group_this_frame}});
        module("Wipeout",{{"IsWipingOut",wiping_out}});
        module("Leader",{{"AddFollowIndicator",follow_add},{"RemoveFollowIndicator",follow_remove},
                         {"GetDistanceToSkater",leader_distance},{"GetDistanceToNearestAISkater",nearest_ai_distance}});
        for(const char* method:{"IsGrinding","GetLastGrindLength","GetMaxGrindLengthInSequence","GetTotalGrindLengthInSequence","GetTotalGrindLength"})generic("Grind",method,generic_value);
        for(const char* method:{"AirCompleted","GetDegreesOfSpin","GetCurrentDegreesOfSpin","GetNumBodyFlips","GetAirHeight"})generic("ObjectiveAir",method,generic_value);
        for(const char* method:{"GetSequencePoints","GetFinishedSequenceScore","GetAccumulatedPoints","IsSequenceNewlyCompletePoints"})generic("ObjectivePoints",method,generic_value);
        generic("ObjectiveInfo","GetTotalNumCompletedObjectives",generic_value);
        generic("ObjectiveInfo","NumUniqueTrickDone",generic_value);
        generic("ObjectiveGameInfo","IsOnlineGame",generic_value);
        generic("ObjectiveGameInfo","GetNumSkaters",generic_value);
        for(const char* method:{"IsManualing","IsNoseManualing","IsTailManualing","ManualDistance","ManualTime","NoseManualTime","TailManualTime"})generic("Manual",method,generic_value);
        for(const char* method:{"IsOffBoard","IsOnBoard","IsOnGround"})generic("ObjectiveLocomotion",method,generic_value);
        generic("Tricks","DidSpecificTrick",generic_member);
        generic("Tricks","DidSpecificTrickThisFrame",generic_member);
        {lua_getglobal(lua,"ObjectiveGameInfo");lua_pushlightuserdata(lua,this);lua_pushinteger(lua,set_fraction);lua_pushcclosure(lua,dispatch,2);lua_setfield(lua,-2,"SetFractionValue");lua_pop(lua,1);}
        // ==== career chain ==== the skate.Park / DMO natives the park missions call (film_univ_09, film_skpk_univ_01, tut_skpk_01..05):
        // answered by the host (Frame::host) by name; Grind.IsGrindingGUID too.
        for(const char* name:{"DMOs","Dmo","ObjectDropper","Terrain","WorldScripting"})host_module(name);
        {lua_getglobal(lua,"Grind");lua_pushlightuserdata(lua,this);lua_pushinteger(lua,host_call);lua_pushstring(lua,"Grind.IsGrindingGUID");lua_pushcclosure(lua,dispatch,3);lua_setfield(lua,-2,"IsGrindingGUID");lua_pop(lua,1);}
        for(const char* name:{"DMOs","WorldScripting"}){lua_getglobal(lua,name);lua_pushlightuserdata(lua,this);lua_pushinteger(lua,create_guid);lua_pushcclosure(lua,dispatch,2);lua_setfield(lua,-2,"CreateGuid");lua_pop(lua,1);}
        // DMOs.InvalidTesterID() is a function in TU3's binding table (0x82323BF0 -> 0x82C649F0); the sentinel value is HOST (-1).
        {lua_getglobal(lua,"DMOs");lua_pushcfunction(lua,[](lua_State* l){lua_pushinteger(l,-1);return 1;});lua_setfield(lua,-2,"InvalidTesterID");lua_pop(lua,1);}
        // ObjectiveContextual.EEntityType: Sk8::Score::EEntityType (TU3 key enum, RECOVERED values; INFERRED to be the type these
        // natives take: DMOs.IsOverDMO(Dumpster), DMOs.IsOnDMO(Rail)).
        lua_newtable(lua);lua_newtable(lua);
        for(const auto& [name,value]:std::initializer_list<std::pair<const char*,int>>{{"Barrier",14},{"Bench",15},{"Box",16},{"Chair",17},{"Dumpster",18},{"GarbageBin",19},
                {"Keg",20},{"Mailbox",21},{"ManniePad",22},{"NewspaperBox",23},{"OilDrum",24},{"Planter",25},{"Pylon",26},{"QuarterPipe",27},{"Rail",28},{"Ramp",29},{"Table",30}}){
            lua_pushinteger(lua,value);lua_setfield(lua,-2,name);}
        lua_setfield(lua,-2,"EEntityType");lua_setglobal(lua,"ObjectiveContextual");
        const auto compile=[&](const std::string& name,const std::string& source){
            const std::string wrapper="return function(vars)\n"+source+"\nend";
            std::string error;
            if(source.empty())error="Original script source unavailable";
            else if(luaL_loadbuffer(lua,wrapper.data(),wrapper.size(),name.c_str())||lua_pcall(lua,0,1,0)){error=lua_tostring(lua,-1);lua_settop(lua,0);}
            function_refs.push_back(error.empty()?luaL_ref(lua,LUA_REGISTRYINDEX):LUA_NOREF);compile_errors.push_back(error);
        };
        compile(o.name,o.source);
        for(const auto& h:o.hints)compile(h.name,h.source);
        for(const auto& f:o.failures)compile(f.name,f.source); // after the hints: refs 1 + hints.size() + k
        lua_newtable(lua);vars_ref=luaL_ref(lua,LUA_REGISTRYINDEX);
    }
    ~Script(){if(lua)lua_close(lua);}
    Script(const Script&)=delete;Script& operator=(const Script&)=delete;
    // Script k (0 = completion, 1.. = hints) against this tick's frame.
    PredicateResult run(std::size_t k,const std::string& name,const Frame& f,const std::set<std::uint64_t>& occupied,const std::set<std::uint64_t>& newly_entered){
        PredicateResult result;result.objective=name;result.hint=k>0;
        if(!compile_errors[k].empty()){result.error="compile: "+compile_errors[k];return result;}
        frame=&f;inside=&occupied;entered=&newly_entered;budget=100000;const auto effects_before=shared->effects;
        lua_settop(lua,0);lua_pushlightuserdata(lua,this);lua_pushcclosure(lua,transaction,1);lua_rawgeti(lua,LUA_REGISTRYINDEX,vars_ref);lua_pushinteger(lua,function_refs[k]);
        lua_sethook(lua,hook,LUA_MASKCOUNT,1000);const int error=lua_pcall(lua,2,2,0);lua_sethook(lua,nullptr,0,0);
        if(error){
            result.error=lua_tostring(lua,-1);
            // Missing telemetry rolls the vars back, unless the script already changed the world this call (a Terrain.Spawn before the
            // error): then its vars are kept as retail Lua would (no transaction there), so the change is not repeated every tick.
            if(shared->effects!=effects_before){lua_getfield(lua,LUA_REGISTRYINDEX,"mission.pending");
                if(lua_istable(lua,-1)){luaL_unref(lua,LUA_REGISTRYINDEX,vars_ref);vars_ref=luaL_ref(lua,LUA_REGISTRYINDEX);}else lua_pop(lua,1);}
        }
        else{result.value=lua_toboolean(lua,-2)!=0;luaL_unref(lua,LUA_REGISTRYINDEX,vars_ref);vars_ref=luaL_ref(lua,LUA_REGISTRYINDEX);}
        lua_settop(lua,0);frame=nullptr;inside=entered=nullptr;return result;
    }
};
}
struct ObjectiveRuntime::Impl {
    Mission definition;
    Shared shared;
    std::vector<std::unique_ptr<Script>> scripts;   // per Mission::objectives entry; null when not in the group
    std::vector<ObjectiveStatus> status;
    std::vector<std::uint32_t> group;               // the objective group, in authored order
    bool owned{};                                   // the group is the authored ObjectivesOwned / tutorial list
    std::set<std::uint64_t> previous;
    std::vector<RuntimeEvent> events;
    void start_events(std::size_t i,std::string_view source,const std::vector<PresentationEvent>& list){
        for(const auto& e:list)events.push_back(RuntimeEvent{definition.objectives[i].name,std::string(source),e});
    }
    // cChallengeObjective::ActivateObjective 0x82C75850 (RECOVERED): Disabled -> Active when ActivationMode is Global (0), else Enabled
    // (waiting for its trigger: mode 1 ScoringBoundary, mode 5 sequence); Enabled / Active count as activated; Complete / Failed do not.
    bool activate(std::size_t i){
        auto& s=status[i];
        if(s==ObjectiveStatus::enabled||s==ObjectiveStatus::active)return true;
        if(s!=ObjectiveStatus::disabled)return false;
        const auto mode=definition.objectives[i].trigger_activation_mode.value_or(0);
        // INFERRED: mode 1 (ScoringBoundary) with the career chain's null boundary (Hash_D4965ED3BD43EC44 all zero) is entered at once;
        // the boundary-enter path (TriggerEnterMsg) is not ported. Mode 5 waits for the sequence (OnSequenceBegin 0x82C6DA68).
        s=mode==5u?ObjectiveStatus::enabled:ObjectiveStatus::active;
        start_events(i,"activate",definition.objectives[i].activation_events);
        return true;
    }
    // cChallengeObjectiveGroup::ActivateObjectives 0x82C6D168 (RECOVERED) on the challenge's ObjectiveFlow {type, count}.
    void activate_group(){
        const auto count=definition.flow_count>0?definition.flow_count:1u;
        if(definition.flow_type==0){for(auto i:group)activate(i);return;}
        if(definition.flow_type==2){std::uint32_t left=count;for(auto i:group){if(!left)break;activate(i);--left;}return;}
        std::uint32_t activated=0;
        for(auto i:group){
            if(activated<count){if(activate(i))++activated;}
            else if(status[i]==ObjectiveStatus::enabled||status[i]==ObjectiveStatus::active)status[i]=ObjectiveStatus::disabled;
        }
    }
    explicit Impl(const Mission& m):definition(m){
        status.assign(definition.objectives.size(),ObjectiveStatus::disabled);
        scripts.resize(definition.objectives.size());
        for(auto i:definition.owned_objectives)if(i<definition.objectives.size()&&std::find(group.begin(),group.end(),i)==group.end())group.push_back(i);
        // No authored group (a synthetic probe, a definition the packer found no ObjectivesOwned for): every objective is evaluated,
        // as before S3MIS020; group_complete() stays false for it.
        owned=!group.empty();
        if(group.empty())for(std::uint32_t i=0;i<definition.objectives.size();++i)group.push_back(i);
        for(auto i:group)scripts[i]=std::make_unique<Script>(definition,definition.objectives[i],&shared);
        activate_group();
    }
};
ObjectiveRuntime::ObjectiveRuntime(const Mission& m):impl_(std::make_unique<Impl>(m)){}
ObjectiveRuntime::~ObjectiveRuntime()=default;
ObjectiveRuntime::ObjectiveRuntime(ObjectiveRuntime&&)noexcept=default;
ObjectiveRuntime& ObjectiveRuntime::operator=(ObjectiveRuntime&&)noexcept=default;
const Mission& ObjectiveRuntime::mission()const{return impl_->definition;}
std::optional<int> ObjectiveRuntime::follow_indicator()const{return impl_->shared.follow_indicator;}
std::optional<int> ObjectiveRuntime::fraction_value()const{return impl_->shared.fraction;}
ObjectiveStatus ObjectiveRuntime::status(std::size_t objective)const{return objective<impl_->status.size()?impl_->status[objective]:ObjectiveStatus::disabled;}
bool ObjectiveRuntime::group_complete()const{
    if(impl_->group.empty()||!impl_->owned)return false;
    return std::all_of(impl_->group.begin(),impl_->group.end(),[&](auto i){return impl_->status[i]==ObjectiveStatus::complete;});
}
std::vector<RuntimeEvent> ObjectiveRuntime::take_events(){return std::exchange(impl_->events,{});}
std::vector<std::pair<std::string,std::vector<NativeValue>>> ObjectiveRuntime::take_requests(){return std::exchange(impl_->shared.requests,{});}
bool ObjectiveRuntime::force_next(){
    auto& im=*impl_;
    for(auto i:im.group)if(im.status[i]==ObjectiveStatus::active||im.status[i]==ObjectiveStatus::enabled){im.status[i]=ObjectiveStatus::complete;im.activate_group();return true;}
    return false;
}
void ObjectiveRuntime::reset_objective(std::size_t objective){
    auto& im=*impl_;if(objective>=im.status.size())return;
    im.status[objective]=ObjectiveStatus::disabled;im.activate_group();
}
void ObjectiveRuntime::reset(){auto definition=impl_->definition;impl_=std::make_unique<Impl>(definition);}
std::vector<PredicateResult> ObjectiveRuntime::update(const Frame& frame){
    for(float coordinate:frame.position)if(!std::isfinite(coordinate))throw std::invalid_argument("Nonfinite mission position telemetry");
    auto& im=*impl_;
    std::set<std::uint64_t> inside,entered;
    for(const auto& v:im.definition.volumes)if(v.supported&&v.contains(frame.position)){inside.insert(v.id);if(!im.previous.contains(v.id))entered.insert(v.id);}
    const bool sequence=frame.in_sequence.value_or(false)||frame.sequence_completed.value_or(false);
    // The objectives evaluated this tick: Active ones, and Enabled mode-5 ones while a sequence runs or completes (RECOVERED candidate
    // TU3: OnSequenceBegin activates them, OnSequenceComplete resets them). Snapshot first: one activated by a completion this tick
    // is evaluated from the next tick.
    std::vector<std::size_t> live;
    for(auto i:im.group){
        const auto s=im.status[i];
        if(s==ObjectiveStatus::active||(s==ObjectiveStatus::enabled&&im.definition.objectives[i].trigger_activation_mode==5u&&sequence))live.push_back(i);
    }
    std::vector<PredicateResult> results;
    for(auto i:im.group)if(std::find(live.begin(),live.end(),i)==live.end()){PredicateResult r;r.objective=im.definition.objectives[i].name;results.push_back(std::move(r));}
    for(auto i:live){
        const auto& objective=im.definition.objectives[i];auto& script=*im.scripts[i];
        // ExecuteHintObjectives 0x82C755B8: in order, the first hint returning true starts its presentation group, the rest wait.
        const auto hints=[&]{
            for(std::size_t h=0;h<objective.hints.size();++h){
                auto r=script.run(h+1,objective.hints[h].name,frame,inside,entered);
                const bool fired=r.error.empty()&&r.value.value_or(false);
                results.push_back(std::move(r));
                if(fired){im.start_events(i,objective.hints[h].name,objective.hints[h].events);break;}
            }
        };
        // EvaluateFailureObjectives 0x82C75490: the first failure handler returning true fails the objective (objectivefailed).
        const auto failures=[&]()->bool{
            for(std::size_t k=0;k<objective.failures.size();++k){
                auto r=script.run(1+objective.hints.size()+k,objective.failures[k].name,frame,inside,entered);
                const bool failed=r.error.empty()&&r.value.value_or(false);r.hint=true;results.push_back(std::move(r));
                if(failed&&im.owned){im.status[i]=ObjectiveStatus::failed;
                    im.events.push_back(RuntimeEvent{objective.name,objective.failures[k].name,PresentationEvent{kObjectiveFailedEvent,"",objective.failures[k].text}});return true;}
            }
            return false;};
        // DoFullCompletionTest 0x82C752A8: B053106604767956 == 1 runs the hints and failures before the completion predicate (a failure
        // then skips it), else after it while the objective is still incomplete.
        if(objective.hints_first){hints();if(failures())continue;}
        auto r=script.run(0,objective.name,frame,inside,entered);
        const bool done=r.error.empty()&&r.value.value_or(false);
        results.push_back(std::move(r));
        if(done&&im.owned){ // a probe without an authored group keeps evaluating every objective (pre-S3MIS020 behaviour)
            im.status[i]=ObjectiveStatus::complete;
            im.activate_group(); // OnObjectiveCompleted 0x82C6F7D8 -> ActivateObjectives
        }else if(!done&&!objective.hints_first){hints();failures();}
    }
    im.previous=std::move(inside);return results;
}
} // namespace skate3::missions
