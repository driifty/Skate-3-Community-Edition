#include "skate3/world_contacts.hpp"
#include <bit>
#include <cmath>
#include <fstream>
#include <iostream>
using namespace skate3::research;
namespace {
unsigned checks{};std::uint32_t u(float x){return std::bit_cast<std::uint32_t>(x);}float f(std::uint32_t x){return std::bit_cast<float>(x);}
VectorWords v(float x,float y,float z,float w=0){return {u(x),u(y),u(z),u(w)};}
void require(bool b,const char* text){++checks;if(!b)throw std::runtime_error(text);}
GpInstance box(VectorWords center,float half,bool rotate=false){GpInstance g;g.words[36]=4;g.words[35]=0x03030000;std::copy(center.begin(),center.end(),g.words.begin());
    const std::array<VectorWords,3> axes{rotate?v(.6f,.8f,0):v(1,0,0),rotate?v(-.8f,.6f,0):v(0,1,0),v(0,0,1)};
    for(unsigned i=0;i<3;++i){std::copy(axes[i].begin(),axes[i].end(),g.words.begin()+4+4*i);std::copy(axes[i].begin(),axes[i].end(),g.words.begin()+16+4*i);g.words[28+i]=u(half);}return g;
}
FixupSettings fixup(){return {0x3f7fbe77,0x3c23d70a,false,0,0};}
void unit(){const auto q=reference_query_candidate();const auto a=sphere_gp_instance(v(0,0,0,1),u(1),0,0),b=sphere_gp_instance(v(1.2f,1.6f,0,1),u(1.1f),0,0);
    PairQueryRecord out;const auto r=primitive_pair_query_candidate(a,b,0,fixup(),0x34000000,out,q);
    require(r.native_return==1,"Native sphere pair publishes one contact");
    require(std::abs(f(out.words[8])+.6f)<1e-5f&&std::abs(f(out.words[9])+.8f)<1e-5f,"Sphere center-to-center solver normal");
    require(std::abs(f(out.words[12])-.6f)<1e-5f&&std::abs(f(out.words[16])-.54f)<1e-5f,"Sphere radii apply to original surfaces");
    auto far=b;far.words[0]=u(2.3f);far.words[1]=0;require(!primitive_pair_query_candidate(a,far,0,fixup(),0x34000000,out,q).native_return,"Sphere separation gate rejects gap");
    require(primitive_pair_query_candidate(a,far,u(.25f),fixup(),0x34000000,out,q).native_return==1,"Native padding keeps positive gap");
    const auto ba=box(v(0,0,0,1),1),bb=box(v(0,1.9f,0,1),1);
    const auto sat=pair_separating_direction(ba,bb,q);const auto raw=q.feature.reciprocal_sqrt_estimate(u(1));
    const float extent=f(raw),center=1.9f*-extent,expected=-extent-(center+extent);
    require(sat.normal[1]==raw&&sat.separation[0]==u(expected),"Box SAT preserves raw estimate scale instead of renormalizing");
    GpFeatureScratch scratch;
    require(primitive_pair_query_candidate(ba,bb,0,fixup(),0x34000000,out,q,&scratch).native_return>0,"Box face manifold uses recovered prism");
    const std::array<VectorWords,3> vertices{v(0,0,0,1),v(0,0,4,1),v(4,0,0,1)};
    const auto tri=triangle_gp_instance(build_gp_triangle(vertices,TriangleVolumeEdges{0x103|triangle_flags::one_sided,{u(1),u(1),u(1)}},0,0x34000000,q.feature),0);
    const auto above=sphere_gp_instance(v(1,1,1,1),u(.5f),0,0),below=sphere_gp_instance(v(1,-1,1,1),u(.5f),0,0);
    require(primitive_pair_query_candidate(tri,above,u(10),fixup(),0x34000000,out,q,&scratch).native_return==1,"General query corrects triangle A");
    out.words.fill(0xdeadbeef);require(!primitive_pair_query_candidate(tri,below,u(10),fixup(),0x34000000,out,q,&scratch).native_return&&out.words[4]==0xdeadbeef,"Triangle A rejection preserves output");
    out.words.fill(0xdeadbeef);require(!primitive_pair_query_candidate(below,tri,u(10),fixup(),0x34000000,out,q,&scratch).native_return&&out.words[4]==0xdeadbeef,"Triangle B general rejection preserves output");
}
void generate(const char* path){std::ofstream out(path,std::ios::binary);if(!out)throw std::runtime_error("Cannot create corpus");std::uint32_t seed=0x2610;
    const auto random=[&](){seed=1664525*seed+1013904223;return static_cast<float>(static_cast<int>(seed>>8)%2049-1024)/1024.f;};
    for(unsigned i=0;i<2048;++i){std::array<float,8> values;for(auto& value:values)value=random();
        const auto a=i%2?box(v(values[0],values[1],values[2],1),.15f+(values[3]+1)*.3f,i%4==1):sphere_gp_instance(v(values[0],values[1],values[2],1),u(.25f+(values[3]+1)*.2f),0,0);
        const auto b=i%2?box(v(values[4],values[5],values[6],1),.15f+(values[7]+1)*.3f,i%8==3):sphere_gp_instance(v(values[4],values[5],values[6],1),u(.25f+(values[7]+1)*.2f),0,0);
        std::array<std::uint32_t,100> row{};std::copy(a.words.begin(),a.words.end(),row.begin());std::copy(b.words.begin(),b.words.end(),row.begin()+48);row[96]=u(.1f);out.write(reinterpret_cast<const char*>(row.data()),sizeof(row));}
}
void corpus(const char* input,const char* output,bool rust){std::ifstream in(input,std::ios::binary);std::ofstream out(output,std::ios::binary);std::array<std::uint32_t,100> row;
    if(!in||!out)throw std::runtime_error("Cannot open input/output corpus");
    const auto q=rust?rust_policy_query_candidate():reference_query_candidate();
    while(in.read(reinterpret_cast<char*>(row.data()),sizeof(row))){GpInstance a,b;std::copy_n(row.begin(),48,a.words.begin());std::copy_n(row.begin()+48,48,b.words.begin());PairQueryRecord pair;
        GpFeatureScratch scratch;const auto result=primitive_pair_query_candidate(a,b,row[96],fixup(),0x34000000,pair,q,&scratch);std::array<std::uint32_t,132> words{};words[0]=result.native_return;
        if(result.native_return){for(unsigned k=0;k<3;++k)words[1+k]=pair.words[8+k];for(unsigned i=0;i<result.native_return;++i)for(unsigned k=0;k<3;++k){words[4+8*i+k]=pair.words[12+8*i+k];words[8+8*i+k]=pair.words[16+8*i+k];}}
        out.write(reinterpret_cast<const char*>(words.data()),sizeof(words));}
    if(in.gcount())throw std::runtime_error("Truncated assembly pair corpus");
}
}
int main(int argc,char**argv){try{if(argc==3&&std::string(argv[1])=="--generate")generate(argv[2]);else if(argc==5&&std::string(argv[1])=="--corpus")corpus(argv[2],argv[3],std::string(argv[4])=="rust");else if(argc==1){unit();std::cout<<"PASS "<<checks<<" assembly pair checks\n";}else throw std::runtime_error("Usage: assembly_pair_tests [--generate INPUT | --corpus INPUT OUTPUT rust|native]");}catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
