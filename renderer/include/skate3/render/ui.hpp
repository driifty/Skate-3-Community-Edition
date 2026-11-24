#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace skate3::render {

// HOST mod (local drop-in build): HUD colour picker. Retail's HUD / menu theme is one family of blues (item text 385570 /
// 70BBFF, values 0F4670 / 37A5FF, LINE 91C7DB, glows 00CBFF / E0F0FF, the multiplier ring and glow bitmaps). A textured
// UiVertex whose texture id carries ui_recolour has its final colour (texel x vertex) hue-swapped by ui.frag:
// c' = min(c) + (max(c) - min(c)) * P, which keeps the retail light / dark structure (selected lighter than unselected)
// in the picked colour P. Without ui_recolour_always only blue-family colours (hue 170..235 deg, saturation >= 0.25)
// are swapped; ui_recolour_text also turns bright neutral (white / cream) text into max(c) * P. P is ui_palette():
// [0..3] text colour, [4..7] glow colour (ui_recolour_glow picks it). recolour_ui_colour is the CPU twin (untextured).
inline constexpr std::uint32_t ui_recolour = 0x40000000u, ui_recolour_glow = 0x20000000u, ui_recolour_text = 0x10000000u,
                               ui_recolour_always = 0x08000000u, ui_recolour_mask = 0x78000000u;
inline std::array<float, 8>& ui_palette() { static std::array<float, 8> palette{}; return palette; }
inline void recolour_ui_colour(float c[3], std::uint32_t flags) {
    const auto& pal = ui_palette();
    const float* p = pal.data() + ((flags & ui_recolour_glow) ? 4 : 0);
    float hi = c[0], lo = c[0];
    for (int k = 1; k < 3; ++k) { hi = hi > c[k] ? hi : c[k]; lo = lo < c[k] ? lo : c[k]; }
    const float chroma = hi - lo, sat = hi > 0.f ? chroma / hi : 0.f;
    float hue = 0.f;
    if (chroma > 0.f) {
        if (hi == c[0]) hue = 60.f * ((c[1] - c[2]) / chroma);
        else if (hi == c[1]) hue = 60.f * ((c[2] - c[0]) / chroma + 2.f);
        else hue = 60.f * ((c[0] - c[1]) / chroma + 4.f);
        if (hue < 0.f) hue += 360.f;
    }
    const bool blue = sat >= .25f && hue >= 170.f && hue <= 235.f;
    if ((flags & ui_recolour_always) || blue) { for (int k = 0; k < 3; ++k) c[k] = lo + chroma * p[k]; }
    else if ((flags & ui_recolour_text) && sat < .25f && hi >= .6f) { for (int k = 0; k < 3; ++k) c[k] = hi * p[k]; }
}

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
    // HOST (Graphics Overhaul's Neon Indicators, ribbon_tube.vert): the renderer fills these when it uploads the blocks (callers leave
    // them 0). [0] xyz the shape's plane normal (world), w the tube radius (0: no tube); [1] x / y the first / last spline parameter of
    // the tube, z its rings, w the colour texture (uint bits); [2] xyz the camera position, w the ribbon's front intensity; [3] x the
    // strength of the tube's bloom (Graphics Overhaul's Light Bloom, 0..2).
    float host_tube[4][4]{};
};
// HOST (Graphics Overhaul's Neon Indicators, the Skater Trail mod): a glowing tube along a centre line, drawn as the location ribbons'
// tubes are (vk_renderer.cpp neon paths: neon_path.vert + ribbon_tube.frag, their bloom, their light): the follow-the-leader trail,
// the follow endpoint arrow and the objective splines (tools/deck_viewer/follow_trail.hpp), a skater's own trail.
struct NeonPathPoint {
    float position[3]{};
    float fade = 1.f; // 0..1: its opacity (and light); the tube thins to 35 % where it fades out
};
struct NeonPath {
    std::vector<NeonPathPoint> points;   // the centre line in order (a closed shape repeats its first point)
    std::uint32_t texture = 0xFFFFFFFFu; // a ribbon texture (UI slot) the colour is read from, swapped to the HUD colour as the ribbons'
    float colour[4]{};                   // or this colour (w > 0), as it is
    float radius = 0.03f;                // m, at full fade
    float light = 1.f;                   // how strongly it lights its surroundings (0 none, 1 as a challenge arrow)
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
