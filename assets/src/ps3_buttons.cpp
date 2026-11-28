// SPDX-License-Identifier: GPL-3.0-only
// ==== button prompts ==== the PS3 game's controller glyphs, read from the player's PS3 copy (ps3_buttons.hpp).
#include "skate3/assets/ps3_buttons.hpp"

#include "skate3/assets/big_archive.hpp"
#include "skate3/io/long_path.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>
#include <stdexcept>

namespace skate3::assets {
namespace {

constexpr std::uint32_t kTexture = 0x000200E8, kPixels = 0x00010034, kReferences = 0x00EB000B;
constexpr std::uint8_t kDxt1 = 0x86, kDxt3 = 0x87, kDxt5 = 0x88, kArgb = 0x85;
constexpr std::uint8_t kLinear = 0x20, kUnnormalised = 0x40; // CellGcmTexture format flags

[[noreturn]] void fail(const std::string& source, const std::string& what) {
    throw std::runtime_error("RPS3: " + what + (source.empty() ? std::string() : " (" + source + ")"));
}

struct Reader {
    std::span<const std::uint8_t> data;
    const std::string& source;
    void need(std::uint64_t offset, std::uint64_t size, const char* what) const {
        if (offset > data.size() || size > data.size() - offset) fail(source, std::string(what) + " is outside the file");
    }
    std::uint32_t u32(std::uint64_t o) const {
        need(o, 4, "a field");
        return (std::uint32_t(data[o]) << 24) | (std::uint32_t(data[o + 1]) << 16) | (std::uint32_t(data[o + 2]) << 8) | data[o + 3];
    }
    std::uint16_t u16(std::uint64_t o) const {
        need(o, 2, "a field");
        return static_cast<std::uint16_t>((data[o] << 8) | data[o + 1]);
    }
    std::uint8_t u8(std::uint64_t o) const {
        need(o, 1, "a field");
        return data[o];
    }
};

struct Entry {
    std::uint32_t ptr, size, type;
};

std::uint8_t expand5(unsigned v) { return static_cast<std::uint8_t>((v << 3) | (v >> 2)); }
std::uint8_t expand6(unsigned v) { return static_cast<std::uint8_t>((v << 2) | (v >> 4)); }

// One 4x4 block of a DXT1 / DXT3 / DXT5 image (the DDS layout: little-endian inside the block) into `out`.
void decode_block(const std::uint8_t* block, std::uint8_t format, SkateTexture& out, std::uint32_t bx, std::uint32_t by) {
    const std::uint8_t* colour = format == kDxt1 ? block : block + 8;
    const unsigned c0 = colour[0] | (unsigned(colour[1]) << 8), c1 = colour[2] | (unsigned(colour[3]) << 8);
    std::array<std::array<std::uint8_t, 4>, 4> palette{};
    const auto rgb = [](unsigned v) { return std::array<std::uint8_t, 4>{expand5((v >> 11) & 31), expand6((v >> 5) & 63), expand5(v & 31), 255}; };
    palette[0] = rgb(c0);
    palette[1] = rgb(c1);
    if (format != kDxt1 || c0 > c1) {
        for (unsigned k = 0; k < 3; ++k) {
            palette[2][k] = static_cast<std::uint8_t>((2 * palette[0][k] + palette[1][k]) / 3);
            palette[3][k] = static_cast<std::uint8_t>((palette[0][k] + 2 * palette[1][k]) / 3);
        }
        palette[2][3] = palette[3][3] = 255;
    } else { // DXT1's three colours and a clear one
        for (unsigned k = 0; k < 3; ++k) palette[2][k] = static_cast<std::uint8_t>((palette[0][k] + palette[1][k]) / 2);
        palette[2][3] = 255;
        palette[3] = {0, 0, 0, 0};
    }
    const std::uint32_t indices = std::uint32_t(colour[4]) | (std::uint32_t(colour[5]) << 8) | (std::uint32_t(colour[6]) << 16) | (std::uint32_t(colour[7]) << 24);
    std::array<std::uint8_t, 16> alpha;
    alpha.fill(255);
    if (format == kDxt3) {
        for (unsigned i = 0; i < 16; ++i) alpha[i] = static_cast<std::uint8_t>(((block[i / 2] >> (4 * (i & 1))) & 15) * 17);
    } else if (format == kDxt5) {
        std::array<std::uint8_t, 8> steps{block[0], block[1]};
        if (steps[0] > steps[1]) {
            for (unsigned i = 1; i <= 6; ++i) steps[i + 1] = static_cast<std::uint8_t>(((7 - i) * steps[0] + i * steps[1]) / 7);
        } else {
            for (unsigned i = 1; i <= 4; ++i) steps[i + 1] = static_cast<std::uint8_t>(((5 - i) * steps[0] + i * steps[1]) / 5);
            steps[6] = 0;
            steps[7] = 255;
        }
        std::uint64_t bits = 0;
        for (unsigned i = 0; i < 6; ++i) bits |= std::uint64_t(block[2 + i]) << (8 * i);
        for (unsigned i = 0; i < 16; ++i) alpha[i] = steps[(bits >> (3 * i)) & 7];
    }
    for (unsigned i = 0; i < 16; ++i) {
        const std::uint32_t x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
        if (x >= out.width || y >= out.height) continue;
        const auto& c = palette[(indices >> (2 * i)) & 3];
        std::uint8_t* dst = out.rgba.data() + (std::size_t(y) * out.width + x) * 4;
        dst[0] = c[0];
        dst[1] = c[1];
        dst[2] = c[2];
        dst[3] = format == kDxt1 ? c[3] : alpha[i];
    }
}

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::vector<std::uint8_t> read_file(const std::filesystem::path& path) {
    skate3::io::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open the file");
    return skate3::io::read_rest(in);
}

// The arena's button_ textures named "button_A.Texture", as the Xbox set is keyed.
std::vector<SkateTexture> button_glyphs(std::vector<SkateTexture> textures) {
    for (SkateTexture& glyph : textures)
        if (const auto slash = glyph.name.find_last_of("/\\"); slash != std::string::npos) glyph.name.erase(0, slash + 1);
    std::erase_if(textures, [](const SkateTexture& glyph) { return !glyph.name.starts_with("button_"); });
    return textures;
}

} // namespace

// assets/art/ps3_buttons as a C++ source (cmake/embed_files.cmake, assets/CMakeLists.txt).
std::span<const unsigned char> ps3_buttons_file(std::string_view path);

bool is_rps3(std::span<const std::uint8_t> bytes) {
    static constexpr std::uint8_t magic[7] = {0x89, 'R', 'W', '4', 'p', 's', '3'};
    return bytes.size() >= 0x5C && std::memcmp(bytes.data(), magic, sizeof magic) == 0;
}

std::vector<SkateTexture> decode_rps3_textures(std::span<const std::uint8_t> arena, std::string source_name) {
    if (!is_rps3(arena)) fail(source_name, "not a PS3 RW4 arena (an .rps3 / .psg file)");
    const Reader r{arena, source_name};
    const std::uint32_t count = r.u32(0x20), dictionary = r.u32(0x30), base = r.u32(0x44);
    if (count > 1000000) fail(source_name, "implausible dictionary count");
    r.need(dictionary, 24ull * count, "the dictionary");
    std::vector<Entry> entries(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint64_t o = std::uint64_t(dictionary) + 24ull * i;
        entries[i] = {r.u32(o), r.u32(o + 8), r.u32(o + 20)};
    }
    // the names: reference records {name offset, hash, guid, type, handle = the texture's dictionary index}
    std::map<std::uint32_t, std::string> names;
    for (const Entry& e : entries) {
        if (e.type != kReferences || e.size < 8) continue;
        r.need(e.ptr, e.size, "a reference table");
        const std::uint32_t records = r.u32(e.ptr), first = r.u32(e.ptr + 4);
        if (std::uint64_t(first) + 24ull * records > e.size) fail(source_name, "a reference table runs past its entry");
        for (std::uint32_t i = 0; i < records; ++i) {
            const std::uint64_t o = std::uint64_t(e.ptr) + first + 24ull * i;
            const std::uint32_t name = r.u32(o), handle = r.u32(o + 20);
            if (!name || name >= e.size) continue;
            const auto* begin = arena.data() + e.ptr + name;
            const auto* end = arena.data() + e.ptr + e.size;
            names[handle] = std::string(begin, std::find(begin, end, std::uint8_t{0}));
        }
    }
    std::vector<SkateTexture> out;
    for (std::uint32_t i = 0; i < count; ++i) {
        const Entry& e = entries[i];
        if (e.type != kTexture) continue;
        const auto found = names.find(i);
        const std::string name = found != names.end() ? found->second : "texture" + std::to_string(i);
        if (e.size < 0x1C) fail(source_name, "a texture descriptor is too small: " + name);
        r.need(e.ptr, e.size, "a texture descriptor");
        const std::uint8_t stored = r.u8(e.ptr), format = static_cast<std::uint8_t>(stored & ~(kLinear | kUnnormalised));
        const std::uint32_t width = r.u16(e.ptr + 8), height = r.u16(e.ptr + 10);
        const std::uint32_t pitch = r.u32(e.ptr + 0x10), offset = r.u32(e.ptr + 0x14), resource = r.u32(e.ptr + 0x18);
        if (!width || !height || width > 8192 || height > 8192) fail(source_name, "invalid dimensions: " + name);
        if (resource >= count || entries[resource].type != kPixels) fail(source_name, "a texture without a pixel resource: " + name);
        const Entry& pixels = entries[resource];
        if (offset > pixels.size) fail(source_name, "pixels start past their resource: " + name);
        r.need(std::uint64_t(base) + pixels.ptr, pixels.size, "a pixel resource");
        const auto data = arena.subspan(std::size_t(base) + pixels.ptr + offset, pixels.size - offset);
        SkateTexture texture;
        texture.name = name;
        texture.width = width;
        texture.height = height;
        texture.rgba.resize(std::size_t(width) * height * 4);
        if (format == kDxt1 || format == kDxt3 || format == kDxt5) {
            const std::uint32_t bw = (width + 3) / 4, bh = (height + 3) / 4;
            const std::size_t block = format == kDxt1 ? 8 : 16;
            if (std::size_t(bw) * bh * block > data.size()) fail(source_name, "the top mip is cut short: " + name);
            for (std::uint32_t by = 0; by < bh; ++by)
                for (std::uint32_t bx = 0; bx < bw; ++bx) decode_block(data.data() + (std::size_t(by) * bw + bx) * block, format, texture, bx, by);
        } else if (format == kArgb && (stored & kLinear)) {
            const std::size_t row = std::max<std::size_t>(pitch, std::size_t(width) * 4);
            if (row * (height - 1) + std::size_t(width) * 4 > data.size()) fail(source_name, "the top mip is cut short: " + name);
            for (std::uint32_t y = 0; y < height; ++y)
                for (std::uint32_t x = 0; x < width; ++x) {
                    const std::uint8_t* s = data.data() + row * y + std::size_t(x) * 4; // A R G B
                    std::uint8_t* d = texture.rgba.data() + (std::size_t(y) * width + x) * 4;
                    d[0] = s[1];
                    d[1] = s[2];
                    d[2] = s[3];
                    d[3] = s[0];
                }
        } else {
            char code[8];
            std::snprintf(code, sizeof code, "0x%02X", stored);
            fail(source_name, std::string("texture format ") + code + " is not read (DXT1, DXT3, DXT5 and linear A8R8G8B8 are): " + name);
        }
        out.push_back(std::move(texture));
    }
    return out;
}

std::optional<Ps3Buttons> load_ps3_buttons(const std::filesystem::path& where, std::string* why) {
    namespace fs = std::filesystem;
    std::string notes;
    const auto note = [&](const fs::path& place, const std::string& text) { notes += skate3::io::plain_path(place).string() + ": " + text + '\n'; };
    std::vector<fs::path> files;
    std::error_code ec;
    if (where.empty()) {
        if (why) *why = "no folder given\n";
        return std::nullopt;
    }
    if (skate3::io::is_regular_file(where, ec)) {
        files.push_back(where);
    } else if (skate3::io::is_directory(where, ec)) {
        for (const char* relative : {"buttons.rps3", "buttons.psg", "fedynamic.big", "USRDIR/data/big/fedynamic.big", "PS3_GAME/USRDIR/data/big/fedynamic.big",
                                     "data/big/fedynamic.big"})
            if (const fs::path file = where / relative; skate3::io::is_regular_file(file, ec)) files.push_back(file);
        if (files.empty()) { // a disc dump or an emulator's folder above the game: look a few levels down
            for (skate3::io::recursive_directory_iterator it(where, ec), end; !ec && it != end && files.size() < 8; it.increment(ec)) {
                if (it.depth() >= 5) it.disable_recursion_pending();
                const std::string file = lower(it->path().filename().string());
                if (file == "fedynamic.big" || file == "buttons.rps3" || file == "buttons.psg") files.push_back(it->path());
            }
        }
        if (files.empty()) note(where, "no fedynamic.big (and no buttons.rps3 / buttons.psg) in it");
    } else {
        note(where, "not there");
    }
    for (const fs::path& file : files) {
        try {
            std::vector<std::uint8_t> bytes;
            if (lower(file.extension().string()) == ".big") {
                const BigArchive archive(file);
                const BigEntry* entry = archive.find(ps3_buttons_path);
                if (!entry) {
                    note(file, "has no " + std::string(ps3_buttons_path) + " (is it the Xbox 360 game's?)");
                    continue;
                }
                bytes = archive.read(*entry);
            } else {
                bytes = read_file(file);
            }
            Ps3Buttons buttons{button_glyphs(decode_rps3_textures(bytes, file.filename().string())), skate3::io::plain_path(file)};
            if (!buttons.glyphs.empty()) return buttons;
            note(file, "holds no button_ textures");
        } catch (const std::exception& error) {
            note(file, error.what());
        }
    }
    if (why) *why = notes;
    return std::nullopt;
}

std::optional<Ps3Buttons> built_in_ps3_buttons(std::string* why) {
    const std::span<const unsigned char> file = ps3_buttons_file("buttons.rps3");
    const std::span<const std::uint8_t> bytes(reinterpret_cast<const std::uint8_t*>(file.data()), file.size());
    try {
        Ps3Buttons buttons{button_glyphs(decode_rps3_textures(bytes, "buttons.rps3 (built in)")), "built in"};
        if (!buttons.glyphs.empty()) return buttons;
        if (why) *why = "built in: holds no button_ textures\n";
    } catch (const std::exception& error) {
        if (why) *why = std::string("built in: ") + error.what() + '\n';
    }
    return std::nullopt;
}

} // namespace skate3::assets
