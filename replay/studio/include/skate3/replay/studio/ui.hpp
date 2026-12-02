// SPDX-License-Identifier: GPL-3.0-only
// ==== replay studio ==== A small immediate-mode drawing kit for the reworked Replay Editor (HOST, Community Edition): rectangles,
// lines, diamonds and text (the front end's own bitmap font, "Futura Std Medium") as the UI triangles the renderer draws over the
// frame, in UI units (720 high, the drawn image's width at that scale: assets::apt_screen()), with clipping for scrolling panels.
#pragma once

#include "skate3/assets/apt_renderer.hpp"
#include "skate3/render/ui.hpp"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::replay::studio::ui {

using Colour = std::array<float, 4>;
inline Colour with_alpha(Colour c, float a) { c[3] *= a; return c; }
inline Colour mix(Colour a, Colour b, float t) {
    return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t, a[3] + (b[3] - a[3]) * t};
}

struct Rect {
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    bool contains(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
    bool contains(const std::optional<std::array<float, 2>>& p) const { return p && contains((*p)[0], (*p)[1]); }
    Rect inset(float d) const { return {x + d, y + d, w - 2.f * d, h - 2.f * d}; }
    Rect inset(float dx, float dy) const { return {x + dx, y + dy, w - 2.f * dx, h - 2.f * dy}; }
    // A strip cut off one side (the rest stays in `this`).
    Rect take_top(float height) { Rect r{x, y, w, height}; y += height; h -= height; return r; }
    Rect take_bottom(float height) { Rect r{x, y + h - height, w, height}; h -= height; return r; }
    Rect take_left(float width) { Rect r{x, y, width, h}; x += width; w -= width; return r; }
    Rect take_right(float width) { Rect r{x + w - width, y, width, h}; w -= width; return r; }
};
Rect intersect(const Rect&, const Rect&);

enum class Align { left, centre, right };

class Canvas {
public:
    // Starts a frame: the stage's width in UI units and the font (nullptr: no text is drawn).
    void begin(float width, const assets::AptFontBinding* font);
    float width() const { return width_; }
    float height() const { return 720.f; }

    void rect(const Rect&, Colour);
    void frame(const Rect&, Colour, float thickness = 1.f); // an outline inside the rectangle
    void line(float x0, float y0, float x1, float y1, Colour, float thickness = 1.f); // any direction (clipped by its bounds)
    void diamond(float cx, float cy, float radius, Colour);
    void triangle(float x0, float y0, float x1, float y1, float x2, float y2, Colour);
    // Text whose top is at `top`, `size` = its line height; returns its width. Clipped like everything else.
    float text(std::string_view, float x, float top, float size, Colour, Align = Align::left);
    float measure(std::string_view, float size) const;
    // Text cut short with "..." to fit `max_width`.
    float text_fit(std::string_view, float x, float top, float size, float max_width, Colour, Align = Align::left);

    void push_clip(const Rect&);
    void pop_clip();
    // Everything drawn from here on at this opacity (the panels fade while the camera is flown, so the whole frame shows).
    void set_opacity(float a) { opacity_ = a; }

    const std::vector<render::UiVertex>& vertices() const { return vertices_; }
    // The frame's triangles appended to the host's UI lists (one batch).
    void emit(std::vector<render::UiVertex>&, std::vector<render::UiBatch>&) const;

private:
    void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, Colour, std::uint32_t texture);
    void vertex(float x, float y, float u, float v, Colour, std::uint32_t texture);
    float width_ = 1280.f;
    const assets::AptFontBinding* font_ = nullptr;
    std::vector<render::UiVertex> vertices_;
    std::vector<Rect> clips_;
    float opacity_ = 1.f;
};

// One frame of the mouse and keyboard, in UI units.
struct Input {
    std::optional<std::array<float, 2>> pointer;
    bool left = false, middle = false, right = false;                    // held
    bool left_pressed = false, left_released = false, double_click = false;
    bool right_pressed = false, right_released = false, middle_pressed = false, middle_released = false;
    float wheel = 0.f, look_dx = 0.f, look_dy = 0.f;
    bool ctrl = false, shift = false, alt = false;
    std::array<bool, 256> down{}, pressed{};                              // virtual keys: held, went down this frame
    bool key(int vk) const { return vk >= 0 && vk < 256 && down[static_cast<std::size_t>(vk)]; }
    bool hit(int vk) const { return vk >= 0 && vk < 256 && pressed[static_cast<std::size_t>(vk)]; }
    float x() const { return pointer ? (*pointer)[0] : -1e6f; }
    float y() const { return pointer ? (*pointer)[1] : -1e6f; }
};

} // namespace skate3::replay::studio::ui
