#pragma once
#include "skate3/render/vk_renderer.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <string>

// Minimal Win32 window + raw input state for the diagnostic viewer.
// Input here drives the debug camera only; it is not game/player input.
namespace skate3::viewer {

struct Click { int x{}, y{}; };

class Win32Window {
public:
    // visible = false creates the window without showing it (no taskbar entry, no focus change).
    Win32Window(const std::wstring& title, int client_width, int client_height, bool visible = true);
    ~Win32Window();
    Win32Window(const Win32Window&) = delete;
    Win32Window& operator=(const Win32Window&) = delete;

    // Processes pending messages; returns false once the window was closed.
    bool pump();
    render::NativeWindow native() const;
    std::uint32_t width() const { return width_; }
    std::uint32_t height() const { return height_; }
    bool minimized() const { return minimized_; }
    bool consume_resized();

    bool key_down(int virtual_key) const;
    bool key_pressed(int virtual_key) const; // went down since the previous pump()
    bool look_active() const { return right_button_; }
    std::pair<float, float> consume_mouse_delta();
    float consume_wheel();
    std::optional<Click> consume_click();

    void set_title(const std::wstring&);
    void set_client_size(int width, int height);
    void minimize();
    void restore();
    void close();

    // Called by the window procedure (WPARAM/LPARAM/LRESULT on x64).
    long long handle(void* hwnd, unsigned message, unsigned long long wparam, long long lparam);

private:
    void* hinstance_{};
    void* hwnd_{};
    std::uint32_t width_{}, height_{};
    bool open_ = true, resized_ = false, minimized_ = false, right_button_ = false;
    std::array<bool, 256> down_{}, pressed_{};
    int last_x_{}, last_y_{};
    float dx_{}, dy_{}, wheel_{};
    std::optional<Click> click_;
};

} // namespace skate3::viewer
