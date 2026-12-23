#include <napalm/vulkan/create.h>

#include "context.h"

NAPALM_VULKAN_EXPORT napalm::Context * createContextVulkan(const napalm::ContextOptions & options)
{
    return new napalm::vulkan::VulkanContext(options);
}

NAPALM_VULKAN_EXPORT void listDevicesVulkan(std::vector<napalm::DeviceInfo> & devices)
{
    const std::vector<VkPhysicalDevice> found = napalm::vulkan::physicalDevices();
    for (size_t i = 0; i < found.size(); ++i)
    {
        devices.push_back(napalm::vulkan::describeDevice(found[i]));
        devices.back().id = {0, int32_t(i)};
    }
}
