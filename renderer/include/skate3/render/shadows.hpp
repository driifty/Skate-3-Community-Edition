#pragma once
#include "skate3/render/camera.hpp"
#include <array>

// Skate 3 TU3 dynamic shadow constants, CPU side. Evidence and addresses:
// research/SHADOWS.md. Everything here follows the recovered TU3 routines
// (827FFFB0 settings, 827FB200/827FB608 cascade matrices, 827FC368 depth
// range, 827F82F8 receiver packing, 827F81E0 blur weights) unless a comment
// says HOST.
//
// Matrices named `game_*` use the game's row-vector convention: clip = p * M,
// element (row r, column c) at [r * 4 + c]. Vulkan-facing matrices are the
// renderer's column-major Mat4 (camera.hpp).
namespace skate3::render {

using GameMat4 = std::array<float, 16>;

// rendering/cascade_shadowmap, read from the owned db.big by the host. The
// defaults are the values that collection holds (RECOVERED data) so tests do
// not need game files.
struct CascadeShadowSettings {
    std::array<float, 3> half_extent{1.8f, 7.2f, 28.8f}; // 0x3DA30A65.., 0x43068E04.., 0x519DAFE0..
    float depth_margin = 12.f;                           // layout[100] 0xAED1DC92 (S+80), applied as +-margin/2
    bool fixed_depth_range = false;                      // 0xFAABDFDD.. (S+96)
    float fixed_near = 0.f, fixed_far = 0.f;             // layout[92] / layout[96] (S+100 / S+104)
    float blur_sigma_5 = 1.5f;                           // 0x15156791.. (S+108), cascade 0
    float blur_sigma_3 = 0.6f;                           // 0xA98B942A.. (S+112), cascade 1
    Vec3 centre_mask{1.f, 1.f, 1.f};                     // 0x62C03852.. (S+64)
    std::array<float, 4> blur_bias{0.f, 0.f, 0.f, 0.f};  // g_CSMBlurBias (S+128; only .x is written)
    std::array<float, 4> self_bias{0.0025f, 0.005f, 0.012f, 0.06f}; // g_CSMSelfBias (S+144)
};

// Shadow-caster bounds in world space (the game uses each caster instance's
// world AABB, 827F9FE0; only the Y range feeds the depth range).
struct CasterBounds { Vec3 minimum{}, maximum{}; };

struct CascadeShadowFrame {
    std::array<GameMat4, 3> game_cascade{}; // final per-cascade matrices (827FB608 output)
    float depth_near{}, depth_far{};        // world heights of depth 0 / 1 after padding
    // Receiver constants exactly as uploaded: CSM_Mat_Row0[0] = cascade-0
    // clip-x row, [1]/[2] = (scale.x, scale.y, offset.x, offset.y) of cascades
    // 1/2 relative to cascade 0, CSM_Mat_Row1 = clip-y row, CSM_Mat_Row2 = depth row.
    std::array<std::array<float, 4>, 3> row0{};
    std::array<float, 4> row1{}, row2{};
    // Vulkan caster transforms, one per 512x512 tile: clip = vp * (p, 1). HOST:
    // the game's clip y is negated so tile row 0 holds clip y = +1, which is
    // where the receivers' v = 0.5 - 0.5 * y lands.
    std::array<Mat4, 3> caster_view_projection{};
    // i_blurWeights for the 5-tap (cascade 0) and 3-tap (cascade 1) passes.
    std::array<float, 4> weights_5{}, weights_3{};
};

// Light basis from the sun vector (827FFFB0): Z = normalize(-sun),
// X = normalize(Z x (0,1,0)), Y = normalize(Z x X). `sun` points toward the
// sun (render_locations.sun_position); it need not be normalised.
std::array<Vec3, 3> shadow_light_basis(Vec3 sun);

// Normalised Gaussian blur weights (827F81E0 + 827F82F8 normalisation).
std::array<float, 4> shadow_blur_weights(float sigma, int taps);

// camera_row2/camera_position are rows 2 and 3 of the game camera's world
// matrix (S+336 / S+352). INFERRED: row 2 is the view direction.
CascadeShadowFrame fit_cascade_shadows(const CascadeShadowSettings&, Vec3 sun, Vec3 camera_row2,
                                       Vec3 camera_position, const CasterBounds& casters);

} // namespace skate3::render
