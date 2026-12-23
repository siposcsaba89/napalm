#include "program_store.h"
#include <fstream>
#include <iterator>
#include "napalm.h"

namespace napalm {

    namespace
    {
        std::string readSource(const ProgramData & data)
        {
            if (data.data_type == ProgramData::DATA_TYPE_SOURCE_DATA)
                return std::string(data.data, data.data_size);
            std::ifstream file(data.data, std::ios::binary);
            if (!file)
                throw Error(std::string("cannot read the kernel file ") + data.data);
            return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        }

        std::string cacheKey(const Context & context, const ProgramData & data, const std::string & source)
        {
            const DeviceInfo & device = context.getDevice();
            std::string key;
            for (const std::string & part : {std::string(context.getContextKind()), device.platform_vendor,
                                             device.platform_version, device.name, device.device_version, device.driver_version,
                                             std::string(data.compilation_options ? data.compilation_options : ""), source})
                key += part + '\0';
            return key;
        }
    }

    ProgramStore::ProgramStore(Context * dev_ctx) : m_dev_ctx(dev_ctx)
    {
    }

    ProgramStore * ProgramStore::create(Context * dev_ctx)
    {
        if (dev_ctx->getProgramStore() == nullptr)
            dev_ctx->setProgramStore(new ProgramStore(dev_ctx));
        return dev_ctx->getProgramStore();
    }

    ProgramStore::~ProgramStore() = default;

    Program * ProgramStore::getProgram(const std::string & name)
    {
        const auto it = m_program_map.find(name);
        if (it == m_program_map.end())
            throw Error("the program " + name + " was not added");
        return it->second.get();
    }

    Program * ProgramStore::addProgram(const std::string & name, const ProgramData & data)
    {
        const auto it = m_program_map.find(name);
        if (it != m_program_map.end())
            return it->second.get();

        std::unique_ptr<Program> program;
        if (data.data_type == ProgramData::DATA_TYPE_SOURCE_DATA || data.data_type == ProgramData::DATA_TYPE_SOURCE_FILE_NAME)
        {
            const std::string source = readSource(data);
            const std::string key = cacheKey(*m_dev_ctx, data, source);
            const ProgramCache & cache = m_dev_ctx->getProgramCache();
            if (const auto binary = cache.load(name, key))
            {
                program.reset(m_dev_ctx->createProgram(ProgramData(ProgramData::DATA_TYPE_BINARY_DATA, binary->data(),
                    binary->size(), data.timestamp, data.compilation_options)));
                if (!program->getStatus())
                    program.reset();
            }
            if (!program)
            {
                program.reset(m_dev_ctx->createProgram(ProgramData(ProgramData::DATA_TYPE_SOURCE_DATA, source.data(),
                    source.size(), data.timestamp, data.compilation_options)));
                const ProgramBinary binary = program->getBinary();
                cache.save(name, key, {binary.data, binary.binary_size});
            }
        }
        else
            program.reset(m_dev_ctx->createProgram(data));
        if (!program->getStatus())
            throw Error("the program " + name + " cannot be used on " + m_dev_ctx->getDevice().name);
        return (m_program_map[name] = std::move(program)).get();
    }

    const Context * ProgramStore::getContext() const
    {
        return m_dev_ctx;
    }
}
