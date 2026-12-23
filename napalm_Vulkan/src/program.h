#pragma once
#include <memory>
#include "argument.h"
#include "context.h"
#include "reflection.h"

namespace napalm::vulkan
{
    class VulkanKernel : public Kernel
    {
    public:
        VulkanKernel(VulkanContext & context, VkShaderModule shader, const ModuleInfo & module, std::string name);
        ~VulkanKernel() override;

        void setArg(int32_t idx, void * val, size_t sizeof_arg) override;
        void setArgs(int32_t num_args, void ** argument, size_t * argument_sizes) override;
        /// The blocks are work groups.
        void execute(int32_t command_queue, ImgRegion num_blocks, ImgRegion block_sizes) override;
    private:
        using GroupSize = std::array<uint32_t, 3>;

        void destroy() noexcept;
        void createLayout();
        VkPipeline pipeline(const GroupSize & size);
        void checkGroups(const GroupSize & count, const GroupSize & size) const;

        VulkanContext & m_context;
        const VkShaderModule m_shader;
        const ModuleInfo & m_module;
        const KernelInfo & m_info;
        const std::string m_name;
        std::vector<VkDescriptorSetLayout> m_set_layouts;
        VkPipelineLayout m_layout = nullptr;
        std::map<GroupSize, VkPipeline> m_pipelines;
        std::map<uint32_t, const KernelArgument *> m_objects;
        std::vector<std::byte> m_numbers;
    };

    class VulkanProgram : public Program
    {
    public:
        VulkanProgram(VulkanContext & context, const ProgramData & data);
        ~VulkanProgram() override;

        Kernel & getKernel(const char * kernel_name) override;
        bool getStatus() const override { return true; }
        ProgramBinary getBinary() override;
    private:
        VulkanContext & m_context;
        std::vector<uint32_t> m_code;
        ModuleInfo m_module;
        VkShaderModule m_shader = nullptr;
        std::map<std::string, std::unique_ptr<VulkanKernel>> m_kernels;
    };
}
