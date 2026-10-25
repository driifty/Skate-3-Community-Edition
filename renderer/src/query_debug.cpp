#include "skate3/render/query_debug.hpp"
#include "skate3/render/camera.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace skate3::render {
namespace {
using namespace research;
float f(std::uint32_t x){return std::bit_cast<float>(x);}
Vec3 v(const std::uint32_t* w){return {f(w[0]),f(w[1]),f(w[2])};}
bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
void line(std::vector<LineVertex>& out,Vec3 a,Vec3 b,std::uint32_t colour){
    if(!finite(a)||!finite(b))return; // presentation only; raw traces stay intact
    out.push_back({{a.x,a.y,a.z},colour});out.push_back({{b.x,b.y,b.z},colour});
}
void cross_mark(std::vector<LineVertex>& out,Vec3 p,float s,std::uint32_t c){
    line(out,p-Vec3{s,0,0},p+Vec3{s,0,0},c);line(out,p-Vec3{0,s,0},p+Vec3{0,s,0},c);line(out,p-Vec3{0,0,s},p+Vec3{0,0,s},c);
}
const char* region(TriangleRegion r){
    switch(r){case TriangleRegion::face:return "face";case TriangleRegion::edge0:return "edge0";case TriangleRegion::edge1:return "edge1";
    case TriangleRegion::edge2:return "edge2";case TriangleRegion::vertex0:return "vertex0";case TriangleRegion::vertex1:return "vertex1";case TriangleRegion::vertex2:return "vertex2";}
    return "unknown";
}
const char* path_name(FixupPath path){
    static constexpr const char* names[]={"edgeless_face","edgeless_projection_accept","edgeless_backside_reject","edgeless_feature_flag",
        "face_one_sided","face_two_sided","edge_one_sided_convex","edge_one_sided_object_flat","edge_one_sided_bend_rejected","edge_one_sided_bend",
        "edge_two_sided","vertex_one_sided_cosines","vertex_one_sided_disabled_reject","vertex_one_sided_disabled_bend","vertex_two_sided_disabled_reject","vertex_two_sided_cosines"};
    const auto index=static_cast<std::size_t>(path);return index<std::size(names)?names[index]:"unknown";
}
QueryPolicyView run(const QueryDebugCase& input,QueryOps q,const FeatureOps* geometry_backend=nullptr){
    const auto& w=input.words;Triangle triangle;
    std::array<VectorWords,3> points{};
    for(unsigned i=0;i<3;++i){triangle.points[i]=v(w.data()+3*i);points[i]={w[3*i],w[3*i+1],w[3*i+2],0x3F800000};triangle.edges[i]=static_cast<std::uint8_t>(w[9]>>(8*i));}
    triangle.has_edges=((w[9]>>24)&1)!=0;triangle.one_sided=((w[9]>>25)&1)!=0;
    QueryPolicyView view;
    const auto& geometry=geometry_backend?*geometry_backend:q.feature;
    view.triangle=build_gp_triangle(points,decode_unit_edges(triangle,geometry),w[22],tu3_words::crt_normal_threshold,geometry);
    view.limit=world_separation_limit_candidate({w[14],w[15],w[16],0},view.triangle.normal,w[17],w[18],q.feature);
    const FixupSettings settings{w[19],w[20],w[21]!=0,tu3_words::initial_face_tolerance,tu3_words::initial_face_tolerance};
    const auto sphere=sphere_gp_instance({w[10],w[11],w[12],0x3F800000},w[13],0,0),gp=triangle_gp_instance(view.triangle,0);
    view.result=world_pair_query_candidate(sphere,gp,view.limit,settings,tu3_words::crt_normal_threshold,view.record,q);
    if(view.result.trace.override_direction){
        const auto& p=view.result.trace.prism.words;
        const VectorWords direction={p[128],p[129],p[130],p[131]};
        const auto a=project_gp(sphere,direction,false,q),b=project_gp(gp,direction,false,q);
        for(unsigned i=0;i<4;++i){
            view.refinement_forward[i]=std::bit_cast<std::uint32_t>(q.feature.vector.add(f(a.min[i]),f(b.max[i]^0x80000000)));
            view.refinement_reverse[i]=std::bit_cast<std::uint32_t>(q.feature.vector.add(f(b.min[i]),f(a.max[i]^0x80000000)));
            view.refinement_chosen[i]=q.feature.greater(f(view.refinement_forward[i]),f(view.refinement_reverse[i]))?view.refinement_forward[i]:view.refinement_reverse[i];
        }
    }
    return view;
}
}
QueryDebugCase read_query_debug_case(const std::filesystem::path& path,std::uint32_t index){
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file)throw std::runtime_error("Cannot open world-query corpus");
    const auto size=file.tellg();file.seekg(0);
    std::array<std::uint8_t,12> h{};
    if(!file.read(reinterpret_cast<char*>(h.data()),12)||!std::equal(h.begin(),h.begin()+8,"SK3WQR01"))throw std::runtime_error("Invalid world-query corpus header");
    const auto count=std::uint32_t(h[8])|(std::uint32_t(h[9])<<8)|(std::uint32_t(h[10])<<16)|(std::uint32_t(h[11])<<24);
    if(count==0||count>65536||size!=static_cast<std::streamoff>(12+std::uint64_t(count)*96))throw std::runtime_error("Invalid world-query corpus size");
    if(index>=count)throw std::out_of_range("World-query case index out of range (zero-based)");
    file.seekg(static_cast<std::streamoff>(12+std::uint64_t(index)*96));std::array<std::uint8_t,96> bytes{};
    if(!file.read(reinterpret_cast<char*>(bytes.data()),96))throw std::runtime_error("Truncated world-query case");
    QueryDebugCase result;result.index=index;result.count=count;
    for(unsigned i=0;i<24;++i)result.words[i]=(std::uint32_t(bytes[4*i])<<24)|(std::uint32_t(bytes[4*i+1])<<16)|(std::uint32_t(bytes[4*i+2])<<8)|bytes[4*i+3];
    if((result.words[9]&0xFC000000)||result.words[21]>1||result.words[23]!=0)throw std::runtime_error("Unsupported world-query case flags/reserved words");
    return result;
}
QueryDebugView evaluate_query_debug_case(const QueryDebugCase& input){
    return {input,run(input,reference_query_candidate()),run(input,rust_policy_query_candidate())};
}
Vec3 query_debug_focus(const QueryDebugView& view){return v(view.input.words.data()+10);}
float query_debug_span(const QueryDebugView& view){
    const auto center=query_debug_focus(view);float span=std::max(.02f,std::fabs(f(view.input.words[13])));
    for(unsigned i=0;i<3;++i)span=std::max(span,length(v(view.input.words.data()+3*i)-center));
    return std::isfinite(span)?span:1.f;
}
std::string describe_query_debug(const QueryDebugView& view){
    std::ostringstream out;out<<std::setprecision(9)<<"QUERY_DEBUG case="<<view.input.index<<'/'<<view.input.count
        <<" [SYNTHETIC TEST INPUT; sphere is NOT assumed to be a wheel; no native world dispatch]\n";
    const auto show=[&](const char* name,const QueryPolicyView& p){const auto& t=p.result.trace;
        out<<name<<" accepted="<<(p.result.native_return!=0)<<" gate_reject="<<t.separation_rejected<<" prism="<<t.prism_return
            <<" refined="<<t.refined<<" fixup="<<t.fixup_called<<" region="<<region(t.fixup.trace.region)<<" path="<<path_name(t.fixup.trace.path)
            <<" limit="<<f(p.limit)<<" separation="<<f(t.separation)<<" refinement_length="<<f(t.refinement_length)
            <<" projection="<<f(t.fixup.trace.projection)<<" face_tolerance="<<f(tu3_words::initial_face_tolerance)<<'\n';
        out<<name<<" projection_bits=0x"<<std::hex<<t.fixup.trace.projection<<" gp_normal_bits="<<p.triangle.normal[0]<<','<<p.triangle.normal[1]<<','<<p.triangle.normal[2]
            <<" normal_bits="<<t.final_normal[0]<<','<<t.final_normal[1]<<','<<t.final_normal[2]
            <<" flags="<<p.triangle.flags<<" edge_cosines="<<p.triangle.edge_cosines[0]<<','<<p.triangle.edge_cosines[1]<<','<<p.triangle.edge_cosines[2]<<std::dec<<'\n';
        if(t.override_direction)out<<name<<" refinement_chosen="<<f(p.refinement_chosen[0])<<" initial_separation="<<f(t.separation)
            <<" chosen_bits=0x"<<std::hex<<p.refinement_chosen[0]<<" separation_bits=0x"<<t.separation<<std::dec<<'\n';
    };
    show("candidate",view.candidate);show("rust_policy",view.rust);
    const auto& a=view.candidate.result.trace;const auto& b=view.rust.result.trace;
    const char* stage="same tested branch decisions";
    if(a.separation_rejected!=b.separation_rejected)stage="separation gate";
    else if(a.prism_return!=b.prism_return)stage="feature prism";
    else if(a.override_direction!=b.override_direction||a.refined!=b.refined||a.refined_flip!=b.refined_flip)stage="direction refinement";
    else if(a.fixup.trace.classified!=b.fixup.trace.classified||a.fixup.trace.region!=b.fixup.trace.region)stage="fixup classification";
    else if(a.fixup.trace.path!=b.fixup.trace.path||a.fixup.accepted!=b.fixup.accepted)stage="fixup acceptance";
    out<<"first_observed_branch_difference="<<stage<<"; rejected fixup records may still contain published contact points\n";
    return out.str();
}
std::string diagnose_query_debug_arithmetic(const QueryDebugCase& input){
    std::ostringstream out;out<<"ARITHMETIC_DIAGNOSTIC case="<<input.index<<" (one-factor substitutions; defaults unchanged)\n";
    const auto ref=reference_query_candidate(),rust=rust_policy_query_candidate();
    const auto show=[&](const char* name,QueryOps q,const FeatureOps* geometry=nullptr){const auto p=run(input,q,geometry);
        out<<name<<" accepted="<<(p.result.native_return!=0)<<" refined="<<p.result.trace.refined
           <<" region="<<region(p.result.trace.fixup.trace.region)<<" separation_bits=0x"<<std::hex<<p.result.trace.separation
           <<" chosen_bits=0x"<<p.refinement_chosen[0]<<std::dec<<'\n';};
    show("default",ref);
    auto q=ref;q.feature.reciprocal_sqrt_estimate=rust.feature.reciprocal_sqrt_estimate;show("only_rust_rsqrt",q);
    auto gp=ref.feature;gp.reciprocal_sqrt_estimate=rust.feature.reciprocal_sqrt_estimate;show("only_gp_rust_rsqrt",ref,&gp);
    show("only_query_rust_rsqrt",q,&ref.feature);
    q=ref;q.feature.dot3=rust.feature.dot3;show("only_rust_dot3",q);
    q=ref;q.feature.negative_multiply_subtract=rust.feature.negative_multiply_subtract;show("only_rust_nmsub",q);
    q=ref;q.feature.vector=rust.feature.vector;show("only_rust_vector_ops",q);
    show("full_rust_policy",rust);return out.str();
}
void append_query_debug_lines(std::vector<LineVertex>& out,const QueryDebugView& view,bool candidate,bool rust){
    const auto& w=view.input.words;const Vec3 center=query_debug_focus(view);const float radius=std::fabs(f(w[13]));
    const float scale=query_debug_span(view),mark=scale*.025f;
    for(unsigned i=0;i<3;++i)line(out,v(w.data()+3*i),v(w.data()+3*((i+1)%3)),0xffffffff);
    cross_mark(out,center,mark,0xffffffff);
    if(std::isfinite(radius))for(unsigned axis=0;axis<3;++axis)for(unsigned i=0;i<64;++i){
        const float a=float(i)*.09817477042468103f,b=float(i+1)*.09817477042468103f;
        const auto circle=[&](float angle){Vec3 p{};if(axis==0)p={0,std::cos(angle)*radius,std::sin(angle)*radius};else if(axis==1)p={std::cos(angle)*radius,0,std::sin(angle)*radius};else p={std::cos(angle)*radius,std::sin(angle)*radius,0};return center+p;};
        line(out,circle(a),circle(b),0xffd0d0d0);
    }
    const auto policy=[&](const QueryPolicyView& p,std::uint32_t colour,float length_scale){
        const auto& t=p.result.trace;
        const auto count=std::min(p.record.words[4],16u);
        // Draw speculative/publication-on-reject records too, in policy colour.
        for(unsigned i=0;i<count;++i){const Vec3 a=v(p.record.words.data()+12+8*i),b=v(p.record.words.data()+16+8*i);
            cross_mark(out,a,mark,colour);cross_mark(out,b,mark,colour);line(out,a,b,colour);
            const Vec3 n=v(p.record.words.data()+8);line(out,b,b+n*(scale*length_scale),colour);
            if(p.result.native_return==0){line(out,b-Vec3{mark,mark,0},b+Vec3{mark,mark,0},colour);line(out,b-Vec3{mark,-mark,0},b+Vec3{mark,-mark,0},colour);}
        }
        if(t.separation_rejected)cross_mark(out,center,mark*2,colour);
    };
    if(candidate)policy(view.candidate,view.candidate.result.native_return?0xff40ff40:0xff3030ff,.8f);
    if(rust)policy(view.rust,0xffff40ff,1.1f);
}
}
