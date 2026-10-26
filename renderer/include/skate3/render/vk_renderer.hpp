#pragma once
#include "skate3/render/camera.hpp"
#include "skate3/render/collision_mesh.hpp"
#include "skate3/render/gizmos.hpp"
#include "skate3/render/render_resolution.hpp"
#include "skate3/render/visual_map.hpp"
#include "skate3/render/ui.hpp"
#include <cstdint>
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

// Full-screen FE blur applied to the 3D scene before the UI (retail render manager
// blur: radius in i_BlurRadius units, tint multiplied in by each of the two passes).
struct ScreenBlur {
    bool enabled = false;
    float radius[2]{};
    float tint[4]{1.f, 1.f, 1.f, 1.f};
};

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
    // Approximate soft contact shadow on original collision receiver triangles.
    // Presentation settings, not recovered Xbox lighting constants.
    std::span<const Vec3> board_shadow_receiver;
    Vec3 board_shadow_centre{}, board_shadow_right{}, board_shadow_forward{};
    float board_shadow_width{}, board_shadow_length{}, board_shadow_strength=.5f;
    MapView map_view = MapView::lit;
    float exposure = 1.f;                              // basic-lit lightmap scale (approximation)
    std::array<float, 3> clear_colour{0.075f, 0.08f, 0.095f}; // diagnostic background, not the sky
    // Per-frame debug geometry (e.g. DebugDraw::tested()/on_top()); copied during draw_frame.
    std::span<const LineVertex> debug_tested, debug_on_top;
    ScreenBlur screen_blur; // applied after the scene, before `ui`
    UiFrame ui; // original APT frontend geometry, composited after the 3D scene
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
};

class VulkanRenderer {
public:
    struct Options {
        bool validation = false; // VK_LAYER_KHRONOS_validation + debug messenger
        bool vsync = true;
        RenderResolution resolution{}; // default: parity 1280x720
        // Scene MSAA sample count (1 = off). Clamped down to what the device supports;
        // the FE blur and UI run single-sampled on the resolved image.
        std::uint32_t msaa_samples = 1;
    };
    VulkanRenderer(NativeWindow, std::uint32_t width, std::uint32_t height, Options);
    ~VulkanRenderer();
    VulkanRenderer(const VulkanRenderer&) = delete;
    VulkanRenderer& operator=(const VulkanRenderer&) = delete;

    void upload_collision(std::span<const CollisionVertex>);
    void upload_lines(std::span<const LineVertex>);
    // Uploads visual map geometry, materials and RGBA8 mip-0 textures; mips are
    // generated on the GPU with a box filter (approximation: original mips are
    // not in the .skate intermediate). Texture ids are one-based; slot 0 = white.
    VisualMapStats upload_visual_map(const VisualMapData&, std::span<const assets::SkateTexture>);
    // Uploads decoded RX2 UI textures in the same order used by UiVertex::texture.
    void upload_ui_textures(std::span<const assets::SkateTexture>);
    bool has_visual_map() const;
    // Marks the swapchain for recreation; zero size pauses drawing (minimised).
    void resize(std::uint32_t width, std::uint32_t height);
    // Takes effect on the next frame; render targets are rebuilt as needed.
    void set_resolution(const RenderResolution&);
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


