#pragma once
#include "context.h"

namespace napalm::vulkan
{
    /// Kernels get a pointer to this for each buffer and image.
    class KernelArgument
    {
    public:
        virtual Usage & usage() const = 0;
    protected:
        ~KernelArgument() = default;
    };
}
