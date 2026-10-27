#include "skate3/assets/world_frames.hpp"
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>
using namespace skate3::assets;
unsigned run_world_frame_tests(){
    unsigned checks=0;auto check=[&](bool ok){++checks;if(!ok)throw std::runtime_error("world frame sidecar regression");};
    SkateMap base;base.geometry.vertices.resize(2);base.geometry.vertices[0].uv[0]=.25f;base.geometry.indices={0,1,0};
    std::vector<std::uint8_t> data{'S','3','F','R','A','M','E','2'};
    auto put=[&](std::uint32_t x){for(unsigned i=0;i<4;++i)data.push_back(static_cast<std::uint8_t>(x>>(i*8)));};
    put(2);put(2);const auto hash=world_frame_fingerprint(base);put(static_cast<std::uint32_t>(hash));put(static_cast<std::uint32_t>(hash>>32));
    for(unsigned i=0;i<2;++i){put(i);put(0);put(std::bit_cast<std::uint32_t>(1.f));put(0);data.insert(data.end(),{127,0,0,127});}
    auto applied=base;check(apply_world_frames(applied,data)==2);check(applied.geometry.vertices[0].normal[1]==1&&applied.geometry.vertices[1].tangent_frame[0]==127);check(applied.geometry.vertices[0].uv[0]==.25f&&applied.geometry.indices==base.geometry.indices);
    auto rejects=[&](std::vector<std::uint8_t> bad,SkateMap map){const auto before=world_frame_fingerprint(map);bool caught=false;try{apply_world_frames(map,bad);}catch(const std::exception&){caught=true;}check(caught);check(before==world_frame_fingerprint(map));};
    auto bad=data;bad.back()=0;rejects(bad,base); // invalid final record: no earlier partial writes
    bad=data;bad[44]=0;rejects(bad,base); // duplicate vertex
    bad=data;bad[44]=2;rejects(bad,base); // index outside geometry
    bad=data;const auto nan=std::bit_cast<std::uint32_t>(std::numeric_limits<float>::quiet_NaN());for(unsigned c=0;c<4;++c)bad[48+c]=static_cast<std::uint8_t>(nan>>(8*c));rejects(bad,base);
    bad=data;bad.pop_back();rejects(bad,base);bad=data;bad.push_back(0);rejects(bad,base);bad=data;bad[16]^=1;rejects(bad,base);
    auto different=base;different.geometry.vertices[1].position[0]=1;rejects(data,different);
    check(world_frame_fingerprint(applied)!=hash);return checks;
}
