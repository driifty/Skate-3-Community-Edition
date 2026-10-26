#include "skate3/assets/game_data.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/board_records.hpp"
#include <bit>
#include <fstream>
#include <iostream>
using namespace skate3::assets;
using namespace skate3::research;
int main(int argc,char** argv){
    try{
        if(argc!=4){std::cerr<<"Usage: skate3_board_profile DB.big DECK_V1_PROFILE NEW_BOARD_PROFILE\n";return 2;}
        if(std::filesystem::exists(argv[3]))throw std::runtime_error("Refusing existing output profile");
        auto db=load_attrib_database(argv[1]);
        const auto value=[&](const char* cls,const char* name)->const AttribValue&{
            const auto* c=db.find_collection(cls,"default");if(!c)throw std::runtime_error(std::string("Missing collection ")+cls);
            const auto v=db.resolve_field(*c,name);if(!v||!v->value)throw std::runtime_error(std::string("Missing attribute ")+cls+"."+name);
            std::cout<<cls<<'.'<<name<<" key="<<std::hex<<attrib_hash64(name)<<" raw=";for(auto byte:v->value->raw)std::cout<<static_cast<unsigned>(byte)<<',';std::cout<<std::dec<<'\n';return *v->value;
        };
        const auto number=[&](const char* c,const char* n){return value(c,n).as_float();};
        const auto boolean=[&](const char* c,const char* n){const auto& v=value(c,n);if(v.raw.empty())throw std::runtime_error("Empty boolean");return v.raw.front()!=0;};
        BoardSettings s;
        s.deck_mid_length=number("physicsdeck","DeckMidLength");s.wheel_x_distance=number("physicswheels","WheelXDist");
        s.truck_z_front=number("physicstrucks","TruckZPosFront");s.truck_z_back=number("physicstrucks","TruckZPosBack");s.truck_y=number("physicstrucks","TruckYPos");s.truck_axis_degrees=number("physicstrucks","TruckRotationAxisAngle");
        s.truck_twist_velocity_degrees=number("physicstrucks","TruckTwistLimit");s.truck_twist_angle_degrees=number("physicstrucks","TruckTwistAngle");s.wheel_swing_velocity_degrees=number("physicswheels","WheelSwingLimit");
        s.wheel_radius=number("physicswheels","WheelRadius");s.wheel_mass=number("physicswheels","WheelMass");s.mass_factor=number("physics_world","SkateboardMassFactor");s.truck_mass=number("physicstrucks","TruckMass");s.truck_radius_scalar=number("physicstrucks","RadiusScalar");s.truck_half_height_scalar=number("physicstrucks","HalfHeightScalar");
        s.truck_collisions=boolean("physicstrucks","TruckEnableVolumeCollisions");s.linear_truck_drives=boolean("physicstrucks","UseTruckDrives");s.hard_linear_drives=boolean("physicsdeck","UseHardDrives");
        s.angular_displacement=number("physicstrucks_drives","Angular_Hard_Displacement");s.angular_damping=number("physicstrucks_drives","Angular_Hard_Damping");s.angular_strength=number("physicstrucks_drives","Angular_Hard_Strength");
        const auto bits=[](float x){return std::bit_cast<std::uint32_t>(x);};
        s.wheel_material={bits(number("physicswheels","WheelStaticFriction")),bits(number("physicswheels","WheelDynamicFriction")),bits(number("physicswheels","WheelRestitution"))};
        s.truck_material={bits(number("physicstrucks","TruckStaticFriction")),bits(number("physicstrucks","TruckDynamicFriction")),bits(number("physicstrucks","TruckRestitution"))};
        std::ifstream in(argv[2],std::ios::binary);std::vector<char> bytes{std::istreambuf_iterator<char>(in),{}};
        if(bytes.size()<8||std::string_view(bytes.data(),8)!="S3DECK01")throw std::runtime_error("Expected a legacy deck profile");
        bytes[7]='4';
        const auto append=[&](std::uint32_t w){for(unsigned j=0;j<4;++j)bytes.push_back(static_cast<char>((w>>(j*8))&255));};
        // Solver iterations = Simulation+176, written by 82763E00: 50 for owner mode 3,
        // else 25. Callers 8275DF14..30 pass mode 3 when the owner byte +16 is 0
        // (the state observed live); the constructor 82AE4A30 default is also 50.
        // RWMaxIterations is never read into +176.
        const std::uint32_t iterations=50;
        if(bytes.size()<4)throw std::runtime_error("Truncated deck profile");
        for(unsigned j=0;j<4;++j)bytes[bytes.size()-4+j]=static_cast<char>((iterations>>(j*8))&255);
        // Physics/default layout +0x20 recovered in TRIANGLE_FEATURES.md.
        const auto tolerance=value("physics","TriangleEdgeCullingTolerance").as_u32();
        for(unsigned j=0;j<4;++j)bytes[bytes.size()-20+j]=static_cast<char>((tolerance>>(j*8))&255);
        for(auto w:pack_board_settings(s))append(w);
        // S3DECK03: raw layouts for the ollie pop kernel 82D93618. Each in-layout
        // field's big-endian bytes are placed at its own offset; nothing is renamed.
        const auto layout=[&](const char* cls,const char* key,std::size_t bytes_out){
            const auto* c=db.find_class(attrib_hash64(cls));const auto* col=db.find_collection(cls,key);
            if(!c||!col)throw std::runtime_error(std::string("Missing ")+cls+"/"+key);
            if(c->layout!=bytes_out)throw std::runtime_error(std::string("Unexpected layout size for ")+cls);
            std::vector<unsigned char> raw(bytes_out,0);
            for(const auto& f:c->fields){if(!f.in_layout()||f.is_array())continue;
                const auto r=db.resolve_field(*col,f.key);if(!r||!r->value)throw std::runtime_error(std::string("Unresolved field in ")+cls+"/"+key);
                const auto& v=r->value->raw;if(f.offset+v.size()>raw.size()||v.size()>f.size)throw std::runtime_error("Field outside layout");
                std::copy(v.begin(),v.end(),raw.begin()+f.offset);}
            std::cout<<cls<<'/'<<key<<" layout "<<bytes_out<<" bytes\n";
            for(std::size_t i=0;i<bytes_out;i+=4)append(std::uint32_t(raw[i])<<24|std::uint32_t(raw[i+1])<<16|std::uint32_t(raw[i+2])<<8|raw[i+3]);
        };
        layout("physics_jump","default",460);
        for(const char* key:{"easy","normal","hardcore","motorized","test"})layout("physics_mode",key,112);
        // S3DECK04: slot-292 trick-height settings, INFERRED anim_motion/jumping (layout match).
        layout("anim_motion","jumping",1960);
        std::ofstream out(argv[3],std::ios::binary);out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));if(!out)throw std::runtime_error("Profile write failed");
        std::cout<<"Wrote S3DECK04 retail board + jump + anim_motion settings; iterations="<<iterations<<'\n';
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
