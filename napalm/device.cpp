#include "device.h"

#include <tuple>
#include "error.h"

namespace napalm
{
    namespace
    {
        auto rank(const DeviceInfo & device)
        {
            const int type = device.type == DeviceType::Gpu ? 2 : device.type == DeviceType::Other ? 1 : 0;
            return std::tuple(type, !device.shares_memory_with_cpu, device.global_memory);
        }
    }

    std::string whyUnusable(const DeviceInfo & device, const DeviceRequirements & requirements)
    {
        if (!device.is_available)
            return "it is not available";
        if (!device.has_compiler)
            return "it cannot compile kernels";
        if (!device.has_images)
            return "it does not support images";
        if (!device.missing.empty())
            return "it does not support " + device.missing;
        if (device.local_memory < requirements.local_memory)
            return "it has too little local memory";
        if (device.max_work_group_size < requirements.work_group_size)
            return "its work groups are too small";
        return {};
    }

    const DeviceInfo & chooseDevice(std::span<const DeviceInfo> devices, const DeviceRequirements & requirements)
    {
        const DeviceInfo * best = nullptr;
        std::string problems;
        for (const DeviceInfo & device : devices)
        {
            const std::string problem = whyUnusable(device, requirements);
            if (!problem.empty())
                problems += "; " + device.name + ": " + problem;
            else if (!best || rank(device) > rank(*best))
                best = &device;
        }
        if (!best)
            throw Error("no usable device for calculations was found" + problems);
        return *best;
    }
}
