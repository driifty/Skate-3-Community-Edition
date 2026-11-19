// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// HOST: click-to-lock mouse. A left click in the game window confines the cursor to the window's client area and hides it
// there, so a pad or tool that also drives the mouse (for example a GameSir in a mouse mode) cannot move the cursor out of
// the game or click other windows. The lock is released when the window stops being the foreground window (Alt+Tab, the
// Windows key, another window taking focus) and comes back with the next click. The click itself still reaches the game.

#include <windows.h>
#include <commctrl.h>

namespace skate3::viewer::host {

class MouseLock {
public:
    explicit MouseLock(HWND window) {
        if (window && SetWindowSubclass(window, procedure, id, reinterpret_cast<DWORD_PTR>(this))) window_ = window;
        // One MouseLock lives per scene on the shared window: keep the lock across a scene change (e.g. leaving Edit Skater).
        if (window_ && carry() && GetForegroundWindow() == window_) lock();
        carry() = false;
    }
    ~MouseLock() {
        carry() = locked_;
        release();
        if (window_) RemoveWindowSubclass(window_, procedure, id);
    }
    MouseLock(const MouseLock&) = delete;
    MouseLock& operator=(const MouseLock&) = delete;

    bool locked() const { return locked_; }
    // HOST (mod system: game.window.set_mouse_lock): clicks only lock the mouse while enabled; disabling releases it.
    void set_enabled(bool enabled) { enabled_ = enabled; if (!enabled_) release(); }

    // Once per frame: drop the lock when the window is no longer in front, otherwise keep the clip on the client area
    // (Windows clears a cursor clip on some focus and display changes).
    void tick() {
        if (!locked_) return;
        if (!window_ || GetForegroundWindow() != window_ || IsIconic(window_)) { release(); return; }
        RECT want{}, now{};
        if (client_rect(want) && GetClipCursor(&now) && !EqualRect(&want, &now)) ClipCursor(&want);
    }

private:
    static constexpr UINT_PTR id = 2; // CustomLogoDrop uses 1 on the same window
    HWND window_ = nullptr;
    bool locked_ = false, enabled_ = false;
    static bool& carry() { static bool value = false; return value; }

    bool client_rect(RECT& r) const {
        if (!window_ || !GetClientRect(window_, &r) || r.right <= r.left || r.bottom <= r.top) return false;
        POINT a{r.left, r.top}, b{r.right, r.bottom};
        if (!ClientToScreen(window_, &a) || !ClientToScreen(window_, &b)) return false;
        r = {a.x, a.y, b.x, b.y};
        return true;
    }
    void lock() {
        RECT r{};
        if (!client_rect(r)) return;
        locked_ = ClipCursor(&r) != FALSE;
        if (locked_) SetCursor(nullptr);
    }
    void release() {
        if (!locked_) return;
        locked_ = false;
        ClipCursor(nullptr);
    }

    static LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR, DWORD_PTR data) {
        auto& self = *reinterpret_cast<MouseLock*>(data);
        switch (message) {
        case WM_LBUTTONDOWN:
            if (self.enabled_ && !self.locked_ && GetForegroundWindow() == hwnd) self.lock();
            break; // the game still receives the click
        case WM_SETCURSOR:
            if (self.locked_ && LOWORD(lparam) == HTCLIENT) { SetCursor(nullptr); return TRUE; }
            break;
        case WM_ACTIVATE:
            if (LOWORD(wparam) == WA_INACTIVE) self.release();
            break;
        case WM_KILLFOCUS:
            self.release();
            break;
        case WM_SIZE: case WM_MOVE: case WM_WINDOWPOSCHANGED:
            if (self.locked_) { RECT r{}; if (self.client_rect(r)) ClipCursor(&r); }
            break;
        case WM_NCDESTROY:
            self.release();
            self.window_ = nullptr;
            RemoveWindowSubclass(hwnd, procedure, id);
            break;
        default:
            break;
        }
        return DefSubclassProc(hwnd, message, wparam, lparam);
    }
};

} // namespace skate3::viewer::host
