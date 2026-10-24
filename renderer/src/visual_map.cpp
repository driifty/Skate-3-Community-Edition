#include "skate3/render/visual_map.hpp"

namespace skate3::render {

VisualMapData build_visual_map(const assets::SkateMap& map) {
    VisualMapData out;
    out.vertices = map.geometry.vertices;
    out.materials.resize(map.materials.size() + 1);
    for (std::size_t i = 0; i < map.materials.size(); ++i) {
        const auto& m = map.materials[i];
        VisualMaterial& v = out.materials[i + 1];
        v = {m.textures[0], m.textures[1], m.alpha_mode, m.alpha_cutoff};
        if (!m.retail) continue;
        const auto texture = [&](std::string_view role) {
            const auto* b = m.retail->binding(role);
            return b ? b->texture : 0u;
        };
        v.decal = texture("decal");
        v.normal = texture("normal");
        v.specular = texture("specular");
        if (const auto* d = m.retail->binding("decal"); d && (d->clamp_u || d->clamp_v))
            v.flags |= visual_material_flags::decal_clamp;
        if (m.retail->shader.starts_with("environment.decal")) v.flags |= visual_material_flags::decal_shader;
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

} // namespace skate3::render
