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
// Glow Painter lamp textures (the user, 2026-11-30: paint the bulbs on the lamp posts and have them light like the street lamps):
// texture name -> light size (0.5 Small, 1 Medium, 2 Large). Their glow follows the Street Lamps setting (night only on Auto) and
// Lamp Temperature, and every painted patch of them in the district is a street lamp light (GlowPaintPicker::painted_lamps).
using GlowLampSizes = std::map<std::string, float, std::less<>>;
void publish_glow_lamps(const GlowLampSizes&);
std::shared_ptr<const GlowLampSizes> glow_lamp_textures();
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

// A light made from a painted lamp texture: one per lamp post (its bulbs: painted faces within 0.6 m of each other; the bulbs of
// one post within 2.2 m across and 1 m in height, as group_lamp_heads groups the street lamps' heads).
struct PaintedLamp {
    Vec3 position;
    float size = 1.f;
    float weight = 1.f;                        // the post's bulbs, each by its paint's Glow squared (a faint bulb, a faint light)
    std::array<float, 3> colour{1.f, 1.f, 1.f}; // the ink's mean colour (display RGB, brightest channel 1)
    bool coloured = false;                     // the ink is saturated: the light takes its colour, else Lamp Temperature
    float area = 0.f;                          // painted m^2
};
inline constexpr std::size_t painted_lamp_limit = 4096;

class GlowPaintPicker {
public:
    void reset(const VisualMapData&, std::span<const assets::SkateTexture> world_textures);
    std::optional<GlowPaintHit> pick(const Ray&) const;
    // Every placed instance of the lamp textures in this map: painted texels -> lights (at most painted_lamp_limit).
    std::vector<PaintedLamp> painted_lamps(const GlowPaintLayers&, const GlowLampSizes&) const;
private:
    struct Vertex { Vec3 position; std::array<float,2> uv, decal_uv; };
    struct Face { std::array<std::uint32_t,3> vertices; std::uint32_t texture; bool decal, cull, clamp; };
    struct Block { Vec3 min, max; std::size_t first, end; };
    std::vector<Vertex> vertices_;
    std::vector<Face> faces_;
    std::vector<Block> blocks_;
    std::vector<std::string> names_;
};
// The district's picker (debug_viewer.cpp at each map upload), for the mods: a snapshot, safe to keep while a new map loads.
void publish_glow_paint_picker(std::shared_ptr<const GlowPaintPicker>);
std::shared_ptr<const GlowPaintPicker> glow_paint_picker();

} // namespace skate3::render
