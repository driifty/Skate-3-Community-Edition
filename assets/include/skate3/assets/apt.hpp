#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace skate3::assets {

struct AptMatrix { float a{1.f}, b{}, c{}, d{1.f}, tx{}, ty{}; };
struct AptRect { float left{}, top{}, right{}, bottom{}; };
struct AptPoint { float x{}, y{}; };

struct AptPlacement {
    std::uint32_t flags{}, character_id{};
    std::int32_t depth{}, clip_depth{};
    AptMatrix matrix;
    std::uint32_t colour_scale{}, colour_bias{};
    float ratio{};
    std::optional<std::string> name;
    struct Event { std::uint32_t triggers{}, key_code{}, action_offset{}; };
    std::vector<Event> events;
};

struct AptControl {
    enum class Kind { action, init_action, label, place, remove, background } kind{};
    AptPlacement placement;
    std::string label;
    std::int32_t depth{};
    std::uint32_t colour{}, character_id{}, action_offset{};
};
struct AptFrame { std::vector<AptControl> controls; };
struct AptText {
    AptRect bounds;
    std::uint32_t font_id{}, alignment{}, colour{};
    float height{};
    bool read_only{}, multiline{}, word_wrap{};
    std::string initial_text, variable;
};
struct AptCharacter {
    enum class Kind { empty, shape, text, font, sprite, bitmap, animation } kind{Kind::empty};
    AptRect bounds;
    AptText text;
    std::string font_name;
    std::vector<std::uint32_t> glyph_ids;
    std::uint32_t texture_id{};
    std::vector<AptFrame> frames;
};
struct AptImport { std::string file, name; std::uint32_t character_id{}; };
struct AptExport { std::string name; std::uint32_t character_id{}; };
// One entry of the .const item table that DefineDictionary/Push operands index.
struct AptConstant {
    // ==== HUD Style ==== reg: kind 4, a register (`number` = its index): Skate 1's compiler pushes registers through the table
    // (Push [(4, 1)] = register 1); Skate 2's and Skate 3's use PushRegister and have none
    enum class Kind { other, string, number, reg } kind{};
    std::string text;
    double number{};
};
struct AptAsset {
    std::uint32_t width{}, height{}, milliseconds_per_frame{};
    std::string source;
    std::vector<std::optional<AptCharacter>> characters;
    std::vector<AptImport> imports;
    std::vector<AptExport> exports;
    // The movie image, kept so frame action streams (AptControl::action_offset) can be run.
    std::vector<std::uint8_t> bytes;
    std::vector<AptConstant> constants;
};

AptAsset parse_apt(std::span<const std::uint8_t> apt, std::span<const std::uint8_t> constants,
                   std::string source = {});

struct AptGeometryElement {
    enum class Kind { line, solid, texture_clamped, texture_wrapped } kind{};
    float colour[4]{};
    std::int32_t texture_id{};
    AptMatrix texture_matrix;
    std::vector<AptPoint> positions;
};
struct AptGeometryShape { std::int32_t id{}; std::vector<AptGeometryElement> elements; };
struct AptGeometry { std::vector<AptGeometryShape> shapes; const AptGeometryShape* shape(std::int32_t id) const; };
AptGeometry parse_apt_geo(std::span<const std::uint8_t>);

struct AptGlyph {
    float width{}, height{}, u{}, v{}, advance{}, x_offset{}, y_offset{};
};
struct AptBitmapFont {
    float size{}, weight{}, ascent{}, line_height{}; // size in points; glyph metrics are pixels at 96 dpi
    std::map<std::int32_t, AptGlyph> glyphs;
    std::map<std::uint16_t, std::int32_t> character_map;
    const AptGlyph* mapped_glyph(std::uint16_t code) const;
};
AptBitmapFont parse_apt_bitmap_font(std::span<const std::uint8_t>);

} // namespace skate3::assets
