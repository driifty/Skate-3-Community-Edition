#include "world_kernels.hpp"
#include "feature_vmx.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

// Expanded TU3 world-query candidates. See research/WORLD_KERNELS.md for bounds,
// decoder evidence, unchanged-Rust differentials and remaining policy limits.
namespace skate3::research::world_kernels {
namespace {
using namespace vmx;
V load(const auto& a,std::size_t n){return {a[n],a[n+1],a[n+2],a[n+3]};}
void store(auto& a,std::size_t n,const V& v){std::copy(v.begin(),v.end(),a.begin()+n);}
V vertex(const MaximumFeature& a,unsigned i){return load(a.words,4+16*i);}
V edge(const MaximumFeature& a,unsigned i){return load(a.words,8+16*i);}
V plane(const MaximumFeature& a,unsigned i){return load(a.words,12+16*i);}
V length(const MaximumFeature& a,unsigned i){return load(a.words,16+16*i);}
std::array<std::uint32_t,16> segment(const MaximumFeature& a,unsigned i){std::array<std::uint32_t,16> s;std::copy_n(a.words.begin()+4+16*i,16,s.begin());return s;}
struct K {
    QueryOps q;Ops o;std::uint32_t threshold{};
    // normal_threshold is read only by the quad paths reached through prism().
    K(QueryOps v,std::uint32_t normal_threshold):q(v),o{v.feature},threshold(normal_threshold){
        if(!q.feature.scalar_divide||!q.feature.reciprocal_estimate||!q.feature.scalar.multiply)
            throw std::invalid_argument("Expanded world kernels require scalar division and reciprocal policy");
    }
    std::uint32_t div(std::uint32_t a,std::uint32_t b)const{return u(q.feature.scalar_divide(f(a),f(b)));}
    std::uint32_t abs(std::uint32_t a)const{return a&0x7fffffff;}
    V norm(V a)const{return o.scaled(a,o.rsqrt(o.dot(a,a),2));}
    std::uint32_t magnitude(V a)const{const auto d=o.dot(a,a);return o.eq(d,0)?0:o.mul(d,o.rsqrt(d,2));}
    V madd(V a,std::uint32_t b,V c)const{return o.vmadd(a,splat(b),c);}
    V project(const MaximumFeature& face,V p)const{const auto n=load(face.words,132);return madd(n,o.dot(n,o.vsub(vertex(face,0),p)),p);}
    void append(FeaturePrism& out,V a,V b)const{
        auto& n=out.words[132];if(n>=16)throw std::length_error("Native prism point capacity exceeded");
        store(out.words,4*n,a);store(out.words,64+4*n,b);++n;
    }
    std::uint32_t closest(const MaximumFeature& a,unsigned i,V& p)const{return closest_point_on_feature_segment(segment(a,i),p,q);}
    // 82ACC298, face edge/region clamp, without changing the header.
    std::uint32_t clamp(const MaximumFeature& face,V normal,V& p)const{
        unsigned selected=0;std::uint32_t minimum=0;V selected_plane{};
        for(unsigned i=0;i<face.count();++i){auto n=o.cross(normal,edge(face,i));if(f(o.dot(n,n))>f(0x34000000))n=norm(n); /* fcmpu (82ACC328) */
            const auto d=o.dot(n,o.vsub(p,vertex(face,i)));
            if(i==0||o.gt(minimum,d)){minimum=d;selected=i;selected_plane=n;}}
        if(o.gt(0,minimum)){p=o.vsub(p,o.scaled(selected_plane,minimum));return closest(face,selected,p)+2*selected;}return 0;
    }
    // 82ACC400. Every compare is FPU fcmpu (unflushed) with native unordered
    // polarity; t0/t1 move through lfs/stfs, which do not quiet NaNs.
    // Scratch vectors are written only by the parallel exterior case.
    bool clip(const MaximumFeature& face,const MaximumFeature& s,V n,std::array<std::uint32_t,2>& interval,std::array<V,2>& outside)const{
        interval={0,s.words[16]};
        bool rejected=false;
        for(std::int32_t i=0;i<static_cast<std::int32_t>(face.count());++i){auto p=o.cross(n,edge(face,i));if(f(magnitude(p))<f(0x3a83126f))continue;p=norm(p); // blt
            const auto origin=vertex(face,i);const auto den=o.dot(edge(s,0),p),num=o.dot(o.vsub(origin,vertex(s,0)),p);
            if(!(f(abs(den))>=f(0x3d4ccccd))){if(f(num)>0.f){rejected=true;outside={origin,p};}} // bge; ble
            else {const auto position=div(num,den);
                if(f(den)>0.f){if(f(position)>f(interval[0]))interval[0]=position;if(f(interval[0])>f(interval[1])){interval[0]=interval[1];return false;}}
                else {if(!(f(position)>=f(interval[1])))interval[1]=position;if(f(interval[1])<f(interval[0])){interval[1]=interval[0];return false;}}}
        }return !rejected;
    }
    // 82ACC5F0.
    std::uint32_t segment_face(FeaturePrism& out,MaximumFeature& face,MaximumFeature& s,V n,bool face_a)const{
        const unsigned fo=face_a?0:64,so=face_a?64:0;std::array<std::uint32_t,2> interval{};std::array<V,2> outside{};
        const bool inside=clip(face,s,n,interval,outside);const auto origin=vertex(s,0),dir=edge(s,0),fp=vertex(face,0);const auto low=interval[0],high=interval[1];
        if(inside){out.words[132]=2;const auto fn=load(face.words,132);for(unsigned i=0;i<2;++i){const auto p=madd(dir,interval[i],origin);store(out.words,so+4*i,p);const auto t=div(o.dot(o.vsub(fp,p),fn),o.dot(n,fn));store(out.words,fo+4*i,madd(n,t,p));}return 1;}
        const auto span=u(q.feature.scalar.add(f(high),-f(low))); // fsubs; fcmpu; ble (82ACC774..C784)
        if(f(span)>f(0x3a83126f)){out.words[132]=2;auto p=madd(n,o.dot(n,o.vsub(fp,origin)),origin);p=madd(outside[1],o.dot(outside[1],o.vsub(outside[0],p)),p);
            auto first=madd(dir,low,p),second=madd(dir,span,first);const auto c0=clamp(face,n,first),c1=clamp(face,n,second);face.words[0]+=std::max(c0,c1)&~1u;
            store(out.words,fo,first);store(out.words,fo+4,second);closest(s,0,first);closest(s,0,second);store(out.words,so,first);store(out.words,so+4,second);
            const auto delta=o.vsub(load(out.words,fo),first);if(o.gt(magnitude(delta),0x00800000)){out.words[133]=1;store(out.words,128,norm(o.cross(dir,o.cross(delta,dir))));}}
        else {out.words[132]=1;auto p=madd(dir,low,origin);p=madd(n,o.dot(n,o.vsub(fp,p)),p);face.words[0]+=clamp(face,n,p);store(out.words,fo,p);s.words[0]=s.words[0]-closest(s,0,p)+2;store(out.words,so,p);}
        return 1;
    }
    V endpoint(MaximumFeature& a,bool start)const{a.words[0]+=start?0xffffffffu:1u;return start?vertex(a,0):o.vmadd(edge(a,0),length(a,0),vertex(a,0));}
    // 82ACBAD0.
    std::uint32_t segments(FeaturePrism& out,MaximumFeature& a,MaximumFeature& b,V n)const{
        const auto ad=edge(a,0),bd=edge(b,0),ap=vertex(a,0),bp=vertex(b,0),perp=o.cross(ad,bd);
        if(f(o.dot(perp,perp))>f(0x34000000)){const auto p=o.cross(norm(perp),bd);auto along=div(o.dot(o.vsub(bp,ap),p),o.dot(ad,p));if(!(f(along)>=0.f))along=0; /* fcmpu ble 82ACBB30; bge 82ACBBD0: NaN -> 0 */if(o.all_gt(splat(along),length(a,0)))along=length(a,0)[0];
            out.words[132]=1;auto point=madd(ad,along,ap);b.words[0]=b.words[0]-closest(b,0,point)+2;store(out.words,64,point);a.words[0]=a.words[0]-closest(a,0,point)+2;store(out.words,0,point);return 1;}
        const auto axis=f(abs(o.dot(n,ad)))<f(abs(o.dot(n,bd)))?ad:bd;
        const auto ae=o.vmadd(ad,length(a,0),ap),be=o.vmadd(bd,length(b,0),bp);
        const auto a0=o.dot(axis,ap),a1=o.dot(axis,ae),b0=o.dot(axis,bp),b1=o.dot(axis,be);
        const auto amin=o.gt(a1,a0)?a0:a1,amax=o.gt(a1,a0)?a1:a0,bmin=o.gt(b1,b0)?b0:b1,bmax=o.gt(b1,b0)?b1:b0;
        const auto low=o.gt(amin,bmin)?amin:bmin,high=o.gt(bmax,amax)?amax:bmax;
        if(o.gt(high,low)){const auto an=norm(o.cross(o.cross(n,ad),ad)),bn=norm(o.cross(o.cross(n,bd),bd));
            for(unsigned i=0;i<2;++i){const auto anchor=o.scaled(axis,i?high:low);for(unsigned side=0;side<2;++side){const auto org=side?bp:ap,dir=side?bd:ad,p=side?bn:an;const auto distance=o.mul(o.reciprocal2(o.dot(n,p)),o.dot(o.vsub(org,anchor),p));auto point=madd(n,distance,anchor);point=madd(dir,o.dot(o.vsub(point,org),dir),org);store(out.words,side*64+4*i,point);}}out.words[132]=2;}
        else {out.words[132]=1;const bool left=o.gt(bmin,amin);
            // 82ACC044..C110: fcmpu with mixed polarity; true selects the segment origin.
            const float fa0=f(a0),fa1=f(a1),fb0=f(b0),fb1=f(b1);
            store(out.words,0,endpoint(a,left?fa0>fa1:!(fa0>=fa1)));store(out.words,64,endpoint(b,left?!(fb0>=fb1):fb0>fb1));}return 1;
    }
    // 82ACCA28.
    unsigned corner_edge(FeaturePrism& out,MaximumFeature& a,MaximumFeature& b,unsigned corner,unsigned index,bool first)const{
        const unsigned ao=first?0:64,bo=first?64:0;const auto previous=corner?corner-1:a.count()-1;const auto bd=edge(b,index),bp=vertex(b,index);
        auto selected=previous;const auto parallel=[&](unsigned e){return o.gt(0x3d4ccccd,abs(o.dot(plane(a,e),bd)));};bool nearly=parallel(previous);if(!nearly){selected=corner;nearly=parallel(corner);}
        if(!nearly){a.words[0]=corner*2+1;b.words[0]=(index+1)*2;const auto origin=vertex(a,corner);auto position=o.dot(bd,o.vsub(origin,bp));if(!(f(position)>=f(0x00800000))){--b.words[0];position=0;} /* fcmpu; bge 82ACCB54 */else if(o.all_gt(splat(position),length(b,index))){++b.words[0];position=length(b,index)[0];}store(out.words,ao,origin);store(out.words,bo,madd(bd,position,bp));return 1;}
        a.words[0]=(selected+1)*2;b.words[0]=(index+1)*2;const auto ap=vertex(a,selected),ad=edge(a,selected);const auto distance=o.dot(ad,o.vsub(bp,ap));
        if(!(f(distance)>=f(0x00800000))){ /* fcmpu; bge 82ACCC48 */ store(out.words,ao,ap);store(out.words,bo,bp);--a.words[0];--b.words[0];return 1;}
        const auto al=length(a,selected),bl=length(b,index);
        if(o.all_gt(splat(0x00800000),o.vsub(o.vadd(al,bl),splat(distance)))){store(out.words,ao,o.vmadd(ad,al,ap));store(out.words,bo,o.vmadd(bd,bl,bp));++a.words[0];++b.words[0];return 1;}
        if(o.all_gt(splat(0x00800000),o.vsub(al,splat(distance)))){store(out.words,ao,o.vmadd(ad,al,ap));store(out.words,bo,o.vsub(bp,o.vmul(bd,o.vsub(al,splat(distance)))));}
        else {store(out.words,ao,madd(ad,distance,ap));store(out.words,bo,bp);}
        if(o.all_gt(splat(0x00800000),o.vsub(bl,splat(distance)))){store(out.words,ao+4,o.vsub(ap,o.vmul(ad,o.vsub(bl,splat(distance)))));store(out.words,bo+4,o.vmadd(bd,bl,bp));}
        else{store(out.words,ao+4,ap);store(out.words,bo+4,madd(bd,distance,bp));}return 2;
    }
    std::uint32_t containment_dot(V a,V b)const{return o.madd(a[2],b[2],o.madd(a[0],b[0],o.mul(a[1],b[1])));}
    // 82ACCEF0 / 82ACD7D8. Quad outer loop and independent containment FMAs.
    bool specialized(FeaturePrism& out,const MaximumFeature& a,const MaximumFeature& b,V normal,bool first)const{
        out.words[132]=0;
        const auto add=[&](V p){const auto pa=project(a,p),pb=project(b,p);append(out,first?pa:pb,first?pb:pa);};
        for(unsigned i=0;i<4;++i)for(unsigned j=0;j<b.count();++j){const auto ap=vertex(a,i),bp=vertex(b,j),ad=edge(a,i),bd=edge(b,j),an=plane(a,i);const auto den=o.dot(bd,an),offset=o.dot(o.vsub(ap,bp),an);const auto point=madd(bd,o.mul(o.reciprocal2(den),offset),bp);const auto along=o.dot(o.vsub(point,ap),ad);
            if(o.gt(abs(den),threshold)&&!o.gt(abs(offset),abs(o.mul(length(b,j)[0],den)))&&!o.gt(0,o.mul(offset,den))&&!o.gt(along,length(a,i)[0])&&!o.gt(0,along))add(point);}
        for(unsigned side=0;side<2;++side){const auto& source=side?b:a;const auto& target=side?a:b;for(unsigned c=0;c<source.count();++c){const auto origin=vertex(source,c);const auto distance=containment_dot(o.vsub(vertex(target,0),origin),normal);auto point=madd(normal,distance,origin);point[3]=one;bool inside=true;
                for(unsigned j=0;j<target.count();++j)if(!o.gt(0,containment_dot(o.vsub(point,vertex(target,j)),plane(target,j)))){inside=false;break;}if(inside)add(point);}}
        return out.words[132]!=0;
    }
    // General branch 82ACE3D8..82ACE960. Distances come from vmsum3 (vector
    // backend); every scalar step after lfs is FPU: fcmpu with native unordered
    // polarity, fmuls for the sign-change product, fsubs/fdivs for crossings.
    unsigned faces(FeaturePrism& out,MaximumFeature& a,MaximumFeature& b)const{
        std::array<std::uint32_t,8> masks{};unsigned nearest_corner=0,nearest_edge=0;bool edge_a=false;float largest=f(0xff7fffff);out.words[132]=0;
        const auto distance=[&](const MaximumFeature& face,unsigned e,V p){return o.dot(plane(face,e),o.vsub(p,vertex(face,e)));};
        const auto fmuls=[&](std::uint32_t x,std::uint32_t y){return q.feature.scalar.multiply(f(x),f(y));};
        for(unsigned e=0;e<a.count();++e){auto previous=b.count()-1;auto prev=distance(a,e,vertex(b,previous));auto minimum=prev;auto corner=previous;
            for(unsigned c=0;c<b.count();++c){const auto d=distance(a,e,vertex(b,c));
                if(!(f(d)>=f(minimum))){minimum=d;corner=c;}                 // fcmpu; bge
                if(f(d)>0.f)masks[c]|=0x20000000;                            // fcmpu; ble
                if(!(fmuls(d,prev)>0.f))masks[previous]|=1u<<e;              // fmuls; fcmpu; bgt
                previous=c;prev=d;}
            if(f(minimum)>largest){largest=f(minimum);nearest_corner=corner;nearest_edge=e;edge_a=true;}}
        for(unsigned c=0;c<b.count();++c)if(!(masks[c]&0x20000000)){const auto p=vertex(b,c);append(out,project(a,p),p);}if(out.words[132]==b.count())return 1;
        for(unsigned e=0;e<b.count();++e){auto previous=a.count()-1;auto prev=distance(b,e,vertex(a,previous));auto minimum=prev;auto corner=previous;
            for(unsigned c=0;c<a.count();++c){const auto d=distance(b,e,vertex(a,c));
                if(!(f(d)>=f(minimum))){minimum=d;corner=c;}
                if(f(d)>0.f)masks[c]|=0x40000000;
                if(!(fmuls(d,prev)>0.f)&&(masks[e]&(1u<<previous))){
                    const float difference=q.feature.scalar.add(f(prev),-f(d)); // fsubs 82ACE6E0
                    if(std::fabs(difference)>f(0x00800000)){                  // fabs; fcmpu; ble
                        const auto inverse=div(one,u(difference));            // fdivs
                        const auto amount=o.scaled(o.vmul(length(a,previous),splat(prev)),inverse);
                        const auto point=o.vmadd(edge(a,previous),amount,vertex(a,previous));append(out,point,project(b,point));}}
                previous=c;prev=d;}
            if(f(minimum)>largest){largest=f(minimum);nearest_corner=corner;nearest_edge=e;edge_a=false;}}
        for(unsigned c=0;c<a.count();++c)if(!(masks[c]&0x40000000)){const auto p=vertex(a,c);append(out,p,project(b,p));}
        if(!out.words[132]){out.words[132]=edge_a?corner_edge(out,b,a,nearest_corner,nearest_edge,false):corner_edge(out,a,b,nearest_corner,nearest_edge,true);
            const auto delta=o.vsub(load(out.words,64),load(out.words,0));const auto size=magnitude(delta);
            if(f(size)>f(0x00800000)){store(out.words,128,o.scaled(delta,div(one,size)));out.words[133]=1;}} // fcmpu; ble 82ACE91C
        return 1;
    }
};
}

void box_feature(const GpInstance& gp,std::uint32_t mode,const V& direction,MaximumFeature& out,const V& incoming,std::uint32_t normal_threshold,QueryOps q){
    const K k(q,0); /* threshold unused here */const auto& o=k.o;const auto centre=load(gp.words,0);const std::array<V,3> axes{load(gp.words,4),load(gp.words,8),load(gp.words,12)};const std::array<std::uint32_t,3> extents{gp.words[28],gp.words[29],gp.words[30]};
    constexpr unsigned other[3][2]={{1,2},{0,2},{0,1}};constexpr int signs[4][2]={{1,1},{1,-1},{-1,-1},{-1,1}};unsigned small=0,small_axis=0,large=0;
    // 82AD7AEC..7B60: fcmpu; bge -> large, so an unordered |dot| counts as near (small).
    for(unsigned i=0;i<3;++i)if(!(f(k.abs(o.dot(direction,axes[i])))>=f(0x3e4ccccd))){++small;small_axis=i;}else large=i;
    // 82AD8298/82AD84AC: half extent * (+/-1.0 from table 83044260) through vmulfp, not a sign flip.
    const auto signed_half=[&](unsigned i,int s){return o.mul(extents[i],s>0?one:0xbf800000u);};
    if(small==2){const auto sign=f(o.dot(axes[large],direction))>0.f?one:0xbf800000u; /* fcmpu; ble (82AD7B94) */const auto fc=k.madd(axes[large],o.mul(extents[large],sign),centre);const auto winding=large==1?flip(sign):sign;const auto uaxis=other[large][0],vaxis=other[large][1];
        const auto pu=o.scaled(axes[uaxis],extents[uaxis]),nu=negate(pu),pv=o.scaled(axes[vaxis],extents[vaxis]),nv=negate(pv);
        const auto edge_plane=[&](V axis){auto p=mode?o.cross(axis,direction):o.cross(direction,axis);if(f(o.dot(p,p))>f(0x34000000))p=k.norm(p);return p;}; /* fcmpu; ble (82AD7D14) */const auto p=edge_plane(axes[vaxis]),r=edge_plane(axes[uaxis]);
        const std::array<V,4> points{o.vadd(o.vadd(fc,pu),pv),o.vadd(o.vadd(fc,pu),nv),o.vadd(o.vadd(fc,nu),nv),o.vadd(o.vadd(fc,nu),pv)};
        const bool forward=static_cast<std::uint32_t>(f(winding)<0)==mode;const std::array<unsigned,4> indices=forward?std::array<unsigned,4>{0,1,2,3}:std::array<unsigned,4>{0,3,2,1};
        const std::array<V,4> dirs=forward?std::array<V,4>{negate(axes[vaxis]),negate(axes[uaxis]),axes[vaxis],axes[uaxis]}:std::array<V,4>{negate(axes[uaxis]),negate(axes[vaxis]),axes[uaxis],axes[vaxis]};
        const std::array<V,4> planes=forward?std::array<V,4>{negate(p),negate(r),p,r}:std::array<V,4>{negate(r),negate(p),r,p};
        for(unsigned i=0;i<4;++i){store(out.words,4+16*i,points[indices[i]]);store(out.words,8+16*i,dirs[i]);store(out.words,12+16*i,planes[i]);store(out.words,16+16*i,splat(o.mul(extents[(i%2==0)==forward?vaxis:uaxis],0x40000000)));}
        store(out.words,132,o.scaled(axes[large],flip(winding)));out.words[140]=4;
    }else{
        V best{};std::uint32_t score=0;const unsigned count=small==1?4:8;
        for(unsigned i=0;i<count;++i){V p;if(small==1){const auto uaxis=other[small_axis][0],vaxis=other[small_axis][1];p=k.madd(axes[vaxis],signed_half(vaxis,signs[i][1]),k.madd(axes[uaxis],signed_half(uaxis,signs[i][0]),centre));}
            else p=k.madd(axes[2],signed_half(2,signs[i%4][1]),k.madd(axes[1],signed_half(1,signs[i%4][0]),k.madd(axes[0],signed_half(0,i>3?1:-1),centre)));
            const auto d=o.dot(p,direction);if(i==0||f(d)>f(score)){best=p;score=d;}} /* fcmpu; ble (82AD82B8, 82AD84D4) */
        if(small==1){std::array<std::uint32_t,16> scratch{};store(scratch,8,incoming);initialize_feature_segment_candidate(scratch,o.vsub(best,o.scaled(axes[small_axis],extents[small_axis])),k.madd(axes[small_axis],extents[small_axis],best),normal_threshold,q); /* inline init reads live 830BDD40 (82AD833C) */std::copy(scratch.begin(),scratch.end(),out.words.begin()+4);out.words[140]=1;}
        else {store(out.words,136,best);out.words[140]=0;}
    }out.words[0]=0;
}
SeparatingDirection triangle_box(const GpInstance& triangle,const GpInstance& box,QueryOps q){
    const K k(q,0); /* threshold unused here */const auto& o=k.o;SeparatingDirection r;r.axis_count=13;r.axes[0]=load(triangle.words,4);
    for(unsigned i=0;i<3;++i)r.axes[1+i]=load(box.words,12-4*i);
    for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j){const auto c=o.cross(load(triangle.words,16+4*i),load(box.words,16+4*j));r.axes[4+3*i+j]=o.scaled(c,o.rsqrt(o.dot(c,c),1));}
    const std::array<V,3> ext{o.scaled(load(box.words,4),box.words[28]),o.scaled(load(box.words,8),box.words[29]),o.scaled(load(box.words,12),box.words[30])};
    std::uint32_t best=0;bool flipped=false;
    for(unsigned i=0;i<13;++i){const auto axis=r.axes[i];const auto p0=o.dot(load(triangle.words,0),axis),p1=o.dot(load(triangle.words,8),axis),p2=o.dot(load(triangle.words,12),axis);const auto low=q.vector_min(p0,q.vector_min(p1,p2)),high=q.vector_max(p0,q.vector_max(p1,p2));const auto centre=o.dot(load(box.words,0),axis);const auto radius=o.add(o.add(k.abs(o.dot(ext[0],axis)),k.abs(o.dot(ext[1],axis))),k.abs(o.dot(ext[2],axis)));const auto forward=o.sub(low,o.add(centre,radius)),reverse=o.sub(o.sub(centre,radius),high);const bool flip_axis=o.gt(forward,reverse);const auto sep=flip_axis?forward:reverse;
        if(i==0||o.gt(sep,best)){best=sep;r.selected=i;flipped=flip_axis;}}
    // 82ACFE60: the normal is axis * (+/-1.0) through vmulfp (vsel of
    // vcsxwfp 1/-1), not a sign-bit flip, so FTZ policies flush here too.
    r.separation=splat(best);r.normal=o.scaled(r.axes[r.selected],flipped?0xbf800000u:one);r.flipped=flipped;return r;
}
SeparatingDirection box_box(const GpInstance& a,const GpInstance& b,QueryOps q){
    // 82ACF448..F948: six face axes, nine edge crosses, repeated last cross.
    // Crosses use raw vrsqrtefp, with NO refinement or parallel-axis repair.
    const K k(q,0);const auto& o=k.o;SeparatingDirection r;r.axis_count=16;
    for(unsigned i=0;i<3;++i){r.axes[i]=load(a.words,12-4*i);r.axes[3+i]=load(b.words,12-4*i);}
    for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j){const auto axis=o.cross(load(a.words,16+4*i),load(b.words,16+4*j));
        r.axes[6+3*i+j]=o.scaled(axis,q.feature.reciprocal_sqrt_estimate(o.dot(axis,axis)));}
    r.axes[15]=r.axes[14];
    std::array<V,3> ea,eb;for(unsigned i=0;i<3;++i){ea[i]=o.scaled(load(a.words,4+4*i),a.words[28+i]);eb[i]=o.scaled(load(b.words,4+4*i),b.words[28+i]);}
    std::uint32_t best=0;bool flipped=false;
    for(unsigned i=0;i<16;++i){const auto axis=r.axes[i];const auto ac=o.dot(load(a.words,0),axis),bc=o.dot(load(b.words,0),axis);
        const auto ar=o.add(o.add(k.abs(o.dot(ea[0],axis)),k.abs(o.dot(ea[1],axis))),k.abs(o.dot(ea[2],axis)));
        const auto br=o.add(o.add(k.abs(o.dot(eb[0],axis)),k.abs(o.dot(eb[1],axis))),k.abs(o.dot(eb[2],axis)));
        const auto forward=o.sub(o.sub(ac,ar),o.add(bc,br)),reverse=o.sub(o.sub(bc,br),o.add(ac,ar));
        const bool flip_axis=o.gt(forward,reverse);const auto score=flip_axis?forward:reverse;
        if(i==0||o.gt(score,best)){best=score;r.selected=i;flipped=flip_axis;}
    }
    r.separation=splat(best);r.normal=o.scaled(r.axes[r.selected],flipped?0xbf800000u:one);r.flipped=flipped;return r;
}
std::uint32_t prism(FeaturePrism& out,MaximumFeature& a,MaximumFeature& b,const V& normal,std::uint32_t normal_threshold,QueryOps q){
    const K k(q,normal_threshold);if(a.count()>8||b.count()>8)throw std::length_error("Feature edge capacity");
    if(a.count()==1&&b.count()==1)return k.segments(out,a,b,normal);
    if(a.count()==1&&b.count()>1)return k.segment_face(out,b,a,normal,false);
    if(b.count()==1&&a.count()>1)return k.segment_face(out,a,b,normal,true);
    if(a.count()==4&&(b.count()==3||b.count()==4)){if(k.specialized(out,a,b,normal,true))return 1;}
    else if(a.count()==3&&b.count()==4){if(k.specialized(out,b,a,normal,false))return 1;}
    if(a.count()>1&&b.count()>1)return k.faces(out,a,b);
    throw std::domain_error("Expanded prism called with a point feature");
}
}
