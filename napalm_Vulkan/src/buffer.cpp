#include "buffer.h"

#include <algorithm>
#include <cstring>
#include "check.h"

namespace napalm::vulkan
{
    VulkanBuffer::VulkanBuffer(VulkanContext & context, size_t size, MemFlag flags) : m_context(context)
    {
        buff_size = size;
        mem_flag = flags;
        if (size == 0 || size > context.limits().maxStorageBufferRange)
            throw Error("the graphics device cannot create a buffer of " + std::to_string(size) + " bytes");
        const VkBufferCreateInfo info{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .size = size,
            .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
        const VolkDeviceTable & vk = context.vk();
        check(vk.vkCreateBuffer(context.device(), &info, nullptr, &m_buffer), "creating a buffer");
        try
        {
            VkMemoryRequirements needs;
            vk.vkGetBufferMemoryRequirements(context.device(), m_buffer, &needs);
            m_memory = context.allocate(needs, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            check(vk.vkBindBufferMemory(context.device(), m_buffer, m_memory, 0), "creating a buffer");
        }
        catch (...)
        {
            vk.vkDestroyBuffer(context.device(), m_buffer, nullptr);
            vk.vkFreeMemory(context.device(), m_memory, nullptr);
            throw;
        }
    }

    VulkanBuffer::~VulkanBuffer()
    {
        m_context.waitBeforeDestroying(m_usage);
        m_context.vk().vkDestroyBuffer(m_context.device(), m_buffer, nullptr);
        m_context.vk().vkFreeMemory(m_context.device(), m_memory, nullptr);
    }

    void VulkanBuffer::write(const void * data, SyncMode, int32_t)
    {
        write(data, 0, buff_size, SYNC_MODE_BLOCKING, 0);
    }

    void VulkanBuffer::write(const void * data, size_t offset, size_t size, SyncMode, int32_t)
    {
        checkRange(offset, size);
        for (size_t done = 0; done < size;)
        {
            const size_t part = std::min(size - done, VulkanContext::STAGING_SIZE);
            const Staged staged = m_context.stageUpload(part);
            std::memcpy(staged.data, static_cast<const std::byte *>(data) + done, part);
            m_context.use(m_usage, true);
            const VkBufferCopy copy{staged.offset, offset + done, part};
            m_context.vk().vkCmdCopyBuffer(m_context.commands(), staged.buffer, m_buffer, 1, &copy);
            done += part;
        }
    }

    void VulkanBuffer::read(void * data, SyncMode, int32_t) const
    {
        read(data, 0, buff_size, SYNC_MODE_BLOCKING, 0);
    }

    void VulkanBuffer::read(void * data, size_t offset, size_t size, SyncMode, int32_t) const
    {
        checkRange(offset, size);
        for (size_t done = 0; done < size;)
        {
            const size_t part = std::min(size - done, VulkanContext::STAGING_SIZE);
            const Staged staged = m_context.stageDownload();
            m_context.use(m_usage, false);
            const VkBufferCopy copy{offset + done, 0, part};
            m_context.vk().vkCmdCopyBuffer(m_context.commands(), m_buffer, staged.buffer, 1, &copy);
            m_context.readStaged(static_cast<std::byte *>(data) + done, part);
            done += part;
        }
    }

    ArgumentPropereties VulkanBuffer::getARgumentPropereties() const
    {
        return {const_cast<const KernelArgument **>(&m_self), sizeof(m_self)};
    }

    void VulkanBuffer::checkRange(size_t offset, size_t size) const
    {
        if (offset > buff_size || size > buff_size - offset)
            throw Error("the data does not fit into the buffer");
    }
}
