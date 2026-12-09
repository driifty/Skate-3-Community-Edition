#include "skate3/assets/apt.hpp"
#include <bit>
#include <charconv>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace skate3::assets {
namespace {

[[noreturn]] void fail(const std::string& message) { throw std::runtime_error("APT: " + message); }

class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}
    std::span<const std::uint8_t> bytes(std::size_t offset, std::size_t size) const {
        if (offset > bytes_.size() || size > bytes_.size() - offset) fail("truncated data at " + std::to_string(offset));
        return bytes_.subspan(offset, size);
    }
    std::uint32_t u32(std::size_t o) const {
        const auto b = bytes(o, 4);
        return (std::uint32_t{b[0]} << 24) | (std::uint32_t{b[1]} << 16) | (std::uint32_t{b[2]} << 8) | b[3];
    }
    std::uint32_t offset(std::size_t o) const { return u32(o); }
    float f32(std::size_t o) const { return std::bit_cast<float>(u32(o)); }
    std::string string(std::size_t o) const {
        if (o == 0) return {};
        if (o >= bytes_.size()) fail("string offset outside file");
        std::size_t end = o;
        while (end < bytes_.size() && bytes_[end]) ++end;
        if (end == bytes_.size()) fail("unterminated string");
        return std::string(reinterpret_cast<const char*>(bytes_.data() + o), end - o);
    }
    std::string pointed_string(std::size_t o) const { return string(offset(o)); }
    void table(std::size_t o, std::size_t count, std::size_t stride) const {
        if (count && !o) fail("null table");
        if (count > std::numeric_limits<std::size_t>::max() / stride) fail("table size overflow");
        (void)bytes(o, count * stride);
    }
    AptMatrix matrix(std::size_t o) const {
        return {f32(o), f32(o + 4), f32(o + 8), f32(o + 12), f32(o + 16), f32(o + 20)};
    }
    AptRect rect(std::size_t o) const { return {f32(o), f32(o + 4), f32(o + 8), f32(o + 12)}; }
private:
    std::span<const std::uint8_t> bytes_;
};

void validate_character_id(std::uint32_t id, std::size_t count, std::size_t offset) {
    if (id >= count) fail("character id " + std::to_string(id) + " outside table at " + std::to_string(offset));
}

std::uint32_t read_action(const Reader& r, std::size_t o) {
    const std::uint32_t action = r.offset(o);
    if (!action) fail("null action stream");
    (void)r.bytes(action, 1);
    return action;
}

AptPlacement read_placement(const Reader& r, std::size_t o, bool v3) {
    (void)r.bytes(o, v3 ? 72 : 60);
    AptPlacement p;
    p.flags = r.u32(o);
    p.depth = static_cast<std::int32_t>(r.u32(o + 4));
    p.character_id = r.u32(o + 8);
    p.matrix = r.matrix(o + 12);
    p.colour_scale = r.u32(o + 36);
    p.colour_bias = r.u32(o + 40);
    p.ratio = r.f32(o + 44);
    const auto name = r.offset(o + 48);
    if (name) p.name = r.string(name);
    p.clip_depth = static_cast<std::int32_t>(r.u32(o + 52));
    const auto events = r.offset(o + 56);
    if (events) {
        const auto count = r.offset(events), table = r.offset(events + 4);
        r.table(table, count, 12);
        p.events.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            const auto e = table + i * 12;
            p.events.push_back({r.u32(e), r.u32(e + 4), read_action(r, e + 8)});
        }
    }
    if (v3) {
        const auto filters = r.u32(o + 64);
        if (filters) fail("placement filters are unsupported");
    }
    return p;
}

std::vector<AptFrame> read_movie(const Reader& r, std::size_t o) {
    const auto count = r.offset(o), table = r.offset(o + 4);
    r.table(table, count, 8);
    std::vector<AptFrame> frames;
    frames.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto f = table + i * 8;
        const auto controls_count = r.offset(f), controls_table = r.offset(f + 4);
        r.table(controls_table, controls_count, 4);
        AptFrame frame;
        frame.controls.reserve(controls_count);
        for (std::size_t j = 0; j < controls_count; ++j) {
            const auto c = r.offset(controls_table + j * 4);
            if (!c) fail("null control");
            AptControl control;
            switch (r.u32(c)) {
            case 1: control.kind = AptControl::Kind::action; control.action_offset = read_action(r, c + 4); break;
            case 2: control.kind = AptControl::Kind::label; control.label = r.pointed_string(c + 4); break;
            case 3: control.kind = AptControl::Kind::place; control.placement = read_placement(r, c + 4, false); break;
            case 4: control.kind = AptControl::Kind::remove; control.depth = static_cast<std::int32_t>(r.u32(c + 4)); break;
            case 5: control.kind = AptControl::Kind::background; control.colour = r.u32(c + 4); break;
            case 8: control.kind = AptControl::Kind::init_action; control.character_id = r.u32(c + 4); control.action_offset = read_action(r, c + 8); break;
            case 9: control.kind = AptControl::Kind::place; control.placement = read_placement(r, c + 4, true); break;
            default: fail("unsupported timeline control at " + std::to_string(c));
            }
            frame.controls.push_back(std::move(control));
        }
        frames.push_back(std::move(frame));
    }
    return frames;
}

AptCharacter read_character(const Reader& r, std::size_t o, std::size_t character_count) {
    (void)r.bytes(o, 16);
    const auto p = o + 16;
    AptCharacter c;
    switch (r.u32(o)) {
    case 1: c.kind = AptCharacter::Kind::shape; c.bounds = r.rect(p); break;
    case 2:
        c.kind = AptCharacter::Kind::text;
        c.text.bounds = r.rect(p);
        c.text.font_id = r.u32(p + 16);
        validate_character_id(c.text.font_id, character_count, p + 16);
        c.text.alignment = r.u32(p + 20);
        c.text.colour = r.u32(p + 24);
        c.text.height = r.f32(p + 28);
        c.text.read_only = r.u32(p + 32) != 0;
        c.text.multiline = r.u32(p + 36) != 0;
        c.text.word_wrap = r.u32(p + 40) != 0;
        c.text.initial_text = r.pointed_string(p + 44);
        c.text.variable = r.pointed_string(p + 48);
        break;
    case 3: {
        c.kind = AptCharacter::Kind::font;
        c.font_name = r.pointed_string(p);
        const auto count = r.offset(p + 4), table = r.offset(p + 8);
        r.table(table, count, 4);
        c.glyph_ids.reserve(count);
        for (std::size_t i = 0; i < count; ++i) c.glyph_ids.push_back(r.u32(table + i * 4));
        break;
    }
    case 5: c.kind = AptCharacter::Kind::sprite; c.frames = read_movie(r, p); break;
    case 7: c.kind = AptCharacter::Kind::bitmap; c.texture_id = r.u32(p); break;
    case 9: c.kind = AptCharacter::Kind::animation; c.frames = read_movie(r, p); break;
    default: fail("unsupported character at " + std::to_string(o));
    }
    return c;
}

std::vector<std::string_view> tokens(std::string_view text, std::string_view field) {
    const auto pos = text.find(field);
    if (pos == std::string_view::npos) fail("bitmap font missing " + std::string(field));
    const auto colon = text.find(':', pos + field.size());
    if (colon == std::string_view::npos) fail("bitmap font malformed " + std::string(field));
    std::vector<std::string_view> out;
    std::size_t i = colon + 1;
    while (i < text.size()) {
        while (i < text.size() && (text[i] == ',' || text[i] == ' ' || text[i] == '\t' || text[i] == '\r' || text[i] == '\n')) ++i;
        if (i == text.size()) break;
        const auto start = i;
        while (i < text.size() && text[i] != ',' && text[i] != ' ' && text[i] != '\t' && text[i] != '\r' && text[i] != '\n') ++i;
        out.push_back(text.substr(start, i - start));
    }
    return out;
}

template<class T> T parse_number(std::string_view token, std::string_view field) {
    T value{};
    const auto result = std::from_chars(token.data(), token.data() + token.size(), value);
    if (result.ec != std::errc{} || result.ptr != token.data() + token.size()) fail("invalid bitmap font number in " + std::string(field));
    return value;
}
float parse_scalar(std::string_view text, std::string_view field) {
    const auto values = tokens(text, field);
    if (values.empty()) fail("empty bitmap font scalar " + std::string(field));
    return parse_number<float>(values.front(), field);
}

} // namespace

AptAsset parse_apt(std::span<const std::uint8_t> bytes, std::span<const std::uint8_t> constants,
                   std::string source) {
    Reader r(bytes), cr(constants);
constexpr std::string_view magic6 = "Apt Data:1:6:4\x1a\0";
    constexpr std::string_view magic7 = "Apt Data:1:7:4\x1a\0";
    constexpr std::string_view magic8 = "Apt Data:1:8:4\x1a\0";
    constexpr std::string_view magic9 = "Apt Data:1:9:4\x1a\0";
    constexpr std::string_view const_magic = "Apt constant file\x1a\0\0";
    const bool known_magic = bytes.size() >= 16 && (
        std::memcmp(bytes.data(), magic6.data(), 16) == 0 ||
        std::memcmp(bytes.data(), magic7.data(), 16) == 0 ||
        std::memcmp(bytes.data(), magic8.data(), 16) == 0 ||
        std::memcmp(bytes.data(), magic9.data(), 16) == 0);
    if (!known_magic) fail("unsupported APT header");
    if (constants.size() < 20 || std::memcmp(constants.data(), const_magic.data(), 20) != 0) fail("invalid CONST header");
    const auto root = cr.offset(20);
    (void)r.bytes(root, 68);
    if (r.u32(root) != 9) fail("APT root character is not an animation");
    const auto count = r.offset(root + 28), table = r.offset(root + 32);
    r.table(table, count, 4);
    AptAsset out;
    out.source = std::move(source);
    out.width = r.u32(root + 36);
    out.height = r.u32(root + 40);
    out.milliseconds_per_frame = r.u32(root + 44);
    out.characters.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto o = r.offset(table + i * 4);
        if (o) out.characters.emplace_back(read_character(r, o, count));
        else out.characters.emplace_back(std::nullopt);
    }
    if (!count || r.offset(table) != root) fail("root character slot does not reference root");
    const auto import_count = r.offset(root + 48), import_table = r.offset(root + 52);
    r.table(import_table, import_count, 16);
    for (std::size_t i = 0; i < import_count; ++i) {
        const auto o = import_table + i * 16;
        const auto id = r.u32(o + 8);
        validate_character_id(id, count, o + 8);
        out.imports.push_back({r.pointed_string(o), r.pointed_string(o + 4), id});
    }
    const auto export_count = r.offset(root + 56), export_table = r.offset(root + 60);
    r.table(export_table, export_count, 8);
    for (std::size_t i = 0; i < export_count; ++i) {
        const auto o = export_table + i * 8;
        const auto id = r.u32(o + 4);
        validate_character_id(id, count, o + 4);
        out.exports.push_back({r.pointed_string(o), id});
    }
    // Constant items: (kind, value) pairs; kind 1 is a string in the .const file, 6 a float, 7 an int.
    const auto item_count = cr.offset(24), item_table = cr.offset(28);
    cr.table(item_table, item_count, 8);
    out.constants.reserve(item_count);
    for (std::size_t i = 0; i < item_count; ++i) {
        const auto kind = cr.u32(item_table + i * 8), value = cr.u32(item_table + i * 8 + 4);
        AptConstant c;
        if (kind == 1) { c.kind = AptConstant::Kind::string; c.text = cr.string(value); }
        else if (kind == 6) { c.kind = AptConstant::Kind::number; c.number = std::bit_cast<float>(value); }
        else if (kind == 7) { c.kind = AptConstant::Kind::number; c.number = static_cast<std::int32_t>(value); }
        else if (kind == 4) { c.kind = AptConstant::Kind::reg; c.number = static_cast<double>(value); } // ==== HUD Style ==== Skate 1
        out.constants.push_back(std::move(c));
    }
    out.bytes.assign(bytes.begin(), bytes.end());
    return out;
}

AptGeometry parse_apt_geo(std::span<const std::uint8_t> bytes) {
    Reader r(bytes);
    if (bytes.size() < 8 || std::memcmp(bytes.data(), "Sk8", 3) != 0) fail("invalid GEO header");
    const auto count = r.offset(4);
    r.table(8, count, 4);
    AptGeometry out;
    out.shapes.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto o = r.offset(8 + i * 4);
        if (!o) fail("null GEO shape");
        AptGeometryShape shape;
        shape.id = static_cast<std::int32_t>(r.u32(o));
        const auto elements = r.offset(o + 4);
        r.table(o + 8, elements, 4);
        shape.elements.reserve(elements);
        for (std::size_t j = 0; j < elements; ++j) {
            const auto e = r.offset(o + 8 + j * 4);
            if (!e) fail("null GEO element");
            AptGeometryElement element;
            switch (r.u32(e)) {
            case 0: element.kind = AptGeometryElement::Kind::line; break;
            case 1: element.kind = AptGeometryElement::Kind::solid; break;
            case 2: element.kind = AptGeometryElement::Kind::texture_clamped; break;
            case 3: element.kind = AptGeometryElement::Kind::texture_wrapped; break;
            default: fail("unsupported GEO element kind");
            }
            for (std::size_t k = 0; k < 4; ++k) element.colour[k] = r.f32(e + 4 + k * 4);
            element.texture_id = static_cast<std::int32_t>(r.u32(e + 20));
            element.texture_matrix = r.matrix(e + 24);
            const auto triangles = r.offset(e + 48);
            const auto vertices = triangles * (element.kind == AptGeometryElement::Kind::line ? 2u : 3u);
            if ((element.kind == AptGeometryElement::Kind::solid && !triangles) ||
                ((element.kind == AptGeometryElement::Kind::texture_clamped || element.kind == AptGeometryElement::Kind::texture_wrapped) && triangles != 2))
                fail("invalid GEO element triangle count");
            r.table(e + 52, vertices, 8);
            element.positions.reserve(vertices);
            for (std::size_t k = 0; k < vertices; ++k)
                element.positions.push_back({r.f32(e + 52 + k * 8), r.f32(e + 56 + k * 8)});
            shape.elements.push_back(std::move(element));
        }
        out.shapes.push_back(std::move(shape));
    }
    return out;
}

const AptGeometryShape* AptGeometry::shape(std::int32_t id) const {
    for (const auto& value : shapes) if (value.id == id) return &value;
    return nullptr;
}

AptBitmapFont parse_apt_bitmap_font(std::span<const std::uint8_t> bytes) {
    const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    AptBitmapFont out;
    out.size = parse_scalar(text, "\nSize");
    out.weight = parse_scalar(text, "Weight");
    out.ascent = parse_scalar(text, "Ascent");
    out.line_height = parse_scalar(text, "LineHeight");
    auto metrics = tokens(text, "GlyphMetricsMap");
    if (metrics.empty()) fail("missing glyph count");
    const auto count = parse_number<std::int32_t>(metrics[0], "GlyphMetricsMap");
    if (count < 0 || metrics.size() < 1 + std::size_t(count) * 9) fail("invalid glyph count");
    for (std::int32_t i = 0; i < count; ++i) {
        std::int32_t v[9]{};
        for (std::size_t j = 0; j < 9; ++j) v[j] = parse_number<std::int32_t>(metrics[1 + std::size_t(i) * 9 + j], "GlyphMetricsMap");
        out.glyphs[v[0]] = {static_cast<float>(v[4]), static_cast<float>(v[5]),
            static_cast<float>(v[2] + v[6]), static_cast<float>(v[3] - v[7]),
            static_cast<float>(v[8]), static_cast<float>(v[6]), static_cast<float>(-v[7])};
    }
    auto chars = tokens(text, "CharMapSet");
    if (chars.empty()) fail("missing character-map count");
    const auto char_count = parse_number<std::int32_t>(chars[0], "CharMapSet");
    if (char_count < 0 || chars.size() < 1 + std::size_t(char_count) * 2) fail("invalid character-map count");
    for (std::int32_t i = 0; i < char_count; ++i) {
        const auto code = parse_number<std::int32_t>(chars[1 + std::size_t(i) * 2], "CharMapSet");
        const auto glyph = parse_number<std::int32_t>(chars[2 + std::size_t(i) * 2], "CharMapSet");
        out.character_map[static_cast<std::uint16_t>(code)] = glyph;
    }
    return out;
}

const AptGlyph* AptBitmapFont::mapped_glyph(std::uint16_t code) const {
    const auto c = character_map.find(code);
    if (c == character_map.end()) return nullptr;
    const auto g = glyphs.find(c->second);
    return g == glyphs.end() ? nullptr : &g->second;
}

} // namespace skate3::assets
