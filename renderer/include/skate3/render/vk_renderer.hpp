#pragma once
#include "skate3/render/camera.hpp"
#include "skate3/render/collision_mesh.hpp"
#include "skate3/render/gizmos.hpp"
#include "skate3/render/render_resolution.hpp"
#include "skate3/render/visual_map.hpp"
#include "skate3/render/ui.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

// Vulkan 1.3 presentation backend for the diagnostic viewer. Owns every GPU
// resource. It receives plain vertex copies and matrices; it never sees
// mutable physics state or guest pointers.
namespace skate3::render {

struct NativeWindow {
    void* hinstance{}; // HINSTANCE
    void* hwnd{};      // HWND
};

enum class ColourMode : std::uint32_t { shaded, surface, group, mesh, sidedness, edges };
enum class WireMode : std::uint32_t { off, overlay, only };
enum class FilterKind : std::uint32_t { none, surface, group, mesh };
// Visual map debug views. `lit` is a BASIC approximation (albedo x lightmap x exposure).
enum class MapView : std::uint32_t { lit, albedo, lightmap, material, decal };
inline constexpr std::uint32_t no_pick = 0xffffffffu;
inline constexpr std::size_t max_actor_looks = 128; // FrameParams::actor_looks (map.frag ShadowFrame actor_look)

// Full-screen FE blur applied to the 3D scene before the UI (retail render manager
// blur: radius in i_BlurRadius units, tint multiplied in by each of the two passes).
struct ScreenBlur {
    bool enabled = false;
    float radius[2]{};
    float tint[4]{1.f, 1.f, 1.f, 1.f};
};

struct ShadowParams {
    bool enabled = false;
    std::array<Mat4, 3> caster_view_projection{};      // Vulkan transform per 512x512 atlas tile
    std::array<std::array<float, 4>, 3> csm_row0{};    // CSM_Mat_Row0[0..2]
    std::array<float, 4> csm_row1{}, csm_row2{};       // CSM_Mat_Row1 / CSM_Mat_Row2
    std::array<float, 4> self_bias{}, blur_bias{};     // g_CSMSelfBias / g_CSMBlurBias
    std::array<float, 4> weights_5{}, weights_3{};     // i_blurWeights for cascades 0 and 1
};
struct DeckOcclusionParams {
    bool enabled = false;
    // f_Deck_Matrix_row1..3 rebased to world space: board-space x, y, z = dot(row, (p, 1)).
    std::array<std::array<float, 4>, 3> rows{};
    std::array<float, 4> params{}, colour{};           // f_DeckAO_Params / f_DeckAO_Colour
};

struct BloomParams {bool enabled=false;bool native_output=false;bool colour_grade=false;float threshold{},saturation{},medium{},fine{};};

struct FrameParams {
    Mat4 view_projection{};
    Vec3 camera_position{};
    ColourMode colour = ColourMode::shaded;
    WireMode wire = WireMode::off;
    std::uint32_t picked_triangle = no_pick;
    FilterKind filter = FilterKind::none;
    std::uint32_t filter_value{};
    bool show_collision = true, show_gizmos = true, gizmos_on_top = true;
    bool show_map = true;
    bool show_skater = true;
    bool glass_response = true; // false: previous diffuse-only family 13/16 response (comparison)
    Mat4 skater_view_projection{};
    bool show_board = false;
    Mat4 board_view_projection{};
    // Optional complete replacement of the uploaded model vertices for the board
    // pass. Already in world space, material ids already rebased. Copied into the
    // current frame's host-coherent buffer after its fence; no simulation writes.
    std::span<const assets::SkateVertex> board_vertices;
    // board_vertices also covers the character (actor) ranges of the model:
    // draw them from the same dynamic stream with board_view_projection.
    bool board_stream_includes_actor = false;
    // Skate 3 cascade shadow map (research/SHADOWS.md; fit_cascade_shadows in
    // shadows.hpp). Casters are the dynamic board stream (board + actor ranges).
    // Disabled: the atlas stays cleared, so every receiver is lit.
    ShadowParams shadows;
    std::array<std::array<float,4>,7> water_pca{};
    std::array<float,4> water_time{};
    std::array<float,4> view_light{}; // original g_ViewDotLight input
    // Living world look slots (visual_material_flags::actor_slot_shift; slot s = actor_looks[s - 1], at most
    // max_actor_looks): i_colorize_red rgb + 0, i_colorize_blue rgb + 0, opacity (i_params.x) + 3 reserved.
    // Slots past the span draw unchanged (red / blue identity, opaque).
    std::span<const std::array<float, 12>> actor_looks;
    // Create-A-Skater live stamp placement (i_customGraphic, research/CREATE_A_SKATER.md "Stamps"): per zone slot (0 shirt,
    // 1 upper, 2 lower, 3 board, 4 hat) the 2 x 3 map from the part's second UV to the stamp, rows (a, b, c) and (d, e, f).
    // A zone with live = false draws with the placement its bank was built with.
    struct CasGraphic { std::array<float, 6> map{}; bool live = false; };
    std::array<CasGraphic, 5> cas_graphics{};
    // postfx_deck_AO, the retail board shadow, applied to world (non-character) pixels.
    DeckOcclusionParams deck_occlusion;
    MapView map_view = MapView::lit;
    float world_exposure = 1.f; // explicit frame scale, independent of character baseline
    float exposure = 1.f;                              // basic-lit lightmap scale (approximation)
    std::array<float, 3> clear_colour{0.075f, 0.08f, 0.095f}; // diagnostic background, not the sky
    // Per-frame debug geometry (e.g. DebugDraw::tested()/on_top()); copied during draw_frame.
    std::span<const LineVertex> debug_tested, debug_on_top;
    BloomParams bloom;
    ScreenBlur screen_blur; // applied after the scene, before `ui`
    UiFrame ui; // original APT frontend geometry, composited after the 3D scene
    std::span<const RibbonVertex> ribbons; // visual-indicator ribbons (world space), needs upload_ui_textures
    std::span<const RibbonBatch> ribbon_batches;
};

struct VisualMapStats {
    std::uint32_t textures{}, materials{};
    std::uint64_t vertices{}, opaque_triangles{}, blend_triangles{};
    std::uint64_t texture_bytes{}; // GPU bytes incl. generated mips
    std::uint32_t environment_cubes{}; // complete six-face environment textures bound as cubes
};

struct Capture {
    std::uint32_t width{}, height{};
    std::vector<std::uint8_t> rgba;
    // In: read back the presented window image (swapchain size, after the upscale and the
    // bars) instead of the internal one. Needs transfer-source swapchain support.
    bool window = false;
};

// Presentation only: how the internal image is enlarged into a larger window.
// nearest shows the raw internal pixels (debugging); linear is a bilinear blit, like the
// console's video-output scaler; bicubic is a Catmull-Rom pass (shaders/present.frag)
// clamped to the source neighbourhood. Reducing (supersampled fixed mode) is always
// linear, and equal sizes are a plain copy.
enum class UpscaleFilter : std::uint8_t { nearest, linear, bicubic };

class VulkanRenderer {
public:
    struct Options {
        bool validation = false; // VK_LAYER_KHRONOS_validation + debug messenger
        bool vsync = true;
        RenderResolution resolution{}; // default: parity 1280x720
        // Scene MSAA sample count (1 = off). Clamped down to what the device supports;
        // the FE blur and UI run single-sampled on the resolved image.
        std::uint32_t msaa_samples = 1;
        UpscaleFilter upscale = UpscaleFilter::bicubic; // presentation only
    };
    VulkanRenderer(NativeWindow, std::uint32_t width, std::uint32_t height, Options);
    ~VulkanRenderer();
    VulkanRenderer(const VulkanRenderer&) = delete;
    VulkanRenderer& operator=(const VulkanRenderer&) = delete;

    void upload_collision(std::span<const CollisionVertex>, const std::function<void()>& progress = {});
    void upload_lines(std::span<const LineVertex>);
    // Object dropper: extra opaque world geometry drawn with the map pipeline after the map (same SkateVertex layout; material ids
    // index the current visual map's materials). Replaced whole on each call; cleared with the visual map. Not a shadow caster.
    void upload_dynamic_props(std::span<const assets::SkateVertex>, std::span<const std::uint32_t> indices);
    // Uploads visual map geometry, materials and RGBA8 mip-0 textures; mips are
    // generated on the GPU with a box filter (approximation: original mips are
    // not in the .skate intermediate). Texture ids are one-based; slot 0 = white.
    // Progress runs on the render thread between completed transfer batches.
    // It may present UI-only frames; it must not start another scene upload.
    VisualMapStats upload_visual_map(const VisualMapData&, std::span<const assets::SkateTexture>, const std::function<void()>& progress = {});
    // The retail deck occlusion sprite (globaltextures.rx2 board_occlusion.Texture).
    // Until set, a white texture is bound (no occlusion).
    void set_board_occlusion_texture(const assets::SkateTexture&);
    void set_colour_lut_texture(const assets::SkateTexture&);
    // Uploads decoded RX2 UI textures in the same order used by UiVertex::texture.
    void upload_ui_textures(std::span<const assets::SkateTexture>);
    // Replace pixels in an existing zero-based UI source slot (e.g. original FMV).
    // Dimensions must remain unchanged; descriptors and pipelines are retained.
    void update_ui_texture(std::uint32_t slot, const assets::SkateTexture&);
    bool has_visual_map() const;
    // Marks the swapchain for recreation; zero size pauses drawing (minimised).
    void resize(std::uint32_t width, std::uint32_t height);
    // Takes effect on the next frame; render targets are rebuilt as needed.
    void set_resolution(const RenderResolution&);
    void set_upscale(UpscaleFilter); // next frame
    UpscaleFilter upscale() const;
    // Returns false when nothing was presented (zero-size or out-of-date
    // swapchain). With `capture`, the INTERNAL render image (unscaled, before
    // presentation) is read back as RGBA8.
    bool draw_frame(const FrameParams&, Capture* capture = nullptr);
    void wait_idle();

    const std::string& device_name() const;
    std::uint32_t width() const;  // output (swapchain) size
    std::uint32_t height() const;
    const RenderResolution& resolution() const;
    // Internal size every pass renders at. Before the first swapchain exists it
    // is computed from the requested window size.
    Extent render_extent() const;
    // Where the internal image is shown inside the output (aspect preserved).
    Rect presented_rect() const;
    std::uint64_t validation_messages() const; // warnings + errors reported by layers
    std::uint64_t swapchain_recreations() const;
    std::uint32_t msaa_samples() const; // effective scene sample count

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace skate3::render
