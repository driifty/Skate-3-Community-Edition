#pragma once
// ==== missions ==== the follow-the-leader trail (Leader.AddFollowIndicator + Challenge.TurnOnFollowTheLeaderTrail):
// Sk8::VisualIndicator::DynamicIndicator. research/FTL_LEADER.md "Follow trail ribbon".
//
// RECOVERED (TU3 AddPoint 827B24F8): a point is added when its squared distance from the newest point exceeds
// 0.0625 (0x822F8B44); at most 71 points, the oldest dropped; a squared jump above 5.0 (0x821F1790) resets the trail.
// RECOVERED (Render 827B2BA8): (points - 3) segments of min(visualindicators +96, 10) samples, two vertices each.
// RECOVERED (Update 827B2720): the cross-section width is (visualindicators +60 + +64) * 0.5 (0x8209975C) = 0.175 m for
// `smallarrow`, the second edge offset from the first along a camera-derived vector; the ribbon_indicator Offset
// (0, 1, 0) lifts it. RECOVERED (visualindicator_defaultPS): rgb = sqrt(tex^2 * tint * m_params.y), a = tex.a * tint.a.
// INFERRED: Catmull-Rom between the points, the edges centred on the curve, facing the camera; the ribbon_spline_colour
// pair drawn as the background (alpha) then the colour band (additive, its black edges add nothing); m_params.y =
// visualindicators +92 (0.7, stored beside +68 in Update). HOST: board-level zero offset and oldest-to-newest alpha ramp
// are visual corrections guided by the user's retail screenshots; native PointNegGraphData4 fade/lifetime remains unresolved.
#include "skate3/render/ui.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>

namespace skate3::viewer::follow_trail {
using V3 = std::array<float, 3>;
struct Style {
    float half_width = 0.0875f;      // (+60 + +64) * 0.5 * 0.5
    int samples = 10;                // min(+96, 10)
    V3 offset{0.f, 0.f, 0.f};        // board/root level; the native Offset interpretation is not a world-up metre
    float intensity = 0.7f;          // m_params.y
    float tint_alpha = 1.f;          // ribbon_spline_colour (1, 1, 1, 1)
    std::uint32_t colour_texture = 0, background_texture = 0;
};
class Trail {
public:
    void add_point(const V3& p) { // AddPoint 827B24F8
        float d2 = 0.f;
        if (!points_.empty()) {
            const auto& b = points_.back();
            d2 = (p[0] - b[0]) * (p[0] - b[0]) + (p[1] - b[1]) * (p[1] - b[1]) + (p[2] - b[2]) * (p[2] - b[2]);
            if (!(d2 > 0.0625f)) return;
        }
        points_.push_back(p);
        if (points_.size() > 71) points_.pop_front();
        if (d2 - 0.0625f > 5.f) reset(); // 827B2584..2590 keeps d2 - 0.0625 in f31; 827B26F4 compares it with 5.0 (821F1790)
    }
    void reset() { points_.clear(); }
    std::size_t size() const { return points_.size(); }
    void build(const Style& s, const V3& camera, std::vector<render::RibbonVertex>& out, std::vector<render::RibbonBatch>& batches) const {
        if (points_.size() < 4) return;
        std::vector<V3> centre;
        for (std::size_t i = 1; i + 2 < points_.size(); ++i)
            for (int k = 0; k < s.samples; ++k) centre.push_back(catmull(points_[i - 1], points_[i], points_[i + 1], points_[i + 2], static_cast<float>(k) / s.samples));
        centre.push_back(points_[points_.size() - 2]);
        build_strip(centre, s, camera, true, out, batches);
    }
    static void build_strip(const std::vector<V3>& centre, const Style& s, const V3& camera,
                            bool fade_history, std::vector<render::RibbonVertex>& out,
                            std::vector<render::RibbonBatch>& batches) {
        if (centre.size() < 2) return;
        std::vector<std::array<V3, 2>> edge;
        std::vector<float> along{0.f};
        for (std::size_t i = 0; i < centre.size(); ++i) {
            V3 c{centre[i][0] + s.offset[0], centre[i][1] + s.offset[1], centre[i][2] + s.offset[2]};
            const auto& a = centre[i > 0 ? i - 1 : i];
            const auto& b = centre[i + 1 < centre.size() ? i + 1 : i];
            const V3 t{b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v{camera[0] - c[0], camera[1] - c[1], camera[2] - c[2]};
            V3 side{t[1] * v[2] - t[2] * v[1], t[2] * v[0] - t[0] * v[2], t[0] * v[1] - t[1] * v[0]};
            const float n = std::sqrt(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
            if (n > 1e-6f) for (auto& x : side) x *= s.half_width / n; else side = {0.f, s.half_width, 0.f};
            edge.push_back({V3{c[0] + side[0], c[1] + side[1], c[2] + side[2]}, V3{c[0] - side[0], c[1] - side[1], c[2] - side[2]}});
            if (i) along.push_back(along.back() + std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]) * 0.5f);
        }
        const float rgb = std::sqrt(s.intensity);
        for (const auto [texture, additive] : {std::pair{s.background_texture, false}, std::pair{s.colour_texture, true}}) {
            render::RibbonBatch batch;
            batch.first_vertex = static_cast<std::uint32_t>(out.size());
            batch.additive = additive;
            const auto vertex = [&](const V3& p, float u, float v, float fade) {
                render::RibbonVertex r;
                for (int k = 0; k < 3; ++k) r.position[k] = p[k];
                r.uv[0] = u; r.uv[1] = v;
                r.colour[0] = r.colour[1] = r.colour[2] = rgb; r.colour[3] = s.tint_alpha * fade;
                r.texture = texture;
                out.push_back(r);
            };
            for (std::size_t i = 0; i + 1 < edge.size(); ++i) {
                const float fade0 = fade_history ? static_cast<float>(i) / static_cast<float>(edge.size() - 1) : 1.f;
                const float fade1 = fade_history ? static_cast<float>(i + 1) / static_cast<float>(edge.size() - 1) : 1.f;
                vertex(edge[i][0], along[i], 0.f, fade0); vertex(edge[i][1], along[i], 1.f, fade0); vertex(edge[i + 1][0], along[i + 1], 0.f, fade1);
                vertex(edge[i + 1][0], along[i + 1], 0.f, fade1); vertex(edge[i][1], along[i], 1.f, fade0); vertex(edge[i + 1][1], along[i + 1], 1.f, fade1);
            }
            batch.vertex_count = static_cast<std::uint32_t>(out.size()) - batch.first_vertex;
            batches.push_back(batch);
        }
    }
private:
    static V3 catmull(const V3& a, const V3& b, const V3& c, const V3& d, float t) {
        V3 r{};
        const float t2 = t * t, t3 = t2 * t;
        for (int k = 0; k < 3; ++k)
            r[k] = 0.5f * (2.f * b[k] + (-a[k] + c[k]) * t + (2.f * a[k] - 5.f * b[k] + 4.f * c[k] - d[k]) * t2 + (-a[k] + 3.f * b[k] - 3.f * c[k] + d[k]) * t3);
        return r;
    }
    std::deque<V3> points_;
};
} // namespace skate3::viewer::follow_trail
