#pragma once
#include "argument.h"
#include "context.h"

namespace napalm::vulkan
{
    /// Always in the layout GENERAL.
    class VulkanImage : public Img, public KernelArgument
    {
    public:
        VulkanImage(VulkanContext & context, const ImgFormat & img_format, const ImgRegion & size, MemFlag flags);
        ~VulkanImage() override;

        void write(const void * data, SyncMode, int32_t) override;
        void write(const void * data, const ImgRegion & origin, const ImgRegion & region, SyncMode, int32_t) override;
        void read(void * data, SyncMode, int32_t) const override;
        void read(void * data, const ImgRegion & origin, const ImgRegion & region, SyncMode, int32_t) const override;
        ArgumentPropereties getARgumentPropereties() const override;
        ArgumentPropereties getARgumentProperetiesWritable() override;

        VkImageView view() const { return m_view; }
        bool isWritable() const { return m_is_writable; }
        Usage & usage() const override { return m_usage; }
    private:
        void destroy() noexcept;
        /// Splits the region into parts that fit into the staging memory.
        template <typename CopyPart>
        void inParts(const ImgRegion & origin, const ImgRegion & region, CopyPart copy) const;

        VulkanContext & m_context;
        VkImage m_image = nullptr;
        VkDeviceMemory m_memory = nullptr;
        VkImageView m_view = nullptr;
        size_t m_pixel_size = 0;
        bool m_is_writable = false;
        mutable Usage m_usage;
        const KernelArgument * m_self = this;
    };
}
