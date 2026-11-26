#pragma once
#include "skate3/render/camera.hpp"
#include "skate3/render/visual_map.hpp"
#include <map>
#include <memory>
#include <string>

namespace skate3::render {

inline constexpr int glow_mask_size = 512;
inline constexpr std::size_t glow_mask_limit = 64;
inline constexpr std::uint32_t glow_texture_slots = 65536;
// Low bytes are RGB, high byte is the brush intensity. RGB remains editable even over a fully painted texel.
using GlowMask = std::array<std::uint32_t, glow_mask_size * glow_mask_size>;
using GlowPaintLayers = std::map<std::string, std::shared_ptr<const GlowMask>, std::less<>>;
void publish_glow_paint(const GlowPaintLayers&);
std::shared_ptr<const GlowPaintLayers> glow_paint_layers();
void set_automatic_sign_glow_enabled(bool enabled);
bool automatic_sign_glow_enabled();
// Improve a sign's loaded retail image in memory and derive its coloured emission from the same texels.
std::shared_ptr<const GlowMask> refine_sign_texture(assets::SkateTexture&, const assets::GpuTexture* detail, float glow);
struct SignGlowLight { Vec3 position, normal, radiance; float range; };
std::vector<SignGlowLight> sign_glow_lights(const assets::SkateMap&, const GlowPaintLayers&);

// UV space retains texture wrapping. Painting one tile updates every instance of that texture.
bool paint_glow(GlowMask&, std::array<float,2> uv, float radius, float strength, bool erase,
                bool clamp_uv = false, std::uint32_t colour = 0x00ffffffu);

struct GlowPaintHit {
    std::string_view texture;
    std::array<float,2> uv;
    bool clamp_uv{};
};

class GlowPaintPicker {
public:
    void reset(const VisualMapData&, std::span<const assets::SkateTexture> world_textures);
    std::optional<GlowPaintHit> pick(const Ray&) const;
private:
    struct Vertex { Vec3 position; std::array<float,2> uv, decal_uv; };
    struct Face { std::array<std::uint32_t,3> vertices; std::uint32_t texture; bool decal, cull, clamp; };
    struct Block { Vec3 min, max; std::size_t first, end; };
    std::vector<Vertex> vertices_;
    std::vector<Face> faces_;
    std::vector<Block> blocks_;
    std::vector<std::string> names_;
};

} // namespace skate3::render
