// SPDX-License-Identifier: GPL-3.0-only
// ==== replay studio ==== ui.hpp. HOST (Community Edition).
#include "skate3/replay/studio/ui.hpp"

#include <algorithm>
#include <cmath>

namespace skate3::replay::studio::ui {

namespace {
constexpr std::uint32_t kWhite = 0xFFFFFFFFu; // the renderer's white UI texture (a flat colour)
}

Rect intersect(const Rect& a, const Rect& b) {
    const float x0 = std::max(a.x, b.x), y0 = std::max(a.y, b.y), x1 = std::min(a.right(), b.right()), y1 = std::min(a.bottom(), b.bottom());
    return {x0, y0, std::max(0.f, x1 - x0), std::max(0.f, y1 - y0)};
}

void Canvas::begin(float width, const assets::AptFontBinding* font) {
    width_ = width > 0.f ? width : 1280.f;
    font_ = font;
    vertices_.clear();
    clips_.clear();
    opacity_ = 1.f;
}

void Canvas::vertex(float x, float y, float u, float v, Colour c, std::uint32_t texture) {
    render::UiVertex out;
    out.position[0] = 2.f * x / width_ - 1.f;
    out.position[1] = 2.f * y / 720.f - 1.f;
    out.uv[0] = u;
    out.uv[1] = v;
    // faded panels: colour scaled with the opacity too (no milky veil over a bright frame, whichever way the UI blends)
    out.colour[0] = c[0] * opacity_; out.colour[1] = c[1] * opacity_; out.colour[2] = c[2] * opacity_; out.colour[3] = c[3] * opacity_;
    out.texture = texture;
    vertices_.push_back(out);
}

// An axis-aligned quad, cut to the clip rectangle (its texture coordinates cut with it).
void Canvas::quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, Colour c, std::uint32_t texture) {
    if (c[3] <= 0.f) return;
    if (!clips_.empty()) {
        const Rect& k = clips_.back();
        const float cx0 = std::max(x0, k.x), cy0 = std::max(y0, k.y), cx1 = std::min(x1, k.right()), cy1 = std::min(y1, k.bottom());
        if (cx0 >= cx1 || cy0 >= cy1) return;
        const float du = (u1 - u0) / std::max(x1 - x0, 1e-6f), dv = (v1 - v0) / std::max(y1 - y0, 1e-6f);
        u0 += (cx0 - x0) * du; u1 -= (x1 - cx1) * du;
        v0 += (cy0 - y0) * dv; v1 -= (y1 - cy1) * dv;
        x0 = cx0; y0 = cy0; x1 = cx1; y1 = cy1;
    }
    if (x0 >= x1 || y0 >= y1) return;
    vertex(x0, y0, u0, v0, c, texture);
    vertex(x1, y0, u1, v0, c, texture);
    vertex(x1, y1, u1, v1, c, texture);
    vertex(x0, y0, u0, v0, c, texture);
    vertex(x1, y1, u1, v1, c, texture);
    vertex(x0, y1, u0, v1, c, texture);
}

void Canvas::rect(const Rect& r, Colour c) { quad(r.x, r.y, r.right(), r.bottom(), 0.f, 0.f, 1.f, 1.f, c, kWhite); }

void Canvas::frame(const Rect& r, Colour c, float t) {
    rect({r.x, r.y, r.w, t}, c);
    rect({r.x, r.bottom() - t, r.w, t}, c);
    rect({r.x, r.y + t, t, r.h - 2.f * t}, c);
    rect({r.right() - t, r.y + t, t, r.h - 2.f * t}, c);
}

void Canvas::triangle(float x0, float y0, float x1, float y1, float x2, float y2, Colour c) {
    if (c[3] <= 0.f) return;
    if (!clips_.empty()) { // whole triangles only: dropped when any corner is outside the clip (they are small markers)
        const Rect& k = clips_.back();
        for (const auto& [x, y] : {std::pair{x0, y0}, std::pair{x1, y1}, std::pair{x2, y2}})
            if (x < k.x - .5f || x > k.right() + .5f || y < k.y - .5f || y > k.bottom() + .5f) return;
    }
    vertex(x0, y0, 0.f, 0.f, c, kWhite);
    vertex(x1, y1, 0.f, 0.f, c, kWhite);
    vertex(x2, y2, 0.f, 0.f, c, kWhite);
}

void Canvas::diamond(float cx, float cy, float r, Colour c) {
    triangle(cx, cy - r, cx + r, cy, cx, cy + r, c);
    triangle(cx, cy - r, cx, cy + r, cx - r, cy, c);
}

void Canvas::line(float x0, float y0, float x1, float y1, Colour c, float t) {
    if (std::abs(y1 - y0) < 1e-4f) { rect({std::min(x0, x1), y0 - t * .5f, std::abs(x1 - x0), t}, c); return; }
    if (std::abs(x1 - x0) < 1e-4f) { rect({x0 - t * .5f, std::min(y0, y1), t, std::abs(y1 - y0)}, c); return; }
    const float dx = x1 - x0, dy = y1 - y0, len = std::sqrt(dx * dx + dy * dy);
    const float nx = -dy / len * t * .5f, ny = dx / len * t * .5f;
    if (!clips_.empty()) {
        const Rect& k = clips_.back();
        if (std::max(x0, x1) < k.x || std::min(x0, x1) > k.right() || std::max(y0, y1) < k.y || std::min(y0, y1) > k.bottom()) return;
        // a slanted segment partly outside: cut it to the clip's x range (curves are drawn as many short pieces inside a lane)
        const auto cut = [&](float& ax, float& ay, float bx, float by) {
            if (ax < k.x) { ay += (by - ay) * (k.x - ax) / (bx - ax); ax = k.x; }
            if (ax > k.right()) { ay += (by - ay) * (k.right() - ax) / (bx - ax); ax = k.right(); }
        };
        cut(x0, y0, x1, y1);
        cut(x1, y1, x0, y0);
    }
    vertex(x0 + nx, y0 + ny, 0.f, 0.f, c, kWhite);
    vertex(x1 + nx, y1 + ny, 0.f, 0.f, c, kWhite);
    vertex(x1 - nx, y1 - ny, 0.f, 0.f, c, kWhite);
    vertex(x0 + nx, y0 + ny, 0.f, 0.f, c, kWhite);
    vertex(x1 - nx, y1 - ny, 0.f, 0.f, c, kWhite);
    vertex(x0 - nx, y0 - ny, 0.f, 0.f, c, kWhite);
}

float Canvas::measure(std::string_view s, float size) const {
    if (!font_) return static_cast<float>(s.size()) * size * .5f;
    const auto& m = font_->metrics;
    const float scale = size / std::max(1.f, m.line_height);
    float w = 0.f;
    for (const unsigned char ch : s)
        if (const auto* g = m.mapped_glyph(ch)) w += g->advance * scale;
    return w;
}

float Canvas::text(std::string_view s, float x, float top, float size, Colour c, Align align) {
    const float w = measure(s, size);
    if (!font_ || !font_->atlas.width || !font_->atlas.height) return w;
    if (align == Align::centre) x -= w * .5f;
    else if (align == Align::right) x -= w;
    const auto& m = font_->metrics;
    const auto& atlas = font_->atlas;
    const float scale = size / std::max(1.f, m.line_height);
    const float baseline = top + m.ascent * scale;
    float pen = x;
    for (const unsigned char ch : s) {
        const auto* g = m.mapped_glyph(ch);
        if (!g) continue;
        if (g->width > 0.f && g->height > 0.f) {
            const float gx = pen + g->x_offset * scale, gy = baseline + g->y_offset * scale;
            quad(gx, gy, gx + g->width * scale, gy + g->height * scale, g->u / atlas.width, g->v / atlas.height, (g->u + g->width) / atlas.width,
                 (g->v + g->height) / atlas.height, c, atlas.slot);
        }
        pen += g->advance * scale;
    }
    return w;
}

float Canvas::text_fit(std::string_view s, float x, float top, float size, float max_width, Colour c, Align align) {
    if (measure(s, size) <= max_width) return text(s, x, top, size, c, align);
    std::string cut(s);
    while (!cut.empty() && measure(cut + "...", size) > max_width) cut.pop_back();
    return text(cut + "...", x, top, size, c, align);
}

void Canvas::push_clip(const Rect& r) { clips_.push_back(clips_.empty() ? r : intersect(clips_.back(), r)); }
void Canvas::pop_clip() { if (!clips_.empty()) clips_.pop_back(); }

void Canvas::emit(std::vector<render::UiVertex>& v, std::vector<render::UiBatch>& b) const {
    if (vertices_.empty()) return;
    const auto first = static_cast<std::uint32_t>(v.size());
    v.insert(v.end(), vertices_.begin(), vertices_.end());
    b.push_back({first, static_cast<std::uint32_t>(vertices_.size()), false});
}

} // namespace skate3::replay::studio::ui
