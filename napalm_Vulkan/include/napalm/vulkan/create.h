#pragma once
#include <vector>
#include <napalm/napalm.h>
#include <napalm/vulkan/napalm_Vulkan_export.h>

extern "C" {
    NAPALM_VULKAN_EXPORT napalm::Context * createContextVulkan(const napalm::ContextOptions & options);
    NAPALM_VULKAN_EXPORT void listDevicesVulkan(std::vector<napalm::DeviceInfo> & devices);
}
