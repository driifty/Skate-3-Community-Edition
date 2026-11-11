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

// World-space textured triangles for the visual-indicator ribbons (follow trail), drawn in the scene pass after the
// world: depth-tested, no depth write. Texture ids index the same table as UiVertex (upload_ui_textures).
struct RibbonVertex {
    float position[3]{};
    float uv[2]{};
    float colour[4]{1.f, 1.f, 1.f, 1.f};
    std::uint32_t texture{};
};
// skate.Park location ribbons (0x82866AD8 -> Sk8::VisualIndicator::SplineIndicator, the `spline` effect 0x269D9CAA, RECOVERED,
// research/park_editor/remaining.md 6.3): the pixel program and the depth-stencil state of the technique pass 0x827AFBE8 binds
// (SetTechnique vt+4 0x82CE8FC0, then SetPass(0) vt+8 0x82CE9080: only pass 0 of the two-pass techniques is drawn).
// `indicator` = not a spline technique: the follow-trail / gizmo path (`additive` picks the blend).
enum class RibbonProgram : std::uint8_t {
    indicator = 0,
    spline_default = 1, // spline_defaultPS, blend 8307DEE4 (ONE + ONE, colour and alpha): `default`, `default_maskstencil`, 0xA885326F
    spline_darken = 2,  // spline_darkenPS, blend 8307DEE0 (SRC_ALPHA / INV_SRC_ALPHA, colour and alpha): `darken`, `darken_maskstencil`, 0x9802B3D5
    // Retail particles (research/PARTICLES.md): the lionREC effect, `default` technique (82CDE0F8): depth-stencil 8307DDE4 (LESSEQUAL,
    // no write), blend 8307DECC (colour SRC_ALPHA / INV_SRC_ALPHA, alpha ONE / ZERO, alpha test >= 1/255), rasterizer 830782DC (none).
    particle = 3,
};
enum class RibbonDepthStencil : std::uint8_t {
    test = 0,         // 8307DDE4: LESSEQUAL (reverse-Z GREATER_OR_EQUAL), no depth write, no stencil (`default` / `darken`)
    mask_stencil = 1, // 8307DDF0: the same + stencil NOTEQUAL 0x80 (`*_maskstencil`): hidden over the stencil-128 mark
    foreground = 2,   // 8307DDB8: depth ALWAYS + write, stencil ALWAYS REPLACE 0x80 (0xA885326F / 0x9802B3D5 pass 0)
};
struct RibbonBatch {
    std::uint32_t first_vertex{};
    std::uint32_t vertex_count{}; // triangle list
    bool additive{};              // ONE / ONE (else SRC_ALPHA / ONE_MINUS_SRC_ALPHA); RibbonProgram::indicator only
    bool wrapped{true};           // repeat sampler (u runs along the trail)
    // Spline techniques: the vertex colour carries i_intensity.x / .y in r / g and the spline_defaultVS clip fade in a.
    RibbonProgram program{RibbonProgram::indicator};
    RibbonDepthStencil depth_stencil{RibbonDepthStencil::test};
    // TU3's own vertex program (spline_defaultVS, SplineIndicator::Render 0x827B2200): when spline_block indexes
    // FrameParams::ribbon_splines, the batch's vertices are the Spline's stream (position = (x, y, z) of the 12-byte VertexType,
    // texture = the pass's colour / background texture) drawn as ONE triangle strip, and `strip` picks the
    // i_spline_pos_offset pair (0: +64 / +80, 1: +96 / +112, 2: +128 / +144). uv / colour of these vertices are unused.
    std::uint32_t spline_block{0xFFFFFFFFu};
    std::uint32_t strip{};
};
// The constants SplineIndicator::Render 0x827B2200 sets for one location ribbon (spline_defaultVS c4..c6, c7..c148, c149..c152;
// RECOVERED, research/park_editor/remaining.md 6.3.2): i_matWorld = the transposed location matrix (rows 0..2: x, y, z of each axis +
// the origin), i_cp = one chunk of 142 control points (the Spline's first 71 and their copy 71 up, SplineIndicator::Update
// 0x827B1B70), i_intensity, i_clipvalues, and the three i_spline_pos_offset pairs.
struct SplineBlock {
    float mat_world[3][4]{};
    float intensity[4]{};
    float clip_values[4]{};
    float pos_offset[6][4]{};
    float cp[142][4]{};
};
// One vertex of a skate.Park ribbon label (0x82869488 -> 0x82805B68 -> 0x82805938 -> cFont CenterText 0x82806B48 / Text 0x828064B8 /
// 0x82808388, RECOVERED, research/park_editor/remaining.md 6.3.2): the glyph quad corner `offset` (TU3 1280 x 720 back-buffer pixels,
// x right, y down) from the label's screen point, which the vertex program projects from `anchor` (world) as 0x82805938 does.
struct LabelVertex {
    float anchor[3]{};
    float offset[2]{};
    float uv[2]{};
    float colour[4]{1.f, 1.f, 1.f, 1.f};
    std::uint32_t texture{}; // the font atlas (upload_ui_textures id)
};

struct UiFrame {
    std::span<const UiVertex> vertices;
    std::span<const UiBatch> batches;
};

} // namespace skate3::render
