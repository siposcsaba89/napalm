#pragma once
#include <string>
#include <map>
#include <napalm/napalm_export.h>
#include <napalm/napalm.h>

namespace napalm
{
    class Context;
    class ContextManager
    {
    public:
        static NAPALM_EXPORT ContextManager & getContextManager();
    private:
        ContextManager() = default;
    public:
        NAPALM_EXPORT Context * getDefault(const std::string & kind = "OpenCL", const ContextOptions & options = {});
        NAPALM_EXPORT Context * getContext(const std::string & name);
        NAPALM_EXPORT void addContext(const std::string & name, Context * ctx);
    private:
        std::map<std::string, Context *> m_ctxs;
    };
}
