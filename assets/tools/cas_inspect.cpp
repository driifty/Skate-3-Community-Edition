// SPDX-License-Identifier: GPL-3.0-only
// Read-only inventory of extracted CAS RX2 model arenas. Prints metadata only.
#include "skate3/assets/rx2_world.hpp"
#include <cstdio>
#include <exception>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

std::vector<std::uint8_t> read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error(path + ": could not open");
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void inspect(const std::string& path) {
    const auto bytes = read_file(path);
    const auto arena = skate3::assets::parse_rx2(bytes, path);
    std::printf("%s\n  arena_type=0x%X bytes=%llu meshes=%zu materials=%zu textures=%zu warnings=%zu\n",
                path.c_str(), arena.header.arena_type, static_cast<unsigned long long>(arena.size), arena.meshes.size(),
                arena.materials.size(), arena.textures.size(), arena.warnings.size());
    for (std::size_t i = 0; i < arena.meshes.size(); ++i) {
        const auto& mesh = arena.meshes[i];
        const auto& declaration = arena.declarations.at(mesh.declaration_index);
        const auto material = mesh.material_index ? &arena.materials.at(*mesh.material_index) : nullptr;
        std::printf("  mesh[%zu] material=%s shader=%s verts=%u indices=%u tris=%u decl=%s\n", i,
                    material ? material->name.c_str() : "<unbound>",
                    material ? material->attributor_material.c_str() : "<unbound>", mesh.vertices.count,
                    mesh.indices.count, mesh.triangle_count(), declaration.key().c_str());
    }
    for (const auto& warning : arena.warnings) std::printf("  warning: %s\n", warning.c_str());
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "Usage: skate3_cas_inspect <model.rx2> [model.rx2 ...]\n");
        return 2;
    }
    try {
        for (int i = 1; i < argc; ++i) inspect(argv[i]);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "skate3_cas_inspect: %s\n", e.what());
        return 1;
    }
    return 0;
}
