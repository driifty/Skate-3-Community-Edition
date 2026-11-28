#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace skate3::render {

// HOST mod (local drop-in build, not retail): Game Settings > Video's Dynamic Shadows, Sky, Sky Lighting, Sky Rotation and Sky
// Brightness rows. assets/host_graphics.hpp publishes these and the renderer reads them every frame (as ui_palette for the HUD
// colours), so no host has to plumb them through FrameParams.
//  - dynamic_lighting: the world's baked lightmap is off (the native world programs read the white slot for their lightmap, word 33,
//    map.frag s3_world_word) and map.frag lights each world receiver live: the sun (FrameParams::world_shadow.sun) x N.L x its
//    shadow, plus a sky ambient (the custom sky's irradiance while Sky Lighting is on, else a fixed sky / ground hemisphere) x the
//    occlusion. The static world's sun shadow and occlusion are read from the baked lightmap (same sun direction), only as masks;
//    the cascades' character shadows stay as the programs draw them.
//  - dynamic_shadows false: draw_frame runs with the cascade, static world-shadow and park shadow passes and the deck shadow off
//    (FrameParams::shadows / world_shadow / park_shadow.draw / deck_occlusion), so every receiver reads a cleared, lit atlas and
//    the world shows its baked lightmaps alone.
//  - sky: the retail sky material (the family-40 dome, visual_material_flags bit 128) shows the equirectangular custom sky instead:
//    tone_out(radiance x sky_scale x the user exposure) along the view direction rotated by sky_rotation about +y.
//  - sky_light > 0: every other lit map.frag pixel is tinted by the sky's irradiance at its normal (sh, 9 rgb terms A_l L_lm,
//    sh_norm = 1 / luminance of the mean irradiance), mostly its colour with a little of its direction (map.frag host_sky_tint).
struct HostSkyImage {
    std::uint32_t width = 0, height = 0;
    std::vector<std::uint32_t> texels; // VK_FORMAT_E5B9G9R9_UFLOAT_PACK32, equirectangular, row 0 = straight up
    std::uint64_t id = 0;              // unique per decoded image (the renderer re-uploads when it changes)
};
struct HostLighting {
    bool dynamic_lighting = false;
    bool dynamic_shadows = true;
    bool sky = false;
    float sky_rotation = 0.f; // radians about +y
    float sky_scale = 1.f;    // linear radiance scale: automatic normalisation x 2^(brightness EV)
    float sky_light = 0.f;    // 0 off, 1 on
    std::array<std::array<float, 4>, 9> sh{};
    float sh_norm = 1.f;
    std::array<float, 3> sky_sun{}; // the sky's sun irradiance (file units, x sky_scale for the scene); 0 = none (a night sky)
    float sky_median = 0.f;         // the upper hemisphere's median luminance (file units): x sky_scale / 0.35 = the light level
    // The custom sky's sun direction (world space, toward it, after Sky Rotation) drives the light and every shadow fit
    // (viewer/src/debug_viewer.cpp host_shadow_sun) while Dynamic Lighting and Sky Lighting are on and the HDRI has a clear sun.
    bool sun_from_sky = false;
    std::array<float, 3> sky_sun_dir{};
    // Street Lamps (include/skate3/host_lamps.hpp finds them; map.frag host_lamp_light): 0 off, 1 automatic (lit while a custom
    // sky's light level is below dusk), 2 always on. lamp_brightness scales their light (1 = the default).
    int street_lamps = 0;
    float lamp_brightness = 1.f;
    std::array<float, 4> sun_temperature{}, lamp_temperature{}; // linear RGB at unit luminance, w = override enabled
    // Live Reflections: every reflective material (glass, water, shiny props) reflects a 256 x 256 cube rendered around the camera
    // (one face a frame, the world's opaque geometry) instead of the retail baked cube maps (vk_renderer.cpp record_reflect_face).
    bool live_reflections = false;
    // Atmosphere: fog 0 off, 1 light, 2 medium, 3 heavy (a haze with distance, in the horizon's colour, that hides the world's edge
    // and the horizon line); light_bloom: the strength of a soft halo in the air around lit lamps and spotlights (map.frag
    // host_light_halo), 0 off, 1 the default, up to 2.
    int fog = 0;
    float light_bloom = 0.f;
    // Subsurface Skin: the skater's skin (the character_skin / cac_face / cacstamp_skin programs) takes a cheap stand-in for
    // subsurface scattering on top of the game's own skin shading: light carried a little way round the terminator, red furthest,
    // and a red glow through thin edges lit from behind, from the sun and the street lamps (map.frag host_skin_scatter). 0 off,
    // 1 the default strength.
    float skin_scatter = 0.f;
    // Surface Detail (custom maps that carry them: Skater XL maps): their materials' normal maps, mask maps (occlusion, a sun
    // highlight by smoothness) and parallax occlusion from their height maps (map.frag host_detail; visual_material_flags::host_detail).
    bool surface_detail = false;
    // Ambient Occlusion (the Skater XL maps whose post-processing has it): darkening in corners, under ledges and round objects,
    // from the depth of the drawn image (ambient_occlusion.frag; FrameParams::ambient_occlusion has the map's strength).
    bool ambient_occlusion = false;
    // Neon Indicators: every location ribbon (challenge sign-up arrows, race chevrons and gates, Party Play / online indicators) gets a
    // round glowing tube along its curve under its retail glow strips (vk_renderer.cpp neon_tubes, ribbon_tube.vert / .frag), and the
    // arrows nearest the camera light their surroundings in their colour (map.frag host_neon_light).
    bool neon_indicators = false;
    bool scene_refinements = false;
    int foliage_season = 0;
};
inline std::mutex& host_sky_mutex() { static std::mutex m; return m; }
inline HostLighting& host_lighting_storage() { static HostLighting l; return l; }
inline std::shared_ptr<const HostSkyImage>& host_sky_image_storage() { static std::shared_ptr<const HostSkyImage> i; return i; }
// The loaded world's street lamps: `heads` the lit heads (xyz, for their glow) and `lights` one per lamp (its heads grouped by
// group_lamp_heads: xyz the heads' centre, w how many heads, the light's weight). The viewer sets the detected ones when a map loads
// (debug_viewer.cpp, include/skate3/host_lamps.hpp); a mod may replace them for this district (set_host_lamp_override: a curated
// list), and an editor may show a cursor light (set_host_lamp_cursor). district: the map's name ("University").
// spots: spotlights from a mod's list (entries with a direction): x, y, z, the direction it shines and its
// size. Sizes (a mod's list; detected lamps are 1): the light's reach x size and its strength x size^2 (Lamp Size: Small 0.5,
// Medium 1, Large 2). head_sizes runs beside heads, light_sizes beside lights (empty: all 1).
enum class HostLampForm : std::uint8_t { radial, flood, softbox, tube };

struct HostLampStyle {
    std::array<float, 3> colour{1.f, 1.f, 1.f}; // linear RGB
    float intensity = 1.f, cone = 0.82f;
    bool custom_colour = false;
    HostLampForm form = HostLampForm::radial;
    float range = 0.f; // metres; zero derives the original radius from size
    // A custom map's Blender light (debug_viewer.cpp from LITE + LITX; map.frag host_lamp_reach):
    //  - day: lit day and night, whatever the Street Lamps setting (its s3_night_only off); otherwise it is lit as the street lamps;
    //  - physical: lit as Blender lights it: an inverse square softened only by the light's own size (`size`: a point / spot light's
    //    Radius, an area light's disk-equivalent radius sqrt(area / pi)), intensity from its Power (debug_viewer.cpp custom_map_lamp), a spot's
    //    cone edge softened by its Spot Blend (shape w), an area light (form softbox) from the nearest point of its rectangle
    //    (shape xyz its half width, w its half height, about the light's direction), one-sided;
    //  - shape: as above (zero for a point light).
    bool day = false, physical = false;
    std::array<float, 4> shape{};
};

struct HostLamps {
    std::string district;
    std::vector<std::array<float, 4>> lights;
    std::vector<std::array<float, 3>> heads;
    std::vector<std::array<float, 7>> spots;
    std::vector<float> head_sizes, light_sizes;
    std::vector<HostLampStyle> head_styles, light_styles, spot_styles;
    // A custom map's emissive objects (GLOW): centre xyz, radius, colour rgb (brightest channel 1), Emission Strength: map.frag draws
    // a halo in that colour around each (host_emissive_halo), soft by day, strong when the street lamps are lit.
    std::vector<std::array<float, 8>> glows;
};
// Heads within 2.2 m across and 1 m in height of a group's first head are one lamp (a four-headed lamp is one light at its heads'
// centre, weighted by its head count), so fewer lights cover more lamps.
// Heads of one size only group together; `sizes` (beside heads, empty: all 1) gives each light's size in `light_sizes`.
inline std::vector<std::array<float, 4>> group_lamp_heads(const std::vector<std::array<float, 3>>& heads, const std::vector<float>& sizes = {},
                                                          std::vector<float>* light_sizes = nullptr) {
    std::vector<std::array<float, 4>> lights;
    std::vector<std::array<float, 3>> first;
    std::vector<float> group_size;
    for (std::size_t i = 0; i < heads.size(); ++i) {
        const auto& h = heads[i];
        const float size = i < sizes.size() ? sizes[i] : 1.f;
        std::size_t g = 0;
        for (; g < first.size(); ++g) {
            const float dx = first[g][0] - h[0], dz = first[g][2] - h[2];
            if (group_size[g] == size && dx * dx + dz * dz < 2.2f * 2.2f && std::fabs(first[g][1] - h[1]) < 1.f) break;
        }
        if (g == first.size()) { first.push_back(h); group_size.push_back(size); lights.push_back({0.f, 0.f, 0.f, 0.f}); }
        lights[g][0] += h[0]; lights[g][1] += h[1]; lights[g][2] += h[2]; lights[g][3] += 1.f;
    }
    for (auto& l : lights) { l[0] /= l[3]; l[1] /= l[3]; l[2] /= l[3]; }
    if (light_sizes) *light_sizes = group_size;
    return lights;
}
inline std::shared_ptr<const HostLamps>& host_lamps_storage() { static std::shared_ptr<const HostLamps> l; return l; }
inline std::shared_ptr<const HostLamps>& host_lamps_override_storage() { static std::shared_ptr<const HostLamps> l; return l; }
inline std::optional<std::array<float, 4>>& host_lamp_cursor_storage() { static std::optional<std::array<float, 4>> c; return c; } // xyz, size
inline HostLighting host_lighting() { std::scoped_lock lock(host_sky_mutex()); return host_lighting_storage(); }
inline void set_host_lighting(const HostLighting& l) { std::scoped_lock lock(host_sky_mutex()); host_lighting_storage() = l; }
// The lamps in use: a mod's list for this district when it set one, else the detected ones.
inline std::shared_ptr<const HostLamps> host_lamps() {
    std::scoped_lock lock(host_sky_mutex());
    return host_lamps_override_storage() ? host_lamps_override_storage() : host_lamps_storage();
}
inline std::shared_ptr<const HostLamps> host_detected_lamps() { std::scoped_lock lock(host_sky_mutex()); return host_lamps_storage(); }
// A newly loaded map: its detected lamps. A mod's list stays when it is for this same district (a reload of the map: a new scene, a
// visit to Edit Skater, or the mod having set it a moment before the map finished loading); a list for another district and the
// cursor are dropped. (It used to be dropped always, while the mod only sends its list again when the district name changes: the
// player's lamp list vanished on a reload and the detected lamps came back; user report.)
inline void set_host_lamps(std::shared_ptr<const HostLamps> lamps) {
    std::scoped_lock lock(host_sky_mutex());
    const auto& keep = host_lamps_override_storage();
    if (keep && !(lamps && keep->district == lamps->district)) host_lamps_override_storage().reset();
    host_lamps_storage() = std::move(lamps);
    host_lamp_cursor_storage().reset();
}
// A mod's list of lamp heads for the loaded district (nullptr: back to the detected lamps).
inline void set_host_lamp_override(std::shared_ptr<const HostLamps> lamps) { std::scoped_lock lock(host_sky_mutex()); host_lamps_override_storage() = std::move(lamps); }
inline bool host_lamps_overridden() { std::scoped_lock lock(host_sky_mutex()); return host_lamps_override_storage() != nullptr; }
inline std::optional<std::array<float, 4>> host_lamp_cursor() { std::scoped_lock lock(host_sky_mutex()); return host_lamp_cursor_storage(); }
inline void set_host_lamp_cursor(std::optional<std::array<float, 4>> c) { std::scoped_lock lock(host_sky_mutex()); host_lamp_cursor_storage() = c; }
inline std::shared_ptr<const HostSkyImage> host_sky_image() { std::scoped_lock lock(host_sky_mutex()); return host_sky_image_storage(); }
inline void set_host_sky_image(std::shared_ptr<const HostSkyImage> image) {
    std::scoped_lock lock(host_sky_mutex());
    host_sky_image_storage() = std::move(image);
}

// RGB9E5 packing (EXT_texture_shared_exponent), the format of HostSkyImage::texels.
inline std::uint32_t pack_rgb9e5(float r, float g, float b) {
    constexpr float max_value = 65408.f; // (2^9 - 1) / 2^9 x 2^15
    const auto clampf = [](float v) { return v > 0.f ? (v < max_value ? v : max_value) : 0.f; }; // also drops NaN
    r = clampf(r); g = clampf(g); b = clampf(b);
    const float m = std::max(r, std::max(g, b));
    if (m <= 0.f) return 0u;
    int e = 0;
    std::frexp(m, &e); // m = f x 2^e, f in [0.5, 1): floor(log2(m)) = e - 1
    int shared = std::max(-16, e - 1) + 1 + 15;
    float denom = std::ldexp(1.f, shared - 15 - 9);
    if (static_cast<int>(std::floor(m / denom + .5f)) == 512) { denom *= 2.f; ++shared; }
    const auto q = [&](float v) { const auto x = static_cast<std::uint32_t>(std::floor(v / denom + .5f)); return x > 511u ? 511u : x; };
    return q(r) | (q(g) << 9) | (q(b) << 18) | (static_cast<std::uint32_t>(shared) << 27);
}
// The inverse (checks).
inline void unpack_rgb9e5(std::uint32_t v, float out[3]) {
    const float scale = std::ldexp(1.f, static_cast<int>(v >> 27) - 15 - 9);
    out[0] = static_cast<float>(v & 511u) * scale;
    out[1] = static_cast<float>((v >> 9) & 511u) * scale;
    out[2] = static_cast<float>((v >> 18) & 511u) * scale;
}

} // namespace skate3::render
