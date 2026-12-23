#include "context_manager.h"
#include "napalm.h"

namespace napalm
{
    ContextManager & ContextManager::getContextManager()
    {
        static ContextManager s_manger;
        return s_manger;
    }
    Context * ContextManager::getContext(const std::string & name)
    {
        auto it = m_ctxs.find(name);
        if (it != m_ctxs.end())
            return it->second;
        else
        {
            throw Error("there is no context with the name " + name);
        }
    }
    void ContextManager::addContext(const std::string & name, Context * ctx)
    {
        auto it = m_ctxs.find(name);
        if (it == m_ctxs.end())
            m_ctxs[name] = ctx;
        else
        {
            throw Error("there is already a context with the name " + name);
        }
    }
    Context * ContextManager::getDefault(const std::string & backend, const ContextOptions & options)
    {
        auto it = m_ctxs.find("default");
        if (it != m_ctxs.end())
            return it->second;
        else
        {
            Context * ctx = createContext(backend.c_str(), options);
            m_ctxs["default"] = ctx;
            return ctx;
        }
    }
}
