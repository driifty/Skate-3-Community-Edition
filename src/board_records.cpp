#include "skate3/board_records.hpp"
#include "feature_vmx.hpp"
#include "skate3/rotation_probe.hpp"
#include <cmath>
#include <stdexcept>
namespace skate3::research {
PrimitiveMoments sphere_capsule_moments(std::uint32_t radius,std::uint32_t axial_half,bool capsule,QueryOps q){
    using namespace vmx;const auto& s=q.feature.scalar;
    const auto mul=[&](auto a,auto b){return u(s.multiply(f(a),f(b)));};
    const auto add=[&](auto a,auto b){return u(s.add(f(a),f(b)));};
    const auto madd=[&](auto a,auto b,auto c){return u(s.fused_multiply_add(f(a),f(b),f(c)));};
    const auto div=[&](auto a,auto b){return u(q.feature.scalar_divide(f(a),f(b)));};
    const auto greater=[&](auto a,auto b){return f(add(a,flip(b)))>=0.f?a:b;};
    radius=greater(radius,0x33d6bf95);auto volume=mul(mul(mul(radius,radius),radius),0x40860a92);
    auto longitudinal=mul(mul(radius,radius),0x3ecccccd),transverse=longitudinal;
    if(capsule){radius=greater(radius,mul(axial_half,0x3d4ccccd));const auto squared=mul(axial_half,axial_half);
        auto numerator=madd(radius,0x3fcccccd,mul(axial_half,0x3f400000));numerator=madd(numerator,radius,mul(squared,0x40800000));numerator=madd(numerator,radius,mul(squared,axial_half));
        transverse=div(numerator,madd(radius,0x40800000,mul(axial_half,0x40400000)));longitudinal=mul(mul(radius,radius),0x3ecccccd);
        volume=mul(mul(mul(madd(radius,0x3faaaaab,mul(axial_half,0x40000000)),radius),radius),0x40490fdb);
    }
    return {{transverse,transverse,longitudinal},volume};
}
namespace {
using namespace vmx;
V load(const auto& a,std::size_t n){return {a[n],a[n+1],a[n+2],a[n+3]};}
void store(auto& a,std::size_t n,V v){std::copy(v.begin(),v.end(),a.begin()+n);}
BoardPose identity(){return {V{one,0,0,0},V{0,one,0,0},V{0,0,one,0},V{}};}
// Scalar lane of XMVectorSinCos 82473A08. Exact multiplication tree and
// polynomial coefficient words at 822F97C0..822F9860, not host sin/cos.
std::array<std::uint32_t,2> sincos_word(std::uint32_t angle,const Ops& o){
    const auto t=f(o.mul(angle,0x3e22f983));
    const auto floor=std::floor(t);const auto fraction=t-floor;
    const auto turns=fraction>.5f||(fraction==.5f&&std::fmod(floor,2.f)!=0.f)?floor+1.f:floor;
    const auto x=o.madd(0xc0c90fdb,u(turns),angle),x2=o.mul(x,x),x3=o.mul(x2,x),x4=o.mul(x2,x2),x5=o.mul(x3,x2),x6=o.mul(x3,x3),x7=o.mul(x4,x3),x8=o.mul(x4,x4),x9=o.mul(x5,x4),x10=o.mul(x5,x5),x11=o.mul(x6,x5),x12=o.mul(x6,x6);
    const std::array<std::uint32_t,11> odd{x3,x5,x7,x9,x11,o.mul(x7,x6),o.mul(x8,x7),o.mul(x9,x8),o.mul(x10,x9),o.mul(x11,x10),o.mul(x12,x11)};
    const std::array<std::uint32_t,11> even{x2,x4,x6,x8,x10,x12,o.mul(x7,x7),o.mul(x8,x8),o.mul(x9,x9),o.mul(x10,x10),o.mul(x11,x11)};
    constexpr std::uint32_t sc[]{0xbe2aaaab,0x3c088889,0xb9500d01,0x3638ef1d,0xb2d7322b,0x2f309231,0xab573f9f,0x274a963c,0xa317a4da,0x1eb8dc78,0x9a3b0da1};
    constexpr std::uint32_t cc[]{0xbf000000,0x3d2aaaab,0xbab60b61,0x37d00d01,0xb493f27e,0x310f76c8,0xad49cba5,0x29573f9f,0xa53413c3,0x20f2a15d,0x9c8671cb};
    auto s=x,c=one;for(unsigned i=0;i<11;++i){s=o.madd(sc[i],odd[i],s);c=o.madd(cc[i],even[i],c);}return {s,c};
}
std::uint32_t cosine_word(std::uint32_t angle,const Ops& o){
    // Standalone cosine 82473930 uses a different even-power tree.
    const auto t=f(o.mul(angle,0x3e22f983));const auto fl=std::floor(t),d=t-fl;
    const auto turns=d>.5f||(d==.5f&&std::fmod(fl,2.f)!=0.f)?fl+1.f:fl;
    const auto x=o.madd(0xc0c90fdb,u(turns),angle),x2=o.mul(x,x),x4=o.mul(x2,x2),x6=o.mul(x4,x2),x8=o.mul(x4,x4),x10=o.mul(x6,x4),x12=o.mul(x6,x6),x14=o.mul(x8,x6),x16=o.mul(x8,x8),x18=o.mul(x10,x8),x20=o.mul(x10,x10),x22=o.mul(x12,x10);
    const std::array<std::uint32_t,11> powers{x2,x4,x6,x8,x10,x12,x14,x16,x18,x20,x22};
    constexpr std::uint32_t coefficients[]{0xbf000000,0x3d2aaaab,0xbab60b61,0x37d00d01,0xb493f27e,0x310f76c8,0xad49cba5,0x29573f9f,0xa53413c3,0x20f2a15d,0x9c8671cb};
    auto result=one;for(unsigned i=0;i<11;++i)result=o.madd(coefficients[i],powers[i],result);return result;
}
BoardPose rx(std::uint32_t angle,const Ops& o){const auto sc=sincos_word(angle,o);return {V{one,0,0,0},V{0,sc[1],sc[0],0},V{0,flip(sc[0]),sc[1],0},V{}};}
BoardPose ry(std::uint32_t angle,const Ops& o){const auto sc=sincos_word(angle,o);return {V{sc[1],0,flip(sc[0]),0},V{0,one,0,0},V{sc[0],0,sc[1],0},V{}};}
BoardPose compose(const BoardPose& a,const BoardPose& b,const Ops& o){
    BoardPose result;for(unsigned j=0;j<4;++j){const auto first=j==3?o.vmadd(a[0],splat(b[j][0]),a[3]):o.scaled(a[0],b[j][0]);result[j]=o.vmadd(a[2],splat(b[j][2]),o.vmadd(a[1],splat(b[j][1]),first));}return result;
}
// Matrix->quaternion helpers 82C00940 / 82C00AF0 / 82BD3A10 share this
// candidate selection and two-refinement operation graph (including all signs).
V quaternion(const BoardPose& m,const Ops& o){
    const auto a=m[0][0],b=m[1][1],c=m[2][2];std::uint32_t sum;V companion;unsigned dominant;
    const auto x=o.sub(m[1][2],m[2][1]),y=o.sub(m[2][0],m[0][2]),z=o.sub(m[0][1],m[1][0]);
    if(o.gt(o.add(o.add(a,b),c),0)){sum=o.add(o.add(a,b),o.add(c,one));companion={x,y,z,0};dominant=3;}
    else if(o.gt(a,b)&&o.gt(a,c)){sum=o.add(o.sub(a,b),o.add(o.sub(0,c),one));companion={0,o.add(m[1][0],m[0][1]),o.add(m[2][0],m[0][2]),x};dominant=0;}
    else if(o.gt(b,c)){sum=o.add(o.add(o.sub(0,a),b),o.add(o.sub(0,c),one));companion={o.add(m[1][0],m[0][1]),0,o.add(m[2][1],m[1][2]),y};dominant=1;}
    else{sum=o.add(o.sub(o.sub(0,a),b),o.add(c,one));companion={o.add(m[2][0],m[0][2]),o.add(m[2][1],m[1][2]),0,z};dominant=2;}
    const auto inverse=o.rsqrt(sum,2);auto result=o.scaled(companion,o.mul(inverse,half));result[dominant]=o.mul(o.mul(sum,inverse),half);return result;
}
std::array<std::uint32_t,16> frames(const BoardPose& parent,const Ops& o){
    std::array<std::uint32_t,16> result{};result[3]=one;store(result,8,quaternion(parent,o));store(result,12,parent[3]);return result;
}
InertiaWords mass_inertia(std::uint32_t radius,std::uint32_t axial_half,std::uint32_t mass,std::uint32_t max_angular,bool capsule,QueryOps q){
    const Ops o{q.feature};const auto& s=q.feature.scalar;
    const auto mul=[&](auto a,auto b){return u(s.multiply(f(a),f(b)));};
    const auto div=[&](auto a,auto b){return u(q.feature.scalar_divide(f(a),f(b)));};
    const auto m=sphere_capsule_moments(radius,axial_half,capsule,q);
    if(f(mass)<f(0x00800000))mass=m.volume;
    const auto inv_xy=o.reciprocal2(mul(m.moments[0],mass)),inv_z=o.reciprocal2(mul(m.moments[2],mass));
    const auto smallest=f(inv_xy)<f(inv_z)?inv_xy:inv_z;
    return {inv_xy,inv_xy,inv_z,0,div(one,mass),div(one,smallest),0x7f7fffff,max_angular,0,0};
}
}
namespace {
std::uint32_t rust_dot4(const VectorWords& a,const VectorWords& b){float sum=f(a[0])*f(b[0]);for(unsigned i=1;i<4;++i)sum=sum+f(a[i])*f(b[i]);return u(sum);}
}
BoardRecordOps reference_board_record_candidate(){return {reference_query_candidate(),reference_rotation_candidate().dot4};}
BoardRecordOps rust_policy_board_record_candidate(){return {rust_policy_query_candidate(),rust_dot4};}
BoardSettingsWords pack_board_settings(const BoardSettings& s){
    return {u(s.deck_mid_length),u(s.wheel_x_distance),u(s.truck_z_front),u(s.truck_z_back),u(s.truck_y),u(s.truck_axis_degrees),u(s.truck_twist_velocity_degrees),u(s.truck_twist_angle_degrees),u(s.wheel_swing_velocity_degrees),u(s.wheel_radius),u(s.wheel_mass),u(s.mass_factor),u(s.truck_mass),u(s.truck_radius_scalar),u(s.truck_half_height_scalar),s.truck_collisions?1u:0u,s.linear_truck_drives?1u:0u,s.hard_linear_drives?1u:0u,u(s.angular_displacement),u(s.angular_damping),u(s.angular_strength),s.wheel_material.static_friction,s.wheel_material.dynamic_friction,s.wheel_material.restitution,s.truck_material.static_friction,s.truck_material.dynamic_friction,s.truck_material.restitution};
}
BoardSettings unpack_board_settings(const BoardSettingsWords& w){
    BoardSettings s; s.deck_mid_length=f(w[0]);s.wheel_x_distance=f(w[1]);s.truck_z_front=f(w[2]);s.truck_z_back=f(w[3]);s.truck_y=f(w[4]);s.truck_axis_degrees=f(w[5]);s.truck_twist_velocity_degrees=f(w[6]);s.truck_twist_angle_degrees=f(w[7]);s.wheel_swing_velocity_degrees=f(w[8]);s.wheel_radius=f(w[9]);s.wheel_mass=f(w[10]);s.mass_factor=f(w[11]);s.truck_mass=f(w[12]);s.truck_radius_scalar=f(w[13]);s.truck_half_height_scalar=f(w[14]);s.truck_collisions=w[15]!=0;s.linear_truck_drives=w[16]!=0;s.hard_linear_drives=w[17]!=0;s.angular_displacement=f(w[18]);s.angular_damping=f(w[19]);s.angular_strength=f(w[20]);s.wheel_material={w[21],w[22],w[23]};s.truck_material={w[24],w[25],w[26]};return s;
}
BoardRecords build_board_records(const BoardSettings& s,BoardRecordOps backend){
    const auto q=backend.query;
    if(!q.feature.scalar_divide||!q.feature.reciprocal_estimate)throw std::invalid_argument("Board records need division/reciprocal policy");
    const Ops o{q.feature};BoardRecords result;
    const auto scalar_mul=[&](float a,float b){return u(q.feature.scalar.multiply(a,b));};
    const auto front=u(q.feature.scalar.fused_multiply_add(s.deck_mid_length,.5f,s.truck_z_front));
    const auto back=flip(u(q.feature.scalar.fused_multiply_add(s.deck_mid_length,.5f,s.truck_z_back)));
    for(auto& p:result.parts)p.pose=identity();
    for(unsigned i=0;i<6;++i)result.parts[i].pose[3]={i<4?u(i%2?s.wheel_x_distance:-s.wheel_x_distance):0,u(s.truck_y),(i==0||i==1||i==4)?front:back,0};
    result.parts[5].pose=ry(0x3fc90fdb,o);result.parts[5].pose[3]={0,u(s.truck_y),back,0};
    const auto angle=scalar_mul(s.truck_axis_degrees,f(0x3c8efa35));
    result.truck_bases={compose(rx(angle,o),ry(0x3fc90fdb,o),o),compose(rx(flip(angle),o),ry(0xbfc90fdb,o),o)};
    result.truck_bases[0][3]={0,u(s.truck_y),back,0};result.truck_bases[1][3]={0,u(s.truck_y),front,0};
    const auto truck_radius=scalar_mul(f(scalar_mul(s.wheel_radius,s.truck_radius_scalar)),.5f);
    const auto truck_half=scalar_mul(f(scalar_mul(s.wheel_x_distance,s.truck_half_height_scalar)),.5f);
    for(unsigned i=0;i<7;++i){auto& part=result.parts[i];part.orientation=quaternion(part.pose,o);
        if(i<4){part.local_volume=sphere_gp_instance(V{},u(s.wheel_radius),1,0);part.inertia=mass_inertia(u(s.wheel_radius),0,scalar_mul(s.wheel_mass,s.mass_factor),0x476a5fff,false,q);part.material=s.wheel_material;part.enabled=true;}
        else if(i<6){capsule_gp_instance(V{},V{0,0,one,0},truck_half,truck_radius,1,0,nullptr,part.local_volume,q);part.inertia=mass_inertia(truck_radius,truck_half,scalar_mul(s.truck_mass,s.mass_factor),0x7f7fffff,true,q);part.material=s.truck_material;part.enabled=s.truck_collisions;}
    }
    const auto twist_angle=scalar_mul(s.truck_twist_angle_degrees,f(0x3c8efa35));
    const auto velocity=[&](float degrees){return scalar_mul(f(scalar_mul(degrees,f(0x3c8efa35))),f(0x426fffff));};
    std::array<std::uint32_t,16> tp{},wp{};tp[8]=velocity(s.truck_twist_velocity_degrees);tp[11]=twist_angle;tp[12]=one;tp[13]=cosine_word(twist_angle,o);tp[15]=1;
    wp[9]=velocity(s.wheel_swing_velocity_degrees);wp[12]=wp[13]=one;wp[14]=3;
    const auto wheel_q=quaternion(rx(0x3fc90fdb,o),o);
    constexpr unsigned bindings[6][2]={{6,4},{6,5},{4,0},{4,1},{5,2},{5,3}};
    for(unsigned i=0;i<6;++i){auto& j=result.joints[i];j.definition_body_0=bindings[i][0];j.definition_body_1=bindings[i][1];j.parameters=i<2?tp:wp;
        if(i<2){const auto fr=frames(result.truck_bases[1-i],o);std::copy(fr.begin(),fr.end(),j.frames.begin());std::copy_n(fr.begin()+8,4,j.frames.begin()+16);}
        else{store(j.frames,0,wheel_q);store(j.frames,8,wheel_q);store(j.frames,16,wheel_q);j.frames[14]=u(i%2?-s.wheel_x_distance:s.wheel_x_distance);}}
    std::array<std::uint32_t,8> dp{};
    if(s.linear_truck_drives){dp[2]=0x48afc7ff;dp[3]=s.hard_linear_drives?2u:1u;dp[0]=s.hard_linear_drives?0x45bb7fff:0x47c35000;if(!s.hard_linear_drives)dp[1]=o.mul(o.mul(0x47c35000,o.rsqrt(0x47c35000,2)),0x40000000);}
    dp[4]=scalar_mul(s.angular_displacement,f(0x426fffff));dp[5]=u(s.angular_damping);dp[6]=scalar_mul(s.angular_strength,f(0x4560fffe));dp[7]=2;
    for(unsigned i=0;i<2;++i){result.drives[i].body_a=4+i;result.drives[i].body_b=6;result.drives[i].parameters=dp;}
    set_truck_drive_frames(result,{0,0},backend);return result;
}
void set_truck_drive_frames(BoardRecords& r,const std::array<std::uint32_t,2>& targets,BoardRecordOps backend){
    const auto q=backend.query;const Ops o{q.feature};
    std::array<BoardPose,2> transformed{compose(r.truck_bases[0],rx(flip(targets[0]),o),o),compose(r.truck_bases[1],rx(targets[1],o),o)};
    for(unsigned i=0;i<2;++i)r.drives[i].frames=frames(transformed[1-i],o);
}
void prepare_truck_drives(BoardRecords& r,const std::array<std::uint32_t,2>& targets,BoardRecordOps backend){
    if(!backend.dot4)throw std::invalid_argument("Board drive preparation needs explicit dot4");
    set_truck_drive_frames(r,targets,backend);const Ops o{backend.query.feature};
    for(auto& drive:r.drives){auto& frame=drive.frames;
        for(unsigned n:{0u,8u}){auto quat=load(frame,n);const auto squared=backend.dot4(quat,quat);store(frame,n,o.scaled(quat,o.rsqrt(squared,2)));}}
}
}
