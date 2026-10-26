#include "skate3/world_query.hpp"
#include <bit>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <vector>
using namespace skate3::research;
std::uint32_t bits(float f){return std::bit_cast<std::uint32_t>(f);}
VectorWords v(float x,float y,float z,float w=0){return {bits(x),bits(y),bits(z),bits(w)};}
int main(int argc,char** argv) {
    try {
        if(argc==3) {
            std::ofstream out(argv[2],std::ios::binary);std::uint32_t state=7;
            auto rand=[&](){state=state*1664525u+1013904223u;return static_cast<float>(static_cast<int>(state>>8)%2049-1024)/1024.f;};
            for(unsigned i=0;i<4096;++i) {
                GpInstance a,b;
                const auto tri=[&](float offset){std::array<VectorWords,3> points={v(-1+rand(),offset+rand(),-1+rand(),1),v(1+rand(),offset+rand(),-1+rand(),1),v(rand(),offset+rand(),1+rand(),1)};TriangleVolumeEdges t;t.flags=0x1e3;t.cosines={bits(-1),bits(-1),bits(-1)};return triangle_gp_instance(build_gp_triangle(points,t,0,0x34000000,rust_policy_feature_candidate()),0);};
                b=tri(0);const unsigned type=2+i%3;
                if(type==3)a=tri(rand());else {
                    a.words[36]=type;a.words[35]=type==2?0x00010000:0x03030000;
                    auto put=[&](unsigned n,VectorWords x){std::copy(x.begin(),x.end(),a.words.begin()+n);};
                    put(0,v(rand(),rand(),rand(),1));
                    // Exact orthonormal axes exercise all native branches without libm.
                    const bool rotate=(i&4)!=0;const VectorWords axes[3]={rotate?v(.6f,.8f,0):v(1,0,0),rotate?v(-.8f,.6f,0):v(0,1,0),v(0,0,1)};
                    for(unsigned j=0;j<3;++j){put(4+4*j,axes[j]);put(16+4*j,axes[j]);a.words[28+j]=bits(.05f+(rand()+1)*.25f);}
                }
                VectorWords n=i%4==0?v(0,-1,0):v(rand(),rand(),rand());
                out.write(reinterpret_cast<const char*>(a.words.data()),192);out.write(reinterpret_cast<const char*>(b.words.data()),192);out.write(reinterpret_cast<const char*>(n.data()),16);
            }
            return 0;
        }
        if(argc!=4)return 2;
        std::ifstream in(argv[1],std::ios::binary);std::ofstream out(argv[2],std::ios::binary);
        const auto q=std::string(argv[3])=="rust"?rust_policy_query_candidate():reference_query_candidate();
        std::array<std::uint32_t,100> row;
        while(in.read(reinterpret_cast<char*>(row.data()),400)) {
            GpInstance a,b;std::copy_n(row.begin(),48,a.words.begin());std::copy_n(row.begin()+48,48,b.words.begin());VectorWords n;std::copy_n(row.begin()+96,4,n.begin());
            PairQueryRecord pairs;GpFeatureScratch scratch;FixupSettings settings{0x3f7fbe77,0x3c23d70a,false,0x3f7ff62b,0x3f7ff62b};
            auto result=world_pair_query_candidate(a,b,bits(.5f),settings,0x34000000,pairs,q,&scratch);
            std::array<std::uint32_t,100> output{};output[0]=result.native_return;
            if(result.native_return){std::copy_n(pairs.words.begin()+8,3,output.begin()+1);for(unsigned i=0;i<result.native_return;++i){std::copy_n(pairs.words.begin()+12+8*i,3,output.begin()+4+6*i);std::copy_n(pairs.words.begin()+16+8*i,3,output.begin()+7+6*i);}}
            out.write(reinterpret_cast<char*>(output.data()),400);
        }
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
