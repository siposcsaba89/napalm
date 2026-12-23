#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <napalm/napalm_export.h>

namespace napalm
{
    struct DeviceId
    {
        int32_t platform = 0;
        int32_t device = 0;

        bool operator==(const DeviceId &) const = default;
    };

    enum class DeviceType
    {
        Cpu,
        Gpu,
        Other
    };

    struct DeviceInfo
    {
        DeviceId id;
        DeviceType type = DeviceType::Other;
        std::string name;
        std::string platform_vendor;
        std::string platform_version;
        std::string device_version;
        std::string language_version;
        std::string driver_version;
        bool is_available = false;
        bool has_images = false;
        bool has_compiler = false;
        bool shares_memory_with_cpu = false; /// integrated graphics
        uint64_t global_memory = 0; /// bytes
        uint64_t local_memory = 0; /// bytes
        std::string missing; /// what the kernels need and the device lacks, empty when nothing
        size_t max_work_group_size = 0;
        int32_t max_image_width = 0;
        int32_t max_image_height = 0;
    };

    struct DeviceRequirements
    {
        uint64_t local_memory = 0; /// bytes
        size_t work_group_size = 1;
    };

    /// Empty when the device meets the requirements, otherwise the reason.
    NAPALM_EXPORT std::string whyUnusable(const DeviceInfo & device, const DeviceRequirements & requirements);
    /// Graphics cards come first, then integrated graphics, then other devices, then processors. Between equal ones the
    /// one with more memory is taken. Throws when no device is usable.
    NAPALM_EXPORT const DeviceInfo & chooseDevice(std::span<const DeviceInfo> devices, const DeviceRequirements & requirements);
}
