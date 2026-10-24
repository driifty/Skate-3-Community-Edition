#include "skate3/render/vk_renderer.hpp"
#include <windows.h>
#include <vulkan/vulkan.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <optional>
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

    VkCommandPool command_pool = VK_NULL_HANDLE;
    std::array<VkCommandBuffer, frames_in_flight> commands{};
    std::array<VkSemaphore, frames_in_flight> image_available{};
    std::array<VkFence, frames_in_flight> in_flight{};
    std::uint32_t frame = 0;

    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline collision_pipeline = VK_NULL_HANDLE, lines_pipeline = VK_NULL_HANDLE;
    Buffer collision, lines, readback;

    Impl(NativeWindow w, std::uint32_t width, std::uint32_t height, Options o)
        : options(o), window(w), requested_width(width), requested_height(height) {}

    void create_instance() {
        std::vector<const char*> extensions{VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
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

        const float priority = 1.f;
        VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        q.queueFamilyIndex = queue_family;
        q.queueCount = 1;
        q.pQueuePriorities = &priority;
        VkPhysicalDeviceVulkan13Features v13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        v13.dynamicRendering = VK_TRUE;
        v13.synchronization2 = VK_TRUE;
        v13.shaderDemoteToHelperInvocation = VK_TRUE; // glslc lowers `discard` to demote for vulkan1.3
        const char* device_extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        info.pNext = &v13;
        info.queueCreateInfoCount = 1;
        info.pQueueCreateInfos = &q;
        info.enabledExtensionCount = 1;
        info.ppEnabledExtensionNames = device_extensions;
        check(vkCreateDevice(physical, &info, nullptr, &device), "vkCreateDevice");
        vkGetDeviceQueue(device, queue_family, 0, &queue);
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

    void upload(Buffer& target, const void* data, VkDeviceSize size, std::uint32_t count) {
        vkDeviceWaitIdle(device);
        destroy(target);
        if (size == 0) return;
        Buffer staging = make_buffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        void* mapped = nullptr;
        check(vkMapMemory(device, staging.memory, 0, size, 0, &mapped), "vkMapMemory(staging)");
        std::memcpy(mapped, data, static_cast<std::size_t>(size));
        vkUnmapMemory(device, staging.memory);
        target = make_buffer(size, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                             VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        target.count = count;
        one_time_submit([&](VkCommandBuffer cb) {
            VkBufferCopy region{0, 0, size};
            vkCmdCopyBuffer(cb, staging.buffer, target.buffer, 1, &region);
        });
        destroy(staging);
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
        destroy_image(colour_image, colour_memory, colour_view);
        destroy_image(depth_image, depth_memory, depth_view);
        render_size = {};
    }

    void make_image(Extent size, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                    VkImage& image, VkDeviceMemory& memory, VkImageView& view) {
        VkImageCreateInfo d{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        d.imageType = VK_IMAGE_TYPE_2D;
        d.format = format;
        d.extent = {size.width, size.height, 1};
        d.mipLevels = 1;
        d.arrayLayers = 1;
        d.samples = VK_SAMPLE_COUNT_1_BIT;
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
        make_image(want, render_format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                   VK_IMAGE_ASPECT_COLOR_BIT, colour_image, colour_memory, colour_view);
        make_image(want, depth_format, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT,
                   depth_image, depth_memory, depth_view);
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
        if (!options.vsync) {
            vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface, &n, nullptr);
            std::vector<VkPresentModeKHR> modes(n);
            vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface, &n, modes.data());
            for (VkPresentModeKHR m : modes)
                if (m == VK_PRESENT_MODE_MAILBOX_KHR || (m == VK_PRESENT_MODE_IMMEDIATE_KHR && mode == VK_PRESENT_MODE_FIFO_KHR))
                    mode = m;
        }

        // The swapchain is presentation only: nothing renders into it directly.
        VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        info.surface = surface;
        info.minImageCount = caps.maxImageCount ? std::min(caps.minImageCount + 1, caps.maxImageCount) : caps.minImageCount + 1;
        info.imageFormat = chosen.format;
        info.imageColorSpace = chosen.colorSpace;
        info.imageExtent = e;
        info.imageArrayLayers = 1;
        info.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        info.preTransform = caps.currentTransform;
        info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        info.presentMode = mode;
        info.clipped = VK_TRUE;
        VkSwapchainKHR old = swapchain;
        info.oldSwapchain = old;
        check(vkCreateSwapchainKHR(device, &info, nullptr, &swapchain), "vkCreateSwapchainKHR");
        if (old) vkDestroySwapchainKHR(device, old, nullptr);
        extent = e;

        vkGetSwapchainImagesKHR(device, swapchain, &n, nullptr);
        images.resize(n);
        vkGetSwapchainImagesKHR(device, swapchain, &n, images.data());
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
                             VkPrimitiveTopology topology, bool depth_write, bool dynamic_depth_test) {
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
        raster.cullMode = VK_CULL_MODE_NONE; // collision sidedness is shown, never culled away
        // With the projection's Y flip, VK_FRONT_FACE_COUNTER_CLOCKWISE classifies
        // triangles whose authored corners are CCW in right-handed view space as front.
        raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        raster.lineWidth = 1.f;
        VkPipelineMultisampleStateCreateInfo msaa{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        msaa.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        depth.depthTestEnable = VK_TRUE;
        depth.depthWriteEnable = depth_write ? VK_TRUE : VK_FALSE;
        depth.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL; // reverse-Z
        VkPipelineColorBlendAttachmentState blend{};
        blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo colour{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        colour.attachmentCount = 1;
        colour.pAttachments = &blend;
        std::vector<VkDynamicState> dynamic{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        if (dynamic_depth_test) dynamic.push_back(VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE);
        VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dyn.dynamicStateCount = static_cast<std::uint32_t>(dynamic.size());
        dyn.pDynamicStates = dynamic.data();
        VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        rendering.colorAttachmentCount = 1;
        const VkFormat attachment_format = render_format; // internal target, not the swapchain
        rendering.pColorAttachmentFormats = &attachment_format;
        rendering.depthAttachmentFormat = depth_format;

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
        info.layout = layout;
        VkPipeline pipeline;
        const VkResult r = vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline);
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
        check(vkWaitForFences(device, 1, &in_flight[frame], VK_TRUE, UINT64_MAX), "vkWaitForFences");
        std::uint32_t index = 0;
        VkResult acquired = vkAcquireNextImageKHR(device, swapchain, UINT64_MAX, image_available[frame], VK_NULL_HANDLE, &index);
        if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
            recreate_swapchain();
            return false;
        }
        if (acquired != VK_SUBOPTIMAL_KHR) check(acquired, "vkAcquireNextImageKHR");
        check(vkResetFences(device, 1, &in_flight[frame]), "vkResetFences");

        ensure_render_targets();
        const VkExtent2D internal{render_size.width, render_size.height};
        const VkDeviceSize capture_bytes = VkDeviceSize{internal.width} * internal.height * 4;
        if (capture && readback.size != capture_bytes) {
            destroy(readback);
            readback = make_buffer(capture_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                   VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        }

        VkCommandBuffer cb = commands[frame];
        check(vkResetCommandBuffer(cb, 0), "vkResetCommandBuffer");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(cb, &begin), "vkBeginCommandBuffer");

        // ---- Scene: every pass renders at the internal resolution ----
        // Internal targets are shared by frames in flight: order after the previous
        // frame's present blit / capture copy and depth tests.
        image_barrier(cb, colour_image, VK_IMAGE_ASPECT_COLOR_BIT,
                      VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, 0, VK_IMAGE_LAYOUT_UNDEFINED,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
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
        colour.clearValue.color = {{0.075f, 0.08f, 0.095f, 1.f}};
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
        if (p.show_collision && collision.count) {
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, collision_pipeline);
            vkCmdPushConstants(cb, layout, stages, 0, sizeof push, &push);
            vkCmdBindVertexBuffers(cb, 0, 1, &collision.buffer, &zero);
            vkCmdDraw(cb, collision.count, 1, 0, 0);
        }
        if (p.show_gizmos && lines.count) {
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, lines_pipeline);
            vkCmdPushConstants(cb, layout, stages, 0, sizeof push, &push);
            vkCmdSetDepthTestEnable(cb, p.gizmos_on_top ? VK_FALSE : VK_TRUE);
            vkCmdBindVertexBuffers(cb, 0, 1, &lines.buffer, &zero);
            vkCmdDraw(cb, lines.count, 1, 0, 0);
        }
        vkCmdEndRendering(cb);

        image_barrier(cb, colour_image, VK_IMAGE_ASPECT_COLOR_BIT,
                      VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                      VK_ACCESS_2_TRANSFER_READ_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);

        // Capture is the internal image itself: unscaled, independent of the window.
        if (capture) {
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = {internal.width, internal.height, 1};
            vkCmdCopyImageToBuffer(cb, colour_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback.buffer, 1, &region);
        }

        // ---- Presentation only: fit the internal image into the window ----
        // Identity copy when sizes match (match_output). Otherwise scaled for
        // display: nearest when enlarging (shows the true internal pixels),
        // linear when reducing (supersampled fixed mode).
        image_barrier(cb, images[index], VK_IMAGE_ASPECT_COLOR_BIT,
                      VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, 0, VK_IMAGE_LAYOUT_UNDEFINED,
                      VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        const Rect fit = fit_preserving_aspect(render_size, {extent.width, extent.height});
        if (fit.width != extent.width || fit.height != extent.height) {
            const VkClearColorValue bars{{0.f, 0.f, 0.f, 1.f}};
            const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(cb, images[index], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &bars, 1, &range);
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
        const VkFilter filter = fit.width >= internal.width ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
        vkCmdBlitImage(cb, colour_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, images[index],
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, filter);
        image_barrier(cb, images[index], VK_IMAGE_ASPECT_COLOR_BIT,
                      VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0,
                      VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
        check(vkEndCommandBuffer(cb), "vkEndCommandBuffer");

        VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
        wait.semaphore = image_available[frame];
        wait.stageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT; // first swapchain access is the clear/blit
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
        const VkResult presented = vkQueuePresentKHR(queue, &present);
        const std::uint32_t submitted_frame = frame;
        frame = (frame + 1) % frames_in_flight;
        if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR) swapchain_dirty = true;
        else check(presented, "vkQueuePresentKHR");

        if (capture) {
            check(vkWaitForFences(device, 1, &in_flight[submitted_frame], VK_TRUE, UINT64_MAX), "vkWaitForFences(capture)");
            void* mapped = nullptr;
            check(vkMapMemory(device, readback.memory, 0, capture_bytes, 0, &mapped), "vkMapMemory(readback)");
            capture->width = internal.width;
            capture->height = internal.height;
            capture->rgba.resize(static_cast<std::size_t>(capture_bytes));
            std::memcpy(capture->rgba.data(), mapped, capture->rgba.size());
            vkUnmapMemory(device, readback.memory);
            for (std::size_t i = 3; i < capture->rgba.size(); i += 4) capture->rgba[i] = 255; // render_format is RGBA
        }
        return presented == VK_SUCCESS || presented == VK_SUBOPTIMAL_KHR;
    }

    ~Impl() {
        if (device) {
            vkDeviceWaitIdle(device);
            destroy(collision);
            destroy(lines);
            destroy(readback);
            if (collision_pipeline) vkDestroyPipeline(device, collision_pipeline, nullptr);
            if (lines_pipeline) vkDestroyPipeline(device, lines_pipeline, nullptr);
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

void VulkanRenderer::upload_collision(std::span<const CollisionVertex> v) {
    impl_->upload(impl_->collision, v.data(), v.size_bytes(), static_cast<std::uint32_t>(v.size()));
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
void VulkanRenderer::wait_idle() { vkDeviceWaitIdle(impl_->device); }
const std::string& VulkanRenderer::device_name() const { return impl_->device_name; }
std::uint32_t VulkanRenderer::width() const { return impl_->extent.width; }
std::uint32_t VulkanRenderer::height() const { return impl_->extent.height; }
void VulkanRenderer::set_resolution(const RenderResolution& r) { impl_->options.resolution = r; }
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

} // namespace skate3::render
