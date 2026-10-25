// SPDX-License-Identifier: BSD-3-Clause
// skate3 shim (not copied from ReXGlue): replaces ReXGlue's VulkanDevice with a plain
// data holder exposing only what SpirvShaderTranslator::Features(const VulkanDevice*)
// reads. The renderer can fill it from its own VkPhysicalDevice query; offline tools
// use SpirvShaderTranslator::Features(bool) instead. Field names and defaults mirror
// ReXGlue include/rex/ui/vulkan/device.h. See ../../../../NOTICE.md.
#pragma once
#include <cstdint>

#include <vulkan/vulkan.h>

namespace rex::ui::vulkan {

class VulkanDevice {
 public:
  struct Properties {
    uint32_t apiVersion = VK_MAKE_API_VERSION(0, 1, 0, 0);
    uint32_t maxStorageBufferRange = uint32_t(1) << 27;
    bool fullDrawIndexUint32 = false;
    bool vertexPipelineStoresAndAtomics = false;
    bool fragmentStoresAndAtomics = false;
    bool shaderClipDistance = false;
    bool shaderCullDistance = false;
    bool imageViewFormatSwizzle = true;
    bool shaderSignedZeroInfNanPreserveFloat32 = false;
    bool shaderDenormFlushToZeroFloat32 = false;
    bool shaderRoundingModeRTEFloat32 = false;
    bool fragmentShaderSampleInterlock = false;
    bool shaderDemoteToHelperInvocation = false;
    bool sampleRateShading = false;
  };
  struct Extensions {
    bool ext_1_2_KHR_spirv_1_4 = false;
  };

  const Properties& properties() const { return properties_; }
  const Extensions& extensions() const { return extensions_; }

  Properties properties_;
  Extensions extensions_;
};

}  // namespace rex::ui::vulkan
