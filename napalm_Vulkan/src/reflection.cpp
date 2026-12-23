#include "reflection.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <optional>
#include <string_view>
#include <spirv/unified1/NonSemanticClspvReflection.h>
#include <spirv/unified1/spirv.hpp11>
#include <napalm/error.h>

namespace napalm::vulkan
{
    namespace
    {
        constexpr size_t HEADER_WORDS = 5;
        constexpr uint32_t CONST_QUALIFIER = 1; // CL_KERNEL_ARG_TYPE_CONST
        constexpr spv::Capability CAPABILITIES[] = {spv::Capability::Shader, spv::Capability::Int8, spv::Capability::Int16,
            spv::Capability::ImageQuery, spv::Capability::Sampled1D, spv::Capability::StorageImageWriteWithoutFormat,
            spv::Capability::StorageBuffer8BitAccess, spv::Capability::StorageBuffer16BitAccess};

        class Reader
        {
        public:
            ModuleInfo read(std::span<const uint32_t> code)
            {
                if (code.size() < HEADER_WORDS || code[0] != spv::MagicNumber)
                    throw Error("the program is not SPIR-V");
                for (size_t at = HEADER_WORDS; at < code.size();)
                {
                    const size_t length = code[at] >> spv::WordCountShift;
                    if (length == 0 || length > code.size() - at)
                        throw Error("the SPIR-V program is damaged");
                    instruction(spv::Op(code[at] & spv::OpCodeMask), code.subspan(at + 1, length - 1));
                    at += length;
                }
                if (m_module.kernels.empty())
                    throw Error("the program was not compiled by clspv");
                return std::move(m_module);
            }
        private:
            void instruction(spv::Op operation, std::span<const uint32_t> words)
            {
                switch (operation)
                {
                case spv::Op::OpCapability:
                    if (std::ranges::find(CAPABILITIES, spv::Capability(word(words, 0))) == std::end(CAPABILITIES))
                        throw Error("the program needs the SPIR-V capability " + std::to_string(words[0]) +
                                    ", which is not supported");
                    break;
                case spv::Op::OpString:
                    m_strings[word(words, 0)] = text(words.subspan(1));
                    break;
                case spv::Op::OpExtInstImport:
                    if (text(words.subspan(1)).starts_with("NonSemantic.ClspvReflection."))
                        m_reflection = words[0];
                    break;
                case spv::Op::OpConstant:
                    m_constants[word(words, 1)] = word(words, 2);
                    break;
                case spv::Op::OpExtInst:
                    if (m_reflection && word(words, 2) == m_reflection)
                        reflection(words[1], word(words, 3), words.subspan(4));
                    break;
                default:
                    break;
                }
            }

            void reflection(uint32_t id, uint32_t operation, std::span<const uint32_t> operands)
            {
                const auto number = [&](size_t index) { return constant(word(operands, index)); };
                switch (operation)
                {
                case NonSemanticClspvReflectionKernel:
                    m_kernels[id] = &m_module.kernels[m_strings.at(word(operands, 1))];
                    break;
                case NonSemanticClspvReflectionArgumentInfo:
                    m_is_const[id] = operands.size() > 4 && number(4) & CONST_QUALIFIER;
                    break;
                case NonSemanticClspvReflectionArgumentStorageBuffer:
                    add(operands, {.kind = ArgumentKind::Buffer, .is_written = !isConst(operands), .set = number(2), .binding = number(3)});
                    break;
                case NonSemanticClspvReflectionArgumentSampledImage:
                    add(operands, {.kind = ArgumentKind::SampledImage, .set = number(2), .binding = number(3)});
                    break;
                case NonSemanticClspvReflectionArgumentStorageImage:
                    add(operands, {.kind = ArgumentKind::StorageImage, .is_written = true, .set = number(2), .binding = number(3)});
                    break;
                case NonSemanticClspvReflectionArgumentPodPushConstant:
                    if (number(3) % 4 != 0)
                        throw Error("the numbers in the arguments of a kernel must have 32 bits");
                    add(operands, {.kind = ArgumentKind::Number, .offset = number(2), .size = number(3)});
                    break;
                case NonSemanticClspvReflectionLiteralSampler:
                    m_module.samplers.push_back({number(0), number(1), number(2)});
                    break;
                case NonSemanticClspvReflectionSpecConstantWorkgroupSize:
                    m_module.group_size_constants = {number(0), number(1), number(2)};
                    m_module.has_group_size_constants = true;
                    break;
                case NonSemanticClspvReflectionPropertyRequiredWorkgroupSize:
                    m_kernels.at(word(operands, 0))->required_group_size = {number(1), number(2), number(3)};
                    break;
                case NonSemanticClspvReflectionWorkgroupVariableSize:
                    m_module.local_memory += number(1);
                    break;
                default:
                    throw Error("the program uses a feature of clspv that is not supported, number " + std::to_string(operation));
                }
            }

            void add(std::span<const uint32_t> operands, const Argument & argument)
            {
                m_kernels.at(word(operands, 0))->arguments[constant(word(operands, 1))] = argument;
            }

            bool isConst(std::span<const uint32_t> operands) const
            {
                return operands.size() > 4 && m_is_const.at(operands[4]);
            }

            uint32_t constant(uint32_t id) const
            {
                return m_constants.at(id);
            }

            static uint32_t word(std::span<const uint32_t> words, size_t index)
            {
                if (index >= words.size())
                    throw Error("the SPIR-V program is damaged");
                return words[index];
            }

            static std::string text(std::span<const uint32_t> words)
            {
                std::string text(words.size_bytes(), '\0');
                std::memcpy(text.data(), words.data(), words.size_bytes());
                return text.substr(0, text.find('\0'));
            }

            ModuleInfo m_module;
            std::optional<uint32_t> m_reflection;
            std::map<uint32_t, std::string> m_strings;
            std::map<uint32_t, uint32_t> m_constants;
            std::map<uint32_t, bool> m_is_const;
            std::map<uint32_t, KernelInfo *> m_kernels;
        };
    }

    ModuleInfo reflect(std::span<const uint32_t> code)
    {
        try
        {
            return Reader().read(code);
        }
        catch (const std::out_of_range &)
        {
            throw Error("the SPIR-V program is damaged");
        }
    }
}
