#include "skate3/skater_drives.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace skate3::research;
namespace {
unsigned checks{};float f(std::uint32_t w){return std::bit_cast<float>(w);}std::uint32_t u(float x){return std::bit_cast<std::uint32_t>(x);}
void require(bool b,const char* s){++checks;if(!b)throw std::runtime_error(s);}
template<class F>void rejects(F fn,const char* s){bool threw=false;try{fn();}catch(const std::exception&){threw=true;}require(threw,s);}
constexpr std::uint32_t one=0x3f800000;
PoseWords identity(){return {one,0,0,0,0,one,0,0,0,0,one,0,0,0,0,0};}
SkaterDriveSettings settings(){SkaterDriveSettings s;s.enabled=true;s.strength={one,one};
    s.animation[0]=s.animation[1]={u(2),u(3),u(4),u(5)};s.soft={u(6),u(7),u(8),u(9)};
    s.transition={0,u(4),0,u(10),u(100),0,0,u(4),0,u(10),u(100),0};s.transition_calls=u(15);return s;}
void dynamics(){
    const auto ops=reference_skater_spawn_candidate();const auto s=settings();SkaterBoneDriveDynamics d;
    for(auto mode:{0u,1u,2u,3u,4u,5u}){d.mode=mode;enable_skater_bone_drive(d,0,u(.75f),s,ops);require(d.channels[0][3]==(mode==3||mode==4?1u:2u),"Native drive type selector");}
    d={};d.mode=2;enable_skater_bone_drive(d,0,one,s,ops);require(d.channels[0][0]==0&&d.channels[0][2]==0&&d.channels[0][3]==2,"Constructor LOCAL mode2 has zero linear response");
    d.mode=3;enable_skater_bone_drive(d,0,u(.5f),s,ops);require(f(d.channels[0][4])==3&&f(d.channels[0][5])==200,"Collision angular spring and native damping");
    d.mode=4;enable_skater_bone_drive(d,0,u(.5f),s,ops);require(d.channels[0][0]==0&&d.channels[0][3]==1,"Ragdoll half-strength boundary has soft-zero linear");
    enable_skater_bone_drive(d,0,u(.75f),s,ops);require(f(d.channels[0][0])==3&&f(d.channels[0][4])==6,"Ragdoll linear spring half angular above threshold");
    d={};d.mode=5;enable_skater_bone_drive(d,0,one,s,ops);require(d.transition_counter==one&&d.transition_active,"Transition starts at call1");
    const auto first=d.channels[0];enable_skater_bone_drive(d,1,one,s,ops);
    require(f(d.transition_counter)==2&&f(d.channels[1][0])>f(first[0]),"LOCAL then ROOT advance one shared call counter");
    d.transition_counter=u(15);enable_skater_bone_drive(d,0,one,s,ops);require(f(d.transition_counter)==15,"Transition holds at configured call count");
    d.transition_counter=0x7fc00000;enable_skater_bone_drive(d,0,one,s,ops);require(std::isnan(f(d.transition_counter))&&d.channels[0][0]==0,"Unordered native counter propagates then fsel selects zero");
    d.mode=0;enable_skater_bone_drive(d,0,one,s,ops);require(!d.transition_active,"Non-transition clears active flag");
    const auto before=d;d.mode=99;enable_skater_bone_drive(d,0,one,s,ops);require(d.channels==before.channels,"Unknown native mode preserves parameter records");
    rejects([&]{enable_skater_bone_drive(d,2,one,s,ops);},"Bad channel refused");
    SkaterProfile missing;rejects([&]{skater_drive_settings(missing,ops);},"Absent V4 drive attributes refused");
    // Nonzero transition endpoints expose native fmsubs versus Rust's split
    // multiply/subtract. Independent std::fma oracle; stock starts at zero and
    // therefore cannot distinguish these two operation graphs.
    bool saw_split_difference=false;std::uint32_t seed=0x71ac93u;
    for(unsigned i=0;i<256;++i){const auto next=[&](){seed=1664525u*seed+1013904223u;return 0x3e800000u|(seed&0x00ffffffu);};
        auto probe=s;probe.transition[0]=next();probe.transition[1]=next();const auto strength=next();
        SkaterBoneDriveDynamics native,split;native.mode=split.mode=5;
        enable_skater_bone_drive(native,0,strength,probe,ops);
        enable_skater_bone_drive(split,0,strength,probe,ops,DriveInterpolationPolicy::rust_reference);
        const float start=f(probe.transition[0])*f(strength);
        const float delta=std::fma(f(probe.transition[1]),f(strength),-start);
        const float expected=std::fma(delta,1.f/15.f,start)*f(0x426fffff);
        require(native.channels[0][0]==u(expected),"Native transition fmsubs follows independent fused oracle");
        saw_split_difference=saw_split_difference||native.channels[0][0]!=split.channels[0][0];
    }
    require(saw_split_difference,"Nonzero endpoints distinguish fused and split transition arithmetic");
}
void assembly(){
    const auto ops=reference_skater_spawn_candidate();auto child=identity(),ci=identity(),pi=identity();
    child[12]=u(1);child[13]=u(2);child[14]=u(3);ci[12]=u(-1);ci[13]=u(-2);ci[14]=u(-3);pi[12]=u(-4);
    const auto frame=skater_bone_drive_frames(child,ci,pi,ops);
    require(f(frame[4])==0&&f(frame[5])==0&&f(frame[6])==0,"Drive common frame meets child origin");
    require(f(frame[12])==-3&&f(frame[13])==2&&f(frame[14])==3,"Common origin expressed in parent space");
    SkaterRigPose rig;rig.source_sha256=std::string(64,'a');for(auto& p:rig.parts)p=identity();
    SkaterJointTopology top;top.source_sha256=rig.source_sha256;top.parents.fill(-1);for(unsigned i=1;i<23;++i)top.parents[i]=static_cast<int>(i+1);
    SkaterSpawn skater;for(auto& p:skater.parts){p.local_mass_frame=p.requested=identity();p.inertia={one,one,one,0,one,one,0,0,0,0};p.body[35]=4;set_part_transform(p,identity(),ops);}
    SimulationWords sim{};sim[40]=u(1.f/60.f);sim[42]=7;
    auto drives=build_skater_drives(rig,top,skater,identity(),sim,settings(),ops);
    for(const auto& t:drives.targets)require(t.body[35]==1&&t.body[31]==0&&t.body[28]==0&&t.body[43]==7,"Static targets have zero physical response and explicit cooldown");
    require(drives.target_parameters[2][2]==0&&drives.target_parameters[2][3]==2,"COM target linear response disabled");
    require(std::abs(f(drives.target_frames[2][0])-.5f)<1e-6f&&std::abs(f(drives.target_frames[2][3])-.5f)<1e-6f,"Native COM target rotated frame");
    drives.targets[0].body[8]=u(3);drives.targets[0].body[12]=u(4);auto moved=identity();moved[12]=u(2);set_skater_drive_target(drives,0,moved,ops);
    require(drives.targets[0].body[8]==u(3)&&drives.targets[0].body[12]==u(4)&&drives.targets[0].body[4]==u(2),"Target pose publication preserves rates");
    auto batch=build_skater_drive_rows(drives,skater,7,33,sim,ops,ops.vector.feature);
    require(batch.rows.size()==48&&batch.identities.size()==48,"Four targets plus 22 channel pairs");
    require(batch.rows[0].reaction_a==30&&batch.rows[0].reaction_b==33&&batch.rows[1].reaction_a==7,"Target live-body/reaction order");
    require(batch.identities[4].part==1&&batch.identities[4].channel==0&&batch.identities[5].channel==1,"Bone LOCAL then ROOT order");
    require(!batch.identities[0].spy&&batch.identities[2].spy&&batch.identities[4].spy,"Spy marks observation without suppressing rows");
    for(auto& p:skater.parts)p.body[35]=0;drives.target_frames[0][3]=u(2);
    batch=build_skater_drive_rows(drives,skater,7,33,sim,ops,ops.vector.feature);
    require(batch.rows.empty()&&std::abs(f(drives.target_frames[0][3])-1)<1e-6f,"Preparation precedes inactive-pair admission");
    skater.parts[1].body[35]=4;batch=build_skater_drive_rows(drives,skater,7,33,sim,ops,ops.vector.feature);require(batch.rows.size()==2,"Either endpoint active admits channels");
    drives.bones[0].active[0]=false;batch=build_skater_drive_rows(drives,skater,7,33,sim,ops,ops.vector.feature);require(batch.rows.size()==1,"Inactive drive channel excluded");
    std::array<PoseWords,24> pose;pose.fill(identity());
    update_skater_drives(drives,pose,true,u(.25f),ops);
    require(drives.bones[0].dynamics.mode==3&&drives.bones[5].dynamics.mode==0&&drives.bones[6].dynamics.mode==3,"Partial collision-selection mask preserves native order");
    drives.settings.enabled=false;update_skater_drives(drives,pose,false,one,ops);require(drives.bones[1].dynamics.strengths[0]==0,"Disabled owner publishes zero base strengths");
    top.parents[1]=1;rejects([&]{build_skater_drives(rig,top,skater,identity(),sim,settings(),ops);},"Cyclic drive hierarchy refused");
}
void dump(const SkaterDrives& d,unsigned stage){
    for(unsigned index=0;index<48;++index){const auto& frames=index<4?d.target_frames[index]:d.bones[(index-4)/2].frames[(index-4)%2];
        const auto& parameters=index<4?d.target_parameters[index]:d.bones[(index-4)/2].dynamics.channels[(index-4)%2];
        std::printf("SKATER_DRIVE %u %u",stage,index);for(auto w:frames)std::printf(" %08x",w);for(auto w:parameters)std::printf(" %08x",w);std::puts("");}
}
void stock(const char* profile_path,const char* rig_path,const char* topology_path,unsigned policy){
    const bool rust=policy==1;
    const auto profile=SkaterProfile::read(profile_path);const auto rig=SkaterRigPose::read(rig_path);const auto top=SkaterJointTopology::read(topology_path,profile);
    auto ops=rust?rust_policy_skater_spawn_candidate():reference_skater_spawn_candidate();
    if(policy==2)ops.vector.feature.reciprocal_sqrt_estimate=rust_policy_skater_spawn_candidate().vector.feature.reciprocal_sqrt_estimate;
    const auto s=skater_drive_settings(profile,ops);
    const auto body=build_skater_body(profile,rust?rust_policy_query_candidate():reference_query_candidate());SimulationWords sim{};sim[40]=u(1.f/60.f);
    const auto spawn=spawn_skater(profile,body,rig,identity(),sim,ops);
    auto d=build_skater_drives(rig,top,spawn,identity(),sim,s,ops);dump(d,0);
    for(unsigned i=0;i<4;++i){const auto& b=d.targets[i].body;std::printf("SKATER_TARGET %u",i);for(unsigned k=0;k<7;++k)std::printf(" %08x",b[k]);for(unsigned col=0;col<3;++col)for(unsigned k=0;k<3;++k)std::printf(" %08x",b[16+4*col+k]);std::printf(" %08x %08x\n",b[31],b[35]);}
    // Reference map_animation_parts: physical volume frame in rig coordinates,
    // not spawn/world transforms, and before per-part basis normalization.
    std::array<PoseWords,24> pose;
    // part_frame normalizes, so reconstruct the native affine product here
    // with explicit scalar FMA tree as the data producer does.
    for(unsigned i=0;i<24;++i){const auto local=physics_bone_frame(profile.bones[i],ops);for(unsigned col=0;col<4;++col)for(unsigned k=0;k<4;++k){const auto& v=ops.vector.feature.vector;
        const float x=col==3?v.fused_multiply_add(f(local[4*col]),f(rig.parts[i][k]),f(rig.parts[i][12+k])):v.multiply(f(local[4*col]),f(rig.parts[i][k]));
        pose[i][4*col+k]=u(v.fused_multiply_add(f(local[4*col+2]),f(rig.parts[i][8+k]),v.fused_multiply_add(f(local[4*col+1]),f(rig.parts[i][4+k]),x)));}}
    const auto interpolation=rust?DriveInterpolationPolicy::rust_reference:DriveInterpolationPolicy::native;
    update_skater_drives(d,pose,false,one,ops,interpolation);dump(d,1);
    update_skater_drives(d,pose,true,u(.25f),ops,interpolation);dump(d,2);
    const auto prep=ops.vector.feature;
    const auto batch=build_skater_drive_rows(d,spawn,7,33,sim,ops,prep);require(batch.rows.size()==48,"Stock four targets and 44 bone rows compile");
    for(const auto& r:batch.rows)for(unsigned k=0;k<96;++k)if(k!=3&&k!=7&&k!=19&&k!=51)require(std::isfinite(f(r.words[k])),"Finite stock drive-row data");
    for(unsigned mode=0;mode<=5;++mode){SkaterBoneDriveDynamics dynamics;dynamics.mode=mode;for(unsigned call=0;call<6;++call){const unsigned channel=call%2;enable_skater_bone_drive(dynamics,channel,u(channel?.25f:.75f),s,ops,interpolation);
        std::printf("SKATER_DYNAMICS %u %u %08x %08x",mode,call,dynamics.transition_counter,dynamics.transition_active?1u:0u);for(auto w:dynamics.channels[channel])std::printf(" %08x",w);std::puts("");}}
}
}
int main(int argc,char**argv){try{dynamics();assembly();if(argc==5&&(std::string(argv[1])=="--stock"||std::string(argv[1])=="--stock-rust"||std::string(argv[1])=="--stock-estimate"))stock(argv[2],argv[3],argv[4],std::string(argv[1])=="--stock-rust"?1u:std::string(argv[1])=="--stock-estimate"?2u:0u);else if(argc!=1)throw std::runtime_error("Usage: skater_drive_tests [--stock|--stock-rust|--stock-estimate PROFILE RIG PARENTS]");std::cout<<"PASS "<<checks<<" skater drive checks [candidate, not Xbox captures]\n";}catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
