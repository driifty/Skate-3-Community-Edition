// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>

#include <cwctype>
#include <deque>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>

namespace skate3::viewer::host {

// Collect the Explorer drop on the HWND's thread. The normal viewer loop imports
// each file outside message dispatch, where it can also refresh Create-A-Skater.
// Two kinds of file: Custom Logos (PNG / JPEG / GIF / MP4), taken only while Edit Skater is
// open (set_enabled), and custom skies (.hdr / .exr, assets/host_graphics.hpp), taken
// at any time while set_skies_enabled. A file of a kind that is off is discarded.
class CustomLogoDrop {
public:
    explicit CustomLogoDrop(HWND window) {
        if (window && SetWindowSubclass(window, procedure, id, reinterpret_cast<DWORD_PTR>(this))) {
            window_ = window; // drops stay off until Edit Skater opens (set_enabled) or skies are on
        }
    }
    // Explorer shows the no-drop cursor while both kinds are off; a drop that still arrives is discarded.
    void set_enabled(bool enabled) {
        if (enabled == enabled_) return;
        enabled_ = enabled;
        if (!enabled_) pending_.clear();
        accept();
    }
    void set_skies_enabled(bool enabled) {
        if (enabled == skies_) return;
        skies_ = enabled;
        if (!skies_) skies_pending_.clear();
        accept();
    }
    bool enabled() const { return enabled_; }
    ~CustomLogoDrop() {
        if (window_) {
            DragAcceptFiles(window_, FALSE);
            RemoveWindowSubclass(window_, procedure, id);
        }
    }
    CustomLogoDrop(const CustomLogoDrop&) = delete;
    CustomLogoDrop& operator=(const CustomLogoDrop&) = delete;

    std::optional<std::filesystem::path> next() { return take(pending_); }
    std::optional<std::filesystem::path> next_sky() { return take(skies_pending_); }
    // Files dropped since the last call that no kind accepted (e.g. a PNG outside Edit Skater).
    unsigned take_rejected() { const unsigned n = rejected_; rejected_ = 0; return n; }

    static bool is_sky_file(const std::filesystem::path& path) {
        std::wstring ext = path.extension().wstring();
        for (auto& c : ext) c = static_cast<wchar_t>(std::towlower(c));
        return ext == L".hdr" || ext == L".exr";
    }

private:
    static constexpr UINT_PTR id = 1;
    HWND window_ = nullptr;
    bool enabled_ = false, skies_ = false;
    unsigned rejected_ = 0;
    std::deque<std::filesystem::path> pending_, skies_pending_;

    void accept() { if (window_) DragAcceptFiles(window_, enabled_ || skies_ ? TRUE : FALSE); }
    static std::optional<std::filesystem::path> take(std::deque<std::filesystem::path>& queue) {
        if (queue.empty()) return std::nullopt;
        auto path = std::move(queue.front());
        queue.pop_front();
        return path;
    }

    static LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam, UINT_PTR, DWORD_PTR data) {
        auto& self = *reinterpret_cast<CustomLogoDrop*>(data);
        if (message == WM_DROPFILES) {
            const auto drop = reinterpret_cast<HDROP>(wparam);
            if (self.enabled_ || self.skies_) try {
                const auto count = DragQueryFileW(drop, 0xffffffffu, nullptr, 0);
                for (UINT i = 0; i < count && self.pending_.size() + self.skies_pending_.size() < 128; ++i) {
                    const auto length = DragQueryFileW(drop, i, nullptr, 0);
                    if (!length || length >= 32767) continue;
                    std::wstring filename(length + 1, L'\0');
                    if (DragQueryFileW(drop, i, filename.data(), length + 1) == length) {
                        filename.resize(length);
                        std::filesystem::path path(std::move(filename));
                        const bool sky = is_sky_file(path);
                        if (sky && self.skies_) self.skies_pending_.push_back(std::move(path));
                        else if (!sky && self.enabled_) self.pending_.push_back(std::move(path));
                        else ++self.rejected_;
                    }
                }
            } catch (...) { /* Preserve the files already queued and release the shell handle. */ }
            DragFinish(drop);
            return 0;
        }
        if (message == WM_NCDESTROY) {
            self.window_ = nullptr;
            RemoveWindowSubclass(hwnd, procedure, id);
        }
        return DefSubclassProc(hwnd, message, wparam, lparam);
    }
};

} // namespace skate3::viewer::host
