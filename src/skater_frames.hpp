#pragma once
#include "skate3/skater_spawn.hpp"
#include "listing_machine.hpp"
#include "feature_vmx.hpp"
namespace skate3::research::skater_frames {
using namespace vmx;
inline V row(const PoseWords& p,unsigned i){return {p[4*i],p[4*i+1],p[4*i+2],p[4*i+3]};}
inline void put(PoseWords& p,unsigned i,V v){std::copy(v.begin(),v.end(),p.begin()+4*i);}
// compose(parent,child), native XYZ multiply followed by Y/Z FMAs;
// translation starts with parent translation (82BE5E84..5F08 and 60BC..6258).
inline PoseWords compose(const listing::Machine& m,const PoseWords& parent,const PoseWords& child){
    PoseWords out{};
    for(unsigned i=0;i<4;++i){const auto c=row(child,i);
        auto v=i==3?m.madd(m.spltw(c,0),row(parent,0),row(parent,3)):m.mul(m.spltw(c,0),row(parent,0));
        v=m.madd(m.spltw(c,1),row(parent,1),v);put(out,i,m.madd(m.spltw(c,2),row(parent,2),v));}
    return out;
}
inline PoseWords inverse(const listing::Machine& m,const PoseWords& p){
    PoseWords out{};for(unsigned i=0;i<3;++i)put(out,i,{p[i],p[4+i],p[8+i],0});
    const auto n=m.sub(V{},row(p,3));
    put(out,3,m.madd(m.spltw(n,0),row(out,0),m.madd(m.spltw(n,1),row(out,1),m.mul(m.spltw(n,2),row(out,2)))));
    return out;
}
// Same candidate graph as 82BD3A10 / the inlined paired conversions
// 82BE625C..651C, also used in board_records.cpp. Never host sqrt/acos.
inline V quaternion(const PoseWords& p,const Ops& o){
    const auto a=p[0],b=p[5],c=p[10];std::uint32_t sum;V companion;unsigned dominant;
    const auto x=o.sub(p[6],p[9]),y=o.sub(p[8],p[2]),z=o.sub(p[1],p[4]);
    if(o.gt(o.add(o.add(a,b),c),0)){sum=o.add(o.add(a,b),o.add(c,one));companion={x,y,z,0};dominant=3;}
    else if(o.gt(a,b)&&o.gt(a,c)){sum=o.add(o.sub(a,b),o.add(o.sub(0,c),one));companion={0,o.add(p[4],p[1]),o.add(p[8],p[2]),x};dominant=0;}
    else if(o.gt(b,c)){sum=o.add(o.add(o.sub(0,a),b),o.add(o.sub(0,c),one));companion={o.add(p[4],p[1]),0,o.add(p[9],p[6]),y};dominant=1;}
    else{sum=o.add(o.sub(o.sub(0,a),b),o.add(c,one));companion={o.add(p[8],p[2]),o.add(p[9],p[6]),0,z};dominant=2;}
    const auto r=o.rsqrt(sum,2);auto result=o.scaled(companion,o.mul(r,half));result[dominant]=o.mul(o.mul(sum,r),half);return result;
}
}
