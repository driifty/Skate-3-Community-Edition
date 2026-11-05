#include "skate3/render/vk_renderer.hpp"
#include <windows.h>
#include <vulkan/vulkan.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <future>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <optional>
#include <map>
#include <stdexcept>

namespace skate3::render {
namespace {

const std::uint32_t collision_vert_spv[] =
#include "collision.vert.spv.inc"
    ;
const std::uint32_t collision_frag_spv[] =
#include "collision.frag.spv.inc"
    ;
const std::uint32_t lines_vert_spv[] =
#include "lines.vert.spv.inc"
    ;
const std::uint32_t lines_frag_spv[] =
#include "lines.frag.spv.inc"
    ;
const std::uint32_t map_vert_spv[] =
#include "map.vert.spv.inc"
    ;
const std::uint32_t map_frag_spv[] =
#include "map.frag.spv.inc"
    ;
const std::uint32_t ui_vert_spv[] =
#include "ui.vert.spv.inc"
    ;
const std::uint32_t ui_frag_spv[] =
#include "ui.frag.spv.inc"
    ;
const std::uint32_t blur_vert_spv[] =
#include "blur.vert.spv.inc"
    ;
const std::uint32_t bloom_frag_spv[] =
#include "bloom.frag.spv.inc"
    ;
const std::uint32_t blur_frag_spv[] =
#include "blur.frag.spv.inc"
    ;
const std::uint32_t ribbon_vert_spv[] =
#include "ribbon.vert.spv.inc"
    ;
const std::uint32_t ribbon_frag_spv[] =
#include "ribbon.frag.spv.inc"
    ;
const std::uint32_t present_frag_spv[] =
#include "present.frag.spv.inc"
    ;
const std::uint32_t shadow_caster_vert_spv[] =
#include "shadow_caster.vert.spv.inc"
    ;
const std::uint32_t shadow_quad_vert_spv[] =
#include "shadow_quad.vert.spv.inc"
    ;
const std::uint32_t shadow_alias_frag_spv[] =
#include "shadow_alias.frag.spv.inc"
    ;
const std::uint32_t shadow_post_frag_spv[] =
#include "shadow_post.frag.spv.inc"
    ;

void check(VkResult r, const char* what) {
    if (r != VK_SUCCESS) {
        char message[256];
        std::snprintf(message, sizeof message, "Vulkan: %s failed (VkResult %d)", what, static_cast<int>(r));
        throw std::runtime_error(message);
    }
}

struct PushConstants {
    float view_projection[16];
    float camera_position[4];
    std::uint32_t mode[4];  // colour, wire, picked triangle, filter kind
    std::uint32_t extra[4]; // filter value
};
static_assert(sizeof(PushConstants) == 112);

constexpr std::uint32_t frames_in_flight = 2;
constexpr VkFormat depth_format = VK_FORMAT_D32_SFLOAT;

// Skate 3 shadow targets (827F7CA8, research/SHADOWS.md): a 1536x512 D24S8
// cascade atlas of three 512x512 tiles, a k_16_16 512x512 blur tile and the
// k_16_16 1536x512 blurred atlas.
constexpr std::uint32_t shadow_tile = 512, shadow_atlas_width = 3 * shadow_tile;
constexpr VkFormat shadow_blur_format = VK_FORMAT_R16G16_UNORM;
constexpr VkFormat shadow_raw_format = VK_FORMAT_R8G8B8A8_UNORM;
constexpr VkDeviceSize shadow_uniform_stride = 8192;

// map.frag ShadowFrame (std140).
struct ShadowUniform {
    float csm_row0[3][4];
    float csm_row1[4], csm_row2[4];
    float self_bias[4], blur_bias[4];
    float deck_row[3][4];
    float deck_params[4], deck_colour[4];
    std::uint32_t flags[4];
    float view_light[4];
    float water_pca[7][4],water_time[4];
    float actor_look[3 * max_actor_looks][4]; // FrameParams::actor_looks, identity looks past its end
    float cas_graphic[10][4]; // FrameParams::cas_graphics: per zone (a, b, c, live) and (d, e, f, 0)
};
static_assert(sizeof(ShadowUniform) <= shadow_uniform_stride);

struct ShadowPostPush {
    float uv_scale_offset[4];
    float blur_weights[4];
    std::uint32_t program, pad[3];
};

struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
    std::uint32_t count = 0;
};

VKAPI_ATTR VkBool32 VKAPI_CALL debug_callback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                              VkDebugUtilsMessageTypeFlagsEXT,
                                              const VkDebugUtilsMessengerCallbackDataEXT* data, void* user) {
    if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        ++*static_cast<std::uint64_t*>(user);
        std::fprintf(stderr, "[vulkan-validation] %s\n", data->pMessage);
    }
    return VK_FALSE;
}

} // namespace

struct VulkanRenderer::Impl {
    Options options;
    NativeWindow window;
    std::uint32_t requested_width, requested_height;
    std::uint64_t validation_count = 0, recreations = 0;
    std::string device_name;

    VkInstance instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    std::uint32_t queue_family = 0;
    VkQueue queue = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memory_properties{};

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat colour_format = VK_FORMAT_UNDEFINED; // swapchain (presentation only)
    VkExtent2D extent{};
    bool swapchain_dirty = false;
    std::vector<VkImage> images;
    std::vector<VkSemaphore> render_finished; // one per swapchain image

    // Internal render targets: every pass renders here at render_size, which
    // follows the resolution policy, never the swapchain unless match_output.
    static constexpr VkFormat render_format = VK_FORMAT_R8G8B8A8_UNORM;
    Extent render_size{};
    VkImage colour_image = VK_NULL_HANDLE;
    VkDeviceMemory colour_memory = VK_NULL_HANDLE;
    VkImageView colour_view = VK_NULL_HANDLE;
    VkImage depth_image = VK_NULL_HANDLE;
    VkDeviceMemory depth_memory = VK_NULL_HANDLE;
    VkImageView depth_view = VK_NULL_HANDLE;
    // MSAA: the scene renders into msaa_image (and a multisampled depth_image) and
    // resolves into colour_image; blur and UI then work on the resolved image.
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    VkImage msaa_image = VK_NULL_HANDLE;
    VkDeviceMemory msaa_memory = VK_NULL_HANDLE;
    VkImageView msaa_view = VK_NULL_HANDLE;
    // FE blur: [0] copy of the scene, [1] horizontal pass; the vertical pass writes colour_image.
    std::array<VkImage, 2> blur_images{};
    std::array<VkDeviceMemory, 2> blur_memory{};
    std::array<VkImageView, 2> blur_views{};
    VkSampler blur_sampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout blur_set_layout = VK_NULL_HANDLE;
    VkDescriptorPool blur_pool = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, 2> blur_sets{};
    VkPipelineLayout blur_layout = VK_NULL_HANDLE;
    VkPipeline blur_pipeline = VK_NULL_HANDLE;
    // Bicubic presentation upscale (Options::upscale): colour_image sampled into the swapchain
    // image through blur_set_layout / blur_layout. The pipeline follows the swapchain format.
    std::vector<VkImageView> image_views; // swapchain colour-attachment views, when supported
    bool swapchain_readable = false;      // transfer-source swapchain: Capture::window
    bool surface_capabilities2 = false;   // VK_KHR_get_surface_capabilities2 enabled (instance)
    bool full_screen_exclusive = false;   // VK_EXT_full_screen_exclusive enabled: swapchains say DISALLOWED
    VkDescriptorSet present_set = VK_NULL_HANDLE; // from blur_pool
    VkPipeline present_pipeline = VK_NULL_HANDLE;
    VkFormat present_format = VK_FORMAT_UNDEFINED;
    const char* present_path = "copy"; // last presentation: copy, reduce, nearest, linear or bicubic
    // SKATE3_GPU_TIMING diagnostic: per frame slot, timestamps at the frame start, the
    // presentation start and the end; averages go to stdout every 120 frames.
    VkQueryPool timing_pool = VK_NULL_HANDLE;
    std::array<bool, frames_in_flight> timing_written{};
    double timing_frame_ms = 0.0, timing_present_ms = 0.0;
    std::uint32_t timing_frames = 0;
    // The same print's CPU side: the time between draw calls and the time draw blocks in the
    // frame fence, the image acquire and the present call (the rest of the interval is host work).
    VkPresentModeKHR present_mode = VK_PRESENT_MODE_FIFO_KHR;
    std::chrono::steady_clock::time_point timing_last_draw{};
    double timing_interval_ms = 0.0, timing_fence_ms = 0.0, timing_acquire_ms = 0.0, timing_queue_present_ms = 0.0, timing_draw_ms = 0.0;
    std::uint32_t timing_intervals = 0;
    std::array<VkImage,4> bloom_images{};
    std::array<VkDeviceMemory,4> bloom_memory{};
    std::array<VkImageView,4> bloom_views{};
    std::array<Extent,4> bloom_sizes{};
    VkDescriptorSetLayout bloom_set_layout{};VkDescriptorPool bloom_pool{};VkPipelineLayout bloom_layout{};VkPipeline bloom_pipeline{};
    std::array<VkDescriptorSet,6> bloom_sets{};

    VkCommandPool command_pool = VK_NULL_HANDLE;
    std::array<VkCommandBuffer, frames_in_flight> commands{};
    std::array<VkSemaphore, frames_in_flight> image_available{};
    std::array<VkFence, frames_in_flight> in_flight{};
    std::uint32_t frame = 0;

    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline collision_pipeline = VK_NULL_HANDLE, lines_pipeline = VK_NULL_HANDLE;
    Buffer collision, lines, readback;
    VkPhysicalDeviceLimits limits{};
    // Per-frame debug lines: host-visible, persistently mapped, one per frame in flight.
    std::array<Buffer, frames_in_flight> debug_lines{};
    std::array<void*, frames_in_flight> debug_mapped{};
    std::array<Buffer, frames_in_flight> board_vertices{};
    // Dynamic shadows and deck occlusion (research/SHADOWS.md).
    VkFormat shadow_ds_format = VK_FORMAT_UNDEFINED;
    VkImage shadow_ds = VK_NULL_HANDLE;
    VkDeviceMemory shadow_ds_memory = VK_NULL_HANDLE;
    VkImageView shadow_ds_view = VK_NULL_HANDLE, shadow_depth_view = VK_NULL_HANDLE, shadow_stencil_view = VK_NULL_HANDLE;
    VkImage shadow_raw = VK_NULL_HANDLE, shadow_tile_image = VK_NULL_HANDLE, shadow_blurred = VK_NULL_HANDLE;
    VkDeviceMemory shadow_raw_memory = VK_NULL_HANDLE, shadow_tile_memory = VK_NULL_HANDLE, shadow_blurred_memory = VK_NULL_HANDLE;
    VkImageView shadow_raw_view = VK_NULL_HANDLE, shadow_tile_view = VK_NULL_HANDLE, shadow_blurred_view = VK_NULL_HANDLE;
    VkSampler shadow_point = VK_NULL_HANDLE, shadow_border = VK_NULL_HANDLE, board_sampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout shadow_alias_set_layout = VK_NULL_HANDLE, shadow_post_set_layout = VK_NULL_HANDLE;
    VkDescriptorPool shadow_pool = VK_NULL_HANDLE;
    VkDescriptorSet shadow_alias_set = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, 2> shadow_post_sets{}; // [0] raw atlas source, [1] blur tile source
    VkPipelineLayout shadow_alias_layout = VK_NULL_HANDLE, shadow_post_layout = VK_NULL_HANDLE;
    VkPipeline shadow_caster_pipeline = VK_NULL_HANDLE, shadow_alias_pipeline = VK_NULL_HANDLE, shadow_post_pipeline = VK_NULL_HANDLE;
    Buffer shadow_uniforms;
    void* shadow_uniform_mapped = nullptr;
    std::uint32_t model_vertex_first = 0, model_vertex_count = 0;

    // Visual map (converted .skate intermediate).
    struct Texture {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        std::shared_ptr<const assets::SkateTexture> original_pixels;
        std::uint64_t allocation_bytes=0;
    };
    using TextureCacheKey=std::tuple<std::string,std::uint32_t,std::uint32_t>;
    std::multimap<TextureCacheKey,Texture> retained_textures;
    std::uint64_t retained_texture_bytes=0;
    std::uint64_t retained_texture_limit=1536ull<<20;
    std::vector<Texture> textures; // [0] = 1x1 white
    std::vector<Texture> cube_textures; // [0] = 1x1 white cube, then VisualMapData::environment_textures
    std::vector<std::pair<std::uint32_t,std::uint32_t>> ui_sizes;
    std::vector<Texture> ui_textures; // [0] = white, then the original frontend RX2 textures
    std::vector<Texture> colour_lut_textures;
    std::vector<Texture> board_occlusion_textures; // [0] = white, [1] = board_occlusion once set
    std::array<VkSampler, 2> ui_samplers{};
    // 0 base repeat/aniso, 1 lightmap clamp bilinear mip 0, 2 environment cube (see map.frag)
    std::array<VkSampler, 4> samplers{};
    std::vector<BlendTriangle> blend_triangles;           // map blend triangles, sorted per frame
    std::array<Buffer, frames_in_flight> sorted_blend{};  // host-coherent, rewritten after its fence
    Buffer map_vertices, map_indices, map_materials;
    Buffer prop_vertices, prop_indices; // object dropper props (upload_dynamic_props)
    std::uint32_t map_opaque_indices = 0, map_blend_indices = 0;
    std::uint32_t map_total_opaque_indices = 0;
    std::uint32_t actor_opaque_first = 0, actor_opaque_indices = 0;
    std::uint32_t actor_blend_first = 0, actor_blend_indices = 0;
    std::uint32_t actor_opaque_casters = 0, actor_blend_casters = 0; // VisualMapData caster counts (no hat)
    std::uint32_t actor_hair_first = 0, actor_hair_indices = 0;
    std::uint32_t board_opaque_first = 0, board_opaque_indices = 0;
    std::uint32_t board_blend_first = 0, board_blend_indices = 0;
    // The opaque ranges above split where TU3's cull state changes (cull_runs; research/CULLING.md), drawn in order.
    std::vector<CullRun> map_opaque_runs, actor_opaque_runs, board_opaque_runs;
    VkDescriptorSetLayout map_set_layout = VK_NULL_HANDLE;
    VkDescriptorPool map_pool = VK_NULL_HANDLE;
    VkDescriptorSet map_set = VK_NULL_HANDLE;
    VkPipelineLayout map_layout = VK_NULL_HANDLE;
    VkPipelineCache map_pipeline_cache=VK_NULL_HANDLE;
    std::size_t map_texture_capacity=0,map_cube_capacity=0;
    struct RetainedMapPipelines {
        VkPipeline opaque{},blend{},hair_back{},hair_front{};
        VkPipelineLayout layout{};
        VkDescriptorSetLayout descriptors{};
    };
    std::map<std::pair<std::size_t,std::size_t>,RetainedMapPipelines> retained_map_pipelines;
    void destroy_retained_map_pipelines(RetainedMapPipelines& p){
        for(auto pipeline:{p.opaque,p.blend,p.hair_back,p.hair_front})if(pipeline)vkDestroyPipeline(device,pipeline,nullptr);
        if(p.layout)vkDestroyPipelineLayout(device,p.layout,nullptr);
        if(p.descriptors)vkDestroyDescriptorSetLayout(device,p.descriptors,nullptr);
        p={};
    }
    VkPipeline map_opaque_pipeline = VK_NULL_HANDLE, map_blend_pipeline = VK_NULL_HANDLE;
    VkPipeline hair_back_faces = VK_NULL_HANDLE, hair_front_faces = VK_NULL_HANDLE;
    VkDescriptorSetLayout ui_set_layout = VK_NULL_HANDLE;
    VkDescriptorPool ui_pool = VK_NULL_HANDLE;
    VkDescriptorSet ui_set = VK_NULL_HANDLE;
    VkPipelineLayout ui_layout = VK_NULL_HANDLE;
    VkPipeline ui_pipeline = VK_NULL_HANDLE;
    std::array<Buffer, frames_in_flight> ui_vertices{};
    VkPipelineLayout ribbon_layout = VK_NULL_HANDLE; // visual-indicator ribbons (set 0 = the APT texture table)
    VkPipeline ribbon_blend = VK_NULL_HANDLE, ribbon_add = VK_NULL_HANDLE;
    std::array<Buffer, frames_in_flight> ribbon_vertices{};

    Impl(NativeWindow w, std::uint32_t width, std::uint32_t height, Options o)
        : options(o), window(w), requested_width(width), requested_height(height) {}

    void create_instance() {
        std::vector<const char*> extensions{VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
        { // VK_EXT_full_screen_exclusive (device) needs it: the borderless window must not be promoted to exclusive fullscreen
            std::uint32_t n = 0;
            vkEnumerateInstanceExtensionProperties(nullptr, &n, nullptr);
            std::vector<VkExtensionProperties> available(n);
            vkEnumerateInstanceExtensionProperties(nullptr, &n, available.data());
            surface_capabilities2 = std::any_of(available.begin(), available.end(), [](const VkExtensionProperties& e) {
                return std::strcmp(e.extensionName, VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME) == 0;
            });
            if (surface_capabilities2) extensions.push_back(VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME);
        }
        std::vector<const char*> layers;
        if (options.validation) {
            std::uint32_t n = 0;
            vkEnumerateInstanceLayerProperties(&n, nullptr);
            std::vector<VkLayerProperties> available(n);
            vkEnumerateInstanceLayerProperties(&n, available.data());
            const bool found = std::any_of(available.begin(), available.end(), [](const VkLayerProperties& p) {
                return std::strcmp(p.layerName, "VK_LAYER_KHRONOS_validation") == 0;
            });
            if (found) {
                layers.push_back("VK_LAYER_KHRONOS_validation");
                extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
            } else {
                std::fprintf(stderr, "[viewer] validation requested but VK_LAYER_KHRONOS_validation is not installed\n");
                options.validation = false;
            }
        }
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.pApplicationName = "skate3_viewer (diagnostic)";
        app.apiVersion = VK_API_VERSION_1_3;
        VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        info.pApplicationInfo = &app;
        info.enabledExtensionCount = static_cast<std::uint32_t>(extensions.size());
        info.ppEnabledExtensionNames = extensions.data();
        info.enabledLayerCount = static_cast<std::uint32_t>(layers.size());
        info.ppEnabledLayerNames = layers.data();
        check(vkCreateInstance(&info, nullptr, &instance), "vkCreateInstance");

        if (options.validation) {
            VkDebugUtilsMessengerCreateInfoEXT m{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
            m.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
            m.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                            VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
            m.pfnUserCallback = debug_callback;
            m.pUserData = &validation_count;
            auto create = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
                vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT"));
            if (create) check(create(instance, &m, nullptr, &messenger), "vkCreateDebugUtilsMessengerEXT");
        }

        VkWin32SurfaceCreateInfoKHR s{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
        s.hinstance = static_cast<HINSTANCE>(window.hinstance);
        s.hwnd = static_cast<HWND>(window.hwnd);
        check(vkCreateWin32SurfaceKHR(instance, &s, nullptr, &surface), "vkCreateWin32SurfaceKHR");
    }

    void pick_device() {
        std::uint32_t n = 0;
        vkEnumeratePhysicalDevices(instance, &n, nullptr);
        std::vector<VkPhysicalDevice> devices(n);
        vkEnumeratePhysicalDevices(instance, &n, devices.data());
        int best_score = -1;
        for (VkPhysicalDevice d : devices) {
            VkPhysicalDeviceProperties props;
            vkGetPhysicalDeviceProperties(d, &props);
            if (props.apiVersion < VK_API_VERSION_1_3) continue;
            std::uint32_t qn = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, nullptr);
            std::vector<VkQueueFamilyProperties> families(qn);
            vkGetPhysicalDeviceQueueFamilyProperties(d, &qn, families.data());
            std::optional<std::uint32_t> family;
            for (std::uint32_t i = 0; i < qn && !family; ++i) {
                VkBool32 present = VK_FALSE;
                vkGetPhysicalDeviceSurfaceSupportKHR(d, i, surface, &present);
                if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) family = i;
            }
            if (!family) continue;
            const int score = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 2
                            : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 1 : 0;
            if (score > best_score) {
                best_score = score;
                physical = d;
                queue_family = *family;
                device_name = props.deviceName;
            }
        }
        if (!physical) throw std::runtime_error("Vulkan: no Vulkan 1.3 device with graphics+present support");
        vkGetPhysicalDeviceMemoryProperties(physical, &memory_properties);
        VkDeviceSize local_heap=0;
        for(std::uint32_t i=0;i<memory_properties.memoryHeapCount;++i)if(memory_properties.memoryHeaps[i].flags&VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)local_heap=std::max(local_heap,memory_properties.memoryHeaps[i].size);
        if(local_heap)retained_texture_limit=std::min<std::uint64_t>(retained_texture_limit,local_heap/4);

        const float priority = 1.f;
        VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        q.queueFamilyIndex = queue_family;
        q.queueCount = 1;
        q.pQueuePriorities = &priority;
        VkPhysicalDeviceVulkan13Features v13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        v13.dynamicRendering = VK_TRUE;
        v13.synchronization2 = VK_TRUE;
        v13.shaderDemoteToHelperInvocation = VK_TRUE; // glslc lowers `discard` to demote for vulkan1.3
        // Visual map: one large texture array indexed per material.
        VkPhysicalDeviceVulkan12Features v12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        VkPhysicalDeviceFeatures2 supported{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        supported.pNext = &v12;
        vkGetPhysicalDeviceFeatures2(physical, &supported);
        if (!v12.runtimeDescriptorArray || !v12.shaderSampledImageArrayNonUniformIndexing || !supported.features.samplerAnisotropy)
            throw std::runtime_error("Vulkan: device lacks descriptor indexing or sampler anisotropy");
        v12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        v12.descriptorIndexing = VK_TRUE;
        v12.runtimeDescriptorArray = VK_TRUE;
        v12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
        v12.pNext = &v13;
        VkPhysicalDeviceFeatures2 enabled{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        enabled.features.samplerAnisotropy = VK_TRUE;
        enabled.pNext = &v12;
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(physical, &props);
        limits = props.limits;
        // Largest supported power of two not above the request, for colour and depth together.
        const VkSampleCountFlags supported_samples = limits.framebufferColorSampleCounts & limits.framebufferDepthSampleCounts;
        for (std::uint32_t c = std::bit_floor(std::clamp(options.msaa_samples, 1u, 64u)); c > 1; c >>= 1)
            if (supported_samples & c) { samples = static_cast<VkSampleCountFlagBits>(c); break; }
        std::vector<const char*> device_extensions{VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        if (surface_capabilities2) {
            std::uint32_t extension_count = 0;
            vkEnumerateDeviceExtensionProperties(physical, nullptr, &extension_count, nullptr);
            std::vector<VkExtensionProperties> available(extension_count);
            vkEnumerateDeviceExtensionProperties(physical, nullptr, &extension_count, available.data());
            full_screen_exclusive = std::any_of(available.begin(), available.end(), [](const VkExtensionProperties& e) {
                return std::strcmp(e.extensionName, VK_EXT_FULL_SCREEN_EXCLUSIVE_EXTENSION_NAME) == 0;
            });
            if (full_screen_exclusive) device_extensions.push_back(VK_EXT_FULL_SCREEN_EXCLUSIVE_EXTENSION_NAME);
        }
        VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        info.pNext = &enabled;
        info.queueCreateInfoCount = 1;
        info.pQueueCreateInfos = &q;
        info.enabledExtensionCount = static_cast<std::uint32_t>(device_extensions.size());
        info.ppEnabledExtensionNames = device_extensions.data();
        check(vkCreateDevice(physical, &info, nullptr, &device), "vkCreateDevice");
        vkGetDeviceQueue(device, queue_family, 0, &queue);
        std::cout << "FULLSCREEN_EXCLUSIVE " << (full_screen_exclusive ? "disallowed" : "not controllable (no VK_EXT_full_screen_exclusive)") << '\n';
    }

    std::uint32_t memory_type(std::uint32_t bits, VkMemoryPropertyFlags wanted) const {
        for (std::uint32_t i = 0; i < memory_properties.memoryTypeCount; ++i)
            if ((bits & (1u << i)) && (memory_properties.memoryTypes[i].propertyFlags & wanted) == wanted) return i;
        throw std::runtime_error("Vulkan: no suitable memory type");
    }

    Buffer make_buffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props) {
        Buffer b;
        b.size = size;
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = size;
        info.usage = usage;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        check(vkCreateBuffer(device, &info, nullptr, &b.buffer), "vkCreateBuffer");
        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements(device, b.buffer, &req);
        VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = memory_type(req.memoryTypeBits, props);
        check(vkAllocateMemory(device, &alloc, nullptr, &b.memory), "vkAllocateMemory(buffer)");
        check(vkBindBufferMemory(device, b.buffer, b.memory, 0), "vkBindBufferMemory");
        return b;
    }

    void destroy(Buffer& b) {
        if (b.buffer) vkDestroyBuffer(device, b.buffer, nullptr);
        if (b.memory) vkFreeMemory(device, b.memory, nullptr);
        b = {};
    }

    template <class F> void one_time_submit(F&& record) {
        VkCommandBufferAllocateInfo a{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        a.commandPool = command_pool;
        a.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        a.commandBufferCount = 1;
        VkCommandBuffer cb;
        check(vkAllocateCommandBuffers(device, &a, &cb), "vkAllocateCommandBuffers(upload)");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cb, &begin);
        record(cb);
        vkEndCommandBuffer(cb);
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cb;
        check(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE), "vkQueueSubmit(upload)");
        check(vkQueueWaitIdle(queue), "vkQueueWaitIdle(upload)");
        vkFreeCommandBuffers(device, command_pool, 1, &cb);
    }

    void upload(Buffer& target, const void* data, VkDeviceSize size, std::uint32_t count,
                VkBufferUsageFlags usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, const std::function<void()>& progress = {}) {
        vkDeviceWaitIdle(device);
        destroy(target);
        if (size == 0) return;
        target = make_buffer(size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        target.count = count;
        const VkDeviceSize limit=progress?(16ull<<20):size;
        for(VkDeviceSize offset=0;offset<size;){
            const VkDeviceSize bytes=std::min(limit,size-offset);
            Buffer staging=make_buffer(bytes,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            void* mapped=nullptr;
            check(vkMapMemory(device,staging.memory,0,bytes,0,&mapped),"vkMapMemory(staging)");
            std::memcpy(mapped,static_cast<const std::uint8_t*>(data)+offset,static_cast<std::size_t>(bytes));
            vkUnmapMemory(device,staging.memory);
            one_time_submit([&](VkCommandBuffer cb){VkBufferCopy region{0,offset,bytes};vkCmdCopyBuffer(cb,staging.buffer,target.buffer,1,&region);});
            destroy(staging);offset+=bytes;
            if(progress)progress();
        }
    }

    void create_frames() {
        VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pool.queueFamilyIndex = queue_family;
        check(vkCreateCommandPool(device, &pool, nullptr, &command_pool), "vkCreateCommandPool");
        VkCommandBufferAllocateInfo a{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        a.commandPool = command_pool;
        a.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        a.commandBufferCount = frames_in_flight;
        check(vkAllocateCommandBuffers(device, &a, commands.data()), "vkAllocateCommandBuffers");
        VkSemaphoreCreateInfo s{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkFenceCreateInfo f{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        f.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        for (std::uint32_t i = 0; i < frames_in_flight; ++i) {
            check(vkCreateSemaphore(device, &s, nullptr, &image_available[i]), "vkCreateSemaphore");
            check(vkCreateFence(device, &f, nullptr, &in_flight[i]), "vkCreateFence");
        }
    }

    void destroy_swapchain_resources() {
        for (VkSemaphore s : render_finished) vkDestroySemaphore(device, s, nullptr);
        render_finished.clear();
        for (VkImageView v : image_views) vkDestroyImageView(device, v, nullptr);
        image_views.clear();
        images.clear();
    }

    void destroy_image(VkImage& image, VkDeviceMemory& memory, VkImageView& view) {
        if (view) vkDestroyImageView(device, view, nullptr);
        if (image) vkDestroyImage(device, image, nullptr);
        if (memory) vkFreeMemory(device, memory, nullptr);
        view = VK_NULL_HANDLE;
        image = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
    }

    void destroy_render_targets() {
        for(std::size_t i=0;i<4;++i)destroy_image(bloom_images[i],bloom_memory[i],bloom_views[i]);
        for (std::size_t i = 0; i < blur_images.size(); ++i) destroy_image(blur_images[i], blur_memory[i], blur_views[i]);
        destroy_image(colour_image, colour_memory, colour_view);
        destroy_image(msaa_image, msaa_memory, msaa_view);
        destroy_image(depth_image, depth_memory, depth_view);
        render_size = {};
    }

    void make_image(Extent size, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                    VkImage& image, VkDeviceMemory& memory, VkImageView& view,
                    VkSampleCountFlagBits image_samples = VK_SAMPLE_COUNT_1_BIT) {
        VkImageCreateInfo d{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        d.imageType = VK_IMAGE_TYPE_2D;
        d.format = format;
        d.extent = {size.width, size.height, 1};
        d.mipLevels = 1;
        d.arrayLayers = 1;
        d.samples = image_samples;
        d.tiling = VK_IMAGE_TILING_OPTIMAL;
        d.usage = usage;
        check(vkCreateImage(device, &d, nullptr, &image), "vkCreateImage(render target)");
        VkMemoryRequirements req;
        vkGetImageMemoryRequirements(device, image, &req);
        VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = memory_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        check(vkAllocateMemory(device, &alloc, nullptr, &memory), "vkAllocateMemory(render target)");
        check(vkBindImageMemory(device, image, memory, 0), "vkBindImageMemory(render target)");
        VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        v.image = image;
        v.viewType = VK_IMAGE_VIEW_TYPE_2D;
        v.format = format;
        v.subresourceRange = {aspect, 0, 1, 0, 1};
        check(vkCreateImageView(device, &v, nullptr, &view), "vkCreateImageView(render target)");
    }

    // Recreates the internal targets when the resolution policy asks for a new size.
    void ensure_render_targets() {
        const Extent want = internal_extent(options.resolution, {extent.width, extent.height});
        if (want.width == render_size.width && want.height == render_size.height && colour_image) return;
        vkDeviceWaitIdle(device);
        destroy_render_targets();
        make_image(want, render_format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                   VK_IMAGE_ASPECT_COLOR_BIT, colour_image, colour_memory, colour_view);
        if (samples != VK_SAMPLE_COUNT_1_BIT)
            make_image(want, render_format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT,
                       VK_IMAGE_ASPECT_COLOR_BIT, msaa_image, msaa_memory, msaa_view, samples);
        make_image(want, depth_format, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT,
                   depth_image, depth_memory, depth_view, samples);
        for (std::size_t i = 0; i < blur_images.size(); ++i)
            make_image(want, render_format,
                       VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                       VK_IMAGE_ASPECT_COLOR_BIT, blur_images[i], blur_memory[i], blur_views[i]);
        for (std::size_t i = 0; i <= blur_sets.size(); ++i) { // [2]: the presentation upscale reads colour_image
            const bool present = i == blur_sets.size();
            const VkDescriptorImageInfo image{blur_sampler, present ? colour_view : blur_views[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            write.dstSet = present ? present_set : blur_sets[i];
            write.descriptorCount = 1;
            write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            write.pImageInfo = &image;
            vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
        }
        for(std::size_t i=0;i<4;++i){const std::uint32_t divisor=i<2?4u:16u;bloom_sizes[i]={std::max(1u,want.width/divisor),std::max(1u,want.height/divisor)};
            make_image(bloom_sizes[i],render_format,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT,bloom_images[i],bloom_memory[i],bloom_views[i]);}
        const VkImageView sources[6][2]={{colour_view,colour_view},{bloom_views[0],bloom_views[0]},
          {bloom_views[2],bloom_views[2]},{bloom_views[3],bloom_views[3]},{bloom_views[1],bloom_views[2]},{colour_view,bloom_views[0]}};
        for(std::size_t i=0;i<6;++i)for(std::uint32_t b=0;b<3;++b){const VkDescriptorImageInfo image{blur_sampler,b==2?colour_lut_textures.back().view:sources[i][b],VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};write.dstSet=bloom_sets[i];write.dstBinding=b;write.descriptorCount=1;write.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;write.pImageInfo=&image;vkUpdateDescriptorSets(device,1,&write,0,nullptr);}
        render_size = want;
    }

    // Returns false when the surface currently has zero area.
    bool create_swapchain() {
        VkSurfaceCapabilitiesKHR caps;
        check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, surface, &caps), "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
        VkExtent2D e = caps.currentExtent;
        if (e.width == 0xffffffffu) {
            e.width = std::clamp(requested_width, caps.minImageExtent.width, caps.maxImageExtent.width);
            e.height = std::clamp(requested_height, caps.minImageExtent.height, caps.maxImageExtent.height);
        }
        if (e.width == 0 || e.height == 0) return false;

        std::uint32_t n = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &n, nullptr);
        std::vector<VkSurfaceFormatKHR> formats(n);
        vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &n, formats.data());
        // UNORM swapchain: the internal image is blitted without a colour-space change.
        VkSurfaceFormatKHR chosen = formats.front();
        for (const auto& f : formats)
            if ((f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) &&
                f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                chosen = f;
                break;
            }
        colour_format = chosen.format;
        VkFormatProperties blit{};
        vkGetPhysicalDeviceFormatProperties(physical, colour_format, &blit);
        if (!(blit.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT) ||
            !(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT))
            throw std::runtime_error("Vulkan: swapchain cannot be a blit destination; presentation unavailable");

        VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
        vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface, &n, nullptr);
        std::vector<VkPresentModeKHR> modes(n);
        vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface, &n, modes.data());
        // Uncapped: IMMEDIATE, else MAILBOX. In a visible 2560x1377 window (RTX 4070 Ti SUPER, 2026-11-03) IMMEDIATE ran
        // 346 fps against MAILBOX's 332 at native resolution; windowed presentation goes through the compositor either way.
        if (!options.vsync) {
            for (VkPresentModeKHR m : modes)
                if (m == VK_PRESENT_MODE_IMMEDIATE_KHR || (m == VK_PRESENT_MODE_MAILBOX_KHR && mode == VK_PRESENT_MODE_FIFO_KHR))
                    mode = m;
        }
        // SKATE3_PRESENT_MODE=fifo|fifo_relaxed|mailbox|immediate: diagnostic override when the surface supports it.
        char* forced = nullptr;
        std::size_t forced_length = 0;
        if (_dupenv_s(&forced, &forced_length, "SKATE3_PRESENT_MODE") == 0 && forced && *forced) {
            const std::string name = forced;
            const VkPresentModeKHR want = name == "immediate" ? VK_PRESENT_MODE_IMMEDIATE_KHR : name == "mailbox" ? VK_PRESENT_MODE_MAILBOX_KHR
                                        : name == "fifo_relaxed" ? VK_PRESENT_MODE_FIFO_RELAXED_KHR : VK_PRESENT_MODE_FIFO_KHR;
            const bool supported = std::find(modes.begin(), modes.end(), want) != modes.end();
            if (supported) mode = want;
            std::cout << "PRESENT_MODE override " << name << (supported ? " applied" : " unsupported") << " (surface modes";
            for (VkPresentModeKHR m : modes) std::cout << ' ' << static_cast<int>(m);
            std::cout << ")\n";
        }
        std::free(forced);

        // The swapchain is presentation only: nothing renders into it directly.
        VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        info.surface = surface;
        // A borderless window covering its monitor (Alt+Enter) stays a window: the driver may not switch to exclusive fullscreen.
        VkSurfaceFullScreenExclusiveInfoEXT no_exclusive{VK_STRUCTURE_TYPE_SURFACE_FULL_SCREEN_EXCLUSIVE_INFO_EXT};
        no_exclusive.fullScreenExclusive = VK_FULL_SCREEN_EXCLUSIVE_DISALLOWED_EXT;
        if (full_screen_exclusive) info.pNext = &no_exclusive;
        // Uncapped modes get one more image: the compositor holds the shown (and the queued) image, and every frame's GPU work
        // waits for a free one (image_available gates the whole command buffer), so with minImageCount + 1 the GPU stalled.
        // SKATE3_SWAPCHAIN_IMAGES=N overrides the request (diagnostic).
        std::uint32_t image_request = caps.minImageCount + (mode == VK_PRESENT_MODE_FIFO_KHR || mode == VK_PRESENT_MODE_FIFO_RELAXED_KHR ? 1u : 2u);
        char* images_env = nullptr;
        std::size_t images_env_length = 0;
        if (_dupenv_s(&images_env, &images_env_length, "SKATE3_SWAPCHAIN_IMAGES") == 0 && images_env && *images_env)
            image_request = static_cast<std::uint32_t>(std::max(1, std::atoi(images_env)));
        std::free(images_env);
        image_request = std::max(image_request, caps.minImageCount);
        info.minImageCount = caps.maxImageCount ? std::min(image_request, caps.maxImageCount) : image_request;
        info.imageFormat = chosen.format;
        info.imageColorSpace = chosen.colorSpace;
        info.imageExtent = e;
        info.imageArrayLayers = 1;
        info.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        // We present by blit or by the bicubic upscale pass (a colour attachment);
        // installed overlays may also render into acquired images. Transfer source
        // only serves Capture::window.
        info.imageUsage |= caps.supportedUsageFlags & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        swapchain_readable = (info.imageUsage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
        info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        info.preTransform = caps.currentTransform;
        info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        info.presentMode = present_mode = mode;
        info.clipped = VK_TRUE;
        VkSwapchainKHR old = swapchain;
        info.oldSwapchain = old;
        check(vkCreateSwapchainKHR(device, &info, nullptr, &swapchain), "vkCreateSwapchainKHR");
        if (old) vkDestroySwapchainKHR(device, old, nullptr);
        extent = e;

        vkGetSwapchainImagesKHR(device, swapchain, &n, nullptr);
        images.resize(n);
        vkGetSwapchainImagesKHR(device, swapchain, &n, images.data());
        if (info.imageUsage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)
            for (VkImage image : images) image_views.push_back(make_view(image, colour_format, VK_IMAGE_ASPECT_COLOR_BIT));
        VkSemaphoreCreateInfo s{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for (std::size_t i = 0; i < images.size(); ++i) {
            VkSemaphore done;
            check(vkCreateSemaphore(device, &s, nullptr, &done), "vkCreateSemaphore(render_finished)");
            render_finished.push_back(done);
        }
        return true;
    }

    bool recreate_swapchain() {
        vkDeviceWaitIdle(device);
        destroy_swapchain_resources();
        ++recreations;
        swapchain_dirty = false;
        if (!create_swapchain()) {
            swapchain_dirty = true; // try again once the window has area
            return false;
        }
        return true;
    }

    VkShaderModule module(std::span<const std::uint32_t> code) {
        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize = code.size_bytes();
        info.pCode = code.data();
        VkShaderModule m;
        check(vkCreateShaderModule(device, &info, nullptr, &m), "vkCreateShaderModule");
        return m;
    }

    VkPipeline make_pipeline(std::span<const std::uint32_t> vs, std::span<const std::uint32_t> fs,
                             const VkVertexInputBindingDescription& binding,
                             std::span<const VkVertexInputAttributeDescription> attributes,
                             VkPrimitiveTopology topology, bool depth_write, bool dynamic_depth_test,
                             VkPipelineLayout pipeline_layout = VK_NULL_HANDLE, bool alpha_blend = false,
                             bool scene = true, VkCullModeFlags cull = VK_CULL_MODE_NONE,
                             bool hair_blend = false, VkPipelineCache cache=VK_NULL_HANDLE, bool dynamic_cull = false,
                             bool additive = false) {
        VkShaderModule v = module(vs), f = module(fs);
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, v, "main", nullptr};
        stages[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, f, "main", nullptr};
        VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        input.vertexBindingDescriptionCount = 1;
        input.pVertexBindingDescriptions = &binding;
        input.vertexAttributeDescriptionCount = static_cast<std::uint32_t>(attributes.size());
        input.pVertexAttributeDescriptions = attributes.data();
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology = topology;
        VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewport.viewportCount = 1;
        viewport.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.cullMode = cull; // generic/collision paths remain uncull(ed); dynamic_cull: set per draw (vkCmdSetCullMode)
        // With the projection's Y flip, VK_FRONT_FACE_COUNTER_CLOCKWISE classifies
        // triangles whose authored corners are CCW in right-handed view space as front.
        // TU3's Xenos cullmode 5 (removes window-space CW triangles) is VK_CULL_MODE_BACK_BIT here, 6 is FRONT (research/CULLING.md).
        raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        raster.lineWidth = 1.f;
        // Scene pipelines draw into the multisampled pass; the UI draws after the
        // resolve, single-sampled and without a depth attachment.
        VkPipelineMultisampleStateCreateInfo msaa{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        msaa.rasterizationSamples = scene ? samples : VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        depth.depthTestEnable = VK_TRUE;
        depth.depthWriteEnable = depth_write ? VK_TRUE : VK_FALSE;
        depth.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL; // reverse-Z
        VkPipelineColorBlendAttachmentState blend{};
        blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        if (alpha_blend) {
            blend.blendEnable = VK_TRUE;
            blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            blend.colorBlendOp = VK_BLEND_OP_ADD;
            blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            blend.alphaBlendOp = VK_BLEND_OP_ADD;
        }
        if (additive) {
            blend.blendEnable = VK_TRUE;
            blend.srcColorBlendFactor = blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
            blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
            blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            blend.colorBlendOp = blend.alphaBlendOp = VK_BLEND_OP_ADD;
        }
        if(hair_blend) {
            blend.srcAlphaBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;
            blend.colorWriteMask=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT;
        }
        VkPipelineColorBlendStateCreateInfo colour{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        colour.attachmentCount = 1;
        colour.pAttachments = &blend;
        std::vector<VkDynamicState> dynamic{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        if (dynamic_depth_test) dynamic.push_back(VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE);
        if (dynamic_cull) dynamic.push_back(VK_DYNAMIC_STATE_CULL_MODE); // core in Vulkan 1.3
        VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dyn.dynamicStateCount = static_cast<std::uint32_t>(dynamic.size());
        dyn.pDynamicStates = dynamic.data();
        VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        rendering.colorAttachmentCount = 1;
        const VkFormat attachment_format = render_format; // internal target, not the swapchain
        rendering.pColorAttachmentFormats = &attachment_format;
        rendering.depthAttachmentFormat = scene ? depth_format : VK_FORMAT_UNDEFINED;

        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        info.pNext = &rendering;
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &input;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &viewport;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &msaa;
        info.pDepthStencilState = &depth;
        info.pColorBlendState = &colour;
        info.pDynamicState = &dyn;
        info.layout = pipeline_layout ? pipeline_layout : layout;
        VkPipeline pipeline;
        const VkResult r = vkCreateGraphicsPipelines(device, cache, 1, &info, nullptr, &pipeline);
        vkDestroyShaderModule(device, v, nullptr);
        vkDestroyShaderModule(device, f, nullptr);
        check(r, "vkCreateGraphicsPipelines");
        return pipeline;
    }

    void create_pipelines() {
        VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PushConstants)};
        VkPipelineLayoutCreateInfo l{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        l.pushConstantRangeCount = 1;
        l.pPushConstantRanges = &range;
        check(vkCreatePipelineLayout(device, &l, nullptr, &layout), "vkCreatePipelineLayout");

        const VkVertexInputBindingDescription cb{0, sizeof(CollisionVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        const VkVertexInputAttributeDescription ca[] = {
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(CollisionVertex, position)},
            {1, 0, VK_FORMAT_R32G32B32_UINT, offsetof(CollisionVertex, surface_group)}};
        collision_pipeline = make_pipeline(collision_vert_spv, collision_frag_spv, cb, ca,
                                           VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, true, false);
        const VkVertexInputBindingDescription lb{0, sizeof(LineVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        const VkVertexInputAttributeDescription la[] = {
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(LineVertex, position)},
            {1, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(LineVertex, rgba)}};
        lines_pipeline = make_pipeline(lines_vert_spv, lines_frag_spv, lb, la,
                                       VK_PRIMITIVE_TOPOLOGY_LINE_LIST, false, true);
        create_blur_pipeline();
        create_bloom_pipeline();
        create_shadow_resources();
        char* timing = nullptr;
        std::size_t timing_length = 0;
        if (_dupenv_s(&timing, &timing_length, "SKATE3_GPU_TIMING") == 0 && timing && *timing && *timing != '0') {
            if (limits.timestampComputeAndGraphics) {
                VkQueryPoolCreateInfo q{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
                q.queryType = VK_QUERY_TYPE_TIMESTAMP;
                q.queryCount = frames_in_flight * 3;
                check(vkCreateQueryPool(device, &q, nullptr, &timing_pool), "vkCreateQueryPool(GPU timing)");
            } else std::cout << "GPU_TIMING unavailable: no graphics-queue timestamps\n";
        }
        std::free(timing);
    }

    // SKATE3_GPU_TIMING: the frame slot's previous timestamps (its fence has signalled).
    void read_timing() {
        if (!timing_pool || !timing_written[frame]) return;
        std::array<std::uint64_t, 3> t{};
        if (vkGetQueryPoolResults(device, timing_pool, frame * 3, 3, sizeof t, t.data(), sizeof(std::uint64_t),
                                  VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) return;
        const double ms = static_cast<double>(limits.timestampPeriod) * 1e-6;
        timing_frame_ms += static_cast<double>(t[2] - t[0]) * ms;
        timing_present_ms += static_cast<double>(t[2] - t[1]) * ms;
        if (++timing_frames < 120) return;
        std::cout << "GPU_TIMING frame_ms " << timing_frame_ms / timing_frames << " present_ms " << timing_present_ms / timing_frames
                  << " present " << present_path << ' ' << render_size.width << 'x' << render_size.height << " -> " << extent.width << 'x'
                  << extent.height << '\n';
        timing_frame_ms = timing_present_ms = 0.0;
        timing_frames = 0;
        if (!timing_intervals) return;
        const double n = timing_intervals;
        const char* mode = present_mode == VK_PRESENT_MODE_MAILBOX_KHR ? "mailbox" : present_mode == VK_PRESENT_MODE_IMMEDIATE_KHR ? "immediate"
                         : present_mode == VK_PRESENT_MODE_FIFO_RELAXED_KHR ? "fifo_relaxed" : "fifo";
        std::cout << "FRAME_TIMING interval_ms " << timing_interval_ms / n << " (" << 1000.0 * n / timing_interval_ms << " fps) draw_ms "
                  << timing_draw_ms / n << " fence_ms " << timing_fence_ms / n << " acquire_ms " << timing_acquire_ms / n
                  << " queue_present_ms " << timing_queue_present_ms / n << " host_ms " << (timing_interval_ms - timing_draw_ms) / n
                  << " mode " << mode << " images " << images.size() << '\n';
        timing_interval_ms = timing_fence_ms = timing_acquire_ms = timing_queue_present_ms = timing_draw_ms = 0.0;
        timing_intervals = 0;
    }

    // ---- Skate 3 dynamic shadows (research/SHADOWS.md) ----
    bool depth_stencil_sampleable(VkFormat f) const {
        VkFormatProperties props{};
        vkGetPhysicalDeviceFormatProperties(physical, f, &props);
        const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        return (props.optimalTilingFeatures & need) == need;
    }

    VkImageView make_view(VkImage image, VkFormat format, VkImageAspectFlags aspect) {
        VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        v.image = image;
        v.viewType = VK_IMAGE_VIEW_TYPE_2D;
        v.format = format;
        v.subresourceRange = {aspect, 0, 1, 0, 1};
        VkImageView view;
        check(vkCreateImageView(device, &v, nullptr, &view), "vkCreateImageView(shadow)");
        return view;
    }

    VkPipeline make_shadow_fullscreen(std::span<const std::uint32_t> fs, VkPipelineLayout pipeline_layout, VkFormat format) {
        const VkShaderModule v = module(shadow_quad_vert_spv), f = module(fs);
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, v, "main", nullptr};
        stages[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, f, "main", nullptr};
        VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewport.viewportCount = viewport.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.cullMode = VK_CULL_MODE_NONE;
        raster.lineWidth = 1.f;
        VkPipelineMultisampleStateCreateInfo msaa{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        msaa.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState blend{};
        blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo colour{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        colour.attachmentCount = 1;
        colour.pAttachments = &blend;
        const VkDynamicState dynamic[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dyn.dynamicStateCount = 2;
        dyn.pDynamicStates = dynamic;
        VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachmentFormats = &format;
        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        info.pNext = &rendering;
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &input;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &viewport;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &msaa;
        info.pColorBlendState = &colour;
        info.pDynamicState = &dyn;
        info.layout = pipeline_layout;
        VkPipeline pipeline;
        const VkResult r = vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline);
        vkDestroyShaderModule(device, v, nullptr);
        vkDestroyShaderModule(device, f, nullptr);
        check(r, "vkCreateGraphicsPipelines(shadow post)");
        return pipeline;
    }

    void create_shadow_resources() {
        // The game's atlas is D24S8 (0x2D200196). D32S8 is the fallback where D24S8
        // cannot be sampled; the alias pass quantises it to 24 bits either way.
        if (depth_stencil_sampleable(VK_FORMAT_D24_UNORM_S8_UINT)) shadow_ds_format = VK_FORMAT_D24_UNORM_S8_UINT;
        else if (depth_stencil_sampleable(VK_FORMAT_D32_SFLOAT_S8_UINT)) shadow_ds_format = VK_FORMAT_D32_SFLOAT_S8_UINT;
        else throw std::runtime_error("Vulkan: no sampleable depth/stencil format for the shadow atlas");
        const Extent atlas{shadow_atlas_width, shadow_tile}, tile{shadow_tile, shadow_tile};
        make_image(atlas, shadow_ds_format, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                   VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, shadow_ds, shadow_ds_memory, shadow_ds_view);
        shadow_depth_view = make_view(shadow_ds, shadow_ds_format, VK_IMAGE_ASPECT_DEPTH_BIT);
        shadow_stencil_view = make_view(shadow_ds, shadow_ds_format, VK_IMAGE_ASPECT_STENCIL_BIT);
        const VkImageUsageFlags colour_use = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        make_image(atlas, shadow_raw_format, colour_use, VK_IMAGE_ASPECT_COLOR_BIT, shadow_raw, shadow_raw_memory, shadow_raw_view);
        make_image(tile, shadow_blur_format, colour_use, VK_IMAGE_ASPECT_COLOR_BIT, shadow_tile_image, shadow_tile_memory, shadow_tile_view);
        make_image(atlas, shadow_blur_format, colour_use, VK_IMAGE_ASPECT_COLOR_BIT, shadow_blurred, shadow_blurred_memory, shadow_blurred_view);

        VkSamplerCreateInfo point{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        point.magFilter = point.minFilter = VK_FILTER_NEAREST;
        point.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        point.addressModeU = point.addressModeV = point.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        check(vkCreateSampler(device, &point, nullptr, &shadow_point), "vkCreateSampler(shadow point)");
        VkSamplerCreateInfo border = point;
        // Blurred atlas receiver: interpolate coverage between texels (INFERRED).
        // Raw depth PCF and blur taps retain their separate point sampler.
        border.magFilter = border.minFilter = VK_FILTER_LINEAR;
        border.addressModeU = border.addressModeV = border.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        border.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
        check(vkCreateSampler(device, &border, nullptr, &shadow_border), "vkCreateSampler(shadow border)");
        VkSamplerCreateInfo board = point;
        board.magFilter = board.minFilter = VK_FILTER_LINEAR;
        check(vkCreateSampler(device, &board, nullptr, &board_sampler), "vkCreateSampler(board occlusion)");

        const VkDescriptorSetLayoutBinding alias_bindings[] = {
            {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {2, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
        VkDescriptorSetLayoutCreateInfo set_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        set_info.bindingCount = 3;
        set_info.pBindings = alias_bindings;
        check(vkCreateDescriptorSetLayout(device, &set_info, nullptr, &shadow_alias_set_layout), "vkCreateDescriptorSetLayout(shadow alias)");
        const VkDescriptorSetLayoutBinding post_bindings[] = {
            {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
        set_info.bindingCount = 2;
        set_info.pBindings = post_bindings;
        check(vkCreateDescriptorSetLayout(device, &set_info, nullptr, &shadow_post_set_layout), "vkCreateDescriptorSetLayout(shadow post)");
        const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 4}, {VK_DESCRIPTOR_TYPE_SAMPLER, 3}};
        VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pool_info.maxSets = 3;
        pool_info.poolSizeCount = 2;
        pool_info.pPoolSizes = sizes;
        check(vkCreateDescriptorPool(device, &pool_info, nullptr, &shadow_pool), "vkCreateDescriptorPool(shadow)");
        const VkDescriptorSetLayout set_layouts[] = {shadow_alias_set_layout, shadow_post_set_layout, shadow_post_set_layout};
        VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        allocate.descriptorPool = shadow_pool;
        allocate.descriptorSetCount = 3;
        allocate.pSetLayouts = set_layouts;
        VkDescriptorSet sets[3];
        check(vkAllocateDescriptorSets(device, &allocate, sets), "vkAllocateDescriptorSets(shadow)");
        shadow_alias_set = sets[0];
        shadow_post_sets = {sets[1], sets[2]};
        const VkDescriptorImageInfo depth_info{VK_NULL_HANDLE, shadow_depth_view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
        const VkDescriptorImageInfo stencil_info{VK_NULL_HANDLE, shadow_stencil_view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
        const VkDescriptorImageInfo point_info{shadow_point, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
        const VkDescriptorImageInfo raw_info{VK_NULL_HANDLE, shadow_raw_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        const VkDescriptorImageInfo tile_info{VK_NULL_HANDLE, shadow_tile_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        const auto write = [](VkDescriptorSet set, std::uint32_t binding, VkDescriptorType type, const VkDescriptorImageInfo* info) {
            return VkWriteDescriptorSet{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, binding, 0, 1, type, info, nullptr, nullptr};
        };
        const VkWriteDescriptorSet writes[] = {
            write(shadow_alias_set, 0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &depth_info),
            write(shadow_alias_set, 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &stencil_info),
            write(shadow_alias_set, 2, VK_DESCRIPTOR_TYPE_SAMPLER, &point_info),
            write(shadow_post_sets[0], 0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &raw_info),
            write(shadow_post_sets[0], 1, VK_DESCRIPTOR_TYPE_SAMPLER, &point_info),
            write(shadow_post_sets[1], 0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &tile_info),
            write(shadow_post_sets[1], 1, VK_DESCRIPTOR_TYPE_SAMPLER, &point_info)};
        vkUpdateDescriptorSets(device, static_cast<std::uint32_t>(std::size(writes)), writes, 0, nullptr);

        VkPipelineLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layout_info.setLayoutCount = 1;
        layout_info.pSetLayouts = &shadow_alias_set_layout;
        check(vkCreatePipelineLayout(device, &layout_info, nullptr, &shadow_alias_layout), "vkCreatePipelineLayout(shadow alias)");
        const VkPushConstantRange post_range{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(ShadowPostPush)};
        layout_info.pSetLayouts = &shadow_post_set_layout;
        layout_info.pushConstantRangeCount = 1;
        layout_info.pPushConstantRanges = &post_range;
        check(vkCreatePipelineLayout(device, &layout_info, nullptr, &shadow_post_layout), "vkCreatePipelineLayout(shadow post)");
        shadow_alias_pipeline = make_shadow_fullscreen(shadow_alias_frag_spv, shadow_alias_layout, shadow_raw_format);
        shadow_post_pipeline = make_shadow_fullscreen(shadow_post_frag_spv, shadow_post_layout, shadow_blur_format);
        create_shadow_caster_pipeline();

        shadow_uniforms = make_buffer(shadow_uniform_stride * frames_in_flight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        check(vkMapMemory(device, shadow_uniforms.memory, 0, VK_WHOLE_SIZE, 0, &shadow_uniform_mapped), "vkMapMemory(shadow uniforms)");
        std::memset(shadow_uniform_mapped, 0, static_cast<std::size_t>(shadow_uniform_stride * frames_in_flight));
        upload_textures({}, false, false, &colour_lut_textures);
        upload_textures({}, false, false, &board_occlusion_textures); // [0] = white until the retail sprite is set
    }

    void create_shadow_caster_pipeline() {
        const VkShaderModule v = module(shadow_caster_vert_spv);
        const VkPipelineShaderStageCreateInfo stage{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
                                                    VK_SHADER_STAGE_VERTEX_BIT, v, "main", nullptr};
        const VkVertexInputBindingDescription binding{0, sizeof(assets::SkateVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        const VkVertexInputAttributeDescription position{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(assets::SkateVertex, position)};
        VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        input.vertexBindingDescriptionCount = 1;
        input.pVertexBindingDescriptions = &binding;
        input.vertexAttributeDescriptionCount = 1;
        input.pVertexAttributeDescriptions = &position;
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewport.viewportCount = viewport.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        // RECOVERED (research/CULLING.md): the CSM caster loop 827FC8E8 draws every caster with technique "shadow", whose pass uses
        // Xenos cullmode 6 (culls CCW) in every character / hair / board / living-world effect. The caster matrices negate clip y so
        // the atlas has TU3's orientation (shadows.hpp), so that is FRONT culling with the default CCW front face: back faces cast.
        raster.cullMode = VK_CULL_MODE_FRONT_BIT;
        raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        raster.lineWidth = 1.f;
        VkPipelineMultisampleStateCreateInfo msaa{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        msaa.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        depth.depthTestEnable = VK_TRUE;
        depth.depthWriteEnable = VK_TRUE;
        depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL; // D3D default ZFUNC (INFERRED); cleared to 1.0
        // Blur coverage: covered texels carry stencil 0xFF over the cleared 0
        // (INFERRED ref; the blur ucode reads the stencil byte / 255 as coverage).
        depth.stencilTestEnable = VK_TRUE;
        depth.front = {VK_STENCIL_OP_KEEP, VK_STENCIL_OP_REPLACE, VK_STENCIL_OP_KEEP, VK_COMPARE_OP_ALWAYS, 0xff, 0xff, 0xff};
        depth.back = depth.front;
        VkPipelineColorBlendStateCreateInfo colour{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        const VkDynamicState dynamic[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dyn.dynamicStateCount = 2;
        dyn.pDynamicStates = dynamic;
        VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        rendering.depthAttachmentFormat = shadow_ds_format;
        rendering.stencilAttachmentFormat = shadow_ds_format;
        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        info.pNext = &rendering;
        info.stageCount = 1;
        info.pStages = &stage;
        info.pVertexInputState = &input;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &viewport;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &msaa;
        info.pDepthStencilState = &depth;
        info.pColorBlendState = &colour;
        info.pDynamicState = &dyn;
        info.layout = layout;
        const VkResult r = vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &shadow_caster_pipeline);
        vkDestroyShaderModule(device, v, nullptr);
        check(r, "vkCreateGraphicsPipelines(shadow caster)");
    }

    void destroy_shadows() {
        for (VkPipeline* pipeline : {&shadow_caster_pipeline, &shadow_alias_pipeline, &shadow_post_pipeline})
            if (*pipeline) { vkDestroyPipeline(device, *pipeline, nullptr); *pipeline = VK_NULL_HANDLE; }
        for (VkPipelineLayout* l : {&shadow_alias_layout, &shadow_post_layout})
            if (*l) { vkDestroyPipelineLayout(device, *l, nullptr); *l = VK_NULL_HANDLE; }
        if (shadow_pool) { vkDestroyDescriptorPool(device, shadow_pool, nullptr); shadow_pool = VK_NULL_HANDLE; }
        for (VkDescriptorSetLayout* l : {&shadow_alias_set_layout, &shadow_post_set_layout})
            if (*l) { vkDestroyDescriptorSetLayout(device, *l, nullptr); *l = VK_NULL_HANDLE; }
        for (VkSampler* sampler : {&shadow_point, &shadow_border, &board_sampler})
            if (*sampler) { vkDestroySampler(device, *sampler, nullptr); *sampler = VK_NULL_HANDLE; }
        if (shadow_uniform_mapped) { vkUnmapMemory(device, shadow_uniforms.memory); shadow_uniform_mapped = nullptr; }
        destroy(shadow_uniforms);
        for (VkImageView* view : {&shadow_depth_view, &shadow_stencil_view})
            if (*view) { vkDestroyImageView(device, *view, nullptr); *view = VK_NULL_HANDLE; }
        destroy_image(shadow_ds, shadow_ds_memory, shadow_ds_view);
        destroy_image(shadow_raw, shadow_raw_memory, shadow_raw_view);
        destroy_image(shadow_tile_image, shadow_tile_memory, shadow_tile_view);
        destroy_image(shadow_blurred, shadow_blurred_memory, shadow_blurred_view);
        for (Texture& t : board_occlusion_textures) destroy_image(t.image, t.memory, t.view);
        board_occlusion_textures.clear();
        for(Texture& t:colour_lut_textures)destroy_image(t.image,t.memory,t.view);
        colour_lut_textures.clear();
    }

    void set_colour_lut(const assets::SkateTexture& texture){
        if(texture.width!=1024||texture.height!=32||texture.rgba.size()!=1024*32*4)throw std::invalid_argument("colour LUT must contain original32^3 RGB");
        vkDeviceWaitIdle(device);for(Texture& t:colour_lut_textures)destroy_image(t.image,t.memory,t.view);upload_textures(std::span(&texture,1),false,false,&colour_lut_textures);
        // Reset internal targets to refresh all descriptors before the next draw.
        destroy_render_targets();
    }
    void set_board_occlusion(const assets::SkateTexture& texture) {
        if (!texture.width || !texture.height || texture.rgba.size() != std::size_t{texture.width} * texture.height * 4)
            throw std::invalid_argument("Vulkan: board occlusion texture has no decoded pixels");
        vkDeviceWaitIdle(device);
        for (Texture& t : board_occlusion_textures) destroy_image(t.image, t.memory, t.view);
        upload_textures(std::span(&texture, 1), false, false, &board_occlusion_textures);
        if (map_set) write_map_shadow_descriptors();
    }

    // map.frag bindings 4..10: shadow atlas, blurred atlas, samplers, board sprite, frame block.
    void write_map_shadow_descriptors() {
        const VkDescriptorImageInfo depth{VK_NULL_HANDLE, shadow_depth_view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
        const VkDescriptorImageInfo blurred{VK_NULL_HANDLE, shadow_blurred_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        const VkDescriptorImageInfo point{shadow_point, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
        const VkDescriptorImageInfo border{shadow_border, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
        const VkDescriptorImageInfo board{VK_NULL_HANDLE, board_occlusion_textures.back().view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        const VkDescriptorImageInfo board_s{board_sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
        const VkDescriptorBufferInfo frame_block{shadow_uniforms.buffer, 0, sizeof(ShadowUniform)};
        const auto image = [&](std::uint32_t binding, VkDescriptorType type, const VkDescriptorImageInfo* info) {
            return VkWriteDescriptorSet{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, map_set, binding, 0, 1, type, info, nullptr, nullptr};
        };
        const VkWriteDescriptorSet writes[] = {
            image(4, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &depth), image(5, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &blurred),
            image(6, VK_DESCRIPTOR_TYPE_SAMPLER, &point), image(7, VK_DESCRIPTOR_TYPE_SAMPLER, &border),
            image(8, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &board), image(9, VK_DESCRIPTOR_TYPE_SAMPLER, &board_s),
            {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, map_set, 10, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, nullptr,
             &frame_block, nullptr}};
        vkUpdateDescriptorSets(device, static_cast<std::uint32_t>(std::size(writes)), writes, 0, nullptr);
    }

    void write_shadow_uniform(const FrameParams& p) {
        ShadowUniform u{};
        std::memcpy(u.csm_row0, p.shadows.csm_row0.data(), sizeof u.csm_row0);
        std::memcpy(u.csm_row1, p.shadows.csm_row1.data(), sizeof u.csm_row1);
        std::memcpy(u.csm_row2, p.shadows.csm_row2.data(), sizeof u.csm_row2);
        std::memcpy(u.self_bias, p.shadows.self_bias.data(), sizeof u.self_bias);
        std::memcpy(u.blur_bias, p.shadows.blur_bias.data(), sizeof u.blur_bias);
        std::memcpy(u.deck_row, p.deck_occlusion.rows.data(), sizeof u.deck_row);
        std::memcpy(u.deck_params, p.deck_occlusion.params.data(), sizeof u.deck_params);
        std::memcpy(u.deck_colour, p.deck_occlusion.colour.data(), sizeof u.deck_colour);
        u.flags[0] = p.shadows.enabled ? 1u : 0u;
        u.flags[1] = p.deck_occlusion.enabled ? 1u : 0u;
        std::memcpy(u.view_light,p.view_light.data(),sizeof u.view_light);
        std::memcpy(u.water_pca,p.water_pca.data(),sizeof u.water_pca);
        std::memcpy(u.water_time,p.water_time.data(),sizeof u.water_time);
        for (std::size_t s = 0; s < max_actor_looks; ++s) {
            if (s < p.actor_looks.size()) std::memcpy(u.actor_look[3 * s], p.actor_looks[s].data(), sizeof(float) * 12);
            else { u.actor_look[3 * s][0] = 1.f; u.actor_look[3 * s + 1][2] = 1.f; u.actor_look[3 * s + 2][0] = 1.f; }
        }
        for (std::size_t z = 0; z < p.cas_graphics.size(); ++z) {
            const auto& g = p.cas_graphics[z];
            u.cas_graphic[2 * z][0] = g.map[0]; u.cas_graphic[2 * z][1] = g.map[1]; u.cas_graphic[2 * z][2] = g.map[2];
            u.cas_graphic[2 * z][3] = g.live ? 1.f : 0.f;
            u.cas_graphic[2 * z + 1][0] = g.map[3]; u.cas_graphic[2 * z + 1][1] = g.map[4]; u.cas_graphic[2 * z + 1][2] = g.map[5];
            u.cas_graphic[2 * z + 1][3] = 0.f;
        }
        std::memcpy(static_cast<std::uint8_t*>(shadow_uniform_mapped) + frame * shadow_uniform_stride, &u, sizeof u);
    }

    // One translated shadow program over one 512x512 tile of `target` at x.
    void shadow_post(VkCommandBuffer cb, VkDescriptorSet source, VkImageView target, std::int32_t x, std::uint32_t program,
                     const float scale_offset[4], const std::array<float, 4>& weights) {
        VkRenderingAttachmentInfo attachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        attachment.imageView = target;
        attachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
        rendering.renderArea = {{x, 0}, {shadow_tile, shadow_tile}};
        rendering.layerCount = 1;
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments = &attachment;
        vkCmdBeginRendering(cb, &rendering);
        const VkViewport viewport{static_cast<float>(x), 0.f, static_cast<float>(shadow_tile), static_cast<float>(shadow_tile), 0.f, 1.f};
        const VkRect2D scissor{{x, 0}, {shadow_tile, shadow_tile}};
        vkCmdSetViewport(cb, 0, 1, &viewport);
        vkCmdSetScissor(cb, 0, 1, &scissor);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow_post_pipeline);
        vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow_post_layout, 0, 1, &source, 0, nullptr);
        ShadowPostPush push{};
        std::memcpy(push.uv_scale_offset, scale_offset, sizeof push.uv_scale_offset);
        std::memcpy(push.blur_weights, weights.data(), sizeof push.blur_weights);
        push.program = program;
        vkCmdPushConstants(cb, shadow_post_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, &push);
        vkCmdDraw(cb, 3, 1, 0, 0);
        vkCmdEndRendering(cb);
    }

    // 827F82F8: three cascade tiles, then the 5-tap (cascade 0) / 3-tap (cascade 1)
    // separable blurs through the 512x512 tile, and cascade 2's format conversion
    // (never blurred). `casters(cb)` draws the shadow casters for one tile.
    template <class Casters> void record_shadow_passes(VkCommandBuffer cb, const FrameParams& p, Casters&& casters) {
        constexpr VkImageAspectFlags depth_aspect = VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
        const VkPipelineStageFlags2 ds_stages = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        const VkAccessFlags2 ds_access = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        const VkPipelineStageFlags2 fs = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        const VkPipelineStageFlags2 out = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        const VkAccessFlags2 colour_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT;
        const VkAccessFlags2 read = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        image_barrier(cb, shadow_ds, depth_aspect, fs, 0, VK_IMAGE_LAYOUT_UNDEFINED, ds_stages, ds_access,
                      VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
        VkRenderingAttachmentInfo ds{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        ds.imageView = shadow_ds_view;
        ds.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        ds.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        ds.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        ds.clearValue.depthStencil = {1.f, 0}; // 82A7BDE8 default clear: depth 1.0, stencil 0
        VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
        rendering.renderArea = {{0, 0}, {shadow_atlas_width, shadow_tile}};
        rendering.layerCount = 1;
        rendering.pDepthAttachment = &ds;
        rendering.pStencilAttachment = &ds;
        vkCmdBeginRendering(cb, &rendering);
        if (p.shadows.enabled) {
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow_caster_pipeline);
            for (std::uint32_t i = 0; i < 3; ++i) {
                const VkViewport viewport{static_cast<float>(i * shadow_tile), 0.f, static_cast<float>(shadow_tile),
                                          static_cast<float>(shadow_tile), 0.f, 1.f};
                const VkRect2D scissor{{static_cast<std::int32_t>(i * shadow_tile), 0}, {shadow_tile, shadow_tile}};
                vkCmdSetViewport(cb, 0, 1, &viewport);
                vkCmdSetScissor(cb, 0, 1, &scissor);
                PushConstants push{};
                std::memcpy(push.view_projection, p.shadows.caster_view_projection[i].data(), sizeof push.view_projection);
                vkCmdPushConstants(cb, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, &push);
                casters(cb);
            }
        }
        vkCmdEndRendering(cb);
        image_barrier(cb, shadow_ds, depth_aspect, ds_stages, ds_access, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                      fs, read, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL);

        // HOST alias pass: the D24S8 surface as the 8888 view the blur ucode reads.
        image_barrier(cb, shadow_raw, VK_IMAGE_ASPECT_COLOR_BIT, fs, 0, VK_IMAGE_LAYOUT_UNDEFINED, out, colour_access,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        {
            VkRenderingAttachmentInfo attachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
            attachment.imageView = shadow_raw_view;
            attachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            attachment.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            VkRenderingInfo alias{VK_STRUCTURE_TYPE_RENDERING_INFO};
            alias.renderArea = {{0, 0}, {shadow_atlas_width, shadow_tile}};
            alias.layerCount = 1;
            alias.colorAttachmentCount = 1;
            alias.pColorAttachments = &attachment;
            vkCmdBeginRendering(cb, &alias);
            const VkViewport viewport{0.f, 0.f, static_cast<float>(shadow_atlas_width), static_cast<float>(shadow_tile), 0.f, 1.f};
            const VkRect2D scissor{{0, 0}, {shadow_atlas_width, shadow_tile}};
            vkCmdSetViewport(cb, 0, 1, &viewport);
            vkCmdSetScissor(cb, 0, 1, &scissor);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow_alias_pipeline);
            vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow_alias_layout, 0, 1, &shadow_alias_set, 0, nullptr);
            vkCmdDraw(cb, 3, 1, 0, 0);
            vkCmdEndRendering(cb);
        }
        image_barrier(cb, shadow_raw, VK_IMAGE_ASPECT_COLOR_BIT, out, colour_access, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      fs, read, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

        image_barrier(cb, shadow_blurred, VK_IMAGE_ASPECT_COLOR_BIT, fs, 0, VK_IMAGE_LAYOUT_UNDEFINED, out, colour_access,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        const float atlas_w = static_cast<float>(shadow_atlas_width), size = static_cast<float>(shadow_tile);
        for (std::uint32_t i = 0; i < 2; ++i) {
            const auto& weights = i ? p.shadows.weights_3 : p.shadows.weights_5;
            image_barrier(cb, shadow_tile_image, VK_IMAGE_ASPECT_COLOR_BIT, fs, 0, VK_IMAGE_LAYOUT_UNDEFINED, out, colour_access,
                          VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            const float horizontal[4]{1.f / atlas_w, 1.f / size, static_cast<float>(i) / 3.f, 0.f};
            shadow_post(cb, shadow_post_sets[0], shadow_tile_view, 0, i * 2, horizontal, weights);
            image_barrier(cb, shadow_tile_image, VK_IMAGE_ASPECT_COLOR_BIT, out, colour_access, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                          fs, read, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            const float vertical[4]{1.f / size, 1.f / size, -static_cast<float>(i), 0.f};
            shadow_post(cb, shadow_post_sets[1], shadow_blurred_view, static_cast<std::int32_t>(i * shadow_tile), i * 2 + 1, vertical, weights);
        }
        const float convert[4]{1.f / atlas_w, 1.f / size, 0.f, 0.f};
        shadow_post(cb, shadow_post_sets[0], shadow_blurred_view, static_cast<std::int32_t>(2 * shadow_tile), 4, convert, {});
        image_barrier(cb, shadow_blurred, VK_IMAGE_ASPECT_COLOR_BIT, out, colour_access, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                      fs, read, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }


    void create_bloom_pipeline(){
        VkDescriptorSetLayoutBinding bindings[3]={{0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},{1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},{2,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}};
        VkDescriptorSetLayoutCreateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};set.bindingCount=3;set.pBindings=bindings;check(vkCreateDescriptorSetLayout(device,&set,nullptr,&bloom_set_layout),"bloom set layout");
        const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,18};VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};pool.maxSets=6;pool.poolSizeCount=1;pool.pPoolSizes=&size;check(vkCreateDescriptorPool(device,&pool,nullptr,&bloom_pool),"bloom pool");
        const std::array<VkDescriptorSetLayout,6> layouts{bloom_set_layout,bloom_set_layout,bloom_set_layout,bloom_set_layout,bloom_set_layout,bloom_set_layout};
        VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};alloc.descriptorPool=bloom_pool;alloc.descriptorSetCount=6;alloc.pSetLayouts=layouts.data();check(vkAllocateDescriptorSets(device,&alloc,bloom_sets.data()),"bloom sets");
        const VkPushConstantRange push{VK_SHADER_STAGE_FRAGMENT_BIT,0,32};VkPipelineLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};layout_info.setLayoutCount=1;layout_info.pSetLayouts=&bloom_set_layout;layout_info.pushConstantRangeCount=1;layout_info.pPushConstantRanges=&push;check(vkCreatePipelineLayout(device,&layout_info,nullptr,&bloom_layout),"bloom layout");
        bloom_pipeline=make_shadow_fullscreen(bloom_frag_spv,bloom_layout,render_format);
    }
    void record_bloom(VkCommandBuffer cb,const FrameParams& p){
        const auto fs=VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,colour=VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,transfer=VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        const auto aspect=VK_IMAGE_ASPECT_COLOR_BIT;
        image_barrier(cb,colour_image,aspect,colour,VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,fs,VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        auto pass=[&](VkDescriptorSet source,VkImage target,VkImageView view,Extent extent,float stage,float multiply){
            image_barrier(cb,target,aspect,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT,VK_IMAGE_LAYOUT_UNDEFINED,colour,VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            VkRenderingAttachmentInfo attachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};attachment.imageView=view;attachment.imageLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;attachment.loadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;attachment.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
            VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};info.renderArea={{0,0},{extent.width,extent.height}};info.layerCount=1;info.colorAttachmentCount=1;info.pColorAttachments=&attachment;vkCmdBeginRendering(cb,&info);
            const VkViewport viewport{0,0,float(extent.width),float(extent.height),0,1};const VkRect2D scissor{{0,0},{extent.width,extent.height}};vkCmdSetViewport(cb,0,1,&viewport);vkCmdSetScissor(cb,0,1,&scissor);
            const float data[8]={float(extent.width),float(extent.height),stage,multiply,p.bloom.threshold,p.bloom.saturation,p.bloom.medium,p.bloom.fine};
            vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,bloom_pipeline);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,bloom_layout,0,1,&source,0,nullptr);vkCmdPushConstants(cb,bloom_layout,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof data,data);vkCmdDraw(cb,3,1,0,0);vkCmdEndRendering(cb);
            image_barrier(cb,target,aspect,colour,VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,fs,VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        };
        pass(bloom_sets[0],bloom_images[0],bloom_views[0],bloom_sizes[0],0,1);
        pass(bloom_sets[1],bloom_images[2],bloom_views[2],bloom_sizes[2],1,1);
        pass(bloom_sets[1],bloom_images[1],bloom_views[1],bloom_sizes[1],2,1);
        pass(bloom_sets[2],bloom_images[3],bloom_views[3],bloom_sizes[3],2,p.bloom.medium);
        pass(bloom_sets[3],bloom_images[2],bloom_views[2],bloom_sizes[2],3,1);
        pass(bloom_sets[4],bloom_images[0],bloom_views[0],bloom_sizes[0],4,1);
        pass(bloom_sets[5],blur_images[0],blur_views[0],render_size,5,float((p.bloom.colour_grade?1u:0u)|(p.bloom.enabled?2u:0u)));
        image_barrier(cb,blur_images[0],aspect,fs,VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,transfer,VK_ACCESS_2_TRANSFER_READ_BIT,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        image_barrier(cb,colour_image,aspect,fs,VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,transfer,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkImageCopy copy{};copy.srcSubresource=copy.dstSubresource={aspect,0,0,1};copy.extent={render_size.width,render_size.height,1};vkCmdCopyImage(cb,blur_images[0],VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,colour_image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
        image_barrier(cb,colour_image,aspect,transfer,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,colour,VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT|VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    }
    void create_blur_pipeline() {
        VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
        sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        check(vkCreateSampler(device, &sampler, nullptr, &blur_sampler), "vkCreateSampler(FE blur)");
        const VkDescriptorSetLayoutBinding binding{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo set_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        set_info.bindingCount = 1;
        set_info.pBindings = &binding;
        check(vkCreateDescriptorSetLayout(device, &set_info, nullptr, &blur_set_layout), "vkCreateDescriptorSetLayout(FE blur)");
        const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3};
        VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pool_info.maxSets = 3;
        pool_info.poolSizeCount = 1;
        pool_info.pPoolSizes = &size;
        check(vkCreateDescriptorPool(device, &pool_info, nullptr, &blur_pool), "vkCreateDescriptorPool(FE blur)");
        const std::array<VkDescriptorSetLayout, 3> layouts{blur_set_layout, blur_set_layout, blur_set_layout};
        VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        allocate.descriptorPool = blur_pool;
        allocate.descriptorSetCount = 3;
        allocate.pSetLayouts = layouts.data();
        std::array<VkDescriptorSet, 3> sets{};
        check(vkAllocateDescriptorSets(device, &allocate, sets.data()), "vkAllocateDescriptorSets(FE blur)");
        blur_sets = {sets[0], sets[1]};
        present_set = sets[2]; // the presentation upscale shares the layout
        const VkPushConstantRange range{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(float) * 8};
        VkPipelineLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layout_info.setLayoutCount = 1;
        layout_info.pSetLayouts = &blur_set_layout;
        layout_info.pushConstantRangeCount = 1;
        layout_info.pPushConstantRanges = &range;
        check(vkCreatePipelineLayout(device, &layout_info, nullptr, &blur_layout), "vkCreatePipelineLayout(FE blur)");
        blur_pipeline = make_fullscreen_pipeline(blur_frag_spv, render_format, "FE blur");
    }

    // Full-screen triangle (blur.vert) running `fs` into one `format` attachment with
    // blur_layout and no blending: the FE blur passes and the presentation upscale.
    VkPipeline make_fullscreen_pipeline(std::span<const std::uint32_t> fs, VkFormat format, const char* what) {
        const std::string name = std::string("(") + what + ')';
        auto module = [&](std::span<const std::uint32_t> code) {
            VkShaderModuleCreateInfo m{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
            m.codeSize = code.size_bytes();
            m.pCode = code.data();
            VkShaderModule out;
            check(vkCreateShaderModule(device, &m, nullptr, &out), ("vkCreateShaderModule" + name).c_str());
            return out;
        };
        const VkShaderModule v = module(blur_vert_spv), f = module(fs);
        VkPipelineShaderStageCreateInfo stages[2]{};
        for (auto& stage : stages) { stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO; stage.pName = "main"; }
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = v;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = f;
        VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewport.viewportCount = viewport.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.cullMode = VK_CULL_MODE_NONE;
        raster.lineWidth = 1.f;
        VkPipelineMultisampleStateCreateInfo msaa{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        msaa.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineColorBlendAttachmentState blend{};
        blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo colour{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        colour.attachmentCount = 1;
        colour.pAttachments = &blend;
        const VkDynamicState dynamic[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dyn.dynamicStateCount = 2;
        dyn.pDynamicStates = dynamic;
        VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachmentFormats = &format;
        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        info.pNext = &rendering;
        info.stageCount = 2;
        info.pStages = stages;
        info.pVertexInputState = &input;
        info.pInputAssemblyState = &assembly;
        info.pViewportState = &viewport;
        info.pRasterizationState = &raster;
        info.pMultisampleState = &msaa;
        info.pColorBlendState = &colour;
        info.pDynamicState = &dyn;
        info.layout = blur_layout;
        VkPipeline pipeline = VK_NULL_HANDLE;
        const VkResult r = vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline);
        vkDestroyShaderModule(device, v, nullptr);
        vkDestroyShaderModule(device, f, nullptr);
        check(r, ("vkCreateGraphicsPipelines" + name).c_str());
        return pipeline;
    }

    // One retail blur pass: `source` (shader-read) into `target` (colour attachment).
    void blur_pass(VkCommandBuffer cb, VkDescriptorSet source, VkImageView target, VkExtent2D size,
                   float step_u, float step_v, const float tint[4]) {
        VkRenderingAttachmentInfo attachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        attachment.imageView = target;
        attachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
        rendering.renderArea = {{0, 0}, size};
        rendering.layerCount = 1;
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments = &attachment;
        vkCmdBeginRendering(cb, &rendering);
        const VkViewport viewport{0.f, 0.f, static_cast<float>(size.width), static_cast<float>(size.height), 0.f, 1.f};
        const VkRect2D scissor{{0, 0}, size};
        vkCmdSetViewport(cb, 0, 1, &viewport);
        vkCmdSetScissor(cb, 0, 1, &scissor);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, blur_pipeline);
        vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, blur_layout, 0, 1, &source, 0, nullptr);
        const float push[8] = {step_u, step_v, 0.f, 0.f, tint[0], tint[1], tint[2], tint[3]};
        vkCmdPushConstants(cb, blur_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, push);
        vkCmdDraw(cb, 3, 1, 0, 0);
        vkCmdEndRendering(cb);
    }


    void destroy_ui() {
        for (VkPipeline* p : {&ribbon_blend, &ribbon_add}) { if (*p) vkDestroyPipeline(device, *p, nullptr); *p = VK_NULL_HANDLE; }
        if (ribbon_layout) vkDestroyPipelineLayout(device, ribbon_layout, nullptr);
        ribbon_layout = VK_NULL_HANDLE;
        if (ui_pipeline) vkDestroyPipeline(device, ui_pipeline, nullptr);
        if (ui_layout) vkDestroyPipelineLayout(device, ui_layout, nullptr);
        if (ui_pool) vkDestroyDescriptorPool(device, ui_pool, nullptr);
        if (ui_set_layout) vkDestroyDescriptorSetLayout(device, ui_set_layout, nullptr);
        ui_pipeline = VK_NULL_HANDLE;
        ui_layout = VK_NULL_HANDLE;
        ui_pool = VK_NULL_HANDLE;
        ui_set_layout = VK_NULL_HANDLE;
        ui_set = VK_NULL_HANDLE;
        for (Texture& t : ui_textures) destroy_image(t.image, t.memory, t.view);
        ui_textures.clear();
        for (VkSampler& sampler : ui_samplers) {
            if (sampler) vkDestroySampler(device, sampler, nullptr);
            sampler = VK_NULL_HANDLE;
        }
    }
    // Driver cache is optional and private. Only the joined map compiler uses it.
    // Validate the envelope and Vulkan device/driver UUID before giving data back
    // to the driver. Never make a cache read/write failure prevent loading.
    static std::uint64_t cache_hash(std::span<const char> data) {
        std::uint64_t h=14695981039346656037ull;
        for(unsigned char b:data){h^=b;h*=1099511628211ull;}return h;
    }
    static constexpr std::uint64_t map_cache_limit=512ull*1024*1024;
    std::filesystem::path map_cache_path() const {
        // Keep obsolete shader builds out of the current cache. A valid Vulkan
        // UUID alone does not stop unused older shader variants filling it.
        const auto hash_words=[](std::span<const std::uint32_t> words){return cache_hash(std::span<const char>(reinterpret_cast<const char*>(words.data()),words.size()*sizeof(std::uint32_t)));};
        VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(physical,&props);
        return std::filesystem::path("private")/("vulkan-map-"+std::to_string(hash_words(map_vert_spv))+"-"+std::to_string(hash_words(map_frag_spv))+"-"+std::to_string(props.vendorID)+"-"+std::to_string(props.deviceID)+"-"+std::to_string(props.driverVersion)+".cache");
    }
    void load_map_pipeline_cache() {
        if(map_pipeline_cache)return;
        std::vector<char> data;
        constexpr std::uint64_t magic=0x3148434143333353ull;
        try {
            std::ifstream file(map_cache_path(),std::ios::binary|std::ios::ate);
            const auto size=file?static_cast<std::streamoff>(file.tellg()):0;
            if(size>=static_cast<std::streamoff>(24+sizeof(VkPipelineCacheHeaderVersionOne))&&static_cast<std::uint64_t>(size-24)<=map_cache_limit) {
                std::array<std::uint64_t,3> envelope{};file.seekg(0);
                file.read(reinterpret_cast<char*>(envelope.data()),24);
                if(envelope[0]==magic&&envelope[1]==static_cast<std::uint64_t>(size-24)) {
                    data.resize(static_cast<std::size_t>(size-24));file.read(data.data(),static_cast<std::streamsize>(data.size()));
                    VkPipelineCacheHeaderVersionOne header{};std::memcpy(&header,data.data(),sizeof(header));
                    VkPhysicalDeviceProperties props{};vkGetPhysicalDeviceProperties(physical,&props);
                    if(!file||cache_hash(data)!=envelope[2]||header.headerSize!=sizeof(header)||
                       header.headerVersion!=VK_PIPELINE_CACHE_HEADER_VERSION_ONE||header.vendorID!=props.vendorID||header.deviceID!=props.deviceID||
                       std::memcmp(header.pipelineCacheUUID,props.pipelineCacheUUID,VK_UUID_SIZE)!=0)data.clear();
                }
            }
        }catch(...){data.clear();}
        VkPipelineCacheCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        info.initialDataSize=data.size();info.pInitialData=data.empty()?nullptr:data.data();
        auto result=vkCreatePipelineCache(device,&info,nullptr,&map_pipeline_cache);
        if(result!=VK_SUCCESS&&!data.empty()) {data.clear();info.initialDataSize=0;info.pInitialData=nullptr;result=vkCreatePipelineCache(device,&info,nullptr,&map_pipeline_cache);}
        if(result!=VK_SUCCESS)map_pipeline_cache=VK_NULL_HANDLE;
        std::cout<<"LOADING pipeline_cache bytes="<<data.size()<<" enabled="<<(map_pipeline_cache!=VK_NULL_HANDLE)<<'\n';
    }
    void save_map_pipeline_cache() {
        if(!map_pipeline_cache)return;
        try {
            std::size_t size=0;
            if(vkGetPipelineCacheData(device,map_pipeline_cache,&size,nullptr)!=VK_SUCCESS)return;
            if(size>map_cache_limit){std::cout<<"LOADING pipeline_cache not saved: bytes="<<size<<" limit="<<map_cache_limit<<'\n';return;}
            std::vector<char> data(size);
            if(vkGetPipelineCacheData(device,map_pipeline_cache,&size,data.data())!=VK_SUCCESS)return;
            data.resize(size);
            const std::array<std::uint64_t,3> envelope{0x3148434143333353ull,size,cache_hash(data)};
            if(!std::filesystem::is_directory("private"))return;
            const auto destination=map_cache_path();
            auto temp=destination;temp+="."+std::to_string(GetCurrentProcessId())+".tmp";
            {std::ofstream file(temp,std::ios::binary|std::ios::trunc);file.write(reinterpret_cast<const char*>(envelope.data()),24);file.write(data.data(),static_cast<std::streamsize>(size));file.close();if(!file)return;}
            if(!MoveFileExW(temp.c_str(),destination.c_str(),MOVEFILE_REPLACE_EXISTING)) {std::error_code ec;std::filesystem::remove(temp,ec);}
            else std::cout<<"LOADING pipeline_cache saved bytes="<<size<<'\n';
        }catch(...){ /* Optional optimization; no gameplay dependency. */ }
    }

    void destroy_visual_map(const std::function<void()>& progress={},bool keep_pipelines=false,bool cache_textures=false) {
        if(!keep_pipelines){
        if (map_opaque_pipeline) vkDestroyPipeline(device, map_opaque_pipeline, nullptr);
        if (map_blend_pipeline) vkDestroyPipeline(device, map_blend_pipeline, nullptr);
        if (hair_back_faces) vkDestroyPipeline(device, hair_back_faces, nullptr);
        if (hair_front_faces) vkDestroyPipeline(device, hair_front_faces, nullptr);
        if (map_layout) vkDestroyPipelineLayout(device, map_layout, nullptr);
        if (map_set_layout) vkDestroyDescriptorSetLayout(device, map_set_layout, nullptr);
        map_opaque_pipeline = map_blend_pipeline = VK_NULL_HANDLE;
        hair_back_faces=hair_front_faces=VK_NULL_HANDLE;
        map_layout = VK_NULL_HANDLE;
        map_set_layout = VK_NULL_HANDLE;
        map_texture_capacity=map_cube_capacity=0;
        }
        if (map_pool) vkDestroyDescriptorPool(device, map_pool, nullptr);
        map_pool = VK_NULL_HANDLE;
        map_set = VK_NULL_HANDLE;
        // Map descriptors/pipelines are detached above; the loader draws only its
        // separate UI atlas. Yield while retiring thousands of old allocations.
        auto last=std::chrono::steady_clock::now();
        for (Texture& t : textures) {
            if(cache_textures&&t.original_pixels&&t.allocation_bytes<=retained_texture_limit){
                while(!retained_textures.empty()&&retained_texture_bytes+t.allocation_bytes>retained_texture_limit){
                    auto old=retained_textures.begin();retained_texture_bytes-=old->second.allocation_bytes;
                    destroy_image(old->second.image,old->second.memory,old->second.view);retained_textures.erase(old);
                }
                const auto& pixels=*t.original_pixels;
                retained_texture_bytes+=t.allocation_bytes;
                retained_textures.emplace(TextureCacheKey{pixels.name,pixels.width,pixels.height},std::move(t));t={};
            }else destroy_image(t.image,t.memory,t.view);
            if(progress&&std::chrono::steady_clock::now()-last>=std::chrono::milliseconds(8)) {
                progress();last=std::chrono::steady_clock::now();
            }
        }
        textures.clear();
        for (Texture& t : cube_textures) destroy_image(t.image, t.memory, t.view);
        cube_textures.clear();
        for (VkSampler& s : samplers) {
            if (s) vkDestroySampler(device, s, nullptr);
            s = VK_NULL_HANDLE;
        }
        blend_triangles.clear();
        for (Buffer& b : sorted_blend) destroy(b);
        destroy(map_vertices);
        destroy(prop_vertices); destroy(prop_indices);
        for (auto& b : board_vertices) destroy(b);
        model_vertex_first = model_vertex_count = 0;
        destroy(map_indices);
        destroy(map_materials);
        map_opaque_indices = map_blend_indices = map_total_opaque_indices = 0;
        actor_opaque_first = actor_opaque_indices = actor_blend_first = actor_blend_indices = 0;
        actor_opaque_casters = actor_blend_casters = 0;
        board_opaque_first = board_opaque_indices = board_blend_first = board_blend_indices = 0;
        map_opaque_runs.clear(); actor_opaque_runs.clear(); board_opaque_runs.clear();
    }

    static std::uint32_t mip_count(std::uint32_t w, std::uint32_t h) {
        std::uint32_t levels = 1;
        while ((w | h) > 1) w = std::max(1u, w / 2), h = std::max(1u, h / 2), ++levels;
        return levels;
    }

    // Uploads RGBA8 mip-0 images in staging batches and builds box-filtered mips
    // with linear blits (approximation: the original mip chains are not available).
    // With `cube`, each source is a vertical strip of six faces uploaded unchanged
    // as the six layers of a cube-compatible image; each layer gets its own mip
    // chain, so filtering never crosses face boundaries.
    std::uint64_t upload_textures(std::span<const assets::SkateTexture> source, bool cube = false, bool ui = false,
                                  std::vector<Texture>* custom_target = nullptr, const std::function<void()>& progress = {}, std::span<const std::uint32_t> selection = {}) {
        struct Pending { std::uint32_t slot, width, height, levels; VkDeviceSize offset; };
        const VkDeviceSize batch_limit = progress ? 16ull << 20 : 256ull << 20;
        std::uint64_t gpu_bytes = 0;
        std::size_t reused_images=0;
        auto cache_progress=std::chrono::steady_clock::now();
        const bool cacheable=!cube&&!ui&&!custom_target;
        std::array<std::uint8_t, 24> white;
        white.fill(255);
        auto& target = custom_target ? *custom_target : cube ? cube_textures : (ui ? ui_textures : textures);
        const std::uint32_t layers = cube ? 6u : 1u;
        const std::size_t source_count=selection.empty()?source.size():selection.size();
        const auto texture=[&](std::size_t index)->const assets::SkateTexture&{return source[selection.empty()?index:selection[index]-1];};
        target.resize(source_count + 1);

        std::size_t next = 0; // index into [white, source...]
        const std::size_t total = source_count + 1;
        while (next < total) {
            std::vector<Pending> batch;
            VkDeviceSize bytes = 0;
            const std::size_t first = next;
            for (; next < total; ++next) {
                const bool is_white = next == 0 || texture(next - 1).width == 0;
                if(cacheable&&!is_white){
                    const auto& src=texture(next-1);
                    const auto range=retained_textures.equal_range(TextureCacheKey{src.name,src.width,src.height});
                    auto found=range.first;
                    for(;found!=range.second;++found)if(found->second.original_pixels->rgba==src.rgba)break;
                    if(found!=range.second){
                        retained_texture_bytes-=found->second.allocation_bytes;
                        gpu_bytes+=found->second.allocation_bytes;
                        target[next]=std::move(found->second);retained_textures.erase(found);++reused_images;
                        if(progress&&next%32==0&&std::chrono::steady_clock::now()-cache_progress>=std::chrono::milliseconds(8)){
                            progress();cache_progress=std::chrono::steady_clock::now();
                        }
                        continue;
                    }
                }
                const std::uint32_t w = is_white ? 1 : texture(next - 1).width, h = is_white ? 1 : texture(next - 1).height / layers;
                const VkDeviceSize size = VkDeviceSize{w} * h * layers * 4;
                if (!batch.empty() && bytes + size > batch_limit) break;
                batch.push_back({static_cast<std::uint32_t>(next), w, h, mip_count(w, h), bytes});
                bytes += (size + 15) & ~VkDeviceSize{15};
            }
            (void)first;
            if(batch.empty())continue;
            Buffer staging = make_buffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            void* mapped = nullptr;
            check(vkMapMemory(device, staging.memory, 0, bytes, 0, &mapped), "vkMapMemory(texture staging)");
            for (const Pending& p : batch) {
                const bool is_white = p.slot == 0 || texture(p.slot - 1).width == 0;
                const std::uint8_t* src = is_white ? white.data() : texture(p.slot - 1).rgba.data();
                const std::size_t texel_bytes = std::size_t{p.width} * p.height * layers * 4;
                if (!is_white && texture(p.slot - 1).rgba.size() != texel_bytes)
                    throw std::runtime_error("Vulkan: texture '" + texture(p.slot - 1).name + "' has no decoded pixels");
                std::memcpy(static_cast<std::uint8_t*>(mapped) + p.offset, src, texel_bytes);
                Texture& t = target[p.slot];
                VkImageCreateInfo d{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
                d.flags = cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0u;
                d.imageType = VK_IMAGE_TYPE_2D;
                d.format = VK_FORMAT_R8G8B8A8_UNORM; // stored values sampled as-is (see map.frag)
                d.extent = {p.width, p.height, 1};
                d.mipLevels = p.levels;
                d.arrayLayers = layers;
                d.samples = VK_SAMPLE_COUNT_1_BIT;
                d.tiling = VK_IMAGE_TILING_OPTIMAL;
                d.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
                check(vkCreateImage(device, &d, nullptr, &t.image), "vkCreateImage(texture)");
                VkMemoryRequirements req;
                vkGetImageMemoryRequirements(device, t.image, &req);
                VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                alloc.allocationSize = req.size;
                alloc.memoryTypeIndex = memory_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
                check(vkAllocateMemory(device, &alloc, nullptr, &t.memory), "vkAllocateMemory(texture)");
                check(vkBindImageMemory(device, t.image, t.memory, 0), "vkBindImageMemory(texture)");
                gpu_bytes += req.size;
                t.allocation_bytes=req.size;
                VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
                v.image = t.image;
                v.viewType = cube ? VK_IMAGE_VIEW_TYPE_CUBE : VK_IMAGE_VIEW_TYPE_2D;
                v.format = d.format;
                v.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, p.levels, 0, layers};
                check(vkCreateImageView(device, &v, nullptr, &t.view), "vkCreateImageView(texture)");
                if(cacheable&&!is_white)t.original_pixels=std::make_shared<const assets::SkateTexture>(texture(p.slot-1));
            }
            vkUnmapMemory(device, staging.memory);

            one_time_submit([&](VkCommandBuffer cb) {
                for (const Pending& p : batch) {
                    const VkImage image = target[p.slot].image;
                    auto barrier = [&](std::uint32_t level, std::uint32_t count, VkPipelineStageFlags2 ss, VkAccessFlags2 sa,
                                       VkImageLayout ol, VkPipelineStageFlags2 ds, VkAccessFlags2 da, VkImageLayout nl) {
                        VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
                        b.srcStageMask = ss, b.srcAccessMask = sa, b.dstStageMask = ds, b.dstAccessMask = da;
                        b.oldLayout = ol, b.newLayout = nl;
                        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                        b.image = image;
                        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, level, count, 0, layers};
                        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
                        dep.imageMemoryBarrierCount = 1;
                        dep.pImageMemoryBarriers = &b;
                        vkCmdPipelineBarrier2(cb, &dep);
                    };
                    const auto T = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
                    barrier(0, p.levels, VK_PIPELINE_STAGE_2_NONE, 0, VK_IMAGE_LAYOUT_UNDEFINED, T,
                            VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
                    VkBufferImageCopy region{};
                    region.bufferOffset = p.offset;
                    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, layers};
                    region.imageExtent = {p.width, p.height, 1};
                    vkCmdCopyBufferToImage(cb, staging.buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
                    std::int32_t w = static_cast<std::int32_t>(p.width), h = static_cast<std::int32_t>(p.height);
                    for (std::uint32_t level = 1; level < p.levels; ++level) {
                        barrier(level - 1, 1, T, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, T,
                                VK_ACCESS_2_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
                        VkImageBlit blit{};
                        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level - 1, 0, layers};
                        blit.srcOffsets[1] = {w, h, 1};
                        w = std::max(1, w / 2), h = std::max(1, h / 2);
                        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, layers};
                        blit.dstOffsets[1] = {w, h, 1};
                        vkCmdBlitImage(cb, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image,
                                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
                    }
                    barrier(p.levels - 1, 1, T, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, T,
                            VK_ACCESS_2_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
                    barrier(0, p.levels, T, VK_ACCESS_2_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                }
            });
            destroy(staging);
            if(progress)progress();
        }
        if(cacheable)std::cout<<"LOADING texture_cache reused="<<reused_images<<" total="<<source_count<<" retained_mb="<<(retained_texture_bytes>>20)<<'\n';
        return gpu_bytes;
    }

    VisualMapStats upload_visual_map(const VisualMapData& data, std::span<const assets::SkateTexture> source, const std::function<void()>& presentation) {
        auto last=std::chrono::steady_clock::now(), began=last;
        const char* phase="retire old district";
        const std::function<void()> progress=presentation?std::function<void()>([&]{
            const auto now=std::chrono::steady_clock::now();
            const auto gap=std::chrono::duration<double,std::milli>(now-last).count();
            if(gap>40.)std::cout<<"LOADING gpu gap_ms="<<gap<<" phase="<<phase<<'\n';
            presentation();last=std::chrono::steady_clock::now();
        }):std::function<void()>{};
        const auto stage=[&](const char* next){
            const auto now=std::chrono::steady_clock::now();
            if(presentation)std::cout<<"LOADING gpu phase="<<phase<<" elapsed_ms="<<std::chrono::duration<double,std::milli>(now-began).count()<<'\n';
            if(progress)progress();phase=next;began=std::chrono::steady_clock::now();
        };
        const std::size_t actual_slots = source.size() + 1;
        const std::size_t cube_slots = data.environment_textures.size() + 1;
        // Stable small-scene descriptor layout: different pro texture counts
        // must not force the driver to compile the same giant shader again.
        // Fill unused descriptors with white; retain live compatible pipelines.
        // District character replacements need stable layouts too: previously
        // each different pro texture count could trigger another full shader
        // compile. Bound a power-of-two capacity by the actual device limits.
        std::size_t capacity=128;
        while(capacity<actual_slots)capacity*=2;
        const bool supported_capacity=capacity+cube_slots<=limits.maxPerStageDescriptorSampledImages&&capacity+cube_slots<=limits.maxDescriptorSetSampledImages;
        const std::size_t slots=supported_capacity?capacity:actual_slots;
        vkDeviceWaitIdle(device);
        // Career districts and the CAS room need different descriptor layouts.
        // Retain both sets of driver-compiled pipelines across round trips.
        if(map_layout&&(map_texture_capacity!=slots||map_cube_capacity!=cube_slots)){
            const auto key=std::pair{map_texture_capacity,map_cube_capacity};
            auto& saved=retained_map_pipelines[key];destroy_retained_map_pipelines(saved);
            saved={map_opaque_pipeline,map_blend_pipeline,hair_back_faces,hair_front_faces,map_layout,map_set_layout};
            map_opaque_pipeline=map_blend_pipeline=hair_back_faces=hair_front_faces=VK_NULL_HANDLE;
            map_layout=VK_NULL_HANDLE;map_set_layout=VK_NULL_HANDLE;
            map_texture_capacity=map_cube_capacity=0;
        }
        if(!map_layout){
            const auto cached=retained_map_pipelines.find({slots,cube_slots});
            if(cached!=retained_map_pipelines.end()){
                const auto p=cached->second;
                map_opaque_pipeline=p.opaque;map_blend_pipeline=p.blend;hair_back_faces=p.hair_back;hair_front_faces=p.hair_front;
                map_layout=p.layout;map_set_layout=p.descriptors;map_texture_capacity=slots;map_cube_capacity=cube_slots;
                retained_map_pipelines.erase(cached);
            }
        }
        while(retained_map_pipelines.size()>8){auto first=retained_map_pipelines.begin();destroy_retained_map_pipelines(first->second);retained_map_pipelines.erase(first);}
        const bool reuse_pipelines=map_layout&&map_opaque_pipeline&&map_blend_pipeline&&hair_back_faces&&hair_front_faces&&map_texture_capacity==slots&&map_cube_capacity==cube_slots;
        destroy_visual_map(progress,reuse_pipelines,true);
        stage("textures");
        if (slots + cube_slots > limits.maxPerStageDescriptorSampledImages || samplers.size() > limits.maxPerStageDescriptorSamplers ||
            slots + cube_slots > limits.maxDescriptorSetSampledImages || samplers.size() > limits.maxDescriptorSetSamplers)
            throw std::runtime_error("Vulkan: too many map textures for one descriptor array on this device");
        for (const VisualMaterial& m : data.materials)
            if (m.albedo >= actual_slots || m.lightmap >= actual_slots || m.decal >= actual_slots || m.normal >= actual_slots || m.specular >= actual_slots ||
                m.environment >= cube_slots || m.reserved[0]>=actual_slots || m.reserved[1]>=actual_slots)
                throw std::runtime_error("Vulkan: material references a missing texture");
        for (const std::uint32_t id : data.environment_textures) {
            if (!id || id >= actual_slots || !source[id - 1].width || source[id - 1].height != source[id - 1].width * 6)
                throw std::runtime_error("Vulkan: environment texture is not a complete six-face cube");
        }

        VisualMapStats stats;
        stats.textures = static_cast<std::uint32_t>(source.size());
        stats.materials = static_cast<std::uint32_t>(data.materials.size() - 1);
        stats.vertices = data.vertices.size();
        stats.opaque_triangles = data.opaque_indices.size() / 3;
        stats.blend_triangles = (data.blend_indices.size()+data.hair_indices.size()) / 3;
        stats.texture_bytes = upload_textures(source,false,false,nullptr,progress);
        stage("environment cubes");
        stats.texture_bytes += data.environment_textures.empty()?upload_textures({},true):upload_textures(source,true,false,nullptr,progress,data.environment_textures);
        stats.environment_cubes = static_cast<std::uint32_t>(data.environment_textures.size());
        stage("geometry");
        blend_triangles = build_blend_triangles(data);
        if (!blend_triangles.empty())
            for (Buffer& b : sorted_blend)
                b = make_buffer(blend_triangles.size() * 3 * sizeof(std::uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

        upload(map_vertices, data.vertices.data(), data.vertices.size() * sizeof(assets::SkateVertex),
               static_cast<std::uint32_t>(data.vertices.size()),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,progress);
        std::vector<std::uint32_t> indices(data.opaque_indices);
        indices.insert(indices.end(), data.blend_indices.begin(), data.blend_indices.end());
        indices.insert(indices.end(), data.hair_indices.begin(), data.hair_indices.end());
        upload(map_indices, indices.data(), indices.size() * 4, static_cast<std::uint32_t>(indices.size()), VK_BUFFER_USAGE_INDEX_BUFFER_BIT,progress);
        map_total_opaque_indices = static_cast<std::uint32_t>(data.opaque_indices.size());
        map_opaque_indices = data.map_opaque_count;
        map_blend_indices = data.map_blend_count;
        actor_opaque_first = data.actor_opaque_first;
        actor_opaque_indices = data.actor_opaque_count;
        actor_opaque_casters = data.actor_opaque_caster_count;
        board_opaque_first = data.board_opaque_first;
        model_vertex_first = data.model_vertex_first;
        model_vertex_count = data.model_vertex_count;
        board_opaque_indices = data.board_opaque_count;
        actor_blend_first = data.actor_blend_first;
        actor_blend_indices = data.actor_blend_count;
        actor_blend_casters = data.actor_blend_caster_count;
        actor_hair_first=data.actor_hair_first;
        actor_hair_indices=data.actor_hair_count;
        board_blend_first = data.board_blend_first;
        board_blend_indices = data.board_blend_count;
        map_opaque_runs = cull_runs(data, 0, data.map_opaque_count);
        actor_opaque_runs = cull_runs(data, data.actor_opaque_first, data.actor_opaque_count);
        board_opaque_runs = cull_runs(data, data.board_opaque_first, data.board_opaque_count);
        upload(map_materials, data.materials.data(), data.materials.size() * sizeof(VisualMaterial),
               static_cast<std::uint32_t>(data.materials.size()), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,progress);

        stage("descriptors");
        // Basic sampling: repeat, trilinear, 8x anisotropic. Original sampler state is not recovered.
        VkSamplerCreateInfo s{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        s.magFilter = s.minFilter = VK_FILTER_LINEAR;
        s.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        s.anisotropyEnable = VK_TRUE;
        s.maxAnisotropy = std::min(8.f, limits.maxSamplerAnisotropy);
        s.maxLod = VK_LOD_CLAMP_NONE;
        check(vkCreateSampler(device, &s, nullptr, &samplers[0]), "vkCreateSampler(base)");
        auto decal_sampler=s;decal_sampler.addressModeU=decal_sampler.addressModeV=decal_sampler.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        check(vkCreateSampler(device,&decal_sampler,nullptr,&samplers[3]),"vkCreateSampler(decal clamp)");
        // Lightmap atlas: clamped, bilinear, mip 0, no anisotropy (recomp scene.hlsl's recorded fetch).
        VkSamplerCreateInfo lm = s;
        lm.addressModeU = lm.addressModeV = lm.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        lm.anisotropyEnable = VK_FALSE;
        lm.maxAnisotropy = 1.f;
        lm.maxLod = 0.f;
        check(vkCreateSampler(device, &lm, nullptr, &samplers[1]), "vkCreateSampler(lightmap)");
        // Environment cube: trilinear over the generated per-face mips (diagnostic choice).
        VkSamplerCreateInfo env = s;
        env.addressModeU = env.addressModeV = env.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        env.anisotropyEnable = VK_FALSE;
        env.maxAnisotropy = 1.f;
        check(vkCreateSampler(device, &env, nullptr, &samplers[2]), "vkCreateSampler(environment)");

        const VkDescriptorSetLayoutBinding bindings[] = {
            {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, static_cast<std::uint32_t>(slots), VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT, nullptr},
            {2, VK_DESCRIPTOR_TYPE_SAMPLER, static_cast<std::uint32_t>(samplers.size()), VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT, nullptr},
            {3, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, static_cast<std::uint32_t>(cube_slots), VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            // Shadows and deck occlusion (map.frag, research/SHADOWS.md).
            {4, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {5, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {6, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {7, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {8, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {9, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {10, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
        VkDescriptorSetLayoutCreateInfo sl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        sl.bindingCount = static_cast<std::uint32_t>(std::size(bindings));
        sl.pBindings = bindings;
        if(!reuse_pipelines)check(vkCreateDescriptorSetLayout(device, &sl, nullptr, &map_set_layout), "vkCreateDescriptorSetLayout(map)");
        const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, static_cast<std::uint32_t>(slots + cube_slots + 3)},
                                              {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1},
                                              {VK_DESCRIPTOR_TYPE_SAMPLER, static_cast<std::uint32_t>(samplers.size() + 3)},
                                              {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1}};
        VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pi.maxSets = 1;
        pi.poolSizeCount = 4;
        pi.pPoolSizes = sizes;
        check(vkCreateDescriptorPool(device, &pi, nullptr, &map_pool), "vkCreateDescriptorPool(map)");
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = map_pool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &map_set_layout;
        check(vkAllocateDescriptorSets(device, &ai, &map_set), "vkAllocateDescriptorSets(map)");
        std::vector<VkDescriptorImageInfo> image_infos(slots);
        for (std::size_t i = 0; i < slots; ++i)
            image_infos[i] = {VK_NULL_HANDLE, i<textures.size()&&textures[i].view ? textures[i].view : textures[0].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        std::array<VkDescriptorImageInfo, std::tuple_size_v<decltype(samplers)>> sampler_infos{};
        for (std::size_t i = 0; i < samplers.size(); ++i) sampler_infos[i].sampler = samplers[i];
        std::vector<VkDescriptorImageInfo> cube_infos(cube_slots);
        for (std::size_t i = 0; i < cube_slots; ++i)
            cube_infos[i] = {VK_NULL_HANDLE, cube_textures[i].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        const VkDescriptorBufferInfo materials_info{map_materials.buffer, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet writes[4]{};
        writes[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, map_set, 0, 0, static_cast<std::uint32_t>(slots),
                     VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, image_infos.data(), nullptr, nullptr};
        writes[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, map_set, 1, 0, 1,
                     VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, nullptr, &materials_info, nullptr};
        writes[2] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, map_set, 2, 0, static_cast<std::uint32_t>(samplers.size()),
                     VK_DESCRIPTOR_TYPE_SAMPLER, sampler_infos.data(), nullptr, nullptr};
        writes[3] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, map_set, 3, 0, static_cast<std::uint32_t>(cube_slots),
                     VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, cube_infos.data(), nullptr, nullptr};
        vkUpdateDescriptorSets(device, 4, writes, 0, nullptr);
        write_map_shadow_descriptors();

        VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PushConstants)};
        VkPipelineLayoutCreateInfo l{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        l.setLayoutCount = 1;
        l.pSetLayouts = &map_set_layout;
        l.pushConstantRangeCount = 1;
        l.pPushConstantRanges = &range;
        if(!reuse_pipelines)check(vkCreatePipelineLayout(device, &l, nullptr, &map_layout), "vkCreatePipelineLayout(map)");
        if(reuse_pipelines){
            std::cout<<"LOADING pipelines reused capacity="<<slots<<" cubes="<<cube_slots<<'\n';
            stage("complete");return stats;
        }
        const VkVertexInputBindingDescription mb{0, sizeof(assets::SkateVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        const VkVertexInputAttributeDescription ma[] = {
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(assets::SkateVertex, position)},
            {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(assets::SkateVertex, uv)},
            {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(assets::SkateVertex, lightmap_uv)},
            {3, 0, VK_FORMAT_R32_UINT, offsetof(assets::SkateVertex, material)},
            {4, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(assets::SkateVertex, decal_uv)},
            {5, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(assets::SkateVertex, normal)},
            {6, 0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(assets::SkateVertex, tangent_frame)},
            {12,0,VK_FORMAT_R32_SFLOAT,offsetof(assets::SkateVertex,tangent_frame)}};
        // Culling follows TU3's per-effect rasterizer state (research/CULLING.md). The opaque pipeline takes the cull mode per draw
        // (cull runs of VisualMaterial culls_back); the sorted blend draw stays unculled and map.frag drops the back faces of culled
        // materials, which gives the same image. Hair: TU3 pass 0 culls CCW (FRONT here), pass 1 culls CW (BACK); its pass 2 (same
        // cull as pass 1, own depth/blend states) is not drawn.
        // Pipeline compilation can take seconds in the driver. A dedicated pipeline
        // cache used only by this worker and unpublished output handles are independent of queue
        // submission/presentation, which remain on the constructing thread.
        stage("pipelines");
        const auto compile=[&]{
            load_map_pipeline_cache();
            std::array<VkPipeline,4> result{};
            try{
                result[0]=make_pipeline(map_vert_spv,map_frag_spv,mb,ma,VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,true,false,map_layout,false,true,VK_CULL_MODE_NONE,false,map_pipeline_cache,true);
                result[1]=make_pipeline(map_vert_spv,map_frag_spv,mb,ma,VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,false,false,map_layout,true,true,VK_CULL_MODE_NONE,false,map_pipeline_cache);
                result[2]=make_pipeline(map_vert_spv,map_frag_spv,mb,ma,VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,false,false,map_layout,true,true,VK_CULL_MODE_FRONT_BIT,true,map_pipeline_cache);
                result[3]=make_pipeline(map_vert_spv,map_frag_spv,mb,ma,VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,false,false,map_layout,true,true,VK_CULL_MODE_BACK_BIT,true,map_pipeline_cache);
            }catch(...){for(auto pipeline:result)if(pipeline)vkDestroyPipeline(device,pipeline,nullptr);throw;}
            save_map_pipeline_cache();
            return result;
        };
        std::array<VkPipeline,4> ready;
        if(progress){auto pending=std::async(std::launch::async,compile);
            while(pending.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)progress();
            ready=pending.get();
        }else ready=compile();
        map_opaque_pipeline=ready[0];map_blend_pipeline=ready[1];hair_back_faces=ready[2];hair_front_faces=ready[3];
        map_texture_capacity=slots;map_cube_capacity=cube_slots;
        stage("complete");
        return stats;
    }

    void update_ui_texture(std::uint32_t slot,const assets::SkateTexture& source) {
        if(slot>=ui_sizes.size()||ui_sizes[slot]!=std::pair{source.width,source.height}||
           source.rgba.size()!=std::size_t(source.width)*source.height*4)
            throw std::runtime_error("Vulkan: invalid UI texture update");
        vkDeviceWaitIdle(device);
        const auto bytes=static_cast<VkDeviceSize>(source.rgba.size());
        Buffer staging=make_buffer(bytes,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        void* mapped=nullptr;check(vkMapMemory(device,staging.memory,0,bytes,0,&mapped),"vkMapMemory(movie)");
        std::memcpy(mapped,source.rgba.data(),source.rgba.size());vkUnmapMemory(device,staging.memory);
        const auto image=ui_textures[slot+1].image;const auto levels=mip_count(source.width,source.height);
        one_time_submit([&](VkCommandBuffer cb){
            auto barrier=[&](std::uint32_t first,std::uint32_t count,VkImageLayout old,VkImageLayout next,VkPipelineStageFlags2 ss,VkAccessFlags2 sa,VkPipelineStageFlags2 ds,VkAccessFlags2 da){
                VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};b.srcStageMask=ss;b.srcAccessMask=sa;b.dstStageMask=ds;b.dstAccessMask=da;b.oldLayout=old;b.newLayout=next;
                b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=image;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,first,count,0,1};VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};dep.imageMemoryBarrierCount=1;dep.pImageMemoryBarriers=&b;vkCmdPipelineBarrier2(cb,&dep);
            };
            const auto t=VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
            barrier(0,levels,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT,VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,t,VK_ACCESS_2_TRANSFER_WRITE_BIT);
            VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};copy.imageExtent={source.width,source.height,1};vkCmdCopyBufferToImage(cb,staging.buffer,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
            std::int32_t w=static_cast<std::int32_t>(source.width),h=static_cast<std::int32_t>(source.height);
            for(std::uint32_t level=1;level<levels;++level){
                barrier(level-1,1,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,t,VK_ACCESS_2_TRANSFER_WRITE_BIT,t,VK_ACCESS_2_TRANSFER_READ_BIT);
                VkImageBlit blit{};blit.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,level-1,0,1};blit.srcOffsets[1]={w,h,1};w=std::max(1,w/2);h=std::max(1,h/2);blit.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,level,0,1};blit.dstOffsets[1]={w,h,1};vkCmdBlitImage(cb,image,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&blit,VK_FILTER_LINEAR);
            }
            barrier(levels-1,1,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,t,VK_ACCESS_2_TRANSFER_WRITE_BIT,t,VK_ACCESS_2_TRANSFER_READ_BIT);
            barrier(0,levels,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,t,VK_ACCESS_2_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT,VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        });destroy(staging);
    }

    void upload_ui_textures(std::span<const assets::SkateTexture> source) {
        vkDeviceWaitIdle(device);
        destroy_ui();
        const std::uint64_t image_count = source.size() + 1ull;
        if (image_count > limits.maxPerStageDescriptorSampledImages || image_count > limits.maxDescriptorSetSampledImages)
            throw std::runtime_error("Vulkan: too many APT textures for one descriptor array on this device");
        for (const auto& texture : source) {
            const std::uint64_t expected = std::uint64_t{texture.width} * texture.height * 4;
            if (!texture.width || !texture.height || expected != texture.rgba.size())
                throw std::runtime_error("Vulkan: invalid decoded APT texture '" + texture.name + "'");
        }
        upload_textures(source, false, true);
        ui_sizes.clear();for(const auto& t:source)ui_sizes.emplace_back(t.width,t.height);

        VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
        sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler.maxLod = VK_LOD_CLAMP_NONE;
        check(vkCreateSampler(device, &sampler, nullptr, &ui_samplers[0]), "vkCreateSampler(APT clamp)");
        sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        check(vkCreateSampler(device, &sampler, nullptr, &ui_samplers[1]), "vkCreateSampler(APT wrap)");

        const std::uint32_t count = static_cast<std::uint32_t>(ui_textures.size());
        const VkDescriptorSetLayoutBinding bindings[] = {
            {0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, count, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_SAMPLER, static_cast<std::uint32_t>(ui_samplers.size()), VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
        VkDescriptorSetLayoutCreateInfo set_info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        set_info.bindingCount = 2;
        set_info.pBindings = bindings;
        check(vkCreateDescriptorSetLayout(device, &set_info, nullptr, &ui_set_layout), "vkCreateDescriptorSetLayout(APT)");
        const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, count},
                                               {VK_DESCRIPTOR_TYPE_SAMPLER, static_cast<std::uint32_t>(ui_samplers.size())}};
        VkDescriptorPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pool_info.maxSets = 1;
        pool_info.poolSizeCount = 2;
        pool_info.pPoolSizes = sizes;
        check(vkCreateDescriptorPool(device, &pool_info, nullptr, &ui_pool), "vkCreateDescriptorPool(APT)");
        VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        allocate.descriptorPool = ui_pool;
        allocate.descriptorSetCount = 1;
        allocate.pSetLayouts = &ui_set_layout;
        check(vkAllocateDescriptorSets(device, &allocate, &ui_set), "vkAllocateDescriptorSets(APT)");
        std::vector<VkDescriptorImageInfo> descriptor_images(count);
        for (std::uint32_t i = 0; i < count; ++i)
            descriptor_images[i] = {VK_NULL_HANDLE, ui_textures[i].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        std::array<VkDescriptorImageInfo, 2> descriptor_samplers{};
        for (std::size_t i = 0; i < descriptor_samplers.size(); ++i) descriptor_samplers[i].sampler = ui_samplers[i];
        const VkWriteDescriptorSet writes[] = {
            {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ui_set, 0, 0, count, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, descriptor_images.data(), nullptr, nullptr},
            {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, ui_set, 1, 0, static_cast<std::uint32_t>(descriptor_samplers.size()), VK_DESCRIPTOR_TYPE_SAMPLER, descriptor_samplers.data(), nullptr, nullptr}};
        vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);

        VkPushConstantRange range{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(std::uint32_t)};
        VkPipelineLayoutCreateInfo layout_info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layout_info.setLayoutCount = 1;
        layout_info.pSetLayouts = &ui_set_layout;
        layout_info.pushConstantRangeCount = 1;
        layout_info.pPushConstantRanges = &range;
        check(vkCreatePipelineLayout(device, &layout_info, nullptr, &ui_layout), "vkCreatePipelineLayout(APT)");
        const VkVertexInputBindingDescription binding{0, sizeof(UiVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        const VkVertexInputAttributeDescription attributes[] = {
            {0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(UiVertex, position)},
            {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(UiVertex, uv)},
            {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(UiVertex, colour)},
            {3, 0, VK_FORMAT_R32_UINT, offsetof(UiVertex, texture)}};
        ui_pipeline = make_pipeline(ui_vert_spv, ui_frag_spv, binding, attributes, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
                                    false, true, ui_layout, true, false);
        // Ribbons: scene pass (multisampled, depth attachment), depth test without depth write, both sides.
        VkPushConstantRange ribbon_range{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 80};
        layout_info.pPushConstantRanges = &ribbon_range;
        check(vkCreatePipelineLayout(device, &layout_info, nullptr, &ribbon_layout), "vkCreatePipelineLayout(ribbons)");
        const VkVertexInputBindingDescription ribbon_binding{0, sizeof(RibbonVertex), VK_VERTEX_INPUT_RATE_VERTEX};
        const VkVertexInputAttributeDescription ribbon_attributes[] = {
            {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(RibbonVertex, position)},
            {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(RibbonVertex, uv)},
            {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(RibbonVertex, colour)},
            {3, 0, VK_FORMAT_R32_UINT, offsetof(RibbonVertex, texture)}};
        ribbon_blend = make_pipeline(ribbon_vert_spv, ribbon_frag_spv, ribbon_binding, ribbon_attributes, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
                                     false, false, ribbon_layout, true, true);
        ribbon_add = make_pipeline(ribbon_vert_spv, ribbon_frag_spv, ribbon_binding, ribbon_attributes, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
                                   false, false, ribbon_layout, false, true, VK_CULL_MODE_NONE, false, VK_NULL_HANDLE, false, true);
    }
    static void image_barrier(VkCommandBuffer cb, VkImage image, VkImageAspectFlags aspect,
                              VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access, VkImageLayout old_layout,
                              VkPipelineStageFlags2 dst_stage, VkAccessFlags2 dst_access, VkImageLayout new_layout) {
        VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        b.srcStageMask = src_stage;
        b.srcAccessMask = src_access;
        b.dstStageMask = dst_stage;
        b.dstAccessMask = dst_access;
        b.oldLayout = old_layout;
        b.newLayout = new_layout;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {aspect, 0, 1, 0, 1};
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.imageMemoryBarrierCount = 1;
        dep.pImageMemoryBarriers = &b;
        vkCmdPipelineBarrier2(cb, &dep);
    }

    bool draw(const FrameParams& p, Capture* capture) {
        if (swapchain_dirty && !recreate_swapchain()) return false;
        if (!swapchain) return false;
        using timing_clock = std::chrono::steady_clock;
        const auto draw_began = timing_pool ? timing_clock::now() : timing_clock::time_point{};
        const auto timing_since = [](timing_clock::time_point from) { return std::chrono::duration<double, std::milli>(timing_clock::now() - from).count(); };
        if (timing_pool && timing_last_draw != timing_clock::time_point{}) {
            timing_interval_ms += std::chrono::duration<double, std::milli>(draw_began - timing_last_draw).count();
            ++timing_intervals;
        }
        check(vkWaitForFences(device, 1, &in_flight[frame], VK_TRUE, UINT64_MAX), "vkWaitForFences");
        const auto fenced = timing_pool ? timing_clock::now() : timing_clock::time_point{};
        std::uint32_t index = 0;
        VkResult acquired = vkAcquireNextImageKHR(device, swapchain, UINT64_MAX, image_available[frame], VK_NULL_HANDLE, &index);
        if (timing_pool && timing_intervals) {
            timing_fence_ms += std::chrono::duration<double, std::milli>(fenced - draw_began).count();
            timing_acquire_ms += timing_since(fenced);
        }
        if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
            recreate_swapchain();
            return false;
        }
        if (acquired != VK_SUBOPTIMAL_KHR) check(acquired, "vkAcquireNextImageKHR");
        check(vkResetFences(device, 1, &in_flight[frame]), "vkResetFences");

        ensure_render_targets();
        const VkExtent2D internal{render_size.width, render_size.height};
        const bool capture_window = capture && capture->window && swapchain_readable;
        const VkExtent2D captured = capture_window ? extent : internal;
        const VkDeviceSize capture_bytes = VkDeviceSize{captured.width} * captured.height * 4;
        if (capture && readback.size != capture_bytes) {
            destroy(readback);
            readback = make_buffer(capture_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                   VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        }

        if (!p.ui.vertices.empty()) {
            if (!ui_pipeline || !ui_set) throw std::runtime_error("Vulkan: APT UI textures are not uploaded");
            Buffer& b = ui_vertices[frame];
            const VkDeviceSize need = p.ui.vertices.size_bytes();
            if (b.size < need) {
                destroy(b);
                b = make_buffer(std::max<VkDeviceSize>(need * 2, 64 * 1024), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            }
            void* mapped = nullptr;
            check(vkMapMemory(device, b.memory, 0, need, 0, &mapped), "vkMapMemory(APT vertices)");
            std::memcpy(mapped, p.ui.vertices.data(), static_cast<std::size_t>(need));
            vkUnmapMemory(device, b.memory);
            b.count = static_cast<std::uint32_t>(p.ui.vertices.size());
            const std::size_t texture_count = ui_textures.size() - 1;
            for (const UiVertex& v : p.ui.vertices)
                if (v.texture != std::numeric_limits<std::uint32_t>::max() && v.texture >= texture_count)
                    throw std::runtime_error("Vulkan: APT vertex texture index is out of range");
            for (const UiBatch& batch : p.ui.batches)
                if (batch.vertex_count % 3 || std::uint64_t{batch.first_vertex} + batch.vertex_count > p.ui.vertices.size())
                    throw std::runtime_error("Vulkan: invalid APT UI triangle batch");
        } else if (!p.ui.batches.empty()) {
            throw std::runtime_error("Vulkan: APT UI batches supplied without vertices");
        }
        if (!blend_triangles.empty() && p.show_map) {
            // This frame's fence has completed: its host-visible index buffer may be
            // rewritten without touching the other frame in flight.
            const auto sorted = sort_blend_triangles(blend_triangles, p.view_projection);
            Buffer& b = sorted_blend[frame];
            void* mapped = nullptr;
            check(vkMapMemory(device, b.memory, 0, b.size, 0, &mapped), "vkMapMemory(blend indices)");
            std::memcpy(mapped, sorted.data(), sorted.size() * sizeof(std::uint32_t));
            vkUnmapMemory(device, b.memory);
        }

        // Dynamic board/actor stream: this frame's fence has completed, so its
        // host-visible buffer may be rewritten. Both the shadow casters and the
        // scene's board pass read it.
        std::int32_t board_base = 0;
        const bool dynamic_board = p.show_board && !p.board_vertices.empty();
        if (dynamic_board) {
            if (p.board_vertices.size() != model_vertex_count || model_vertex_first > INT32_MAX)
                throw std::invalid_argument("Dynamic board vertex count/base differs from upload");
            Buffer& buffer = board_vertices[frame];
            const VkDeviceSize size = p.board_vertices.size_bytes();
            if (buffer.size < size) {
                destroy(buffer);
                buffer = make_buffer(size, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            }
            void* mapped = nullptr;
            check(vkMapMemory(device, buffer.memory, 0, size, 0, &mapped), "vkMapMemory(board)");
            std::memcpy(mapped, p.board_vertices.data(), static_cast<std::size_t>(size));
            vkUnmapMemory(device, buffer.memory);
            board_base = -static_cast<std::int32_t>(model_vertex_first);
        }
        write_shadow_uniform(p);

        VkCommandBuffer cb = commands[frame];
        check(vkResetCommandBuffer(cb, 0), "vkResetCommandBuffer");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(cb, &begin), "vkBeginCommandBuffer");
        read_timing();
        if (timing_pool) {
            vkCmdResetQueryPool(cb, timing_pool, frame * 3, 3);
            vkCmdWriteTimestamp2(cb, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, timing_pool, frame * 3);
            timing_written[frame] = true;
        }

        // ---- Skate 3 shadow passes (always recorded so the atlases hold valid layouts) ----
        // HOST: only the dynamic world-space board/actor stream casts. The hat casts none (it sits after the caster
        // counts of the actor ranges, VisualMapData::actor_*_caster_count): TU3 keeps the Create-A-Skater hat out of its
        // shadow passes.
        const bool casters = p.shadows.enabled && dynamic_board && map_set;
        FrameParams caster_frame;
        const FrameParams& shadow_frame = casters ? p : caster_frame;
        record_shadow_passes(cb, shadow_frame, [&](VkCommandBuffer c) {
            const VkDeviceSize origin = 0;
            vkCmdBindVertexBuffers(c, 0, 1, &board_vertices[frame].buffer, &origin);
            vkCmdBindIndexBuffer(c, map_indices.buffer, 0, VK_INDEX_TYPE_UINT32);
            if (board_opaque_indices) vkCmdDrawIndexed(c, board_opaque_indices, 1, board_opaque_first, board_base, 0);
            if (board_blend_indices) vkCmdDrawIndexed(c, board_blend_indices, 1, board_blend_first, board_base, 0);
            if (p.board_stream_includes_actor) {
                if (actor_opaque_casters) vkCmdDrawIndexed(c, actor_opaque_casters, 1, actor_opaque_first, board_base, 0);
                if (actor_blend_casters) vkCmdDrawIndexed(c, actor_blend_casters, 1, actor_blend_first, board_base, 0);
                if (actor_hair_indices) vkCmdDrawIndexed(c, actor_hair_indices, 1, actor_hair_first, board_base, 0);
            }
            if (prop_indices.count && prop_vertices.count) { // object dropper props cast too (they are dynamic world geometry)
                vkCmdBindVertexBuffers(c, 0, 1, &prop_vertices.buffer, &origin);
                vkCmdBindIndexBuffer(c, prop_indices.buffer, 0, VK_INDEX_TYPE_UINT32);
                vkCmdDrawIndexed(c, prop_indices.count, 1, 0, 0, 0);
            }
        });

        // ---- Scene: every pass renders at the internal resolution ----
        // Internal targets are shared by frames in flight: order after the previous
        // frame's present blit or upscale pass / capture copy and depth tests.
        image_barrier(cb, colour_image, VK_IMAGE_ASPECT_COLOR_BIT,
                      VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0, VK_IMAGE_LAYOUT_UNDEFINED,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        if (msaa_image)
            image_barrier(cb, msaa_image, VK_IMAGE_ASPECT_COLOR_BIT,
                          VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                          VK_IMAGE_LAYOUT_UNDEFINED, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                          VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        image_barrier(cb, depth_image, VK_IMAGE_ASPECT_DEPTH_BIT,
                      VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                      VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                      VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                      VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                      VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);

        VkRenderingAttachmentInfo colour{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        colour.imageView = colour_view;
        colour.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colour.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colour.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colour.clearValue.color = {{p.clear_colour[0], p.clear_colour[1], p.clear_colour[2], 1.f}};
        if (msaa_image) {
            colour.imageView = msaa_view;
            colour.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE; // only the resolved image is used after the pass
            colour.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
            colour.resolveImageView = colour_view;
            colour.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        }
        VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        depth.imageView = depth_view;
        depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depth.clearValue.depthStencil = {0.f, 0}; // reverse-Z: 0 is infinitely far
        VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
        rendering.renderArea = {{0, 0}, internal};
        rendering.layerCount = 1;
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments = &colour;
        rendering.pDepthAttachment = &depth;
        vkCmdBeginRendering(cb, &rendering);

        const VkViewport viewport{0.f, 0.f, static_cast<float>(internal.width), static_cast<float>(internal.height), 0.f, 1.f};
        const VkRect2D scissor{{0, 0}, internal};
        vkCmdSetViewport(cb, 0, 1, &viewport);
        vkCmdSetScissor(cb, 0, 1, &scissor);

        PushConstants push{};
        std::memcpy(push.view_projection, p.view_projection.data(), sizeof push.view_projection);
        push.camera_position[0] = p.camera_position.x;
        push.camera_position[1] = p.camera_position.y;
        push.camera_position[2] = p.camera_position.z;
        push.mode[0] = static_cast<std::uint32_t>(p.colour);
        push.mode[1] = static_cast<std::uint32_t>(p.wire);
        push.mode[2] = p.picked_triangle;
        push.mode[3] = static_cast<std::uint32_t>(p.filter);
        push.extra[0] = p.filter_value;
        const VkShaderStageFlags stages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        const VkDeviceSize zero = 0;
        if ((p.show_map || p.show_skater || p.show_board) && map_set && map_vertices.count) {
            PushConstants map_push = push;
            map_push.mode[0] = static_cast<std::uint32_t>(p.map_view);
            // reference cube mip bias log2(width / 640), from the width of the 16:9 frame at this height (internal.width at 16:9)
            map_push.extra[0] = (internal.height * 16u + 4u) / 9u;
            map_push.extra[1] = std::bit_cast<std::uint32_t>(p.exposure);
            map_push.extra[2] = std::bit_cast<std::uint32_t>(p.world_exposure);
            map_push.extra[3] = p.glass_response ? 1u : 0u;
            vkCmdBindVertexBuffers(cb, 0, 1, &map_vertices.buffer, &zero);
            vkCmdBindIndexBuffer(cb, map_indices.buffer, 0, VK_INDEX_TYPE_UINT32);
            const std::uint32_t frame_offset = static_cast<std::uint32_t>(frame * shadow_uniform_stride);
            vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, map_layout, 0, 1, &map_set, 1, &frame_offset);
            // Opaque ranges, after binding map_opaque_pipeline (dynamic cull mode): each run with TU3's cull state, in index order.
            const auto draw_opaque = [&](const std::vector<CullRun>& runs, std::int32_t vertex_offset) {
                for (const CullRun& run : runs) {
                    vkCmdSetCullMode(cb, run.cull_back ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE);
                    vkCmdDrawIndexed(cb, run.count, 1, run.first, vertex_offset, 0);
                }
            };
            if (p.show_map) {
                vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, map_opaque_pipeline);
                vkCmdPushConstants(cb, map_layout, stages, 0, sizeof map_push, &map_push);
                if (map_opaque_indices) draw_opaque(map_opaque_runs, 0);
                if (prop_indices.count && prop_vertices.count) { // object dropper props, then the map buffers again
                    vkCmdBindVertexBuffers(cb, 0, 1, &prop_vertices.buffer, &zero);
                    vkCmdBindIndexBuffer(cb, prop_indices.buffer, 0, VK_INDEX_TYPE_UINT32);
                    vkCmdDrawIndexed(cb, prop_indices.count, 1, 0, 0, 0);
                    vkCmdBindVertexBuffers(cb, 0, 1, &map_vertices.buffer, &zero);
                    vkCmdBindIndexBuffer(cb, map_indices.buffer, 0, VK_INDEX_TYPE_UINT32);
                }
                // Camera-dependent stable far-to-near blended triangles (presentation approximation).
                if (map_blend_indices) {
                    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, map_blend_pipeline);
                    vkCmdBindIndexBuffer(cb, sorted_blend[frame].buffer, 0, VK_INDEX_TYPE_UINT32);
                    vkCmdDrawIndexed(cb, map_blend_indices, 1, 0, 0, 0);
                    vkCmdBindIndexBuffer(cb, map_indices.buffer, 0, VK_INDEX_TYPE_UINT32);
                }
            }
            if (p.show_skater && !p.board_stream_includes_actor) {
                std::memcpy(map_push.view_projection, p.skater_view_projection.data(), sizeof map_push.view_projection);
                vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, map_opaque_pipeline);
                vkCmdPushConstants(cb, map_layout, stages, 0, sizeof map_push, &map_push);
                if (actor_opaque_indices) draw_opaque(actor_opaque_runs, 0);
                if (actor_blend_indices) {
                    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, map_blend_pipeline);
                    vkCmdDrawIndexed(cb, actor_blend_indices, 1, actor_blend_first, 0, 0);
                }
                if(actor_hair_indices) {
                    vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,hair_back_faces);
                    vkCmdDrawIndexed(cb,actor_hair_indices,1,actor_hair_first,0,0);
                    vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,hair_front_faces);
                    vkCmdDrawIndexed(cb,actor_hair_indices,1,actor_hair_first,0,0);
                }
            }
            if (p.show_board) {
                if (dynamic_board) vkCmdBindVertexBuffers(cb, 0, 1, &board_vertices[frame].buffer, &zero);
                std::memcpy(map_push.view_projection, p.board_view_projection.data(), sizeof map_push.view_projection);
                vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, map_opaque_pipeline);
                vkCmdPushConstants(cb, map_layout, stages, 0, sizeof map_push, &map_push);
                if (board_opaque_indices) draw_opaque(board_opaque_runs, board_base);
                if (board_blend_indices) {
                    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, map_blend_pipeline);
                    vkCmdPushConstants(cb, map_layout, stages, 0, sizeof map_push, &map_push);
                    vkCmdDrawIndexed(cb, board_blend_indices, 1, board_blend_first, board_base, 0);
                }
                if (p.board_stream_includes_actor && !p.board_vertices.empty()) {
                    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, map_opaque_pipeline);
                    vkCmdPushConstants(cb, map_layout, stages, 0, sizeof map_push, &map_push);
                    if (actor_opaque_indices) draw_opaque(actor_opaque_runs, board_base);
                    if (actor_blend_indices) {
                        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, map_blend_pipeline);
                        vkCmdDrawIndexed(cb, actor_blend_indices, 1, actor_blend_first, board_base, 0);
                    }
                    if(actor_hair_indices) {
                        vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,hair_back_faces);
                        vkCmdDrawIndexed(cb,actor_hair_indices,1,actor_hair_first,board_base,0);
                        vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,hair_front_faces);
                        vkCmdDrawIndexed(cb,actor_hair_indices,1,actor_hair_first,board_base,0);
                    }
                }
            }
        }
        if (p.show_collision && collision.count) {
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, collision_pipeline);
            vkCmdPushConstants(cb, layout, stages, 0, sizeof push, &push);
            vkCmdBindVertexBuffers(cb, 0, 1, &collision.buffer, &zero);
            vkCmdDraw(cb, collision.count, 1, 0, 0);
        }
        // Debug lines for this frame: the frame's fence was waited above, so its buffer is free.
        const std::size_t debug_vertices = p.debug_tested.size() + p.debug_on_top.size();
        if (debug_vertices) {
            Buffer& db = debug_lines[frame];
            const VkDeviceSize need = debug_vertices * sizeof(LineVertex);
            if (db.size < need) {
                if (debug_mapped[frame]) vkUnmapMemory(device, db.memory);
                destroy(db);
                db = make_buffer(std::max<VkDeviceSize>(need * 2, 64 * 1024), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
                check(vkMapMemory(device, db.memory, 0, VK_WHOLE_SIZE, 0, &debug_mapped[frame]), "vkMapMemory(debug lines)");
            }
            auto* out = static_cast<LineVertex*>(debug_mapped[frame]);
            std::copy(p.debug_tested.begin(), p.debug_tested.end(), out);
            std::copy(p.debug_on_top.begin(), p.debug_on_top.end(), out + p.debug_tested.size());
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, lines_pipeline);
            vkCmdPushConstants(cb, layout, stages, 0, sizeof push, &push);
            vkCmdBindVertexBuffers(cb, 0, 1, &db.buffer, &zero);
            if (!p.debug_tested.empty()) {
                vkCmdSetDepthTestEnable(cb, VK_TRUE);
                vkCmdDraw(cb, static_cast<std::uint32_t>(p.debug_tested.size()), 1, 0, 0);
            }
        }
        if (p.show_gizmos && lines.count) {
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, lines_pipeline);
            vkCmdPushConstants(cb, layout, stages, 0, sizeof push, &push);
            vkCmdSetDepthTestEnable(cb, p.gizmos_on_top ? VK_FALSE : VK_TRUE);
            vkCmdBindVertexBuffers(cb, 0, 1, &lines.buffer, &zero);
            vkCmdDraw(cb, lines.count, 1, 0, 0);
        }
        if (!p.debug_on_top.empty()) {
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, lines_pipeline);
            vkCmdPushConstants(cb, layout, stages, 0, sizeof push, &push);
            vkCmdSetDepthTestEnable(cb, VK_FALSE);
            vkCmdBindVertexBuffers(cb, 0, 1, &debug_lines[frame].buffer, &zero);
            vkCmdDraw(cb, static_cast<std::uint32_t>(p.debug_on_top.size()), 1,
                      static_cast<std::uint32_t>(p.debug_tested.size()), 0);
        }
        if (!p.ribbons.empty() && ribbon_blend && ribbon_add && ui_set) { // visual-indicator ribbons after the world
            Buffer& rb = ribbon_vertices[frame];
            const VkDeviceSize need = p.ribbons.size_bytes();
            if (rb.size < need) {
                destroy(rb);
                rb = make_buffer(std::max<VkDeviceSize>(need * 2, 64 * 1024), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            }
            void* mapped = nullptr;
            check(vkMapMemory(device, rb.memory, 0, need, 0, &mapped), "vkMapMemory(ribbons)");
            std::memcpy(mapped, p.ribbons.data(), static_cast<std::size_t>(need));
            vkUnmapMemory(device, rb.memory);
            const std::size_t texture_count = ui_textures.size() - 1;
            vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, ribbon_layout, 0, 1, &ui_set, 0, nullptr);
            vkCmdBindVertexBuffers(cb, 0, 1, &rb.buffer, &zero);
            for (const RibbonBatch& batch : p.ribbon_batches) {
                if (batch.first_vertex + batch.vertex_count > p.ribbons.size()) continue;
                if (batch.vertex_count && p.ribbons[batch.first_vertex].texture >= texture_count) continue;
                vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, batch.additive ? ribbon_add : ribbon_blend);
                struct { float view_projection[16]; std::uint32_t sampler_id, pad[3]; } rp{};
                std::memcpy(rp.view_projection, push.view_projection, sizeof rp.view_projection);
                rp.sampler_id = batch.wrapped ? 1u : 0u;
                vkCmdPushConstants(cb, ribbon_layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof rp, &rp);
                vkCmdDraw(cb, batch.vertex_count, 1, batch.first_vertex, 0);
            }
        }
        vkCmdEndRendering(cb); // scene (resolved into colour_image when multisampled)
        if((p.bloom.enabled||p.bloom.native_output)&&p.map_view==MapView::lit)record_bloom(cb,p);
        if (p.screen_blur.enabled && (p.screen_blur.radius[0] >= 0.01f || p.screen_blur.radius[1] >= 0.01f)) {
            // Retail sub_827D3740: copy the scene, hBlur into [1], vBlur back into the scene target,
            // both passes multiplying by the tint. The UI then draws on top.
            image_barrier(cb, colour_image, VK_IMAGE_ASPECT_COLOR_BIT,
                          VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                          VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                          VK_ACCESS_2_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            image_barrier(cb, blur_images[0], VK_IMAGE_ASPECT_COLOR_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT,
                          VK_IMAGE_LAYOUT_UNDEFINED, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            VkImageCopy copy{};
            copy.srcSubresource = copy.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            copy.extent = {internal.width, internal.height, 1};
            vkCmdCopyImage(cb, colour_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, blur_images[0],
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
            image_barrier(cb, blur_images[0], VK_IMAGE_ASPECT_COLOR_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                          VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                          VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            image_barrier(cb, blur_images[1], VK_IMAGE_ASPECT_COLOR_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0,
                          VK_IMAGE_LAYOUT_UNDEFINED, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                          VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            constexpr float tap = 0.0003125f; // blur_h/vBlurPS literal step per radius unit
            // The literal is a UV step of the 16:9 frame: the horizontal one keeps the 720-line scale off 16:9 (x1 at 16:9).
            const float blur_u = frame_x_scale({internal.width, internal.height});
            blur_pass(cb, blur_sets[0], blur_views[1], internal, p.screen_blur.radius[0] * tap * blur_u, 0.f, p.screen_blur.tint);
            image_barrier(cb, blur_images[1], VK_IMAGE_ASPECT_COLOR_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                          VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                          VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            image_barrier(cb, colour_image, VK_IMAGE_ASPECT_COLOR_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                          VK_ACCESS_2_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                          VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                          VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            blur_pass(cb, blur_sets[1], colour_view, internal, 0.f, p.screen_blur.radius[1] * tap, p.screen_blur.tint);
        }
        if (!p.ui.vertices.empty()) {
            // UI pass: single-sampled over the resolved (and possibly blurred) scene, no depth.
            image_barrier(cb, colour_image, VK_IMAGE_ASPECT_COLOR_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                          VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                          VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                          VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                          VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            VkRenderingAttachmentInfo ui_colour{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
            ui_colour.imageView = colour_view;
            ui_colour.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            ui_colour.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            ui_colour.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            VkRenderingInfo ui_rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
            ui_rendering.renderArea = {{0, 0}, internal};
            ui_rendering.layerCount = 1;
            ui_rendering.colorAttachmentCount = 1;
            ui_rendering.pColorAttachments = &ui_colour;
            vkCmdBeginRendering(cb, &ui_rendering);
            vkCmdSetViewport(cb, 0, 1, &viewport);
            vkCmdSetScissor(cb, 0, 1, &scissor);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, ui_pipeline);
            vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, ui_layout, 0, 1, &ui_set, 0, nullptr);
            vkCmdSetDepthTestEnable(cb, VK_FALSE);
            vkCmdBindVertexBuffers(cb, 0, 1, &ui_vertices[frame].buffer, &zero);
            for (const UiBatch& batch : p.ui.batches) {
                const std::uint32_t sampler_id = batch.wrapped ? 1u : 0u;
                vkCmdPushConstants(cb, ui_layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof sampler_id, &sampler_id);
                vkCmdDraw(cb, batch.vertex_count, 1, batch.first_vertex, 0);
            }
            vkCmdEndRendering(cb);
        }

        image_barrier(cb, colour_image, VK_IMAGE_ASPECT_COLOR_BIT,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

        // Capture is the internal image itself (unscaled, independent of the window)
        // unless Capture::window asks for the presented image below.
        if (capture && !capture_window) {
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = {internal.width, internal.height, 1};
            vkCmdCopyImageToBuffer(cb, colour_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback.buffer, 1, &region);
        }

        // ---- Presentation only: fit the internal image into the window ----
        // Identity copy when sizes match (match_output), linear when reducing
        // (supersampled fixed mode). Enlarging follows options.upscale: nearest (the
        // true internal pixels), a linear blit, or the bicubic pass (present.frag).
        if (timing_pool) vkCmdWriteTimestamp2(cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, timing_pool, frame * 3 + 1);
        const Rect fit = fit_preserving_aspect(render_size, {extent.width, extent.height});
        const bool bars = fit.width != extent.width || fit.height != extent.height;
        const bool enlarge = fit.width > internal.width || fit.height > internal.height;
        const bool bicubic = enlarge && options.upscale == UpscaleFilter::bicubic && !image_views.empty();
        present_path = bicubic ? "bicubic" : enlarge ? (options.upscale == UpscaleFilter::nearest ? "nearest" : "linear")
                     : fit.width < internal.width ? "reduce" : "copy";
        // The swapchain image's first access, which waits for image_available.
        const VkPipelineStageFlags2 present_stage = bicubic ? VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT : VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        VkAccessFlags2 present_access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        VkImageLayout present_layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        if (bicubic) {
            if (present_format != colour_format) {
                if (present_pipeline) { vkDeviceWaitIdle(device); vkDestroyPipeline(device, present_pipeline, nullptr); }
                present_pipeline = make_fullscreen_pipeline(present_frag_spv, colour_format, "present upscale");
                present_format = colour_format;
            }
            present_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
            present_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            image_barrier(cb, colour_image, VK_IMAGE_ASPECT_COLOR_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                          VK_ACCESS_2_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                          VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            image_barrier(cb, images[index], VK_IMAGE_ASPECT_COLOR_BIT, present_stage, 0, VK_IMAGE_LAYOUT_UNDEFINED,
                          present_stage, present_access, present_layout);
            VkRenderingAttachmentInfo target{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
            target.imageView = image_views[index];
            target.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            target.loadOp = bars ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            target.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            target.clearValue.color = {{0.f, 0.f, 0.f, 1.f}};
            VkRenderingInfo upscale{VK_STRUCTURE_TYPE_RENDERING_INFO};
            upscale.renderArea = {{0, 0}, extent};
            upscale.layerCount = 1;
            upscale.colorAttachmentCount = 1;
            upscale.pColorAttachments = &target;
            vkCmdBeginRendering(cb, &upscale);
            const VkViewport window_viewport{static_cast<float>(fit.x), static_cast<float>(fit.y), static_cast<float>(fit.width),
                                             static_cast<float>(fit.height), 0.f, 1.f};
            const VkRect2D window_scissor{{fit.x, fit.y}, {fit.width, fit.height}};
            vkCmdSetViewport(cb, 0, 1, &window_viewport);
            vkCmdSetScissor(cb, 0, 1, &window_scissor);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, present_pipeline);
            vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, blur_layout, 0, 1, &present_set, 0, nullptr);
            vkCmdDraw(cb, 3, 1, 0, 0);
            vkCmdEndRendering(cb);
        } else {
            image_barrier(cb, images[index], VK_IMAGE_ASPECT_COLOR_BIT, present_stage, 0, VK_IMAGE_LAYOUT_UNDEFINED,
                          present_stage, present_access, present_layout);
            if (bars) {
                const VkClearColorValue black{{0.f, 0.f, 0.f, 1.f}};
                const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                vkCmdClearColorImage(cb, images[index], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &range);
                VkMemoryBarrier2 clear_then_blit{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
                clear_then_blit.srcStageMask = clear_then_blit.dstStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
                clear_then_blit.srcAccessMask = clear_then_blit.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
                VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
                dep.memoryBarrierCount = 1;
                dep.pMemoryBarriers = &clear_then_blit;
                vkCmdPipelineBarrier2(cb, &dep);
            }
            VkImageBlit blit{};
            blit.srcSubresource = blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            blit.srcOffsets[1] = {static_cast<std::int32_t>(internal.width), static_cast<std::int32_t>(internal.height), 1};
            blit.dstOffsets[0] = {fit.x, fit.y, 0};
            blit.dstOffsets[1] = {fit.x + static_cast<std::int32_t>(fit.width), fit.y + static_cast<std::int32_t>(fit.height), 1};
            const VkFilter filter = enlarge ? (options.upscale == UpscaleFilter::nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR)
                                            : (fit.width < internal.width ? VK_FILTER_LINEAR : VK_FILTER_NEAREST);
            vkCmdBlitImage(cb, colour_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, images[index],
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, filter);
        }
        if (capture_window) {
            image_barrier(cb, images[index], VK_IMAGE_ASPECT_COLOR_BIT, present_stage, present_access, present_layout,
                          VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = {extent.width, extent.height, 1};
            vkCmdCopyImageToBuffer(cb, images[index], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback.buffer, 1, &region);
            image_barrier(cb, images[index], VK_IMAGE_ASPECT_COLOR_BIT, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, 0,
                          VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
        } else {
            image_barrier(cb, images[index], VK_IMAGE_ASPECT_COLOR_BIT, present_stage, present_access, present_layout,
                          VK_PIPELINE_STAGE_2_NONE, 0, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
        }
        if (timing_pool) vkCmdWriteTimestamp2(cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, timing_pool, frame * 3 + 2);
        check(vkEndCommandBuffer(cb), "vkEndCommandBuffer");

        VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
        wait.semaphore = image_available[frame];
        wait.stageMask = present_stage; // first swapchain access is the clear/blit or the upscale pass
        VkSemaphoreSubmitInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
        signal.semaphore = render_finished[index];
        signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        VkCommandBufferSubmitInfo cmd{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
        cmd.commandBuffer = cb;
        VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
        submit.waitSemaphoreInfoCount = 1;
        submit.pWaitSemaphoreInfos = &wait;
        submit.commandBufferInfoCount = 1;
        submit.pCommandBufferInfos = &cmd;
        submit.signalSemaphoreInfoCount = 1;
        submit.pSignalSemaphoreInfos = &signal;
        check(vkQueueSubmit2(queue, 1, &submit, in_flight[frame]), "vkQueueSubmit2");

        VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        present.waitSemaphoreCount = 1;
        present.pWaitSemaphores = &render_finished[index];
        present.swapchainCount = 1;
        present.pSwapchains = &swapchain;
        present.pImageIndices = &index;
        const auto presenting = timing_pool ? timing_clock::now() : timing_clock::time_point{};
        const VkResult presented = vkQueuePresentKHR(queue, &present);
        if (timing_pool) {
            if (timing_intervals) {
                timing_queue_present_ms += timing_since(presenting);
                timing_draw_ms += timing_since(draw_began);
            }
            timing_last_draw = draw_began;
        }
        const std::uint32_t submitted_frame = frame;
        frame = (frame + 1) % frames_in_flight;
        if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR) swapchain_dirty = true;
        else check(presented, "vkQueuePresentKHR");

        if (capture) {
            check(vkWaitForFences(device, 1, &in_flight[submitted_frame], VK_TRUE, UINT64_MAX), "vkWaitForFences(capture)");
            void* mapped = nullptr;
            check(vkMapMemory(device, readback.memory, 0, capture_bytes, 0, &mapped), "vkMapMemory(readback)");
            capture->width = captured.width;
            capture->height = captured.height;
            capture->rgba.resize(static_cast<std::size_t>(capture_bytes));
            std::memcpy(capture->rgba.data(), mapped, capture->rgba.size());
            vkUnmapMemory(device, readback.memory);
            // render_format is RGBA; the swapchain may be BGRA.
            const bool bgra = capture_window && (colour_format == VK_FORMAT_B8G8R8A8_UNORM || colour_format == VK_FORMAT_B8G8R8A8_SRGB);
            for (std::size_t i = 0; i < capture->rgba.size(); i += 4) {
                if (bgra) std::swap(capture->rgba[i], capture->rgba[i + 2]);
                capture->rgba[i + 3] = 255;
            }
        }
        return presented == VK_SUCCESS || presented == VK_SUBOPTIMAL_KHR;
    }

    ~Impl() {
        if (device) {
            vkDeviceWaitIdle(device);
            destroy_ui();
            destroy_visual_map();
            for(auto& [key,texture]:retained_textures)destroy_image(texture.image,texture.memory,texture.view);
            retained_textures.clear();retained_texture_bytes=0;
            for(auto& [key,pipelines]:retained_map_pipelines)destroy_retained_map_pipelines(pipelines);
            retained_map_pipelines.clear();
            if(map_pipeline_cache)vkDestroyPipelineCache(device,map_pipeline_cache,nullptr);
            for (std::uint32_t i = 0; i < frames_in_flight; ++i) {
                if (debug_mapped[i]) vkUnmapMemory(device, debug_lines[i].memory);
                destroy(ui_vertices[i]);
                destroy(ribbon_vertices[i]);
                destroy(debug_lines[i]);
                destroy(board_vertices[i]);
            }
            destroy(collision);
            destroy(lines);
            destroy(prop_vertices); destroy(prop_indices);
            destroy(readback);
            if (collision_pipeline) vkDestroyPipeline(device, collision_pipeline, nullptr);
            if(bloom_pipeline)vkDestroyPipeline(device,bloom_pipeline,nullptr);
            if(bloom_layout)vkDestroyPipelineLayout(device,bloom_layout,nullptr);
            if(bloom_pool)vkDestroyDescriptorPool(device,bloom_pool,nullptr);
            if(bloom_set_layout)vkDestroyDescriptorSetLayout(device,bloom_set_layout,nullptr);
            if (blur_pipeline) vkDestroyPipeline(device, blur_pipeline, nullptr);
            if (present_pipeline) vkDestroyPipeline(device, present_pipeline, nullptr);
            if (timing_pool) vkDestroyQueryPool(device, timing_pool, nullptr);
            if (blur_layout) vkDestroyPipelineLayout(device, blur_layout, nullptr);
            if (blur_pool) vkDestroyDescriptorPool(device, blur_pool, nullptr);
            if (blur_set_layout) vkDestroyDescriptorSetLayout(device, blur_set_layout, nullptr);
            if (blur_sampler) vkDestroySampler(device, blur_sampler, nullptr);
            if (lines_pipeline) vkDestroyPipeline(device, lines_pipeline, nullptr);
            destroy_shadows();
            if (layout) vkDestroyPipelineLayout(device, layout, nullptr);
            for (std::uint32_t i = 0; i < frames_in_flight; ++i) {
                if (image_available[i]) vkDestroySemaphore(device, image_available[i], nullptr);
                if (in_flight[i]) vkDestroyFence(device, in_flight[i], nullptr);
            }
            if (command_pool) vkDestroyCommandPool(device, command_pool, nullptr);
            destroy_render_targets();
            destroy_swapchain_resources();
            if (swapchain) vkDestroySwapchainKHR(device, swapchain, nullptr);
            vkDestroyDevice(device, nullptr);
        }
        if (surface) vkDestroySurfaceKHR(instance, surface, nullptr);
        if (messenger) {
            auto destroy_messenger = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
                vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT"));
            if (destroy_messenger) destroy_messenger(instance, messenger, nullptr);
        }
        if (instance) vkDestroyInstance(instance, nullptr);
    }
};

VulkanRenderer::VulkanRenderer(NativeWindow window, std::uint32_t width, std::uint32_t height, Options options)
    : impl_(std::make_unique<Impl>(window, width, height, options)) {
    impl_->create_instance();
    impl_->pick_device();
    impl_->create_frames();
    if (!impl_->create_swapchain()) impl_->swapchain_dirty = true;
    // Pipelines target the internal render format, independent of the swapchain.
    impl_->create_pipelines();
}

VulkanRenderer::~VulkanRenderer() = default;

void VulkanRenderer::upload_collision(std::span<const CollisionVertex> v, const std::function<void()>& progress) {
    impl_->upload(impl_->collision, v.data(), v.size_bytes(), static_cast<std::uint32_t>(v.size()),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,progress);
}
void VulkanRenderer::upload_dynamic_props(std::span<const assets::SkateVertex> v, std::span<const std::uint32_t> i) {
    impl_->upload(impl_->prop_vertices, v.data(), v.size_bytes(), static_cast<std::uint32_t>(v.size()));
    impl_->upload(impl_->prop_indices, i.data(), i.size_bytes(), static_cast<std::uint32_t>(i.size()), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
}
void VulkanRenderer::upload_lines(std::span<const LineVertex> v) {
    impl_->upload(impl_->lines, v.data(), v.size_bytes(), static_cast<std::uint32_t>(v.size()));
}
void VulkanRenderer::resize(std::uint32_t width, std::uint32_t height) {
    impl_->requested_width = width;
    impl_->requested_height = height;
    impl_->swapchain_dirty = true;
}
bool VulkanRenderer::draw_frame(const FrameParams& p, Capture* capture) { return impl_->draw(p, capture); }
VisualMapStats VulkanRenderer::upload_visual_map(const VisualMapData& data, std::span<const assets::SkateTexture> textures, const std::function<void()>& progress) {
    return impl_->upload_visual_map(data, textures, progress);
}
void VulkanRenderer::set_colour_lut_texture(const assets::SkateTexture& t){impl_->set_colour_lut(t);}
void VulkanRenderer::set_board_occlusion_texture(const assets::SkateTexture& t) { impl_->set_board_occlusion(t); }
void VulkanRenderer::upload_ui_textures(std::span<const assets::SkateTexture> textures) { impl_->upload_ui_textures(textures); }
void VulkanRenderer::update_ui_texture(std::uint32_t slot,const assets::SkateTexture& texture) { impl_->update_ui_texture(slot,texture); }
bool VulkanRenderer::has_visual_map() const { return impl_->map_set != VK_NULL_HANDLE; }
void VulkanRenderer::wait_idle() { vkDeviceWaitIdle(impl_->device); }
const std::string& VulkanRenderer::device_name() const { return impl_->device_name; }
std::uint32_t VulkanRenderer::width() const { return impl_->extent.width; }
std::uint32_t VulkanRenderer::height() const { return impl_->extent.height; }
void VulkanRenderer::set_resolution(const RenderResolution& r) { impl_->options.resolution = r; }
void VulkanRenderer::set_upscale(UpscaleFilter f) { impl_->options.upscale = f; }
UpscaleFilter VulkanRenderer::upscale() const { return impl_->options.upscale; }
const RenderResolution& VulkanRenderer::resolution() const { return impl_->options.resolution; }
Extent VulkanRenderer::render_extent() const {
    if (impl_->render_size.width) return impl_->render_size;
    const Extent output = impl_->extent.width ? Extent{impl_->extent.width, impl_->extent.height}
                                              : Extent{impl_->requested_width, impl_->requested_height};
    return internal_extent(impl_->options.resolution, output);
}
Rect VulkanRenderer::presented_rect() const {
    return fit_preserving_aspect(render_extent(), {impl_->extent.width, impl_->extent.height});
}
std::uint64_t VulkanRenderer::validation_messages() const { return impl_->validation_count; }
std::uint64_t VulkanRenderer::swapchain_recreations() const { return impl_->recreations; }
std::uint32_t VulkanRenderer::msaa_samples() const { return static_cast<std::uint32_t>(impl_->samples); }

} // namespace skate3::render
