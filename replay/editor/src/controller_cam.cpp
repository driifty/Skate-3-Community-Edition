// SPDX-License-Identifier: GPL-3.0-only
// ==== controller cam ==== GamePad Viewer's classic overlay layout as quads (controller_cam.hpp), the pictures as UI textures: the
// PNGs built into the game (editor/art/controller), or the player's own where there are some.
#include "skate3/replay/controller_cam.hpp"

#include "skate3/io/long_path.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string_view>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#endif

namespace skate3::replay {

// The PNGs of editor/art/controller built into the game ("xbox/base.png", ...; cmake/embed_files.cmake, replay/CMakeLists.txt).
std::span<const unsigned char> controller_art_file(std::string_view path);

namespace {

// The built-in PNGs' pixels per SVG pixel (tools/make_controller_art.py SCALE).
constexpr float kBuiltInScale = 2.f;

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
    { // test hook: SKATE3_CONTROLLER_DIR=<folder> (an empty one: the game's own)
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
    return {};
}

#ifdef _WIN32
namespace {
// A PNG through WIC as straight RGBA: from a file, or from bytes in memory (the built-in art).
bool read_png(const std::filesystem::path* file, std::span<const unsigned char> bytes, assets::SkateTexture& out) {
    using Microsoft::WRL::ComPtr;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool uninit = SUCCEEDED(com);
    bool ok = false;
    {
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> converter;
        UINT w = 0, h = 0;
        const auto open = [&]() -> bool {
            if (file)
                return SUCCEEDED(factory->CreateDecoderFromFilename(skate3::io::long_path(*file).c_str(), nullptr, GENERIC_READ,
                                                                    WICDecodeMetadataCacheOnDemand, &decoder));
            // WIC only reads the buffer; its parameter is not const
            return !bytes.empty() && SUCCEEDED(factory->CreateStream(&stream)) &&
                   SUCCEEDED(stream->InitializeFromMemory(const_cast<BYTE*>(bytes.data()), static_cast<DWORD>(bytes.size()))) &&
                   SUCCEEDED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder));
        };
        if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.GetAddressOf()))) && open() &&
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
} // namespace
#endif

std::string ControllerCam::load(const std::filesystem::path& folder, std::vector<assets::SkateTexture>& textures) {
    for (auto& s : sheets_) s.clear();
    float folder_scale = kBuiltInScale;
    bool have_folder = false;
    if (!folder.empty()) {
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
    int pictures = 0, built_in = 0;
    for (const auto skin : {ControllerSkin::xbox, ControllerSkin::playstation}) {
        const auto sheets = controller_sheets(skin);
        std::vector<std::pair<assets::SkateTexture, float>> made;
        for (const auto& sheet : sheets) {
            const std::string file = std::string(sheet.name) + ".png";
            assets::SkateTexture t;
            t.name = std::string("controller:") + controller_skin_folder(skin) + "/" + sheet.name;
            const auto own = folder / controller_skin_folder(skin) / file;
            if (have_folder && read_png(&own, {}, t)) {
                made.emplace_back(std::move(t), folder_scale);
                ++pictures;
            } else if (read_png(nullptr, controller_art_file(std::string(controller_skin_folder(skin)) + "/" + file), t)) {
                made.emplace_back(std::move(t), kBuiltInScale);
                ++built_in;
            } else break;
        }
        if (made.size() != sheets.size()) continue; // this skin cannot be drawn
        auto& slots = sheets_[static_cast<std::size_t>(skin)];
        for (auto& [t, scale] : made) {
            slots.push_back({static_cast<std::uint32_t>(textures.size()), t.width, t.height, scale});
            textures.push_back(std::move(t));
        }
    }
    if (!ready(ControllerSkin::xbox) || !ready(ControllerSkin::playstation)) return "the controller pictures could not be read";
    if (!pictures) return "the game's own pictures";
    return std::to_string(pictures) + " picture(s) from " + folder.string() + (built_in ? ", the rest the game's own" : "");
#else
    (void)textures;
    (void)have_folder;
    (void)folder_scale;
    return "the controller pictures are not read on this platform";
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
