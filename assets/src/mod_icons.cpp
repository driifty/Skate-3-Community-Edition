// SPDX-License-Identifier: GPL-3.0-only
// ==== mods list ==== the launcher's mod pictures as square icons for Game Settings > Mods (mod_icons.hpp).
#include "skate3/assets/mod_icons.hpp"

#include "skate3/assets/custom_cosmetics.hpp" // decode_image_file
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <optional>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace skate3::assets {
namespace {

using Rgb = std::array<float, 3>;
// launcher/gui/mod_cards.py: _shade (a diagonal gradient from the top left), _ACCENT, the installed tile's initials
constexpr Rgb kShadeGameMod{43.f, 33.f, 25.f}, kShadeInstalled{34.f, 42.f, 46.f}, kShadeEnd{20.f, 24.f, 26.f};
constexpr Rgb kInitialsGameMod{255.f, 116.f, 0.f}, kInitialsInstalled{198.f, 205.f, 210.f};
constexpr float kCornerRadius = .07f; // of the side: the game's inset boxes' small rounding

Rgb shade(bool game_mod, std::uint32_t x, std::uint32_t y, std::uint32_t size) {
    // QLinearGradient(0, 0, w, h): t is the pixel's place along the diagonal
    const float s = static_cast<float>(size), t = std::clamp((static_cast<float>(x) + .5f + static_cast<float>(y) + .5f) / (2.f * s), 0.f, 1.f);
    const auto& a = game_mod ? kShadeGameMod : kShadeInstalled;
    return {a[0] + (kShadeEnd[0] - a[0]) * t, a[1] + (kShadeEnd[1] - a[1]) * t, a[2] + (kShadeEnd[2] - a[2]) * t};
}
// the rounded square's coverage of a pixel (1 inside, 0 outside, the edge antialiased)
float corner_cover(std::uint32_t x, std::uint32_t y, std::uint32_t size) {
    const float s = static_cast<float>(size), r = kCornerRadius * s, half = .5f * s;
    const float px = std::abs(static_cast<float>(x) + .5f - half) - (half - r), py = std::abs(static_cast<float>(y) + .5f - half) - (half - r);
    const float d = std::hypot(std::max(px, 0.f), std::max(py, 0.f)) - r;
    return std::clamp(.5f - d, 0.f, 1.f);
}

// The initials' coverage in a size x size square, centred as Qt's AlignCenter draws them (GDI, Segoe UI Black, drawn 3x and averaged down).
std::vector<float> initials_cover(const std::string& text, std::uint32_t size) {
    std::vector<float> cover(static_cast<std::size_t>(size) * size, 0.f);
#if defined(_WIN32)
    constexpr int ss = 3;
    const int big = static_cast<int>(size) * ss;
    std::wstring wide(text.begin(), text.end()); // ASCII initials
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return cover;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = big;
    info.bmiHeader.biHeight = -big; // top-down
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap || !bits) { if (bitmap) DeleteObject(bitmap); DeleteDC(dc); return cover; }
    const HGDIOBJ old_bitmap = SelectObject(dc, bitmap);
    std::memset(bits, 0, static_cast<std::size_t>(big) * big * 4);
    const auto make_font = [](int em) {
        return CreateFontW(-em, 0, 0, 0, FW_BLACK, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                           ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI Black");
    };
    int em = static_cast<int>(std::lround(big * .48)); // two capitals fill about 70 % of the side (the launcher's tile, cut square)
    HFONT font = make_font(em);
    HGDIOBJ old_font = SelectObject(dc, font);
    SIZE extent{};
    if (GetTextExtentPoint32W(dc, wide.c_str(), static_cast<int>(wide.size()), &extent) && extent.cx > .84 * big) { // a wide pair: fit it
        em = static_cast<int>(std::lround(em * .84 * big / extent.cx));
        SelectObject(dc, old_font);
        DeleteObject(font);
        font = make_font(em);
        old_font = SelectObject(dc, font);
    }
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    RECT area{0, 0, big, big};
    DrawTextW(dc, wide.c_str(), static_cast<int>(wide.size()), &area, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    GdiFlush();
    const auto* pixels = static_cast<const std::uint8_t*>(bits); // BGRA: white text, so any channel is the coverage
    for (std::uint32_t y = 0; y < size; ++y)
        for (std::uint32_t x = 0; x < size; ++x) {
            int sum = 0;
            for (int j = 0; j < ss; ++j)
                for (int i = 0; i < ss; ++i)
                    sum += pixels[(static_cast<std::size_t>(y * ss + j) * big + x * ss + i) * 4 + 1];
            cover[static_cast<std::size_t>(y) * size + x] = static_cast<float>(sum) / (255.f * ss * ss);
        }
    SelectObject(dc, old_font);
    DeleteObject(font);
    SelectObject(dc, old_bitmap);
    DeleteObject(bitmap);
    DeleteDC(dc);
#else
    (void)text;
#endif
    return cover;
}

// The picture cut to a centred square and averaged down (or sampled up) to size x size, RGBA8; nullopt when too small to show.
std::optional<std::vector<float>> square_picture(const SkateTexture& picture, std::uint32_t size) {
    if (std::min(picture.width, picture.height) < 16 || picture.rgba.size() < static_cast<std::size_t>(picture.width) * picture.height * 4) return std::nullopt;
    const std::uint32_t side = std::min(picture.width, picture.height), x0 = (picture.width - side) / 2, y0 = (picture.height - side) / 2;
    std::vector<float> out(static_cast<std::size_t>(size) * size * 4, 0.f);
    const float step = static_cast<float>(side) / static_cast<float>(size);
    for (std::uint32_t y = 0; y < size; ++y)
        for (std::uint32_t x = 0; x < size; ++x) {
            const auto from = [&](float v) { return static_cast<std::uint32_t>(std::clamp(v, 0.f, static_cast<float>(side - 1))); };
            const std::uint32_t sx0 = from(x * step), sy0 = from(y * step);
            const std::uint32_t sx1 = std::max(sx0 + 1, from((x + 1) * step)), sy1 = std::max(sy0 + 1, from((y + 1) * step));
            std::array<float, 4> sum{};
            float n = 0.f;
            for (std::uint32_t sy = sy0; sy < sy1 && sy < side; ++sy)
                for (std::uint32_t sx = sx0; sx < sx1 && sx < side; ++sx) {
                    const auto* p = &picture.rgba[(static_cast<std::size_t>(y0 + sy) * picture.width + x0 + sx) * 4];
                    const float a = p[3] / 255.f;
                    for (int c = 0; c < 3; ++c) sum[static_cast<std::size_t>(c)] += p[c] * a; // averaged with its alpha
                    sum[3] += a;
                    n += 1.f;
                }
            auto* o = &out[(static_cast<std::size_t>(y) * size + x) * 4];
            for (int c = 0; c < 3; ++c) o[c] = sum[3] > 0.f ? sum[static_cast<std::size_t>(c)] / sum[3] : 0.f;
            o[3] = n > 0.f ? sum[3] / n : 0.f;
        }
    return out;
}

std::filesystem::path utf8_path(const std::string& text) { return std::filesystem::path(std::u8string(text.begin(), text.end())); }

// A texel's grain, -1..1 (two hashed uniforms: most texels near 0), the same every run.
float grain_at(std::uint32_t x, std::uint32_t y) {
    const auto hash = [](std::uint32_t a, std::uint32_t b, std::uint32_t seed) {
        std::uint32_t h = a * 374761393u + b * 668265263u + seed * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        h ^= h >> 16;
        return static_cast<float>(h & 0xFFFFu) / 65535.f;
    };
    return hash(x, y, 1u) + hash(x, y, 2u) - 1.f;
}
// The grain at 720p (user, 2026-12-08: "skate 3s hud is rendered at 720p so render the noise at 720p then bilinear up"): an icon is
// shown about kIcon720 720p pixels across, so its grain has that many cells across, bilinearly filled in between.
constexpr float kIcon720 = 68.f;
float grain_720(std::uint32_t x, std::uint32_t y, std::uint32_t size) {
    const float scale = kIcon720 / static_cast<float>(size);
    const float u = (static_cast<float>(x) + .5f) * scale - .5f, v = (static_cast<float>(y) + .5f) * scale - .5f;
    const float fu = std::floor(u), fv = std::floor(v), tu = u - fu, tv = v - fv;
    const auto cell = [](float a) { return static_cast<std::uint32_t>(static_cast<std::int64_t>(a) + 4096); }; // (never negative)
    const std::uint32_t cu = cell(fu), cv = cell(fv);
    const float top = grain_at(cu, cv) * (1.f - tu) + grain_at(cu + 1, cv) * tu;
    const float bottom = grain_at(cu, cv + 1) * (1.f - tu) + grain_at(cu + 1, cv + 1) * tu;
    return top * (1.f - tv) + bottom * tv;
}
// Edit Skater's item cards: the inside darker towards the rounded edge (`inside`: how far in, pixels), most under the top edge.
float inner_shadow(std::uint32_t x, std::uint32_t y, std::uint32_t size) {
    const float s = static_cast<float>(size), r = kCornerRadius * s, half = .5f * s;
    const float px = std::abs(static_cast<float>(x) + .5f - half) - (half - r), py = std::abs(static_cast<float>(y) + .5f - half) - (half - r);
    const float inside = r - std::hypot(std::max(px, 0.f), std::max(py, 0.f)) - std::min(std::max(px, py), 0.f); // minus the signed distance
    const float reach = .09f * s * (static_cast<float>(y) < half ? 1.25f : .8f); // deeper under the top
    const float t = std::clamp(inside / reach, 0.f, 1.f);
    return 1.f - .38f * (1.f - t * t * (3.f - 2.f * t));
}

} // namespace

std::string mod_icon_initials(std::string_view name) {
    std::string out;
    bool word_start = true;
    for (const char c : name) {
        const auto u = static_cast<unsigned char>(c);
        if (c == '+' || c == '-' || std::isspace(u)) { word_start = true; continue; }
        if (word_start) {
            word_start = false;
            if (std::isalnum(u)) { out += static_cast<char>(std::toupper(u)); if (out.size() == 2) break; }
            else { // a word that starts with neither is skipped whole
                word_start = false;
                continue;
            }
        }
    }
    return out.empty() ? std::string("?") : out;
}

SkateTexture mod_icon_texture(const ModListEntry& entry, std::uint32_t size, std::string texture_name) {
    SkateTexture out;
    out.name = std::move(texture_name);
    out.width = out.height = size;
    out.rgba.assign(static_cast<std::size_t>(size) * size * 4, 0);
    std::optional<std::vector<float>> picture;
    if (!entry.icon_file.empty()) {
        try {
            if (const auto decoded = decode_image_file(utf8_path(entry.icon_file))) picture = square_picture(*decoded, size);
        } catch (const std::exception&) {}
    }
    const bool game_mod = picture ? false : entry.game_mod;
    const auto cover = picture ? std::vector<float>{} : initials_cover(mod_icon_initials(entry.name), size);
    const auto& ink = game_mod ? kInitialsGameMod : kInitialsInstalled;
    for (std::uint32_t y = 0; y < size; ++y)
        for (std::uint32_t x = 0; x < size; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * size + x;
            Rgb c = shade(game_mod, x, y, size);
            if (picture) { // a see-through picture over the shade (picture_for)
                const float* p = &(*picture)[i * 4];
                for (int k = 0; k < 3; ++k) c[static_cast<std::size_t>(k)] += (p[k] - c[static_cast<std::size_t>(k)]) * p[3];
            } else {
                const float a = cover[i];
                for (int k = 0; k < 3; ++k) c[static_cast<std::size_t>(k)] += (ink[static_cast<std::size_t>(k)] - c[static_cast<std::size_t>(k)]) * a;
            }
            // the game's recessed cards, and the UI's grain: 8 levels at full opacity, at the cards' 15 % (user: "reduce the opacity too to
            // like 15%")
            const float shadow = inner_shadow(x, y, size), speck = 8.f * .15f * grain_720(x, y, size);
            for (int k = 0; k < 3; ++k)
                out.rgba[i * 4 + static_cast<std::size_t>(k)] =
                    static_cast<std::uint8_t>(std::lround(std::clamp(c[static_cast<std::size_t>(k)] * shadow + speck, 0.f, 255.f)));
            out.rgba[i * 4 + 3] = static_cast<std::uint8_t>(std::lround(255.f * corner_cover(x, y, size)));
        }
    return out;
}

SkateTexture mod_grain_texture(std::uint32_t size, std::string texture_name) {
    SkateTexture out;
    out.name = std::move(texture_name);
    out.width = out.height = size;
    out.rgba.assign(static_cast<std::size_t>(size) * size * 4, 0);
    for (std::uint32_t y = 0; y < size; ++y)
        for (std::uint32_t x = 0; x < size; ++x) {
            const float g = grain_at(x + 7919u, y + 104729u); // not the icons' pattern
            auto* p = &out.rgba[(static_cast<std::size_t>(y) * size + x) * 4];
            const std::uint8_t v = g >= 0.f ? 255 : 0;
            p[0] = p[1] = p[2] = v;
            p[3] = static_cast<std::uint8_t>(std::lround(255.f * (g >= 0.f ? .09f * g : .45f * -g)));
        }
    return out;
}

} // namespace skate3::assets
