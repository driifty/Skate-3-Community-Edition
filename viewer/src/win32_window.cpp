#include "win32_window.hpp"
#include <windows.h>
#include <windowsx.h>
#include <stdexcept>

namespace skate3::viewer {
namespace {
constexpr wchar_t class_name[] = L"skate3_viewer_diagnostic";

LRESULT CALLBACK window_procedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    if (auto* self = reinterpret_cast<Win32Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA)))
        return self->handle(hwnd, message, wparam, lparam);
    return DefWindowProcW(hwnd, message, wparam, lparam);
}
} // namespace

Win32Window::Win32Window(const std::wstring& title, int client_width, int client_height, bool visible) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HINSTANCE instance = GetModuleHandleW(nullptr);
    hinstance_ = instance;
    WNDCLASSEXW wc{sizeof(WNDCLASSEXW)};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = window_procedure;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = class_name;
    RegisterClassExW(&wc); // a repeat registration fails harmlessly
    RECT rect{0, 0, client_width, client_height};
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowExW(0, class_name, title.c_str(), WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, instance, this);
    if (!hwnd) throw std::runtime_error("CreateWindowExW failed");
    hwnd_ = hwnd;
    RECT client;
    GetClientRect(hwnd, &client);
    width_ = static_cast<std::uint32_t>(client.right - client.left);
    height_ = static_cast<std::uint32_t>(client.bottom - client.top);
    if (visible) {
        ShowWindow(hwnd, SW_SHOWNORMAL);
        UpdateWindow(hwnd);
    }
}

Win32Window::~Win32Window() {
    if (hwnd_) {
        SetWindowLongPtrW(static_cast<HWND>(hwnd_), GWLP_USERDATA, 0);
        DestroyWindow(static_cast<HWND>(hwnd_));
    }
}

bool Win32Window::pump() {
    pressed_.fill(false);
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return open_;
}

render::NativeWindow Win32Window::native() const { return {hinstance_, hwnd_}; }

bool Win32Window::consume_resized() {
    const bool r = resized_;
    resized_ = false;
    return r;
}

bool Win32Window::key_down(int vk) const { return vk >= 0 && vk < 256 && down_[static_cast<std::size_t>(vk)]; }
bool Win32Window::key_pressed(int vk) const { return vk >= 0 && vk < 256 && pressed_[static_cast<std::size_t>(vk)]; }

std::pair<float, float> Win32Window::consume_mouse_delta() {
    const std::pair<float, float> d{dx_, dy_};
    dx_ = dy_ = 0.f;
    return d;
}
float Win32Window::consume_wheel() {
    const float w = wheel_;
    wheel_ = 0.f;
    return w;
}
std::optional<Click> Win32Window::consume_click() {
    auto c = click_;
    click_.reset();
    return c;
}

void Win32Window::set_title(const std::wstring& title) { SetWindowTextW(static_cast<HWND>(hwnd_), title.c_str()); }
void Win32Window::set_client_size(int width, int height) {
    RECT rect{0, 0, width, height};
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
    SetWindowPos(static_cast<HWND>(hwnd_), nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}
void Win32Window::minimize() { ShowWindow(static_cast<HWND>(hwnd_), SW_MINIMIZE); }
void Win32Window::restore() { ShowWindow(static_cast<HWND>(hwnd_), SW_RESTORE); }
void Win32Window::close() { PostMessageW(static_cast<HWND>(hwnd_), WM_CLOSE, 0, 0); }

long long Win32Window::handle(void* window, unsigned message, unsigned long long wparam, long long lparam) {
    // hwnd_ is not yet set for messages sent during CreateWindowExW.
    HWND hwnd = static_cast<HWND>(window);
    switch (message) {
    case WM_CLOSE:
        open_ = false;
        return 0;
    case WM_SIZE:
        minimized_ = wparam == SIZE_MINIMIZED;
        width_ = LOWORD(lparam);
        height_ = HIWORD(lparam);
        resized_ = true;
        return 0;
    case WM_KILLFOCUS:
        down_.fill(false);
        right_button_ = false;
        ReleaseCapture();
        return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (wparam < 256) {
            if (!down_[wparam]) pressed_[wparam] = true;
            down_[wparam] = true;
        }
        if (message == WM_SYSKEYDOWN) break; // keep Alt+F4 working
        return 0;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (wparam < 256) down_[wparam] = false;
        if (message == WM_SYSKEYUP) break;
        return 0;
    case WM_RBUTTONDOWN:
        right_button_ = true;
        last_x_ = GET_X_LPARAM(lparam);
        last_y_ = GET_Y_LPARAM(lparam);
        SetCapture(hwnd);
        return 0;
    case WM_RBUTTONUP:
        right_button_ = false;
        ReleaseCapture();
        return 0;
    case WM_LBUTTONDOWN:
        click_ = Click{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
        return 0;
    case WM_MOUSEMOVE:
        if (right_button_) {
            const int x = GET_X_LPARAM(lparam), y = GET_Y_LPARAM(lparam);
            dx_ += static_cast<float>(x - last_x_);
            dy_ += static_cast<float>(y - last_y_);
            last_x_ = x;
            last_y_ = y;
        }
        return 0;
    case WM_MOUSEWHEEL:
        wheel_ += static_cast<float>(GET_WHEEL_DELTA_WPARAM(wparam)) / WHEEL_DELTA;
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, message, static_cast<WPARAM>(wparam), static_cast<LPARAM>(lparam));
}

} // namespace skate3::viewer
