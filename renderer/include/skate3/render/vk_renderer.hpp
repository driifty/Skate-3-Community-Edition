#pragma once
#include "skate3/render/camera.hpp"
#include "skate3/render/collision_mesh.hpp"
#include "skate3/render/gizmos.hpp"
#include "skate3/render/render_resolution.hpp"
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
inline constexpr std::uint32_t no_pick = 0xffffffffu;

struct FrameParams {
    Mat4 view_projection{};
    Vec3 camera_position{};
    ColourMode colour = ColourMode::shaded;
    WireMode wire = WireMode::off;
    std::uint32_t picked_triangle = no_pick;
    FilterKind filter = FilterKind::none;
    std::uint32_t filter_value{};
    bool show_collision = true, show_gizmos = true, gizmos_on_top = true;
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
    };
    VulkanRenderer(NativeWindow, std::uint32_t width, std::uint32_t height, Options);
    ~VulkanRenderer();
    VulkanRenderer(const VulkanRenderer&) = delete;
    VulkanRenderer& operator=(const VulkanRenderer&) = delete;

    void upload_collision(std::span<const CollisionVertex>);
    void upload_lines(std::span<const LineVertex>);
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

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace skate3::render
