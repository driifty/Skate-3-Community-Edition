// Skate 3 controller config (controller_config.bat): RPCS3's Gamepad Settings dialog (research/RPCS3_INPUT_CONFIG.md section 6)
// as its own small dark window. It edits the RPCS3 input config files in input_configs through pad::Editor
// (skate3/input/pad_editor.hpp); the game reads those files and reloads them when they change. Win32 + GDI, drawn
// immediate-mode (no UI library, nothing downloaded).
//
//   skate3_controller_config.exe [--input-configs DIR]            DIR defaults to input_configs next to the exe (the game's)
//   test captures: --screenshot OUT.png [--frames N] [--player N] [--virtual-pad ds4|dualsense|ds3[:bt]] [--no-devices]
//                  [--bind KEY] (starts a binding so the shot shows the countdown); the window is never shown.
#include "skate3/input/pad_editor.hpp"
#include "skate3/input/pad_manager.hpp"
#include "skate3/input/ps_pads.hpp"

#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <wincodec.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace pad = skate3::input::pad;
namespace ps = skate3::input::ps;

namespace {

// ---------------------------------------------------------------------------------------------------------------- look
namespace color {
constexpr COLORREF window = RGB(30, 30, 30), panel = RGB(37, 37, 38), border = RGB(60, 60, 64), text = RGB(222, 222, 222),
                   dim = RGB(150, 150, 150), disabled = RGB(96, 96, 100), control = RGB(51, 51, 55), hover = RGB(64, 64, 70),
                   pressed = RGB(40, 40, 44), accent = RGB(0, 120, 212), accent_hover = RGB(28, 140, 230), live = RGB(36, 120, 64),
                   capture = RGB(150, 100, 20), raw_dot = RGB(150, 150, 150), zone = RGB(48, 48, 54), warn = RGB(230, 180, 80);
}
constexpr int canvas_w = 1240, canvas_h = 812; // logical pixels (96 dpi)

std::wstring wide(std::string_view s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}
std::string narrow(std::wstring_view s) {
    if (s.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}
std::uint64_t hash(std::string_view s) {
    std::uint64_t h = 1469598103934665603ull;
    for (const char c : s) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    return h;
}

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool contains(POINT p) const { return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h; }
    Rect inset(int d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; }
};

enum class Glyph : std::uint8_t { none, triangle, circle, cross, square, up, down, left, right };

// ---------------------------------------------------------------------------------------------------------------- ui
struct Input {
    POINT mouse{-1000, -1000}; // logical pixels
    bool left_down = false, left_pressed = false, left_released = false, right_pressed = false, shift = false;
    bool double_click = false; // this frame's left press was the second of a double-click
    int wheel = 0;
    std::wstring chars;
    std::vector<UINT> keys;
    bool key_shift = false;    // Shift was held with a key pressed this frame (Shift+arrow = 10 steps)
};

// How a number shows and is typed: 7849, 1.00 (stored as 100), 50%.
enum class Format : std::uint8_t { plain, hundredths, percent };
std::string format_value(std::uint32_t v, Format f) {
    char t[32];
    if (f == Format::hundredths) std::snprintf(t, sizeof t, "%.2f", v / 100.0);
    else if (f == Format::percent) std::snprintf(t, sizeof t, "%u%%", v);
    else std::snprintf(t, sizeof t, "%u", v);
    return t;
}
std::optional<std::uint32_t> parse_value(const std::wstring& text, Format f) {
    std::string s = narrow(text);
    std::erase(s, '%');
    std::erase(s, ' ');
    if (s.empty()) return std::nullopt;
    char* end = nullptr;
    const double v = std::strtod(s.c_str(), &end);
    if (end == s.c_str() || *end != '\0' || !(v >= 0.0)) return std::nullopt;
    const double scaled = std::min((f == Format::hundredths ? v * 100.0 : v), 4.0e9);
    return static_cast<std::uint32_t>(std::llround(scaled));
}

class Ui {
public:
    HDC dc = nullptr;
    float scale = 1.0f;
    HFONT font = nullptr, bold = nullptr, small_font = nullptr;
    Input in;
    std::uint64_t active = 0; // the widget the left button went down on
    bool blocked = false;     // an open list took this frame's input
    bool modal_open = false, in_modal = false;
    std::string description;
    // the open combo list (drawn last, over everything)
    std::uint64_t popup = 0;
    Rect popup_anchor;
    std::vector<std::string> popup_items;
    int popup_scroll = 0, popup_hover = -1, popup_current = -1;
    std::uint64_t picked = 0;
    int picked_index = -1;
    // the selected number (arrow keys move it) and the one being typed
    std::uint64_t focus = 0, editing = 0;
    bool focus_claimed = false, edit_seen = false, edit_fresh = false;
    std::wstring edit_text;

    ~Ui() { free_fonts(); }
    void free_fonts() {
        for (HFONT* f : {&font, &bold, &small_font})
            if (*f) { DeleteObject(*f); *f = nullptr; }
    }
    void make_fonts() {
        free_fonts();
        const auto make = [&](int px_height, int weight) {
            return CreateFontW(-px(px_height), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
        };
        font = make(13, FW_NORMAL);
        bold = make(12, FW_SEMIBOLD);
        small_font = make(11, FW_NORMAL);
    }
    int px(int v) const { return static_cast<int>(std::lround(static_cast<float>(v) * scale)); }
    RECT win(Rect r) const { return {px(r.x), px(r.y), px(r.x + r.w), px(r.y + r.h)}; }
    bool live() const { return !blocked && modal_open == in_modal; }
    bool hover(Rect r) const { return live() && r.contains(in.mouse); }

    // drawing
    void fill(Rect r, COLORREF c) const {
        SetDCBrushColor(dc, c);
        const RECT w = win(r);
        FillRect(dc, &w, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }
    void box(Rect r, COLORREF fill_color, COLORREF border_color, int radius = 4) const {
        SelectObject(dc, GetStockObject(DC_PEN));
        SelectObject(dc, GetStockObject(DC_BRUSH));
        SetDCPenColor(dc, border_color);
        SetDCBrushColor(dc, fill_color);
        const RECT w = win(r);
        RoundRect(dc, w.left, w.top, w.right, w.bottom, px(radius * 2), px(radius * 2));
    }
    void text(Rect r, std::string_view s, COLORREF c, UINT format = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, HFONT f = nullptr) const {
        SelectObject(dc, f ? f : font);
        SetTextColor(dc, c);
        SetBkMode(dc, TRANSPARENT);
        RECT w = win(r);
        const std::wstring t = wide(s);
        DrawTextW(dc, t.c_str(), static_cast<int>(t.size()), &w, format | DT_NOPREFIX);
    }
    void circle(int cx, int cy, int r, COLORREF border_color, std::optional<COLORREF> fill_color) const {
        SelectObject(dc, GetStockObject(DC_PEN));
        SetDCPenColor(dc, border_color);
        if (fill_color) {
            SelectObject(dc, GetStockObject(DC_BRUSH));
            SetDCBrushColor(dc, *fill_color);
        } else {
            SelectObject(dc, GetStockObject(NULL_BRUSH));
        }
        Ellipse(dc, px(cx - r), px(cy - r), px(cx + r) + 1, px(cy + r) + 1);
    }
    void line(int x0, int y0, int x1, int y1, COLORREF c, int width = 1) const {
        HPEN pen = CreatePen(PS_SOLID, std::max(1, px(width)), c);
        HGDIOBJ old = SelectObject(dc, pen);
        MoveToEx(dc, px(x0), px(y0), nullptr);
        LineTo(dc, px(x1), px(y1));
        SelectObject(dc, old);
        DeleteObject(pen);
    }
    void polygon(std::initializer_list<POINT> points, COLORREF c, bool filled) const {
        std::vector<POINT> p;
        for (const POINT q : points) p.push_back({px(q.x), px(q.y)});
        SelectObject(dc, GetStockObject(DC_PEN));
        SetDCPenColor(dc, c);
        if (filled) {
            SelectObject(dc, GetStockObject(DC_BRUSH));
            SetDCBrushColor(dc, c);
        } else {
            SelectObject(dc, GetStockObject(NULL_BRUSH));
        }
        Polygon(dc, p.data(), static_cast<int>(p.size()));
    }
    void glyph(Glyph g, int cx, int cy) const {
        const int s = 5;
        switch (g) {
        case Glyph::triangle: polygon({{cx, cy - s}, {cx + s, cy + s - 1}, {cx - s, cy + s - 1}}, RGB(64, 226, 160), false); break;
        case Glyph::circle: circle(cx, cy, s, RGB(255, 102, 102), std::nullopt); break;
        case Glyph::cross:
            line(cx - s, cy - s, cx + s + 1, cy + s + 1, RGB(124, 178, 232));
            line(cx + s, cy - s, cx - s - 1, cy + s + 1, RGB(124, 178, 232));
            break;
        case Glyph::square: polygon({{cx - s, cy - s}, {cx + s, cy - s}, {cx + s, cy + s}, {cx - s, cy + s}}, RGB(255, 105, 248), false); break;
        case Glyph::up: polygon({{cx, cy - 4}, {cx + 5, cy + 3}, {cx - 5, cy + 3}}, color::dim, true); break;
        case Glyph::down: polygon({{cx, cy + 4}, {cx + 5, cy - 3}, {cx - 5, cy - 3}}, color::dim, true); break;
        case Glyph::left: polygon({{cx - 4, cy}, {cx + 3, cy - 5}, {cx + 3, cy + 5}}, color::dim, true); break;
        case Glyph::right: polygon({{cx + 4, cy}, {cx - 3, cy - 5}, {cx - 3, cy + 5}}, color::dim, true); break;
        case Glyph::none: break;
        }
    }
    void group(Rect r, std::string_view title) const {
        box(r, color::panel, color::border, 5);
        text({r.x + 10, r.y + 3, r.w - 20, 18}, title, color::dim, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, bold);
    }

    // widgets
    void describe(Rect r, std::string_view d) {
        if (hover(r) && !d.empty()) description = d;
    }
    bool button(std::string_view name, Rect r, std::string_view label, std::string_view d, bool enabled = true, bool primary = false) {
        const auto id = hash(name);
        const bool h = enabled && hover(r);
        if (hover(r)) description = d;
        if (h && in.left_pressed) active = id;
        const bool down = active == id && in.left_down && h;
        const bool clicked = h && in.left_released && active == id;
        COLORREF bg = !enabled ? color::pressed : down ? color::pressed : primary ? (h ? color::accent_hover : color::accent) : h ? color::hover : color::control;
        box(r, bg, primary && enabled ? bg : color::border);
        text(r, label, enabled ? color::text : color::disabled, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return clicked;
    }
    // A mapping button: 1 click (bind), 2 right click (clear), 3 shift+click (add an alternative).
    int binding(std::string_view name, Rect r, std::string_view shown, Glyph g, bool lit, bool waiting, std::string_view d, bool enabled) {
        const auto id = hash(name);
        const bool h = enabled && hover(r);
        if (hover(r)) description = d;
        int result = 0;
        if (h && in.left_pressed) active = id;
        if (h && in.left_released && active == id) result = in.shift ? 3 : 1;
        if (h && in.right_pressed) result = 2;
        const COLORREF bg = !enabled ? color::pressed : waiting ? color::capture : lit ? color::live : h ? color::hover : color::control;
        box(r, bg, waiting ? color::warn : color::border);
        Rect t = r;
        if (g != Glyph::none) {
            glyph(g, r.x + 14, r.y + r.h / 2);
            t.x += 22;
            t.w -= 22;
        }
        text(t.inset(4), shown, enabled ? color::text : color::disabled, (g == Glyph::none ? DT_CENTER : DT_LEFT) | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return result;
    }
    bool combo(std::string_view name, Rect r, const std::vector<std::string>& items, int& index, std::string_view shown, std::string_view d,
               bool enabled = true) {
        const auto id = hash(name);
        bool changed = false;
        if (picked == id) {
            picked = 0;
            if (picked_index >= 0 && picked_index < static_cast<int>(items.size()) && picked_index != index) {
                index = picked_index;
                changed = true;
            }
        }
        const bool h = enabled && hover(r);
        if (hover(r)) description = d;
        if (h && in.left_pressed && !items.empty()) {
            popup = id;
            popup_anchor = r;
            popup_items = items;
            popup_current = index;
            popup_scroll = std::max(0, index - 6);
        }
        box(r, !enabled ? color::pressed : h ? color::hover : color::control, popup == id ? color::accent : color::border);
        text({r.x + 8, r.y, r.w - 30, r.h}, shown, enabled ? color::text : color::disabled);
        const int ax = r.x + r.w - 14, ay = r.y + r.h / 2;
        polygon({{ax - 4, ay - 2}, {ax + 4, ay - 2}, {ax, ay + 3}}, enabled ? color::dim : color::disabled, true);
        return changed;
    }
    void outline(Rect r, COLORREF c, int radius = 4) const {
        SelectObject(dc, GetStockObject(DC_PEN));
        SelectObject(dc, GetStockObject(NULL_BRUSH));
        SetDCPenColor(dc, c);
        const RECT w = win(r);
        RoundRect(dc, w.left, w.top, w.right, w.bottom, px(radius * 2), px(radius * 2));
    }
    bool take_key(UINT vk) {
        const auto it = std::find(in.keys.begin(), in.keys.end(), vk);
        if (it == in.keys.end()) return false;
        in.keys.erase(it);
        return true;
    }
    // The arrow keys for the selected number: +-1 fine step each (Shift: 10).
    int arrow_steps() {
        int steps = 0;
        for (auto it = in.keys.begin(); it != in.keys.end();) {
            const int sign = (*it == VK_RIGHT || *it == VK_UP) ? 1 : (*it == VK_LEFT || *it == VK_DOWN) ? -1 : 0;
            if (!sign) { ++it; continue; }
            steps += sign * (in.key_shift ? 10 : 1);
            it = in.keys.erase(it);
        }
        return steps;
    }
    static void nudge(std::uint32_t& value, std::uint32_t lo, std::uint32_t hi, long long by) {
        value = static_cast<std::uint32_t>(std::clamp<long long>(static_cast<long long>(value) + by, lo, hi));
    }
    static std::uint32_t fine_step(std::uint32_t lo, std::uint32_t hi) { return hi - lo <= 1000 ? 1 : (hi - lo) / 1000; }
    static constexpr std::string_view number_help = "  (Click to select, then the arrow keys move it, Shift for 10 steps; double-click the number to type it.)";

    // The number of a slider / stepper: double-click to type (Enter or a click elsewhere keeps it, Esc cancels).
    void number_box(std::uint64_t id, Rect area, std::uint32_t& value, std::uint32_t lo, std::uint32_t hi, Format f, bool enabled, UINT align, bool framed) {
        if (enabled && live() && in.double_click && area.contains(in.mouse)) {
            editing = id;
            edit_text = wide(format_value(value, f));
            edit_fresh = true; // the first key typed replaces the number
            in.double_click = false;
        }
        if (editing == id && !enabled) editing = 0;
        if (editing == id) {
            edit_seen = true;
            for (const wchar_t ch : in.chars) {
                if (ch == L'\b') {
                    if (edit_fresh) edit_text.clear();
                    else if (!edit_text.empty()) edit_text.pop_back();
                    edit_fresh = false;
                } else if ((ch >= L'0' && ch <= L'9') || ch == L'.' || ch == L',') {
                    if (edit_fresh) edit_text.clear();
                    edit_fresh = false;
                    if (edit_text.size() < 12) edit_text.push_back(ch == L',' ? L'.' : ch);
                }
            }
            in.chars.clear();
            const bool cancel = take_key(VK_ESCAPE);
            const bool commit = take_key(VK_RETURN) || (in.left_pressed && !area.contains(in.mouse));
            if (cancel) {
                editing = 0;
            } else if (commit) {
                if (const auto v = parse_value(edit_text, f)) value = std::clamp(*v, lo, hi);
                editing = 0;
            }
        }
        if (editing == id) {
            box(area, color::pressed, color::accent, 3);
            const Rect inner = area.inset(3);
            if (edit_fresh) fill(inner, color::accent); // all selected: typing replaces it
            const bool caret = !edit_fresh && (GetTickCount64() / 500) % 2 == 0;
            text(inner, narrow(edit_text) + (caret ? "|" : ""), color::text, align | DT_VCENTER | DT_SINGLELINE);
        } else {
            if (framed) box(area, color::pressed, focus == id && enabled ? color::accent : color::border);
            text(area, format_value(value, f), enabled ? color::text : color::disabled, align | DT_VCENTER | DT_SINGLELINE);
        }
    }

    bool slider(std::string_view name, Rect r, std::uint32_t& value, std::uint32_t lo, std::uint32_t hi, Format f, std::string_view d, bool enabled = true,
                std::uint32_t wheel_step = 1) {
        const auto id = hash(name);
        const Rect track{r.x, r.y, r.w - 58, r.h}, number{r.x + r.w - 54, r.y, 54, r.h};
        const bool h = enabled && hover(r);
        if (hover(r)) description = std::string(d) + std::string(number_help);
        const std::uint32_t before = value;
        if (h && in.left_pressed) {
            focus = id;
            focus_claimed = true;
            if (track.contains(in.mouse)) active = id;
        }
        if (active == id && in.left_down && hi > lo) {
            const float t = std::clamp(static_cast<float>(in.mouse.x - track.x - 6) / static_cast<float>(std::max(1, track.w - 12)), 0.0f, 1.0f);
            value = lo + static_cast<std::uint32_t>(std::lround(t * static_cast<float>(hi - lo)));
        }
        if (h && in.wheel) {
            nudge(value, lo, hi, static_cast<long long>(in.wheel) * wheel_step);
            in.wheel = 0;
        }
        if (enabled && live() && focus == id && editing != id)
            if (const int steps = arrow_steps()) nudge(value, lo, hi, static_cast<long long>(steps) * fine_step(lo, hi));
        const int cy = r.y + r.h / 2;
        const float t = hi > lo ? static_cast<float>(std::min(value, hi) - std::min(lo, std::min(value, hi))) / static_cast<float>(hi - lo) : 0.0f;
        const int x0 = track.x + 6, x1 = track.x + track.w - 6, xt = x0 + static_cast<int>(std::lround(t * static_cast<float>(x1 - x0)));
        if (focus == id && enabled) outline({track.x - 2, r.y - 1, track.w + 4, r.h + 2}, color::accent, 3);
        fill({x0, cy - 2, x1 - x0, 4}, color::border);
        fill({x0, cy - 2, xt - x0, 4}, enabled ? color::accent : color::disabled);
        circle(xt, cy, 6, enabled ? (active == id || h || focus == id ? color::text : color::dim) : color::disabled, enabled ? color::control : color::pressed);
        number_box(id, number, value, lo, hi, f, enabled, DT_RIGHT, false);
        return value != before;
    }
    bool stepper(std::string_view name, Rect r, std::uint32_t& value, std::uint32_t lo, std::uint32_t hi, std::uint32_t step, Format f,
                 std::string_view d, bool enabled = true) {
        const auto id = hash(name);
        const std::uint32_t before = value;
        const Rect minus{r.x, r.y, 24, r.h}, plus{r.x + r.w - 24, r.y, 24, r.h}, mid{r.x + 26, r.y, r.w - 52, r.h};
        const std::string full = std::string(d) + std::string(number_help);
        if (enabled && hover(r) && in.left_pressed) {
            focus = id;
            focus_claimed = true;
        }
        if (button(std::string(name) + "-", minus, "-", full, enabled && value > lo)) value = value - std::min(step, value - lo);
        if (button(std::string(name) + "+", plus, "+", full, enabled && value < hi)) value = std::min(hi, value + step);
        if (hover(r)) description = full;
        if (enabled && hover(r) && in.wheel) {
            nudge(value, lo, hi, static_cast<long long>(in.wheel) * step);
            in.wheel = 0;
        }
        if (enabled && live() && focus == id && editing != id)
            if (const int steps = arrow_steps()) nudge(value, lo, hi, static_cast<long long>(steps) * fine_step(lo, hi));
        number_box(id, mid, value, lo, hi, f, enabled, DT_CENTER, true);
        return value != before;
    }
    bool checkbox(std::string_view name, Rect r, bool& value, std::string_view label, std::string_view d, bool enabled = true) {
        const auto id = hash(name);
        const bool h = enabled && hover(r);
        if (hover(r)) description = d;
        bool changed = false;
        if (h && in.left_pressed) active = id;
        if (h && in.left_released && active == id) {
            value = !value;
            changed = true;
        }
        const Rect b{r.x, r.y + (r.h - 14) / 2, 14, 14};
        box(b, enabled ? (value ? color::accent : h ? color::hover : color::control) : color::pressed, enabled && value ? color::accent : color::border, 2);
        if (value) {
            const COLORREF tick = enabled ? RGB(255, 255, 255) : color::disabled;
            line(b.x + 3, b.y + 7, b.x + 6, b.y + 10, tick, 2);
            line(b.x + 6, b.y + 10, b.x + 11, b.y + 4, tick, 2);
        }
        text({r.x + 20, r.y, r.w - 20, r.h}, label, enabled ? color::text : color::disabled);
        return changed;
    }

    // the open combo list: input at the start of the frame, drawing at the end
    Rect popup_rect() const {
        const int rows = std::min<int>(static_cast<int>(popup_items.size()), 14);
        Rect r{popup_anchor.x, popup_anchor.y + popup_anchor.h + 2, popup_anchor.w, rows * 24 + 4};
        if (r.y + r.h > canvas_h - 4) r.y = popup_anchor.y - r.h - 2;
        return r;
    }
    void popup_input() {
        blocked = false;
        if (!popup) return;
        blocked = true;
        const Rect r = popup_rect();
        const int rows = std::min<int>(static_cast<int>(popup_items.size()), 14);
        if (in.wheel && r.contains(in.mouse)) {
            popup_scroll = std::clamp(popup_scroll - in.wheel, 0, std::max(0, static_cast<int>(popup_items.size()) - rows));
            in.wheel = 0;
        }
        popup_scroll = std::clamp(popup_scroll, 0, std::max(0, static_cast<int>(popup_items.size()) - rows));
        popup_hover = r.contains(in.mouse) ? popup_scroll + (in.mouse.y - r.y - 2) / 24 : -1;
        if (popup_hover >= static_cast<int>(popup_items.size())) popup_hover = -1;
        const bool escape = std::find(in.keys.begin(), in.keys.end(), static_cast<UINT>(VK_ESCAPE)) != in.keys.end();
        if (in.left_pressed) {
            if (popup_hover >= 0) {
                picked = popup;
                picked_index = popup_hover;
            }
            popup = 0;
            in.left_pressed = false;
        } else if (in.right_pressed || escape) {
            popup = 0;
            in.keys.clear();
        }
    }
    void popup_draw() const {
        if (!popup) return;
        const Rect r = popup_rect();
        box(r, color::control, color::accent);
        const int rows = std::min<int>(static_cast<int>(popup_items.size()), 14);
        for (int i = 0; i < rows; ++i) {
            const int index = popup_scroll + i;
            const Rect row{r.x + 2, r.y + 2 + i * 24, r.w - 4, 24};
            if (index == popup_hover) fill(row, color::accent);
            else if (index == popup_current) fill(row, color::hover);
            text({row.x + 8, row.y, row.w - 16, row.h}, popup_items[static_cast<std::size_t>(index)], color::text);
        }
    }
    void end_frame() {
        if (!in.left_down) active = 0;
        if (in.left_pressed && !focus_claimed) focus = 0;    // a click anywhere else lets go of the selected number
        if (in.left_pressed && editing && !edit_seen) editing = 0; // the typed number's widget is gone (another handler / player)
        focus_claimed = edit_seen = false;
        in.double_click = in.key_shift = false;
        in.left_pressed = in.left_released = in.right_pressed = false;
        in.wheel = 0;
        in.chars.clear();
        in.keys.clear();
    }
};

// ---------------------------------------------------------------------------------------------------------------- app
struct Options {
    std::filesystem::path input_configs;
    std::filesystem::path screenshot;
    int frames = 90;
    int player = 0;
    bool real_devices = true;
    std::optional<ps::Model> virtual_pad;
    bool virtual_bluetooth = false;
    std::string bind;
    // --script "FRAME:ACTION;...": mouse / keyboard input for captures. ACTION = click:X,Y | shiftclick:X,Y | rclick:X,Y |
    // dblclick:X,Y | move:X,Y | wheel:N | key:VK | shiftkey:VK | text:TEXT (X, Y in the 1240 x 812 layout). A click is released
    // on the next frame.
    struct Event {
        int frame = 0;
        std::string action, value;
    };
    std::vector<Event> script;
};

void apply_script(const Options& options, int frame, Input& in) {
    for (const auto& e : options.script) {
        const int x = std::atoi(e.value.c_str());
        const auto comma = e.value.find(',');
        const int y = comma == std::string::npos ? 0 : std::atoi(e.value.c_str() + comma + 1);
        const bool click = e.action == "click" || e.action == "shiftclick" || e.action == "dblclick";
        if (e.frame == frame) {
            if (click || e.action == "rclick" || e.action == "move") in.mouse = {x, y};
            if (click) {
                in.left_down = in.left_pressed = true;
                in.shift = e.action == "shiftclick";
                in.double_click = e.action == "dblclick"; // the second click of a double-click (script the first one a few frames before)
            }
            if (e.action == "rclick") in.right_pressed = true;
            if (e.action == "wheel") in.wheel += std::atoi(e.value.c_str());
            if (e.action == "key" || e.action == "shiftkey") {
                in.keys.push_back(static_cast<UINT>(std::atoi(e.value.c_str())));
                if (e.action == "shiftkey") in.key_shift = true;
            }
            if (e.action == "text") in.chars += wide(e.value);
        } else if (e.frame + 1 == frame && click) {
            in.left_down = false;
            in.left_released = true;
        }
    }
}

constexpr std::array<pad::Handler, 7> editable_handlers{pad::Handler::null, pad::Handler::keyboard, pad::Handler::ds3, pad::Handler::ds4,
                                                        pad::Handler::dualsense, pad::Handler::xinput, pad::Handler::mm};

bool has_rumble(pad::Handler h) { return h == pad::Handler::ds3 || h == pad::Handler::ds4 || h == pad::Handler::dualsense || h == pad::Handler::xinput; }
bool has_rgb(pad::Handler h) { return h == pad::Handler::ds4 || h == pad::Handler::dualsense; }
bool has_player_led(pad::Handler h) { return h == pad::Handler::ds3 || h == pad::Handler::dualsense; }
bool has_battery(pad::Handler h) { return h == pad::Handler::ds3 || h == pad::Handler::ds4 || h == pad::Handler::dualsense; }

std::string number(std::uint32_t v) { return std::to_string(v); }

class App {
public:
    explicit App(const Options& options)
        : options_(options),
          pads_([&] {
              pad::ManagerOptions m;
              m.input_configs = options.input_configs;
              m.real_devices = options.real_devices;
              m.virtual_pad = options.virtual_pad;
              m.virtual_bluetooth = options.virtual_bluetooth;
              static std::ostringstream quiet; // the manager's PAD lines: this window has no console
              m.log = &quiet;
              return m;
          }()),
          editor_(pads_, options.input_configs) {
        editor_.set_player(options.player);
    }

    HWND hwnd = nullptr;
    Ui ui;

    void frame(double seconds) {
        std::array<std::optional<pad::SlotState>, pad::game_slots> slots;
        pads_.poll(slots, seconds); // keeps XInput / the virtual pad fresh; the HID pads are read on the manager's thread
        if (!options_.bind.empty() && frames_ == 10) editor_.start_capture(options_.bind, false);
        ++frames_;
        if (editor_.capturing()) { // the keys belong to the binding (the keyboard handler reads them itself); Esc cancels it
            if (std::find(ui.in.keys.begin(), ui.in.keys.end(), static_cast<UINT>(VK_ESCAPE)) != ui.in.keys.end()) editor_.cancel_capture();
            ui.in.keys.clear();
            ui.in.chars.clear();
        }
        editor_.update(seconds);
        ui.description.clear();
        ui.modal_open = modal_.kind != Modal::Kind::none;
        ui.in_modal = false;
        ui.popup_input();
        ui.fill({0, 0, canvas_w, canvas_h}, color::window);
        draw_tabs();
        draw_top();
        const pad::Handler h = editor_.native_handler();
        const bool on = editor_.current().handler != pad::Handler::null;
        draw_buttons(on);
        draw_preview(h, on);
        draw_lower(h, on);
        draw_footer();
        ui.popup_draw();
        draw_modal();
        ui.end_frame();
        update_title();
    }

    // WM_CLOSE: ask when there are unsaved changes.
    void request_close() { // posted: this can run inside WM_PAINT
        if (!editor_.dirty()) { PostMessageW(hwnd, WM_APP + 1, 0, 0); return; }
        open_unsaved([this] { PostMessageW(hwnd, WM_APP + 1, 0, 0); });
    }
    pad::Editor& editor() { return editor_; }

private:
    struct Modal {
        enum class Kind : std::uint8_t { none, add, remove, unsaved } kind = Kind::none;
        std::wstring text;
        std::string error;
        std::function<void()> then;
    };

    Options options_;
    pad::Manager pads_;
    pad::Editor editor_;
    Modal modal_;
    int frames_ = 0;
    std::wstring shown_title_;

    pad::PadConfig& cfg() { return editor_.current().config; }

    void open_unsaved(std::function<void()> then) {
        modal_ = {};
        modal_.kind = Modal::Kind::unsaved;
        modal_.then = std::move(then);
    }

    void update_title() {
        std::wstring title = L"Gamepad Settings - Skate 3 (" + wide(editor_.profile()) + L")";
        if (editor_.dirty()) title += L" *";
        if (hwnd && title != shown_title_) {
            SetWindowTextW(hwnd, title.c_str());
            shown_title_ = title;
        }
    }

    void draw_tabs() {
        for (int p = 0; p < static_cast<int>(pad::max_players); ++p) {
            const Rect r{12 + p * 100, 8, 96, 30};
            const bool current = editor_.player() == p;
            const std::string name = "Player " + std::to_string(p + 1);
            const bool h = ui.hover(r);
            if (h) ui.description = p < 4 ? "Player " + std::to_string(p + 1) + " is the game's pad " + std::to_string(p + 1) + "."
                                           : "The game has 4 pads: player " + std::to_string(p + 1) + " is saved in the file but not used.";
            if (h && ui.in.left_pressed && !current) editor_.set_player(p);
            ui.box(r, current ? color::panel : h ? color::hover : color::window, current ? color::border : color::window, 5);
            if (current) ui.fill({r.x + 1, r.y + r.h - 3, r.w - 2, 3}, color::accent);
            const auto& player = editor_.draft_player(p);
            ui.text(r, name, current ? color::text : player.handler == pad::Handler::null ? color::disabled : color::dim,
                    DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    void draw_top() {
        auto& player = editor_.current();
        // Handlers
        ui.group({12, 46, 300, 62}, "Handlers");
        std::vector<std::string> handler_items;
        int handler_index = -1;
        for (std::size_t i = 0; i < editable_handlers.size(); ++i) {
            handler_items.emplace_back(pad::handler_name(editable_handlers[i]));
            if (editable_handlers[i] == player.handler) handler_index = static_cast<int>(i);
        }
        std::string handler_shown = std::string(pad::handler_name(player.handler));
        if (!player.unknown_handler.empty()) handler_shown = player.unknown_handler + " (not known here)";
        else if (handler_index < 0) handler_shown += player.handler == pad::Handler::sdl ? " (RPCS3's SDL; drives the pad natively)" : " (not supported)";
        int pick = handler_index;
        if (ui.combo("handler", {22, 72, 196, 26}, handler_items, pick, handler_shown,
                     "The handler that reads this player's pad (RPCS3's names). Changing it keeps the old handler's settings in Saved "
                     "Configurations.") &&
            pick >= 0)
            editor_.set_handler(editable_handlers[static_cast<std::size_t>(pick)]);
        if (ui.button("refresh", {224, 72, 78, 26}, "Refresh", "Look for pads again.")) editor_.refresh();

        // Devices
        ui.group({320, 46, 330, 62}, "Devices");
        const auto devices = editor_.device_choices();
        std::vector<std::string> device_items;
        int device_index = 0;
        for (std::size_t i = 0; i < devices.size(); ++i) {
            const std::string detail = editor_.device_detail(devices[i]);
            device_items.push_back(detail.empty() ? devices[i] : devices[i] + "   (" + detail + ")");
            if (devices[i] == player.device) device_index = static_cast<int>(i);
        }
        const std::string detail = editor_.device_detail(player.device);
        if (ui.combo("device", {330, 72, 310, 26}, device_items, device_index, detail.empty() ? player.device : player.device + "   (" + detail + ")",
                     "Which pad this player reads (RPCS3's device names: the first DualShock 4 is \"DS4 Pad #1\").",
                     player.handler != pad::Handler::null && player.handler != pad::Handler::keyboard && player.handler != pad::Handler::sdl)) {
            player.device = devices[static_cast<std::size_t>(device_index)];
        }

        // Configuration Files
        ui.group({658, 46, 570, 62}, "Configuration Files");
        const auto& profiles = editor_.profiles();
        std::vector<std::string> profile_items;
        int profile_index = 0;
        for (std::size_t i = 0; i < profiles.size(); ++i) {
            const bool title = std::find(pad::skate3_title_ids.begin(), pad::skate3_title_ids.end(), profiles[i]) != pad::skate3_title_ids.end();
            profile_items.push_back(title ? profiles[i] + " (Skate 3 per-game config)" : profiles[i]);
            if (profiles[i] == editor_.profile()) profile_index = static_cast<int>(i);
        }
        std::string shown = profile_index < static_cast<int>(profile_items.size()) ? profile_items[static_cast<std::size_t>(profile_index)] : editor_.profile();
        if (!editor_.file_exists()) shown += "   (not saved yet)";
        if (ui.combo("profile", {668, 72, 330, 26}, profile_items, profile_index, shown,
                     "The config file being edited: a profile in input_configs\\global, or Skate 3's per-game config (BLUS30464 / BLES00760), "
                     "which the game uses first.")) {
            const std::string name = profiles[static_cast<std::size_t>(profile_index)];
            if (editor_.dirty()) open_unsaved([this, name] { editor_.select_profile(name); });
            else editor_.select_profile(name);
        }
        if (ui.button("add", {1006, 72, 108, 26}, "Add New", "Create a new profile in input_configs\\global.")) {
            const auto then = [this] {
                modal_ = {};
                modal_.kind = Modal::Kind::add;
            };
            if (editor_.dirty()) open_unsaved(then);
            else then();
        }
        const bool removable = editor_.profile() != "Default" && !editor_.is_title_config() && editor_.file_exists();
        if (ui.button("remove", {1120, 72, 98, 26}, "Remove", "Delete this profile's file (not Default or a per-game config).", removable)) {
            modal_ = {};
            modal_.kind = Modal::Kind::remove;
        }
    }

    // One mapping button for a cfg_pad key.
    void bind(Rect r, const char* key, Glyph g, bool enabled, const char* what = nullptr) {
        std::string* mapping = pad::binding_member(cfg(), key);
        if (!mapping) return;
        const bool waiting = editor_.capturing() && editor_.capture_key() == key;
        const std::string shown = waiting ? "[ Waiting " + std::to_string(editor_.capture_seconds()) + " ]" : pad::display_binding(*mapping);
        const std::string d = std::string(what ? what : key) + ": " + pad::display_binding(*mapping) +
                              ". Click and press the input(s) on the pad (hold several for a combo); Shift+click adds an alternative; right-click clears.";
        switch (ui.binding(std::string("bind:") + key, r, shown, g, editor_.binding_active(key), waiting, d, enabled)) {
        case 1: editor_.start_capture(key, false); break;
        case 2: editor_.clear_binding(key); break;
        case 3: editor_.start_capture(key, true); break;
        default: break;
        }
    }
    void single(int x, int y, const char* title, const char* key, bool on) {
        ui.group({x, y, 300, 56}, title);
        bind({x + 10, y + 24, 280, 26}, key, Glyph::none, on, title);
    }
    void cross_group(int x, int y, const char* title, std::array<const char*, 4> keys, std::array<Glyph, 4> glyphs, bool on) {
        // keys: up / left / right / down
        ui.group({x, y, 300, 124}, title);
        bind({x + 85, y + 24, 130, 26}, keys[0], glyphs[0], on);
        bind({x + 10, y + 56, 130, 26}, keys[1], glyphs[1], on);
        bind({x + 160, y + 56, 130, 26}, keys[2], glyphs[2], on);
        bind({x + 85, y + 88, 130, 26}, keys[3], glyphs[3], on);
    }

    void draw_buttons(bool on) {
        const std::array<Glyph, 4> arrows{Glyph::up, Glyph::left, Glyph::right, Glyph::down};
        single(12, 116, "L2", "L2", on);
        single(12, 178, "L1", "L1", on);
        cross_group(12, 240, "D-Pad", {"Up", "Left", "Right", "Down"}, arrows, on);
        cross_group(12, 370, "Left Stick", {"Left Stick Up", "Left Stick Left", "Left Stick Right", "Left Stick Down"}, arrows, on);
        single(12, 500, "L3", "L3", on);
        single(928, 116, "R2", "R2", on);
        single(928, 178, "R1", "R1", on);
        cross_group(928, 240, "Face Buttons", {"Triangle", "Square", "Circle", "Cross"}, {Glyph::triangle, Glyph::square, Glyph::circle, Glyph::cross}, on);
        cross_group(928, 370, "Right Stick", {"Right Stick Up", "Right Stick Left", "Right Stick Right", "Right Stick Down"}, arrows, on);
        single(928, 500, "R3", "R3", on);
        for (const auto& [x, title, key] : {std::tuple{320, "Select", "Select"}, std::tuple{522, "PS Button", "PS Button"}, std::tuple{724, "Start", "Start"}}) {
            ui.group({x, 116, 196, 56}, title);
            bind({x + 10, 140, 176, 26}, key, Glyph::none, on, title);
        }
    }

    void stick_view(int cx, int cy, const char* name, std::uint8_t raw_x, std::uint8_t raw_y, std::uint8_t x, std::uint8_t y, std::uint32_t deadzone,
                    std::uint32_t anti, std::uint32_t thumb, bool connected) {
        const int radius = 70;
        ui.circle(cx, cy, radius, color::border, color::pressed);
        if (thumb) {
            const int dz = static_cast<int>(std::lround(radius * std::min(1.0, static_cast<double>(deadzone) / thumb)));
            if (dz > 0) ui.circle(cx, cy, dz, color::zone, color::zone);
            const int adz = static_cast<int>(std::lround(radius * std::min(1.0, static_cast<double>(anti) / thumb)));
            if (adz > 0) ui.circle(cx, cy, adz, color::accent, std::nullopt);
        }
        ui.line(cx - radius, cy, cx + radius, cy, color::border);
        ui.line(cx, cy - radius, cx, cy + radius, color::border);
        if (connected) {
            const auto pos = [&](std::uint8_t v) { return static_cast<int>(std::lround((v - 127.5) / 127.5 * radius)); };
            ui.circle(cx + pos(raw_x), cy + pos(raw_y), 4, color::raw_dot, color::raw_dot);
            ui.circle(cx + pos(x), cy + pos(y), 5, color::accent_hover, color::accent);
        }
        ui.text({cx - 90, cy + radius + 4, 180, 18}, connected ? std::string(name) + "  " + std::to_string(x) + ", " + std::to_string(y) : std::string(name),
                color::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE, ui.small_font);
    }
    void trigger_view(int x, int y, const char* name, std::uint8_t raw, std::uint8_t value, std::uint32_t threshold, std::uint32_t trigger, bool connected) {
        const int h = 140;
        ui.box({x, y, 24, h}, color::pressed, color::border, 3);
        if (connected) {
            const int raw_h = raw * (h - 4) / 255, value_h = value * (h - 4) / 255;
            ui.fill({x + 2, y + h - 2 - raw_h, 9, raw_h}, color::raw_dot);
            ui.fill({x + 13, y + h - 2 - value_h, 9, value_h}, color::accent);
        }
        if (trigger) {
            const int ty = y + h - 2 - static_cast<int>(std::lround((h - 4) * std::min(1.0, static_cast<double>(threshold) / trigger)));
            ui.fill({x - 3, ty, 30, 1}, color::warn);
        }
        ui.text({x - 20, y + h + 4, 64, 18}, name, color::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE, ui.small_font);
    }

    void draw_preview(pad::Handler h, bool on) {
        const Rect g{320, 178, 600, 232};
        ui.group(g, "Stick Preview");
        const auto& live = editor_.live();
        const auto& c = cfg();
        const std::uint32_t thumb = pad::thumb_max(h), trigger = pad::trigger_max(h);
        stick_view(g.x + 110, g.y + 108, "Left", live.raw.lx, live.raw.ly, live.emulated.lx, live.emulated.ly, c.lstickdeadzone, c.lstick_anti_deadzone, thumb,
                   live.connected);
        stick_view(g.x + 490, g.y + 108, "Right", live.raw.rx, live.raw.ry, live.emulated.rx, live.emulated.ry, c.rstickdeadzone, c.rstick_anti_deadzone,
                   thumb, live.connected);
        trigger_view(g.x + 244, g.y + 34, "L2", live.raw[pad::Ps3Button::l2], live.emulated[pad::Ps3Button::l2], c.ltriggerthreshold, trigger, live.connected);
        trigger_view(g.x + 332, g.y + 34, "R2", live.raw[pad::Ps3Button::r2], live.emulated[pad::Ps3Button::r2], c.rtriggerthreshold, trigger, live.connected);
        ui.describe(g, "Grey: the pad's input. Blue: what the game gets after the deadzone (shaded), anti-deadzone (blue ring), multiplier and "
                       "squircling. The yellow line on a trigger is its threshold.");
        std::string line;
        if (!on) line = "This player has no pad (handler Null).";
        else if (!live.connected) line = editor_.current().device + " is not connected.";
        else line = "The game gets: " + game_word(live.game);
        ui.text({g.x + 10, g.y + g.h - 24, g.w - 20, 20}, line, live.connected ? color::text : color::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    static std::string game_word(const pad::XboxPad& p) {
        std::string out;
        const std::pair<std::uint16_t, const char*> names[] = {{pad::xbox::a, "A"}, {pad::xbox::b, "B"}, {pad::xbox::x, "X"}, {pad::xbox::y, "Y"},
                                                               {pad::xbox::left_shoulder, "LB"}, {pad::xbox::right_shoulder, "RB"},
                                                               {pad::xbox::back, "Back"}, {pad::xbox::start, "Start"}, {pad::xbox::guide, "Guide"},
                                                               {pad::xbox::left_thumb, "LS click"}, {pad::xbox::right_thumb, "RS click"},
                                                               {pad::xbox::dpad_up, "Up"}, {pad::xbox::dpad_down, "Down"}, {pad::xbox::dpad_left, "Left"},
                                                               {pad::xbox::dpad_right, "Right"}};
        for (const auto& [bit, name] : names)
            if (p.buttons & bit) out += (out.empty() ? "" : " + ") + std::string(name);
        if (out.empty()) out = "no buttons";
        char t[160];
        std::snprintf(t, sizeof t, ", LT %u, RT %u, left stick %d / %d, right stick %d / %d", p.left_trigger, p.right_trigger, p.left_x, p.left_y, p.right_x, p.right_y);
        return out + t;
    }

    void draw_lower(pad::Handler h, bool on) {
        auto& c = cfg();
        bool touched = false;
        const std::uint32_t thumb = pad::thumb_max(h), trigger = pad::trigger_max(h);
        const bool keyboard = editor_.current().handler == pad::Handler::keyboard;

        // middle: Vibration / LEDs, or the keyboard's Mouse / Stick Interpolation
        if (keyboard) {
            ui.group({320, 416, 296, 140}, "Mouse");
            static const std::vector<std::string> modes{"Relative", "Absolute"};
            int mode = c.mouse_move_mode == "Absolute" ? 1 : 0;
            ui.text({330, 440, 90, 24}, "Movement", color::dim);
            if (ui.combo("mouse mode", {420, 440, 186, 24}, modes, mode, modes[static_cast<std::size_t>(mode)],
                         "Mouse Movement Mode (this port has no mouse input: kept in the file for RPCS3).")) c.mouse_move_mode = modes[static_cast<std::size_t>(mode)];
            ui.text({330, 470, 90, 22}, "Acceleration", color::dim);
            touched |= ui.stepper("accel x", {420, 470, 90, 22}, c.mouse_acceleration_x, 0, 1000, 10, Format::hundredths, "Mouse Acceleration X Axis.");
            touched |= ui.stepper("accel y", {516, 470, 90, 22}, c.mouse_acceleration_y, 0, 1000, 10, Format::hundredths, "Mouse Acceleration Y Axis.");
            ui.text({330, 498, 90, 22}, "Deadzone", color::dim);
            touched |= ui.stepper("mdz x", {420, 498, 90, 22}, c.mouse_deadzone_x, 0, 255, 5, Format::plain, "Mouse Deadzone X Axis.");
            touched |= ui.stepper("mdz y", {516, 498, 90, 22}, c.mouse_deadzone_y, 0, 255, 5, Format::plain, "Mouse Deadzone Y Axis.");
            ui.group({624, 416, 296, 140}, "Stick Interpolation");
            ui.text({634, 444, 90, 22}, "Left", color::dim);
            touched |= ui.stepper("lerp l", {700, 444, 120, 22}, c.l_stick_lerp_factor, 0, 100, 5, Format::hundredths,
                                  "Left Stick Lerp Factor: how fast the keyboard stick moves (1.00 = at once).");
            ui.text({634, 472, 90, 22}, "Right", color::dim);
            touched |= ui.stepper("lerp r", {700, 472, 120, 22}, c.r_stick_lerp_factor, 0, 100, 5, Format::hundredths, "Right Stick Lerp Factor.");
        } else {
            const bool rumble = on && has_rumble(h);
            ui.group({320, 416, 296, 140}, "Vibration");
            ui.text({330, 442, 110, 22}, "Large motor", color::dim);
            touched |= ui.stepper("vib large", {440, 442, 166, 22}, c.multiplier_vibration_motor_large, 0, 200, 5, Format::percent,
                                  "Large Vibration Motor Multiplier.", rumble);
            ui.text({330, 470, 110, 22}, "Small motor", color::dim);
            touched |= ui.stepper("vib small", {440, 470, 166, 22}, c.multiplier_vibration_motor_small, 0, 200, 5, Format::percent,
                                  "Small Vibration Motor Multiplier.", rumble);
            ui.text({330, 498, 110, 22}, "Threshold", color::dim);
            touched |= ui.slider("vib threshold", {440, 498, 166, 22}, c.vibration_threshold, 0, 255, Format::plain,
                                 "Vibration Threshold: a small-motor value at or above it turns the motor on.", rumble, 5);
            touched |= ui.checkbox("vib switch", {330, 526, 270, 22}, c.switch_vibration_motors, "Switch motors", "Switch Vibration Motors.", rumble);

            ui.group({624, 416, 296, 140}, "Battery status and LED");
            const std::string detail = editor_.device_detail(editor_.current().device);
            const auto at = detail.find("battery ");
            const int battery = at == std::string::npos ? -1 : std::atoi(detail.c_str() + at + 8);
            ui.text({634, 440, 60, 20}, "Battery", color::dim);
            ui.box({694, 444, 120, 12}, color::pressed, color::border, 2);
            if (battery >= 0) ui.fill({696, 446, 116 * std::clamp(battery, 0, 100) / 100, 8}, battery < 20 ? color::warn : color::live);
            ui.text({820, 440, 90, 20}, battery >= 0 ? std::to_string(battery) + "%" : has_battery(h) ? "-" : "n/a", color::dim);
            const bool rgb = on && has_rgb(h);
            const char* channels[] = {"R", "G", "B"};
            std::uint32_t* values[] = {&c.color_r, &c.color_g, &c.color_b};
            for (int i = 0; i < 3; ++i) {
                ui.text({634, 462 + i * 22, 20, 20}, channels[i], color::dim);
                touched |= ui.slider(std::string("led ") + channels[i], {652, 462 + i * 22, 200, 20}, *values[i], 0, 255, Format::plain,
                                     "Lightbar colour (Color Value R / G / B).", rgb, 5);
            }
            ui.box({862, 466, 46, 58}, rgb ? RGB(c.color_r, c.color_g, c.color_b) : color::pressed, color::border, 3);
            touched |= ui.checkbox("led battery", {634, 530, 92, 20}, c.led_battery_indicator, "Battery", "Use the lightbar as a battery indicator.", rgb);
            touched |= ui.checkbox("led blink", {728, 530, 82, 20}, c.led_low_battery_blink, "Blink", "Blink the lightbar when the battery is below 20%.", rgb);
            touched |= ui.checkbox("player led", {812, 530, 104, 20}, c.player_led_enabled, "Player LED", "Light the player number LEDs.",
                                   on && has_player_led(h));
        }

        // bottom band 1: the stick and trigger numbers
        const auto pair_group = [&](int i, const char* title) {
            const int x = 12 + i * 244;
            ui.group({x, 562, 236, 74}, title);
            return x;
        };
        int x = pair_group(0, "Analog Stick Deadzones");
        touched |= row_slider(x, 584, "L", "lsdz", c.lstickdeadzone, thumb, "Left Stick Deadzone (in the handler's units, 0.." + number(thumb) + ").", on);
        touched |= row_slider(x, 608, "R", "rsdz", c.rstickdeadzone, thumb, "Right Stick Deadzone.", on);
        x = pair_group(1, "Analog Stick Anti-Deadzones");
        touched |= row_slider(x, 584, "L", "lsadz", c.lstick_anti_deadzone, thumb, "Left Stick Anti-Deadzone: the smallest push the game sees.", on);
        touched |= row_slider(x, 608, "R", "rsadz", c.rstick_anti_deadzone, thumb, "Right Stick Anti-Deadzone.", on);
        x = pair_group(2, "Trigger Thresholds");
        touched |= row_slider(x, 584, "L", "ltt", c.ltriggerthreshold, trigger, "Left Trigger Threshold (0.." + number(trigger) + ").", on);
        touched |= row_slider(x, 608, "R", "rtt", c.rtriggerthreshold, trigger, "Right Trigger Threshold.", on);
        x = pair_group(3, "Stick Multipliers");
        ui.text({x + 10, 584, 16, 22}, "L", color::dim);
        touched |= ui.stepper("lmul", {x + 28, 584, 198, 22}, c.lstickmultiplier, 0, 200, 5, Format::hundredths,
                              "Left Stick Multiplier (applied while the Analog Limiter is active).", on);
        ui.text({x + 10, 608, 16, 22}, "R", color::dim);
        touched |= ui.stepper("rmul", {x + 28, 608, 198, 22}, c.rstickmultiplier, 0, 200, 5, Format::hundredths, "Right Stick Multiplier.", on);
        x = pair_group(4, "Squircle Values");
        ui.text({x + 10, 584, 16, 22}, "L", color::dim);
        touched |= ui.stepper("lsq", {x + 28, 584, 198, 22}, c.lpadsquircling, 0, 20000, 500, Format::plain,
                              "Left Pad Squircling Factor: lets the stick reach the corners of its square range (0 = off, RPCS3's default 4000).", on);
        ui.text({x + 10, 608, 16, 22}, "R", color::dim);
        touched |= ui.stepper("rsq", {x + 28, 608, 198, 22}, c.rpadsquircling, 0, 20000, 500, Format::plain, "Right Pad Squircling Factor.", on);

        // bottom band 2: analog limiter, pressure
        ui.group({12, 642, 236, 74}, "Analog Limiter");
        bind({22, 666, 140, 26}, "Analog Limiter Button", Glyph::none, on, "Analog Limiter");
        touched |= ui.checkbox("limiter toggle", {170, 668, 70, 22}, c.analog_limiter_toggle_mode, "Toggle",
                               "Analog Limiter Toggle Mode: press once to turn it on, again to turn it off.", on);
        ui.group({256, 642, 480, 74}, "Pressure Sensitivity Mode");
        bind({266, 666, 140, 26}, "Pressure Intensity Button", Glyph::none, on, "Pressure Intensity");
        touched |= ui.stepper("pressure", {414, 668, 110, 22}, c.pressure_intensity, 0, 100, 5, Format::percent,
                              "Pressure Intensity Percent: how hard the face buttons press while the button is held.", on);
        touched |= ui.checkbox("pressure toggle", {532, 668, 80, 22}, c.pressure_intensity_toggle_mode, "Toggle", "Pressure Intensity Toggle Mode.", on);
        ui.group({744, 642, 236, 74}, "Pressure Sensitivity Deadzone");
        touched |= row_slider(744, 668, "", "pdz", c.pressure_intensity_deadzone, 255, "Pressure Intensity Deadzone (0..255).", on);
        ui.group({988, 642, 240, 74}, "Game");
        const int p = editor_.player();
        ui.text({998, 664, 220, 20}, p < 4 ? "Player " + std::to_string(p + 1) + " = the game's pad " + std::to_string(p + 1) : "Not used (the game has 4 pads)",
                p < 4 ? color::text : color::warn);
        ui.text({998, 686, 220, 20}, "Save, and a running game picks it up.", color::dim, DT_LEFT | DT_VCENTER | DT_SINGLELINE, ui.small_font);
        (void)touched;
    }

    bool row_slider(int x, int y, const char* label, const char* id, std::uint32_t& value, std::uint32_t max, const std::string& d, bool on) {
        if (*label) ui.text({x + 10, y, 16, 22}, label, color::dim);
        const int left = *label ? 28 : 10;
        return ui.slider(id, {x + left, y, 236 - left - 10, 22}, value, 0, std::max<std::uint32_t>(max, 1), Format::plain, d, on,
                         std::max<std::uint32_t>(1, max / 100));
    }

    void draw_footer() {
        const std::string& status = editor_.status;
        std::string first = !ui.description.empty() ? ui.description : status;
        ui.box({12, 722, 1216, 44}, color::panel, color::border, 4);
        ui.text({22, 724, 1196, 20}, first, editor_.capturing() ? color::warn : color::text);
        ui.text({22, 744, 1196, 20}, editor_.game_status() + "  Files: " + options_.input_configs.string(), color::dim,
                DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS, ui.small_font);
        if (ui.button("defaults", {12, 774, 150, 30}, "Restore Defaults", "Put this player's settings back to the handler's defaults (the device stays).",
                      editor_.current().handler != pad::Handler::null))
            editor_.restore_defaults();
        if (ui.button("revert", {170, 774, 110, 30}, "Revert", "Throw away the changes since the last save.", editor_.dirty())) editor_.revert();
        if (ui.button("save", {1000, 774, 110, 30}, "Save", "Write the RPCS3 config file (the game reloads it within 2 seconds).", true, true)) editor_.save();
        if (ui.button("close", {1118, 774, 110, 30}, "Close", "Close (asks first when there are unsaved changes).")) request_close();
    }

    void draw_modal() {
        if (modal_.kind == Modal::Kind::none) return;
        ui.in_modal = true;
        // dim everything behind
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 160, 0};
        HDC shade = CreateCompatibleDC(ui.dc);
        HBITMAP one = CreateCompatibleBitmap(ui.dc, 1, 1);
        HGDIOBJ old = SelectObject(shade, one);
        SetPixel(shade, 0, 0, RGB(0, 0, 0));
        AlphaBlend(ui.dc, 0, 0, ui.px(canvas_w), ui.px(canvas_h), shade, 0, 0, 1, 1, blend);
        SelectObject(shade, old);
        DeleteObject(one);
        DeleteDC(shade);

        const Rect r{canvas_w / 2 - 240, canvas_h / 2 - 90, 480, 180};
        ui.box(r, color::panel, color::accent, 6);
        const bool enter = std::find(ui.in.keys.begin(), ui.in.keys.end(), static_cast<UINT>(VK_RETURN)) != ui.in.keys.end();
        const bool escape = std::find(ui.in.keys.begin(), ui.in.keys.end(), static_cast<UINT>(VK_ESCAPE)) != ui.in.keys.end();
        const auto close = [&] { modal_ = {}; };
        switch (modal_.kind) {
        case Modal::Kind::add: {
            ui.text({r.x + 20, r.y + 14, r.w - 40, 22}, "New profile", color::text, DT_LEFT | DT_VCENTER | DT_SINGLELINE, ui.bold);
            ui.text({r.x + 20, r.y + 38, r.w - 40, 20}, "Name (saved as input_configs\\global\\<name>.yml):", color::dim);
            for (const wchar_t ch : ui.in.chars) {
                if (ch == L'\b') { if (!modal_.text.empty()) modal_.text.pop_back(); }
                else if (ch >= 32 && modal_.text.size() < 48) modal_.text.push_back(ch);
            }
            const Rect field{r.x + 20, r.y + 62, r.w - 40, 28};
            ui.box(field, color::pressed, color::accent, 3);
            const bool caret = (GetTickCount64() / 500) % 2 == 0;
            ui.text(field.inset(6), narrow(modal_.text) + (caret ? "|" : ""), color::text);
            if (!modal_.error.empty()) ui.text({r.x + 20, r.y + 94, r.w - 40, 20}, modal_.error, color::warn);
            const bool ok = ui.button("modal ok", {r.x + r.w - 236, r.y + r.h - 46, 104, 30}, "Add", "", true, true) || enter;
            if (ui.button("modal cancel", {r.x + r.w - 124, r.y + r.h - 46, 104, 30}, "Cancel", "") || escape) close();
            else if (ok) {
                std::string error;
                if (editor_.add_profile(narrow(modal_.text), &error)) close();
                else modal_.error = error;
            }
            break;
        }
        case Modal::Kind::remove: {
            ui.text({r.x + 20, r.y + 14, r.w - 40, 22}, "Remove profile", color::text, DT_LEFT | DT_VCENTER | DT_SINGLELINE, ui.bold);
            ui.text({r.x + 20, r.y + 44, r.w - 40, 44}, "Delete \"" + editor_.profile() + "\" (" + editor_.file().filename().string() + ")? This can't be undone.",
                    color::text, DT_LEFT | DT_WORDBREAK);
            if (ui.button("modal ok", {r.x + r.w - 236, r.y + r.h - 46, 104, 30}, "Remove", "", true, true) || enter) {
                editor_.remove_profile();
                close();
            } else if (ui.button("modal cancel", {r.x + r.w - 124, r.y + r.h - 46, 104, 30}, "Cancel", "") || escape) {
                close();
            }
            break;
        }
        case Modal::Kind::unsaved: {
            ui.text({r.x + 20, r.y + 14, r.w - 40, 22}, "Unsaved changes", color::text, DT_LEFT | DT_VCENTER | DT_SINGLELINE, ui.bold);
            ui.text({r.x + 20, r.y + 44, r.w - 40, 44}, "Save the changes to \"" + editor_.profile() + "\" first?", color::text, DT_LEFT | DT_WORDBREAK);
            auto then = modal_.then;
            if (ui.button("modal save", {r.x + r.w - 348, r.y + r.h - 46, 104, 30}, "Save", "", true, true) || enter) {
                close();
                if (editor_.save() && then) then();
            } else if (ui.button("modal discard", {r.x + r.w - 236, r.y + r.h - 46, 104, 30}, "Don't Save", "")) {
                close();
                editor_.revert();
                if (then) then();
            } else if (ui.button("modal cancel", {r.x + r.w - 124, r.y + r.h - 46, 104, 30}, "Cancel", "") || escape) {
                close();
            }
            break;
        }
        case Modal::Kind::none: break;
        }
        ui.in_modal = false;
    }
};

// ---------------------------------------------------------------------------------------------------------------- window
App* g_app = nullptr;
HBITMAP g_back = nullptr;
HDC g_back_dc = nullptr;
SIZE g_back_size{};
std::chrono::steady_clock::time_point g_last_frame = std::chrono::steady_clock::now();

void render(HWND hwnd, HDC target) {
    RECT client{};
    GetClientRect(hwnd, &client);
    const SIZE size{client.right, client.bottom};
    if (!g_back_dc || size.cx != g_back_size.cx || size.cy != g_back_size.cy) {
        if (g_back) DeleteObject(g_back);
        if (!g_back_dc) g_back_dc = CreateCompatibleDC(target);
        g_back = CreateCompatibleBitmap(target, std::max<LONG>(1, size.cx), std::max<LONG>(1, size.cy));
        SelectObject(g_back_dc, g_back);
        g_back_size = size;
    }
    const auto now = std::chrono::steady_clock::now();
    const double seconds = std::clamp(std::chrono::duration<double>(now - g_last_frame).count(), 0.0, 0.1);
    g_last_frame = now;
    g_app->ui.dc = g_back_dc;
    g_app->frame(seconds);
    BitBlt(target, 0, 0, size.cx, size.cy, g_back_dc, 0, 0, SRCCOPY);
}

float fit_scale(HWND hwnd, UINT dpi) {
    // The DPI's scale, smaller when the window would not fit the monitor's work area.
    float scale = static_cast<float>(dpi) / 96.0f;
    MONITORINFO info{sizeof(info)};
    if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &info)) {
        const float w = static_cast<float>(info.rcWork.right - info.rcWork.left) * 0.96f, h = static_cast<float>(info.rcWork.bottom - info.rcWork.top) * 0.92f;
        scale = std::min({scale, w / canvas_w, h / canvas_h});
    }
    return std::max(scale, 0.5f);
}

void size_window(HWND hwnd, bool center) {
    const UINT dpi = GetDpiForWindow(hwnd);
    g_app->ui.scale = fit_scale(hwnd, dpi);
    g_app->ui.make_fonts();
    RECT r{0, 0, g_app->ui.px(canvas_w), g_app->ui.px(canvas_h)};
    const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE));
    AdjustWindowRectExForDpi(&r, style, FALSE, 0, dpi);
    int x = 0, y = 0;
    UINT flags = SWP_NOZORDER | SWP_NOACTIVATE;
    if (center) {
        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &info);
        x = info.rcWork.left + (info.rcWork.right - info.rcWork.left - (r.right - r.left)) / 2;
        y = info.rcWork.top + (info.rcWork.bottom - info.rcWork.top - (r.bottom - r.top)) / 2;
    } else {
        flags |= SWP_NOMOVE;
    }
    SetWindowPos(hwnd, nullptr, x, y, r.right - r.left, r.bottom - r.top, flags);
}

POINT logical(LPARAM lp) {
    const float s = g_app->ui.scale;
    return {static_cast<LONG>(std::lround(GET_X_LPARAM(lp) / s)), static_cast<LONG>(std::lround(GET_Y_LPARAM(lp) / s))};
}

LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (!g_app) return DefWindowProcW(hwnd, msg, wp, lp);
    auto& in = g_app->ui.in;
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        render(hwnd, dc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_TIMER: InvalidateRect(hwnd, nullptr, FALSE); return 0;
    case WM_MOUSEMOVE: {
        in.mouse = logical(lp);
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&track);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_MOUSELEAVE: if (!in.left_down) in.mouse = {-1000, -1000}; return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        in.mouse = logical(lp);
        in.left_down = in.left_pressed = true;
        if (msg == WM_LBUTTONDBLCLK) in.double_click = true;
        in.shift = (wp & MK_SHIFT) != 0;
        SetCapture(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_LBUTTONUP:
        in.mouse = logical(lp);
        in.left_down = false;
        in.left_released = true;
        in.shift = (wp & MK_SHIFT) != 0;
        ReleaseCapture();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_RBUTTONDOWN:
        in.mouse = logical(lp);
        in.right_pressed = true;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_MOUSEWHEEL: in.wheel += GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA; InvalidateRect(hwnd, nullptr, FALSE); return 0;
    case WM_KEYDOWN:
        in.keys.push_back(static_cast<UINT>(wp));
        if (GetKeyState(VK_SHIFT) < 0) in.key_shift = true;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_CHAR: in.chars.push_back(static_cast<wchar_t>(wp)); return 0;
    case WM_DPICHANGED: {
        g_app->ui.scale = fit_scale(hwnd, HIWORD(wp));
        g_app->ui.make_fonts();
        const RECT* suggested = reinterpret_cast<const RECT*>(lp);
        RECT r{0, 0, g_app->ui.px(canvas_w), g_app->ui.px(canvas_h)};
        AdjustWindowRectExForDpi(&r, static_cast<DWORD>(GetWindowLongPtrW(hwnd, GWL_STYLE)), FALSE, 0, HIWORD(wp));
        SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_CLOSE: g_app->request_close(); return 0;
    case WM_APP + 1: DestroyWindow(hwnd); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    default: return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

bool save_png(const std::filesystem::path& path, HBITMAP bitmap) {
    IWICImagingFactory* factory = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) return false;
    IWICBitmap* source = nullptr;
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    bool ok = SUCCEEDED(factory->CreateBitmapFromHBITMAP(bitmap, nullptr, WICBitmapIgnoreAlpha, &source)) && SUCCEEDED(factory->CreateStream(&stream)) &&
              SUCCEEDED(stream->InitializeFromFilename(path.wstring().c_str(), GENERIC_WRITE)) &&
              SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) && SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache)) &&
              SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr));
    if (ok) {
        UINT w = 0, h = 0;
        source->GetSize(&w, &h);
        WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
        ok = SUCCEEDED(frame->SetSize(w, h)) && SUCCEEDED(frame->SetPixelFormat(&format)) && SUCCEEDED(frame->WriteSource(source, nullptr)) &&
             SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
    }
    for (IUnknown* p : std::initializer_list<IUnknown*>{frame, encoder, stream, source, factory})
        if (p) p->Release();
    return ok;
}

std::filesystem::path exe_dir() {
    std::wstring path(32768, L'\0');
    const DWORD n = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    path.resize(n);
    return std::filesystem::path(path).parent_path();
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Options options;
    options.input_configs = exe_dir() / "input_configs";
    for (int i = 1; i < __argc; ++i) {
        const std::wstring arg = __wargv[i];
        const auto next = [&]() -> std::wstring { return i + 1 < __argc ? __wargv[++i] : std::wstring(); };
        if (arg == L"--input-configs") options.input_configs = next();
        else if (arg == L"--screenshot") options.screenshot = next();
        else if (arg == L"--frames") options.frames = std::max(1, _wtoi(next().c_str()));
        else if (arg == L"--player") options.player = std::clamp(_wtoi(next().c_str()) - 1, 0, 6);
        else if (arg == L"--no-devices") options.real_devices = false;
        else if (arg == L"--bind") options.bind = narrow(next());
        else if (arg == L"--script") {
            const std::string script = narrow(next());
            std::size_t start = 0;
            while (start < script.size()) {
                const std::size_t end = std::min(script.find(';', start), script.size());
                const std::string item = script.substr(start, end - start);
                const auto a = item.find(':'), b = a == std::string::npos ? a : item.find(':', a + 1);
                if (a != std::string::npos)
                    options.script.push_back({std::atoi(item.c_str()), item.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1),
                                              b == std::string::npos ? std::string() : item.substr(b + 1)});
                start = end + 1;
            }
        }
        else if (arg == L"--virtual-pad") {
            std::wstring model = next();
            if (model.size() > 3 && model.ends_with(L":bt")) { options.virtual_bluetooth = true; model.resize(model.size() - 3); }
            if (model == L"ds4") options.virtual_pad = ps::Model::ds4;
            else if (model == L"dualsense") options.virtual_pad = ps::Model::dualsense;
            else if (model == L"ds3") options.virtual_pad = ps::Model::ds3;
        }
    }
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    App app(options);
    g_app = &app;

    WNDCLASSEXW wc{sizeof(wc)};
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = window_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.lpszClassName = L"Skate3ControllerConfig";
    RegisterClassExW(&wc);
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Gamepad Settings - Skate 3", style, CW_USEDEFAULT, CW_USEDEFAULT, 800, 600, nullptr, nullptr, instance, nullptr);
    if (!hwnd) return 1;
    app.hwnd = hwnd;
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));

    if (!options.screenshot.empty()) {
        // A capture for tests: never shown; 96 dpi; the frames run at 60 Hz so the pads are found and the virtual pad moves.
        app.ui.scale = 1.0f;
        app.ui.make_fonts();
        HDC screen = GetDC(nullptr);
        HDC dc = CreateCompatibleDC(screen);
        HBITMAP bitmap = CreateCompatibleBitmap(screen, canvas_w, canvas_h);
        ReleaseDC(nullptr, screen);
        SelectObject(dc, bitmap);
        app.ui.dc = dc;
        for (int f = 0; f < options.frames; ++f) {
            apply_script(options, f, app.ui.in);
            app.frame(1.0 / 60.0);
            Sleep(16);
        }
        const bool ok = save_png(options.screenshot, bitmap);
        DeleteDC(dc);
        DeleteObject(bitmap);
        g_app = nullptr;
        DestroyWindow(hwnd);
        CoUninitialize();
        return ok ? 0 : 2;
    }

    size_window(hwnd, true);
    ShowWindow(hwnd, show);
    SetTimer(hwnd, 1, 16, nullptr);
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    g_app = nullptr;
    if (g_back) DeleteObject(g_back);
    if (g_back_dc) DeleteDC(g_back_dc);
    CoUninitialize();
    return 0;
}
