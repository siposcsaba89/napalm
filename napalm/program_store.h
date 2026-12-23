#pragma once
#include <string>
#include <map>
#include <memory>
#include <napalm/napalm_export.h>

namespace napalm
{
    class Context;
    struct  Program;
    struct ProgramData;
    class ProgramStore
    {
    private:
        ProgramStore(Context * dev_ctx);
    public:
        static NAPALM_EXPORT ProgramStore * create(Context * dev_ctx);
        /// Throws when addProgram was not called before.
        NAPALM_EXPORT Program * getProgram(const std::string & name);
        /// Compiles the program, or takes it from the cache folder of the context.
        NAPALM_EXPORT Program * addProgram(const std::string & name, const ProgramData & data);
        NAPALM_EXPORT const Context * getContext() const;
    private:
        ~ProgramStore();
        friend void NAPALM_EXPORT destroyContext(Context * ctx);
        Context * m_dev_ctx = nullptr;
        std::map<std::string, std::unique_ptr<Program>> m_program_map;
    };
}
