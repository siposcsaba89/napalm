#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>

#ifdef _WIN32
#define NAPALM_VISIBLE
#else
#define NAPALM_VISIBLE __attribute__((visibility("default")))
#endif

namespace napalm
{
    /// Thrown by every call that fails. After a failed operation the context may be unusable, so create a new one.
    class NAPALM_VISIBLE Error : public std::runtime_error
    {
    public:
        explicit Error(const std::string & message, int32_t code = 0) : std::runtime_error(message), m_code(code) {}
        /// The error number of the backend, 0 when there is none.
        int32_t code() const { return m_code; }
    private:
        int32_t m_code;
    };
}
