// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/missions/runtime.hpp"
extern "C" {
#include "lua.h"
#include "lauxlib.h"
}
#include <charconv>
#include <initializer_list>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <utility>

namespace skate3::missions {
namespace {
enum Api { in_sequence, sequence_completed, off_board, wiping_out, session_marker, group_current, group_this_frame, in_volume, entered_volume,
           follow_add, follow_remove, leader_distance, nearest_ai_distance, generic_value, generic_member, set_fraction };
struct Predicate {
    lua_State* lua{};
    const Mission* mission{};
    const Frame* frame{};
    const std::set<std::uint64_t>* inside{};
    const std::set<std::uint64_t>* entered{};
    std::optional<int>* indicator{}; // shared follow-indicator state of the runtime
    std::optional<int>* fraction{};  // shared ObjectiveGameInfo fraction of the runtime
    std::size_t allocated{};
    int budget{}, function_ref{}, vars_ref{};
    std::string compile_error;
    static void* allocate(void* context,void* pointer,std::size_t old_size,std::size_t new_size){
        auto& p=*static_cast<Predicate*>(context);if(!pointer)old_size=0;
        if(!new_size){std::free(pointer);p.allocated-=old_size;return nullptr;}
        if(new_size>8*1024*1024||p.allocated-old_size>8*1024*1024-new_size)return nullptr;
        void* result=std::realloc(pointer,new_size);if(result)p.allocated=p.allocated-old_size+new_size;return result;
    }
    static int init_vars(lua_State* l){
        luaL_checktype(l,1,LUA_TTABLE);luaL_checktype(l,2,LUA_TSTRING);
        lua_pushvalue(l,2);lua_rawget(l,1);const bool missing=lua_isnil(l,-1)!=0;lua_pop(l,1);
        if(missing){lua_pushvalue(l,2);lua_pushvalue(l,3);lua_rawset(l,1);}return 0;
    }
    static Predicate& self(lua_State* l){return *static_cast<Predicate*>(lua_touserdata(l,lua_upvalueindex(1)));}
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
        default:break;
        }
        // Leader module: indicator requests are host side effects (no value); distances need a leader AI producer.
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
        if(api==set_fraction){*p.fraction=static_cast<int>(luaL_optinteger(l,1,0));return 0;}
        if(api==follow_add){*p.indicator=static_cast<int>(luaL_checkinteger(l,1));return 0;}
        if(api==follow_remove){luaL_checkinteger(l,1);p.indicator->reset();return 0;}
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
        lua_getfield(l,LUA_REGISTRYINDEX,"mission.predicate");auto* p=static_cast<Predicate*>(lua_touserdata(l,-1));lua_pop(l,1);
        p->budget-=1000;if(p->budget<=0)luaL_error(l,"mission instruction budget exceeded");
    }
    void module(const char* name,std::initializer_list<std::pair<const char*,Api>> functions){
        lua_newtable(lua);for(const auto& [method,api]:functions){lua_pushlightuserdata(lua,this);lua_pushinteger(lua,api);lua_pushcclosure(lua,dispatch,2);lua_setfield(lua,-2,method);}lua_setglobal(lua,name);
    }
    // Natives answered from Frame::values / Frame::memberships, added to the module tables by name.
    void generic(const char* module_name,const char* method,Api api){
        lua_getglobal(lua,module_name);if(lua_isnil(lua,-1)){lua_pop(lua,1);lua_newtable(lua);lua_pushvalue(lua,-1);lua_setglobal(lua,module_name);}
        const std::string key=std::string(module_name)+"."+method;
        lua_pushlightuserdata(lua,this);lua_pushinteger(lua,api);lua_pushstring(lua,key.c_str());lua_pushcclosure(lua,dispatch,3);lua_setfield(lua,-2,method);lua_pop(lua,1);
    }
    // Protected transaction: scalar vars are copied before evaluation. A missing
    // API/error must not leave partially changed objective vars for the next tick.
    static int transaction(lua_State* l){
        auto& p=self(l);luaL_checktype(l,1,LUA_TTABLE);lua_newtable(l);lua_pushnil(l);int count=0;
        while(lua_next(l,1)){
            if(++count>10000)return luaL_error(l,"mission variable limit exceeded");
            const int kind=lua_type(l,-1);
            if(kind!=LUA_TBOOLEAN&&kind!=LUA_TNUMBER&&kind!=LUA_TSTRING)return luaL_error(l,"nested/non-scalar vars need native contract recovery");
            lua_pushvalue(l,-2);lua_pushvalue(l,-2);lua_rawset(l,2);lua_pop(l,1);
        }
        lua_rawgeti(l,LUA_REGISTRYINDEX,p.function_ref);lua_pushvalue(l,2);lua_call(l,1,1);
        if(!lua_isboolean(l,-1))return luaL_error(l,"completion predicate did not return boolean");
        lua_pushvalue(l,2);return 2; // result, transactional vars
    }
    Predicate(const Mission& m,const Objective& o,std::optional<int>* follow,std::optional<int>* frac):mission(&m),indicator(follow),fraction(frac){
        lua=lua_newstate(allocate,this);if(!lua)throw std::runtime_error("Cannot create mission Lua state");
        lua_pushlightuserdata(lua,this);lua_setfield(lua,LUA_REGISTRYINDEX,"mission.predicate");
        lua_pushcfunction(lua,init_vars);lua_setglobal(lua,"InitVars");
        module("ObjectiveLocomotion",{{"IsInSequence",in_sequence},{"SequenceCompleted",sequence_completed},{"WentOffBoard",off_board}});
        module("ObjectiveTrigger",{{"IsInVolume",in_volume},{"EnteredVolume",entered_volume}});
        module("ObjectiveSessionMarker",{{"JustUsedSessionMarker",session_marker}});
        module("Tricks",{{"DidSpecificTrickGroup",group_current},{"DidSpecificTrickGroupThisFrame",group_this_frame}});
        module("Wipeout",{{"IsWipingOut",wiping_out}});
        module("Leader",{{"AddFollowIndicator",follow_add},{"RemoveFollowIndicator",follow_remove},
                         {"GetDistanceToSkater",leader_distance},{"GetDistanceToNearestAISkater",nearest_ai_distance}});
        generic("Grind","IsGrinding",generic_value);
        generic("Grind","GetLastGrindLength",generic_value);
        generic("Grind","GetMaxGrindLengthInSequence",generic_value);
        generic("Grind","GetTotalGrindLengthInSequence",generic_value);
        generic("Grind","GetTotalGrindLength",generic_value);
        generic("ObjectiveAir","AirCompleted",generic_value);
        generic("ObjectiveAir","GetDegreesOfSpin",generic_value);
        generic("ObjectiveAir","GetCurrentDegreesOfSpin",generic_value);
        generic("ObjectiveAir","GetNumBodyFlips",generic_value);
        generic("ObjectiveAir","GetAirHeight",generic_value);
        generic("ObjectivePoints","GetSequencePoints",generic_value);
        generic("ObjectivePoints","GetFinishedSequenceScore",generic_value);
        generic("ObjectivePoints","GetAccumulatedPoints",generic_value);
        generic("ObjectiveInfo","GetTotalNumCompletedObjectives",generic_value);
        generic("ObjectiveInfo","NumUniqueTrickDone",generic_value);
        generic("ObjectiveGameInfo","IsOnlineGame",generic_value);
        generic("ObjectiveGameInfo","GetNumSkaters",generic_value);
        generic("Manual","IsManualing",generic_value);
        generic("Manual","IsNoseManualing",generic_value);
        generic("Manual","IsTailManualing",generic_value);
        generic("Manual","ManualDistance",generic_value);
        generic("Manual","ManualTime",generic_value);
        generic("Manual","NoseManualTime",generic_value);
        generic("Manual","TailManualTime",generic_value);
        generic("ObjectiveLocomotion","IsOffBoard",generic_value);
        generic("ObjectiveLocomotion","IsOnBoard",generic_value);
        generic("ObjectiveLocomotion","IsOnGround",generic_value);
        generic("Tricks","DidSpecificTrick",generic_member);
        generic("Tricks","DidSpecificTrickThisFrame",generic_member);
        {lua_getglobal(lua,"ObjectiveGameInfo");lua_pushlightuserdata(lua,this);lua_pushinteger(lua,set_fraction);lua_pushcclosure(lua,dispatch,2);lua_setfield(lua,-2,"SetFractionValue");lua_pop(lua,1);}
        const std::string wrapper="return function(vars)\n"+o.source+"\nend";
        if(o.source.empty())compile_error="Original completion-source predicate unavailable";
        else if(luaL_loadbuffer(lua,wrapper.data(),wrapper.size(),o.name.c_str())||lua_pcall(lua,0,1,0))compile_error=lua_tostring(lua,-1);
        if(compile_error.empty())function_ref=luaL_ref(lua,LUA_REGISTRYINDEX);else lua_settop(lua,0);
        lua_newtable(lua);vars_ref=luaL_ref(lua,LUA_REGISTRYINDEX);
    }
    ~Predicate(){if(lua)lua_close(lua);}
    PredicateResult evaluate(const Objective& objective,const Frame& f,const std::set<std::uint64_t>& occupied,const std::set<std::uint64_t>& newly_entered){
        PredicateResult result;result.objective=objective.name;if(!compile_error.empty()){result.error="compile: "+compile_error;return result;}
        frame=&f;inside=&occupied;entered=&newly_entered;budget=100000;
        lua_settop(lua,0);lua_pushlightuserdata(lua,this);lua_pushcclosure(lua,transaction,1);lua_rawgeti(lua,LUA_REGISTRYINDEX,vars_ref);
        lua_sethook(lua,hook,LUA_MASKCOUNT,1000);const int error=lua_pcall(lua,1,2,0);lua_sethook(lua,nullptr,0,0);
        if(error)result.error=lua_tostring(lua,-1);
        else{result.value=lua_toboolean(lua,-2)!=0;luaL_unref(lua,LUA_REGISTRYINDEX,vars_ref);vars_ref=luaL_ref(lua,LUA_REGISTRYINDEX);}
        lua_settop(lua,0);frame=nullptr;inside=entered=nullptr;return result;
    }
};
}
struct ObjectiveRuntime::Impl {
    Mission definition;
    std::vector<std::unique_ptr<Predicate>> predicates;
    std::set<std::uint64_t> previous;
    std::optional<int> follow_indicator, fraction;
    explicit Impl(const Mission& m):definition(m){for(const auto& objective:definition.objectives)predicates.push_back(std::make_unique<Predicate>(definition,objective,&follow_indicator,&fraction));}
};
ObjectiveRuntime::ObjectiveRuntime(const Mission& m):impl_(std::make_unique<Impl>(m)){}
ObjectiveRuntime::~ObjectiveRuntime()=default;
ObjectiveRuntime::ObjectiveRuntime(ObjectiveRuntime&&)noexcept=default;
ObjectiveRuntime& ObjectiveRuntime::operator=(ObjectiveRuntime&&)noexcept=default;
const Mission& ObjectiveRuntime::mission()const{return impl_->definition;}
std::optional<int> ObjectiveRuntime::follow_indicator()const{return impl_->follow_indicator;}
std::optional<int> ObjectiveRuntime::fraction_value()const{return impl_->fraction;}
void ObjectiveRuntime::reset(){auto definition=impl_->definition;impl_=std::make_unique<Impl>(definition);}
std::vector<PredicateResult> ObjectiveRuntime::update(const Frame& frame){
    for(float coordinate:frame.position)if(!std::isfinite(coordinate))throw std::invalid_argument("Nonfinite mission position telemetry");
    std::set<std::uint64_t> inside,entered;
    for(const auto& v:impl_->definition.volumes)if(v.supported&&v.contains(frame.position)){inside.insert(v.id);if(!impl_->previous.contains(v.id))entered.insert(v.id);}
    std::vector<PredicateResult> results;
    for(std::size_t i=0;i<impl_->predicates.size();++i)results.push_back(impl_->predicates[i]->evaluate(impl_->definition.objectives[i],frame,inside,entered));
    impl_->previous=std::move(inside);return results;
}
} // namespace skate3::missions
