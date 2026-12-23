#include "program_store.h"
#include "napalm.h"

namespace napalm {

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

        std::unique_ptr<Program> program(m_dev_ctx->createProgram(data));
        return (m_program_map[name] = std::move(program)).get();
    }

    const Context * ProgramStore::getContext() const
    {
        return m_dev_ctx;
    }
}
