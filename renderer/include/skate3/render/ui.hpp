#pragma once

#include <cstdint>
#include <span>

namespace skate3::render {

// Screen-space triangle emitted by the APT frontend. Positions are clip-space
// coordinates after applying the authored APT matrix stack. Texture ids retain
// the source order from the loaded RX2 assets.
struct UiVertex {
    float position[2]{};
    float uv[2]{};
    float colour[4]{1.f, 1.f, 1.f, 1.f};
    std::uint32_t texture{}; // zero-based in upload_ui_textures
};

struct UiBatch {
    std::uint32_t first_vertex{};
    std::uint32_t vertex_count{}; // triangle list; must be divisible by three
    bool wrapped{}; // APT GEO wrapped versus clamped sampler
};

struct UiFrame {
    std::span<const UiVertex> vertices;
    std::span<const UiBatch> batches;
};

} // namespace skate3::render
