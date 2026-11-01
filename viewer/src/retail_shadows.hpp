#pragma once
#include "skate3/assets/skate_map.hpp"
#include "skate3/render/shadows.hpp"
#include "skate3/render/vk_renderer.hpp"
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

// Retail inputs for the dynamic shadows and the deck occlusion, read from the
// user's own disc data (research/SHADOWS.md). Nothing is cached or written.
namespace skate3::viewer {

struct RetailShadowData {
    render::CascadeShadowSettings cascades;  // in use: rendering/cascade_shadowmap, or a CAS camera's collection (named)
    render::CascadeShadowSettings base;      // rendering/cascade_shadowmap
    std::map<std::string, render::CascadeShadowSettings, std::less<>> named; // location "cas": the cac_cameras' csm_* collections
    Vec3 sun{};                              // render_locations/<location>.sun_position
    std::array<float, 4> deck_params{};      // rendering/deck_ao (f_DeckAO_Params)
    std::array<float, 4> deck_colour{};      // f_DeckAO_Colour (827F1710 b <= 0 branch: zero)
    std::optional<assets::SkateTexture> board_occlusion; // globaltextures.rx2 board_occlusion.Texture
};

// `big_dir` holds db.big and miscboot.big. Throws std::runtime_error on missing data.
RetailShadowData load_retail_shadow_data(const std::filesystem::path& big_dir, std::string_view location);

} // namespace skate3::viewer
