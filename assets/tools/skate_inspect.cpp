// skate3_skate_inspect: material/shader/decal inventory of a .skate package.
// Read-only; prints statistics and names only, never asset bytes.
//
//   skate3_skate_inspect map.skate                 summary per Attribulator shader
//   skate3_skate_inspect map.skate --shader NAME   every material using NAME, in full
#include "skate3/assets/skate_map.hpp"
#include <algorithm>
#include <cstdio>
#include <exception>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace skate3::assets;

namespace {
struct ShaderStats {
    std::size_t materials{}, triangles{}, decal_vertices{};
    std::map<std::string, std::size_t> roles;      // role -> materials using it
    std::map<std::string, std::set<std::string>> params; // name -> distinct value tuples (capped)
    std::set<std::uint32_t> families, flags;
    std::map<std::uint32_t, std::size_t> alpha_modes;
};

std::string join(const std::vector<std::string>& v) {
    std::string s;
    for (std::size_t i = 0; i < v.size(); ++i) s += (i ? "," : "") + v[i];
    return s;
}

void dump_material(const SkateMap& map, std::size_t index) {
    const SkateMaterial& m = map.materials[index];
    const RetailMaterial& r = *m.retail;
    std::printf("material %zu '%s' shader=%s guid=%016llx handle=%u group=%d alpha=%u cutoff=%.3f layer=%u"
                " family=%u(inferred) flags=0x%x(inferred)\n",
                index + 1, m.name.c_str(), r.shader.c_str(), static_cast<unsigned long long>(r.guid), r.handle, r.group,
                m.alpha_mode, m.alpha_cutoff, m.depth_layer.value_or(0), r.family, r.render_flags);
    for (const auto& b : r.bindings) {
        const std::string tex = b.texture ? map.textures[b.texture - 1].name + " " +
                                                std::to_string(map.textures[b.texture - 1].width) + "x" +
                                                std::to_string(map.textures[b.texture - 1].height)
                                          : "-";
        std::printf("  role %-14s tex=%-30s uv=%u(inferred) clamp=%d%d(inferred)\n", b.role.c_str(), tex.c_str(), b.uv_set,
                    b.clamp_u, b.clamp_v);
    }
    for (const auto& p : r.parameters) std::printf("  param %-28s = %s\n", p.name.c_str(), join(p.values).c_str());
    std::printf("  provenance %s\n", r.provenance_json.c_str());
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::puts("Usage: skate3_skate_inspect map.skate [--shader NAME]");
        return 2;
    }
    try {
        SkateLoadOptions options;
        options.decode_textures = false;
        const SkateMap map = load_skate_map(argv[1], options);
        const std::string only = argc >= 4 && std::string(argv[2]) == "--shader" ? argv[3] : "";

        std::vector<std::size_t> triangles(map.materials.size() + 1, 0);
        std::vector<std::size_t> decal_vertices(map.materials.size() + 1, 0);
        for (std::size_t t = 0; t < map.geometry.indices.size(); t += 3) ++triangles[map.geometry.vertices[map.geometry.indices[t]].material];
        for (const auto& v : map.geometry.vertices)
            if (v.decal_uv[0] != 0.f || v.decal_uv[1] != 0.f) ++decal_vertices[v.material];

        if (!only.empty()) {
            for (std::size_t i = 0; i < map.materials.size(); ++i)
                if (map.materials[i].retail && map.materials[i].retail->shader == only) dump_material(map, i);
            return 0;
        }

        std::map<std::string, ShaderStats> shaders;
        std::size_t without_retail = 0;
        for (std::size_t i = 0; i < map.materials.size(); ++i) {
            const SkateMaterial& m = map.materials[i];
            if (!m.retail) { ++without_retail; continue; }
            ShaderStats& s = shaders[m.retail->shader];
            ++s.materials;
            s.triangles += triangles[i + 1];
            s.decal_vertices += decal_vertices[i + 1];
            s.families.insert(m.retail->family);
            s.flags.insert(m.retail->render_flags);
            ++s.alpha_modes[m.alpha_mode];
            for (const auto& b : m.retail->bindings) ++s.roles[b.role];
            for (const auto& p : m.retail->parameters) {
                auto& values = s.params[p.name];
                if (values.size() < 6) values.insert(join(p.values));
            }
        }
        std::printf("map=%s version=%u materials=%zu (without retail block: %zu) textures=%zu triangles=%zu shaders=%zu\n",
                    map.name.c_str(), map.version, map.materials.size(), without_retail, map.textures.size(),
                    map.geometry.indices.size() / 3, shaders.size());
        std::vector<std::pair<std::string, const ShaderStats*>> order;
        for (const auto& [name, s] : shaders) order.emplace_back(name, &s);
        std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.second->triangles > b.second->triangles; });
        for (const auto& [name, s] : order) {
            std::printf("\nshader %s  materials=%zu triangles=%zu decal_uv_vertices=%zu alpha_modes=", name.c_str(),
                        s->materials, s->triangles, s->decal_vertices);
            for (const auto& [mode, n] : s->alpha_modes) std::printf("%u:%zu ", mode, n);
            std::printf("\n  roles:");
            for (const auto& [role, n] : s->roles) std::printf(" %s(%zu)", role.c_str(), n);
            std::printf("\n");
            for (const auto& [param, values] : s->params) {
                std::string sample;
                for (const auto& v : values) sample += (sample.empty() ? "" : " | ") + v;
                std::printf("  param %-28s %s%s\n", param.c_str(), sample.c_str(), values.size() >= 6 ? " | ..." : "");
            }
        }
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ERROR: %s\n", e.what());
        return 1;
    }
}
