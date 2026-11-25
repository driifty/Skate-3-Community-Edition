// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== demo render ==== The screen a render started inside the game shows (HOST; research/DEMO_FILES.md "Rendering inside the
// game"): the game's own window is hidden while the video is drawn (the game goes on drawing into it, each frame into the video,
// its sound into the video's track and not to the speakers) and this black window stands in its place, the same size and
// position: "Rendering video", a progress bar, the time drawn and the time left, and how to cancel. Esc here cancels; the game's
// pad loop cancels on B / Back through cancel(). The game's window comes back when the cover goes.
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>

namespace skate3::replay::demo {

class RenderCover {
public:
    explicit RenderCover(HWND game, std::wstring title = L"Rendering video") : game_(game), title_(std::move(title)) {
        static const wchar_t* const kClass = L"Skate3RenderCover";
        static const bool registered = [] {
            WNDCLASSEXW wc{sizeof wc};
            wc.lpfnWndProc = &RenderCover::proc;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
            wc.lpszClassName = kClass;
            return RegisterClassExW(&wc) != 0;
        }();
        if (!registered || !game_) return;
        RECT r{};
        GetWindowRect(game_, &r);
        cover_ = CreateWindowExW(0, kClass, L"skate 3 - rendering a video", WS_POPUP, r.left, r.top, std::max(1L, r.right - r.left),
                                 std::max(1L, r.bottom - r.top), nullptr, nullptr, GetModuleHandleW(nullptr), this);
        if (!cover_) return;
        SetWindowLongPtrW(cover_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        ShowWindow(cover_, SW_SHOW);
        SetForegroundWindow(cover_);
        ShowWindow(game_, SW_HIDE);
        began_ = std::chrono::steady_clock::now();
    }
    RenderCover(const RenderCover&) = delete;
    RenderCover& operator=(const RenderCover&) = delete;
    ~RenderCover() {
        if (game_ && cover_) {
            ShowWindow(game_, SW_SHOW);
            SetForegroundWindow(game_);
        }
        if (cover_) DestroyWindow(cover_);
    }
    bool shown() const { return cover_ != nullptr; }
    bool cancelled() const { return cancelled_; }
    void cancel() { cancelled_ = true; }
    // The render's progress (0..1) and a line under the bar; repainted at most ten times a second. Pumps the cover's messages.
    void progress(double fraction, std::wstring line) {
        pump();
        fraction_ = std::clamp(fraction, 0.0, 1.0);
        line_ = std::move(line);
        const auto now = std::chrono::steady_clock::now();
        if (cover_ && now - painted_ >= std::chrono::milliseconds(100)) {
            painted_ = now;
            InvalidateRect(cover_, nullptr, FALSE);
            UpdateWindow(cover_);
        }
    }
    double seconds() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - began_).count(); }

private:
    void pump() {
        if (!cover_) return;
        MSG m;
        while (PeekMessageW(&m, cover_, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    void paint(HDC dc) const {
        RECT r{};
        GetClientRect(cover_, &r);
        const int w = r.right - r.left, h = r.bottom - r.top;
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, std::max(1, w), std::max(1, h));
        HGDIOBJ old_bmp = SelectObject(mem, bmp);
        FillRect(mem, &r, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        const int unit = std::max(8, h / 40);
        HFONT title = CreateFontW(-unit * 2, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        HFONT small = CreateFontW(-unit, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        SetBkMode(mem, TRANSPARENT);
        const int bar_w = w * 3 / 5, bar_h = std::max(6, unit / 2), x0 = (w - bar_w) / 2, y0 = h / 2;
        HGDIOBJ old_font = SelectObject(mem, title);
        SetTextColor(mem, RGB(255, 255, 255));
        RECT t{0, y0 - unit * 4, w, y0 - unit};
        DrawTextW(mem, title_.c_str(), -1, &t, DT_CENTER | DT_BOTTOM | DT_SINGLELINE);
        HBRUSH track = CreateSolidBrush(RGB(60, 60, 60)), fill = CreateSolidBrush(RGB(230, 40, 40));
        RECT b{x0, y0, x0 + bar_w, y0 + bar_h};
        FillRect(mem, &b, track);
        RECT f{x0, y0, x0 + static_cast<int>(bar_w * fraction_), y0 + bar_h};
        FillRect(mem, &f, fill);
        SelectObject(mem, small);
        SetTextColor(mem, RGB(200, 200, 200));
        RECT l{0, y0 + bar_h + unit / 2, w, y0 + bar_h + unit * 2};
        DrawTextW(mem, line_.c_str(), -1, &l, DT_CENTER | DT_TOP | DT_SINGLELINE);
        SetTextColor(mem, RGB(140, 140, 140));
        RECT c{0, y0 + bar_h + unit * 2, w, y0 + bar_h + unit * 4};
        DrawTextW(mem, L"Esc / B: cancel", -1, &c, DT_CENTER | DT_TOP | DT_SINGLELINE);
        BitBlt(dc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old_font);
        SelectObject(mem, old_bmp);
        DeleteObject(track);
        DeleteObject(fill);
        DeleteObject(title);
        DeleteObject(small);
        DeleteObject(bmp);
        DeleteDC(mem);
    }
    static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        auto* self = reinterpret_cast<RenderCover*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            if (self) self->paint(dc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE && self) self->cancelled_ = true;
            return 0;
        case WM_CLOSE:
            if (self) self->cancelled_ = true;
            return 0;
        default: return DefWindowProcW(hwnd, msg, wp, lp);
        }
    }

    HWND game_ = nullptr, cover_ = nullptr;
    double fraction_ = 0.0;
    std::wstring line_, title_;
    bool cancelled_ = false;
    std::chrono::steady_clock::time_point began_{}, painted_{};
};

} // namespace skate3::replay::demo
