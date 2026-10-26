#include "skate3/board_records.hpp"
#include "skate3/deck_lab.hpp"
#include <bit>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iomanip>
using namespace skate3;
using namespace skate3::research;
namespace {
unsigned checks{};
void check(bool x,const char* why){++checks;if(!x)throw std::runtime_error(why);}
float f(std::uint32_t w){return std::bit_cast<float>(w);}
std::uint32_t u(float x){return std::bit_cast<std::uint32_t>(x);}
void near(float a,float b,float e,const char* why){check(std::abs(a-b)<=e,why);}
BoardSettings fixture(){ // Synthetic dimensions/tuning; no retail tuning defaults.
    BoardSettings s;s.deck_mid_length=.6f;s.wheel_x_distance=.1f;s.truck_z_front=s.truck_z_back=-.05f;s.truck_y=-.06f;s.truck_axis_degrees=0;
    s.truck_twist_velocity_degrees=60;s.truck_twist_angle_degrees=15;s.wheel_swing_velocity_degrees=1000;
    s.wheel_radius=.03f;s.wheel_mass=.1f;s.mass_factor=2;s.truck_mass=.5f;s.truck_radius_scalar=.5f;s.truck_half_height_scalar=1;
    s.truck_collisions=true;s.angular_displacement=10;s.angular_strength=12;return s;
}
void analytic(BoardRecordOps ops){
    const auto s=fixture();const auto r=build_board_records(s,ops);
    check(pack_board_settings(unpack_board_settings(pack_board_settings(s)))==pack_board_settings(s),"Settings round trip preserves words");
    constexpr unsigned bindings[6][2]={{6,4},{6,5},{4,0},{4,1},{5,2},{5,3}};
    for(unsigned i=0;i<6;++i){const auto& j=r.joints[i];check(j.definition_body_0==bindings[i][0]&&j.definition_body_1==bindings[i][1],"Native six-joint definition order");check(j.live_body_a()==bindings[i][1]&&j.live_body_b()==bindings[i][0],"Live A reverses definition pair");check(j.parameters[14]==(i<2?0u:3u)&&j.parameters[15]==(i<2?1u:0u),"Native swing/twist modes");}
    for(unsigned i=0;i<4;++i){const auto& p=r.parts[i];check(p.local_volume.type()==GpType::sphere&&p.enabled,"Wheel is enabled sphere");check(p.local_volume.words[32]==u(s.wheel_radius),"Wheel radius from caller");near(f(p.inertia[4]),1.f/(s.wheel_mass*s.mass_factor),1e-5f,"Wheel inverse mass");near(f(p.inertia[0]),1.f/(.4f*s.wheel_radius*s.wheel_radius*s.wheel_mass*s.mass_factor),.02f,"Analytic sphere moment");near(f(p.pose[3][0]),i%2?s.wheel_x_distance:-s.wheel_x_distance,0,"Wheel lateral placement");near(f(p.pose[3][2]),i<2?.25f:-.25f,1e-7f,"Wheel longitudinal placement");}
    for(unsigned i=4;i<6;++i){const auto& p=r.parts[i];check(p.local_volume.type()==GpType::capsule,"Truck is capsule");near(f(p.local_volume.words[32]),.0075f,1e-8f,"Truck native radius half factor");near(f(p.local_volume.words[28]),.05f,1e-8f,"Truck native axial half factor");near(f(p.inertia[4]),1,1e-6f,"Truck inverse mass");}
    for(unsigned i=0;i<2;++i){const auto& d=r.drives[i];check(d.body_a==4+i&&d.body_b==6,"Drive live truck/deck binding");check(d.parameters[3]==0&&d.parameters[7]==2,"Disabled linear/hard angular drive");const auto norm=[&](unsigned n){float v=0;for(unsigned j=0;j<4;++j)v+=f(d.frames[n+j])*f(d.frames[n+j]);return v;};near(norm(0),1,5e-6f,"Prepared child quaternion normalized");near(norm(8),1,5e-6f,"Prepared parent quaternion normalized");}
    const auto before=r;auto steering=r;prepare_truck_drives(steering,{u(.1f),u(-.2f)},ops);check(steering.drives[0].frames!=before.drives[0].frames&&steering.drives[1].frames!=before.drives[1].frames,"Both explicit steering targets reach frames");
    auto missing=ops;missing.dot4=nullptr;bool threw=false;try{auto copy=r;prepare_truck_drives(copy,{0,0},missing);}catch(const std::invalid_argument&){threw=true;}check(threw,"Missing normalization arithmetic rejected");
}
void write(std::ofstream& out,const auto& w){for(auto x:w){const char bytes[4]={static_cast<char>(x&255),static_cast<char>((x>>8)&255),static_cast<char>((x>>16)&255),static_cast<char>((x>>24)&255)};out.write(bytes,4);}}
void records(std::ofstream& out,const BoardRecords& r){
    for(const auto& j:r.joints){write(out,std::array{j.definition_body_0,j.definition_body_1});write(out,j.parameters);write(out,j.frames);}
    for(const auto& p:r.parts){for(const auto& row:p.pose)write(out,row);write(out,p.orientation);write(out,p.inertia);}
    for(const auto& d:r.drives){write(out,std::array{static_cast<std::uint32_t>(d.body_a),static_cast<std::uint32_t>(d.body_b)});write(out,d.parameters);write(out,d.frames);}
}
void smoke(const std::filesystem::path& path){
    const auto profile=read_deck_profile(path);check(profile.board.has_value(),"Full-board profile required");
    CollisionAsset asset;Triangle t;t.points={Vec3{-100,0,-100},Vec3{0,0,100},Vec3{100,0,-100}};t.one_sided=t.has_edges=true;t.edges={0x20,0x20,0x20};asset.triangles.push_back(t);CollisionWorld world(std::move(asset));
    DeckLab lab(profile),replay(profile);lab.reset({0,1,0},{2,0,0});replay.reset({0,1,0},{2,0,0});
    check(lab.bodies().size()==7&&lab.volumes().size()==21,"Seven rigid bodies and 21 enabled query volumes");
    float low=100,high=-100,max_tilt=0;unsigned support=0,simultaneous=15;
    for(unsigned i=0;i<1200;++i){lab.tick(world);replay.tick(world);check(std::equal(lab.bodies().begin(),lab.bodies().end(),replay.bodies().begin()),"All seven body trajectories are repeatable");
        if(i>=600){const auto& b=lab.body();const auto y=f(b[5]);low=std::min(low,y);high=std::max(high,y);max_tilt=std::max(max_tilt,std::max(std::abs(f(b[20])),std::abs(f(b[22]))));
            unsigned mask=0;for(const auto& c:lab.last_contacts())if(c.body_a<4&&c.normal.y>.9f)mask|=1u<<c.body_a;support|=mask;simultaneous&=mask;}
    }
    // Analytic test tolerances, not runtime clamps or tuning.
    check(high-low<.002f,"Settled board height drift below 2 mm");check(max_tilt<.02f,"Settled deck roll/pitch stable");check(support==15&&simultaneous==15,"All four wheels support every sampled settled frame");
    for(unsigned i=0;i<4;++i)near(f(lab.bodies()[i][5]),profile.board->wheel_radius,.002f,"Every wheel center is one radius above floor");
    std::uint64_t hash=14695981039346656037ull;for(const auto& body:lab.bodies())for(auto word:body)for(unsigned j=0;j<4;++j){hash^=(word>>(j*8))&255;hash*=1099511628211ull;}
    std::cout<<std::setprecision(9)<<"BOARD_SMOKE ticks=1200 body_fnv64="<<std::hex<<hash<<std::dec<<" y="<<low<<".."<<high<<" max_tilt="<<max_tilt<<" wheel_support_mask="<<support<<'\n';
}
}
int main(int argc,char** argv){try{
    if(argc==4&&std::string(argv[1])=="--export-corpus"){
        auto p=read_deck_profile(argv[2]);if(!p.board)throw std::runtime_error("Expected full-board profile");std::ofstream out(argv[3],std::ios::binary);
        for(unsigned i=0;i<128;++i){auto s=*p.board;if(i){s.truck_twist_velocity_degrees+=static_cast<float>(i)/8;s.truck_twist_angle_degrees=static_cast<float>(i%48);s.wheel_swing_velocity_degrees*=i%2?.5f:1.5f;s.wheel_mass*=i%2?.5f:2.f;s.linear_truck_drives=(i%3)!=0;s.hard_linear_drives=(i%2)!=0;}write(out,pack_board_settings(s));}return out?0:1;
    }
    if(argc==5&&std::string(argv[1])=="--evaluate-corpus"){
        std::ifstream in(argv[2],std::ios::binary);std::ofstream out(argv[3],std::ios::binary);if(!in||!out)throw std::runtime_error("Cannot open corpus/output");BoardSettingsWords w;
        const auto ops=std::string(argv[4])=="rust"?rust_policy_board_record_candidate():reference_board_record_candidate();
        while(in.read(reinterpret_cast<char*>(w.data()),sizeof(w)))records(out,build_board_records(unpack_board_settings(w),ops));if(!in.eof()||in.gcount())throw std::runtime_error("Truncated board corpus");out.flush();return out?0:1;
    }
    if(argc==3&&std::string(argv[1])=="--smoke")smoke(argv[2]);else if(argc==1){analytic(reference_board_record_candidate());analytic(rust_policy_board_record_candidate());}else return 2;
    std::cout<<"PASS "<<checks<<" board record/assembly checks [candidate; not Xbox captures]\n";
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
