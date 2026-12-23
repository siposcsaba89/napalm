#include "context.h"

#include <algorithm>
#include <cstring>
#include "check.h"
#include "image.h"
#include "buffer.h"
#include "program.h"

namespace napalm::vulkan
{
    namespace
    {
        constexpr uint32_t MAX_SETS = 256;
        constexpr VkPipelineStageFlags WORK = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
        constexpr VkAccessFlags WRITES = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
        constexpr VkAccessFlags READS = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT;

        VkInstance createInstance()
        {
            check(volkInitialize(), "starting Vulkan");
            if (volkGetInstanceVersion() < VK_API_VERSION_1_2)
                throw Error("the graphics driver is older than Vulkan 1.2");
            const VkApplicationInfo application{.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
                .pApplicationName = "napalm",
                .apiVersion = VK_API_VERSION_1_2};
            const VkInstanceCreateInfo info{.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &application};
            VkInstance instance = nullptr;
            check(vkCreateInstance(&info, nullptr, &instance), "starting Vulkan");
            volkLoadInstanceOnly(instance);
            return instance;
        }
    }

    std::vector<VkPhysicalDevice> physicalDevices()
    {
        // never destroyed, because at the end of the program the driver may already be gone
        static const VkInstance instance = createInstance();
        uint32_t count = 0;
        check(vkEnumeratePhysicalDevices(instance, &count, nullptr), "listing the graphics devices");
        std::vector<VkPhysicalDevice> devices(count);
        check(vkEnumeratePhysicalDevices(instance, &count, devices.data()), "listing the graphics devices");
        return devices;
    }

    VulkanContext::VulkanContext(const ContextOptions & options)
    {
        createDevice(options);
        try
        {
            createObjects();
        }
        catch (...)
        {
            destroyObjects();
            throw;
        }
    }

    VulkanContext::~VulkanContext()
    {
        if (m_has_new_pipelines)
        {
            size_t size = 0;
            std::string data;
            if (m_functions.vkGetPipelineCacheData(m_device, m_pipeline_cache, &size, nullptr) == VK_SUCCESS)
                data.resize(size);
            if (size > 0 && m_functions.vkGetPipelineCacheData(m_device, m_pipeline_cache, &size, data.data()) == VK_SUCCESS)
                getProgramCache().save("pipelines", pipelineCacheKey(), data);
        }
        destroyObjects();
    }

    void VulkanContext::createDevice(const ContextOptions & options)
    {
        if (options.vulkan_device)
        {
            const SharedDevice & shared = *options.vulkan_device;
            m_physical = shared.physical;
            m_device = shared.device;
            m_queue = shared.queue;
            m_family = shared.family;
            m_queue_mutex = shared.queue_mutex;
        }
        else
            m_physical = physicalDevices().at(options.device->device);

        m_info = describeDevice(m_physical);
        if (const std::string problem = whyUnusable(m_info, options.requirements); !problem.empty())
            throw Error(m_info.name + " cannot be used: " + problem);
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(m_physical, &properties);
        m_limits = properties.limits;
        vkGetPhysicalDeviceMemoryProperties(m_physical, &m_memory);

        if (!m_device)
        {
            m_family = computeFamily(m_physical);
            const KernelFeatures features;
            const float priority = 1.0f;
            const VkDeviceQueueCreateInfo queue{.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
                .queueFamilyIndex = m_family,
                .queueCount = 1,
                .pQueuePriorities = &priority};
            const VkDeviceCreateInfo info{.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
                .pNext = &features.basic,
                .queueCreateInfoCount = 1,
                .pQueueCreateInfos = &queue};
            check(vkCreateDevice(m_physical, &info, nullptr, &m_device), "starting the graphics device");
            m_owns_device = true;
        }
        volkLoadDeviceTable(&m_functions, m_device);
        if (!m_queue)
            m_functions.vkGetDeviceQueue(m_device, m_family, 0, &m_queue);
    }

    void VulkanContext::createObjects()
    {
        const VkCommandPoolCreateInfo pool{.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
            .flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
            .queueFamilyIndex = m_family};
        check(m_functions.vkCreateCommandPool(m_device, &pool, nullptr, &m_command_pool), "creating commands");
        const VkCommandBufferAllocateInfo commands{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            .commandPool = m_command_pool,
            .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
            .commandBufferCount = 1};
        check(m_functions.vkAllocateCommandBuffers(m_device, &commands, &m_commands), "creating commands");
        const VkFenceCreateInfo fence{.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        check(m_functions.vkCreateFence(m_device, &fence, nullptr, &m_fence), "creating a fence");
        const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_SAMPLER, 2 * MAX_SETS},
            {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 4 * MAX_SETS},
            {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2 * MAX_SETS},
            {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4 * MAX_SETS}};
        const VkDescriptorPoolCreateInfo descriptors{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
            .maxSets = MAX_SETS,
            .poolSizeCount = uint32_t(std::size(sizes)),
            .pPoolSizes = sizes};
        check(m_functions.vkCreateDescriptorPool(m_device, &descriptors, nullptr, &m_descriptor_pool), "creating descriptors");
    }

    void VulkanContext::destroyObjects() noexcept
    {
        for (const Memory & memory : {m_upload, m_download})
        {
            m_functions.vkDestroyBuffer(m_device, memory.buffer, nullptr);
            m_functions.vkFreeMemory(m_device, memory.memory, nullptr);
        }
        for (const auto & [mask, sampler] : m_samplers)
            m_functions.vkDestroySampler(m_device, sampler, nullptr);
        m_functions.vkDestroyPipelineCache(m_device, m_pipeline_cache, nullptr);
        m_functions.vkDestroyDescriptorPool(m_device, m_descriptor_pool, nullptr);
        m_functions.vkDestroyFence(m_device, m_fence, nullptr);
        m_functions.vkDestroyCommandPool(m_device, m_command_pool, nullptr);
        if (m_owns_device)
            m_functions.vkDestroyDevice(m_device, nullptr);
    }

    Buffer * VulkanContext::createBuffer(size_t size, MemFlag mem_flag, void * host_ptr, int32_t *) const
    {
        auto buffer = std::make_unique<VulkanBuffer>(const_cast<VulkanContext &>(*this), size, mem_flag);
        if (host_ptr)
            buffer->write(host_ptr, SYNC_MODE_BLOCKING, 0);
        return buffer.release();
    }

    Img * VulkanContext::createImg(ImgFormat format, ImgRegion size, MemFlag mem_flag, void * host_ptr, int32_t *) const
    {
        auto image = std::make_unique<VulkanImage>(const_cast<VulkanContext &>(*this), format, size, mem_flag);
        if (host_ptr)
            image->write(host_ptr, SYNC_MODE_BLOCKING, 0);
        return image.release();
    }

    Program * VulkanContext::createProgram(const ProgramData & data) const
    {
        return new VulkanProgram(const_cast<VulkanContext &>(*this), data);
    }

    void VulkanContext::finish(int32_t) const
    {
        const_cast<VulkanContext &>(*this).waitForWork();
    }

    VkFormatFeatureFlags VulkanContext::features(VkFormat format) const
    {
        VkFormatProperties properties;
        vkGetPhysicalDeviceFormatProperties(m_physical, format, &properties);
        return properties.optimalTilingFeatures;
    }

    VkCommandBuffer VulkanContext::commands()
    {
        if (!m_is_recording)
        {
            check(m_functions.vkResetCommandPool(m_device, m_command_pool, 0), "recording commands");
            const VkCommandBufferBeginInfo begin{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
            check(m_functions.vkBeginCommandBuffer(m_commands, &begin), "recording commands");
            m_is_recording = true;
        }
        return m_commands;
    }

    void VulkanContext::use(std::span<const Use> uses)
    {
        const bool needs_barrier = std::ranges::any_of(uses, [&](const Use & use) {
            return use.usage->written == m_epoch || (use.writes && use.usage->read == m_epoch);
        });
        if (needs_barrier)
        {
            const VkMemoryBarrier barrier{.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
                .srcAccessMask = WRITES,
                .dstAccessMask = READS | WRITES};
            m_functions.vkCmdPipelineBarrier(commands(), WORK, WORK, 0, 1, &barrier, 0, nullptr, 0, nullptr);
            ++m_epoch;
        }
        for (const Use & use : uses)
            (use.writes ? use.usage->written : use.usage->read) = m_epoch;
    }

    void VulkanContext::use(Usage & usage, bool writes)
    {
        const Use one{&usage, writes};
        use({&one, 1});
    }

    void VulkanContext::waitForWork()
    {
        if (!m_is_recording)
            return;
        const VkMemoryBarrier barrier{.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
            .srcAccessMask = WRITES,
            .dstAccessMask = READS | WRITES | VK_ACCESS_HOST_READ_BIT};
        m_functions.vkCmdPipelineBarrier(m_commands, WORK, WORK | VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
        m_is_recording = false;
        check(m_functions.vkEndCommandBuffer(m_commands), "recording commands");
        const VkSubmitInfo submit{.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &m_commands};
        {
            std::unique_lock<std::mutex> lock;
            if (m_queue_mutex)
                lock = std::unique_lock(*m_queue_mutex);
            check(m_functions.vkQueueSubmit(m_queue, 1, &submit, m_fence), "a calculation on the graphics device");
        }
        check(m_functions.vkWaitForFences(m_device, 1, &m_fence, VK_TRUE, UINT64_MAX), "a calculation on the graphics device");
        check(m_functions.vkResetFences(m_device, 1, &m_fence), "a calculation on the graphics device");
        check(m_functions.vkResetDescriptorPool(m_device, m_descriptor_pool, 0), "creating descriptors");
        m_sets = 0;
        m_upload_used = 0;
        m_finished_epoch = m_epoch++;
    }

    void VulkanContext::waitBeforeDestroying(const Usage & usage) noexcept
    {
        if (std::max(usage.written, usage.read) <= m_finished_epoch)
            return;
        try
        {
            waitForWork();
        }
        catch (const Error &)
        {
        }
    }

    VkDeviceMemory VulkanContext::allocate(const VkMemoryRequirements & needs, VkMemoryPropertyFlags wanted, VkMemoryPropertyFlags better)
    {
        for (const VkMemoryPropertyFlags flags : {wanted | better, wanted})
        {
            for (uint32_t i = 0; i < m_memory.memoryTypeCount; ++i)
            {
                if (!(needs.memoryTypeBits & (1u << i)) || (m_memory.memoryTypes[i].propertyFlags & flags) != flags)
                    continue;
                const VkMemoryAllocateInfo info{.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
                    .allocationSize = needs.size,
                    .memoryTypeIndex = i};
                VkDeviceMemory memory = nullptr;
                check(m_functions.vkAllocateMemory(m_device, &info, nullptr, &memory), "reserving graphics memory");
                return memory;
            }
        }
        throw Error("the graphics device has no suitable memory");
    }

    void VulkanContext::reserveDescriptorSets(size_t count)
    {
        if (m_sets + count > MAX_SETS)
            waitForWork();
    }

    VkDescriptorSet VulkanContext::descriptorSet(VkDescriptorSetLayout layout)
    {
        const VkDescriptorSetAllocateInfo info{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool = m_descriptor_pool,
            .descriptorSetCount = 1,
            .pSetLayouts = &layout};
        VkDescriptorSet set = nullptr;
        check(m_functions.vkAllocateDescriptorSets(m_device, &info, &set), "creating descriptors");
        ++m_sets;
        return set;
    }

    VkSampler VulkanContext::sampler(uint32_t mask)
    {
        if (const auto it = m_samplers.find(mask); it != m_samplers.end())
            return it->second;
        // the numbers of clspv/Sampler.h
        const bool is_normalized = mask & 0x01;
        const bool is_linear = (mask & 0x30) == 0x20;
        VkSamplerAddressMode address;
        switch (mask & 0x0e)
        {
        case 0x00:
        case 0x02: address = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; break;
        case 0x04: address = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER; break;
        case 0x06: address = VK_SAMPLER_ADDRESS_MODE_REPEAT; break;
        case 0x08: address = VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT; break;
        default: throw Error("unknown sampler in a kernel");
        }
        const VkFilter filter = is_linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        const VkSamplerCreateInfo info{.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
            .magFilter = filter,
            .minFilter = filter,
            .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
            .addressModeU = address,
            .addressModeV = address,
            .addressModeW = address,
            .borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,
            .unnormalizedCoordinates = !is_normalized};
        VkSampler sampler = nullptr;
        check(m_functions.vkCreateSampler(m_device, &info, nullptr, &sampler), "creating a sampler");
        return m_samplers[mask] = sampler;
    }

    std::string VulkanContext::pipelineCacheKey() const
    {
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(m_physical, &properties);
        std::string key(reinterpret_cast<const char *>(properties.pipelineCacheUUID), sizeof(properties.pipelineCacheUUID));
        return key + '\0' + m_info.name + '\0' + m_info.driver_version;
    }

    VkPipelineCache VulkanContext::pipelineCache()
    {
        if (!m_pipeline_cache)
        {
            const std::string stored = getProgramCache().load("pipelines", pipelineCacheKey()).value_or("");
            const VkPipelineCacheCreateInfo info{.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO,
                .initialDataSize = stored.size(),
                .pInitialData = stored.data()};
            check(m_functions.vkCreatePipelineCache(m_device, &info, nullptr, &m_pipeline_cache), "creating the kernel cache");
        }
        return m_pipeline_cache;
    }

    Memory VulkanContext::createStaging(VkBufferUsageFlags usage, VkMemoryPropertyFlags better)
    {
        const VkBufferCreateInfo info{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = STAGING_SIZE, .usage = usage};
        Memory staging;
        check(m_functions.vkCreateBuffer(m_device, &info, nullptr, &staging.buffer), "creating a buffer");
        try
        {
            VkMemoryRequirements needs;
            m_functions.vkGetBufferMemoryRequirements(m_device, staging.buffer, &needs);
            staging.memory = allocate(needs, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, better);
            check(m_functions.vkBindBufferMemory(m_device, staging.buffer, staging.memory, 0), "creating a buffer");
            check(m_functions.vkMapMemory(m_device, staging.memory, 0, VK_WHOLE_SIZE, 0, &staging.mapped), "creating a buffer");
        }
        catch (...)
        {
            m_functions.vkDestroyBuffer(m_device, staging.buffer, nullptr);
            m_functions.vkFreeMemory(m_device, staging.memory, nullptr);
            throw;
        }
        return staging;
    }

    Staged VulkanContext::stageUpload(size_t size)
    {
        if (!m_upload.buffer)
            m_upload = createStaging(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 0);
        if (size > STAGING_SIZE - m_upload_used)
            waitForWork();
        const size_t offset = m_upload_used;
        // copies into images start at a multiple of the pixel size
        m_upload_used = std::min(STAGING_SIZE, (offset + size + 15) / 16 * 16);
        return {m_upload.buffer, offset, static_cast<std::byte *>(m_upload.mapped) + offset};
    }

    Staged VulkanContext::stageDownload()
    {
        if (!m_download.buffer)
            m_download = createStaging(VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        return {m_download.buffer, 0, static_cast<std::byte *>(m_download.mapped)};
    }

    void VulkanContext::readStaged(void * target, size_t size)
    {
        waitForWork();
        std::memcpy(target, m_download.mapped, size);
    }
}
