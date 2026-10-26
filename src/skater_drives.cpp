#include "skate3/skater_drives.hpp"
#include "skater_frames.hpp"
#include <stdexcept>

namespace skate3::research {
namespace {
using namespace vmx;using namespace skater_frames;
constexpr std::uint32_t frequency=0x426fffff,frequency_squared=0x4560fffe;
constexpr std::uint32_t hard_velocity=0x4415ffff,hard_strength=0x470c9fff;
constexpr std::array<std::size_t,4> target_parts{23,0,24,25};
PoseWords identity(){return {one,0,0,0,0,one,0,0,0,0,one,0,0,0,0,0};}
using Params=std::array<std::uint32_t,4>;
Params hard(std::uint32_t velocity,std::uint32_t force){return {velocity,0,force,2};}
Params soft(std::uint32_t spring,std::uint32_t damping,std::uint32_t force){return {spring,damping,force,1};}
void channels(std::array<std::uint32_t,8>& out,Params linear,Params angular){
    std::copy(linear.begin(),linear.end(),out.begin());std::copy(angular.begin(),angular.end(),out.begin()+4);
}
listing::Machine machine(const SkaterSpawnOps& ops){
    const auto& o=ops.vector.feature;
    if(!o.vector.multiply||!o.vector.add||!o.vector.fused_multiply_add||!o.negative_multiply_subtract||
       !o.dot3||!o.reciprocal_sqrt_estimate||!o.scalar.multiply||!o.scalar.add||!o.scalar.fused_multiply_add||!o.scalar_divide||!ops.dot4)
        throw std::invalid_argument("Incomplete skater drive numerical backend");
    return listing::Machine{ops.vector};
}
// 825C5710..57B0: Z/Y/X, project against ORIGINAL current input axis;
// vsub(v,vmul(...)), not a fused residual. No degenerate repair.
PoseWords normalize_rotation(const PoseWords& input,const SkaterSpawnOps& ops){
    const auto m=machine(ops);const Ops v{ops.vector.feature};auto out=input;
    for(int axis=2;axis>=0;--axis){auto residual=row(input,static_cast<unsigned>(axis));
        for(int prior=2;prior>axis;--prior){const auto basis=row(out,static_cast<unsigned>(prior));
            residual=m.sub(residual,m.mul(basis,m.dot3(basis,row(input,static_cast<unsigned>(axis)))));}
        put(out,static_cast<unsigned>(axis),v.scaled(residual,v.rsqrt(v.dot(residual,residual),2)));
    }
    return out;
}
void normalize_frames(SkaterDriveFrames& frames,const SkaterSpawnOps& ops,const FeatureOps& preparation){
    if(!preparation.reciprocal_sqrt_estimate||!preparation.vector.multiply||!preparation.vector.fused_multiply_add||!preparation.negative_multiply_subtract)
        throw std::invalid_argument("Incomplete drive frame preparation backend");
    const Ops v{preparation};
    for(unsigned n:{0u,8u}){V q;std::copy_n(frames.begin()+n,4,q.begin());q=v.scaled(q,v.rsqrt(ops.dot4(q,q),2));std::copy(q.begin(),q.end(),frames.begin()+n);}
}
}
SkaterDriveSettings skater_drive_settings(const SkaterProfile& p,const SkaterSpawnOps& ops){
    if(!p.drive_attributes)throw std::invalid_argument("Skater drives require explicit S3SKEL04 attributes");
    const auto m=machine(ops);const auto& a=*p.drive_attributes;SkaterDriveSettings s;
    s.animation={p.animation_drives_local,p.animation_drives_root};std::copy_n(a.begin()+1,4,s.soft.begin());
    std::copy_n(a.begin()+5,12,s.transition.begin());s.transition_calls=a[17];s.enabled=(a[18]>>24)!=0;s.strength={a[19],a[20]};
    for(unsigned part=1;part<24;++part){const auto offset=skeleton_drive_data_offsets[part-1]/4;
        for(unsigned channel=0;channel<2;++channel)s.collision_strength[part][channel]=m.fmuls(p.skeleton_drives[offset+5+channel],a[0]);}
    return s;
}
void enable_skater_bone_drive(SkaterBoneDriveDynamics& d,unsigned channel,std::uint32_t strength,const SkaterDriveSettings& s,const SkaterSpawnOps& ops,DriveInterpolationPolicy policy){
    if(channel>=2)throw std::out_of_range("Bone drive channel");
    if(d.mode>5)return; // 82BECCE4/E8, no state writes
    const auto m=machine(ops);const auto& a=s.animation[channel];
    if(d.mode!=5)d.transition_active=false;
    Params linear,angular;
    switch(d.mode){
    case 0:angular=hard(m.fmuls(a[3],frequency),m.fmuls(a[2],frequency_squared));linear=hard(m.fmuls(a[1],frequency),m.fmuls(a[0],frequency_squared));break;
    case 1:linear=angular=hard(hard_velocity,hard_strength);break;
    case 2:angular=hard(m.fmuls(a[3],frequency),m.fmuls(a[2],frequency_squared));linear=hard(0,0);break;
    case 3:angular=soft(m.fmuls(s.soft[0],strength),0x43480000,m.fmuls(m.fmuls(s.soft[1],strength),frequency_squared));linear=soft(0,0,0);break;
    case 4:
        angular=soft(m.fmuls(s.soft[2],strength),0x43480000,m.fmuls(m.fmuls(strength,s.soft[3]),frequency_squared));
        linear=f(strength)<=.5f?soft(0,0,0):soft(m.fmuls(m.fmuls(s.soft[2],strength),half),0x43480000,m.fmuls(m.fmuls(strength,s.soft[3]),frequency_squared));break;
    case 5:{
        if(!d.transition_active){d.transition_active=true;d.transition_counter=one;}
        else if(policy==DriveInterpolationPolicy::native?!(f(d.transition_counter)>=f(s.transition_calls)):f(d.transition_counter)<f(s.transition_calls))
            d.transition_counter=m.fadds(d.transition_counter,one);
        const auto& t=s.transition;
        // 82BED074..D8: mul endpoints, fused fmsubs difference, then fmadds
        // interpolation. Counter is shared across channels and counts calls.
        const auto as0=m.fmuls(t[6],strength),af0=m.fmuls(t[8],strength),ls0=m.fmuls(t[0],strength),lf0=m.fmuls(t[2],strength);
        const auto progress=m.fdivs(d.transition_counter,s.transition_calls);
        const auto difference=[&](auto endpoint,auto start){return policy==DriveInterpolationPolicy::native?m.fmadds(endpoint,strength,m.fneg(start)):m.fsubs(m.fmuls(endpoint,strength),start);};
        const auto asd=difference(t[7],as0),afd=difference(t[9],af0),lsd=difference(t[1],ls0),lfd=difference(t[3],lf0);
        const auto ld=m.fsubs(t[5],t[4]),ad=m.fsubs(t[11],t[10]);
        const auto as=m.fmadds(asd,progress,as0),af=m.fmadds(afd,progress,af0),ls=m.fmadds(lsd,progress,ls0),lf=m.fmadds(lfd,progress,lf0);
        const auto damping_l=m.fmadds(ld,progress,t[4]),damping_a=m.fmadds(ad,progress,t[10]);
        const auto nonnegative=[&](auto x){return m.fsel(x,x,0);};
        angular={m.fmuls(nonnegative(as),frequency),nonnegative(damping_a),m.fmuls(nonnegative(af),frequency_squared),2};
        linear={m.fmuls(nonnegative(ls),frequency),nonnegative(damping_l),m.fmuls(nonnegative(lf),frequency_squared),2};break;
    }
    default:throw std::logic_error("Unreachable bone drive mode");
    }
    channels(d.channels[channel],linear,angular);
}
SkaterDriveFrames skater_bone_drive_frames(const PoseWords& child,const PoseWords& ci,const PoseWords& pi,const SkaterSpawnOps& ops){
    const auto m=machine(ops);const Ops v{ops.vector.feature};auto common=identity();put(common,3,row(child,3));
    const auto c=compose(m,ci,common),p=compose(m,pi,common);const auto cq=quaternion(c,v),pq=quaternion(p,v);
    SkaterDriveFrames out{};std::copy(cq.begin(),cq.end(),out.begin());std::copy_n(c.begin()+12,3,out.begin()+4);
    std::copy(pq.begin(),pq.end(),out.begin()+8);std::copy_n(p.begin()+12,3,out.begin()+12);return out;
}
void set_skater_drive_target(SkaterDrives& d,unsigned target,const PoseWords& pose,const SkaterSpawnOps& ops){
    if(target>=4)throw std::out_of_range("Skater drive target");set_part_transform(d.targets[target],pose,ops);
}
SkaterDrives build_skater_drives(const SkaterRigPose& rig,const SkaterJointTopology& topology,const SkaterSpawn& spawn,const PoseWords& spawn_frame,const SimulationWords& simulation,const SkaterDriveSettings& settings,const SkaterSpawnOps& ops){
    if(topology.source_sha256!=rig.source_sha256||topology.parents[0]!=-1||topology.parents[23]!=-1)throw std::invalid_argument("Invalid skater drive topology/provenance");
    for(unsigned child=1;child<23;++child){int p=static_cast<int>(child);unsigned depth=0;
        if(topology.parents[child]<0)throw std::invalid_argument("Missing skater drive parent");
        while(p!=-1){if(p<0||p>=24||depth++>=24)throw std::invalid_argument("Invalid/cyclic skater drive hierarchy");p=topology.parents[static_cast<unsigned>(p)];}}
    const auto m=machine(ops);SkaterDrives out;out.settings=settings;std::array<PoseWords,24> inverses;
    for(unsigned i=0;i<24;++i)inverses[i]=inverse(m,rig.parts[i]);
    for(unsigned part=1;part<23;++part){auto& bone=out.bones[part-1];bone.parent={static_cast<std::size_t>(topology.parents[part]),23};
        for(unsigned channel=0;channel<2;++channel){bone.frames[channel]=skater_bone_drive_frames(rig.parts[part],inverses[part],inverses[bone.parent[channel]],ops);
            bone.dynamics.mode=channel==0?2u:0u;enable_skater_bone_drive(bone.dynamics,channel,one,settings,ops);}}
    for(unsigned i=0;i<4;++i){auto& target=out.targets[i];target.local_mass_frame=identity();target.body[7]=i;target.body[35]=1;
        // Explicit static target representation: zero inverse response/rates;
        // cooldown comes from the shared simulation, not gravity.
        target.body[43]=simulation[42];set_part_transform(target,identity(),ops);
        out.target_frames[i][3]=out.target_frames[i][11]=one;
        if(i>=2){const PoseWords extra{0,one,0,0,0,0,one,0,one,0,0,0,0,0,0,0};const auto q=quaternion(extra,Ops{ops.vector.feature});std::copy(q.begin(),q.end(),out.target_frames[i].begin());}
        const auto strong=hard(hard_velocity,hard_strength),root=hard(frequency,hard_strength);
        channels(out.target_parameters[i],i==0?strong:i==1?root:hard(0,0),i==1?root:strong);
    }
    set_skater_drive_target(out,0,normalize_rotation(spawn.parts[23].requested,ops),ops);
    set_skater_drive_target(out,1,normalize_rotation(spawn_frame,ops),ops);
    return out;
}
void update_skater_drives(SkaterDrives& d,const std::array<PoseWords,24>& pose,bool partial,std::uint32_t collision_weight,const SkaterSpawnOps& ops,DriveInterpolationPolicy policy){
    const auto m=machine(ops);std::array<PoseWords,24> inv;
    for(unsigned i=0;i<24;++i)inv[i]=inverse(m,pose[i]);
    const auto strong=hard(hard_velocity,hard_strength);std::copy(strong.begin(),strong.end(),d.target_parameters[0].begin());
    for(unsigned part=1;part<23;++part){auto& b=d.bones[part-1];const bool selected=!partial||(part<=5||(part>=7&&part<=9));
        if(!(f(collision_weight)>=1.f)&&selected){b.dynamics.mode=3;
            for(unsigned channel=0;channel<2;++channel){const auto c=d.settings.collision_strength[part][channel];b.dynamics.strengths[channel]=m.fmuls(m.fmadds(m.fsubs(one,c),collision_weight,c),d.settings.strength[channel]);}}
        else{b.dynamics.mode=0;b.dynamics.strengths=d.settings.enabled?d.settings.strength:std::array<std::uint32_t,2>{0,0};}
        for(unsigned channel=0;channel<2;++channel)if(b.active[channel]){
            if(b.parent[channel]>=24)throw std::invalid_argument("Drive parent outside physical pose");
            b.frames[channel]=skater_bone_drive_frames(pose[part],inv[part],inv[b.parent[channel]],ops);
            enable_skater_bone_drive(b.dynamics,channel,b.dynamics.strengths[channel],d.settings,ops,policy);}
    }
}
SkaterDriveBatch build_skater_drive_rows(SkaterDrives& d,const SkaterSpawn& skater,std::size_t base,std::size_t target_base,const SimulationWords& simulation,const SkaterSpawnOps& ops,const FeatureOps& preparation){
    SkaterDriveBatch out;out.rows.reserve(48);out.identities.reserve(48);
    const auto append=[&](SkaterDriveFrames& frames,const auto& parameters,const BodyWords& a,const BodyWords& b,std::size_t ia,std::size_t ib,SkaterDriveBatch::Identity id){
        normalize_frames(frames,ops,preparation);
        if(!((a[35]|b[35])&4))return;
        DriveBuildInputs in;in.frames=frames;in.parameters=parameters;in.body_a=a;in.body_b=b;in.context=simulation;
        out.rows.push_back({build_drive_row_candidate(in,ops.vector),ia,ib});out.identities.push_back(id);
    };
    for(unsigned i=0;i<4;++i)append(d.target_frames[i],d.target_parameters[i],skater.parts[target_parts[i]].body,d.targets[i].body,base+target_parts[i],target_base+i,{true,i,0,i>=2});
    for(unsigned part=1;part<23;++part){auto& b=d.bones[part-1];for(unsigned channel=0;channel<2;++channel)if(b.active[channel]){
        if(b.parent[channel]>=skater.parts.size())throw std::invalid_argument("Drive parent outside assembly");
        append(b.frames[channel],b.dynamics.channels[channel],skater.parts[part].body,skater.parts[b.parent[channel]].body,base+part,base+b.parent[channel],{false,part,channel,true});}}
    return out;
}
}
