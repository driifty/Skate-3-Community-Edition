#include "presentation_pose.hpp"
#include <iostream>
#include <stdexcept>
using namespace skate3;using namespace skate3::research;using namespace skate3::render;
namespace {
std::uint32_t u(float x){return std::bit_cast<std::uint32_t>(x);}unsigned checks{};
void require(bool b,const char* message){++checks;if(!b)throw std::runtime_error(message);}
BodyWords pose(float x){BodyWords b{};b[3]=u(1);b[4]=u(x);return b;}
}
int main(){try{
    //60Hz simulation at6m/s,144Hz rendering: every frame must move6/144m,
    // including frames which cross a physics tick. Raw snapshots plateau/jump.
    float last=0;for(unsigned frame=0;frame<144;++frame){const double t=double(frame)/144;const auto tick=static_cast<unsigned>(t*60);const float alpha=static_cast<float>(t*60-tick);
        const auto a=pose(float(tick)*.1f),b=pose(float(tick+1)*.1f);const auto out=viewer::host::interpolate_body(a,b,alpha,7);
        require(std::abs(out.position[0]-float(t*6))<2e-6f,"Fixed/render clock reconstruction");
        if(frame)require(std::abs((out.position[0]-last)-6.f/144)<2e-6f,"No held/jumping render pose at tick boundary");last=out.position[0];}
    auto a=pose(0),b=pose(10);b[3]=u(-1);const auto before_a=a,before_b=b;
    const auto midpoint=viewer::host::interpolate_body(a,b,.5f,7);require(midpoint.position[0]==5&&std::abs(midpoint.rotation[3])==1,"Antipodal quaternion remains same orientation");
    const auto reset=viewer::host::interpolate_body(a,b,.1f,7,true);require(reset.position[0]==10&&(reset.flags&body_flags::teleported),"Reset jumps directly instead of sweeping old scene");
    require(a==before_a&&b==before_b,"Interpolation leaves physics source untouched");
    b[1]=u(std::sqrt(.5f));b[3]=u(std::sqrt(.5f));const auto turn=viewer::host::interpolate_body(a,b,.5f,7);const auto basis=quaternion_to_basis(turn.rotation,QuaternionOrder::xyzw);
    require(std::abs(basis[2].x-std::sqrt(.5f))<1e-6f&&std::abs(basis[2].z-std::sqrt(.5f))<1e-6f,"Turn interpolates halfway around shortest heading arc");
    std::cout<<"PASS "<<checks<<" presentation interpolation checks\n";
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
