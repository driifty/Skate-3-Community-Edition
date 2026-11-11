// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/missions/runtime.hpp"
#include <stdexcept>
namespace skate3::missions {
CareerProgression::CareerProgression(const Catalog& catalog):catalog_(catalog){apply(catalog.career_start);}
bool CareerProgression::available(std::string_view id)const{return available_.contains(std::string(id));}
bool CareerProgression::completed(std::string_view id)const{return completed_.contains(std::string(id));}
void CareerProgression::apply(const std::vector<ProgressionOperation>& operations){
    for(const auto& op:operations){
        if(op.method=="ChallengeStatus.ActivateChallenge")available_.insert(op.target);
        else if(op.method=="ChallengeStatus.DeactivateChallenge")available_.erase(op.target);
        else if(op.method=="Actions.ActivateAction")actions_.insert(op.target);
        else if(op.method=="SignUp.SetAutoSignUp")auto_signup_=op.target; // the next sign-up to open (completion scripts)
        else if(op.method=="Unlock.UnlockProgressionReward")rewards_.push_back(op.target); // reward unlock not ported: recorded for the log
        else throw std::runtime_error("Unsupported career operation: "+op.method);
    }
}
bool CareerProgression::complete(std::string_view id){
    if(!available(id)||completed(id))return false;
    completed_.insert(std::string(id));
    // Preserve packed action order, with one-shot action delivery. Recheck
    // newly activated actions, as native action activation evaluates immediately.
    bool changed;
    do{changed=false;for(const auto& action:catalog_.completion_actions){
        if(actions_.contains(action.id)&&!fired_.contains(action.id)&&completed(action.mission)){
            fired_.insert(action.id);apply(action.operations);changed=true;
        }
    }}while(changed);
    return true;
}
}
