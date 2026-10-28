// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/missions/runtime.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <unordered_set>

namespace skate3::missions {
namespace {
class Reader {
    std::vector<unsigned char> bytes_; std::size_t at_{};
public:
    explicit Reader(const std::filesystem::path& p) {
        std::ifstream f(p,std::ios::binary);if(!f)throw std::runtime_error("Mission bundle not found: "+p.string());
        f.seekg(0,std::ios::end);const auto size=f.tellg();
        if(size<0||size>128*1024*1024)throw std::runtime_error("Mission bundle size invalid");
        f.seekg(0);bytes_.resize(static_cast<std::size_t>(size));f.read(reinterpret_cast<char*>(bytes_.data()),size);
        if(!f)throw std::runtime_error("Mission bundle read failed");
    }
    void need(std::size_t n)const{if(n>bytes_.size()-at_)throw std::runtime_error("Truncated mission bundle");}
    std::uint32_t u32(){need(4);std::uint32_t v=0;for(unsigned i=0;i<4;++i)v|=std::uint32_t(bytes_[at_++])<<(8*i);return v;}
    std::uint64_t u64(){const auto lo=u32();return lo|(std::uint64_t(u32())<<32);}
    float number(){const auto v=std::bit_cast<float>(u32());if(!std::isfinite(v))throw std::runtime_error("Nonfinite mission coordinate");return v;}
    std::uint32_t count(){const auto n=u32();if(n>100000)throw std::runtime_error("Mission count limit exceeded");return n;}
    std::string text(){const auto n=u32();if(n>16*1024*1024)throw std::runtime_error("Mission string limit exceeded");need(n);std::string s(reinterpret_cast<const char*>(bytes_.data()+at_),n);at_+=n;return s;}
    unsigned magic(){need(8);unsigned version=0;if(!std::memcmp(bytes_.data(),"S3MIS001",8))version=1;else if(!std::memcmp(bytes_.data(),"S3MIS002",8))version=2;else if(!std::memcmp(bytes_.data(),"S3MIS003",8))version=3;else throw std::runtime_error("Unsupported mission bundle");at_=8;return version;}
    bool done()const{return at_==bytes_.size();}
};
std::array<double,3> cross(const Point& a,const Point& b){return {double(a[1])*b[2]-double(a[2])*b[1],double(a[2])*b[0]-double(a[0])*b[2],double(a[0])*b[1]-double(a[1])*b[0]};}
double dot(const Point& a,const std::array<double,3>& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
}
bool Volume::contains(Point point)const{
    if(!supported)throw std::runtime_error("Unsupported mission volume: "+name+": "+unsupported_reason);
    Point delta{};for(unsigned i=0;i<3;++i)delta[i]=point[i]-center[i];
    const auto yz=cross(axes[1],axes[2]),zx=cross(axes[2],axes[0]),xy=cross(axes[0],axes[1]);
    const double determinant=dot(axes[0],yz);
    if(!std::isfinite(determinant)||determinant==0)throw std::runtime_error("Singular mission volume: "+name);
    return std::abs(dot(delta,yz)/determinant)<=half[0]&&std::abs(dot(delta,zx)/determinant)<=half[1]&&std::abs(dot(delta,xy)/determinant)<=half[2];
}
Catalog Catalog::read(const std::filesystem::path& path){
    Reader r(path);const auto version=r.magic();Catalog c;c.district=r.text();const auto n=r.count();std::unordered_set<std::string> ids;
    for(std::uint32_t i=0;i<n;++i){
        Mission m;m.id=r.text();m.title=r.text();m.description=r.text();m.family=r.text();m.district=r.text();
        if(version>=2){m.signup_half_extent=r.number();if(m.signup_half_extent<=0)throw std::runtime_error("Invalid signup extent");}
        if(version>=3){const auto spot=r.u32();if(spot>1)throw std::runtime_error("Invalid spot flag");if(spot){Mission::SpotRequirements values{r.number(),r.number()};if(values.own<0||values.kill<0)throw std::runtime_error("Invalid spot requirements");m.spot=values;}}
        if(m.district!=c.district||!ids.insert(m.id).second)throw std::runtime_error("Mission district/identity conflict");
        const auto has_start=r.u32();if(has_start>1)throw std::runtime_error("Invalid mission locator flag");
        if(has_start){std::array<float,16> start{};for(auto& v:start)v=r.number();m.start=start;}
        const auto volumes=r.count();std::unordered_set<std::uint64_t> volume_ids;
        for(std::uint32_t j=0;j<volumes;++j){
            Volume v;v.id=r.u64();v.name=r.text();const auto supported=r.u32();if(supported>1)throw std::runtime_error("Invalid volume flag");v.supported=supported!=0;v.unsupported_reason=r.text();
            if(!volume_ids.insert(v.id).second)throw std::runtime_error("Duplicate mission volume GUID");
            if(v.supported){for(auto& f:v.center)f=r.number();for(auto& axis:v.axes)for(auto& f:axis)f=r.number();for(auto& f:v.half){f=r.number();if(f<0)throw std::runtime_error("Negative volume extent");}}
            m.volumes.push_back(std::move(v));
        }
        const auto objectives=r.count();
        for(std::uint32_t j=0;j<objectives;++j){Objective o;o.id=r.text();o.name=r.text();o.label_hint=r.text();o.source=r.text();o.source_record=r.text();m.objectives.push_back(std::move(o));}
        const auto owned=r.count();for(std::uint32_t j=0;j<owned;++j){const auto index=r.u32();if(index>=m.objectives.size())throw std::runtime_error("Owned objective index out of range");m.owned_objectives.push_back(index);}
        c.missions.push_back(std::move(m));
    }
    if(!r.done())throw std::runtime_error("Trailing mission bundle bytes");return c;
}
const Mission* Catalog::find(std::string_view id)const{const auto i=std::find_if(missions.begin(),missions.end(),[&](const auto& m){return m.id==id;});return i==missions.end()?nullptr:&*i;}
} // namespace skate3::missions
