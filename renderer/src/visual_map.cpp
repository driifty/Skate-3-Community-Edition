#include "skate3/render/visual_map.hpp"
#include <algorithm>
#include <numeric>

namespace skate3::render {

VisualMapData build_visual_map(const assets::SkateMap& map, const assets::SkaterModel* skater) {
    VisualMapData out;
    out.vertices = map.geometry.vertices;
    out.materials.resize(map.materials.size() + (skater ? skater->materials.size() : 0) + 1);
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
        if (m.retail->render_flags & 4u) v.flags |= visual_material_flags::two_sided;
        v.family = m.retail->family;
        if (v.family == 0 && m.retail->shader == "environment.transparent") v.family = 16;
        // Only complete height = 6 x width strips become cubes; a legacy single
        // face is never repeated into a fake cube. Shared cubes are bound once.
        if (const auto* e = m.retail->binding("environment"); v.family == 13 && e && e->texture &&
                                                               e->texture <= map.textures.size()) {
            const auto& t = map.textures[e->texture - 1];
            if (t.width && t.height == t.width * 6) {
                auto& cubes = out.environment_textures;
                auto found = std::find(cubes.begin(), cubes.end(), e->texture);
                if (found == cubes.end()) found = cubes.insert(cubes.end(), e->texture);
                v.environment = static_cast<std::uint32_t>(found - cubes.begin() + 1);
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
    out.map_opaque_count = static_cast<std::uint32_t>(out.opaque_indices.size());
    out.map_blend_count = static_cast<std::uint32_t>(out.blend_indices.size());
    for (const auto& v : map.geometry.vertices) out.bounds.include({v.position[0], v.position[1], v.position[2]});
    if (skater) {
        const std::uint32_t vertex_base = static_cast<std::uint32_t>(out.vertices.size());
        const std::uint32_t material_base = static_cast<std::uint32_t>(map.materials.size());
        const std::uint32_t texture_base = static_cast<std::uint32_t>(map.textures.size());
        for (std::size_t i = 0; i < skater->materials.size(); ++i) {
            const auto& source = skater->materials[i];
            VisualMaterial material{};
            material.albedo = source.albedo ? texture_base + source.albedo : 0;
            material.alpha_mode = source.alpha_mode;
            material.alpha_cutoff = source.alpha_cutoff;
            out.materials[material_base + static_cast<std::uint32_t>(i) + 1] = material;
        }
        out.vertices.reserve(out.vertices.size() + skater->vertices.size());
        for (auto vertex : skater->vertices) {
            vertex.material += material_base;
            out.bounds.include({vertex.position[0], vertex.position[1], vertex.position[2]});
            out.vertices.push_back(vertex);
        }
        out.actor_opaque_first = static_cast<std::uint32_t>(out.opaque_indices.size());
        std::vector<std::uint32_t> board_opaque, board_blend;
        for (std::size_t t = 0; t + 2 < skater->indices.size(); t += 3) {
            const auto i0 = skater->indices[t], i1 = skater->indices[t + 1], i2 = skater->indices[t + 2];
            const auto source_material = skater->vertices[i0].material;
            const auto material = source_material + material_base;
            const bool is_board = source_material > 0 &&
                skater->materials[source_material - 1].name.starts_with("Retail_Skate");
            auto& target = out.materials[material].alpha_mode == 2
                ? (is_board ? board_blend : out.blend_indices)
                : (is_board ? board_opaque : out.opaque_indices);
            target.insert(target.end(), {vertex_base + i0, vertex_base + i1, vertex_base + i2});
        }
        out.actor_opaque_count = static_cast<std::uint32_t>(out.opaque_indices.size()) - out.actor_opaque_first;
        out.board_opaque_first = static_cast<std::uint32_t>(out.opaque_indices.size());
        out.opaque_indices.insert(out.opaque_indices.end(), board_opaque.begin(), board_opaque.end());
        out.board_opaque_count = static_cast<std::uint32_t>(board_opaque.size());
        out.actor_blend_first = static_cast<std::uint32_t>(out.opaque_indices.size() + out.map_blend_count);
        out.actor_blend_count = static_cast<std::uint32_t>(out.blend_indices.size()) - out.map_blend_count;
        out.board_blend_first = static_cast<std::uint32_t>(out.opaque_indices.size() + out.blend_indices.size());
        out.blend_indices.insert(out.blend_indices.end(), board_blend.begin(), board_blend.end());
        out.board_blend_count = static_cast<std::uint32_t>(board_blend.size());
    }
    return out;
}

std::vector<BlendTriangle> build_blend_triangles(const VisualMapData& data) {
    std::vector<BlendTriangle> out;
    out.reserve(data.map_blend_count / 3);
    for (std::size_t i = 0; i + 2 < data.map_blend_count; i += 3) {
        BlendTriangle t{{data.blend_indices[i], data.blend_indices[i + 1], data.blend_indices[i + 2]}, {}};
        for (const auto index : t.indices) {
            const auto& p = data.vertices[index].position;
            t.centre.x += p[0] / 3.f, t.centre.y += p[1] / 3.f, t.centre.z += p[2] / 3.f;
        }
        out.push_back(t);
    }
    return out;
}

std::vector<std::uint32_t> sort_blend_triangles(std::span<const BlendTriangle> triangles, const std::array<float, 16>& vp) {
    std::vector<std::size_t> order(triangles.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    // Clip-space w of the centre (column-major view-projection, row 3).
    const auto depth = [&](std::size_t i) {
        const Vec3 p = triangles[i].centre;
        return vp[3] * p.x + vp[7] * p.y + vp[11] * p.z + vp[15];
    };
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return depth(a) > depth(b); });
    std::vector<std::uint32_t> out;
    out.reserve(triangles.size() * 3);
    for (const auto i : order) out.insert(out.end(), triangles[i].indices.begin(), triangles[i].indices.end());
    return out;
}

} // namespace skate3::render
