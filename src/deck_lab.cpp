#include "skate3/deck_lab.hpp"
#include "skate3/body_update.hpp"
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
    if(std::string_view(magic,8)!="S3DECK01")throw std::runtime_error("Bad deck profile header");
    auto word=[&](){std::array<unsigned char,4> b{};if(!in.read(reinterpret_cast<char*>(b.data()),4))throw std::runtime_error("Truncated deck profile");return std::uint32_t(b[0])|(std::uint32_t(b[1])<<8)|(std::uint32_t(b[2])<<16)|(std::uint32_t(b[3])<<24);};
    DeckProfile p;for(auto& w:p.inertia)w=word();for(auto& w:p.simulation)w=word();
    p.material={word(),word(),word()};const auto n=word();if(!n||n>128)throw std::runtime_error("Bad deck child count");
    for(unsigned j=0;j<n;++j){DeckChildInput c;c.enabled=word()!=0;for(auto& w:c.local.words)w=word();if(c.local.type()<GpType::sphere||c.local.type()>GpType::box)throw std::runtime_error("Unsupported deck child");p.children.push_back(c);}
    p.padding=word();p.maximum_separation=word();p.normal_threshold=word();p.bend=word();p.epsilon=word();p.face_tolerance=word();p.edgeless_tolerance=word();p.world_material={word(),word(),word()};p.iterations=word();
    if(in.peek()!=std::char_traits<char>::eof()||p.iterations==0||p.iterations>1024||!(f(p.simulation[40])>0)||!std::isfinite(f(p.simulation[40])))throw std::runtime_error("Bad deck profile settings");
    return p;
}
DeckLab::DeckLab(DeckProfile p):profile_(std::move(p)){reset({});}
float DeckLab::timestep()const{return f(profile_.simulation[40]);}
void DeckLab::reset(Vec3 position,Vec3 velocity,Vec3 angular){
    body_.fill(0);body_[3]=one;store(body_,4,vec(position));body_[7]=0;
    store(body_,8,vec(velocity));store(body_,12,vec(angular));body_[16]=body_[21]=body_[26]=one;
    body_[31]=profile_.inertia[4];body_[35]=4;store(body_,36,load(profile_.simulation,36));
    rotation_inertia(body_,profile_.inertia,V{},reference_rotation_candidate());ticks_=contacts_=0;
}
void DeckLab::add_velocity(Vec3 d){
    body_[8]=u(f(body_[8])+d.x);body_[9]=u(f(body_[9])+d.y);body_[10]=u(f(body_[10])+d.z);
}
std::vector<GpInstance> DeckLab::volumes()const{
    const auto q=reference_query_candidate();const Ops o{q.feature};
    const auto transform=[&](V p,bool point){const auto r=load(body_,16),s=load(body_,20),t=load(body_,24);const auto x=point?o.vmadd(r,splat(p[0]),load(body_,4)):o.scaled(r,p[0]);return o.vmadd(t,splat(p[2]),o.vmadd(s,splat(p[1]),x));};
    std::vector<GpInstance> result;
    for(const auto& child:profile_.children){if(!child.enabled)continue;auto gp=child.local;
        if(gp.type()==GpType::triangle){const auto local=gp_triangle_view(gp);std::array<V,3> points;for(unsigned j=0;j<3;++j){points[j]=transform(local.vertices[j],true);points[j][3]=one;}
            TriangleVolumeEdges e{local.flags|2,local.edge_cosines};auto tri=build_gp_triangle(points,e,local.fatness,profile_.normal_threshold,q.feature);tri.normal=transform(local.normal,false);gp=triangle_gp_instance(tri,gp.words[33]);
        }else{auto p=transform(load(gp.words,0),true);p[3]=one;store(gp.words,0,p);
            if(gp.type()==GpType::capsule)store(gp.words,16,transform(load(child.local.words,16),false));
            if(gp.type()==GpType::box)for(unsigned j=0;j<3;++j){const auto a=transform(load(child.local.words,4+4*j),false);store(gp.words,4+4*j,a);store(gp.words,16+4*j,a);}}
        result.push_back(gp);
    }return result;
}
void DeckLab::tick(const CollisionWorld& world){
    const auto q=reference_query_candidate();const Ops o{q.feature};const auto gps=volumes();
    std::vector<WorldMovingVolume> moving;float inf=std::numeric_limits<float>::infinity();Vec3 low{inf,inf,inf},high{-inf,-inf,-inf};
    for(const auto& gp:gps){WorldMovingVolume v;v.gp=gp;v.native_type=static_cast<std::uint32_t>(gp.type());v.group=4;v.eligible=1;v.material=profile_.material;v.padding=profile_.padding;
        for(unsigned k=0;k<3;++k){V axis{};axis[k]=one;const auto bounds=project_gp(gp,axis,true,q);const auto margin=o.add(gp.fatness(),profile_.maximum_separation);
            v.query_box.minimum[k]=o.sub(bounds.min[0],margin);v.query_box.maximum[k]=o.add(bounds.max[0],margin);}
        const auto a=xyz(v.query_box.minimum),b=xyz(v.query_box.maximum);low={std::min(low.x,a.x),std::min(low.y,a.y),std::min(low.z,a.z)};high={std::max(high.x,b.x),std::max(high.y,b.y),std::max(high.z,b.z)};moving.push_back(v);
    }
    std::vector<WorldTriangleInput> triangles;for(const auto index:world.query_bounds(low,high)){const auto& t=world.asset().triangles[index];triangles.push_back({triangle_gp_instance(build_world_gp_triangle(t,profile_.normal_threshold,q.feature),index),t.surface});}
    ContactBodyInput input{body_,0};WorldDispatchSettings settings;settings.world_body.contact_id=1;settings.world_body.words[7]=1;settings.world_body.words[35]=1;settings.world_material=profile_.world_material;settings.maximum_separating_distance=profile_.maximum_separation;settings.normal_threshold=profile_.normal_threshold;
    settings.fixup={profile_.bend,profile_.epsilon,false,profile_.face_tolerance,profile_.edgeless_tolerance};
    TempContactBuffer buffer;buffer.capacity=std::numeric_limits<std::uint32_t>::max();buffer.distance_squared_threshold=u(-1.f);buffer.allow_flush=1;buffer.deferred_reduction=1;
    std::vector<ContactConstraint> constraints;last_contacts_.clear();
    const ContactSink sink=[&](std::span<const UncompiledContact> records){for(const auto& c:records){last_contacts_.push_back({xyz(load(c.words,0)),xyz(load(c.words,4)),xyz(load(c.words,8))});ContactConstraint out;out.reaction_a=0;out.reaction_b=1;if(!build_contact_candidate(c,profile_.simulation[40],out.words,reference_contact_build_candidate()))throw std::runtime_error("Contact builder rejected deck contact");constraints.push_back(out);}};
    const auto dispatch=dispatch_world_triangles_candidate(triangles,moving,std::span(&input,1),settings,buffer,sink,q);
    if(dispatch.buffer_exhausted)throw std::runtime_error("Deck contact buffer exhausted");buffer.flush(sink,q.feature);
    std::array<ReactionWords,2> reactions{};for(unsigned j=0;j<profile_.iterations;++j)solve_contact_pass(constraints,reactions,reference_contact_candidate());
    dynamic_update_candidate(body_,reactions[0],profile_.simulation,profile_.inertia,reference_body_candidate());
    for(unsigned j=0;j<44;++j)if(j!=7&&j!=19&&j!=23&&j!=27&&j!=31&&j!=35&&j!=43&&!std::isfinite(f(body_[j])))throw std::runtime_error("Nonfinite deck body state");
    ++ticks_;contacts_=constraints.size();
}
}
