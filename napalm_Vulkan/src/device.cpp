#include <napalm/vulkan/device.h>

#include <algorithm>
#include <format>

namespace napalm::vulkan
{
    namespace
    {
        std::string version(uint32_t number)
        {
            return std::format("{}.{}.{}", VK_API_VERSION_MAJOR(number), VK_API_VERSION_MINOR(number), VK_API_VERSION_PATCH(number));
        }

        DeviceType type(VkPhysicalDeviceType type)
        {
            switch (type)
            {
            case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
            case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
            case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
                return DeviceType::Gpu;
            case VK_PHYSICAL_DEVICE_TYPE_CPU:
                return DeviceType::Cpu;
            default:
                return DeviceType::Other;
            }
        }

        std::vector<VkQueueFamilyProperties> families(VkPhysicalDevice device)
        {
            uint32_t count = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
            std::vector<VkQueueFamilyProperties> families(count);
            vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families.data());
            return families;
        }

        std::string missingFeature(VkPhysicalDevice device)
        {
            KernelFeatures has;
            vkGetPhysicalDeviceFeatures2(device, &has.basic);
            if (!has.basic.features.shaderInt16)
                return "16-bit integers";
            if (!has.basic.features.shaderStorageImageWriteWithoutFormat)
                return "writing images of any format";
            if (!has.version_1_1.storageBuffer16BitAccess)
                return "buffers of 16-bit values";
            if (!has.version_1_2.storageBuffer8BitAccess)
                return "buffers of 8-bit values";
            if (!has.version_1_2.shaderInt8)
                return "8-bit integers";
            VkFormatProperties format;
            vkGetPhysicalDeviceFormatProperties(device, VK_FORMAT_R32_SFLOAT, &format);
            if (!(format.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT))
                return "linear filters for 32-bit values";
            return {};
        }
    }

    KernelFeatures::KernelFeatures() :
        basic{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
              .pNext = &version_1_1,
              // a kernel that leaves a buffer must not stop the driver
              .features = {.robustBufferAccess = VK_TRUE,
                           .shaderStorageImageWriteWithoutFormat = VK_TRUE,
                           .shaderInt16 = VK_TRUE}},
        version_1_1{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES,
                    .pNext = &version_1_2,
                    .storageBuffer16BitAccess = VK_TRUE},
        version_1_2{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
                    .storageBuffer8BitAccess = VK_TRUE,
                    .shaderInt8 = VK_TRUE}
    {
    }

    DeviceInfo describeDevice(VkPhysicalDevice device)
    {
        VkPhysicalDeviceProperties basic;
        vkGetPhysicalDeviceProperties(device, &basic);
        DeviceInfo info;
        info.type = type(basic.deviceType);
        info.name = basic.deviceName;
        info.device_version = version(basic.apiVersion);
        info.driver_version = std::to_string(basic.driverVersion);
        info.shares_memory_with_cpu = basic.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU;
        info.is_available = info.has_images = info.has_compiler = true;
        info.local_memory = basic.limits.maxComputeSharedMemorySize;
        info.max_work_group_size = basic.limits.maxComputeWorkGroupInvocations;
        info.max_image_width = info.max_image_height = int32_t(basic.limits.maxImageDimension2D);

        VkPhysicalDeviceMemoryProperties memory;
        vkGetPhysicalDeviceMemoryProperties(device, &memory);
        for (uint32_t i = 0; i < memory.memoryHeapCount; ++i)
            if (memory.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)
                info.global_memory = std::max<uint64_t>(info.global_memory, memory.memoryHeaps[i].size);

        if (basic.apiVersion < VK_API_VERSION_1_2)
            info.missing = "Vulkan 1.2";
        else if (computeFamily(device) == UINT32_MAX)
            info.missing = "a queue for calculations";
        else
        {
            VkPhysicalDeviceDriverProperties driver{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
            VkPhysicalDeviceProperties2 all{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, .pNext = &driver};
            vkGetPhysicalDeviceProperties2(device, &all);
            info.platform_vendor = driver.driverName;
            info.driver_version = driver.driverInfo;
            info.missing = missingFeature(device);
        }
        return info;
    }

    uint32_t computeFamily(VkPhysicalDevice device)
    {
        const std::vector<VkQueueFamilyProperties> all = families(device);
        uint32_t best = UINT32_MAX;
        for (uint32_t i = 0; i < all.size(); ++i)
        {
            if (!(all[i].queueFlags & VK_QUEUE_COMPUTE_BIT))
                continue;
            if (!(all[i].queueFlags & VK_QUEUE_GRAPHICS_BIT))
                return i;
            if (best == UINT32_MAX)
                best = i;
        }
        return best;
    }
}
