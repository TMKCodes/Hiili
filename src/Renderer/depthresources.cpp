#include "depthresources.hpp"

namespace Tomulo {
    DepthResources::DepthResources(Tomulo::Device* device, VkExtent2D extent, VkFormat depthFormat) : device{device} {
        // No explicit layout transition needed, the render pass moves the image from
        // UNDEFINED to DEPTH_STENCIL_ATTACHMENT_OPTIMAL.
        depthImage = new Tomulo::Image(device, extent.width, extent.height, depthFormat, VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    }
    DepthResources::~DepthResources() {
        delete depthImage;
    }
    VkImageView DepthResources::get() {
        return depthImage->getView();
    }
    VkFormat DepthResources::findDepthFormat(Tomulo::Device* device) {
        return findSupportedFormat(device,
            {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT},
            VK_IMAGE_TILING_OPTIMAL,
            VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT);
    }
    VkFormat DepthResources::findSupportedFormat(Tomulo::Device* device, const std::vector<VkFormat>& candidates, VkImageTiling tiling, VkFormatFeatureFlags features) {
        for (VkFormat format : candidates) {
            VkFormatProperties props;
            vkGetPhysicalDeviceFormatProperties(device->physical(), format, &props);
            if (tiling == VK_IMAGE_TILING_LINEAR && (props.linearTilingFeatures & features) == features) {
                return format;
            } else if (tiling == VK_IMAGE_TILING_OPTIMAL && (props.optimalTilingFeatures & features) == features) {
                return format;
            }
        }
        throw std::runtime_error("Failed to find supported depth format!");
    }
}
