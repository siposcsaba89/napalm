#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace napalm::vulkan
{
    enum class ArgumentKind
    {
        Buffer,
        SampledImage,
        StorageImage,
        Number
    };

    struct Argument
    {
        ArgumentKind kind;
        bool is_written = false;
        uint32_t set = 0;
        uint32_t binding = 0;
        uint32_t offset = 0; /// of a number in the push constants
        uint32_t size = 0;
    };

    struct KernelInfo
    {
        std::map<uint32_t, Argument> arguments; /// by position in the call
        std::array<uint32_t, 3> required_group_size{}; /// 0: any
    };

    struct LiteralSampler
    {
        uint32_t set;
        uint32_t binding;
        uint32_t mask; /// as in OpenCL C
    };

    struct ModuleInfo
    {
        std::map<std::string, KernelInfo> kernels;
        std::vector<LiteralSampler> samplers;
        std::array<uint32_t, 3> group_size_constants{};
        bool has_group_size_constants = false;
        uint32_t local_memory = 0; /// bytes, all kernels together
    };

    /// Reads what clspv has written into the program. Throws for everything that the backend does not support.
    ModuleInfo reflect(std::span<const uint32_t> code);
}
