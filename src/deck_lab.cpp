#include "skate3/deck_lab.hpp"
#include "skate3/body_update.hpp"
#include "skate3/joint_builder.hpp"
#include "feature_vmx.hpp"
#include <fstream>
#include <cmath>
#include <limits>
namespace skate3::research {
namespace {
using namespace vmx;
V load(const auto& a,std::size_t n){return {a[n],a[n+1],a[n+2],a[n+3]};}
void store(auto& a,std::size_t n,V v){std::copy(v.begin(),v.end(),a.begin()+n);}
Vec3 xyz(V v){return {f(v[0]),f(v[1]),f(v[2])};}
V vec(Vec3 v,float w=0){return {u(v.x),u(v.y),u(v.z),u(w)};}
}
DeckProfile read_deck_profile(const std::filesystem::path& path){
    std::ifstream in(path,std::ios::binary);char magic[8];in.read(magic,8);
    const bool motion=std::string_view(magic,8)=="S3DECK04";
    const bool jump=motion||std::string_view(magic,8)=="S3DECK03";
    const bool board=jump||std::string_view(magic,8)=="S3DECK02";
    if(!board&&std::string_view(magic,8)!="S3DECK01")throw std::runtime_error("Bad deck profile header");
    auto word=[&](){std::array<unsigned char,4> b{};if(!in.read(reinterpret_cast<char*>(b.data()),4))throw std::runtime_error("Truncated deck profile");return std::uint32_t(b[0])|(std::uint32_t(b[1])<<8)|(std::uint32_t(b[2])<<16)|(std::uint32_t(b[3])<<24);};
    DeckProfile p;for(auto& w:p.inertia)w=word();for(auto& w:p.simulation)w=word();
    p.material={word(),word(),word()};const auto n=word();if(!n||n>128)throw std::runtime_error("Bad deck child count");
    for(unsigned j=0;j<n;++j){DeckChildInput c;c.enabled=word()!=0;for(auto& w:c.local.words)w=word();if(c.local.type()<GpType::sphere||c.local.type()>GpType::box)throw std::runtime_error("Unsupported deck child");p.children.push_back(c);}
    p.padding=word();p.maximum_separation=word();p.normal_threshold=word();p.bend=word();p.epsilon=word();p.face_tolerance=word();p.edgeless_tolerance=word();p.world_material={word(),word(),word()};p.iterations=word();
    if(board){BoardSettingsWords w;for(auto& x:w)x=word();p.board=unpack_board_settings(w);}
    if(jump){BoardJumpData d;for(auto& x:d.physics_jump)x=word();for(auto& m:d.modes)for(auto& x:m)x=word();
        if(motion){std::array<std::uint32_t,490> a{};for(auto& x:a)x=word();d.anim_motion_jumping=a;}p.jump=d;}
    if(in.peek()!=std::char_traits<char>::eof()||p.iterations==0||p.iterations>1024||!(f(p.simulation[40])>0)||!std::isfinite(f(p.simulation[40])))throw std::runtime_error("Bad deck profile settings");
    return p;
}
DeckLab::DeckLab(DeckProfile p):profile_(std::move(p)){
    if(profile_.board){board_=build_board_records(*profile_.board,reference_board_record_candidate());body_count_=7;deck_index_=6;
#if !defined(SKATE3_HAS_JOINT_BUILDER) || !defined(SKATE3_HAS_DRIVE_BUILDER)
        throw std::runtime_error("Full board requires regenerated private joint and drive builders; reconfigure CMake");
#endif
#if defined(SKATE3_HAS_HOOK_DRIVE)
        hook_=HookState{create_hook_drive(reference_joint_build_candidate()),{}};
#endif
    }
    reset({});
}
float DeckLab::timestep()const{return f(profile_.simulation[40]);}
float DeckLab::update_frequency()const{return f(profile_.simulation[0xA4/4]);}
float DeckLab::total_body_mass()const{
    float even=0.f,odd=0.f;std::size_t i=0;
    for(;i+1<body_count_;i+=2){even=1.f/f(inertias_[i][4])+even;odd=1.f/f(inertias_[i+1][4])+odd;}
    const float paired=odd+even;
    return paired+(i<body_count_?1.f/f(inertias_[i][4]):0.f);
}
void accumulate_world_force(BodyWords& body,std::uint32_t inverse_mass_word,Vec3 force,Vec3 point){
    // skate-core point_force.rs accumulate_point_force with an identity basis
    // (grind/board.rs apply_to_deck): scalar force adds, the identity basis
    // product of the arm (multiply, then two fused adds), the native torque
    // cross, the world inverse inertia unpacked from the packed full/split
    // words 28/32 (rigid_body.rs unpack_world_inverse_inertia).
    const float inverse_mass=f(inverse_mass_word);
    body[36]=u(f(body[36])+force.x*inverse_mass);
    body[37]=u(f(body[37])+force.y*inverse_mass);
    body[38]=u(f(body[38])+force.z*inverse_mass);
    const float raw[3]{point.x-f(body[4]),point.y-f(body[5]),point.z-f(body[6])};
    constexpr float identity[3][3]{{1.f,0.f,0.f},{0.f,1.f,0.f},{0.f,0.f,1.f}};
    float arm[3];
    for(unsigned i=0;i<3;++i)arm[i]=std::fma(identity[2][i],raw[2],std::fma(identity[1][i],raw[1],identity[0][i]*raw[0]));
    const float torque[3]{std::fma(-arm[2],force.y,arm[1]*force.z),std::fma(-arm[0],force.z,arm[2]*force.x),std::fma(-arm[1],force.x,arm[0]*force.y)};
    const float full[3]{f(body[28]),f(body[29]),f(body[30])},split[3]{f(body[32]),f(body[33]),f(body[34])};
    const float columns[3][3]{{full[0],full[1],full[2]},{full[1],split[1],split[2]},{full[2],split[2],split[0]}};
    for(unsigned i=0;i<3;++i){
        const float lane=std::fma(columns[2][i],torque[2],std::fma(columns[1][i],torque[1],columns[0][i]*torque[0]));
        body[40+i]=u(f(body[40+i])+lane);
    }
    body[43]=0; // cool_down
}
void DeckLab::add_deck_world_force(Vec3 force,Vec3 point){accumulate_world_force(bodies_[deck_index_],inertias_[deck_index_][4],force,point);}
void DeckLab::set_angular_drag(std::size_t index,float drag){if(index>=body_count_)throw std::out_of_range("Board body");inertias_[index][9]=u(drag);}
float DeckLab::angular_drag(std::size_t index)const{if(index>=body_count_)throw std::out_of_range("Board body");return f(inertias_[index][9]);}
#if defined(SKATE3_HAS_SKATER_DRIVES)
void DeckLab::attach_skater(SkaterAssembly skater){
    if(!full_board()||!hook_)throw std::logic_error("Shared skater solve requires seven-body board and hook target");
    skater_=std::move(skater);
}
#endif
void DeckLab::reset(Vec3 position,Vec3 velocity,Vec3 angular){
    for(auto& body:bodies_)body.fill(0);
    for(std::size_t i=0;i<body_count_;++i){auto& body=bodies_[i];inertias_[i]=i==deck_index_?profile_.inertia:board_->parts[i].inertia;
        const auto pose=board_?board_->parts[i].pose:BoardPose{V{one,0,0,0},V{0,one,0,0},V{0,0,one,0},V{}};
        store(body,0,board_?board_->parts[i].orientation:V{0,0,0,one});
        const Ops op{reference_feature_candidate()};store(body,4,op.vadd(vec(position),pose[3]));body[7]=static_cast<std::uint32_t>(i);
        store(body,8,vec(velocity));store(body,12,vec(angular));for(unsigned j=0;j<3;++j)store(body,16+4*j,pose[j]);
        body[31]=inertias_[i][4];body[35]=4;store(body,36,load(profile_.simulation,36));
        rotation_inertia(body,inertias_[i],V{},reference_rotation_candidate());
    }
    if(hook_){ // static target body at the board root (Rust set_board_transform), state 1
        auto& h=hook_->body;h.fill(0);h[3]=one;store(h,4,vec(position));h[7]=static_cast<std::uint32_t>(body_count_);
        h[16]=h[21]=h[26]=one;h[35]=static_body_state;
        hook_->drive=create_hook_drive(reference_joint_build_candidate());}
#if defined(SKATE3_HAS_SKATER_DRIVES)
    if(skater_){PoseWords pose{one,0,0,0,0,one,0,0,0,0,one,0,u(position.x),u(position.y),u(position.z),0};skater_->reset(pose,profile_.simulation);}
#endif
    truck_targets_={0,0};ticks_=contacts_=0;last_contacts_.clear();last_solve_={};
}
void DeckLab::add_velocity(Vec3 d){
    for(std::size_t i=0;i<body_count_;++i){auto& body=bodies_[i];body[8]=u(f(body[8])+d.x);body[9]=u(f(body[9])+d.y);body[10]=u(f(body[10])+d.z);}
}
void DeckLab::set_linear_velocity(Vec3 v){
    for(std::size_t i=0;i<body_count_;++i){auto& body=bodies_[i];body[8]=u(v.x);body[9]=u(v.y);body[10]=u(v.z);}
}
namespace {
std::vector<GpInstance> transform_children(std::span<const DeckChildInput> children,const BodyWords& body,std::uint32_t normal_threshold){
    const auto q=reference_query_candidate();const Ops o{q.feature};
    const auto transform=[&](V p,bool point){const auto r=load(body,16),s=load(body,20),t=load(body,24);const auto x=point?o.vmadd(r,splat(p[0]),load(body,4)):o.scaled(r,p[0]);return o.vmadd(t,splat(p[2]),o.vmadd(s,splat(p[1]),x));};
    std::vector<GpInstance> result;
    for(const auto& child:children){if(!child.enabled)continue;auto gp=child.local;
        if(gp.type()==GpType::triangle){const auto local=gp_triangle_view(gp);std::array<V,3> points;for(unsigned j=0;j<3;++j){points[j]=transform(local.vertices[j],true);points[j][3]=one;}
            TriangleVolumeEdges e{local.flags|2,local.edge_cosines};auto tri=build_gp_triangle(points,e,local.fatness,normal_threshold,q.feature);tri.normal=transform(local.normal,false);gp=triangle_gp_instance(tri,gp.words[33]);
        }else{auto p=transform(load(gp.words,0),true);p[3]=one;store(gp.words,0,p);
            if(gp.type()==GpType::capsule){const std::array<V,4> matrix{load(body,16),load(body,20),load(body,24),load(body,4)};
                capsule_gp_instance(load(child.local.words,0),load(child.local.words,16),gp.words[28],gp.fatness(),gp.words[37],gp.words[33],&matrix,gp,q);}
            if(gp.type()==GpType::box)for(unsigned j=0;j<3;++j){const auto a=transform(load(child.local.words,4+4*j),false);store(gp.words,4+4*j,a);store(gp.words,16+4*j,a);}}
        result.push_back(gp);
    }return result;
}
}
std::vector<GpInstance> DeckLab::volumes()const{
    std::vector<GpInstance> result;
    for(std::size_t i=0;i<body_count_;++i){
        if(i==deck_index_){auto children=transform_children(profile_.children,bodies_[i],profile_.normal_threshold);result.insert(result.end(),children.begin(),children.end());}
        else{const DeckChildInput input{board_->parts[i].enabled,board_->parts[i].local_volume};auto children=transform_children(std::span(&input,1),bodies_[i],profile_.normal_threshold);result.insert(result.end(),children.begin(),children.end());}
    }return result;
}
std::vector<std::size_t> DeckLab::volume_bodies()const{
    std::vector<std::size_t> bindings;
    for(std::size_t i=0;i<body_count_;++i){if(i==deck_index_){for(const auto& c:profile_.children)if(c.enabled)bindings.push_back(i);}else if(board_->parts[i].enabled)bindings.push_back(i);}
    return bindings;
}
void DeckLab::tick(const CollisionWorld& world){
    const auto q=reference_query_candidate();const Ops o{q.feature};const auto gps=volumes();
    const auto bindings=volume_bodies();
    if(bindings.size()!=gps.size())throw std::logic_error("Volume/body binding mismatch");
    std::size_t volume_index=0;
    std::vector<WorldMovingVolume> moving;float inf=std::numeric_limits<float>::infinity();Vec3 low{inf,inf,inf},high{-inf,-inf,-inf};
    for(const auto& gp:gps){WorldMovingVolume v;v.gp=gp;v.native_type=static_cast<std::uint32_t>(gp.type());v.group=4;v.eligible=1;v.body=bindings.at(volume_index++);v.material=v.body==deck_index_?profile_.material:board_->parts[v.body].material;v.padding=profile_.padding;
        if(grind_materials_)v.material=ContactMaterialWords{0,0,0}; // 82C090C0 grind triplet: zero friction / restitution
        for(unsigned k=0;k<3;++k){V axis{};axis[k]=one;const auto bounds=project_gp(gp,axis,true,q);const auto margin=o.add(gp.fatness(),profile_.maximum_separation);
            v.query_box.minimum[k]=o.sub(bounds.min[0],margin);v.query_box.maximum[k]=o.add(bounds.max[0],margin);}
        const auto a=xyz(v.query_box.minimum),b=xyz(v.query_box.maximum);low={std::min(low.x,a.x),std::min(low.y,a.y),std::min(low.z,a.z)};high={std::max(high.x,b.x),std::max(high.y,b.y),std::max(high.z,b.z)};moving.push_back(v);
    }
    std::vector<WorldTriangleInput> triangles;for(const auto index:world.query_bounds(low,high)){const auto& t=world.asset().triangles[index];triangles.push_back({triangle_gp_instance(build_world_gp_triangle(t,profile_.normal_threshold,q.feature),index),t.surface});}
    std::vector<ContactBodyInput> inputs;for(std::size_t i=0;i<body_count_;++i)inputs.push_back({bodies_[i],static_cast<std::uint32_t>(i)});
    const auto actor_base=body_count_+(hook_?1:0);
    std::size_t target_base=actor_base,world_index=actor_base;
#if defined(SKATE3_HAS_SKATER_DRIVES)
    if(skater_){
        if(hook_)inputs.push_back({hook_->body,static_cast<std::uint32_t>(body_count_)});
        for(unsigned i=0;i<26;++i){auto& b=skater_->state.parts[i].body;b[7]=static_cast<std::uint32_t>(actor_base+i);inputs.push_back({b,b[7]});}
        target_base=actor_base+26;world_index=target_base+4;
        for(unsigned i=0;i<4;++i)skater_->drives.targets[i].body[7]=static_cast<std::uint32_t>(target_base+i);
    }
#else
    (void)target_base;
#endif
    const auto world_reaction=static_cast<std::uint32_t>(world_index); // static targets precede world
    WorldDispatchSettings settings;settings.world_body.contact_id=world_reaction;settings.world_body.words[7]=world_reaction;settings.world_body.words[35]=1;settings.world_material=profile_.world_material;settings.maximum_separating_distance=profile_.maximum_separation;settings.normal_threshold=profile_.normal_threshold;
    settings.fixup={profile_.bend,profile_.epsilon,false,profile_.face_tolerance,profile_.edgeless_tolerance};
    TempContactBuffer buffer;buffer.capacity=std::numeric_limits<std::uint32_t>::max();buffer.distance_squared_threshold=u(-1.f);buffer.allow_flush=1;buffer.deferred_reduction=1;
    std::vector<ContactConstraint> constraints;last_contacts_.clear();
    const ContactSink sink=[&](std::span<const UncompiledContact> records){for(const auto& c:records){last_contacts_.push_back({xyz(load(c.words,0)),xyz(load(c.words,4)),xyz(load(c.words,8)),c.words[3],c.words[7]});ContactConstraint out;out.reaction_a=c.words[27];out.reaction_b=c.words[31];if(!build_contact_candidate(c,profile_.simulation[40],out.words,reference_contact_build_candidate()))throw std::runtime_error("Contact builder rejected deck contact");constraints.push_back(out);}};
    // Ground worker 8277C5D8 walks the 6032-byte body records before dispatching
    // their triangle/volume tables. Retain body order; each dispatch remains
    // triangle-major, then original child order within that body.
    for(std::size_t i=0;i<body_count_;++i){std::vector<WorldMovingVolume> body_volumes;
        for(const auto& volume:moving)if(volume.body==i)body_volumes.push_back(volume);
        const auto dispatch=dispatch_world_triangles_candidate(triangles,body_volumes,inputs,settings,buffer,sink,q);
        if(dispatch.buffer_exhausted)throw std::runtime_error("Board contact buffer exhausted");}
    buffer.flush(sink,q.feature);
#if defined(SKATE3_HAS_SKATER_DRIVES)
    if(skater_){
        const auto actor_gps=skater_->volumes();
        auto actor_settings=settings;actor_settings.fixup.edge_cos_bend_normal_threshold=u(-1.f); //82BE5094
        TempContactBuffer actor_buffer;actor_buffer.capacity=std::numeric_limits<std::uint32_t>::max();actor_buffer.distance_squared_threshold=u(-1.f);actor_buffer.allow_flush=1;actor_buffer.deferred_reduction=1;
        for(unsigned i=0;i<26;++i){if(!skater_->collision_enabled(i)||!native_collision_groups_allow(5,0))continue;
            WorldMovingVolume v;v.gp=actor_gps[i];v.body=actor_base+i;v.native_type=static_cast<std::uint32_t>(v.gp.type());v.eligible=1;v.group=0;v.padding=profile_.padding;v.material=skater_->material(i);
            for(unsigned k=0;k<3;++k){V axis{};axis[k]=one;const auto bounds=project_gp(v.gp,axis,true,q);const auto margin=o.add(v.gp.fatness(),profile_.maximum_separation);v.query_box.minimum[k]=o.sub(bounds.min[0],margin);v.query_box.maximum[k]=o.add(bounds.max[0],margin);}
            std::vector<WorldTriangleInput> actor_triangles;for(const auto index:world.query_bounds(xyz(v.query_box.minimum),xyz(v.query_box.maximum))){const auto& t=world.asset().triangles[index];actor_triangles.push_back({triangle_gp_instance(build_world_gp_triangle(t,profile_.normal_threshold,q.feature),index),t.surface});}
            const auto result=dispatch_world_triangles_candidate(actor_triangles,std::span(&v,1),inputs,actor_settings,actor_buffer,sink,q);if(result.buffer_exhausted)throw std::runtime_error("Skater world contact buffer exhausted");
        }
        actor_buffer.flush(sink,q.feature);
        const auto pair=[&](const GpInstance& a,const GpInstance& b,std::size_t ia,std::size_t ib,ContactMaterialWords ma,ContactMaterialWords mb){
            PairQueryRecord record;GpFeatureScratch scratch;const auto limit=o.add(o.add(profile_.padding,profile_.padding),0);
            const auto result=primitive_pair_query_candidate(a,b,limit,settings.fixup,profile_.normal_threshold,record,q,&scratch);
            const ContactMaterialWords material{o.gt(ma.static_friction,mb.static_friction)?ma.static_friction:mb.static_friction,o.gt(ma.dynamic_friction,mb.dynamic_friction)?ma.dynamic_friction:mb.dynamic_friction,o.gt(mb.restitution,ma.restitution)?ma.restitution:mb.restitution};
            for(unsigned n=0;n<result.native_return;++n){const auto contact=generate_world_contact_candidate(load(record.words,12+8*n),load(record.words,16+8*n),load(record.words,8),inputs.at(ia),inputs.at(ib),material,0,q.feature);sink(std::span(&contact,1));}
        };
        // Normal riding assembly groups4/5 exclude all own-board/skater pairs.
        // Keep the gate before narrowphase; posture/IK owns the deck relation.
        if(native_collision_groups_allow(4,5))for(std::size_t a=0;a<gps.size();++a)for(unsigned b=0;b<26;++b)if(skater_->collision_enabled(b))pair(gps[a],actor_gps[b],bindings[a],actor_base+b,moving[a].material,skater_->material(b));
        // Native publication is directed; do not coalesce symmetric pairs.
        for(unsigned a=0;a<26;++a)for(unsigned b=0;b<26;++b)if(a!=b&&!skater_->self_culling[a][b]&&skater_->collision_enabled(a)&&skater_->collision_enabled(b))pair(actor_gps[a],actor_gps[b],actor_base+a,actor_base+b,skater_->material(a),skater_->material(b));
    }
#endif
    std::vector<JointConstraint> joints;std::vector<DriveConstraint> drives;
    if(board_){
#if defined(SKATE3_HAS_JOINT_BUILDER) && defined(SKATE3_HAS_DRIVE_BUILDER)
        const auto build=reference_joint_build_candidate();
        for(const auto& j:board_->joints){const auto a=j.live_body_a(),b=j.live_body_b();if(!((bodies_[a][35]|bodies_[b][35])&4))continue;
            JointBuildInputs in;in.frames=j.frames;in.parameters=j.parameters;in.body_a=bodies_[a];in.body_b=bodies_[b];in.context=profile_.simulation;joints.push_back({build_joint_row_candidate(in,build),a,b});}
        prepare_truck_drives(*board_,truck_targets_,reference_board_record_candidate());
        for(const auto& d:board_->drives){if(!((bodies_[d.body_a][35]|bodies_[d.body_b][35])&4))continue;
            DriveBuildInputs in;in.frames=d.frames;in.parameters=d.parameters;in.body_a=bodies_[d.body_a];in.body_b=bodies_[d.body_b];in.context=profile_.simulation;drives.push_back({build_drive_row_candidate(in,build),d.body_a,d.body_b});}
#endif
    }
    if(hook_){
#if defined(SKATE3_HAS_DRIVE_BUILDER)
        // 82763B08 live preparation: both hook frame quaternions normalized in place.
        const auto backend=reference_board_record_candidate();const Ops ho{backend.query.feature};
        for(unsigned n:{0u,8u}){auto quat=load(hook_->drive.frames,n);const auto squared=backend.dot4(quat,quat);store(hook_->drive.frames,n,ho.scaled(quat,ho.rsqrt(squared,2)));}
        if((hook_->body[35]|bodies_[deck_index_][35])&4){
            DriveBuildInputs in;in.frames=hook_->drive.frames;in.parameters=hook_->drive.dynamics;in.body_a=hook_->body;in.body_b=bodies_[deck_index_];in.context=profile_.simulation;
            drives.push_back({build_drive_row_candidate(in,reference_joint_build_candidate()),body_count_,deck_index_});}
#endif
    }
#if defined(SKATE3_HAS_SKATER_DRIVES)
    if(skater_){
        auto actor_joints=build_skater_joint_rows(skater_->joints,skater_->state,actor_base,profile_.simulation,reference_joint_build_candidate());joints.insert(joints.end(),actor_joints.begin(),actor_joints.end());
        auto actor_drives=build_skater_drive_rows(skater_->drives,skater_->state,actor_base,target_base,profile_.simulation,reference_skater_spawn_candidate(),q.feature);drives.insert(drives.end(),actor_drives.rows.begin(),actor_drives.rows.end());
    }
#endif
    std::vector<ReactionWords> reactions(world_index+1);last_solve_={constraints.size(),joints.size(),drives.size(),reactions.size()};
    for(unsigned j=0;j<profile_.iterations;++j){solve_contact_pass(constraints,reactions,reference_contact_candidate());solve_joint_pass(joints,reactions,reference_joint_candidate());solve_drive_pass(drives,reactions,reference_joint_candidate());}
    for(std::size_t i=0;i<body_count_;++i){auto& body=bodies_[i];dynamic_update_candidate(body,reactions[i],profile_.simulation,inertias_[i],reference_body_candidate());
        for(unsigned j=0;j<44;++j)if(j!=7&&j!=19&&j!=23&&j!=27&&j!=31&&j!=35&&j!=43&&!std::isfinite(f(body[j])))throw std::runtime_error("Nonfinite board body state");}
#if defined(SKATE3_HAS_SKATER_DRIVES)
    if(skater_)for(unsigned i=0;i<26;++i){auto& part=skater_->state.parts[i];dynamic_update_candidate(part.body,reactions[actor_base+i],profile_.simulation,part.inertia,reference_body_candidate());
        for(unsigned k=0;k<44;++k)if(k!=7&&k!=19&&k!=23&&k!=27&&k!=31&&k!=35&&k!=43&&!std::isfinite(f(part.body[k])))throw std::runtime_error("Nonfinite shared skater body state");}
    // Step 7 (82BD9EA8, 82BD9FB0): deck part via 82585CB0. The deck's local
    // mass frame is identity (82C09290 resets it), INFERRED as in Rust.
    if(skater_){constexpr PoseWords identity{one,0,0,0,0,one,0,0,0,0,one,0,0,0,0,0};
        skater_->observe(skater_part_transform(identity,bodies_[deck_index_],reference_skater_spawn_candidate()),profile_.simulation[40]);}
#endif
    ++ticks_;contacts_=constraints.size();
}
void DeckLab::set_hook_target(const VectorWords& q,const BoardPose& pose){
    if(!hook_)throw std::logic_error("No hook drive on this lab");
    auto& h=hook_->body;store(h,0,q);for(unsigned i=0;i<3;++i)h[4+i]=pose[3][i];h[7]=static_cast<std::uint32_t>(body_count_);
    for(unsigned c=0;c<3;++c)for(unsigned k=0;k<3;++k)h[16+4*c+k]=pose[c][k];
}
void DeckLab::hook_enable_animation_soft(){if(!hook_)throw std::logic_error("No hook drive on this lab");::skate3::research::hook_enable_animation_soft(hook_->drive,reference_joint_build_candidate());}
void DeckLab::enter_air(){if(!hook_)throw std::logic_error("No hook drive on this lab");hook_enable_angular_only(hook_->drive,reference_joint_build_candidate());}
void DeckLab::enter_ground(){if(!hook_)throw std::logic_error("No hook drive on this lab");hook_disable_animation(hook_->drive);}
GroundJumpInputs DeckLab::jump_inputs(std::size_t mode)const{
    if(!profile_.jump||mode>=5)throw std::invalid_argument("Jump inputs need an S3DECK03 profile and a mode index 0..4");
    GroundJumpInputs in;place_physics_jump(in.settings,profile_.jump->physics_jump);in.mode=profile_.jump->modes[mode];return in;
}
GroundJumpWords DeckLab::launch_jump(const GroundJumpInputs& in){
#if defined(SKATE3_HAS_GROUND_JUMP)
    const auto jump=ground_jump_candidate(in,reference_joint_build_candidate());
    if(ground_jump_active(jump)){
        set_board_linear_velocity(std::span(bodies_).first(body_count_),VectorWords{jump[0],jump[1],jump[2],jump[3]});
        if(!drag_saved_){for(std::size_t i=0;i<body_count_;++i)saved_drag_[i]=inertias_[i][8];drag_saved_=true;}
        for(std::size_t i=0;i<body_count_;++i)inertias_[i][8]=u(0.f*f(0x426FFFFFu)); // 82D9CD60(0): drag * .rdata 822F860C (59.999996)
    }
    return jump;
#else
    (void)in;throw std::runtime_error("Ground jump needs the private 82D93618 transcription");
#endif
}
void DeckLab::restore_linear_drag(){if(!drag_saved_)return;for(std::size_t i=0;i<body_count_;++i)inertias_[i][8]=saved_drag_[i];drag_saved_=false;}
}
