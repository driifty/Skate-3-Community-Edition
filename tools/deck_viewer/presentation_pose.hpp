#pragma once
#include "skate3/physics_probe.hpp"
#include "skate3/render/snapshot.hpp"
#include <bit>
#include <cmath>

namespace skate3::viewer::host {
// Presentation copies only: fixed-step physics state is never modified.
// A one-tick interpolation buffer avoids holding the last pose at render rates
// above60Hz. Shortest quaternion arc avoids a flip when q changes sign.
inline render::BodyTransform interpolate_body(const research::BodyWords& previous,
    const research::BodyWords& current,float alpha,std::uint32_t id,bool reset=false){
    render::BodyTransform out;out.stable_id=id;
    const auto f=[](std::uint32_t w){return std::bit_cast<float>(w);};
    if(reset){out.flags=render::body_flags::teleported;alpha=1.f;}
    for(unsigned k=0;k<3;++k)out.position[k]=std::lerp(f(previous[4+k]),f(current[4+k]),alpha);
    float sign=0;for(unsigned k=0;k<4;++k)sign+=f(previous[k])*f(current[k]);
    const float direction=sign<0.f?-1.f:1.f;float squared=0;
    for(unsigned k=0;k<4;++k){out.rotation[k]=std::lerp(f(previous[k]),direction*f(current[k]),alpha);squared+=out.rotation[k]*out.rotation[k];}
    const float inverse=1.f/std::sqrt(squared);for(auto& q:out.rotation)q*=inverse;
    return out;
}
}
