#pragma once
#include "argument.h"
#include "context.h"

namespace napalm::vulkan
{
    class VulkanBuffer : public Buffer, public KernelArgument
    {
    public:
        VulkanBuffer(VulkanContext & context, size_t size, MemFlag flags);
        ~VulkanBuffer() override;

        void write(const void * data, SyncMode, int32_t) override;
        void write(const void * data, size_t offset, size_t size, SyncMode, int32_t) override;
        void read(void * data, SyncMode, int32_t) const override;
        void read(void * data, size_t offset, size_t size, SyncMode, int32_t) const override;
        ArgumentPropereties getARgumentPropereties() const override;

        VkBuffer handle() const { return m_buffer; }
        Usage & usage() const override { return m_usage; }
    private:
        void checkRange(size_t offset, size_t size) const;

        VulkanContext & m_context;
        VkBuffer m_buffer = nullptr;
        VkDeviceMemory m_memory = nullptr;
        mutable Usage m_usage;
        const KernelArgument * m_self = this;
    };
}
