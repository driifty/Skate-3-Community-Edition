// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// HOST: click-to-lock mouse. A left click in the game window confines the cursor to the window's client area and hides it
// there, so a pad or tool that also drives the mouse (for example a GameSir in a mouse mode) cannot move the cursor out of
// the game or click other windows. The lock is released when the window stops being the foreground window (Alt+Tab, the
// Windows key, another window taking focus) and comes back with the next click. The click itself still reaches the game.
// Gameplay only (user, 2026-11-28: "lets only disable the mouse when in actual gameplay cause i plan to make the entire game
// mouse traversable"): while a menu is up (set_menu) the lock is let go, the cursor shown and free, and clicks do not lock;
// back in gameplay a lock that was on comes back by itself.

#include <windows.h>
#include <commctrl.h>

namespace skate3::viewer::host {

class MouseLock {
public:
    explicit MouseLock(HWND window) {
        if (window && SetWindowSubclass(window, procedure, id, reinterpret_cast<DWORD_PTR>(this))) window_ = window;
        // One MouseLock lives per scene on the shared window: keep the lock across a scene change (e.g. leaving Edit Skater). It
        // comes back on the first gameplay frame (set_menu(false)); a scene that opens on a menu keeps the cursor free.
        resume_ = window_ && carry();
        carry() = false;
    }
    ~MouseLock() {
        carry() = locked_ || resume_;
        release();
        if (window_) RemoveWindowSubclass(window_, procedure, id);
    }
    MouseLock(const MouseLock&) = delete;
    MouseLock& operator=(const MouseLock&) = delete;

    bool locked() const { return locked_; }
    // HOST (the Custom Logos mod's Mouse Lock row): clicks only lock the mouse while enabled; disabling releases it.
    void set_enabled(bool enabled) {
        enabled_ = enabled;
        if (!enabled_) { release(); resume_ = false; }
    }
    // Once per frame: whether a menu has the screen (the pause / front-end menus, Edit Skater, a challenge's modal screen ...).
    // Entering one lets the lock go (remembered); leaving it for gameplay locks again when the window is in front.
    void set_menu(bool menu) {
        if (menu == menu_) return;
        menu_ = menu;
        if (menu_) {
            resume_ = resume_ || locked_;
            release();
        } else if (resume_ && enabled_ && in_front()) {
            resume_ = false;
            lock();
        }
    }

    // Once per frame: drop the lock when the window is no longer in front, otherwise keep the clip on the client area
    // (Windows clears a cursor clip on some focus and display changes).
    void tick() {
        if (!locked_) return;
        if (!in_front()) { release(); return; }
        RECT want{}, now{};
        if (client_rect(want) && GetClipCursor(&now) && !EqualRect(&want, &now)) ClipCursor(&want);
    }

private:
    static constexpr UINT_PTR id = 2; // CustomLogoDrop uses 1 on the same window
    HWND window_ = nullptr;
    bool locked_ = false, enabled_ = false;
    bool menu_ = true;    // until the first set_menu: a new scene starts free
    bool resume_ = false; // a lock let go for a menu (or carried from the last scene): back on in gameplay
    static bool& carry() { static bool value = false; return value; }

    bool in_front() const { return window_ && GetForegroundWindow() == window_ && !IsIconic(window_); }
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
        SetCursor(LoadCursorW(nullptr, IDC_ARROW)); // shown again at once (not only on the next mouse move)
    }

    static LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR, DWORD_PTR data) {
        auto& self = *reinterpret_cast<MouseLock*>(data);
        switch (message) {
        case WM_LBUTTONDOWN:
            if (self.enabled_ && !self.menu_ && !self.locked_ && GetForegroundWindow() == hwnd) self.lock();
            break; // the game still receives the click
        case WM_SETCURSOR:
            if (self.locked_ && LOWORD(lparam) == HTCLIENT) { SetCursor(nullptr); return TRUE; }
            break;
        case WM_ACTIVATE:
            if (LOWORD(wparam) == WA_INACTIVE) { self.release(); self.resume_ = false; }
            break;
        case WM_KILLFOCUS:
            self.release();
            self.resume_ = false;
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
