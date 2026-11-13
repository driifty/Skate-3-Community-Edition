#pragma once
#include "skate3/render/camera.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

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

// ---- Static world-shadow map ("shadowWorld", the shadow manager's +36: 512 x 512 D24S8, 827F7CA8) ----
// research/SHADOWS.md section 8. WorldShadowView (RenderMan+0x19940, vtable 0x82312140) fits it every frame in
// 827FCC60: the cascade light camera 827FB200 with the world-shadow half extent S+192 and centre mask S+176, the
// 6-plane frustum of that matrix (ComputeFrustum 82809600), the caster cull 827FCD28 (depth range = the visible casters'
// world-AABB Y range padded by 15 % of its height on both sides) and 827FB608 (height-ramp depth, 1/256 snap).

// rendering/cascade_shadowmap world-shadow fields (827FFFB0 82800740..82800854), RECOVERED data defaults.
struct WorldShadowSettings {
    float half_extent = 28.8f;  // 0x7CF59B3581056A13 -> S+192 (csm_park_edit: 50, unused: a park world skips the pass)
    Vec3 centre_mask{};         // 0x0FB8D6F785615EBE -> S+176: (0, 0, 0), so the box is centred on the camera
};

// HOST: one caster range of the static world. TU3 culls WorldPresentation entities (their world AABBs) and, inside a
// WorldPresEntityOptimesh, its islands; the port's world is one flattened mesh, so consecutive runs of its index list
// (at most `triangles_per_block` triangles of caster materials) stand in for them, each with its vertex AABB.
struct WorldShadowBlock {
    std::uint32_t first{}, count{}; // index range in the uploaded index buffer
    Vec3 minimum{}, maximum{};
    std::uint16_t residency = 0; // its triangles' MapResidency set (visibility.hpp): only resident world entities cast (0: always)
};
// Blocks over indices[first, first + count) of `positions` (xyz per vertex); `casts(triangle_first_index)` filters
// triangles (the sky is a SkyPresEntity, not a WorldPresentation entity: no caster).
template <class Casts>
std::vector<WorldShadowBlock> world_shadow_blocks(std::span<const float> positions, std::size_t stride_floats,
                                                  std::span<const std::uint32_t> indices, std::uint32_t first, std::uint32_t count,
                                                  std::uint32_t triangles_per_block, Casts&& casts) {
    std::vector<WorldShadowBlock> out;
    WorldShadowBlock block;
    const auto flush = [&] { if (block.count) out.push_back(block); block = {}; };
    for (std::uint32_t t = first; t + 2 < first + count; t += 3) {
        if (!casts(t)) { flush(); continue; }
        if (!block.count) { block.first = t; block.minimum = {INFINITY, INFINITY, INFINITY}; block.maximum = {-INFINITY, -INFINITY, -INFINITY}; }
        for (std::uint32_t k = 0; k < 3; ++k) {
            const float* p = positions.data() + std::size_t{indices[t + k]} * stride_floats;
            block.minimum = {std::min(block.minimum.x, p[0]), std::min(block.minimum.y, p[1]), std::min(block.minimum.z, p[2])};
            block.maximum = {std::max(block.maximum.x, p[0]), std::max(block.maximum.y, p[1]), std::max(block.maximum.z, p[2])};
        }
        block.count += 3;
        if (block.count >= 3 * triangles_per_block) flush();
    }
    flush();
    return out;
}

struct WorldShadowFrame {
    GameMat4 game{};             // final matrix (827FB608 output), game row-vector convention
    GameMat4 light{};            // 827FB200 output (ortho z scale 0.001): the matrix the cull frustum is built from
    float depth_near{}, depth_far{};
    // WorldShadow_MatRow[0..2] as 827F82F8 uploads them (the transposed rows 0..2, i.e. columns 0..2 of `game`): the
    // receivers' clip x, clip y and height-ramp depth rows.
    std::array<std::array<float, 4>, 3> rows{};
    Mat4 caster_view_projection{}; // Vulkan transform of the caster pass (clip y negated, as the CSM tiles)
    std::vector<std::uint32_t> visible; // indices into the blocks that passed the cull, in block order
};

// 827FCC60 over `blocks`. With no visible caster 827FCD28's sentinels (FLT_MAX / FLT_MIN) give near = +inf and a far
// of -0.15 * FLT_MAX, so 827FB608's 1 / (far - near) is -0: the depth row is zero (receivers compare depth 0: lit).
WorldShadowFrame fit_world_shadow(const WorldShadowSettings&, Vec3 sun, Vec3 camera_row2, Vec3 camera_position,
                                  std::span<const WorldShadowBlock> blocks);

// ---- Park-world set: S+0 = 1 (research/SHADOWS.md 9) ----
// 827FFFB0 82800014..82800098: outside Create-A-Skater S+0 = the world's IsSkatePark (RenderMan+0x34786) and the collection is
// rendering/csm_park_edit (0x403A4474313B9A01, a child of cascade_shadowmap: the near set's fields are inherited unchanged). S+0 = 1
// adds the "far" exponential set: two cascades (827FBDC8 827FBFD8..827FC0BC, 827FC4D0 827FC800..) drawn first in 827F82F8 (its loop's
// iteration 0) from the shadow-view entities WITHOUT a character type bit (entity +8 & 0x2F80 == 0: eEntTypDynObj 0x42 = DMOs and
// skate.Park terrain pieces, props 1), blurred in log space (shadow_*blur_exp_*PS) into the shadow manager's +128 1024 x 512 G16R16
// target (827F7F90) = shadowAtlasExponential, rows CSM_Mat_Row0_Exp[0..1] / Row1_Exp / Row2_Exp (shadow manager +12 / +16 / +20).
// The near cascades 0 / 1 then take only the character-type entities and cascade 2 none (827FC4D0 loop count (S+0 != 1) + 2).
struct ParkShadowSettings {
    // rendering/csm_park_edit (RECOVERED data; cascade_shadowmap authors none of these, so the defaults of a missing field, 0.0, apply
    // there): far half extents S+196 / S+200, far blur sigmas S+204 / S+208, g_CSMExpBias S+224 (x, y, z; w 0).
    std::array<float, 2> half_extent{18.f, 50.f};          // FF7F52CA13CD5102, E9B2CEF1205B99B8
    float blur_sigma_5 = 0.9f, blur_sigma_3 = 0.4f;          // ABB3EEA57D1BF3EB, 951EC55AB0D289EC
    std::array<float, 4> exp_bias{0.008f, 0.008f, 88.f, 0.f}; // 391A7E928342838E, 355F099BB1E17D37, 9F411DAF1C905D9A
    // The world collection (class world, sGameInfo.worldFile; 827FFFB0 82800AE8..82800D5C while S+0 == 1): S+240 (the far set's
    // near height and the cascades' clear height), S+244 (the far set's minimum far height), g_DynamicShadowColour S+256,
    // g_ExponentialShadowColour S+272, g_SelfShadowColour S+288. Defaults: TU3's S+0 != 1 branch (0, 50, (0.2, 0.2, 0.2, 1) x 3).
    float near_height = 0.f, min_far_height = 50.f;          // 249F91DD6BAA9EEA, 737993802836B365
    std::array<float, 4> dynamic_colour{0.2f, 0.2f, 0.2f, 1.f};     // 281597C51E312AFC
    std::array<float, 4> exponential_colour{0.2f, 0.2f, 0.2f, 1.f}; // C26D37D18EF0D13E
    std::array<float, 4> self_colour{0.2f, 0.2f, 0.2f, 1.f};        // 0BE437DB23DB8B29
};

struct ParkShadowFrame {
    std::array<GameMat4, 2> game_cascade{}; // 827FB608 output (fitter +0xCDF0 + 64 i)
    float depth_near{}, depth_far{};
    // CSM_Mat_Row0_Exp[0] = far cascade 0's clip-x row, [1] = far cascade 1's sub box relative to it (827F82F8 827F9880..), Row1_Exp,
    // Row2_Exp: the same packing as the near rows.
    std::array<std::array<float, 4>, 2> row0{};
    std::array<float, 4> row1{}, row2{};
    std::array<Mat4, 2> caster_view_projection{}; // Vulkan transforms of atlas tiles 0 / 1 (clip y negated, as the near tiles)
    std::array<float, 4> weights_5{}, weights_3{}; // i_blurWeights of far cascades 0 (S+204) / 1 (S+208)
};

// The far set's fit. `centre_mask` is S+64 (the near set's field: 827FBDC8 passes the same S+64 to 827FB200), `highest_top` the
// largest world-AABB max.y over the shadow view's renderable entities (827FC4D0 827FC800..827FC87C, both kinds, starting at FLT_MIN):
// near = S+240, far = max(S+244, 1.05 highest_top) (827FC89C 1.05 at 0x822F8F20, fsel 827FC8B4).
ParkShadowFrame fit_park_shadows(const ParkShadowSettings&, Vec3 centre_mask, Vec3 sun, Vec3 camera_row2, Vec3 camera_position,
                                 float highest_top);
// Entity +8 type mask of the shadow view's near lists in a park world (827FC4D0 0x2F80: CAC 0x80, skater 0x100, pedestrian 0x200,
// vehicle 0x400, NIS character 0x800, crowd 0x2000).
inline constexpr std::uint32_t park_near_type_mask = 0x2F80u;

} // namespace skate3::render
