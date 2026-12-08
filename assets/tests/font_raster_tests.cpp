// SPDX-License-Identifier: GPL-3.0-only
// ==== Custom Font ==== font files drawn into atlases (assets/font_raster.hpp): Windows' Arial as .ttf and as a .woff made here from
// it (its tables stored, not compressed: WOFF 1.0 allows that), a .ttc, a file that is not a font, and the extensions taken.
#include "skate3/assets/font_raster.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace sa = skate3::assets;

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    std::cout << (ok ? "ok   " : "FAIL ") << what << '\n';
    if (!ok) ++failures;
}
std::vector<std::uint8_t> read(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
std::uint32_t be32(const std::vector<std::uint8_t>& b, std::size_t at) {
    return (static_cast<std::uint32_t>(b[at]) << 24) | (static_cast<std::uint32_t>(b[at + 1]) << 16) | (static_cast<std::uint32_t>(b[at + 2]) << 8) | b[at + 3];
}
std::uint16_t be16(const std::vector<std::uint8_t>& b, std::size_t at) { return static_cast<std::uint16_t>((b[at] << 8) | b[at + 1]); }
void put32(std::vector<std::uint8_t>& b, std::uint32_t v) { for (int s = 24; s >= 0; s -= 8) b.push_back(static_cast<std::uint8_t>(v >> s)); }
void put16(std::vector<std::uint8_t>& b, std::uint16_t v) { b.push_back(static_cast<std::uint8_t>(v >> 8)); b.push_back(static_cast<std::uint8_t>(v)); }

// A WOFF 1.0 file of an sfnt font: the header, a table directory, each table stored as it is (compLength == origLength), 4-aligned.
std::vector<std::uint8_t> woff_of(const std::vector<std::uint8_t>& sfnt) {
    const std::uint16_t tables = be16(sfnt, 4);
    struct Table { std::uint32_t tag, checksum, offset, length; };
    std::vector<Table> t;
    std::uint32_t sfnt_size = 12 + 16u * tables;
    for (std::uint16_t i = 0; i < tables; ++i) {
        const std::size_t r = 12 + 16u * i;
        t.push_back({be32(sfnt, r), be32(sfnt, r + 4), be32(sfnt, r + 8), be32(sfnt, r + 12)});
        sfnt_size += (t.back().length + 3) & ~3u;
    }
    std::vector<std::uint8_t> out;
    put32(out, 0x774F4646); // wOFF
    put32(out, be32(sfnt, 0));
    put32(out, 0);          // length: below
    put16(out, tables);
    put16(out, 0);
    put32(out, sfnt_size);
    put16(out, 1); put16(out, 0); // version 1.0
    for (int i = 0; i < 5; ++i) put32(out, 0); // no metadata, no private block
    std::uint32_t data = 44 + 20u * tables;
    std::vector<std::uint32_t> at;
    for (const auto& x : t) { at.push_back(data); data += (x.length + 3) & ~3u; }
    for (std::size_t i = 0; i < t.size(); ++i) {
        put32(out, t[i].tag); put32(out, at[i]); put32(out, t[i].length); put32(out, t[i].length); put32(out, t[i].checksum);
    }
    for (const auto& x : t) {
        out.insert(out.end(), sfnt.begin() + x.offset, sfnt.begin() + x.offset + x.length);
        while (out.size() % 4) out.push_back(0);
    }
    const auto length = static_cast<std::uint32_t>(out.size());
    for (int k = 0; k < 4; ++k) out[8 + k] = static_cast<std::uint8_t>(length >> (24 - 8 * k));
    return out;
}

// the coverage inside a glyph's box in the atlas
unsigned coverage(const sa::AptBitmapFont& f, const sa::SkateTexture& atlas, char16_t c) {
    const auto* g = f.mapped_glyph(c);
    if (!g) return 0;
    unsigned sum = 0;
    for (int y = 0; y < static_cast<int>(g->height); ++y)
        for (int x = 0; x < static_cast<int>(g->width); ++x)
            sum += atlas.rgba[(static_cast<std::size_t>(g->v + y) * atlas.width + static_cast<std::size_t>(g->u + x)) * 4 + 3];
    return sum;
}
} // namespace

int main() {
    char* windir = nullptr;
    std::size_t n = 0;
    const fs::path fonts = (_dupenv_s(&windir, &n, "WINDIR") == 0 && windir) ? fs::path(windir) / "Fonts" : fs::path("C:/Windows/Fonts");
    std::free(windir);
    const auto temp = fs::temp_directory_path() / "skate3_font_raster_tests";
    fs::create_directories(temp);

    check(sa::is_font_file("a.TTF") && sa::is_font_file("b.otf") && sa::is_font_file("c.ttc") && sa::is_font_file("d.woff") &&
              sa::is_font_file("e.Woff2") && sa::is_font_file("f.otc") && !sa::is_font_file("g.png") && !sa::is_font_file("h"),
          "font files are .ttf .otf .ttc .otc .woff .woff2, any case");

    const auto arial = fonts / "arial.ttf";
    if (!fs::exists(arial)) {
        std::cout << "no " << arial.string() << ": the font checks need Windows' Arial\nALL PASSED\n";
        return 0;
    }
    std::string error;
    const auto ttf = sa::rasterize_font(arial, &error);
    check(ttf.has_value(), "Arial (.ttf) is drawn" + (error.empty() ? std::string() : ": " + error));
    if (ttf) {
        std::cout << "     family \"" << ttf->family << "\", " << ttf->metrics.glyphs.size() << " glyphs at " << ttf->em << " px an em, capitals "
                  << ttf->cap_height << " px\n";
        check(ttf->family == "Arial", "its family name is Arial");
        check(ttf->metrics.glyphs.size() >= 200 && ttf->metrics.glyphs.size() <= sa::font_characters().size(),
              "every character the game draws that Arial has (ASCII, Latin-1, quotes, dashes, euro ...)");
        check(ttf->atlas.width == 1024 && ttf->atlas.height == 1024 && ttf->atlas.rgba.size() == 1024u * 1024u * 4u && ttf->em >= 40.f,
              "a 1024 x 1024 atlas, drawn large (at least 40 px an em)");
        const auto* a = ttf->metrics.mapped_glyph(u'A');
        const auto* space = ttf->metrics.mapped_glyph(u' ');
        check(a && a->width > 0 && a->height > 0 && a->y_offset < 0 && a->advance > a->width * .8f && coverage(ttf->metrics, ttf->atlas, u'A') > 1000,
              "'A' has a box above the baseline, its advance and its coverage in the atlas");
        check(space && space->width == 0 && space->advance > 0, "a space has no box, only its advance");
        check(ttf->atlas.rgba[0] == 255 && ttf->atlas.rgba[1] == 255 && ttf->atlas.rgba[2] == 255, "the atlas is white, its coverage in alpha (as the game's)");
        check(ttf->cap_height > ttf->em * .6f && ttf->cap_height < ttf->em * .8f && ttf->metrics.ascent > ttf->cap_height &&
                  ttf->metrics.line_height > ttf->metrics.ascent,
              "the capital height (Arial: 0.716 em), ascent and line height");
        const auto* ga = ttf->glow_metrics.mapped_glyph(u'A');
        check(ga && a && ga->width == a->width + 12 && ga->x_offset == a->x_offset - 6 && coverage(ttf->glow_metrics, ttf->glow, u'A') > 1000,
              "the glow copy: each glyph blurred, 6 px wider on every side");
        check(ttf->metrics.mapped_glyph(u'\u00E9') && ttf->metrics.mapped_glyph(u'\u20AC') && ttf->metrics.mapped_glyph(u'\u2019'),
              "accents, the euro and curly quotes are in");
        check(ttf->metrics.character_map.at(0x2020) == ttf->metrics.character_map.at(0x00AB) &&
                  ttf->metrics.character_map.at(0x2021) == ttf->metrics.character_map.at(0x00BB) &&
                  ttf->glow_metrics.character_map.at(0x2020) == ttf->glow_metrics.character_map.at(0x00AB),
              "U+2020 / U+2021 (the game's angle quotes) draw the font's << / >>");

        // the same font as a WOFF
        const auto woff_path = temp / "arial.woff";
        {
            const auto w = woff_of(read(arial));
            std::ofstream(woff_path, std::ios::binary).write(reinterpret_cast<const char*>(w.data()), static_cast<std::streamsize>(w.size()));
        }
        error.clear();
        const auto woff = sa::rasterize_font(woff_path, &error);
        check(woff && woff->metrics.glyphs.size() == ttf->metrics.glyphs.size() && woff->family == "Arial" &&
                  coverage(woff->metrics, woff->atlas, u'A') == coverage(ttf->metrics, ttf->atlas, u'A'),
              "Arial as a .woff: unpacked by DirectWrite, the same glyphs" + (error.empty() ? std::string() : ": " + error));
    }
    for (const char* collection : {"cambria.ttc", "msgothic.ttc", "simsun.ttc"}) {
        const auto ttc = fonts / collection;
        if (!fs::exists(ttc)) continue;
        error.clear();
        const auto c = sa::rasterize_font(ttc, &error);
        check(c && c->metrics.mapped_glyph(u'A'), std::string("a collection (") + collection + "): its first font, \"" + (c ? c->family : error) + "\"");
        break;
    }
    const auto fake = temp / "not_a_font.ttf";
    std::ofstream(fake) << "this is not a font, just text with the wrong name on it\n";
    error.clear();
    check(!sa::rasterize_font(fake, &error) && !error.empty(), "a text file called .ttf is refused: " + error);
    check(sa::font_family_name(arial) == "Arial" && sa::font_family_name(fake).empty(), "font_family_name: Arial; nothing for the text file");

    std::error_code ec;
    fs::remove_all(temp, ec);
    std::cout << (failures ? "FAILED " + std::to_string(failures) : std::string("ALL PASSED")) << '\n';
    return failures ? 1 : 0;
}
