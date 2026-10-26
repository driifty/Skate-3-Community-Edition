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
            MaximumFeature fa,fb;fa.words.fill(0x7fc01234);fb.words=fa.words;GpFeatureScratch scratch;scratch.capsule_segment.fill(0x7fc01234);scratch.box_edge_plane.fill(0x7fc01234);
            maximum_feature(a,1,n,0x34000000,fa,q,&scratch);for(auto& x:n)x^=0x80000000;maximum_feature(b,0,n,0x34000000,fb,q,&scratch);for(auto& x:n)x^=0x80000000;
            FeaturePrism p;p.words.fill(0x7fc01234);p.words[133]=0;const auto r=find_feature_intersection_prism(p,fa,fb,n,0x34000000,q);
            out.write(reinterpret_cast<char*>(fa.words.data()),576);out.write(reinterpret_cast<char*>(fb.words.data()),576);out.write(reinterpret_cast<char*>(p.words.data()),544);out.write(reinterpret_cast<const char*>(&r),4);
        }
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
