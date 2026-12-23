#pragma once
#include <string>
#include <volk.h>
#include <napalm/error.h>

namespace napalm::vulkan
{
    inline void check(VkResult result, const char * action)
    {
        if (result == VK_SUCCESS)
            return;
        std::string message = std::string(action) + " failed: ";
        if (result == VK_ERROR_OUT_OF_DEVICE_MEMORY || result == VK_ERROR_OUT_OF_HOST_MEMORY)
            message += "not enough graphics memory";
        else if (result == VK_ERROR_DEVICE_LOST)
            message += "the connection to the graphics device was lost";
        else
            message += "Vulkan error " + std::to_string(int(result));
        throw Error(message, int32_t(result));
    }
}
