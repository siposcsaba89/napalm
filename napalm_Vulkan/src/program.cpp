#include "program.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <utility>
#include "buffer.h"
#include "check.h"
#include "image.h"

namespace napalm::vulkan
{
    namespace
    {
        VkDescriptorType descriptorType(ArgumentKind kind)
        {
            switch (kind)
            {
            case ArgumentKind::Buffer: return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            case ArgumentKind::SampledImage: return VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            case ArgumentKind::StorageImage: return VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            case ArgumentKind::Number: break;
            }
            throw Error("a number has no descriptor");
        }

        std::vector<uint32_t> readCode(const ProgramData & data)
        {
            std::string bytes;
            if (data.data_type == ProgramData::DATA_TYPE_BINARY_DATA)
                bytes.assign(data.data, data.data_size);
            else if (data.data_type == ProgramData::DATA_TYPE_BINARY_FILE_NAME)
            {
                std::ifstream file(data.data, std::ios::binary);
                if (!file)
                    throw Error(std::string("cannot read the kernel file ") + data.data);
                bytes.assign(std::istreambuf_iterator<char>(file), {});
            }
            else
                throw Error("Vulkan needs kernels that are compiled to SPIR-V");
            std::vector<uint32_t> code(bytes.size() / sizeof(uint32_t));
            std::memcpy(code.data(), bytes.data(), code.size() * sizeof(uint32_t));
            return code;
        }
    }

    VulkanKernel::VulkanKernel(VulkanContext & context, VkShaderModule shader, const ModuleInfo & module, std::string name) :
        m_context(context), m_shader(shader), m_module(module), m_info(module.kernels.at(name)), m_name(std::move(name))
    {
        try
        {
            createLayout();
        }
        catch (...)
        {
            destroy();
            throw;
        }
    }

    VulkanKernel::~VulkanKernel()
    {
        destroy();
    }

    void VulkanKernel::destroy() noexcept
    {
        const VolkDeviceTable & vk = m_context.vk();
        for (const auto & [size, pipeline] : m_pipelines)
            vk.vkDestroyPipeline(m_context.device(), pipeline, nullptr);
        vk.vkDestroyPipelineLayout(m_context.device(), m_layout, nullptr);
        for (const VkDescriptorSetLayout layout : m_set_layouts)
            vk.vkDestroyDescriptorSetLayout(m_context.device(), layout, nullptr);
    }

    void VulkanKernel::createLayout()
    {
        std::vector<std::vector<VkDescriptorSetLayoutBinding>> sets;
        const auto add = [&](uint32_t set, const VkDescriptorSetLayoutBinding & binding) {
            if (set >= m_context.limits().maxBoundDescriptorSets)
                throw Error("the kernel " + m_name + " needs too many descriptor sets");
            sets.resize(std::max<size_t>(sets.size(), set + 1));
            sets[set].push_back(binding);
        };
        std::vector<VkSampler> samplers;
        for (const LiteralSampler & sampler : m_module.samplers)
            samplers.push_back(m_context.sampler(sampler.mask));
        for (size_t i = 0; i < samplers.size(); ++i)
            add(m_module.samplers[i].set, {m_module.samplers[i].binding, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, &samplers[i]});
        size_t number_bytes = 0;
        for (const auto & [index, argument] : m_info.arguments)
        {
            if (argument.kind == ArgumentKind::Number)
                number_bytes = std::max<size_t>(number_bytes, argument.offset + argument.size);
            else
                add(argument.set, {argument.binding, descriptorType(argument.kind), 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr});
        }
        m_numbers.resize((number_bytes + 3) / 4 * 4);
        if (m_numbers.size() > m_context.limits().maxPushConstantsSize)
            throw Error("the kernel " + m_name + " has too many arguments for the graphics device");

        const VolkDeviceTable & vk = m_context.vk();
        for (const auto & bindings : sets)
        {
            const VkDescriptorSetLayoutCreateInfo info{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                .bindingCount = uint32_t(bindings.size()),
                .pBindings = bindings.data()};
            VkDescriptorSetLayout layout = nullptr;
            check(vk.vkCreateDescriptorSetLayout(m_context.device(), &info, nullptr, &layout), "creating a kernel");
            m_set_layouts.push_back(layout);
        }
        const VkPushConstantRange numbers{VK_SHADER_STAGE_COMPUTE_BIT, 0, uint32_t(m_numbers.size())};
        const VkPipelineLayoutCreateInfo info{.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
            .setLayoutCount = uint32_t(m_set_layouts.size()),
            .pSetLayouts = m_set_layouts.data(),
            .pushConstantRangeCount = m_numbers.empty() ? 0u : 1u,
            .pPushConstantRanges = &numbers};
        check(vk.vkCreatePipelineLayout(m_context.device(), &info, nullptr, &m_layout), "creating a kernel");
    }

    void VulkanKernel::setArg(int32_t idx, void * val, size_t sizeof_arg)
    {
        const auto it = m_info.arguments.find(uint32_t(idx));
        if (it == m_info.arguments.end())
            throw Error("the kernel " + m_name + " has no argument " + std::to_string(idx));
        const Argument & argument = it->second;
        const std::string wrong = "argument " + std::to_string(idx) + " of the kernel " + m_name + " has the wrong type";
        if (argument.kind == ArgumentKind::Number)
        {
            if (sizeof_arg != argument.size)
                throw Error(wrong);
            std::memcpy(m_numbers.data() + argument.offset, val, sizeof_arg);
            return;
        }
        if (sizeof_arg != sizeof(const KernelArgument *))
            throw Error(wrong);
        const KernelArgument * object = *static_cast<const KernelArgument * const *>(val);
        const auto * image = dynamic_cast<const VulkanImage *>(object);
        if (argument.kind == ArgumentKind::Buffer ? !dynamic_cast<const VulkanBuffer *>(object)
                                                  : !image || (argument.kind == ArgumentKind::StorageImage && !image->isWritable()))
            throw Error(wrong);
        m_objects[uint32_t(idx)] = object;
    }

    void VulkanKernel::setArgs(int32_t num_args, void ** argument, size_t * argument_sizes)
    {
        if (size_t(num_args) != m_info.arguments.size())
            throw Error("the kernel " + m_name + " has " + std::to_string(m_info.arguments.size()) + " arguments, not " +
                        std::to_string(num_args));
        for (int32_t i = 0; i < num_args; ++i)
            setArg(i, argument[i], argument_sizes[i]);
    }

    void VulkanKernel::checkGroups(const GroupSize & count, const GroupSize & size) const
    {
        const VkPhysicalDeviceLimits & limits = m_context.limits();
        uint64_t items = 1;
        bool fits = m_module.local_memory <= limits.maxComputeSharedMemorySize;
        for (size_t i = 0; i < 3; ++i)
        {
            items *= size[i];
            fits = fits && count[i] >= 1 && count[i] <= limits.maxComputeWorkGroupCount[i] && size[i] >= 1 &&
                size[i] <= limits.maxComputeWorkGroupSize[i];
        }
        if (!fits || items > limits.maxComputeWorkGroupInvocations)
            throw Error("the work groups of the kernel " + m_name + " are too large for the graphics device");
        const bool is_free = m_info.required_group_size == GroupSize{};
        if (is_free ? !m_module.has_group_size_constants : m_info.required_group_size != size)
            throw Error("the kernel " + m_name + " was compiled for another size of work groups");
    }

    VkPipeline VulkanKernel::pipeline(const GroupSize & size)
    {
        if (const auto it = m_pipelines.find(size); it != m_pipelines.end())
            return it->second;
        std::array<VkSpecializationMapEntry, 3> entries;
        for (uint32_t i = 0; i < 3; ++i)
            entries[i] = {m_module.group_size_constants[i], i * uint32_t(sizeof(uint32_t)), sizeof(uint32_t)};
        const VkSpecializationInfo constants{.mapEntryCount = uint32_t(entries.size()),
            .pMapEntries = entries.data(),
            .dataSize = sizeof(size),
            .pData = size.data()};
        const VkComputePipelineCreateInfo info{.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
            .stage = {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                      .stage = VK_SHADER_STAGE_COMPUTE_BIT,
                      .module = m_shader,
                      .pName = m_name.c_str(),
                      .pSpecializationInfo = m_module.has_group_size_constants ? &constants : nullptr},
            .layout = m_layout};
        VkPipeline pipeline = nullptr;
        check(m_context.vk().vkCreateComputePipelines(m_context.device(), m_context.pipelineCache(), 1, &info, nullptr, &pipeline),
            "creating a kernel");
        m_context.pipelineWasAdded();
        return m_pipelines[size] = pipeline;
    }

    void VulkanKernel::execute(int32_t, ImgRegion num_blocks, ImgRegion block_sizes)
    {
        const GroupSize count{uint32_t(num_blocks.x), uint32_t(num_blocks.y), uint32_t(num_blocks.z)};
        const GroupSize size{uint32_t(block_sizes.x), uint32_t(block_sizes.y), uint32_t(block_sizes.z)};
        checkGroups(count, size);
        const VkPipeline chosen = pipeline(size);
        const VolkDeviceTable & vk = m_context.vk();

        m_context.reserveDescriptorSets(m_set_layouts.size());
        std::vector<VkDescriptorSet> sets;
        for (const VkDescriptorSetLayout layout : m_set_layouts)
            sets.push_back(m_context.descriptorSet(layout));

        std::vector<Use> uses;
        std::vector<VkDescriptorBufferInfo> buffers(m_info.arguments.size());
        std::vector<VkDescriptorImageInfo> images(m_info.arguments.size());
        std::vector<VkWriteDescriptorSet> writes;
        for (const auto & [index, argument] : m_info.arguments)
        {
            if (argument.kind == ArgumentKind::Number)
                continue;
            const auto object = m_objects.find(index);
            if (object == m_objects.end())
                throw Error("argument " + std::to_string(index) + " of the kernel " + m_name + " is missing");
            uses.push_back({&object->second->usage(), argument.is_written});
            VkWriteDescriptorSet write{.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .dstSet = sets[argument.set],
                .dstBinding = argument.binding,
                .descriptorCount = 1,
                .descriptorType = descriptorType(argument.kind)};
            const size_t place = writes.size();
            if (argument.kind == ArgumentKind::Buffer)
            {
                buffers[place] = {static_cast<const VulkanBuffer *>(object->second)->handle(), 0, VK_WHOLE_SIZE};
                write.pBufferInfo = &buffers[place];
            }
            else
            {
                images[place] = {nullptr, static_cast<const VulkanImage *>(object->second)->view(), VK_IMAGE_LAYOUT_GENERAL};
                write.pImageInfo = &images[place];
            }
            writes.push_back(write);
        }
        m_objects.clear();
        vk.vkUpdateDescriptorSets(m_context.device(), uint32_t(writes.size()), writes.data(), 0, nullptr);

        m_context.use(uses);
        const VkCommandBuffer commands = m_context.commands();
        vk.vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_COMPUTE, chosen);
        vk.vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_COMPUTE, m_layout, 0, uint32_t(sets.size()), sets.data(), 0, nullptr);
        if (!m_numbers.empty())
            vk.vkCmdPushConstants(commands, m_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, uint32_t(m_numbers.size()), m_numbers.data());
        vk.vkCmdDispatch(commands, count[0], count[1], count[2]);
    }

    VulkanProgram::VulkanProgram(VulkanContext & context, const ProgramData & data) :
        m_context(context), m_code(readCode(data)), m_module(reflect(m_code))
    {
        const VkShaderModuleCreateInfo info{.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
            .codeSize = m_code.size() * sizeof(uint32_t),
            .pCode = m_code.data()};
        check(context.vk().vkCreateShaderModule(context.device(), &info, nullptr, &m_shader), "creating a program");
    }

    VulkanProgram::~VulkanProgram()
    {
        m_context.waitBeforeDestroying({.written = UINT64_MAX});
        m_kernels.clear();
        m_context.vk().vkDestroyShaderModule(m_context.device(), m_shader, nullptr);
    }

    Kernel & VulkanProgram::getKernel(const char * kernel_name)
    {
        if (!m_module.kernels.contains(kernel_name))
            throw Error(std::string("there is no kernel ") + kernel_name);
        std::unique_ptr<VulkanKernel> & kernel = m_kernels[kernel_name];
        if (!kernel)
            kernel = std::make_unique<VulkanKernel>(m_context, m_shader, m_module, kernel_name);
        return *kernel;
    }

    ProgramBinary VulkanProgram::getBinary()
    {
        return {reinterpret_cast<const char *>(m_code.data()), m_code.size() * sizeof(uint32_t)};
    }
}
