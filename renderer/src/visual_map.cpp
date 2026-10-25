#include "skate3/render/visual_map.hpp"
#include <algorithm>
#include <numeric>

namespace skate3::render {

VisualMapData build_visual_map(const assets::SkateMap& map) {
    VisualMapData out;
    out.vertices = map.geometry.vertices;
    out.materials.resize(map.materials.size() + 1);
    for (std::size_t i = 0; i < map.materials.size(); ++i) {
        const auto& m = map.materials[i];
        out.materials[i + 1] = {m.textures[0], m.textures[1], m.alpha_mode, m.alpha_cutoff};
        auto& visual = out.materials[i + 1];
        if (m.retail) {
            visual.family = m.retail->family;
            visual.two_sided=(m.retail->flags&4u)!=0;
            if(visual.family==0 && m.retail->shader=="environment.transparent")visual.family=16;
            if(visual.family==13 || visual.family==16) {
                for(const auto& b:m.retail->bindings) {
                    if(b.role=="specular")visual.specular=b.texture;
                    if(visual.family==13 && b.role=="environment" && b.texture && b.texture<=map.textures.size()) {
                        const auto& texture=map.textures[b.texture-1];
                        if(texture.width && texture.height==texture.width*6) {
                            auto found=std::find(out.environment_textures.begin(),out.environment_textures.end(),b.texture);
                            if(found==out.environment_textures.end()) {out.environment_textures.push_back(b.texture);visual.environment=static_cast<std::uint32_t>(out.environment_textures.size());}
                            else visual.environment=static_cast<std::uint32_t>(found-out.environment_textures.begin()+1);
                        }
                    }
                }
            }
            // Only families whose existing reference shader actually consumes
            // this channel. No texture-name guesses or stain opacity tuning.
            if (visual.family == 3 || visual.family == 4)
                for (const auto& b : m.retail->bindings)
                    if (b.role == "decal") {
                        visual.decal = b.texture;
                        visual.decal_uv = b.uv;
                        visual.decal_sampler = b.address_u | (b.address_v << 1);
                    }
        }
    }
    const auto& indices = map.geometry.indices;
    for (std::size_t t = 0; t + 2 < indices.size(); t += 3) {
        // The reader guarantees all three corners share one material.
        const auto material = map.geometry.vertices[indices[t]].material;
        auto& target = out.materials[material].alpha_mode == 2 ? out.blend_indices : out.opaque_indices;
        target.insert(target.end(), {indices[t], indices[t + 1], indices[t + 2]});
    }
    for (const auto& v : map.geometry.vertices) out.bounds.include({v.position[0], v.position[1], v.position[2]});
    return out;
}

std::vector<BlendTriangle> build_blend_triangles(const VisualMapData& data) {
    std::vector<BlendTriangle> out;
    for(std::size_t i=0;i<data.blend_indices.size();i+=3) {
        BlendTriangle triangle{};
        for(unsigned j=0;j<3;++j) {
            triangle.indices[j]=data.blend_indices[i+j];
            const auto& p=data.vertices[triangle.indices[j]].position;
            triangle.centre.x+=p[0]/3.f;triangle.centre.y+=p[1]/3.f;triangle.centre.z+=p[2]/3.f;
        }
        out.push_back(triangle);
    }
    return out;
}
std::vector<std::uint32_t> sort_blend_triangles(std::span<const BlendTriangle> triangles,const std::array<float,16>& vp) {
    std::vector<std::size_t> order(triangles.size());std::iota(order.begin(),order.end(),0);
    const auto depth=[&](std::size_t i){const auto p=triangles[i].centre;return vp[3]*p.x+vp[7]*p.y+vp[11]*p.z+vp[15];};
    std::stable_sort(order.begin(),order.end(),[&](auto a,auto b){return depth(a)>depth(b);});
    std::vector<std::uint32_t> out;out.reserve(triangles.size()*3);
    for(auto i:order)out.insert(out.end(),triangles[i].indices.begin(),triangles[i].indices.end());
    return out;
}

} // namespace skate3::render
