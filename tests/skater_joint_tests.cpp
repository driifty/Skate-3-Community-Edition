#include "skate3/skater_joints.hpp"
#include <bit>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace skate3::research;
namespace {
unsigned checks{};
void require(bool b,const char* s){++checks;if(!b)throw std::runtime_error(s);}
float f(std::uint32_t w){return std::bit_cast<float>(w);}std::uint32_t u(float x){return std::bit_cast<std::uint32_t>(x);}
template<class F>void rejects(F fn,const char* s){bool threw=false;try{fn();}catch(const std::exception&){threw=true;}require(threw,s);}
constexpr std::uint32_t one=0x3f800000;
PoseWords identity(){return {one,0,0,0,0,one,0,0,0,0,one,0,0,0,0,0};}
float anchor_error(const SkaterJointRecord& j,const SkaterSpawn& spawn){
    float separation=0;
    for(unsigned k=0;k<3;++k){const auto anchor=[&](std::size_t part,unsigned offset){const auto& b=spawn.parts[part].body;
        return f(b[4+k])+f(b[16+k])*f(j.frames[offset])+f(b[20+k])*f(j.frames[offset+1])+f(b[24+k])*f(j.frames[offset+2]);};
        const float delta=anchor(j.child,4)-anchor(j.parent,12);separation+=delta*delta;}
    return std::sqrt(separation);
}
void analytic(){
    SkaterProfile p;p.bones.resize(24);p.joint_free_modes=std::array<std::uint32_t,2>{0,0};
    SkaterRigPose rig;rig.source_sha256=std::string(64,'a');SkaterJointTopology top;top.source_sha256=rig.source_sha256;top.parents.fill(-1);
    for(unsigned i=0;i<24;++i){auto& b=p.bones[i];b.words[3]=b.words[7]=b.words[15]=one;b.words[20]=u(.5f);b.words[21]=u(.25f);rig.parts[i]=identity();rig.parts[i][12]=u(static_cast<float>(i));if(i>0&&i<23)top.parents[i]=static_cast<int>(i+1);}
    for(unsigned offset:skeleton_joint_data_offsets){p.skeleton_joints[offset/4+1]=u(2);p.skeleton_joints[offset/4+2]=u(3);}
    p.skeleton[4]=u(.1f);p.skeleton[5]=u(.2f);p.skeleton[6]=u(.3f);p.skeleton[7]=one;p.skeleton[28]=u(.5f);p.skeleton[34]=u(.25f);
    const auto ops=reference_skater_spawn_candidate();auto joints=build_skater_joints(p,rig,top,ops);
    for(unsigned i=0;i<22;++i){const auto& j=joints[i];
        require(j.child==i+1&&j.parent==i+2,"Native child-order topology");
        require(std::abs(f(j.frames[3])-1)<1e-5f&&std::abs(f(j.frames[11])-1)<1e-5f,"Identity joint frames");
        require(std::abs(f(j.frames[12])+1.f)<1e-5f,"Parent anchor derived from actual rig displacement");
        require(j.frames[19]==one,"Identity linear frame");
        require(f(j.parameters[10])==.5f&&f(j.parameters[11])==1.5f,"Normal swing/twist authored scalars");
        require(j.parameters[14]==1&&j.parameters[15]==1,"Limited mode selectors");
        require(std::abs(f(rig.parts[j.parent][12])+f(j.frames[12])-f(rig.parts[j.child][12]))<1e-5f,"Independent rigid-rig anchors coincide in world space");
    }
    require(std::abs(f(joints[0].parameters[4])-6.f)<1e-5f&&std::abs(f(joints[0].parameters[8])-30.f)<1e-5f,"Native displacement-to-velocity conversion");
    p.skeleton_joints[skeleton_joint_data_offsets[0]/4]=0x01000000;(*p.joint_free_modes)[0]=0x01000000;
    joints=build_skater_joints(p,rig,top,ops);
    require(joints[0].parameters[14]==4&&joints[0].parameters[15]==2,"Ball mode frees both axes");
    require(joints[1].parameters[14]==4&&joints[1].parameters[15]==1,"Explicit swing-free leaves twist selector");
    p.bones[1].words[21]=0x7fc00000;p.bones[1].words[20]=u(-1);
    set_skater_normal_joint_limits(joints,p,ops);
    require(joints[0].parameters[10]==0x3c23d70a&&joints[0].parameters[11]==0x3c23d70a,"Native fsel floors unordered and negative limits");
    require(joints[0].parameters[14]==4&&joints[0].parameters[15]==2,"Normal limits preserve ball/free modes");
    SkaterSpawn s;SimulationWords context{};context[40]=u(1.f/60.f);
    require(build_skater_joint_rows(joints,s,7,context,ops.vector).empty(),"Inactive joints excluded");
    s.parts[23].body[35]=4;const auto rows=build_skater_joint_rows(joints,s,7,context,ops.vector);
    require(rows.size()==1&&rows[0].reaction_a==29&&rows[0].reaction_b==30,"One active endpoint admits joint and maps shared reactions");
    auto bad=top;bad.parents[1]=99;rejects([&]{build_skater_joints(p,rig,bad,ops);},"Invalid parent refused");
    bad=top;bad.parents[2]=1;rejects([&]{build_skater_joints(p,rig,bad,ops);},"Cyclic hierarchy refused");
    bad=top;bad.source_sha256=std::string(64,'b');rejects([&]{build_skater_joints(p,rig,bad,ops);},"Mismatched bank provenance refused");
    p.joint_free_modes.reset();rejects([&]{build_skater_joints(p,rig,top,ops);},"Missing runtime free modes refused");
}
void stock(const char* profile,const char* rig_path,const char* topology_path,unsigned policy){
    const bool rust=policy==1;
    const auto p=SkaterProfile::read(profile);const auto rig=SkaterRigPose::read(rig_path);const auto top=SkaterJointTopology::read(topology_path,p);
    auto ops=rust?rust_policy_skater_spawn_candidate():reference_skater_spawn_candidate();
    if(policy==2)ops.vector.feature.reciprocal_sqrt_estimate=rust_policy_skater_spawn_candidate().vector.feature.reciprocal_sqrt_estimate;
    const auto joints=build_skater_joints(p,rig,top,ops);
    SimulationWords sim{};sim[40]=u(1.f/60.f);
    const auto body=build_skater_body(p,rust?rust_policy_query_candidate():reference_query_candidate());
    const auto spawn=spawn_skater(p,body,rig,identity(),sim,ops);
    const auto rows=build_skater_joint_rows(joints,spawn,7,sim,ops.vector);require(rows.size()==22,"All 22 stock joints compile through existing builder");
    float max_anchor_separation=0;
    for(unsigned i=0;i<22;++i){const auto& j=joints[i];
        require(j.child==i+1,"Stock native ascending physical-child order");
        require(j.parameters[10]>=0x3c23d70a&&j.parameters[11]>=0x3c23d70a,"Stock normal angular limits present");
        max_anchor_separation=std::max(max_anchor_separation,anchor_error(j,spawn));
        for(unsigned k=0;k<96;++k)if(k!=3&&k!=7&&k!=19&&k!=51)require(std::isfinite(f(rows[i].words[k])),"Finite stock compiled joint row");
        std::printf("SKATER_JOINT %u %zu %zu",i,j.parent,j.child);for(auto w:j.parameters)std::printf(" %08x",w);for(auto w:j.frames)std::printf(" %08x",w);std::puts("");
    }
    // Observation, not a manufactured tolerance: exported raw RIG_TPOSE has
    // nonunit scale, InitJoints uses transpose inverse, Reset orthonormalizes.
    std::printf("STOCK_ANCHOR_MAX %.9g metres [reference-decoder initial rig; unresolved initial-pose ownership]\n",max_anchor_separation);
    // Diagnostic changed INPUT, not a correction to stock construction: prove
    // rigid initial bones satisfy the geometric invariant. Native ownership of
    // this normalization is not assumed, and private stock rig is unchanged.
    auto rigid=rig;for(auto& part:rigid.parts)part=part_frame(identity(),part,ops);
    const auto rigid_joints=build_skater_joints(p,rigid,top,ops);
    const auto rigid_spawn=spawn_skater(p,body,rigid,identity(),sim,ops);float rigid_error=0;
    for(const auto& j:rigid_joints)rigid_error=std::max(rigid_error,anchor_error(j,rigid_spawn));
    std::printf("RIGID_INPUT_ANCHOR_MAX %.9g metres [diagnostic input only]\n",rigid_error);
    require(rigid_error<1.e-5f,"Stock topology/frames meet with explicitly rigid diagnostic input");
}
}
int main(int argc,char**argv){try{analytic();if(argc==5&&(std::string(argv[1])=="--stock"||std::string(argv[1])=="--stock-rust"||std::string(argv[1])=="--stock-estimate"))stock(argv[2],argv[3],argv[4],std::string(argv[1])=="--stock-rust"?1u:std::string(argv[1])=="--stock-estimate"?2u:0u);else if(argc!=1)throw std::runtime_error("Usage: skater_joint_tests [--stock|--stock-rust|--stock-estimate PROFILE RIG PARENTS]");std::cout<<"PASS "<<checks<<" skater joint checks [candidate; not Xbox captures]\n";}catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
