#include "skate3/render/visual_map.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <algorithm>
using namespace skate3;
using namespace skate3::render;
namespace {
unsigned checks{};
void check(bool b, const char* what) { ++checks; if (!b) throw std::runtime_error(what); }
void synthetic() {
    assets::SkateMap map;
    map.materials.resize(4);
    for (std::size_t i = 0; i < 4; ++i) {
        auto& m = map.materials[i];
        m.textures[0] = 1; m.textures[1] = 2;
        m.alpha_mode = i == 2 ? 2u : 0u;
        if (i != 3) {
            m.retail.emplace();
            m.retail->family = i == 0 ? 3u : i == 1 ? 4u : 99u;
            m.retail->bindings.push_back({"decal", 3, 2, 1, 0});
        }
        for (unsigned v = 0; v < 3; ++v) {
            assets::SkateVertex vertex{};
            vertex.material = static_cast<std::uint32_t>(i + 1);
            vertex.decal_uv[0] = -1.25f; vertex.decal_uv[1] = 2.5f;
            map.geometry.indices.push_back(static_cast<std::uint32_t>(map.geometry.vertices.size()));
            map.geometry.vertices.push_back(vertex);
        }
    }
    const auto out = build_visual_map(map);
    check(out.materials[1].decal == 3 && out.materials[2].decal == 3, "Both recovered decal families enabled");
    check(out.materials[3].decal == 0 && out.materials[4].decal == 0, "Unknown/portable materials unchanged");
    check(out.materials[1].decal_uv == 2 && out.materials[1].decal_sampler == 1, "UV channel and mixed addressing retained");
    check(out.vertices[0].decal_uv[0] == -1.25f && out.vertices[0].decal_uv[1] == 2.5f, "Decal UVs neither abs nor clamped");
    check(out.opaque_indices.size() == 9 && out.blend_indices.size() == 3, "Alpha ordering unchanged");
    check(out.materials[4].albedo == 1 && out.materials[4].lightmap == 2 && out.materials[4].decal == 0,
          "Definition-free material retains portable texture path");
}
void glass_and_ordering() {
    assets::SkateMap map;map.materials.resize(4);map.textures.resize(2);
    map.textures[0].width=2;map.textures[0].height=12;
    map.textures[1].width=map.textures[1].height=2;
    for(unsigned i=0;i<4;++i){auto& m=map.materials[i];m.retail.emplace();m.retail->family=i==3?0u:13u;
        m.retail->bindings.push_back({"environment",i==2?2u:1u,0,0,0});m.retail->bindings.push_back({"specular",2,0,0,0});}
    map.materials[3].retail->shader="environment.transparent";
    map.materials[0].retail->flags=4;
    const auto data=build_visual_map(map);
    check(data.environment_textures==std::vector<std::uint32_t>{1}&&data.materials[1].environment==1&&data.materials[2].environment==1,
          "Shared complete cube bound once");
    check(data.materials[3].environment==0,"Legacy single-face environment is not fabricated into a cube");
    check(data.materials[4].family==16&&data.materials[4].environment==0&&data.materials[4].specular==2,
          "Exact legacy transparent shader classification and channel preservation");
    check(data.materials[1].two_sided==1&&data.materials[2].two_sided==0,"Retail two-sided flag retained independently of alpha mode");
    std::array<BlendTriangle,3> triangles{BlendTriangle{{0,1,2},{0,0,1}},BlendTriangle{{3,4,5},{0,0,3}},BlendTriangle{{6,7,8},{0,0,3}}};
    std::array<float,16> vp{};vp[11]=1;
    check(sort_blend_triangles(triangles,vp)==std::vector<std::uint32_t>{3,4,5,6,7,8,0,1,2},"Far-to-near clip depth with stable equal-depth order");
    vp[11]=-1;
    check(sort_blend_triangles(triangles,vp)==std::vector<std::uint32_t>{0,1,2,3,4,5,6,7,8},"View reversal changes transparency order");
}
void survey(const char* path) {
    assets::SkateLoadOptions options; options.decode_textures = false;
    const auto map = assets::load_skate_map(path, options);
    const auto data = build_visual_map(map);
    unsigned materials{}, triangles{};
    float nearest = std::numeric_limits<float>::infinity();
    for (const auto& m : data.materials) if (m.decal) ++materials;
    for (std::size_t i = 0; i < map.geometry.indices.size(); i += 3) {
        const auto& v = map.geometry.vertices[map.geometry.indices[i]];
        const auto& m = data.materials[v.material];
        if (!m.decal) continue;
        ++triangles;
        float p[3]{};
        for (unsigned a = 0; a < 3; ++a)
            for (unsigned k = 0; k < 3; ++k) p[k] += map.geometry.vertices[map.geometry.indices[i+a]].position[k] / 3.f;
        float distance{};
        for (unsigned k = 0; k < 3; ++k) distance += (p[k]-map.spawn[k]) * (p[k]-map.spawn[k]);
        if (distance < nearest) {
            nearest = distance;
            std::cout << "near decal material=" << v.material << " shader=" << map.materials[v.material-1].retail->shader
                      << " uv=" << m.decal_uv << " sampler=" << m.decal_sampler
                      << " centre=" << p[0] << ',' << p[1] << ',' << p[2] << '\n';
        }
    }
    std::cout << "survey decal_materials=" << materials << " decal_triangles=" << triangles << '\n';
}
void inspect(const char* path) {
    assets::SkateLoadOptions options; options.decode_textures = false;
    const auto map = assets::load_skate_map(path, options);
    struct Entry {float distance;std::uint32_t material;float centre[3];float normal[3];};
    std::vector<Entry> entries;
    std::vector<bool> seen(map.materials.size()+1);
    for(std::size_t i=0;i<map.geometry.indices.size();i+=3){
        const auto id=map.geometry.vertices[map.geometry.indices[i]].material;
        const auto& m=map.materials[id-1];
        if(seen[id]||!m.retail)continue;
        if(m.retail->family!=13&&m.retail->family!=16&&m.retail->shader!="environment.transparent")continue;
        seen[id]=true;Entry entry{};entry.material=id;
        std::copy_n(map.geometry.vertices[map.geometry.indices[i]].normal,3,entry.normal);
        for(unsigned a=0;a<3;++a)for(unsigned k=0;k<3;++k)entry.centre[k]+=map.geometry.vertices[map.geometry.indices[i+a]].position[k]/3.f;
        for(unsigned k=0;k<3;++k)entry.distance+=(entry.centre[k]-map.spawn[k])*(entry.centre[k]-map.spawn[k]);
        entries.push_back(entry);
    }
    std::sort(entries.begin(),entries.end(),[](const auto& a,const auto& b){return a.distance<b.distance;});
    std::cout<<"transparent materials="<<entries.size()<<'\n';
    for(std::size_t i=0;i<std::min(entries.size(),std::size_t{12});++i){
        const auto& e=entries[i];const auto& m=map.materials[e.material-1];
        std::cout<<"material="<<e.material<<" name="<<m.name<<" shader="<<m.retail->shader<<" family="<<m.retail->family<<" flags="<<m.retail->flags<<" alpha="<<m.alpha_mode<<" cutoff="<<m.alpha_cutoff
                 <<" centre="<<e.centre[0]<<','<<e.centre[1]<<','<<e.centre[2]<<" normal="<<e.normal[0]<<','<<e.normal[1]<<','<<e.normal[2]<<'\n';
        for(const auto& b:m.retail->bindings){
            std::cout<<"  binding="<<b.role<<" texture="<<b.texture<<" uv="<<b.uv<<" address="<<b.address_u<<','<<b.address_v;
            if(b.texture){const auto& texture=map.textures[b.texture-1];std::cout<<" name="<<texture.name<<" size="<<texture.width<<'x'<<texture.height;}
            std::cout<<'\n';
        }
    }
}
}
int main(int argc, char** argv) {
    try { synthetic(); glass_and_ordering(); if (argc == 2) survey(argv[1]); if(argc==3&&std::string(argv[1])=="--materials")inspect(argv[2]); std::cout << "PASS " << checks << " visual material checks\n"; }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
