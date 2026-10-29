#include "retail_shadows.hpp"
#include "skate3/viewer/scene_sun.hpp"
#include <cmath>
#include <iostream>
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/assets/big_archive.hpp"
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/rx2_ui_textures.hpp"
#include <bit>
#include <stdexcept>

namespace skate3::viewer {
namespace {

float be_float(std::span<const std::uint8_t> raw, std::size_t at) {
    if (raw.size() < at + 4) throw std::runtime_error("shadow data: short attribute value");
    return std::bit_cast<float>(std::uint32_t(raw[at]) << 24 | std::uint32_t(raw[at + 1]) << 16 | std::uint32_t(raw[at + 2]) << 8 | raw[at + 3]);
}

const assets::AttribValue& field(const assets::AttribDatabase& db, const assets::AttribCollection& c, std::uint64_t key) {
    const auto resolved = db.resolve_field(c, key);
    if (!resolved || !resolved->value) throw std::runtime_error("shadow data: missing attribute " + assets::attrib_hex_name(key));
    return *resolved->value;
}

} // namespace

RetailShadowData load_retail_shadow_data(const std::filesystem::path& big_dir, std::string_view location) {
    RetailShadowData out;
    const auto db = assets::load_attrib_database(big_dir / "db.big");
    // 827FFFB0 reads class "rendering"; gameplay selects cascade_shadowmap (82531A38).
    const auto* csm = db.find_collection("rendering", "cascade_shadowmap");
    if (!csm) throw std::runtime_error("shadow data: rendering/cascade_shadowmap missing");
    const auto number = [&](std::uint64_t key) { return be_float(field(db, *csm, key).raw, 0); };
    auto& s = out.cascades;
    s.half_extent = {number(0x3DA30A653B340F2Eull), number(0x43068E047BC3FEDFull), number(0x519DAFE05B687030ull)};
    s.depth_margin = number(0xAED1DC9295489604ull);          // layout +100 -> S+80
    s.fixed_depth_range = field(db, *csm, 0xFAABDFDD8BC4A547ull).raw.front() != 0;
    s.fixed_near = number(0x6B114AB816CAE7E0ull);            // layout +92 -> S+100
    s.fixed_far = number(0xF4754B764F978624ull);             // layout +96 -> S+104
    s.blur_sigma_5 = number(0x15156791C9303D0Bull);
    s.blur_sigma_3 = number(0xA98B942A445B1E08ull);
    const auto& mask = field(db, *csm, 0x62C03852C5F4D2ABull).raw;
    s.centre_mask = {be_float(mask, 0), be_float(mask, 4), be_float(mask, 8)};
    s.blur_bias = {number(0xDFF18F9762A56E8Dull), 0.f, 0.f, 0.f}; // only .x is written (827FFFB0)
    const auto& self = field(db, *csm, 0x025E617C7D1937D0ull).raw;
    s.self_bias = {be_float(self, 0), be_float(self, 4), be_float(self, 8), number(0x02064C6BA5928870ull)};

    const auto* where = db.find_collection("render_locations", location);
    if (!where) throw std::runtime_error("shadow data: render_locations/" + std::string(location) + " missing");
    const auto sun = db.resolve_field(*where, std::string_view("sun_position"));
    if (!sun || !sun->value) throw std::runtime_error("shadow data: sun_position missing");
    out.sun = {be_float(sun->value->raw, 0), be_float(sun->value->raw, 4), be_float(sun->value->raw, 8)};
    if (viewer::scene_sun_yaw_degrees != 0.f) { // character-creator set is turned (see scene_sun.hpp)
        const float yaw = viewer::scene_sun_yaw_degrees * 3.14159265358979f / 180.f, c = std::cos(yaw), si = std::sin(yaw);
        const float px = out.sun.x, pz = out.sun.z;
        out.sun.x = px * c + pz * si;
        out.sun.z = -px * si + pz * c;
    }

    // 827F1710 fills f_DeckAO_Params x/y/z from these deck_ao fields (INFERRED:
    // the post-FX collection at +2368 is rendering/deck_ao; it alone holds them).
    const auto* deck = db.find_collection("rendering", "deck_ao");
    if (!deck) throw std::runtime_error("shadow data: rendering/deck_ao missing");
    const auto deck_number = [&](std::uint64_t key) { return be_float(field(db, *deck, key).raw, 0); };
    out.deck_params = {deck_number(0x196AED84AB3EF932ull), deck_number(0xC80DF1088E67A19Bull), deck_number(0xC5415DD3823B6B29ull), 0.f};
    out.deck_colour = {0.f, 0.f, 0.f, 0.f};

    const assets::BigArchive boot(big_dir / "miscboot.big");
    const auto* entry = boot.find("data/content/textures/globaltextures.rx2");
    if (!entry) throw std::runtime_error("shadow data: globaltextures.rx2 missing from miscboot.big");
    const auto rx2 = boot.read(*entry);
    out.board_occlusion = assets::decode_rx2_rgb565_texture(rx2, "board_occlusion.Texture");
    if (!out.board_occlusion) throw std::runtime_error("shadow data: board_occlusion.Texture missing");
    return out;
}

} // namespace skate3::viewer
