// SPDX-License-Identifier: GPL-3.0-only
// ==== Custom Font ==== a font file drawn into a bitmap atlas the game's text renderer takes (font_raster.hpp), through DirectWrite.
#include "skate3/assets/font_raster.hpp"
#include "skate3/io/long_path.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwrite_3.h>
#include <wrl/client.h>
#endif

namespace skate3::assets {
namespace {

std::vector<char16_t> build_characters() {
    std::vector<char16_t> out;
    for (char16_t c = 0x20; c <= 0x7E; ++c) out.push_back(c);
    for (char16_t c = 0xA0; c <= 0xFF; ++c) out.push_back(c);
    // the Windows-1252 extras: en / em dash, curly quotes, bullet, ellipsis, angle quotes, euro, trademark, OE oe S s Y Z z; and the
    // rest of the game font's punctuation: hyphens and dashes, reversed quotes, one-dot leader, primes
    for (char16_t c : std::initializer_list<char16_t>{0x2013, 0x2014, 0x2018, 0x2019, 0x201A, 0x201C, 0x201D, 0x201E, 0x2022, 0x2026,
                       0x2039, 0x203A, 0x20AC, 0x2122, 0x0152, 0x0153, 0x0160, 0x0161, 0x0178, 0x017D, 0x017E,
                       0x2010, 0x2011, 0x2012, 0x2015, 0x201B, 0x201F, 0x2024, 0x2032, 0x2033})
        out.push_back(c);
    return out;
}

std::string lower_extension(const std::filesystem::path& p) {
    std::string e = p.extension().string();
    for (auto& c : e) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return e;
}

// One glyph as drawn: its coverage (w x h bytes), where its box sits from the pen on the baseline, and the pen's step.
struct Drawn {
    char16_t code = 0;
    int w = 0, h = 0, left = 0, top = 0;
    float advance = 0.f;
    std::vector<std::uint8_t> coverage;
};

// Glyph boxes packed in rows (tallest first) into a size x size atlas with `pad` pixels round each; false when they do not fit.
// out_xy: each glyph's top-left in the atlas, in `glyphs` order.
bool pack(const std::vector<std::pair<int, int>>& boxes, int size, int pad, std::vector<std::pair<int, int>>& out_xy) {
    std::vector<std::size_t> order(boxes.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return boxes[a].second > boxes[b].second; });
    out_xy.assign(boxes.size(), {0, 0});
    int x = pad, y = pad, row = 0;
    for (const auto i : order) {
        const auto [w, h] = boxes[i];
        if (w == 0 || h == 0) continue;
        if (x + w + pad > size) { x = pad; y += row + pad; row = 0; }
        if (w + 2 * pad > size || y + h + pad > size) return false;
        out_xy[i] = {x, y};
        x += w + pad;
        row = std::max(row, h);
    }
    return true;
}

// A blurred copy of a coverage bitmap, `r` pixels wider on every side: three box blurs (close to a Gaussian), a little brighter so
// the halo reads like the game's glow atlas.
std::vector<std::uint8_t> blurred(const Drawn& g, int r, int& w, int& h) {
    w = g.w + 2 * r;
    h = g.h + 2 * r;
    std::vector<float> a(static_cast<std::size_t>(w) * h, 0.f), b(a.size(), 0.f);
    for (int y = 0; y < g.h; ++y)
        for (int x = 0; x < g.w; ++x) a[static_cast<std::size_t>(y + r) * w + (x + r)] = g.coverage[static_cast<std::size_t>(y) * g.w + x] / 255.f;
    const int k = std::max(1, r / 2);
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                float s = 0.f;
                int n = 0;
                for (int d = -k; d <= k; ++d) if (x + d >= 0 && x + d < w) { s += a[static_cast<std::size_t>(y) * w + x + d]; ++n; }
                b[static_cast<std::size_t>(y) * w + x] = s / static_cast<float>(n);
            }
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                float s = 0.f;
                int n = 0;
                for (int d = -k; d <= k; ++d) if (y + d >= 0 && y + d < h) { s += b[static_cast<std::size_t>(y + d) * w + x]; ++n; }
                a[static_cast<std::size_t>(y) * w + x] = s / static_cast<float>(n);
            }
    }
    std::vector<std::uint8_t> out(a.size());
    for (std::size_t i = 0; i < a.size(); ++i) out[i] = static_cast<std::uint8_t>(std::clamp(a[i] * 1.6f, 0.f, 1.f) * 255.f + .5f);
    return out;
}

// The atlas and the AptBitmapFont of `drawn` glyphs (empty glyphs keep their advance); false when they do not fit.
bool build_atlas(const std::vector<Drawn>& drawn, int size, int pad, const std::string& name, const AptBitmapFont& base, AptBitmapFont& metrics,
                 SkateTexture& atlas) {
    std::vector<std::pair<int, int>> boxes;
    for (const auto& g : drawn) boxes.emplace_back(g.w, g.h);
    std::vector<std::pair<int, int>> xy;
    if (!pack(boxes, size, pad, xy)) return false;
    metrics = base;
    metrics.glyphs.clear();
    metrics.character_map.clear();
    atlas = {};
    atlas.name = name;
    atlas.width = atlas.height = static_cast<std::uint32_t>(size);
    atlas.rgba.assign(static_cast<std::size_t>(size) * size * 4, 0);
    for (std::size_t i = 0; i < atlas.rgba.size(); i += 4) atlas.rgba[i] = atlas.rgba[i + 1] = atlas.rgba[i + 2] = 255; // white
    for (std::size_t i = 0; i < drawn.size(); ++i) {
        const auto& g = drawn[i];
        const auto [x, y] = xy[i];
        for (int row = 0; row < g.h; ++row)
            for (int col = 0; col < g.w; ++col)
                atlas.rgba[(static_cast<std::size_t>(y + row) * size + (x + col)) * 4 + 3] = g.coverage[static_cast<std::size_t>(row) * g.w + col];
        AptGlyph glyph;
        glyph.width = static_cast<float>(g.w);
        glyph.height = static_cast<float>(g.h);
        glyph.u = static_cast<float>(x);
        glyph.v = static_cast<float>(y);
        glyph.advance = g.advance;
        glyph.x_offset = static_cast<float>(g.left);
        glyph.y_offset = static_cast<float>(g.top); // negative above the baseline, as the retail fonts' (-bearing y)
        const auto id = static_cast<std::int32_t>(i);
        metrics.glyphs.emplace(id, glyph);
        metrics.character_map.emplace(static_cast<std::uint16_t>(g.code), id);
    }
    // The game's text writes angle quotes as U+2020 / U+2021 (its Futura draws them as << / >>, and draws U+00AB / U+00BB as the
    // skate. logo and a lightning bolt): those two codes take the font's own << / >>.
    static constexpr std::uint16_t kAngleQuotes[2][2]{{0x2020, 0x00AB}, {0x2021, 0x00BB}};
    for (const auto& alias : kAngleQuotes)
        if (const auto it = metrics.character_map.find(alias[1]); it != metrics.character_map.end()) metrics.character_map.emplace(alias[0], it->second);
    return true;
}

#ifdef _WIN32
using Microsoft::WRL::ComPtr;

std::vector<std::uint8_t> read_bytes(const std::filesystem::path& file) {
    io::ifstream in(file, std::ios::binary);
    if (!in) return {};
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

struct Face {
    ComPtr<IDWriteFactory5> factory;
    ComPtr<IDWriteInMemoryFontFileLoader> loader;
    ComPtr<IDWriteFontFace> face;
    std::string family;
    ~Face() { if (factory && loader) factory->UnregisterFontFileLoader(loader.Get()); }
};

std::string narrow(const wchar_t* w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string out(static_cast<std::size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, out.data(), n, nullptr, nullptr);
    return out;
}

bool open_face(const std::filesystem::path& path, Face& out, std::string* error) {
    const auto fail = [&](const std::string& why) { if (error) *error = path.filename().string() + ": " + why; return false; };
    auto bytes = read_bytes(path);
    if (bytes.size() < 12) return fail("not readable or too short");
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory5), reinterpret_cast<IUnknown**>(out.factory.GetAddressOf()))))
        return fail("DirectWrite 5 (Windows 10 1703 or later) is not available");
    // web fonts: unpacked to the font inside (WOFF: zlib tables; WOFF2: Brotli and the glyf transform)
    const auto container = out.factory->AnalyzeContainerType(bytes.data(), static_cast<UINT32>(bytes.size()));
    if (container == DWRITE_CONTAINER_TYPE_WOFF || container == DWRITE_CONTAINER_TYPE_WOFF2) {
        ComPtr<IDWriteFontFileStream> stream;
        if (FAILED(out.factory->UnpackFontFile(container, bytes.data(), static_cast<UINT32>(bytes.size()), &stream))) return fail("the web font does not unpack");
        UINT64 size = 0;
        const void* data = nullptr;
        void* context = nullptr;
        if (FAILED(stream->GetFileSize(&size)) || FAILED(stream->ReadFileFragment(&data, 0, size, &context))) return fail("the web font does not unpack");
        bytes.assign(static_cast<const std::uint8_t*>(data), static_cast<const std::uint8_t*>(data) + size);
        stream->ReleaseFileFragment(context);
    }
    if (FAILED(out.factory->CreateInMemoryFontFileLoader(&out.loader)) || FAILED(out.factory->RegisterFontFileLoader(out.loader.Get()))) {
        out.loader.Reset();
        return fail("no in-memory font loader");
    }
    ComPtr<IDWriteFontFile> file;
    if (FAILED(out.loader->CreateInMemoryFontFileReference(out.factory.Get(), bytes.data(), static_cast<UINT32>(bytes.size()), nullptr, &file)))
        return fail("DirectWrite does not take it");
    BOOL supported = FALSE;
    DWRITE_FONT_FILE_TYPE file_type{};
    DWRITE_FONT_FACE_TYPE face_type{};
    UINT32 faces = 0;
    if (FAILED(file->Analyze(&supported, &file_type, &face_type, &faces)) || !supported || faces == 0) return fail("not a font file DirectWrite reads");
    if (FAILED(out.factory->CreateFontFace(face_type, 1, file.GetAddressOf(), 0, DWRITE_FONT_SIMULATIONS_NONE, &out.face))) return fail("no font face");
    ComPtr<IDWriteFontFace3> face3;
    if (SUCCEEDED(out.face.As(&face3))) {
        ComPtr<IDWriteLocalizedStrings> names;
        if (SUCCEEDED(face3->GetFamilyNames(&names)) && names && names->GetCount() > 0) {
            UINT32 index = 0;
            BOOL exists = FALSE;
            if (FAILED(names->FindLocaleName(L"en-us", &index, &exists)) || !exists) index = 0;
            UINT32 length = 0;
            if (SUCCEEDED(names->GetStringLength(index, &length))) {
                std::wstring w(length + 1, L'\0');
                if (SUCCEEDED(names->GetString(index, w.data(), length + 1))) out.family = narrow(w.c_str());
            }
        }
    }
    return true;
}

// Each character the font has, drawn at `em` pixels per em: 8-bit grayscale coverage (DirectWrite's grayscale antialiasing).
std::vector<Drawn> draw_glyphs(const Face& f, float em) {
    DWRITE_FONT_METRICS m{};
    f.face->GetMetrics(&m);
    const float du = em / static_cast<float>(std::max<UINT16>(1, m.designUnitsPerEm));
    std::vector<Drawn> out;
    for (const char16_t c : font_characters()) {
        const UINT32 cp = c;
        UINT16 glyph = 0;
        if (FAILED(f.face->GetGlyphIndices(&cp, 1, &glyph)) || (glyph == 0 && c != u' ')) continue;
        DWRITE_GLYPH_METRICS gm{};
        if (FAILED(f.face->GetDesignGlyphMetrics(&glyph, 1, &gm, FALSE))) continue;
        Drawn d;
        d.code = c;
        d.advance = static_cast<float>(gm.advanceWidth) * du;
        DWRITE_GLYPH_RUN run{};
        const FLOAT zero = 0.f;
        run.fontFace = f.face.Get();
        run.fontEmSize = em;
        run.glyphCount = 1;
        run.glyphIndices = &glyph;
        run.glyphAdvances = &zero;
        ComPtr<IDWriteGlyphRunAnalysis> analysis;
        if (SUCCEEDED(f.factory->CreateGlyphRunAnalysis(&run, nullptr, DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC, DWRITE_MEASURING_MODE_NATURAL,
                                                        DWRITE_GRID_FIT_MODE_DISABLED, DWRITE_TEXT_ANTIALIAS_MODE_GRAYSCALE, 0.f, 0.f, &analysis))) {
            RECT r{};
            if (SUCCEEDED(analysis->GetAlphaTextureBounds(DWRITE_TEXTURE_ALIASED_1x1, &r)) && r.right > r.left && r.bottom > r.top) {
                d.w = r.right - r.left;
                d.h = r.bottom - r.top;
                d.left = r.left;
                d.top = r.top;
                d.coverage.resize(static_cast<std::size_t>(d.w) * d.h);
                if (FAILED(analysis->CreateAlphaTexture(DWRITE_TEXTURE_ALIASED_1x1, &r, d.coverage.data(), static_cast<UINT32>(d.coverage.size())))) {
                    d.w = d.h = 0;
                    d.coverage.clear();
                }
            }
        }
        out.push_back(std::move(d));
    }
    return out;
}
#endif

} // namespace

bool is_font_file(const std::filesystem::path& p) {
    const auto e = lower_extension(p);
    return e == ".ttf" || e == ".otf" || e == ".ttc" || e == ".otc" || e == ".woff" || e == ".woff2";
}

std::span<const char16_t> font_characters() {
    static const std::vector<char16_t> characters = build_characters();
    return characters;
}

std::optional<RasterFont> rasterize_font(const std::filesystem::path& file, std::string* error, std::uint32_t atlas_size) {
#ifdef _WIN32
    Face face;
    if (!open_face(file, face, error)) return std::nullopt;
    DWRITE_FONT_METRICS m{};
    face.face->GetMetrics(&m);
    const float units = static_cast<float>(std::max<UINT16>(1, m.designUnitsPerEm));
    const int size = static_cast<int>(atlas_size);
    constexpr int kPad = 2, kGlow = 6;
    for (float em = 72.f; em >= 16.f; em *= .88f) {
        const auto drawn = draw_glyphs(face, em);
        if (drawn.empty()) break;
        RasterFont out;
        out.family = face.family.empty() ? file.stem().string() : face.family;
        out.em = em;
        AptBitmapFont base;
        base.size = em * 72.f / 96.f;
        base.weight = 400.f;
        base.ascent = static_cast<float>(m.ascent) * em / units;
        base.line_height = static_cast<float>(m.ascent + m.descent + m.lineGap) * em / units;
        out.cap_height = static_cast<float>(m.capHeight) * em / units;
        if (out.cap_height <= 0.f)
            for (const auto& g : drawn) if (g.code == u'H') out.cap_height = static_cast<float>(-g.top);
        if (out.cap_height <= 0.f) out.cap_height = base.ascent * .7f;
        if (!build_atlas(drawn, size, kPad, "custom_font:" + out.family, base, out.metrics, out.atlas)) continue;
        std::vector<Drawn> halos;
        for (const auto& g : drawn) {
            Drawn h = g;
            if (g.w > 0 && g.h > 0) {
                h.coverage = blurred(g, kGlow, h.w, h.h);
                h.left -= kGlow;
                h.top -= kGlow;
            }
            halos.push_back(std::move(h));
        }
        if (!build_atlas(halos, size, kPad, "custom_font_glow:" + out.family, base, out.glow_metrics, out.glow)) continue;
        return out;
    }
    if (error) *error = file.filename().string() + ": its glyphs do not fit a " + std::to_string(atlas_size) + " px atlas";
    return std::nullopt;
#else
    if (error) *error = file.filename().string() + ": font files are read on Windows only";
    return std::nullopt;
#endif
}

std::string font_family_name(const std::filesystem::path& file) {
#ifdef _WIN32
    Face face;
    std::string error;
    if (!open_face(file, face, &error)) return {};
    return face.family;
#else
    (void)file;
    return {};
#endif
}

} // namespace skate3::assets
