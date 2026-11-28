// SPDX-License-Identifier: GPL-3.0-only
// ==== button prompts ==== the PS3 texture arena reader (ps3_buttons.hpp) on arenas made here, so no game file is needed.
// With a folder as the argument (ctest passes SKATE3_PS3_FILES when it is set) it also reads the player's real PS3 copy:
// 66 glyphs of 64 x 64.
#include "skate3/assets/ps3_buttons.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace skate3::assets;

namespace {

int failures = 0;
#define CHECK(condition)                                                                       \
    do {                                                                                       \
        if (!(condition)) {                                                                    \
            ++failures;                                                                        \
            std::cerr << __FILE__ << ':' << __LINE__ << ": CHECK failed: " #condition << '\n'; \
        }                                                                                      \
    } while (false)

using Bytes = std::vector<std::uint8_t>;

void put32(Bytes& b, std::size_t at, std::uint32_t v) {
    if (b.size() < at + 4) b.resize(at + 4);
    b[at] = static_cast<std::uint8_t>(v >> 24);
    b[at + 1] = static_cast<std::uint8_t>(v >> 16);
    b[at + 2] = static_cast<std::uint8_t>(v >> 8);
    b[at + 3] = static_cast<std::uint8_t>(v);
}
void put16(Bytes& b, std::size_t at, std::uint16_t v) {
    if (b.size() < at + 2) b.resize(at + 2);
    b[at] = static_cast<std::uint8_t>(v >> 8);
    b[at + 1] = static_cast<std::uint8_t>(v);
}

struct Picture {
    std::string name;
    std::uint8_t format;
    std::uint16_t width, height;
    std::uint32_t pitch;
    Bytes pixels;
};

// A PS3 RW4 arena laid out like the game's buttons.rps3: header, the texture descriptors, the reference table with the
// names, the dictionary (pixel resource then descriptor, per texture), then the pixel area.
Bytes arena(const std::vector<Picture>& pictures) {
    Bytes b(0x60, 0);
    const std::uint8_t magic[12] = {0x89, 'R', 'W', '4', 'p', 's', '3', 0, 0x0D, 0x0A, 0x1A, 0x0A};
    std::copy(std::begin(magic), std::end(magic), b.begin());
    put32(b, 0x58, 1); // the PS3 arena type
    std::vector<std::uint32_t> descriptor(pictures.size());
    for (std::size_t i = 0; i < pictures.size(); ++i) {
        descriptor[i] = static_cast<std::uint32_t>(b.size());
        b.resize(b.size() + 0x28, 0);
        const auto& p = pictures[i];
        b[descriptor[i]] = p.format;
        b[descriptor[i] + 1] = 1; // mips
        b[descriptor[i] + 2] = 2; // 2D
        put32(b, descriptor[i] + 4, 0xAAE4);
        put16(b, descriptor[i] + 8, p.width);
        put16(b, descriptor[i] + 10, p.height);
        put16(b, descriptor[i] + 12, 1);
        put32(b, descriptor[i] + 0x10, p.pitch);
        put32(b, descriptor[i] + 0x14, 0);
        put32(b, descriptor[i] + 0x18, static_cast<std::uint32_t>(2 * i)); // its pixel resource's dictionary index
    }
    // the reference table: count, the offset of the first record, 24-byte records, then the names
    const auto table = static_cast<std::uint32_t>(b.size());
    const auto records = static_cast<std::uint32_t>(pictures.size());
    std::uint32_t name_at = 8 + 24 * records;
    b.resize(table + name_at, 0);
    put32(b, table, records);
    put32(b, table + 4, 8);
    for (std::uint32_t i = 0; i < records; ++i) {
        const std::uint32_t record = table + 8 + 24 * i;
        put32(b, record, name_at);
        put32(b, record + 16, 0x000200E8);
        put32(b, record + 20, 2 * i + 1); // handle: the descriptor's dictionary index
        const auto& name = pictures[i].name;
        b.insert(b.end(), name.begin(), name.end());
        b.push_back(0);
        name_at += static_cast<std::uint32_t>(name.size()) + 1;
    }
    const std::uint32_t table_size = static_cast<std::uint32_t>(b.size()) - table;
    while (b.size() % 4) b.push_back(0);
    const auto dictionary = static_cast<std::uint32_t>(b.size());
    const auto count = static_cast<std::uint32_t>(2 * pictures.size() + 1);
    b.resize(dictionary + 24 * count, 0);
    const auto base = static_cast<std::uint32_t>(b.size());
    std::uint32_t pixel_at = 0;
    const auto entry = [&](std::uint32_t index, std::uint32_t ptr, std::uint32_t size, std::uint32_t type) {
        put32(b, dictionary + 24 * index, ptr);
        put32(b, dictionary + 24 * index + 8, size);
        put32(b, dictionary + 24 * index + 20, type);
    };
    for (std::uint32_t i = 0; i < records; ++i) {
        entry(2 * i, pixel_at, static_cast<std::uint32_t>(pictures[i].pixels.size()), 0x00010034);
        entry(2 * i + 1, descriptor[i], 0x28, 0x000200E8);
        pixel_at += static_cast<std::uint32_t>(pictures[i].pixels.size());
    }
    entry(count - 1, table, table_size, 0x00EB000B);
    for (const auto& p : pictures) b.insert(b.end(), p.pixels.begin(), p.pixels.end());
    put32(b, 0x20, count);
    put32(b, 0x24, count);
    put32(b, 0x30, dictionary);
    put32(b, 0x44, base);
    return b;
}

// A DXT colour block of one colour: c0 = c1 = the 565 word, every index 0.
std::array<std::uint8_t, 8> solid(std::uint16_t c565) {
    return {static_cast<std::uint8_t>(c565), static_cast<std::uint8_t>(c565 >> 8), static_cast<std::uint8_t>(c565), static_cast<std::uint8_t>(c565 >> 8), 0, 0, 0, 0};
}
void append(Bytes& b, const std::array<std::uint8_t, 8>& part) { b.insert(b.end(), part.begin(), part.end()); }

const std::uint8_t* pixel(const skate3::assets::SkateTexture& t, std::uint32_t x, std::uint32_t y) { return t.rgba.data() + (std::size_t(y) * t.width + x) * 4; }
bool is(const std::uint8_t* p, int r, int g, int b, int a) { return p[0] == r && p[1] == g && p[2] == b && p[3] == a; }

void decode_tests() {
    // DXT5, 8 x 8 = four blocks in rows: red, green / blue, white at half alpha
    Bytes dxt5;
    const std::array<std::uint8_t, 8> opaque{255, 255, 0, 0, 0, 0, 0, 0}, half{128, 128, 0, 0, 0, 0, 0, 0};
    for (const auto& [alpha, colour] : {std::pair{opaque, std::uint16_t{0xF800}}, std::pair{opaque, std::uint16_t{0x07E0}}, std::pair{opaque, std::uint16_t{0x001F}},
                                        std::pair{half, std::uint16_t{0xFFFF}}}) {
        append(dxt5, alpha);
        append(dxt5, solid(colour));
    }
    // DXT5 with a ramp: alpha0 = 255 > alpha1 = 0, texel 0 uses step 0 (255), texel 1 step 1 (0), texel 2 step 2 (6/7 of the way up)
    Bytes ramp{255, 0, static_cast<std::uint8_t>(0 | (1 << 3) | (2 << 6)), 0, 0, 0, 0, 0};
    append(ramp, solid(0xFFFF));
    // DXT1, 4 x 4: c0 = black < c1 = white picks the three-colour mode; texel 0 -> c0, texel 1 -> c1, texel 2 -> the mix, texel 3 -> clear
    Bytes dxt1{0x00, 0x00, 0xFF, 0xFF, static_cast<std::uint8_t>(0 | (1 << 2) | (2 << 4) | (3 << 6)), 0, 0, 0};
    // DXT3, 4 x 4: explicit 4-bit alpha, texel 0 = 0xF, texel 1 = 0x0, texel 2 = 0x8; red
    Bytes dxt3{0x0F, 0x08, 0, 0, 0, 0, 0, 0};
    append(dxt3, solid(0xF800));
    // linear A8R8G8B8, 2 x 2 with a 16-byte row (padding after each row's two texels)
    Bytes argb(32, 0xEE);
    const std::uint8_t texels[4][4] = {{0xFF, 1, 2, 3}, {0x80, 4, 5, 6}, {0x40, 7, 8, 9}, {0x00, 10, 11, 12}};
    for (int i = 0; i < 4; ++i) std::copy(texels[i], texels[i] + 4, argb.begin() + (i / 2) * 16 + (i % 2) * 4);

    const Bytes file = arena({{"button_A.Texture", 0x88, 8, 8, 32, dxt5},
                              {"button_ramp.Texture", 0x88, 4, 4, 16, ramp},
                              {"source/images/button_B.Texture", 0x86, 4, 4, 8, dxt1},
                              {"button_X.Texture", 0x87, 4, 4, 16, dxt3},
                              {"button_Y.Texture", 0xA5, 2, 2, 16, argb}});
    CHECK(is_rps3(file));
    const auto textures = decode_rps3_textures(file, "made here");
    CHECK(textures.size() == 5);
    if (textures.size() != 5) return;
    const auto& a = textures[0];
    CHECK(a.name == "button_A.Texture" && a.width == 8 && a.height == 8 && a.rgba.size() == 8 * 8 * 4);
    CHECK(is(pixel(a, 0, 0), 255, 0, 0, 255) && is(pixel(a, 3, 3), 255, 0, 0, 255)); // rows top-down, blocks row-major
    CHECK(is(pixel(a, 4, 0), 0, 255, 0, 255) && is(pixel(a, 7, 3), 0, 255, 0, 255));
    CHECK(is(pixel(a, 0, 4), 0, 0, 255, 255) && is(pixel(a, 3, 7), 0, 0, 255, 255));
    CHECK(is(pixel(a, 4, 4), 255, 255, 255, 128) && is(pixel(a, 7, 7), 255, 255, 255, 128));
    const auto& steps = textures[1];
    CHECK(pixel(steps, 0, 0)[3] == 255 && pixel(steps, 1, 0)[3] == 0 && pixel(steps, 2, 0)[3] == (6 * 255) / 7 && pixel(steps, 3, 0)[3] == 255);
    const auto& b = textures[2];
    CHECK(b.name == "source/images/button_B.Texture" && b.width == 4);
    CHECK(is(pixel(b, 0, 0), 0, 0, 0, 255) && is(pixel(b, 1, 0), 255, 255, 255, 255) && is(pixel(b, 2, 0), 127, 127, 127, 255) && is(pixel(b, 3, 0), 0, 0, 0, 0));
    const auto& x = textures[3];
    CHECK(is(pixel(x, 0, 0), 255, 0, 0, 255) && is(pixel(x, 1, 0), 255, 0, 0, 0) && is(pixel(x, 2, 0), 255, 0, 0, 0x88));
    const auto& y = textures[4];
    CHECK(y.width == 2 && y.height == 2);
    CHECK(is(pixel(y, 0, 0), 1, 2, 3, 255) && is(pixel(y, 1, 0), 4, 5, 6, 128) && is(pixel(y, 0, 1), 7, 8, 9, 64) && is(pixel(y, 1, 1), 10, 11, 12, 0));

    // what is not read says so instead of giving a wrong picture
    const auto throws = [](const Bytes& bytes, std::string_view needle) {
        try {
            (void)decode_rps3_textures(bytes, "bad");
        } catch (const std::runtime_error& error) {
            return std::string_view(error.what()).find(needle) != std::string_view::npos;
        }
        return false;
    };
    CHECK(throws(arena({{"button_A.Texture", 0x85, 2, 2, 8, Bytes(16, 0)}}), "format 0x85")); // swizzled A8R8G8B8
    CHECK(throws(arena({{"button_A.Texture", 0x88, 64, 64, 256, Bytes(64, 0)}}), "cut short"));
    CHECK(throws(arena({{"button_A.Texture", 0x88, 0, 4, 16, Bytes(16, 0)}}), "invalid dimensions"));
    Bytes xbox = file;
    xbox[4] = 'x';
    xbox[5] = 'b';
    xbox[6] = '2';
    CHECK(!is_rps3(xbox) && throws(xbox, "not a PS3 RW4 arena"));
    CHECK(!is_rps3(Bytes(16, 0)) && throws(Bytes(16, 0), "not a PS3 RW4 arena"));
    Bytes cut = file;
    cut.resize(cut.size() - 40);
    CHECK(throws(cut, "outside the file"));
}

void folder_tests() {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / ("skate3_ps3_buttons_" + std::to_string(std::rand()));
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root / "empty");
    fs::create_directories(root / "dump" / "PS3_GAME" / "USRDIR" / "deep");
    Bytes block{255, 255, 0, 0, 0, 0, 0, 0};
    append(block, solid(0xF800));
    const Bytes file = arena({{"button_A.Texture", 0x88, 4, 4, 16, block}, {"sub/button_B.Texture", 0x88, 4, 4, 16, block}, {"logo.Texture", 0x88, 4, 4, 16, block}});
    const auto write = [](const fs::path& path, const Bytes& bytes) { std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())); };
    write(root / "dump" / "PS3_GAME" / "USRDIR" / "deep" / "buttons.rps3", file);
    write(root / "loose.psg", file);
    write(root / "notes.txt", Bytes{'h', 'i'});

    std::string why;
    CHECK(!load_ps3_buttons({}, &why) && why.find("no folder") != std::string::npos);
    CHECK(!load_ps3_buttons(root / "missing", &why) && why.find("not there") != std::string::npos);
    CHECK(!load_ps3_buttons(root / "empty", &why) && why.find("no fedynamic.big") != std::string::npos);
    CHECK(!load_ps3_buttons(root / "notes.txt", &why) && why.find("not a PS3 RW4 arena") != std::string::npos);
    // a loose file given by name
    auto loose = load_ps3_buttons(root / "loose.psg", &why);
    CHECK(loose && loose->glyphs.size() == 2 && loose->source.filename() == "loose.psg");
    if (loose && loose->glyphs.size() == 2) CHECK(loose->glyphs[0].name == "button_A.Texture" && loose->glyphs[1].name == "button_B.Texture"); // paths cut, others dropped
    // a dump's top folder: found a few levels down
    auto dump = load_ps3_buttons(root / "dump", &why);
    CHECK(dump && dump->glyphs.size() == 2 && dump->source.filename() == "buttons.rps3");
    fs::remove_all(root, ec);
}

// Every glyph of the game's set (a PS3 copy, or the one built into the game).
void full_set(const std::optional<Ps3Buttons>& buttons) {
    CHECK(buttons.has_value());
    if (!buttons) return;
    std::cout << buttons->glyphs.size() << " glyphs from " << buttons->source.string() << '\n';
    CHECK(buttons->glyphs.size() == 66);
    std::size_t with_alpha = 0;
    for (const auto& glyph : buttons->glyphs) {
        CHECK(glyph.name.starts_with("button_") && glyph.name.ends_with(".Texture") && glyph.width == 64 && glyph.height == 64);
        bool clear = false, solid_texel = false;
        for (std::size_t i = 3; i < glyph.rgba.size(); i += 4) {
            clear = clear || glyph.rgba[i] == 0;
            solid_texel = solid_texel || glyph.rgba[i] == 255;
        }
        with_alpha += clear && solid_texel ? 1u : 0u; // a picture on a clear ground
    }
    CHECK(with_alpha == buttons->glyphs.size());
    for (const char* name : {"button_A.Texture", "button_B.Texture", "button_X.Texture", "button_Y.Texture", "button_L_Bumper.Texture", "button_R_Trigger.Texture",
                             "button_Start.Texture", "button_Back.Texture", "button_DPad_Up_hud.Texture", "button_Stick_Left.Texture"})
        CHECK(std::any_of(buttons->glyphs.begin(), buttons->glyphs.end(), [&](const auto& glyph) { return glyph.name == name; }));
}

// The player's own PS3 copy.
int real_copy(const std::filesystem::path& where) {
    std::string why;
    const auto buttons = load_ps3_buttons(where, &why);
    if (!buttons) {
        std::cerr << "no PS3 button glyphs under " << where.string() << ":\n" << why;
        return 1;
    }
    full_set(buttons);
    return 0;
}

// Opaque texels of a glyph whose `strong` channel beats both others by 40 or more (Cross is blue, Circle red: the
// modded RPCS3 copies' Xbox-style art has a green A).
std::size_t tinted(const SkateTexture& glyph, int strong) {
    std::size_t n = 0;
    for (std::size_t i = 0; i + 3 < glyph.rgba.size(); i += 4) {
        if (glyph.rgba[i + 3] < 200) continue;
        const int c = glyph.rgba[i + strong], a = glyph.rgba[i + (strong + 1) % 3], b = glyph.rgba[i + (strong + 2) % 3];
        n += c >= a + 40 && c >= b + 40 ? 1u : 0u;
    }
    return n;
}

// The set built into the game (assets/art/ps3_buttons): always there, the stock PS3 art.
void built_in_tests() {
    std::string why;
    const auto buttons = built_in_ps3_buttons(&why);
    if (!buttons) std::cerr << why;
    full_set(buttons);
    if (!buttons) return;
    CHECK(buttons->source == "built in");
    const auto glyph = [&](std::string_view name) -> const SkateTexture* {
        for (const auto& g : buttons->glyphs)
            if (g.name == name) return &g;
        return nullptr;
    };
    const SkateTexture *cross = glyph("button_A.Texture"), *circle = glyph("button_B.Texture");
    CHECK(cross && circle);
    if (!cross || !circle) return;
    CHECK(tinted(*cross, 2) > 50 && tinted(*cross, 1) == 0);  // a blue Cross, no green
    CHECK(tinted(*circle, 0) > 50 && tinted(*circle, 1) == 0); // a red Circle
}

} // namespace

int main(int argc, char** argv) {
    decode_tests();
    folder_tests();
    built_in_tests();
    std::filesystem::path real;
    if (argc >= 2) real = argv[1];
    if (!real.empty()) failures += real_copy(real);
    if (failures) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "ps3 buttons tests passed" << (real.empty() ? " (no PS3 copy given: made-up arenas only)" : "") << '\n';
    return 0;
}
