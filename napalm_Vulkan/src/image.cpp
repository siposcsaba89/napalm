#include "image.h"

#include <algorithm>
#include <array>
#include <cstring>
#include "buffer.h"
#include "check.h"

namespace napalm::vulkan
{
    namespace
    {
        VkFormat toVulkan(const ImgFormat & format)
        {
            const int channels = format.img_channel_format == IMG_CHANNEL_FORMAT_R ? 0
                : format.img_channel_format == IMG_CHANNEL_FORMAT_RG               ? 1
                : format.img_channel_format == IMG_CHANNEL_FORMAT_RGBA             ? 2
                                                                                   : -1;
            if (channels >= 0)
            {
                switch (format.data_type)
                {
                case DATA_TYPE_FLOAT:
                    return std::array{VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32G32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT}[channels];
                case DATA_TYPE_HALF_FLOAT:
                    return std::array{VK_FORMAT_R16_SFLOAT, VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_R16G16B16A16_SFLOAT}[channels];
                case DATA_TYPE_UNORM_INT8:
                    return std::array{VK_FORMAT_R8_UNORM, VK_FORMAT_R8G8_UNORM, VK_FORMAT_R8G8B8A8_UNORM}[channels];
                case DATA_TYPE_UNORM_INT16:
                    return std::array{VK_FORMAT_R16_UNORM, VK_FORMAT_R16G16_UNORM, VK_FORMAT_R16G16B16A16_UNORM}[channels];
                default:
                    break;
                }
            }
            throw Error("this image format is not supported");
        }

        size_t pixelSize(const ImgFormat & format)
        {
            const size_t channels = format.img_channel_format == IMG_CHANNEL_FORMAT_R ? 1
                : format.img_channel_format == IMG_CHANNEL_FORMAT_RG                  ? 2
                                                                                      : 4;
            return channels * bitSize(format.data_type) / 8;
        }

        void checkSize(const ImgRegion & size, ImageType type, const VkPhysicalDeviceLimits & limits)
        {
            const uint32_t limit = type == IMAGE_TYPE_IMAGE1D ? limits.maxImageDimension1D
                : type == IMAGE_TYPE_IMAGE2D                  ? limits.maxImageDimension2D
                                                              : limits.maxImageDimension3D;
            const bool is_flat = (type == IMAGE_TYPE_IMAGE3D || size.z == 1) && (type != IMAGE_TYPE_IMAGE1D || size.y == 1);
            if (!is_flat || std::min({size.x, size.y, size.z}) < 1 || uint32_t(std::max({size.x, size.y, size.z})) > limit)
                throw Error("the graphics device cannot create an image of " + std::to_string(size.x) + " x " +
                            std::to_string(size.y) + " x " + std::to_string(size.z) + " pixels");
        }
    }

    VulkanImage::VulkanImage(VulkanContext & context, const ImgFormat & img_format, const ImgRegion & size, MemFlag flags) :
        m_context(context), m_pixel_size(pixelSize(img_format))
    {
        img_size = size;
        mem_flag = flags;
        format = img_format;
        const VkFormat vulkan_format = toVulkan(img_format);
        checkSize(size, img_format.img_type, context.limits());
        const VkFormatFeatureFlags features = context.features(vulkan_format);
        if (!(features & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT))
            throw Error("the graphics device does not support this image format");
        m_is_writable = features & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT;

        const VkImageCreateInfo info{.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
            .imageType = VkImageType(img_format.img_type),
            .format = vulkan_format,
            .extent = {uint32_t(size.x), uint32_t(size.y), uint32_t(size.z)},
            .mipLevels = 1,
            .arrayLayers = 1,
            .samples = VK_SAMPLE_COUNT_1_BIT,
            .tiling = VK_IMAGE_TILING_OPTIMAL,
            .usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                (m_is_writable ? VK_IMAGE_USAGE_STORAGE_BIT : 0u)};
        const VolkDeviceTable & vk = context.vk();
        check(vk.vkCreateImage(context.device(), &info, nullptr, &m_image), "creating an image");
        try
        {
            VkMemoryRequirements needs;
            vk.vkGetImageMemoryRequirements(context.device(), m_image, &needs);
            m_memory = context.allocate(needs, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            check(vk.vkBindImageMemory(context.device(), m_image, m_memory, 0), "creating an image");
            const VkImageViewCreateInfo view{.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                .image = m_image,
                .viewType = VkImageViewType(img_format.img_type),
                .format = vulkan_format,
                .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
            check(vk.vkCreateImageView(context.device(), &view, nullptr, &m_view), "creating an image");

            const VkImageMemoryBarrier barrier{.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
                .dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT |
                    VK_ACCESS_TRANSFER_WRITE_BIT,
                .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                .newLayout = VK_IMAGE_LAYOUT_GENERAL,
                .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                .image = m_image,
                .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
            constexpr VkPipelineStageFlags WORK = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
            vk.vkCmdPipelineBarrier(context.commands(), WORK, WORK, 0, 0, nullptr, 0, nullptr, 1, &barrier);
            // the barrier makes the image ready, but it must not be destroyed before the barrier has run
            context.use(m_usage, false);
        }
        catch (...)
        {
            destroy();
            throw;
        }
    }

    VulkanImage::~VulkanImage()
    {
        m_context.waitBeforeDestroying(m_usage);
        destroy();
    }

    void VulkanImage::destroy() noexcept
    {
        const VolkDeviceTable & vk = m_context.vk();
        vk.vkDestroyImageView(m_context.device(), m_view, nullptr);
        vk.vkDestroyImage(m_context.device(), m_image, nullptr);
        vk.vkFreeMemory(m_context.device(), m_memory, nullptr);
    }

    template <typename CopyPart>
    void VulkanImage::inParts(const ImgRegion & origin, const ImgRegion & region, CopyPart copy) const
    {
        const auto fits = [](int32_t start, int32_t length, int32_t size) {
            return start >= 0 && length >= 1 && start <= size && length <= size - start;
        };
        if (!fits(origin.x, region.x, img_size.x) || !fits(origin.y, region.y, img_size.y) || !fits(origin.z, region.z, img_size.z))
            throw Error("the region is not inside the image");
        const size_t row_bytes = region.x * m_pixel_size;
        const int32_t rows = int32_t(std::min<size_t>(region.y, VulkanContext::STAGING_SIZE / row_bytes));
        if (rows == 0)
            throw Error("a row of the image is too long");
        size_t offset = 0;
        for (int32_t z = 0; z < region.z; ++z)
        {
            for (int32_t y = 0; y < region.y; y += rows)
            {
                const int32_t part = std::min(rows, region.y - y);
                const VkBufferImageCopy place{.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                    .imageOffset = {origin.x, origin.y + y, origin.z + z},
                    .imageExtent = {uint32_t(region.x), uint32_t(part), 1}};
                copy(place, offset, part * row_bytes);
                offset += part * row_bytes;
            }
        }
    }

    void VulkanImage::write(const void * data, SyncMode, int32_t)
    {
        write(data, ImgRegion(0, 0, 0), img_size, SYNC_MODE_BLOCKING, 0);
    }

    void VulkanImage::write(const void * data, const ImgRegion & origin, const ImgRegion & region, SyncMode, int32_t)
    {
        inParts(origin, region, [&](VkBufferImageCopy place, size_t offset, size_t size) {
            const Staged staged = m_context.stageUpload(size);
            std::memcpy(staged.data, static_cast<const std::byte *>(data) + offset, size);
            place.bufferOffset = staged.offset;
            m_context.use(m_usage, true);
            m_context.vk().vkCmdCopyBufferToImage(m_context.commands(), staged.buffer, m_image, VK_IMAGE_LAYOUT_GENERAL, 1, &place);
        });
    }

    void VulkanImage::read(void * data, SyncMode, int32_t) const
    {
        read(data, ImgRegion(0, 0, 0), img_size, SYNC_MODE_BLOCKING, 0);
    }

    void VulkanImage::read(void * data, const ImgRegion & origin, const ImgRegion & region, SyncMode, int32_t) const
    {
        inParts(origin, region, [&](const VkBufferImageCopy & place, size_t offset, size_t size) {
            const Staged staged = m_context.stageDownload();
            m_context.use(m_usage, false);
            m_context.vk().vkCmdCopyImageToBuffer(m_context.commands(), m_image, VK_IMAGE_LAYOUT_GENERAL, staged.buffer, 1, &place);
            m_context.readStaged(static_cast<std::byte *>(data) + offset, size);
        });
    }

    ArgumentPropereties VulkanImage::getARgumentPropereties() const
    {
        return {const_cast<const KernelArgument **>(&m_self), sizeof(m_self)};
    }

    ArgumentPropereties VulkanImage::getARgumentProperetiesWritable()
    {
        return getARgumentPropereties();
    }

    void copyToImage(Context & context, const Buffer & pixels, VkImage image, ImgRegion image_size, int32_t first_row, int32_t rows)
    {
        auto & vulkan = dynamic_cast<VulkanContext &>(context);
        const auto & buffer = dynamic_cast<const VulkanBuffer &>(pixels);
        if (first_row < 0 || rows < 1 || rows > image_size.y - first_row || buffer.buff_size < size_t(image_size.x) * rows * 4)
            throw Error("the pixels do not fit into the image");
        const VolkDeviceTable & vk = vulkan.vk();
        vulkan.use(buffer.usage(), false);
        VkImageMemoryBarrier barrier{.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
            .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
            .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
            .image = image,
            .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
        if (first_row == 0)
            vk.vkCmdPipelineBarrier(vulkan.commands(), VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0,
                nullptr, 0, nullptr, 1, &barrier);
        const VkBufferImageCopy place{.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
            .imageOffset = {0, first_row, 0},
            .imageExtent = {uint32_t(image_size.x), uint32_t(rows), 1}};
        vk.vkCmdCopyBufferToImage(vulkan.commands(), buffer.handle(), image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &place);
        if (first_row + rows == image_size.y)
        {
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = 0;
            barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            vk.vkCmdPipelineBarrier(vulkan.commands(), VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0,
                nullptr, 0, nullptr, 1, &barrier);
        }
    }
}
