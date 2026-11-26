// SPDX-License-Identifier: GPL-3.0-only
// ==== controller cam ==== GamePad Viewer's classic overlay layout as quads (controller_cam.hpp), the pictures as UI textures: the
// player's PNGs where there are some, else the game's own placeholder drawing of each sheet (GDI+).
#include "skate3/replay/controller_cam.hpp"

#include "skate3/io/long_path.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
namespace Gdiplus {
using std::max;
using std::min;
} // namespace Gdiplus (its headers want min / max, NOMINMAX takes the macros away)
#include <objidl.h>
#include <gdiplus.h>
#endif

namespace skate3::replay {

namespace {

// The SVGs' root sizes (overlay.gamepadviewer.com/loader/xbox-assets/*.svg, ps4-assets/*.svg, fetched 2026-11-26).
constexpr std::array<ControllerSheetInfo, 7> kXbox{{{"base", 750.f, 630.46f},
                                                    {"trigger", 88.93f, 121.8f},
                                                    {"bumper", 171.15f, 62.86f},
                                                    {"start-select", 67.41f, 33.21f},
                                                    {"abxy", 195.57f, 96.74f},
                                                    {"stick", 168.77f, 83.38f},
                                                    {"dpad", 70.66f, 128.04f}}};
constexpr std::array<ControllerSheetInfo, 7> kPs4{{{"base", 806.1f, 598.97f},
                                                   {"triggers", 200.f, 90.8f},
                                                   {"bumper", 98.9f, 22.4f},
                                                   {"start", 28.4f, 46.7f},
                                                   {"face", 224.f, 112.4f},
                                                   {"sticks", 286.f, 94.f},
                                                   {"dpad", 178.53f, 103.93f}}};

enum : std::uint16_t {
    kUp = 0x0001, kDown = 0x0002, kLeft = 0x0004, kRight = 0x0008, kStart = 0x0010, kBack = 0x0020, kLs = 0x0040, kRs = 0x0080,
    kLb = 0x0100, kRb = 0x0200, kA = 0x1000, kB = 0x2000, kX = 0x4000, kY = 0x8000,
};

// tester.js updateAxis: the stick moves STICK_OFFSET (22) CSS pixels per unit of tilt once the tilt reaches
// ANALOGUE_STICK_THRESHOLD (0.25); the Gamepad API's y is down (XInput's is up).
std::array<float, 2> stick_offset(std::int16_t x, std::int16_t y) {
    const float fx = std::clamp(x / 32767.f, -1.f, 1.f), fy = std::clamp(-y / 32767.f, -1.f, 1.f);
    if (std::sqrt(fx * fx + fy * fy) < 0.25f) return {0.f, 0.f};
    return {fx * 22.f, fy * 22.f};
}

} // namespace

std::span<const ControllerSheetInfo> controller_sheets(ControllerSkin skin) {
    if (skin == ControllerSkin::xbox) return kXbox;
    if (skin == ControllerSkin::playstation) return kPs4;
    return {};
}
const char* controller_skin_folder(ControllerSkin skin) { return skin == ControllerSkin::playstation ? "ps4" : "xbox"; }
std::array<float, 2> controller_size(ControllerSkin skin) {
    if (skin == ControllerSkin::playstation) return {806.f, 598.f};
    return {750.f, 630.f};
}

std::vector<ControllerQuad> controller_quads(ControllerSkin skin, const ControllerInput& in) {
    std::vector<ControllerQuad> q;
    if (skin == ControllerSkin::off) return q;
    const auto down = [&](std::uint16_t bit) { return (in.buttons & bit) != 0; };
    const auto add = [&](ControllerQuad c) { if (c.alpha > 0.f) q.push_back(c); };
    const auto sheets = controller_sheets(skin);
    add({0, 0.f, 0.f, sheets[0].css_w, sheets[0].css_h, 0.f, 0.f, 1.f, false}); // the base (.controller background)
    const float lt = in.left_trigger / 255.f, rt = in.right_trigger / 255.f; // updateTrigger: opacity = the value
    const auto lstick = stick_offset(in.left_x, in.left_y), rstick = stick_offset(in.right_x, in.right_y);
    if (skin == ControllerSkin::xbox) {
        // .triggers {left 152; 446 x 121}: .trigger 88 x 121, the right one floated right and mirrored
        add({1, 152.f, 0.f, 88.f, 121.f, 0.f, 0.f, lt, false});
        add({1, 510.f, 0.f, 88.f, 121.f, 0.f, 0.f, rt, true});
        // .bumpers {left 107; top 129; 536 x 61}: .bumper 170 x 61, shown when pressed
        if (down(kLb)) add({2, 107.f, 129.f, 170.f, 61.f, 0.f, 0.f, 1.f, false});
        if (down(kRb)) add({2, 473.f, 129.f, 170.f, 61.f, 0.f, 0.f, 1.f, true});
        // .arrows {top 264; left 306; 141 x 33}: back left, start right (background-position 33px 0 of the 67.41 sheet)
        if (down(kBack)) add({3, 306.f, 264.f, 33.f, 33.f, 0.f, 0.f, 1.f, false});
        if (down(kStart)) add({3, 414.f, 264.f, 33.f, 33.f, 67.41f - 33.f, 0.f, 1.f, false});
        // .abxy {top 192; left 488; 153 x 156}: .button 48 x 48, always drawn; pressed: background-position-y -48px, margin-top 5px
        const auto button = [&](float x, float y, float sx, std::uint16_t bit) {
            const bool p = down(bit);
            add({4, x, y + (p ? 5.f : 0.f), 48.f, 48.f, sx, p ? 48.f : 0.f, 1.f, false});
        };
        button(543.f, 300.f, 0.f, kA);
        button(593.f, 250.f, 49.f, kB);
        button(492.f, 250.f, 98.f, kX);
        button(543.f, 199.f, 195.57f - 48.f, kY);
        // .sticks {top 239; left 144}: .stick 83 x 83 (background-position -85px 0; pressed 0 0), left at 0 0, right at 113 / 288
        add({5, 144.f + lstick[0], 239.f + lstick[1], 83.f, 83.f, down(kLs) ? 0.f : 85.f, 0.f, 1.f, false});
        add({5, 432.f + rstick[0], 352.f + rstick[1], 83.f, 83.f, down(kRs) ? 0.f : 85.f, 0.f, 1.f, false});
        // .dpad {top 345; left 223; 110 x 111}: each face shown when pressed
        if (down(kUp)) add({6, 261.f, 345.f, 34.f, 56.f, 70.66f - 34.f, 0.f, 1.f, false});
        if (down(kDown)) add({6, 261.f, 400.f, 34.f, 56.f, 0.f, 0.f, 1.f, false});
        if (down(kLeft)) add({6, 223.f, 383.f, 55.f, 35.f, 0.f, 93.f, 1.f, false});
        if (down(kRight)) add({6, 278.f, 383.f, 55.f, 35.f, 0.f, 57.f, 1.f, false});
        return q;
    }
    // .ds4: .triggers {left 109; 588 x 90}: .trigger 99 x 90, the right one at background-position-x 99px
    add({1, 109.f, 0.f, 99.f, 90.f, 0.f, 0.f, lt, false});
    add({1, 598.f, 0.f, 99.f, 90.f, 200.f - 99.f, 0.f, rt, false});
    // .bumpers {left 109; top 94; 588 x 23}: .bumper 99 x 23, the right one mirrored; shown when pressed
    if (down(kLb)) add({2, 109.f, 94.f, 99.f, 23.f, 0.f, 0.f, 1.f, false});
    if (down(kRb)) add({2, 598.f, 94.f, 99.f, 23.f, 0.f, 0.f, 1.f, true});
    // .arrows {top 142; left 227; 352 x 46}: share (Back) left, options (Start) right
    if (down(kBack)) add({3, 227.f, 142.f, 28.f, 46.f, 0.f, 0.f, 1.f, false});
    if (down(kStart)) add({3, 551.f, 142.f, 28.f, 46.f, 28.4f - 28.f, 0.f, 1.f, false});
    // .abxy {top 159; left 567; 170 x 171}: .button 55 x 55, always drawn; pressed: background-position-y 55px (of the 112.4 sheet)
    const auto face = [&](float x, float y, float sx, std::uint16_t bit) {
        add({4, x, y, 55.f, 55.f, sx, down(bit) ? 112.4f - 55.f : 0.f, 1.f, false});
    };
    face(625.f, 275.f, 0.f, kA);          // cross
    face(682.f, 217.f, 57.f, kB);         // circle
    face(567.f, 217.f, 113.f, kX);        // square
    face(625.f, 159.f, 224.f - 55.f, kY); // triangle
    // .sticks {top 308; left 228; 361 x 105}: .stick 94 x 94; pressed: background-position-x -96px (left) / -192px (right)
    add({5, 228.f + lstick[0], 308.f + lstick[1], 94.f, 94.f, down(kLs) ? 96.f : 0.f, 0.f, 1.f, false});
    add({5, 484.f + rstick[0], 308.f + rstick[1], 94.f, 94.f, down(kRs) ? 192.f : 0.f, 0.f, 1.f, false});
    // .dpad {top 181; left 92; 125 x 126}: every face drawn; pressed: background-position-y 52px (of the 103.93 sheet)
    const float pressed_y = 103.93f - 52.f;
    add({6, 136.f, 181.f, 36.f, 52.f, 37.f, down(kUp) ? pressed_y : 0.f, 1.f, false});
    add({6, 136.f, 255.f, 36.f, 52.f, 0.f, down(kDown) ? pressed_y : 0.f, 1.f, false});
    add({6, 92.f, 226.f, 52.f, 36.f, 178.53f - 104.f, down(kLeft) ? pressed_y : 0.f, 1.f, false});
    add({6, 165.f, 226.f, 52.f, 36.f, 178.53f - 52.f, down(kRight) ? pressed_y : 0.f, 1.f, false});
    return q;
}

std::filesystem::path controller_images_folder() {
    { // test hook: SKATE3_CONTROLLER_DIR=<folder> (e.g. an empty one: the placeholders)
        char* e = nullptr;
        std::size_t n = 0;
        std::string v;
        if (_dupenv_s(&e, &n, "SKATE3_CONTROLLER_DIR") == 0 && e) v = e;
        std::free(e);
        if (!v.empty()) return std::filesystem::path(v);
    }
#ifdef _WIN32
    std::wstring exe(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
        if (n == 0) break;
        if (n < exe.size()) {
            exe.resize(n);
            const auto beside = std::filesystem::path(exe).parent_path() / "controller";
            std::error_code ec;
            if (skate3::io::is_regular_file(beside / "controller.txt", ec)) return beside;
            break;
        }
        exe.resize(exe.size() * 2);
    }
#endif
    return std::filesystem::absolute("local/controller");
}

#ifdef _WIN32
namespace {
bool read_png(const std::filesystem::path& file, assets::SkateTexture& out) {
    using Microsoft::WRL::ComPtr;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool uninit = SUCCEEDED(com);
    bool ok = false;
    {
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> converter;
        UINT w = 0, h = 0;
        if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.GetAddressOf()))) &&
            SUCCEEDED(factory->CreateDecoderFromFilename(skate3::io::long_path(file).c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) &&
            SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&w, &h)) && w && h && w <= 8192 && h <= 8192 &&
            SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
            SUCCEEDED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) {
            out.width = w;
            out.height = h;
            out.rgba.resize(std::size_t(w) * h * 4);
            ok = SUCCEEDED(converter->CopyPixels(nullptr, w * 4, static_cast<UINT>(out.rgba.size()), out.rgba.data()));
        }
    }
    if (uninit) CoUninitialize();
    return ok;
}

// ---- the placeholders: each sheet drawn at kPlaceholderScale with the sprites where GamePad Viewer's sheets have them ----
constexpr float kPlaceholderScale = 2.f;
Gdiplus::Color rgb(int r, int g, int b, int a = 255) {
    return Gdiplus::Color(static_cast<BYTE>(a), static_cast<BYTE>(r), static_cast<BYTE>(g), static_cast<BYTE>(b));
}
struct Painter {
    Gdiplus::Bitmap bitmap;
    Gdiplus::Graphics g;
    Painter(float w, float h)
        : bitmap(static_cast<INT>(std::ceil(w * kPlaceholderScale)), static_cast<INT>(std::ceil(h * kPlaceholderScale)), PixelFormat32bppARGB),
          g(&bitmap) {
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
        g.Clear(rgb(0, 0, 0, 0));
        g.ScaleTransform(kPlaceholderScale, kPlaceholderScale);
    }
    void round_rect(float x, float y, float w, float h, float r, Gdiplus::Color c) {
        Gdiplus::GraphicsPath p;
        r = std::min(r, std::min(w, h) / 2.f);
        const float d = 2.f * r;
        if (d <= 0.f) p.AddRectangle(Gdiplus::RectF(x, y, w, h));
        else {
            p.AddArc(x, y, d, d, 180.f, 90.f);
            p.AddArc(x + w - d, y, d, d, 270.f, 90.f);
            p.AddArc(x + w - d, y + h - d, d, d, 0.f, 90.f);
            p.AddArc(x, y + h - d, d, d, 90.f, 90.f);
            p.CloseFigure();
        }
        Gdiplus::SolidBrush b(c);
        g.FillPath(&b, &p);
    }
    void ellipse(float x, float y, float w, float h, Gdiplus::Color c) {
        Gdiplus::SolidBrush b(c);
        g.FillEllipse(&b, x, y, w, h);
    }
    void circle(float cx, float cy, float r, Gdiplus::Color c) { ellipse(cx - r, cy - r, 2.f * r, 2.f * r, c); }
    void ring(float cx, float cy, float r, float width, Gdiplus::Color c) {
        Gdiplus::Pen p(c, width);
        g.DrawEllipse(&p, cx - r, cy - r, 2.f * r, 2.f * r);
    }
    void line(float x0, float y0, float x1, float y1, float width, Gdiplus::Color c) {
        Gdiplus::Pen p(c, width);
        p.SetStartCap(Gdiplus::LineCapRound);
        p.SetEndCap(Gdiplus::LineCapRound);
        g.DrawLine(&p, x0, y0, x1, y1);
    }
    void square(float cx, float cy, float half, float width, Gdiplus::Color c) {
        Gdiplus::Pen p(c, width);
        p.SetLineJoin(Gdiplus::LineJoinRound);
        g.DrawRectangle(&p, cx - half, cy - half, 2.f * half, 2.f * half);
    }
    void triangle(float cx, float cy, float r, float width, Gdiplus::Color c) {
        const Gdiplus::PointF pts[3] = {Gdiplus::PointF(cx, cy - r), Gdiplus::PointF(cx + r * 0.866f, cy + r * 0.5f), Gdiplus::PointF(cx - r * 0.866f, cy + r * 0.5f)};
        Gdiplus::Pen p(c, width);
        p.SetLineJoin(Gdiplus::LineJoinRound);
        g.DrawPolygon(&p, pts, 3);
    }
    void text(const wchar_t* s, float cx, float cy, float size, Gdiplus::Color c) {
        Gdiplus::FontFamily family(L"Arial");
        Gdiplus::Font font(&family, size, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::StringFormat f;
        f.SetAlignment(Gdiplus::StringAlignmentCenter);
        f.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        Gdiplus::SolidBrush b(c);
        g.DrawString(s, -1, &font, Gdiplus::RectF(cx - size * 2.f, cy - size, size * 4.f, size * 2.f), &f, &b);
    }
    bool take(assets::SkateTexture& out) {
        g.Flush(Gdiplus::FlushIntentionSync);
        const UINT w = bitmap.GetWidth(), h = bitmap.GetHeight();
        Gdiplus::BitmapData data{};
        Gdiplus::Rect all(0, 0, static_cast<INT>(w), static_cast<INT>(h));
        if (bitmap.LockBits(&all, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) != Gdiplus::Ok) return false;
        out.width = w;
        out.height = h;
        out.rgba.resize(std::size_t(w) * h * 4);
        for (UINT y = 0; y < h; ++y) {
            const auto* row = static_cast<const std::uint8_t*>(data.Scan0) + static_cast<std::ptrdiff_t>(y) * data.Stride;
            auto* o = out.rgba.data() + std::size_t(y) * w * 4;
            for (UINT x = 0; x < w; ++x) { // BGRA -> RGBA (straight alpha)
                o[x * 4 + 0] = row[x * 4 + 2];
                o[x * 4 + 1] = row[x * 4 + 1];
                o[x * 4 + 2] = row[x * 4 + 0];
                o[x * 4 + 3] = row[x * 4 + 3];
            }
        }
        bitmap.UnlockBits(&data);
        return true;
    }
};

// The placeholder of one sheet (controller_sheets order). The Xbox face colours: A green, B red, X blue, Y yellow; the
// PlayStation symbols: cross blue, circle red, square pink, triangle green.
bool placeholder(ControllerSkin skin, std::size_t sheet, assets::SkateTexture& out) {
    const auto& info = controller_sheets(skin)[sheet];
    Painter p(info.css_w, info.css_h);
    const auto body = rgb(40, 42, 47), edge = rgb(70, 73, 79), well = rgb(22, 23, 26), part = rgb(54, 57, 63), lit = rgb(236, 238, 241, 245),
               cap = rgb(48, 50, 55), cap_ring = rgb(78, 81, 87), glyph = rgb(30, 32, 36);
    if (skin == ControllerSkin::xbox) {
        switch (sheet) {
        case 0: // the base: unlit triggers and bumpers, the body, the wells, the unlit d-pad and back / start
            p.round_rect(152.f, 4.f, 88.f, 117.f, 34.f, part);
            p.round_rect(510.f, 4.f, 88.f, 117.f, 34.f, part);
            p.round_rect(107.f, 129.f, 170.f, 61.f, 30.f, part);
            p.round_rect(473.f, 129.f, 170.f, 61.f, 30.f, part);
            p.round_rect(36.f, 161.f, 678.f, 298.f, 144.f, edge);
            p.ellipse(16.f, 286.f, 278.f, 338.f, edge);
            p.ellipse(456.f, 286.f, 278.f, 338.f, edge);
            p.round_rect(40.f, 165.f, 670.f, 290.f, 140.f, body);
            p.ellipse(20.f, 290.f, 270.f, 330.f, body);
            p.ellipse(460.f, 290.f, 270.f, 330.f, body);
            p.circle(375.f, 205.f, 30.f, part);
            p.ring(375.f, 205.f, 30.f, 3.f, edge);
            p.circle(185.5f, 280.5f, 54.f, well);
            p.circle(473.5f, 393.5f, 54.f, well);
            p.circle(278.f, 400.5f, 62.f, well);
            p.round_rect(261.f, 347.f, 34.f, 107.f, 6.f, part);
            p.round_rect(225.f, 383.f, 106.f, 35.f, 6.f, part);
            p.circle(322.5f, 280.5f, 15.f, part);
            p.circle(430.5f, 280.5f, 15.f, part);
            p.circle(564.5f, 273.5f, 86.f, well);
            break;
        case 1: p.round_rect(0.f, 4.f, 88.f, 117.f, 34.f, lit); break; // a trigger
        case 2: p.round_rect(0.f, 0.f, 170.f, 61.f, 30.f, lit); break; // a bumper
        case 3: // back (two windows) at 0, start (three lines) at 34.41
            p.circle(16.5f, 16.5f, 15.f, lit);
            p.square(14.f, 14.f, 4.5f, 2.f, glyph);
            p.square(19.f, 19.f, 4.5f, 2.f, glyph);
            p.circle(34.41f + 16.5f, 16.5f, 15.f, lit);
            for (int i = 0; i < 3; ++i) p.line(34.41f + 10.f, 11.5f + 5.f * static_cast<float>(i), 34.41f + 23.f, 11.5f + 5.f * static_cast<float>(i), 2.f, glyph);
            break;
        case 4: { // A B X Y: their colour on dark (row 0), dark on their colour (row 1, pressed)
            const float xs[4] = {0.f, 49.f, 98.f, 147.57f};
            const Gdiplus::Color colours[4] = {rgb(107, 189, 69), rgb(226, 69, 60), rgb(60, 143, 224), rgb(240, 195, 48)};
            const wchar_t* letters[4] = {L"A", L"B", L"X", L"Y"};
            for (int i = 0; i < 4; ++i) {
                const float cx = xs[i] + 24.f;
                p.circle(cx, 24.f, 22.f, cap);
                p.ring(cx, 24.f, 21.f, 2.f, colours[i]);
                p.text(letters[i], cx, 25.f, 26.f, colours[i]);
                p.circle(cx, 72.f, 22.f, colours[i]);
                p.text(letters[i], cx, 73.f, 26.f, rgb(255, 255, 255));
            }
            break;
        }
        case 5: // a stick: pressed (clicked) at 0, at rest at 85
            for (const float x : {0.f, 85.f}) {
                p.circle(x + 41.5f, 41.5f, 40.f, cap);
                p.ring(x + 41.5f, 41.5f, 27.f, 3.f, cap_ring);
            }
            p.ring(41.5f, 41.5f, 38.f, 4.f, lit);
            p.circle(41.5f, 41.5f, 12.f, lit);
            break;
        default: // the d-pad's lit arms: down, up (36.66), right (y 57), left (y 93)
            p.round_rect(0.f, 0.f, 34.f, 56.f, 6.f, lit);
            p.round_rect(36.66f, 0.f, 34.f, 56.f, 6.f, lit);
            p.round_rect(0.f, 57.f, 55.f, 35.f, 6.f, lit);
            p.round_rect(0.f, 93.f, 55.f, 35.f, 6.f, lit);
            break;
        }
        return p.take(out);
    }
    switch (sheet) {
    case 0: // the base: unlit L2 / R2 and L1 / R1, the body, the touchpad, share / options, the PS button, the wells
        p.round_rect(109.f, 4.f, 99.f, 86.f, 28.f, part);
        p.round_rect(598.f, 4.f, 99.f, 86.f, 28.f, part);
        p.round_rect(109.f, 94.f, 99.f, 23.f, 10.f, part);
        p.round_rect(598.f, 94.f, 99.f, 23.f, 10.f, part);
        p.round_rect(66.f, 121.f, 674.f, 253.f, 114.f, edge);
        p.ellipse(41.f, 236.f, 258.f, 353.f, edge);
        p.ellipse(507.f, 236.f, 258.f, 353.f, edge);
        p.round_rect(70.f, 125.f, 666.f, 245.f, 110.f, body);
        p.ellipse(45.f, 240.f, 250.f, 345.f, body);
        p.ellipse(511.f, 240.f, 250.f, 345.f, body);
        p.round_rect(272.f, 122.f, 262.f, 151.f, 18.f, part);
        p.round_rect(227.f, 142.f, 28.f, 46.f, 10.f, part);
        p.round_rect(551.f, 142.f, 28.f, 46.f, 10.f, part);
        p.circle(403.f, 361.f, 18.f, part);
        p.circle(275.f, 355.f, 56.f, well);
        p.circle(531.f, 355.f, 56.f, well);
        p.circle(154.5f, 244.f, 72.f, well);
        p.circle(652.f, 244.5f, 94.f, well);
        break;
    case 1: // L2 at 0, R2 at 101
        p.round_rect(0.f, 4.f, 99.f, 86.f, 28.f, lit);
        p.round_rect(101.f, 4.f, 99.f, 86.f, 28.f, lit);
        break;
    case 2: p.round_rect(0.f, 0.f, 98.9f, 22.4f, 10.f, lit); break; // L1 / R1
    case 3: p.round_rect(0.f, 0.f, 28.4f, 46.7f, 10.f, lit); break; // share / options
    case 4: { // cross, circle, square, triangle: on dark (row 0), on light (row 1 at 57.4, pressed)
        const float xs[4] = {0.f, 57.f, 113.f, 169.f};
        const Gdiplus::Color colours[4] = {rgb(124, 169, 224), rgb(232, 106, 106), rgb(210, 127, 192), rgb(95, 195, 154)};
        for (int row = 0; row < 2; ++row)
            for (int i = 0; i < 4; ++i) {
                const float cx = xs[i] + 27.5f, cy = (row ? 57.4f : 0.f) + 27.5f;
                p.circle(cx, cy, 25.f, row ? lit : cap);
                const auto c = colours[i];
                if (i == 0) {
                    p.line(cx - 10.f, cy - 10.f, cx + 10.f, cy + 10.f, 4.f, c);
                    p.line(cx - 10.f, cy + 10.f, cx + 10.f, cy - 10.f, 4.f, c);
                } else if (i == 1) p.ring(cx, cy, 11.f, 4.f, c);
                else if (i == 2) p.square(cx, cy, 9.5f, 4.f, c);
                else p.triangle(cx, cy + 2.f, 13.f, 4.f, c);
            }
        break;
    }
    case 5: // sticks: at rest at 0, the left clicked at 96, the right clicked at 192
        for (const float x : {0.f, 96.f, 192.f}) {
            p.circle(x + 47.f, 47.f, 44.f, cap);
            p.ring(x + 47.f, 47.f, 30.f, 3.f, cap_ring);
        }
        for (const float x : {96.f, 192.f}) {
            p.ring(x + 47.f, 47.f, 42.f, 4.f, lit);
            p.circle(x + 47.f, 47.f, 13.f, lit);
        }
        break;
    default: // the d-pad: down 0, up 37, left 74.53, right 126.53; at rest (row 0) and pressed (row 1 at 51.93)
        for (int row = 0; row < 2; ++row) {
            const float y = row ? 51.93f : 0.f;
            const auto c = row ? lit : part;
            p.round_rect(0.f, y, 36.f, 52.f, 6.f, c);
            p.round_rect(37.f, y, 36.f, 52.f, 6.f, c);
            p.round_rect(74.53f, y, 52.f, 36.f, 6.f, c);
            p.round_rect(126.53f, y, 52.f, 36.f, 6.f, c);
        }
        break;
    }
    return p.take(out);
}
} // namespace
#endif

std::string ControllerCam::load(const std::filesystem::path& folder, std::vector<assets::SkateTexture>& textures) {
    for (auto& s : sheets_) s.clear();
    float folder_scale = 2.f;
    bool have_folder = false;
    {
        std::ifstream manifest(skate3::io::long_path(folder / "controller.txt"));
        if (manifest) {
            have_folder = true;
            std::string line;
            while (std::getline(manifest, line)) {
                std::istringstream in(line);
                std::string key;
                float value = 0.f;
                if (in >> key >> value && key == "scale" && value > 0.f) folder_scale = value;
            }
        }
    }
#ifdef _WIN32
    Gdiplus::GdiplusStartupInput startup;
    ULONG_PTR token = 0;
    const bool gdiplus = Gdiplus::GdiplusStartup(&token, &startup, nullptr) == Gdiplus::Ok;
    int pictures = 0, drawn = 0;
    for (const auto skin : {ControllerSkin::xbox, ControllerSkin::playstation}) {
        const auto sheets = controller_sheets(skin);
        std::vector<std::pair<assets::SkateTexture, float>> made;
        for (std::size_t i = 0; i < sheets.size(); ++i) {
            assets::SkateTexture t;
            t.name = std::string("controller:") + controller_skin_folder(skin) + "/" + sheets[i].name;
            if (have_folder && read_png(folder / controller_skin_folder(skin) / (std::string(sheets[i].name) + ".png"), t)) {
                made.emplace_back(std::move(t), folder_scale);
                ++pictures;
            } else if (gdiplus && placeholder(skin, i, t)) {
                made.emplace_back(std::move(t), kPlaceholderScale);
                ++drawn;
            } else break;
        }
        if (made.size() != sheets.size()) continue; // this skin cannot be drawn
        auto& slots = sheets_[static_cast<std::size_t>(skin)];
        for (auto& [t, scale] : made) {
            slots.push_back({static_cast<std::uint32_t>(textures.size()), t.width, t.height, scale});
            textures.push_back(std::move(t));
        }
    }
    if (gdiplus) Gdiplus::GdiplusShutdown(token);
    if (!ready(ControllerSkin::xbox) || !ready(ControllerSkin::playstation)) return "the controller pictures could not be made";
    if (!pictures) return "drawn placeholders (no pictures in " + folder.string() + ")";
    return std::to_string(pictures) + " picture(s) from " + folder.string() + (drawn ? ", the rest drawn placeholders" : "");
#else
    (void)textures;
    (void)have_folder;
    (void)folder_scale;
    return "the controller pictures are not made on this platform";
#endif
}

bool ControllerCam::ready(ControllerSkin skin) const {
    return skin != ControllerSkin::off && sheets_[static_cast<std::size_t>(skin)].size() == controller_sheets(skin).size();
}

void ControllerCam::draw(ControllerSkin skin, const ControllerInput& input, float right, float bottom, float height, float aspect,
                         std::vector<render::UiVertex>& vertices, std::vector<render::UiBatch>& batches) const {
    if (!ready(skin) || height <= 0.f || aspect <= 0.f) return;
    const auto& sheets = sheets_[static_cast<std::size_t>(skin)];
    const auto box = controller_size(skin);
    const float ky = height / box[1], kx = ky / aspect; // clip units per CSS pixel (square pixels on screen)
    const float left = right - box[0] * kx, top = bottom - box[1] * ky;
    for (const auto& c : controller_quads(skin, input)) {
        const auto& s = sheets[static_cast<std::size_t>(c.sheet)];
        const float x0 = left + c.x * kx, y0 = top + c.y * ky, x1 = x0 + c.w * kx, y1 = y0 + c.h * ky;
        const float pw = static_cast<float>(s.width), ph = static_cast<float>(s.height);
        float u0 = c.sx * s.scale / pw, u1 = (c.sx + c.w) * s.scale / pw;
        const float v0 = c.sy * s.scale / ph, v1 = (c.sy + c.h) * s.scale / ph;
        if (c.mirror) std::swap(u0, u1);
        const float corners[6][4] = {{x0, y0, u0, v0}, {x1, y0, u1, v0}, {x1, y1, u1, v1}, {x0, y0, u0, v0}, {x1, y1, u1, v1}, {x0, y1, u0, v1}};
        const auto first = static_cast<std::uint32_t>(vertices.size());
        for (const auto& k : corners) {
            render::UiVertex v;
            v.position[0] = k[0];
            v.position[1] = k[1];
            v.uv[0] = k[2];
            v.uv[1] = k[3];
            v.colour[0] = v.colour[1] = v.colour[2] = 1.f;
            v.colour[3] = c.alpha;
            v.texture = s.slot;
            vertices.push_back(v);
        }
        batches.push_back(render::UiBatch{first, 6u, false});
    }
}

} // namespace skate3::replay
