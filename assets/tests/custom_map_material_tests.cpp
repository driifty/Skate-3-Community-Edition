// SPDX-License-Identifier: GPL-3.0-only
// HOST (Community Edition, custom maps): how a custom map's materials reach the renderer (custom_map::visual_map). Transparency:
// a blended material's opacity is its albedo texel's alpha, so a material with an image and its own Alpha (glass) draws a copy
// of the image with that alpha folded in; a material with no opacity at all is not drawn.
#include "skate3/assets/custom_map.hpp"
#include <iostream>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    std::cout << (ok ? "  ok   " : "  FAIL ") << what << '\n';
    if (!ok) ++failures;
}
} // namespace

int main() {
    using namespace skate3::assets;
    try {
        custom_map::File file;
        custom_map::Texture image;
        image.name = "window.png";
        image.width = 2;
        image.height = 1;
        image.rgba = {200, 210, 220, 255, 10, 20, 30, 128}; // one opaque texel, one half see-through
        file.textures.push_back(image);

        const auto material = [](std::string name, std::int32_t albedo, float alpha, std::uint32_t mode) {
            custom_map::Material m;
            m.name = std::move(name);
            m.albedo = albedo;
            m.colour = {1.f, 1.f, 1.f, alpha};
            m.alpha_mode = mode;
            m.surface = "glass";
            return m;
        };
        file.materials.push_back(material("wall", 0, 1.f, 0));         // 0: opaque, the image as it is
        file.materials.push_back(material("glass", 0, 0.127f, 2));     // 1: the image, Alpha 0.127 (the 911 map's windows)
        file.materials.push_back(material("glass two", 0, 0.127f, 2)); // 2: the same image and opacity: shares the copy
        file.materials.push_back(material("helper", 0, 0.f, 2));       // 3: Alpha 0: never drawn
        file.materials.push_back(material("tint", -1, 0.5f, 2));       // 4: a plain colour at half opacity
        file.materials.push_back(material("smoke", 0, 1.f, 2));        // 5: blended by the image's own alpha only
        for (std::uint32_t m = 0; m < 6; ++m)
            for (int corner = 0; corner < 3; ++corner) {
                custom_map::Vertex v{};
                v.position[0] = static_cast<float>(corner);
                v.position[2] = static_cast<float>(m);
                v.normal[1] = 1.f;
                v.material = m;
                file.vertices.push_back(v);
                file.indices.push_back(m * 3 + static_cast<std::uint32_t>(corner));
            }

        const SkateMap map = custom_map::visual_map(file, "test");
        check(map.materials.size() == 6 && map.geometry.vertices.size() == 18, "every material and vertex is kept");
        check(map.geometry.indices.size() == 15, "the triangle of the material with no opacity is left out (15 of 18 indices)");
        bool helper_drawn = false;
        for (const auto index : map.geometry.indices) helper_drawn |= map.geometry.vertices.at(index).material == 4; // one-based
        check(!helper_drawn, "none of the drawn triangles uses the unseen material");

        const auto texture = [&](std::size_t m) -> const SkateTexture& { return map.textures.at(map.materials.at(m).textures[0] - 1); };
        check(map.materials[0].alpha_mode == 0 && map.materials[0].textures[0] == 1 && map.materials[0].retail.has_value(),
              "an opaque material keeps the image itself and the retail program");
        check(map.materials[1].alpha_mode == 2 && !map.materials[1].retail, "glass is blended, on the renderer's plain path");
        const SkateTexture& faded = texture(1);
        check(map.materials[1].textures[0] != 1 && faded.width == 2 && faded.height == 1 && faded.rgba.size() == 8,
              "glass with an image draws its own copy of it");
        check(faded.rgba[0] == 200 && faded.rgba[1] == 210 && faded.rgba[2] == 220 && faded.rgba[4] == 10, "the copy keeps the image's colours");
        check(faded.rgba[3] == 32 && faded.rgba[7] == 16, "its alpha is the image's x the material's (255 -> 32, 128 -> 16 at Alpha 0.127)");
        check(map.materials[2].textures[0] == map.materials[1].textures[0], "a second material with the same image and Alpha shares the copy");
        check(file.textures[0].rgba[3] == 255 && map.textures[0].rgba[3] == 255, "the image itself is not changed");
        const SkateTexture& tint = texture(4);
        check(tint.width == 1 && tint.height == 1 && tint.rgba.size() == 4 && tint.rgba[3] == 128, "a plain colour carries its Alpha in its 1 x 1 texture");
        check(map.materials[5].alpha_mode == 2 && map.materials[5].textures[0] == 1, "Alpha 1 with a blended image keeps the image (its own alpha blends)");
    } catch (const std::exception& e) {
        std::cout << "  FAIL exception: " << e.what() << '\n';
        ++failures;
    }
    std::cout << (failures ? "custom_map_material_tests FAILED\n" : "custom_map_material_tests passed\n");
    return failures ? 1 : 0;
}
