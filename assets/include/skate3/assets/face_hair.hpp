// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== face hair ==== (HOST, Community Edition; user 2026-12-07: "make it so eyebrows have there own colour picker ... make more extensive
// facial hair types port the ones from skate 1 and 2 and also add goatees")
// RECOVERED: every game paints brows and beards into the head's diffuse map (one map per tone x beard x beard colour x brow x brow colour);
// there is no beard part. Within a game the maps agree texel for texel outside the hair, so the hair is the difference between a black
// bearded head and the clean shaven one. Skate 3's men also have heads with no brows; its women do not (their brows are taken out by
// comparing the six styles and filling each column from the skin above and below).
// The hair is drawn as TU3's face program (cac_face_defaultPS) draws i_decal: mix(diffuse^2 x skin colour, decal.rgb, decal.a x i_params.z),
// on the diffuse UVs. Nothing else binds it on a face, and it comes after the skin colour, so a colour looks the same on every skin.
// PROVISIONAL: the landmarks that bring Skate 1's face layout to Skate 3's, the new styles' outlines, and the hair colour's brightness.
#include "skate3/assets/cas_parts.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::assets {

enum class FaceHairArt { skate3, skate2, skate1 };
struct FaceHairStyle {
    const char* id;    // saved in the readable record and sent online ([a-z0-9_])
    const char* label; // the Facial Hair row
    FaceHairArt art;   // the game whose drawing it is (the new styles are cut from Skate 3's own beard)
    const char* from;  // that game's FacialHairStyle
};
std::span<const FaceHairStyle> face_hair_styles();
const FaceHairStyle* find_face_hair_style(std::string_view id);

// What a skater's head wears beyond its part: a style (worn on a clean shaven Skate 3 head), a brow colour, and a colour for the game's
// own beard the head is painted with (user 2026-12-10: "the eyebrow and beard thing are meant to be seperate from the hair in color"; a
// style's colour is style_colour). Colours are cac_colour bases (what i_modulateColor1 takes).
struct FaceHairLook {
    std::string style;
    std::array<float, 3> style_colour{};
    std::optional<std::array<float, 3>> brow;
    std::optional<std::array<float, 3>> beard;
    bool empty() const { return style.empty() && !brow && !beard; }
    bool operator==(const FaceHairLook&) const = default;
};

class FaceHairBuilder {
public:
    using Read = std::function<SkateTexture(std::uint64_t texture)>; // a decoded cas texture
    // The head material's maps with the look: `textures` (by channel) changed in place, the i_decal map returned. nullopt (nothing
    // changed) when the head or the art is not there. Thread-safe; what it takes from the art is kept.
    std::optional<SkateTexture> apply(const CasDb& db, std::uint64_t model, std::uint64_t material, const FaceHairLook& look, const Read& read,
                                      std::vector<std::pair<std::string, SkateTexture>>& textures);

private:
    using Mask = std::vector<float>; // 512 x 512 coverage
    const Mask* art(const CasDb&, FaceHairArt, const std::string& from, const Read&);
    const Mask* style(const CasDb&, const FaceHairStyle&, const Read&);
    std::mutex mutex_;
    std::map<std::string, Mask> masks_;
};

} // namespace skate3::assets
