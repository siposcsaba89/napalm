#pragma once
#include <cstdint>
#include <mutex>
#include <vector>
#include <volk.h>
#include <napalm/napalm.h>
#include <napalm/vulkan/napalm_Vulkan_export.h>

namespace napalm::vulkan
{
    /// A device made by somebody else, for ContextOptions::vulkan_device. It was created with the features of
    /// KernelFeatures, and volk has loaded the functions of its instance. It must live longer than the context.
    struct SharedDevice
    {
        VkInstance instance = nullptr;
        VkPhysicalDevice physical = nullptr;
        VkDevice device = nullptr;
        VkQueue queue = nullptr;
        uint32_t family = 0;
        std::mutex * queue_mutex = nullptr; /// held during each submission, null when nobody else uses the queue
    };

    /// What the kernels need. Goes into VkDeviceCreateInfo::pNext.
    class NAPALM_VULKAN_EXPORT KernelFeatures
    {
    public:
        KernelFeatures();
        KernelFeatures(const KernelFeatures &) = delete;
        KernelFeatures & operator=(const KernelFeatures &) = delete;

        VkPhysicalDeviceFeatures2 basic;
        VkPhysicalDeviceVulkan11Features version_1_1;
        VkPhysicalDeviceVulkan12Features version_1_2;
    };

    /// The id is the position in the list of the instance. DeviceInfo::missing says why it cannot run the kernels.
    NAPALM_VULKAN_EXPORT DeviceInfo describeDevice(VkPhysicalDevice device);
    /// A family for calculations only, when the device has one, otherwise the first one that can calculate.
    NAPALM_VULKAN_EXPORT uint32_t computeFamily(VkPhysicalDevice device);

    /// Records the copy of packed RGBA8 rows into an image that somebody else owns, created for all queue families that
    /// use it. The first rows drop the old content. After the last rows the layout is SHADER_READ_ONLY_OPTIMAL, and
    /// after Context::finish() the image can be shown.
    NAPALM_VULKAN_EXPORT void copyToImage(Context & context, const Buffer & pixels, VkImage image, ImgRegion image_size,
        int32_t first_row, int32_t rows);
}
