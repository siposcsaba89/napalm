#pragma once
#include <map>
#include <span>
#include <string>
#include <vector>
#include <napalm/vulkan/device.h>

namespace napalm::vulkan
{
    /// When an object was last used. The time is counted in barriers: work of the current epoch is not yet visible to
    /// later work.
    struct Usage
    {
        uint64_t written = 0;
        uint64_t read = 0;
    };

    struct Use
    {
        Usage * usage;
        bool writes;
    };

    struct Memory
    {
        VkBuffer buffer = nullptr;
        VkDeviceMemory memory = nullptr;
        void * mapped = nullptr;
    };

    struct Staged
    {
        VkBuffer buffer;
        VkDeviceSize offset;
        std::byte * data;
    };

    std::vector<VkPhysicalDevice> physicalDevices();

    /// Commands are collected and start when somebody waits for them. Belongs to one thread.
    class VulkanContext : public Context
    {
    public:
        explicit VulkanContext(const ContextOptions & options);

        Buffer * createBuffer(size_t size, MemFlag mem_flag, void * host_ptr, int32_t * error) const override;
        Img * createImg(ImgFormat format, ImgRegion size, MemFlag mem_flag, void * host_ptr, int32_t * error) const override;
        Program * createProgram(const ProgramData & data) const override;
        const char * getContextKind() const override { return "Vulkan"; }
        void finish(int32_t command_queue) const override;
        const DeviceInfo & getDevice() const override { return m_info; }

        /// The device functions are called through this table, so contexts on different devices do not disturb each other.
        const VolkDeviceTable & vk() const { return m_functions; }
        VkDevice device() const { return m_device; }
        const VkPhysicalDeviceLimits & limits() const { return m_limits; }
        VkFormatFeatureFlags features(VkFormat format) const;

        VkCommandBuffer commands();
        /// Makes earlier work visible when needed, and notes what the next command uses.
        void use(std::span<const Use> uses);
        void use(Usage & usage, bool writes);
        void waitForWork();
        /// Waits when the objects were used by work that has not ended. Never throws.
        void waitBeforeDestroying(const Usage & usage) noexcept;

        VkDeviceMemory allocate(const VkMemoryRequirements & needs, VkMemoryPropertyFlags wanted, VkMemoryPropertyFlags better = 0);
        /// Call it before the sets of a kernel are created, it can wait for earlier work.
        void reserveDescriptorSets(size_t count);
        VkDescriptorSet descriptorSet(VkDescriptorSetLayout layout);
        VkSampler sampler(uint32_t mask);
        VkPipelineCache pipelineCache();
        void pipelineWasAdded() { m_has_new_pipelines = true; }

        /// Larger data is sent in parts.
        static constexpr size_t STAGING_SIZE = size_t(16) << 20;
        /// Memory for data on the way to the device.
        Staged stageUpload(size_t size);
        /// Memory for data from the device. The copy into it is recorded by the caller, readStaged() waits for it.
        Staged stageDownload();
        void readStaged(void * target, size_t size);
    private:
        ~VulkanContext() override;
        void createDevice(const ContextOptions & options);
        void createObjects();
        void destroyObjects() noexcept;
        Memory createStaging(VkBufferUsageFlags usage, VkMemoryPropertyFlags better);
        std::string pipelineCacheKey() const;

        bool m_owns_device = false;
        VkPhysicalDevice m_physical = nullptr;
        VkDevice m_device = nullptr;
        VkQueue m_queue = nullptr;
        uint32_t m_family = 0;
        std::mutex * m_queue_mutex = nullptr;
        VolkDeviceTable m_functions{};
        DeviceInfo m_info;
        VkPhysicalDeviceLimits m_limits{};
        VkPhysicalDeviceMemoryProperties m_memory{};

        VkCommandPool m_command_pool = nullptr;
        VkCommandBuffer m_commands = nullptr;
        VkDescriptorPool m_descriptor_pool = nullptr;
        VkFence m_fence = nullptr;
        bool m_is_recording = false;
        uint32_t m_sets = 0;
        uint64_t m_epoch = 1;
        uint64_t m_finished_epoch = 0;

        Memory m_upload;
        size_t m_upload_used = 0;
        Memory m_download;
        std::map<uint32_t, VkSampler> m_samplers;
        VkPipelineCache m_pipeline_cache = nullptr;
        bool m_has_new_pipelines = false;
    };
}
